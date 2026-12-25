#if APP_AV_TEST
#include "audio_test.h"
#include "diagnostics/audio_signal.h"
#include "board/es8311_audio.h"
#include "board/shared_i2c.h"
#include "board.h"
#include <Arduino.h>
#include <driver/i2s_std.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <atomic>
#include <algorithm>
#include <cstring>

namespace audio_test {
namespace {
enum class Action : uint8_t { Tone, Mic };
QueueHandle_t commands = nullptr, snapshots = nullptr;
std::atomic<bool> busy{false}, stopping{false};
State current;
void amplifier(bool enabled) {
    digitalWrite(board::kAmplifierEnablePin,
                 enabled == board::kAmplifierDisabledHigh ? LOW : HIGH);
}
void publish(State &s) { ++s.revision; xQueueOverwrite(snapshots, &s); }
struct AudioBus {
    i2s_chan_handle_t tx = nullptr, rx = nullptr;
    bool tx_enabled = false, rx_enabled = false;
    bool begin() {
        i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
        channel.dma_desc_num = 4;
        channel.dma_frame_num = 128;
        channel.auto_clear = true;
        if (i2s_new_channel(&channel, &tx, &rx) != ESP_OK) return false;
        i2s_std_config_t config{};
        config.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(audio_signal::kRate);
        config.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
        config.gpio_cfg.mclk = static_cast<gpio_num_t>(board::kAudioMclkPin);
        config.gpio_cfg.bclk = static_cast<gpio_num_t>(board::kAudioBclkPin);
        config.gpio_cfg.ws = static_cast<gpio_num_t>(board::kAudioWsPin);
        config.gpio_cfg.dout = static_cast<gpio_num_t>(board::kAudioDoutPin);
        config.gpio_cfg.din = static_cast<gpio_num_t>(board::kAudioDinPin);
        if (i2s_channel_init_std_mode(tx, &config) != ESP_OK ||
            i2s_channel_init_std_mode(rx, &config) != ESP_OK) return false;
        tx_enabled = i2s_channel_enable(tx) == ESP_OK;
        rx_enabled = i2s_channel_enable(rx) == ESP_OK;
        return tx_enabled && rx_enabled;
    }
    ~AudioBus() {
        if (tx_enabled) i2s_channel_disable(tx);
        if (rx_enabled) i2s_channel_disable(rx);
        if (tx) i2s_del_channel(tx);
        if (rx) i2s_del_channel(rx);
    }
    bool write(const int16_t *samples, size_t frames, State &s) {
        if (stopping.load()) return false;
        size_t bytes = 0;
        const auto error = i2s_channel_write(tx, samples, frames * 4, &bytes, 25);
        s.tx_bytes += bytes;
        return error == ESP_OK && bytes == frames * 4;
    }
};
bool tone(AudioBus &bus, State &s) {
    int16_t samples[256 * 2]{};
    if (!bus.write(samples, 256, s)) return false;
    vTaskDelay(pdMS_TO_TICKS(40));
    if (stopping.load() || !es8311_audio::mute(false)) return false;
    amplifier(true);
    s.amplifier = true;
    strlcpy(s.note, "Playing three quiet ascending tones", sizeof(s.note));
    publish(s);
    for (unsigned hz : {440U, 660U, 880U}) {
        for (uint32_t frame = 0; frame < audio_signal::kToneFrames; frame += 256) {
            const size_t count = std::min(uint32_t(256), audio_signal::kToneFrames - frame);
            for (size_t i = 0; i < count; ++i)
                samples[2*i] = samples[2*i+1] = audio_signal::tone(frame + i, hz);
            if (!bus.write(samples, count, s)) return false;
        }
        memset(samples, 0, sizeof(samples));
        for (unsigned i = 0; i < 8; ++i) if (!bus.write(samples, 256, s)) return false;
    }
    vTaskDelay(pdMS_TO_TICKS(40)); // Drain the final zero-filled DMA descriptors.
    memset(samples, 0, sizeof(samples));
    s.tx_ok = true;
    ++s.tones;
    return true;
}
bool microphone(AudioBus &bus, State &s) {
    int16_t samples[256 * 2]{};
    const uint32_t started = millis();
    uint32_t last_publish = 0;
    strlcpy(s.note, "Mic live for 10 s; speak or clap", sizeof(s.note));
    publish(s);
    // Discard analogue/ADC settling data; amplifier stays disabled throughout.
    for (unsigned warmup = 0; warmup < 16; ++warmup) {
        size_t bytes;
        if (stopping.load() || i2s_channel_read(bus.rx, samples, sizeof(samples), &bytes, 25) != ESP_OK)
            return false;
    }
    while (s.frames < audio_signal::kRate * 10) {
        if (stopping.load() || uint32_t(millis() - started) > 12000) return false;
        size_t bytes = 0;
        if (i2s_channel_read(bus.rx, samples, sizeof(samples), &bytes, 25) != ESP_OK || bytes != sizeof(samples))
            return false;
        s.rx_bytes += bytes;
        s.frames += bytes / 4;
        const auto left = audio_signal::measure(samples, 256);
        const auto right = audio_signal::measure(samples + 1, 256);
        s.peak = std::max(left.peak, right.peak);
        s.rms = std::max(left.rms, right.rms);
        s.max_rms = std::max(s.max_rms, s.rms);
        s.clipped += std::max(left.clipped, right.clipped);
        if (uint32_t(millis() - last_publish) >= 250) { last_publish = millis(); publish(s); }
    }
    memset(samples, 0, sizeof(samples));
    s.rx_ok = true;
    ++s.recordings;
    return s.max_rms > 0;
}
void worker(void *) {
    State s;
    s.supported = s.ready = true;
    publish(s);
    for (;;) {
        Action action;
        if (xQueueReceive(commands, &action, portMAX_DELAY) != pdTRUE) continue;
        ++s.runs;
        s.pending = true;
        s.codec_ok = s.tx_ok = s.rx_ok = false;
        s.frames = s.rx_bytes = s.tx_bytes = s.peak = s.rms = s.max_rms = s.clipped = 0;
        amplifier(false);
        strlcpy(s.note, "Checking codec and audio clocks", sizeof(s.note));
        publish(s);
        bool success = false;
        {
            AudioBus bus;
            s.codec_ok = bus.begin() && es8311_audio::configure(s.chip_id);
            if (s.codec_ok && !stopping.load())
                success = action == Action::Tone ? tone(bus, s) : microphone(bus, s);
            amplifier(false);
            s.amplifier = false;
            // Mute even after a transfer failure; GPIO disable is unconditional.
            const bool muted = es8311_audio::mute(true);
            success = success && muted;
        } // Release both I2S channels after every run, including failed/stopped runs.
        const bool cancelled = stopping.load();
        if (!success && !cancelled) ++s.errors;
        s.pending = false;
        strlcpy(s.note, cancelled ? "Stopped; amplifier off" : !success ? "Audio check failed; amplifier off" :
                action == Action::Tone ? "Tone sent; confirm you heard it" : "Mic sampled; confirm level response", sizeof(s.note));
        publish(s);
        busy.store(false);
    }
}
bool request(Action action) {
    bool expected = false;
    if (!commands || !busy.compare_exchange_strong(expected, true)) return false;
    stopping.store(false);
    if (xQueueSend(commands, &action, 0) == pdTRUE) return true;
    busy.store(false);
    return false;
}
}
bool begin() {
    current.supported = board::kAudioEnabled;
    if (!current.supported) return true;
    if (!shared_i2c::begin()) return false;
    commands = xQueueCreate(1, sizeof(Action));
    snapshots = xQueueCreate(1, sizeof(State));
    if (!commands || !snapshots || xTaskCreate(worker, "audio-test", 12288, nullptr, 1, nullptr) != pdPASS) {
        if (commands) vQueueDelete(commands);
        if (snapshots) vQueueDelete(snapshots);
        commands = snapshots = nullptr;
        ++current.errors;
        return false;
    }
    return true;
}
bool requestTone() { return request(Action::Tone); }
bool requestMic() { return request(Action::Mic); }
void requestStop() { stopping.store(true); }
void update() { if (snapshots) xQueueReceive(snapshots, &current, 0); }
const State &state() { return current; }
void printReport() {
    Serial.printf("Audio status: supported=%u ready=%u pending=%u runs=%lu tones=%lu recordings=%lu errors=%lu amplifier=%u\n",
        current.supported, current.ready, busy.load() || current.pending, (unsigned long)current.runs,
        (unsigned long)current.tones, (unsigned long)current.recordings, (unsigned long)current.errors, current.amplifier);
    Serial.printf("Audio checks: codec=%u id=0x%04X tx=%u rx=%u tx_bytes=%lu rx_bytes=%lu rate=16000 bits=16 slots=2 dac=0x%02X adc=0x%02X\n",
        current.codec_ok, current.chip_id, current.tx_ok, current.rx_ok,
        (unsigned long)current.tx_bytes, (unsigned long)current.rx_bytes, audio_signal::kDacVolume, audio_signal::kAdcGain);
    Serial.printf("Mic level: frames=%lu peak=%lu rms=%lu max_rms=%lu clipped=%lu\n",
        (unsigned long)current.frames, (unsigned long)current.peak, (unsigned long)current.rms,
        (unsigned long)current.max_rms, (unsigned long)current.clipped);
    Serial.printf("Audio note: %s\n", current.note);
}
}
#endif
