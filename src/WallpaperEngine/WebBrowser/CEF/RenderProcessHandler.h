#pragma once

#include "include/cef_render_process_handler.h"
#include "include/cef_v8.h"

#include <map>

namespace WallpaperEngine::WebBrowser::CEF {
/**
 * Render-process side of the event bridge. Before the page's scripts run it defines
 * window.wallpaperRegisterAudioListener and window.lweRegisterIdleListener in the main frame,
 * forwards registrations to the engine and calls the page's callbacks with the events the engine
 * sends back. It holds no connection of its own: audio and idle come from the main process.
 */
class RenderProcessHandler : public CefRenderProcessHandler {
public:
    void OnContextCreated (
	CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, CefRefPtr<CefV8Context> context
    ) override;
    void OnContextReleased (
	CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, CefRefPtr<CefV8Context> context
    ) override;
    bool OnProcessMessageReceived (
	CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, CefProcessId source_process,
	CefRefPtr<CefProcessMessage> message
    ) override;

    /** Listeners of one page (the main frame's current context). */
    struct Page {
	CefRefPtr<CefV8Context> context;
	CefRefPtr<CefV8Value> audio;
	std::map<int, CefRefPtr<CefV8Value>> idle;
	int nextIdleId = 0;
    };

    Page* page (int browserId);

private:
    std::map<int, Page> m_pages;

    IMPLEMENT_REFCOUNTING (RenderProcessHandler);
};
} // namespace WallpaperEngine::WebBrowser::CEF
