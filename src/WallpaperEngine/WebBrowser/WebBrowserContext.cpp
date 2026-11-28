#include "WebBrowserContext.h"
#include "CEF/BrowserApp.h"
#include "WallpaperEngine/Logging/Log.h"
#include "WallpaperEngine/WebBrowser/CEF/SubprocessApp.h"
#include "include/cef_app.h"
#include "include/cef_render_handler.h"
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

using namespace WallpaperEngine::WebBrowser;

namespace {
// CEF keeps its profile (singleton lock, GPU cache, crash data) in root_cache_path and hands it to
// every subprocess as --user-data-dir. Each engine gets its own profile under one parent directory:
//
//   <parent>/.lock                   flock held only while a profile is created and siblings swept
//   <parent>/profile-<pid>-XXXXXX/   the profile, created with mkdtemp
//   <parent>/profile-.../owner.lock  flock held by the owning engine for its whole lifetime
//
// A profile whose owner.lock can be locked has no live owner (the kernel drops a flock when its
// process dies, whatever the signal), so it is removed at the next start of any engine. The
// parent lock closes the window between mkdtemp and the owner's flock.
constexpr const char* PROFILE_PREFIX = "profile-";
constexpr const char* OWNER_LOCK = "owner.lock";

bool isPrivateDirectory (const std::filesystem::path& path) {
    struct stat st {};

    if (lstat (path.c_str (), &st) != 0) {
	return false;
    }

    return S_ISDIR (st.st_mode) && st.st_uid == getuid () && (st.st_mode & 077) == 0;
}

std::filesystem::path profileParent () {
    std::vector<std::filesystem::path> candidates;

    if (const char* runtime = getenv ("XDG_RUNTIME_DIR"); runtime != nullptr && *runtime == '/') {
	candidates.emplace_back (std::filesystem::path (runtime) / "linux-wallpaperengine");
    }

    candidates.emplace_back (
	std::filesystem::temp_directory_path () / ("linux-wallpaperengine-" + std::to_string (getuid ()))
    );

    for (const auto& candidate : candidates) {
	if (mkdir (candidate.c_str (), 0700) != 0 && errno != EEXIST) {
	    continue;
	}

	if (isPrivateDirectory (candidate)) {
	    return candidate;
	}

	sLog.error ("Ignoring CEF profile parent ", candidate, ": not a private directory of this user");
    }

    sLog.exception ("Cannot create a private directory for the CEF profile");
}

void removeDeadProfiles (const std::filesystem::path& parent, const std::filesystem::path& own) {
    std::error_code ec;

    for (const auto& entry : std::filesystem::directory_iterator (parent, ec)) {
	const auto name = entry.path ().filename ().string ();

	if (name.rfind (PROFILE_PREFIX, 0) != 0 || entry.path () == own || !entry.is_directory (ec)
	    || entry.is_symlink (ec)) {
	    continue;
	}

	// no lock file means a crash between mkdtemp and the flock: nobody owns the directory
	const int fd = open ((entry.path () / OWNER_LOCK).c_str (), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);

	if (fd >= 0) {
	    const bool alive = flock (fd, LOCK_EX | LOCK_NB) != 0;
	    close (fd);

	    if (alive) {
		continue;
	    }
	}

	std::error_code removeError;
	std::filesystem::remove_all (entry.path (), removeError);

	if (removeError) {
	    sLog.error ("Cannot remove stale CEF profile ", entry.path (), ": ", removeError.message ());
	} else {
	    sLog.out ("Removed stale CEF profile ", entry.path ());
	}
    }
}
} // namespace

