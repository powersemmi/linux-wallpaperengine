// This code is a modification of the original projects that can be found at
// https://github.com/if1live/cef-gl-example
// https://github.com/andmcgregor/cefgui
#include "CWeb.h"
#include "WallpaperEngine/Application/WallpaperApplication.h"
#include "WallpaperEngine/Logging/Log.h"
#include "WallpaperEngine/WebBrowser/Bridge/Messages.h"
#include "WallpaperEngine/WebBrowser/CEF/WPSchemeHandlerFactory.h"
#include "WallpaperEngine/WebBrowser/WebBrowserContext.h"

#include "WallpaperEngine/Data/Model/Project.h"
#include "WallpaperEngine/Data/Model/Wallpaper.h"

using namespace WallpaperEngine::Render;
using namespace WallpaperEngine::Render::Wallpapers;

using namespace WallpaperEngine::WebBrowser;
using namespace WallpaperEngine::WebBrowser::CEF;

CWeb::CWeb (
    const Wallpaper& wallpaper, RenderContext& context, AudioContext& audioContext, WebBrowserContext& browserContext,
    const WallpaperState::TextureUVsScaling& scalingMode, const uint32_t& clampMode
) : CWallpaper (wallpaper, context, audioContext, scalingMode, clampMode), m_browserContext (browserContext) {
    // setup framebuffers
    this->setupFramebuffers ();

    CefWindowInfo window_info;
    window_info.SetAsWindowless (0);

    this->m_renderHandler = new WebBrowser::CEF::RenderHandler (this);

    CefBrowserSettings browserSettings;
    // documentaion says that 60 fps is maximum value
    browserSettings.windowless_frame_rate = std::max (60, context.getApp ().getContext ().settings.render.maximumFPS);

    this->m_client = new WebBrowser::CEF::BrowserClient (m_renderHandler, this);
    // use the custom scheme for the wallpaper's files
    const std::string htmlURL = WPSchemeHandlerFactory::generateSchemeName (this->getWeb ().project.workshopId)
	+ "://root/" + this->getWeb ().filename;
    this->m_browser
	= CefBrowserHost::CreateBrowserSync (window_info, this->m_client, htmlURL, browserSettings, nullptr, nullptr);
}

void CWeb::setSize (const int width, const int height) {
    this->m_width = width > 0 ? width : this->m_width;
    this->m_height = height > 0 ? height : this->m_height;

    // do not refresh the texture if any of the sizes are invalid
    if (this->m_width <= 0 || this->m_height <= 0) {
	return;
    }

    // reconfigure the texture
    glBindTexture (GL_TEXTURE_2D, this->getWallpaperTexture ());
    glTexImage2D (
	GL_TEXTURE_2D, 0, GL_RGBA8, this->getWidth (), this->getHeight (), 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr
    );

    // Notify cef that it was resized(maybe it's not even needed)
    this->m_browser->GetHost ()->WasResized ();
}

void CWeb::renderFrame (const glm::ivec4& viewport) {
    // ensure the viewport matches the window size, and resize if needed
    if (viewport.z != this->getWidth () || viewport.w != this->getHeight ()) {
	this->setSize (viewport.z, viewport.w);
    }

    // ensure the virtual mouse position is up to date
    this->updateMouse (viewport);
    // deliver the events the page listens for; nothing runs here for pages without listeners
    this->updateBridge ();
    // use the scene's framebuffer by default
    glBindFramebuffer (GL_FRAMEBUFFER, this->getWallpaperFramebuffer ());
    // ensure we render over the whole framebuffer
    glViewport (0, 0, this->getWidth (), this->getHeight ());

    // Cef processes all messages, including OnPaint, which renders frame
    // If there is no OnPaint in message loop, we will not update(render) frame
    //  This means some frames will not have OnPaint call in cef messageLoop
    //  Because of that glClear will result in flickering on higher fps
    //  Do not use glClear until some method to control rendering with cef is supported
    // We might actually try to use cef to execute javascript, and not using off-screen rendering at all
    // But for now let it be like this
    //  glClear (GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    CefDoMessageLoopWork ();
}

