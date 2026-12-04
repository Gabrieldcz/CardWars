#pragma once
// Sound effects and warm stereo background music synthesised in memory (no external audio files required).
// Safe to use when no audio device exists: calls do nothing.
#include <array>
#include <atomic>
#include <cstdint>
#include <thread>
#include <vector>

#include "raylib.h"

namespace cw::ui {

enum class Sfx {
    Click, Play, Draw, Hit, Destroy, BuildingDestroy, Heal, Buff, Floop, Hero, Freeze, Thaw,
    Error, Turn, Victory, Defeat, PlayerHit, Count
};
enum class MusicTrack { None = 0, Menu = 1, Match = 2 };

class AudioBank {
public:
    void init();
    void shutdown();
    void update(float dt);

    void play(Sfx s, float pitch = 1.0f);
    void setVolume(float v);  // 0..1 master volume
    void setEnabled(bool on) { enabled_ = on; }

    void setMusicEnabled(bool on) { musicEnabled_ = on; }
    void setMusicVolume(float v); // 0..1 relative to master volume
    void setMusicTrack(MusicTrack track) { desiredTrack_ = track; }
    void setMusicDucked(bool ducked) { musicDucked_ = ducked; }
    void setMusicIntense(bool intense) { musicIntense_ = intense; }

private:
    std::array<Sound, static_cast<std::size_t>(Sfx::Count)> sounds_{};
    bool ready_ = false;
    bool enabled_ = true;
    float volume_ = 0.7f;
    std::uint32_t sfxRng_ = 0xC0FFEE42u;

    // Background music streaming state (stereo 44100 Hz, 16-bit PCM, synthesized asynchronously so startup stays instant)
    AudioStream musicStream_{};
    bool streamReady_ = false;
    bool musicEnabled_ = true;
    float musicVolume_ = 0.45f;
    bool musicDucked_ = false;
    bool musicIntense_ = false;
    float intenseBlend_ = 0.0f;    // 0..1 smooth crossfade into the intense low-HP match arrangement
    float streamPitch_ = 1.0f;     // smooth playback speed lift during low-HP tension
    MusicTrack desiredTrack_ = MusicTrack::None;
    MusicTrack activeTrack_ = MusicTrack::None;
    MusicTrack prevTrack_ = MusicTrack::None;
    float crossfade_ = 1.0f;       // 0..1 blend from prevTrack_ to activeTrack_
    float gainSmooth_ = 0.0f;      // smooth master music envelope (avoids clicks on toggle/pause/duck)
    std::size_t playFrame_[2]{};   // frame cursor for Menu (0) and Match / IntenseMatch (1)

    std::vector<std::int16_t> trackPcm_[3]; // 0 = Menu, 1 = Match, 2 = Match Intense (same frame count as Match)
    std::atomic<bool> menuReady_{false};
    std::atomic<bool> matchReady_{false};
    std::atomic<bool> stopSynth_{false};
    std::thread synthThread_;
    std::vector<std::int16_t> mixBuf_;
};

} // namespace cw::ui
