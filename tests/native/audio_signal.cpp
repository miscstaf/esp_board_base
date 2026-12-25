#include "diagnostics/audio_signal.h"
#include <cassert>
#include <cstdio>
#include <vector>
#include <cmath>
int main() {
    using namespace audio_signal;
    for (unsigned hz : {440U, 660U, 880U}) {
        std::vector<int16_t> pcm(kToneFrames);
        unsigned crossings = 0;
        int64_t total = 0;
        for (uint32_t i = 0; i < kToneFrames; ++i) {
            pcm[i] = tone(i, hz);
            assert(std::abs(int(pcm[i])) <= kAmplitude);
            total += pcm[i];
            if (i && pcm[i-1] <= 0 && pcm[i] > 0) ++crossings;
        }
        assert(pcm.front() == 0 && pcm.back() == 0 && tone(kToneFrames, hz) == 0);
        assert(std::abs(total) < 2000);
        assert(crossings >= hz / 4 - 1 && crossings <= hz / 4 + 1);
        const auto level = measure(pcm.data(), pcm.size(), 1);
        assert(level.rms > 1300 && level.rms < 1500 && level.clipped == 0);
    }
    int16_t dc[] = {1000, -1234, 1000, -1234, 1000, -1234};
    assert(measure(dc, 3).rms == 0 && measure(dc, 3).peak == 1000);
    int16_t full[] = {-32768, 32767};
    const auto full_level = measure(full, 2, 1);
    assert(full_level.peak == 32768 && full_level.clipped == 2 && full_level.rms >= 32767);
    assert(measure(nullptr, 0).peak == 0);
    std::puts("Audio signal: bounded/faded tones, frequency, DC-rejected RMS and full-scale arithmetic: PASS");
}
