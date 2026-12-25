#pragma once
#include <cstdint>
#include <cstddef>
#include <cmath>
#include <algorithm>
namespace audio_signal {
constexpr uint32_t kRate = 16000;
constexpr int kAmplitude = 2048;
constexpr uint8_t kDacVolume = 0xB0; // ES8311: 0xBF = 0 dB, 0.5 dB/step: -7.5 dB.
constexpr uint8_t kAdcGain = 0x24;   // Standard-clock sync + 24 dB ADC gain scale.
static_assert(kDacVolume < 0xBF, "Diagnostic speaker output must be attenuated, not boosted");
constexpr uint32_t kToneFrames = kRate / 4;
inline int16_t tone(uint32_t frame, unsigned hz) {
    if (frame >= kToneFrames) return 0;
    constexpr uint32_t ramp = kRate / 100; // 10 ms fades, no hard edges.
    const uint32_t edge = std::min(frame, kToneFrames - 1 - frame);
    const float gain = std::min(1.0f, float(edge) / ramp);
    return static_cast<int16_t>(kAmplitude * gain * std::sin(6.28318530718 * hz * frame / kRate));
}
struct Level { uint32_t peak = 0, rms = 0, clipped = 0; };
inline Level measure(const int16_t *samples, size_t frames, size_t stride = 2) {
    if (!frames) return {};
    int64_t sum = 0;
    uint64_t squares = 0;
    Level level;
    for (size_t i = 0; i < frames; ++i) {
        const int32_t value = samples[i * stride];
        sum += value;
        squares += int64_t(value) * value;
        level.peak = std::max(level.peak, static_cast<uint32_t>(value < 0 ? -value : value));
        if (value >= 32760 || value <= -32760) ++level.clipped;
    }
    const double mean = double(sum) / frames;
    level.rms = std::sqrt(std::max(0.0, double(squares) / frames - mean * mean));
    return level;
}
}
