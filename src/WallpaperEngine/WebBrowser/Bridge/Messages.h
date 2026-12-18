#pragma once

/**
 * Process messages of the event bridge between the engine (browser process) and the page
 * (render process). The render process defines the page functions and forwards registrations;
 * the engine owns the audio capture and the idle notifications and sends the events back.
 */
namespace WallpaperEngine::WebBrowser::Bridge::Messages {
/** render -> browser: a new page context in the main frame; drop every listener of the old one */
constexpr const char* RESET = "lwe.reset";
/** render -> browser: [bool] start or stop the audio stream */
constexpr const char* AUDIO_LISTEN = "lwe.audio.listen";
/** render -> browser: [int id, int timeoutMs] watch an idle timeout */
constexpr const char* IDLE_LISTEN = "lwe.idle.listen";
/** browser -> render: [binary] 128 floats, 64 bands of the left channel then 64 of the right */
constexpr const char* AUDIO = "lwe.audio";
/** browser -> render: [int id, bool idle] */
constexpr const char* IDLE = "lwe.idle";

constexpr int AUDIO_BANDS = 128;
} // namespace WallpaperEngine::WebBrowser::Bridge::Messages
