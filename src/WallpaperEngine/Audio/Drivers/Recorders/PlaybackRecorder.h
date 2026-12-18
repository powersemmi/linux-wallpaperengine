#pragma once

namespace WallpaperEngine::Audio::Drivers::Recorders {
class PlaybackRecorder {
public:
    virtual ~PlaybackRecorder () = default;

    virtual void update ();

    /**
     * Asks the recorder to capture until the matching release (web pages that listen to the audio).
     * Recorders that always capture, or never do, ignore it.
     */
    virtual void acquire ();
    /** Drops one acquire. */
    virtual void release ();

    float audio16[16] = { 0 };
    float audio32[32] = { 0 };
    float audio64[64] = { 0 };
};
} // namespace WallpaperEngine::Audio::Drivers::Recorders
