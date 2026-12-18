#pragma once

#include "PlaybackRecorder.h"
#include "PulseAudioPlaybackRecorder.h"

#include <memory>

namespace WallpaperEngine::Audio::Drivers::Recorders {
/**
 * Records the system playback only while someone holds an acquire.
 *
 * Used when no wallpaper needs the audio all the time: a web page that registers an audio listener
 * acquires it, and the PulseAudio capture stream exists only until the last listener goes away.
 */
class OnDemandPlaybackRecorder final : public PlaybackRecorder {
public:
    void update () override;
    void acquire () override;
    void release () override;

private:
    void clear ();

    int m_users = 0;
    std::unique_ptr<PulseAudioPlaybackRecorder> m_recorder = nullptr;
};
} // namespace WallpaperEngine::Audio::Drivers::Recorders
