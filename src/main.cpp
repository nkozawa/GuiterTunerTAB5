#include <M5Unified.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <atomic>
#include <cstring>

#include "PitchDetector.h"
#include "TunerConfig.h"
#include "TunerMusic.h"
#include "TunerUI.h"

namespace {

using namespace tuner;

struct SharedAudioSnapshot {
    PitchFrameResult frame;
    uint32_t sequence = 0;
    uint32_t lastDspUs = 0;
};

portMUX_TYPE gSnapshotMux = portMUX_INITIALIZER_UNLOCKED;
SharedAudioSnapshot gSharedSnapshot;
std::atomic<float> gNoiseGateDb{kDefaultNoiseGateDb};

// Triple-buffered DMA capture buffers (256 samples each = 16 ms at 16 kHz)
constexpr size_t kNumCaptureBuffers = 3;
int16_t gCaptureBuffers[kNumCaptureBuffers][kHopSize];
int16_t gSlidingWindow[kAnalysisWindow];

TunerUI gUI;
PitchTracker gTracker;
TunerViewState gViewState;

uint8_t gDisplayRotation = 1; // Landscape (1 or 3)
uint32_t gLastProcessedSeq = 0;
uint32_t gLastFrameMs = 0;

// Touch edge-detection state (works reliably even across brief I2C polls)
bool gTouchWasDown = false;
uint32_t gLastTouchReleaseMs = 0;

// Performance telemetry
uint32_t gLastLogMs = 0;
uint32_t gFramesRendered = 0;
uint32_t gMaxRenderMs = 0;
uint32_t gMaxUpdateMs = 0;

void audioDspTask(void* /*param*/) {
    PitchDetector detector(kSampleRate, kAnalysisWindow, kMinFrequencyHz, kMaxFrequencyHz);
    std::memset(gCaptureBuffers, 0, sizeof(gCaptureBuffers));
    std::memset(gSlidingWindow, 0, sizeof(gSlidingWindow));

    size_t queuedCount = 0;
    size_t writeIdx = 0;

    for (;;) {
        if (!M5.Mic.isEnabled()) {
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }

        // Queue next hop buffer into M5Unified's internal 2-slot I2S queue.
        if (M5.Mic.record(gCaptureBuffers[writeIdx], kHopSize, kSampleRate, false)) {
            if (queuedCount >= 2) {
                const size_t readyIdx = (writeIdx + 1) % kNumCaptureBuffers;

                const uint32_t t0 = micros();
                std::memmove(gSlidingWindow,
                             gSlidingWindow + kHopSize,
                             (kAnalysisWindow - kHopSize) * sizeof(int16_t));
                std::memcpy(gSlidingWindow + (kAnalysisWindow - kHopSize),
                            gCaptureBuffers[readyIdx],
                            kHopSize * sizeof(int16_t));

                detector.setNoiseGateDb(gNoiseGateDb.load(std::memory_order_relaxed));
                const PitchFrameResult result = detector.analyzeFrame(gSlidingWindow, kAnalysisWindow);
                const uint32_t dspUs = micros() - t0;

                portENTER_CRITICAL(&gSnapshotMux);
                gSharedSnapshot.frame = result;
                gSharedSnapshot.lastDspUs = dspUs;
                ++gSharedSnapshot.sequence;
                portEXIT_CRITICAL(&gSnapshotMux);
            } else {
                ++queuedCount;
            }

            writeIdx = (writeIdx + 1) % kNumCaptureBuffers;
        } else {
            vTaskDelay(pdMS_TO_TICKS(5));
        }
    }
}

void applyUIAction(const UIAction& action) {
    if (action.modeChanged && action.newMode != gViewState.mode) {
        gViewState.mode = action.newMode;
        gViewState.lockedStringIndex = -1;
    }

    if (action.refA4Delta != 0) {
        const float nextRef = gViewState.refA4Hz + static_cast<float>(action.refA4Delta);
        gViewState.refA4Hz = std::max(kMinRefA4Hz, std::min(kMaxRefA4Hz, nextRef));
    }

    if (action.toggleStringLock) {
        if (action.clickedStringIndex < 0 ||
            action.clickedStringIndex == gViewState.lockedStringIndex) {
            gViewState.lockedStringIndex = -1;
        } else {
            gViewState.lockedStringIndex = action.clickedStringIndex;
        }
    }

    if (action.cycleSensitivity) {
        const uint8_t nextSens =
            (static_cast<uint8_t>(gViewState.sensitivity) + 1) %
            static_cast<uint8_t>(MicSensitivity::Count);
        gViewState.sensitivity = static_cast<MicSensitivity>(nextSens);
        gViewState.noiseGateDb = TunerUI::sensitivityToGateDb(gViewState.sensitivity);
        gNoiseGateDb.store(gViewState.noiseGateDb, std::memory_order_relaxed);
    }

    if (action.flipDisplay) {
        gDisplayRotation = (gDisplayRotation == 1) ? 3 : 1;
        M5.Display.setRotation(gDisplayRotation);
        gUI.invalidateAll();
    }
}

void pollTouch(uint32_t nowMs) {
    bool isDown = false;
    int32_t tx = -1;
    int32_t ty = -1;

    if (M5.Touch.isEnabled()) {
        if (M5.Touch.getCount() > 0) {
            const auto t = M5.Touch.getDetail(0);
            if (t.isPressed()) {
                isDown = true;
                tx = t.x;
                ty = t.y;
            }
        }
    } else if (M5.Display.touch() != nullptr) {
        lgfx::touch_point_t tp;
        if (M5.Display.getTouch(&tp, 1) > 0) {
            isDown = true;
            tx = tp.x;
            ty = tp.y;
        }
    }

    if (isDown && !gTouchWasDown && (nowMs - gLastTouchReleaseMs > 60)) {
        Serial.printf("[Touch] press x=%ld y=%ld\n", static_cast<long>(tx), static_cast<long>(ty));
        const UIAction action = gUI.handleTouch(tx, ty, gViewState);
        applyUIAction(action);
    } else if (!isDown && gTouchWasDown) {
        gLastTouchReleaseMs = nowMs;
    }

    gTouchWasDown = isDown;
}

} // namespace

