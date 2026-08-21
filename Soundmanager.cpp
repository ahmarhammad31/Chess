#include "SoundManager.h"
#include <vector>
#include <cmath>

namespace {

    // Builds a short sound out of one or more sequential notes, each with a
    // linear fade-out so it sounds like a "blip" rather than a harsh click.
    Sound GenerateTone(const std::vector<float>& freqsHz, float noteDuration) {
        const int sampleRate = 44100;
        const int framesPerNote = (int)(noteDuration * sampleRate);
        const int totalFrames = framesPerNote * (int)freqsHz.size();

        std::vector<short> samples(totalFrames, 0);

        int idx = 0;
        for (float freq : freqsHz) {
            for (int i = 0; i < framesPerNote; i++, idx++) {
                float t = (float)i / (float)sampleRate;
                float envelope = 1.0f - (float)i / (float)framesPerNote; // linear fade-out
                float value = sinf(2.0f * PI * freq * t) * envelope;
                samples[idx] = (short)(value * 12000.0f);
            }
        }

        Wave wave{};
        wave.frameCount = (unsigned int)totalFrames;
        wave.sampleRate = sampleRate;
        wave.sampleSize = 16;
        wave.channels = 1;
        wave.data = samples.data();

        // LoadSoundFromWave copies the samples into its own audio buffer, so it's
        // safe that `samples` goes out of scope right after this call returns.
        return LoadSoundFromWave(wave);
    }

} // namespace

void SoundManager::Init() {
    if (initialized) return;
    InitAudioDevice();

    moveSound = GenerateTone({ 440.0f }, 0.09f);
    captureSound = GenerateTone({ 300.0f, 220.0f }, 0.07f);
    checkSound = GenerateTone({ 660.0f, 880.0f }, 0.08f);
    checkmateSound = GenerateTone({ 523.0f, 392.0f, 261.0f }, 0.16f);

    initialized = true;
}

void SoundManager::Shutdown() {
    if (!initialized) return;
    UnloadSound(moveSound);
    UnloadSound(captureSound);
    UnloadSound(checkSound);
    UnloadSound(checkmateSound);
    CloseAudioDevice();
    initialized = false;
}

void SoundManager::Play(SfxType type) {
    if (!initialized) return;
    switch (type) {
    case SfxType::Move:      PlaySound(moveSound); break;
    case SfxType::Capture:   PlaySound(captureSound); break;
    case SfxType::Check:     PlaySound(checkSound); break;
    case SfxType::Checkmate: PlaySound(checkmateSound); break;
    }
}