void WebBrowserContext::createProfile () {
    const auto parent = profileParent ();
    const int parentLock = open ((parent / ".lock").c_str (), O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);

    if (parentLock < 0 || flock (parentLock, LOCK_EX) != 0) {
	sLog.exception ("Cannot lock the CEF profile directory ", parent, ": ", strerror (errno));
    }

    std::string templ = (parent / (PROFILE_PREFIX + std::to_string (getpid ()) + "-XXXXXX")).string ();

    if (mkdtemp (templ.data ()) == nullptr) {
	close (parentLock);
	sLog.exception ("Cannot create the CEF profile in ", parent, ": ", strerror (errno));
    }

    this->m_profilePath = templ;
    this->m_profileLockFd =
	open ((this->m_profilePath / OWNER_LOCK).c_str (), O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);

    if (this->m_profileLockFd < 0 || flock (this->m_profileLockFd, LOCK_EX | LOCK_NB) != 0) {
	close (parentLock);
	sLog.exception ("Cannot lock the CEF profile ", this->m_profilePath, ": ", strerror (errno));
    }

    removeDeadProfiles (parent, this->m_profilePath);
    close (parentLock);
}

void WebBrowserContext::removeProfile () {
    if (this->m_profilePath.empty ()) {
	return;
    }

    std::error_code ec;
    std::filesystem::remove_all (this->m_profilePath, ec);

    if (ec) {
	sLog.error ("Cannot remove the CEF profile ", this->m_profilePath, ": ", ec.message ());
    }

    if (this->m_profileLockFd >= 0) {
	close (this->m_profileLockFd);
	this->m_profileLockFd = -1;
    }

    this->m_profilePath.clear ();
}

WebBrowserContext::WebBrowserContext (WallpaperEngine::Application::WallpaperApplication& wallpaperApplication) :
    m_browserApplication (nullptr), m_wallpaperApplication (wallpaperApplication) {
    CefMainArgs main_args (
	this->m_wallpaperApplication.getContext ().getArgc (), this->m_wallpaperApplication.getContext ().getArgv ()
    );

    // only care about app if the process is the main process
    // we should maybe use a better lib for handling command line arguments instead
    // or using C's version on some places and CefCommandLine on others
    // TODO: ANOTHER THING TO TAKE CARE OF BEFORE MERGING
    const CefRefPtr<CefCommandLine> commandLine = CefCommandLine::CreateCommandLine ();

    commandLine->InitFromArgv (main_args.argc, main_args.argv);

    if (!commandLine->HasSwitch ("type")) {
	this->m_browserApplication = new CEF::BrowserApp (wallpaperApplication);
    } else {
	this->m_browserApplication = new CEF::SubprocessApp (wallpaperApplication);
    }

    // this blocks for anything not-main-thread
    const int exit_code = CefExecuteProcess (main_args, this->m_browserApplication, nullptr);

    // this is needed to kill subprocesses after they're done
    if (exit_code >= 0) {
	// Sub proccess has endend, so exit
	exit (exit_code);
    }

    // Configurate Chromium
    CefSettings settings;
    // only root_cache_path is set: an empty cache_path keeps the browser context in memory
    this->createProfile ();
    const std::string cache_path = this->m_profilePath.string ();
    // CefString(&settings.locales_dir_path) = "OffScreenCEF/godot/locales";
    // CefString(&settings.resources_dir_path) = "OffScreenCEF/godot/";
    // CefString(&settings.framework_dir_path) = "OffScreenCEF/godot/";
    // CefString(&settings.cache_path) = "OffScreenCEF/godot/";
    //  CefString(&settings.browser_subprocess_path) = "path/to/client"
    cef_string_utf8_to_utf16 (cache_path.c_str (), cache_path.length (), &settings.root_cache_path);
    settings.windowless_rendering_enabled = true;
#if defined(CEF_NO_SANDBOX)
    settings.no_sandbox = true;
#endif

    // spawns two new processess

    if (!CefInitialize (main_args, settings, this->m_browserApplication, nullptr)) {
	sLog.exception ("CefInitialize: failed");
    }
}

WebBrowserContext::~WebBrowserContext () {
    sLog.out ("Shutting down CEF");
    CefShutdown ();
    // CefShutdown waits for the subprocesses, so nothing uses the profile any more
    this->removeProfile ();
}