void setup() {
    auto cfg = M5.config();
    cfg.clear_display = true;
    M5.begin(cfg);

    Serial.begin(115200);
    delay(100);
    Serial.printf("\n[GuiterTunerTAB5] Board=%d Display=%ldx%ld TouchEnabled=%d TouchDriver=%d\n",
                  static_cast<int>(M5.getBoard()),
                  static_cast<long>(M5.Display.width()),
                  static_cast<long>(M5.Display.height()),
                  M5.Touch.isEnabled() ? 1 : 0,
                  (M5.Display.touch() != nullptr) ? 1 : 0);

    M5.Display.setRotation(gDisplayRotation);
    M5.Display.setBrightness(220);
    M5.Display.fillScreen(TFT_BLACK);

    // Disable INT-pin gating on GT911 (early Tab5 hardware) so M5.Touch polls I2C
    // reliably every update instead of missing brief INT pulses on GPIO 23.
    if (auto* touch = M5.Display.touch()) {
        auto tcfg = touch->config();
        const int16_t origInt = tcfg.pin_int;
        tcfg.pin_int = -1;
        touch->config(tcfg);
        Serial.printf("[GuiterTunerTAB5] Touch I2C polling enabled (pin_int %d -> -1, addr=0x%02X)\n",
                      origInt, tcfg.i2c_addr);
    }

    // Release shared I2S peripheral from Speaker before starting Tab5 Mic (ES7210)
    M5.Speaker.end();

    // Keep Tab5's native stereo I2S slot format (ES7210 dual mic); M5.Mic.record(..., false)
    // cleanly downmixes to mono. Set over_sampling=1 and higher mic task priority to prevent
    // DMA buffer drops and minimize latency.
    auto micCfg = M5.Mic.config();
    micCfg.sample_rate = kSampleRate;
    micCfg.magnification = 8; // +12 dB over Tab5 default (2) for effortless acoustic pickup
    micCfg.over_sampling = 1;
    micCfg.noise_filter_level = 0;
    micCfg.dma_buf_len = 128;
    micCfg.dma_buf_count = 4;
    micCfg.task_priority = 3;
    M5.Mic.config(micCfg);

    if (!M5.Mic.begin()) {
        Serial.println("[GuiterTunerTAB5] ERROR: Failed to initialize M5.Mic!");
        M5.Display.setTextColor(TFT_RED, TFT_BLACK);
        M5.Display.setFont(&fonts::DejaVu24);
        M5.Display.setCursor(40, 40);
        M5.Display.println("ERROR: Microphone initialization failed.");
    } else {
        Serial.printf("[GuiterTunerTAB5] Mic started at %u Hz (ch=%d mag=%u os=%u)\n",
                      kSampleRate,
                      static_cast<int>(micCfg.input_channel),
                      micCfg.magnification,
                      micCfg.over_sampling);
    }

    if (!gUI.begin()) {
        Serial.println("[GuiterTunerTAB5] ERROR: Failed to allocate PSRAM canvases!");
        M5.Display.setTextColor(TFT_RED, TFT_BLACK);
        M5.Display.setFont(&fonts::DejaVu24);
        M5.Display.setCursor(40, 90);
        M5.Display.println("ERROR: Display canvas allocation failed.");
        return;
    }

    gViewState.mode = InstrumentMode::Guitar;
    gViewState.refA4Hz = kDefaultRefA4Hz;
    gViewState.lockedStringIndex = -1;
    gViewState.sensitivity = MicSensitivity::Medium;
    gViewState.noiseGateDb = TunerUI::sensitivityToGateDb(gViewState.sensitivity);
    gNoiseGateDb.store(gViewState.noiseGateDb, std::memory_order_relaxed);

    // Run audio DSP on Core 1 at priority 1 (below Mic_Class I2S task priority 3)
    xTaskCreatePinnedToCore(
        audioDspTask,
        "AudioDspTask",
        16384,
        nullptr,
        1,
        nullptr,
        1);

    gLastFrameMs = millis();
    gLastLogMs = gLastFrameMs;
    Serial.println("[GuiterTunerTAB5] Ready.");
}

