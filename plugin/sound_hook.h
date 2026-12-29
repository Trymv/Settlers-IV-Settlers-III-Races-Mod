#pragma once
#include <cstdint>
#include <string>

// A complete WAV file in memory.
struct SoundSample {
    const uint8_t* data;
    uint32_t size;
};

struct SoundCallbacks {
    // Called before the game plays one of its sounds.
    void (*onSound)(int playerNumber, int soundNumber, SoundSample& sample);
    // Called before the game opens a music file; returns the file to play.
    std::string (*onMusic)(int playerNumber, const std::string& path);
};

bool isSoundCodeSupported(uint8_t* gameImageBase);
bool installSoundHooks(uint8_t* gameImageBase, const SoundCallbacks& soundCallbacks);
