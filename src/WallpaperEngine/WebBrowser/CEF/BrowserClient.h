#pragma once

#include "include/cef_client.h"

namespace WallpaperEngine::Render::Wallpapers {
class CWeb;
}

namespace WallpaperEngine::WebBrowser::CEF {
// *************************************************************************
//! \brief Provide access to browser-instance-specific callbacks. A single
//! CefClient instance can be shared among any number of browsers.
// *************************************************************************
class BrowserClient : public CefClient {
public:
    BrowserClient (CefRefPtr<CefRenderHandler> ptr, WallpaperEngine::Render::Wallpapers::CWeb* web);

    [[nodiscard]] CefRefPtr<CefRenderHandler> GetRenderHandler () override;

    //! \brief Event bridge requests from the page, handed to the wallpaper
    bool OnProcessMessageReceived (
	CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, CefProcessId source_process,
	CefRefPtr<CefProcessMessage> message
    ) override;

    //! \brief Stops using the wallpaper; called when it is destroyed while CEF still holds this client.
    void detach ();

    CefRefPtr<CefRenderHandler> m_renderHandler = nullptr;

private:
    WallpaperEngine::Render::Wallpapers::CWeb* m_web = nullptr;

    IMPLEMENT_REFCOUNTING (BrowserClient);
};
} // namespace WallpaperEngine::WebBrowser::CEF
