#include "IdleNotifier.h"
#include "WallpaperEngine/Logging/Log.h"

#ifdef ENABLE_WAYLAND
#include "ext-idle-notify-v1-protocol.h"
#include <algorithm>
#include <cstring>
#include <poll.h>
#include <wayland-client.h>
#endif

using namespace WallpaperEngine::WebBrowser::Bridge;

#ifdef ENABLE_WAYLAND
IdleWatch::IdleWatch (ext_idle_notification_v1* notification) : m_notification (notification) {
    static constexpr ext_idle_notification_v1_listener listener = {
	.idled = &IdleWatch::onIdled,
	.resumed = &IdleWatch::onResumed,
    };

    ext_idle_notification_v1_add_listener (this->m_notification, &listener, this);
}

IdleWatch::~IdleWatch () {
    if (this->m_notification != nullptr) {
	ext_idle_notification_v1_destroy (this->m_notification);
    }
}

void IdleWatch::onIdled (void* data, ext_idle_notification_v1* /*notification*/) {
    static_cast<IdleWatch*> (data)->m_events.push_back (true);
}

void IdleWatch::onResumed (void* data, ext_idle_notification_v1* /*notification*/) {
    static_cast<IdleWatch*> (data)->m_events.push_back (false);
}

IdleNotifier::~IdleNotifier () {
    if (this->m_notifier != nullptr) {
	ext_idle_notifier_v1_destroy (this->m_notifier);
    }
    if (this->m_seat != nullptr) {
	wl_seat_destroy (this->m_seat);
    }
    if (this->m_registry != nullptr) {
	wl_registry_destroy (this->m_registry);
    }
    if (this->m_display != nullptr) {
	wl_display_disconnect (this->m_display);
    }
}

void IdleNotifier::onGlobal (
    void* data, wl_registry* registry, const uint32_t name, const char* interface, const uint32_t version
) {
    auto* notifier = static_cast<IdleNotifier*> (data);

    if (strcmp (interface, ext_idle_notifier_v1_interface.name) == 0 && notifier->m_notifier == nullptr) {
	// version 2 adds input-only notifications, which ignore idle inhibitors such as a playing video
	notifier->m_notifierVersion = std::min<uint32_t> (version, 2);
	notifier->m_notifier = static_cast<ext_idle_notifier_v1*> (
	    wl_registry_bind (registry, name, &ext_idle_notifier_v1_interface, notifier->m_notifierVersion)
	);
    } else if (strcmp (interface, wl_seat_interface.name) == 0 && notifier->m_seat == nullptr) {
	notifier->m_seat = static_cast<wl_seat*> (wl_registry_bind (registry, name, &wl_seat_interface, 1));
    }
}

void IdleNotifier::onGlobalRemove (void* /*data*/, wl_registry* /*registry*/, uint32_t /*name*/) { }

bool IdleNotifier::connect () {
    if (this->m_tried) {
	return this->m_notifier != nullptr && this->m_seat != nullptr;
    }

    this->m_tried = true;
    this->m_display = wl_display_connect (nullptr);

    if (this->m_display == nullptr) {
	sLog.error ("Idle listeners disabled: cannot connect to the Wayland compositor");
	return false;
    }

    static constexpr wl_registry_listener listener = {
	.global = &IdleNotifier::onGlobal,
	.global_remove = &IdleNotifier::onGlobalRemove,
    };

    this->m_registry = wl_display_get_registry (this->m_display);
    wl_registry_add_listener (this->m_registry, &listener, this);
    wl_display_roundtrip (this->m_display);

    if (this->m_notifier == nullptr || this->m_seat == nullptr) {
	sLog.error ("Idle listeners disabled: the compositor does not offer ext-idle-notify-v1");
	return false;
    }

    sLog.out ("Idle listeners use ext-idle-notify-v1 version ", this->m_notifierVersion);
    return true;
}

std::unique_ptr<IdleWatch> IdleNotifier::watch (const uint32_t timeoutMs) {
    if (!this->connect ()) {
	return nullptr;
    }

    ext_idle_notification_v1* notification = this->m_notifierVersion >= 2
	? ext_idle_notifier_v1_get_input_idle_notification (this->m_notifier, timeoutMs, this->m_seat)
	: ext_idle_notifier_v1_get_idle_notification (this->m_notifier, timeoutMs, this->m_seat);
    auto watch = std::unique_ptr<IdleWatch> (new IdleWatch (notification));

    wl_display_flush (this->m_display);
    return watch;
}

void IdleNotifier::dispatch () {
    if (this->m_display == nullptr || this->m_notifier == nullptr) {
	return;
    }

    while (wl_display_prepare_read (this->m_display) != 0) {
	wl_display_dispatch_pending (this->m_display);
    }

    wl_display_flush (this->m_display);

    pollfd fd = { .fd = wl_display_get_fd (this->m_display), .events = POLLIN, .revents = 0 };

    if (::poll (&fd, 1, 0) > 0) {
	wl_display_read_events (this->m_display);
    } else {
	wl_display_cancel_read (this->m_display);
    }

    wl_display_dispatch_pending (this->m_display);
}
#else
IdleWatch::IdleWatch (ext_idle_notification_v1* notification) : m_notification (notification) { }

IdleWatch::~IdleWatch () = default;

void IdleWatch::onIdled (void*, ext_idle_notification_v1*) { }

void IdleWatch::onResumed (void*, ext_idle_notification_v1*) { }

IdleNotifier::~IdleNotifier () = default;

bool IdleNotifier::connect () { return false; }

void IdleNotifier::onGlobal (void*, wl_registry*, uint32_t, const char*, uint32_t) { }

void IdleNotifier::onGlobalRemove (void*, wl_registry*, uint32_t) { }

std::unique_ptr<IdleWatch> IdleNotifier::watch (uint32_t) {
    if (!this->m_tried) {
	this->m_tried = true;
	sLog.error ("Idle listeners disabled: built without Wayland support");
    }

    return nullptr;
}

void IdleNotifier::dispatch () { }
#endif

bool IdleWatch::next (bool& idle) {
    if (this->m_events.empty ()) {
	return false;
    }

    idle = this->m_events.front ();
    this->m_events.pop_front ();
    return true;
}
