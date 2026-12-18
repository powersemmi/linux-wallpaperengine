#include "RenderProcessHandler.h"
#include "WallpaperEngine/WebBrowser/Bridge/Messages.h"

#include <cmath>
#include <limits>

using namespace WallpaperEngine::WebBrowser::CEF;
namespace Messages = WallpaperEngine::WebBrowser::Bridge::Messages;

namespace {
constexpr const char* AUDIO_FUNCTION = "wallpaperRegisterAudioListener";
constexpr const char* IDLE_FUNCTION = "lweRegisterIdleListener";

/** Reports an exception thrown by a page callback to the page's console. */
void reportException (const CefRefPtr<CefV8Context>& context, const CefRefPtr<CefV8Exception>& exception) {
    const auto console = context->GetGlobal ()->GetValue ("console");
    const auto error = console != nullptr && console->IsObject () ? console->GetValue ("error") : nullptr;

    if (error == nullptr || !error->IsFunction ()) {
	return;
    }

    const std::string text = exception->GetMessage ().ToString () + " at "
	+ exception->GetScriptResourceName ().ToString () + ":" + std::to_string (exception->GetLineNumber ());

    error->ExecuteFunctionWithContext (context, console, { CefV8Value::CreateString (text) });
}

void call (const RenderProcessHandler::Page& page, const CefRefPtr<CefV8Value>& callback, const CefV8ValueList& args) {
    callback->ExecuteFunctionWithContext (page.context, nullptr, args);

    if (callback->HasException ()) {
	const auto exception = callback->GetException ();
	callback->ClearException ();
	reportException (page.context, exception);
    }
}

class BridgeFunctions : public CefV8Handler {
public:
    BridgeFunctions (RenderProcessHandler& handler, const int browserId, CefRefPtr<CefFrame> frame) :
	m_handler (handler), m_browserId (browserId), m_frame (std::move (frame)) { }

    bool Execute (
	const CefString& name, CefRefPtr<CefV8Value> object, const CefV8ValueList& arguments,
	CefRefPtr<CefV8Value>& retval, CefString& exception
    ) override {
	auto* page = this->m_handler.page (this->m_browserId);

	if (page == nullptr) {
	    return true;
	}

	if (name == AUDIO_FUNCTION) {
	    const auto callback = arguments.empty () ? nullptr : arguments[0];

	    if (callback != nullptr && !callback->IsNull () && !callback->IsUndefined () && !callback->IsFunction ()) {
		exception = "wallpaperRegisterAudioListener: the listener must be a function or null";
		return true;
	    }

	    const bool listen = callback != nullptr && callback->IsFunction ();
	    const bool listened = page->audio != nullptr;
	    page->audio = listen ? callback : nullptr;

	    if (listen != listened) {
		auto message = CefProcessMessage::Create (Messages::AUDIO_LISTEN);
		message->GetArgumentList ()->SetBool (0, listen);
		this->m_frame->SendProcessMessage (PID_BROWSER, message);
	    }

	    return true;
	}

	if (name == IDLE_FUNCTION) {
	    if (arguments.size () < 2 || !arguments[0]->IsDouble () || !arguments[1]->IsFunction ()) {
		exception = "lweRegisterIdleListener: expected (timeoutMs, listener)";
		return true;
	    }

	    const double timeout = arguments[0]->GetDoubleValue ();

	    if (!std::isfinite (timeout) || timeout < 1 || timeout > std::numeric_limits<int>::max ()) {
		exception = "lweRegisterIdleListener: timeoutMs must be between 1 and 2147483647";
		return true;
	    }

	    const int id = ++page->nextIdleId;
	    page->idle[id] = arguments[1];

	    auto message = CefProcessMessage::Create (Messages::IDLE_LISTEN);
	    message->GetArgumentList ()->SetInt (0, id);
	    message->GetArgumentList ()->SetInt (1, static_cast<int> (timeout));
	    this->m_frame->SendProcessMessage (PID_BROWSER, message);
	    return true;
	}

	return false;
    }

private:
    RenderProcessHandler& m_handler;
    const int m_browserId;
    CefRefPtr<CefFrame> m_frame;

    IMPLEMENT_REFCOUNTING (BridgeFunctions);
};
} // namespace

RenderProcessHandler::Page* RenderProcessHandler::page (const int browserId) {
    const auto it = this->m_pages.find (browserId);
    return it == this->m_pages.end () ? nullptr : &it->second;
}

void RenderProcessHandler::OnContextCreated (
    CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, CefRefPtr<CefV8Context> context
) {
    if (!frame->IsMain ()) {
	return;
    }

    // a new document: the engine drops the listeners of the previous one
    this->m_pages[browser->GetIdentifier ()] = Page { .context = context };
    frame->SendProcessMessage (PID_BROWSER, CefProcessMessage::Create (Messages::RESET));

    const CefRefPtr<CefV8Handler> handler = new BridgeFunctions (*this, browser->GetIdentifier (), frame);
    const auto global = context->GetGlobal ();

    for (const char* name : { AUDIO_FUNCTION, IDLE_FUNCTION }) {
	global->SetValue (name, CefV8Value::CreateFunction (name, handler), V8_PROPERTY_ATTRIBUTE_NONE);
    }
}

void RenderProcessHandler::OnContextReleased (
    CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, CefRefPtr<CefV8Context> context
) {
    const auto* current = this->page (browser->GetIdentifier ());

    if (current != nullptr && current->context->IsSame (context)) {
	this->m_pages.erase (browser->GetIdentifier ());
    }
}

bool RenderProcessHandler::OnProcessMessageReceived (
    CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, CefProcessId source_process,
    CefRefPtr<CefProcessMessage> message
) {
    const auto name = message->GetName ();

    if (name != Messages::AUDIO && name != Messages::IDLE) {
	return false;
    }

    const auto* page = this->page (browser->GetIdentifier ());

    if (page == nullptr || !page->context->IsValid ()) {
	return true;
    }

    const auto args = message->GetArgumentList ();

    if (name == Messages::AUDIO) {
	const auto binary = args->GetBinary (0);
	float bands[Messages::AUDIO_BANDS];

	if (page->audio == nullptr || binary == nullptr || binary->GetSize () != sizeof (bands)) {
	    return true;
	}

	binary->GetData (bands, sizeof (bands), 0);

	if (!page->context->Enter ()) {
	    return true;
	}

	auto array = CefV8Value::CreateArray (Messages::AUDIO_BANDS);

	for (int i = 0; i < Messages::AUDIO_BANDS; i++) {
	    array->SetValue (i, CefV8Value::CreateDouble (bands[i]));
	}

	const auto callback = page->audio;
	call (*page, callback, { array });
	page->context->Exit ();
	return true;
    }

    const auto it = page->idle.find (args->GetInt (0));

    if (it == page->idle.end ()) {
	return true;
    }

    const auto callback = it->second;
    call (*page, callback, { CefV8Value::CreateBool (args->GetBool (1)) });
    return true;
}
