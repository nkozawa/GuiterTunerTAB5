#pragma once

#include "TunerConfig.h"
#include "TunerMusic.h"

#include <M5Unified.h>
#include <cstdint>

namespace tuner {

enum class MicSensitivity : uint8_t {
    High = 0, // -58 dBFS gate (quiet acoustic / ukulele)
    Medium,   // -52 dBFS gate (balanced default)
    Low,      // -44 dBFS gate (noisy room / stage)
    Count
};

struct TunerViewState {
    InstrumentMode mode = InstrumentMode::Guitar;
    float refA4Hz = kDefaultRefA4Hz;
    int lockedStringIndex = -1; // -1 = AUTO
    MicSensitivity sensitivity = MicSensitivity::Medium;
    float noiseGateDb = kDefaultNoiseGateDb;

    // Live audio & pitch state
    bool hasPitch = false;
    bool isLive = false;
    TuningResult tuning;
    float clarity = 0.0f;
    float rmsDb = -100.0f;
    float levelNormalized = 0.0f;
    float peakLevel = 0.0f;
};

struct UIAction {
    bool modeChanged = false;
    InstrumentMode newMode = InstrumentMode::Guitar;

    int refA4Delta = 0;         // -1 or +1 Hz
    bool toggleStringLock = false;
    int clickedStringIndex = -1;// -1 means AUTO button
    bool cycleSensitivity = false;
    bool flipDisplay = false;
};

class TunerUI {
public:
    TunerUI() = default;
    ~TunerUI();

    // Allocate compact PSRAM-backed sub-region sprites and pre-render static meter scale.
    bool begin();

    // Force full screen and all panel redraws (e.g. startup or 180-degree rotation).
    void invalidateAll();

    // Render only dirty sub-regions and narrow dirty needle strip for 50-60 FPS responsiveness.
    void render(const TunerViewState& state, float dtSec, uint32_t nowMs);

    // Handle a single touch press coordinate (already rotated by M5.Display).
    UIAction handleTouch(int32_t x, int32_t y, const TunerViewState& state) const;

    static float sensitivityToGateDb(MicSensitivity sens);
    static const char* sensitivityLabel(MicSensitivity sens);

private:
    struct Rect {
        int32_t x;
        int32_t y;
        int32_t w;
        int32_t h;
        bool contains(int32_t px, int32_t py) const {
            return px >= x && px < (x + w) && py >= y && py < (y + h);
        }
    };

    void bakeStaticMeter();
    void drawMainCardChrome(bool inTuneGlow);
    void drawHeader(const TunerViewState& state);
    void updateMeterStrip(const TunerViewState& state, bool forceFull);
    void drawMedallion(const TunerViewState& state);
    void drawLeftReadout(const TunerViewState& state);
    void drawRightReadout(const TunerViewState& state);
    void drawLevelBar(const TunerViewState& state);
    void drawRightPanel(const TunerViewState& state);
    void drawBottomModeBar(const TunerViewState& state);

    Rect getModeTabRect(size_t index) const;
    Rect getStringCardRect(size_t index, size_t count) const;

    // Compact dirty-region PSRAM sprites (avoids full-frame rotated DSI copies)
    M5Canvas staticMeterCanvas_{&M5.Display}; // 560 x 210 pre-baked arc + ticks + labels
    M5Canvas meterCanvas_{&M5.Display};       // 560 x 210 live needle strip (clipped push)
    M5Canvas medallionCanvas_{&M5.Display};   // 208 x 208 note medallion
    M5Canvas leftReadoutCanvas_{&M5.Display}; // 290 x 148 status + cents
    M5Canvas rightReadoutCanvas_{&M5.Display};// 290 x 148 detected + target Hz
    M5Canvas levelCanvas_{&M5.Display};       // 868 x 42 mic input level bar
    M5Canvas headerCanvas_{&M5.Display};      // 1280 x 76
    M5Canvas rightCanvas_{&M5.Display};       // 292 x 512
    M5Canvas bottomCanvas_{&M5.Display};      // 1280 x 110

    bool initialized_ = false;
    bool fullRedrawPending_ = true;
    size_t meterBufferBytes_ = 0;

    // Dirty tracking state
    bool lastMainInTuneBorder_ = false;

    InstrumentMode lastHeaderMode_ = InstrumentMode::Count;
    float lastHeaderRefA4_ = -1.0f;
    MicSensitivity lastHeaderSens_ = MicSensitivity::Count;

    InstrumentMode lastBottomMode_ = InstrumentMode::Count;

    InstrumentMode lastRightMode_ = InstrumentMode::Count;
    float lastRightRefA4_ = -1.0f;
    int lastRightLocked_ = -99;
    int lastRightMatched_ = -99;
    int lastRightMidi_ = -99;
    TuningStatus lastRightStatus_ = TuningStatus::Silent;
    bool lastRightHasPitch_ = false;

    // Medallion dirty tracking
    bool lastMedHasPitch_ = false;
    bool lastMedIsLive_ = false;
    int lastMedMidi_ = -999;
    uint8_t lastMedStrNum_ = 255;
    int lastMedLocked_ = -99;
    InstrumentMode lastMedMode_ = InstrumentMode::Count;
    TuningStatus lastMedStatus_ = TuningStatus::Silent;

    // Flank readouts & level bar throttling
    uint32_t lastReadoutDrawMs_ = 0;
    int lastShownCentsTenths_ = -99999;
    int lastShownFreqTenths_ = -99999;
    int lastShownTargetTenths_ = -99999;
    TuningStatus lastReadoutStatus_ = TuningStatus::Silent;
    bool lastReadoutHasPitch_ = false;

    uint32_t lastLevelDrawMs_ = 0;
    int lastLevelSegs_ = -1;
    int lastLevelPeakPx_ = -1;
    int lastLevelDbInt_ = -999;
    float lastLevelGateDb_ = -999.0f;

    // Needle animation & dirty bounding box tracking
    float needleCents_ = 0.0f;
    float needleAlpha_ = 0.0f;
    float lastDrawnNeedleCents_ = 999.0f;
    float lastDrawnNeedleAlpha_ = -1.0f;
    TuningStatus lastDrawnNeedleStatus_ = TuningStatus::Silent;
    bool lastDrawnNeedleHasPitch_ = false;
    int32_t lastNeedleMinX_ = 0;
    int32_t lastNeedleMaxX_ = 559;
};

} // namespace tuner
