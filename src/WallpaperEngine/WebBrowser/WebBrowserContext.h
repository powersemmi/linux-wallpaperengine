#pragma once

#include "WallpaperEngine/Application/ApplicationContext.h"
#include "WallpaperEngine/Application/WallpaperApplication.h"
#include "WallpaperEngine/WebBrowser/Bridge/IdleNotifier.h"
#include "include/cef_app.h"
#include "include/cef_browser_process_handler.h"
#include "include/wrapper/cef_helpers.h"

#include <filesystem>

#define WPENGINE_SCHEME "wp"

namespace WallpaperEngine::WebBrowser::CEF {
class BrowserApp;
}

namespace WallpaperEngine::WebBrowser {
class WebBrowserContext {
public:
    explicit WebBrowserContext (WallpaperEngine::Application::WallpaperApplication& wallpaperApplication);
    ~WebBrowserContext ();

    /** Idle notifications for the pages' idle listeners; connects to the compositor on first use. */
    Bridge::IdleNotifier& getIdleNotifier () { return this->m_idleNotifier; }

private:
    /** Creates this engine's CEF profile and removes the profiles of engines that are gone. */
    void createProfile ();
    /** Removes this engine's CEF profile; call only after CefShutdown. */
    void removeProfile ();

    Bridge::IdleNotifier m_idleNotifier;
    std::filesystem::path m_profilePath;
    int m_profileLockFd = -1;
    CefRefPtr<CefApp> m_browserApplication = nullptr;
    CefRefPtr<CefCommandLine> m_commandLine = nullptr;
    WallpaperEngine::Application::WallpaperApplication& m_wallpaperApplication;
};
} // namespace WallpaperEngine::WebBrowser
