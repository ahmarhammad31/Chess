#pragma once
#include "raylib.h"

enum class SfxType { Move, Capture, Check, Checkmate };

class SoundManager {
public:
    void Init();
    void Shutdown();
    void Play(SfxType type);

private:
    Sound moveSound{};
    Sound captureSound{};
    Sound checkSound{};
    Sound checkmateSound{};
    bool initialized = false;
};