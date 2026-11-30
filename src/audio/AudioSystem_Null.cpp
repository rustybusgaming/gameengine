// ---------------------------------------------------------------------------
// AudioSystem: stand-in for platforms without its backend (non-Windows).
//
// AudioSystem is written against XAudio2 and X3DAudio, which exist only on
// Windows. Rather than pretend to mix sound, this reports that audio is
// unavailable, and Engine runs without it.
//
// Only the lifecycle is defined. The rest of the API - loading, playing and
// positioning sounds - is deliberately absent, so code that starts depending
// on audio off Windows fails to link instead of playing silence.
// ---------------------------------------------------------------------------

#include "AudioSystem.h"
#include "Logger.h"
#include "Platform.h"

namespace Nexus {

AudioSystem::AudioSystem() = default;

AudioSystem::~AudioSystem() {
    Shutdown();
}

bool AudioSystem::Initialize(int sampleRate, int channels, int bufferSize, AudioChannelLayout layout) {
    (void)sampleRate;
    (void)channels;
    (void)bufferSize;
    (void)layout;

    Logger::Warning("Audio is not available on " + Platform::GetPlatformName() +
                    ": AudioSystem is implemented with XAudio2, which is Windows-only");
    return false;
}

void AudioSystem::Shutdown() {
}

void AudioSystem::Update(float deltaTime) {
    (void)deltaTime;
}

} // namespace Nexus
