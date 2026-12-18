#include "OnDemandPlaybackRecorder.h"
#include "WallpaperEngine/Logging/Log.h"

#include <algorithm>
#include <iterator>

namespace WallpaperEngine::Audio::Drivers::Recorders {
void OnDemandPlaybackRecorder::update () {
    if (this->m_recorder == nullptr) {
	return;
    }

    this->m_recorder->update ();

    std::ranges::copy (this->m_recorder->audio16, std::begin (this->audio16));
    std::ranges::copy (this->m_recorder->audio32, std::begin (this->audio32));
    std::ranges::copy (this->m_recorder->audio64, std::begin (this->audio64));
}

void OnDemandPlaybackRecorder::acquire () {
    if (this->m_users++ > 0) {
	return;
    }

    sLog.out ("Starting audio capture for web listeners");
    this->m_recorder = std::make_unique<PulseAudioPlaybackRecorder> ();
}

void OnDemandPlaybackRecorder::release () {
    if (this->m_users == 0 || --this->m_users > 0) {
	return;
    }

    sLog.out ("Stopping audio capture: no web listeners left");
    this->m_recorder.reset ();
    this->clear ();
}

void OnDemandPlaybackRecorder::clear () {
    std::ranges::fill (this->audio16, 0.0f);
    std::ranges::fill (this->audio32, 0.0f);
    std::ranges::fill (this->audio64, 0.0f);
}
} // namespace WallpaperEngine::Audio::Drivers::Recorders