void CWeb::updateMouse (const glm::ivec4& viewport) {
    // update virtual mouse position first
    auto& input = this->getContext ().getInputContext ().getMouseInput ();

    const glm::dvec2 position = input.position ();
    const auto leftClick = input.leftClick ();
    const auto rightClick = input.rightClick ();

    CefMouseEvent evt;
    // Set mouse current position. Maybe clamps are not needed
    evt.x = std::clamp (static_cast<int> (position.x - viewport.x), 0, viewport.z);
    // Convert from OpenGL coordinates (Y=0 at bottom) to CEF coordinates (Y=0 at top)
    evt.y = viewport.w - std::clamp (static_cast<int> (position.y - viewport.y), 0, viewport.w);
    // Send mouse position to cef
    this->m_browser->GetHost ()->SendMouseMoveEvent (evt, false);

    // TODO: ANY OTHER MOUSE EVENTS TO SEND?
    if (leftClick != this->m_leftClick) {
	this->m_browser->GetHost ()->SendMouseClickEvent (
	    evt, CefBrowserHost::MouseButtonType::MBT_LEFT,
	    leftClick == WallpaperEngine::Input::MouseClickStatus::Released, 1
	);
    }

    if (rightClick != this->m_rightClick) {
	this->m_browser->GetHost ()->SendMouseClickEvent (
	    evt, CefBrowserHost::MouseButtonType::MBT_RIGHT,
	    rightClick == WallpaperEngine::Input::MouseClickStatus::Released, 1
	);
    }

    this->m_leftClick = leftClick;
    this->m_rightClick = rightClick;
}

namespace Messages = WallpaperEngine::WebBrowser::Bridge::Messages;

namespace {
// the audio listener gets about 30 updates per second, like in Wallpaper Engine; the margin keeps
// every frame at 30 fps instead of skipping the ones that come a little early
constexpr auto AUDIO_INTERVAL = std::chrono::microseconds (1000000 / 30 - 2000);
} // namespace

bool CWeb::onBridgeMessage (const CefRefPtr<CefProcessMessage>& message) {
    const auto name = message->GetName ();
    const auto args = message->GetArgumentList ();

    if (name == Messages::RESET) {
	this->resetBridge ();
	return true;
    }

    if (name == Messages::AUDIO_LISTEN) {
	this->setAudioListening (args->GetBool (0));
	return true;
    }

    if (name == Messages::IDLE_LISTEN) {
	const int id = args->GetInt (0);
	const int timeout = args->GetInt (1);

	if (timeout <= 0) {
	    return true;
	}

	if (auto watch = this->m_browserContext.getIdleNotifier ().watch (static_cast<uint32_t> (timeout))) {
	    sLog.debug ("Web page listens for ", timeout, " ms of idle time");
	    this->m_idleWatches[id] = std::move (watch);
	}

	return true;
    }

    return false;
}

void CWeb::setAudioListening (const bool listening) {
    // --no-audio-processing: the page keeps its listener, it just gets no data
    if (listening == this->m_audioListening
	|| !this->getContext ().getApp ().getContext ().settings.audio.audioprocessing) {
	return;
    }

    this->m_audioListening = listening;
    auto& recorder = this->getAudioContext ().getRecorder ();

    if (listening) {
	recorder.acquire ();
    } else {
	recorder.release ();
    }
}

void CWeb::resetBridge () {
    this->setAudioListening (false);
    this->m_idleWatches.clear ();
}

void CWeb::updateBridge () {
    if (this->m_audioListening) {
	const auto now = std::chrono::steady_clock::now ();

	if (now - this->m_lastAudio >= AUDIO_INTERVAL) {
	    this->m_lastAudio = now;

	    // the recorder captures a mono mix, so both channels carry the same 64 bands; quiet bands come
	    // out of its log scale below zero, and Wallpaper Engine gives pages values in [0, 1]
	    const auto& recorder = this->getAudioContext ().getRecorder ();
	    float bands[Messages::AUDIO_BANDS];

	    for (int i = 0; i < 64; i++) {
		bands[i] = bands[i + 64] = std::clamp (recorder.audio64[i], 0.0f, 1.0f);
	    }

	    auto message = CefProcessMessage::Create (Messages::AUDIO);
	    message->GetArgumentList ()->SetBinary (0, CefBinaryValue::Create (bands, sizeof (bands)));
	    this->m_browser->GetMainFrame ()->SendProcessMessage (PID_RENDERER, message);
	}
    }

    if (this->m_idleWatches.empty ()) {
	return;
    }

    this->m_browserContext.getIdleNotifier ().dispatch ();

    for (const auto& [id, watch] : this->m_idleWatches) {
	bool idle;

	while (watch->next (idle)) {
	    auto message = CefProcessMessage::Create (Messages::IDLE);
	    message->GetArgumentList ()->SetInt (0, id);
	    message->GetArgumentList ()->SetBool (1, idle);
	    this->m_browser->GetMainFrame ()->SendProcessMessage (PID_RENDERER, message);
	}
    }
}

CWeb::~CWeb () {
    CefDoMessageLoopWork ();
    this->m_client->detach ();
    this->resetBridge ();
    // the handler is ref-counted and CEF keeps it until the browser is gone: cut its link to this
    // wallpaper instead of deleting it
    this->m_renderHandler->detach ();
    this->m_browser->GetHost ()->CloseBrowser (true);
}
