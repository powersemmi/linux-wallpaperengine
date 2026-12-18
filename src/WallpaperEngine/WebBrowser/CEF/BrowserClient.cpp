#include "BrowserClient.h"
#include "WallpaperEngine/Render/Wallpapers/CWeb.h"

using namespace WallpaperEngine::WebBrowser::CEF;

BrowserClient::BrowserClient (CefRefPtr<CefRenderHandler> ptr, WallpaperEngine::Render::Wallpapers::CWeb* web) :
    m_renderHandler (std::move (ptr)), m_web (web) { }

CefRefPtr<CefRenderHandler> BrowserClient::GetRenderHandler () { return m_renderHandler; }

bool BrowserClient::OnProcessMessageReceived (
    CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, CefProcessId source_process,
    CefRefPtr<CefProcessMessage> message
) {
    if (this->m_web == nullptr || source_process != PID_RENDERER || frame == nullptr || !frame->IsMain ()) {
	return false;
    }

    return this->m_web->onBridgeMessage (message);
}

void BrowserClient::detach () { this->m_web = nullptr; }
