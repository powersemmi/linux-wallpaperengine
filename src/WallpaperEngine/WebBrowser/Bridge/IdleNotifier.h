#pragma once

#include <cstdint>
#include <deque>
#include <memory>

struct wl_display;
struct wl_registry;
struct wl_seat;
struct ext_idle_notifier_v1;
struct ext_idle_notification_v1;

namespace WallpaperEngine::WebBrowser::Bridge {
class IdleNotifier;

/**
 * One idle timeout watched through ext-idle-notify-v1. The compositor reports when the user has
 * given no input for the timeout and when input comes back; the owner reads the events with next.
 */
class IdleWatch {
public:
    ~IdleWatch ();
    IdleWatch (const IdleWatch&) = delete;
    IdleWatch& operator= (const IdleWatch&) = delete;

    /**
     * Takes the oldest event not read yet: idle (true) or input after idle (false).
     *
     * @return false when there is no event
     */
    bool next (bool& idle);

private:
    friend class IdleNotifier;
    explicit IdleWatch (ext_idle_notification_v1* notification);

    static void onIdled (void* data, ext_idle_notification_v1* notification);
    static void onResumed (void* data, ext_idle_notification_v1* notification);

    ext_idle_notification_v1* m_notification = nullptr;
    std::deque<bool> m_events;
};

/**
 * The engine's own connection to the Wayland compositor for idle notifications. It is opened on the
 * first watch, so only engines with a page that listens for idle hold it, and it lives in the main
 * process. Works with every output driver, the GLFW window included, as long as the session runs
 * on Wayland.
 */
class IdleNotifier {
public:
    IdleNotifier () = default;
    ~IdleNotifier ();
    IdleNotifier (const IdleNotifier&) = delete;
    IdleNotifier& operator= (const IdleNotifier&) = delete;

    /**
     * @return a watch for the given timeout, or nullptr when the compositor cannot report idle time
     */
    std::unique_ptr<IdleWatch> watch (uint32_t timeoutMs);

    /** Reads pending events from the compositor without blocking. */
    void dispatch ();

private:
    bool connect ();

    static void onGlobal (void* data, wl_registry* registry, uint32_t name, const char* interface, uint32_t version);
    static void onGlobalRemove (void* data, wl_registry* registry, uint32_t name);

    bool m_tried = false;
    wl_display* m_display = nullptr;
    wl_registry* m_registry = nullptr;
    wl_seat* m_seat = nullptr;
    ext_idle_notifier_v1* m_notifier = nullptr;
    uint32_t m_notifierVersion = 0;
};
} // namespace WallpaperEngine::WebBrowser::Bridge