void loop() {
    const uint32_t u0 = millis();
    M5.update();
    const uint32_t uMs = millis() - u0;
    if (uMs > gMaxUpdateMs) {
        gMaxUpdateMs = uMs;
    }
    const uint32_t nowMs = millis();

    pollTouch(nowMs);

    // Consume latest audio DSP frame snapshot from Core 1
    SharedAudioSnapshot snap;
    portENTER_CRITICAL(&gSnapshotMux);
    snap = gSharedSnapshot;
    portEXIT_CRITICAL(&gSnapshotMux);

    if (snap.sequence != gLastProcessedSeq) {
        gLastProcessedSeq = snap.sequence;
        gTracker.update(snap.frame, nowMs);
    } else if (gTracker.hasPitch() && !gTracker.isLive()) {
        PitchFrameResult silent;
        silent.rmsDb = gTracker.rmsDb();
        silent.levelNormalized = gTracker.levelNormalized();
        gTracker.update(silent, nowMs);
    }

    gViewState.hasPitch = gTracker.hasPitch();
    gViewState.isLive = gTracker.isLive();
    gViewState.clarity = gTracker.clarity();
    gViewState.rmsDb = gTracker.rmsDb();
    gViewState.levelNormalized = gTracker.levelNormalized();
    gViewState.peakLevel = gTracker.peakLevelHold();

    if (gViewState.hasPitch) {
        gViewState.tuning = evaluatePitch(gTracker.smoothedFrequencyHz(),
                                          gViewState.mode,
                                          gViewState.refA4Hz,
                                          gViewState.lockedStringIndex);
    } else {
        gViewState.tuning = TuningResult{};
    }

    const uint32_t elapsedMs = nowMs - gLastFrameMs;
    if (elapsedMs >= 16) {
        const float dtSec = static_cast<float>(elapsedMs) * 0.001f;
        gLastFrameMs = nowMs;
        const uint32_t r0 = millis();
        gUI.render(gViewState, dtSec, nowMs);
        const uint32_t rMs = millis() - r0;
        if (rMs > gMaxRenderMs) {
            gMaxRenderMs = rMs;
        }
        ++gFramesRendered;
    } else {
        delay(1);
    }

    if (nowMs - gLastLogMs >= 2000) {
        const float fps = static_cast<float>(gFramesRendered) * 1000.0f /
                          static_cast<float>(nowMs - gLastLogMs);
        Serial.printf("[Perf] fps=%.1f maxR=%lums maxU=%lums dsp=%luus seq=%lu rms=%.1fdB f=%.1fHz cl=%.2f\n",
                      fps,
                      static_cast<unsigned long>(gMaxRenderMs),
                      static_cast<unsigned long>(gMaxUpdateMs),
                      static_cast<unsigned long>(snap.lastDspUs),
                      static_cast<unsigned long>(snap.sequence),
                      gViewState.rmsDb,
                      gViewState.hasPitch ? gViewState.tuning.detectedHz : 0.0f,
                      gViewState.clarity);
        gFramesRendered = 0;
        gMaxRenderMs = 0;
        gMaxUpdateMs = 0;
        gLastLogMs = nowMs;
    }
}
