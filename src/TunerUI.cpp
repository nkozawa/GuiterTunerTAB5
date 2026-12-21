#include "TunerUI.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace tuner {

namespace {

constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;

// Screen-space panel origins & sizes (1280 x 720 landscape)
constexpr int32_t kHeaderH = 76;

constexpr int32_t kMainX = 24;
constexpr int32_t kMainY = 90;
constexpr int32_t kMainW = 920;
constexpr int32_t kMainH = 512;

constexpr int32_t kRightX = 964;
constexpr int32_t kRightY = 90;
constexpr int32_t kRightW = 292;
constexpr int32_t kRightH = 512;

constexpr int32_t kBottomY = 618;
constexpr int32_t kBottomH = 80;
constexpr int32_t kBottomCanvasY = 610;
constexpr int32_t kBottomCanvasH = kScreenHeight - kBottomCanvasY; // 110

// Non-overlapping sub-regions inside Main Stage (local to kMainX, kMainY)
constexpr int32_t kMeterBoxX = 180;
constexpr int32_t kMeterBoxY = 22;
constexpr int32_t kMeterBoxW = 560;
constexpr int32_t kMeterBoxH = 210; // Ends at y=232, cleanly above medallion

constexpr int32_t kMeterLocalCx = kMeterBoxW / 2; // 280
constexpr int32_t kMeterLocalPivotY = 308;        // Pivot sits behind medallion
constexpr float kSweepDeg = 55.0f;
constexpr float kCenterDeg = 270.0f;
constexpr int32_t kOuterR = 274;
constexpr int32_t kInnerR = 258;

constexpr int32_t kMedSize = 208;
constexpr int32_t kMedBoxX = (kMainW - kMedSize) / 2; // 356
constexpr int32_t kMedBoxY = 234;                     // 234..442

constexpr int32_t kReadoutW = 290;
constexpr int32_t kReadoutH = 148;
constexpr int32_t kLeftReadoutX = 26;
constexpr int32_t kRightReadoutX = kMainW - 26 - kReadoutW; // 604
constexpr int32_t kReadoutY = 264;                          // 264..412

constexpr int32_t kLevelX = 26;
constexpr int32_t kLevelY = 448;
constexpr int32_t kLevelW = kMainW - 52; // 868
constexpr int32_t kLevelH = 44;          // 448..492

// Header interactive rects (screen coordinates)
constexpr int32_t kRefPillX = 678;
constexpr int32_t kRefPillY = 12;
constexpr int32_t kRefPillW = 328;
constexpr int32_t kRefPillH = 52;

constexpr int32_t kRefMinusX = 742;
constexpr int32_t kRefMinusY = 16;
constexpr int32_t kRefMinusW = 60;
constexpr int32_t kRefMinusH = 44;

constexpr int32_t kRefPlusX = 938;
constexpr int32_t kRefPlusY = 16;
constexpr int32_t kRefPlusW = 60;
constexpr int32_t kRefPlusH = 44;

constexpr int32_t kSensBtnX = 1022;
constexpr int32_t kSensBtnY = 12;
constexpr int32_t kSensBtnW = 140;
constexpr int32_t kSensBtnH = 52;

constexpr int32_t kFlipBtnX = 1174;
constexpr int32_t kFlipBtnY = 12;
constexpr int32_t kFlipBtnW = 82;
constexpr int32_t kFlipBtnH = 52;

constexpr int32_t kAutoBtnX = 1138;
constexpr int32_t kAutoBtnY = 104;
constexpr int32_t kAutoBtnW = 102;
constexpr int32_t kAutoBtnH = 38;

inline uint16_t c565(uint32_t rgb888) {
    const uint8_t r = static_cast<uint8_t>((rgb888 >> 16) & 0xFF);
    const uint8_t g = static_cast<uint8_t>((rgb888 >> 8) & 0xFF);
    const uint8_t b = static_cast<uint8_t>(rgb888 & 0xFF);
    return lgfx::color565(r, g, b);
}

inline uint16_t blend565(uint32_t hexA, uint32_t hexB, float t) {
    t = (t < 0.0f) ? 0.0f : ((t > 1.0f) ? 1.0f : t);
    const float r = ((hexA >> 16) & 0xFF) * (1.0f - t) + ((hexB >> 16) & 0xFF) * t;
    const float g = ((hexA >> 8) & 0xFF) * (1.0f - t) + ((hexB >> 8) & 0xFF) * t;
    const float b = (hexA & 0xFF) * (1.0f - t) + (hexB & 0xFF) * t;
    return lgfx::color565(static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b));
}

uint32_t statusAccentHex(const TunerViewState& state) {
    if (!state.hasPitch || !state.tuning.valid) {
        return palette::kTextDim;
    }
    switch (state.tuning.status) {
        case TuningStatus::InTune:
            return palette::kAccentGreen;
        case TuningStatus::Flat:
            return palette::kAccentAmber;
        case TuningStatus::Sharp:
            return palette::kAccentRed;
        default:
            return palette::kTextDim;
    }
}

uint32_t statusDimHex(const TunerViewState& state) {
    if (!state.hasPitch || !state.tuning.valid) {
        return palette::kBgPanelLight;
    }
    switch (state.tuning.status) {
        case TuningStatus::InTune:
            return palette::kAccentGreenDim;
        case TuningStatus::Flat:
            return palette::kAccentAmberDim;
        case TuningStatus::Sharp:
            return palette::kAccentRedDim;
        default:
            return palette::kBgPanelLight;
    }
}

float clampf(float v, float lo, float hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

bool createPsramSprite(M5Canvas& sprite, int32_t w, int32_t h) {
    sprite.setPsram(true);
    sprite.setColorDepth(16);
    if (!sprite.createSprite(w, h)) {
        return false;
    }
    sprite.setTextWrap(false);
    return true;
}

} // namespace

TunerUI::~TunerUI() {
    if (initialized_) {
        staticMeterCanvas_.deleteSprite();
        meterCanvas_.deleteSprite();
        medallionCanvas_.deleteSprite();
        leftReadoutCanvas_.deleteSprite();
        rightReadoutCanvas_.deleteSprite();
        levelCanvas_.deleteSprite();
        headerCanvas_.deleteSprite();
        rightCanvas_.deleteSprite();
        bottomCanvas_.deleteSprite();
        initialized_ = false;
    }
}

bool TunerUI::begin() {
    if (!createPsramSprite(staticMeterCanvas_, kMeterBoxW, kMeterBoxH) ||
        !createPsramSprite(meterCanvas_, kMeterBoxW, kMeterBoxH) ||
        !createPsramSprite(medallionCanvas_, kMedSize, kMedSize) ||
        !createPsramSprite(leftReadoutCanvas_, kReadoutW, kReadoutH) ||
        !createPsramSprite(rightReadoutCanvas_, kReadoutW, kReadoutH) ||
        !createPsramSprite(levelCanvas_, kLevelW, kLevelH) ||
        !createPsramSprite(headerCanvas_, kScreenWidth, kHeaderH) ||
        !createPsramSprite(rightCanvas_, kRightW, kRightH) ||
        !createPsramSprite(bottomCanvas_, kScreenWidth, kBottomCanvasH)) {
        return false;
    }

    meterBufferBytes_ = static_cast<size_t>(kMeterBoxW) * static_cast<size_t>(kMeterBoxH) * sizeof(uint16_t);
    bakeStaticMeter();
    invalidateAll();
    initialized_ = true;
    return true;
}

void TunerUI::invalidateAll() {
    fullRedrawPending_ = true;
    lastHeaderMode_ = InstrumentMode::Count;
    lastBottomMode_ = InstrumentMode::Count;
    lastRightMode_ = InstrumentMode::Count;
    lastMedMode_ = InstrumentMode::Count;
    lastShownCentsTenths_ = -99999;
    lastShownFreqTenths_ = -99999;
    lastShownTargetTenths_ = -99999;
    lastLevelSegs_ = -1;
    lastDrawnNeedleCents_ = 999.0f;
    lastNeedleMinX_ = 0;
    lastNeedleMaxX_ = kMeterBoxW - 1;
}

float TunerUI::sensitivityToGateDb(MicSensitivity sens) {
    switch (sens) {
        case MicSensitivity::High:
            return -56.0f;
        case MicSensitivity::Medium:
            return -50.0f;
        case MicSensitivity::Low:
            return -42.0f;
        default:
            return kDefaultNoiseGateDb;
    }
}

const char* TunerUI::sensitivityLabel(MicSensitivity sens) {
    switch (sens) {
        case MicSensitivity::High:
            return "SENS HI";
        case MicSensitivity::Medium:
            return "SENS MID";
        case MicSensitivity::Low:
            return "SENS LO";
        default:
            return "SENS MID";
    }
}

TunerUI::Rect TunerUI::getModeTabRect(size_t index) const {
    constexpr size_t kCount = static_cast<size_t>(InstrumentMode::Count);
    constexpr int32_t kGap = 16;
    constexpr int32_t kTotalW = kScreenWidth - 48;
    constexpr int32_t kTabW = (kTotalW - static_cast<int32_t>(kCount - 1) * kGap) / static_cast<int32_t>(kCount);
    const int32_t x = 24 + static_cast<int32_t>(index) * (kTabW + kGap);
    return {x, kBottomY, kTabW, kBottomH};
}

TunerUI::Rect TunerUI::getStringCardRect(size_t index, size_t count) const {
    const int32_t padX = 16;
    const int32_t topY = kRightY + 70;
    const int32_t availH = kRightH - 86;
    const int32_t gap = (count > 4) ? 9 : 14;
    const int32_t cardH = (availH - static_cast<int32_t>(count - 1) * gap) / static_cast<int32_t>(count);
    const int32_t y = topY + static_cast<int32_t>(index) * (cardH + gap);
    return {kRightX + padX, y, kRightW - 2 * padX, cardH};
}

void TunerUI::bakeStaticMeter() {
    staticMeterCanvas_.fillScreen(c565(palette::kBgPanel));

    const float startDeg = kCenterDeg - kSweepDeg;
    const float endDeg = kCenterDeg + kSweepDeg;
    const float inTuneHalfDeg = (kInTuneCents / kMeterMaxCents) * kSweepDeg;

    staticMeterCanvas_.fillArc(kMeterLocalCx, kMeterLocalPivotY, kOuterR, kInnerR,
                               startDeg, endDeg, c565(palette::kBgDeep));
    staticMeterCanvas_.fillArc(kMeterLocalCx, kMeterLocalPivotY, kOuterR - 2, kInnerR + 2,
                               startDeg, kCenterDeg - inTuneHalfDeg, c565(palette::kAccentAmberDim));
    staticMeterCanvas_.fillArc(kMeterLocalCx, kMeterLocalPivotY, kOuterR - 2, kInnerR + 2,
                               kCenterDeg + inTuneHalfDeg, endDeg, c565(palette::kAccentRedDim));
    staticMeterCanvas_.fillArc(kMeterLocalCx, kMeterLocalPivotY, kOuterR + 3, kInnerR - 3,
                               kCenterDeg - inTuneHalfDeg, kCenterDeg + inTuneHalfDeg,
                               blend565(palette::kAccentGreenDim, palette::kAccentGreen, 0.45f));

    staticMeterCanvas_.setFont(&fonts::DejaVu12);
    staticMeterCanvas_.setTextDatum(middle_center);

    for (int c = -50; c <= 50; c += 5) {
        const float deg = kCenterDeg + (static_cast<float>(c) / kMeterMaxCents) * kSweepDeg;
        const float rad = deg * kDegToRad;
        const float cosA = std::cos(rad);
        const float sinA = std::sin(rad);

        const bool isCenter = (c == 0);
        const bool isMajor = (c % 10 == 0);
        const int32_t rOut = isCenter ? (kOuterR + 6) : (kOuterR - 1);
        const int32_t rIn = isCenter ? (kInnerR - 18) : (isMajor ? (kInnerR - 14) : (kInnerR - 7));

        const int32_t x0 = kMeterLocalCx + static_cast<int32_t>(std::lround(cosA * rIn));
        const int32_t y0 = kMeterLocalPivotY + static_cast<int32_t>(std::lround(sinA * rIn));
        const int32_t x1 = kMeterLocalCx + static_cast<int32_t>(std::lround(cosA * rOut));
        const int32_t y1 = kMeterLocalPivotY + static_cast<int32_t>(std::lround(sinA * rOut));

        uint16_t tickCol = c565(palette::kTextDim);
        if (isCenter) {
            tickCol = c565(palette::kAccentGreen);
        } else if (isMajor) {
            tickCol = c565(palette::kTextSecondary);
        }

        if (isCenter || isMajor) {
            staticMeterCanvas_.drawWideLine(x0, y0, x1, y1, isCenter ? 2.0f : 1.2f, tickCol);
        } else {
            staticMeterCanvas_.drawLine(x0, y0, x1, y1, tickCol);
        }

        if (c == -50 || c == -25 || c == 0 || c == 25 || c == 50) {
            const int32_t labelR = kOuterR + 22;
            const int32_t lx = kMeterLocalCx + static_cast<int32_t>(std::lround(cosA * labelR));
            const int32_t ly = kMeterLocalPivotY + static_cast<int32_t>(std::lround(sinA * labelR));
            char lbl[8];
            if (c == 0) {
                std::snprintf(lbl, sizeof(lbl), "0");
            } else {
                std::snprintf(lbl, sizeof(lbl), "%+d", c);
            }
            staticMeterCanvas_.setTextColor(isCenter ? c565(palette::kAccentGreen) : c565(palette::kTextSecondary));
            staticMeterCanvas_.drawString(lbl, lx, ly);
        }
    }
}

void TunerUI::drawMainCardChrome(bool inTuneGlow) {
    M5.Display.fillRoundRect(kMainX, kMainY, kMainW, kMainH, 20, c565(palette::kBgPanel));
    M5.Display.drawRoundRect(kMainX, kMainY, kMainW, kMainH, 20,
                             c565(inTuneGlow ? palette::kAccentGreen : palette::kBorderSubtle));
}

void TunerUI::render(const TunerViewState& state, float dtSec, uint32_t nowMs) {
    if (!initialized_) {
        return;
    }

    const bool fullRedraw = fullRedrawPending_;
    if (fullRedrawPending_) {
        M5.Display.fillScreen(c565(palette::kBgDeep));
        const bool inTuneGlow = state.hasPitch && state.isLive &&
                                (state.tuning.status == TuningStatus::InTune);
        drawMainCardChrome(inTuneGlow);
        lastMainInTuneBorder_ = inTuneGlow;
        fullRedrawPending_ = false;
    } else {
        const bool inTuneGlow = state.hasPitch && state.isLive &&
                                (state.tuning.status == TuningStatus::InTune);
        if (inTuneGlow != lastMainInTuneBorder_) {
            M5.Display.drawRoundRect(kMainX, kMainY, kMainW, kMainH, 20,
                                     c565(inTuneGlow ? palette::kAccentGreen : palette::kBorderSubtle));
            lastMainInTuneBorder_ = inTuneGlow;
        }
    }

    // Smoothly animate needle toward target cents
    const float clampedDt = clampf(dtSec, 0.005f, 0.1f);
    const float targetCents = (state.hasPitch && state.tuning.valid)
                                  ? clampf(state.tuning.cents, -kMeterMaxCents, kMeterMaxCents)
                                  : 0.0f;
    const float smoothSpeed = (state.hasPitch && state.isLive) ? 34.0f : 12.0f;
    const float lerpFactor = 1.0f - std::exp(-smoothSpeed * clampedDt);
    needleCents_ += (targetCents - needleCents_) * lerpFactor;

    const float targetAlpha = state.hasPitch ? (state.isLive ? 1.0f : 0.45f) : 0.15f;
    needleAlpha_ += (targetAlpha - needleAlpha_) * (1.0f - std::exp(-18.0f * clampedDt));

    // 1. Header (only on mode / A4 / sensitivity change)
    if (state.mode != lastHeaderMode_ ||
        std::fabs(state.refA4Hz - lastHeaderRefA4_) > 0.05f ||
        state.sensitivity != lastHeaderSens_) {
        drawHeader(state);
        headerCanvas_.pushSprite(&M5.Display, 0, 0);
        lastHeaderMode_ = state.mode;
        lastHeaderRefA4_ = state.refA4Hz;
        lastHeaderSens_ = state.sensitivity;
    }

    // 2. Bottom mode tabs (only on mode change)
    if (state.mode != lastBottomMode_) {
        drawBottomModeBar(state);
        bottomCanvas_.pushSprite(&M5.Display, 0, kBottomCanvasY);
        lastBottomMode_ = state.mode;
    }

    // 3. Right string/note panel (only when active string/note/status/mode/A4 changes)
    const int curMatched = state.hasPitch && state.tuning.valid ? state.tuning.matchedStringIndex : -1;
    const int curMidi = state.hasPitch && state.tuning.valid ? state.tuning.targetMidi : -1;
    const TuningStatus curStatus = state.hasPitch && state.tuning.valid ? state.tuning.status : TuningStatus::Silent;
    if (state.mode != lastRightMode_ ||
        std::fabs(state.refA4Hz - lastRightRefA4_) > 0.05f ||
        state.lockedStringIndex != lastRightLocked_ ||
        curMatched != lastRightMatched_ ||
        curMidi != lastRightMidi_ ||
        curStatus != lastRightStatus_ ||
        state.hasPitch != lastRightHasPitch_) {
        drawRightPanel(state);
        rightCanvas_.pushSprite(&M5.Display, kRightX, kRightY);
        lastRightMode_ = state.mode;
        lastRightRefA4_ = state.refA4Hz;
        lastRightLocked_ = state.lockedStringIndex;
        lastRightMatched_ = curMatched;
        lastRightMidi_ = curMidi;
        lastRightStatus_ = curStatus;
        lastRightHasPitch_ = state.hasPitch;
    }

    // 4. Needle strip (clipped dirty push: ~2-5 ms per frame!)
    updateMeterStrip(state, fullRedraw);

    // 5. Center Medallion (only when note / octave / string badge / status / live state changes)
    const uint8_t curStrNum = state.hasPitch && state.tuning.valid ? state.tuning.matchedStringNumber : 0;
    if (fullRedraw ||
        state.hasPitch != lastMedHasPitch_ ||
        state.isLive != lastMedIsLive_ ||
        curMidi != lastMedMidi_ ||
        curStrNum != lastMedStrNum_ ||
        state.lockedStringIndex != lastMedLocked_ ||
        state.mode != lastMedMode_ ||
        curStatus != lastMedStatus_) {
        drawMedallion(state);
        medallionCanvas_.pushSprite(&M5.Display, kMainX + kMedBoxX, kMainY + kMedBoxY);
        lastMedHasPitch_ = state.hasPitch;
        lastMedIsLive_ = state.isLive;
        lastMedMidi_ = curMidi;
        lastMedStrNum_ = curStrNum;
        lastMedLocked_ = state.lockedStringIndex;
        lastMedMode_ = state.mode;
        lastMedStatus_ = curStatus;
    }

    // 6. Left & Right flank numeric readouts (throttled ~15 Hz so numbers stay legible & fast)
    if (fullRedraw || (nowMs - lastReadoutDrawMs_ >= 65)) {
        const int centsTenths = (state.hasPitch && state.tuning.valid)
                                    ? static_cast<int>(std::lround(state.tuning.cents * 10.0f))
                                    : -99999;
        const int freqTenths = (state.hasPitch && state.tuning.valid)
                                   ? static_cast<int>(std::lround(state.tuning.detectedHz * 10.0f))
                                   : -99999;
        const int targetTenths = (state.hasPitch && state.tuning.valid)
                                     ? static_cast<int>(std::lround(state.tuning.targetHz * 10.0f))
                                     : -99999;

        if (fullRedraw ||
            centsTenths != lastShownCentsTenths_ ||
            curStatus != lastReadoutStatus_ ||
            state.hasPitch != lastReadoutHasPitch_) {
            drawLeftReadout(state);
            leftReadoutCanvas_.pushSprite(&M5.Display, kMainX + kLeftReadoutX, kMainY + kReadoutY);
            lastShownCentsTenths_ = centsTenths;
        }

        if (fullRedraw ||
            freqTenths != lastShownFreqTenths_ ||
            targetTenths != lastShownTargetTenths_ ||
            state.hasPitch != lastReadoutHasPitch_) {
            drawRightReadout(state);
            rightReadoutCanvas_.pushSprite(&M5.Display, kMainX + kRightReadoutX, kMainY + kReadoutY);
            lastShownFreqTenths_ = freqTenths;
            lastShownTargetTenths_ = targetTenths;
        }

        lastReadoutStatus_ = curStatus;
        lastReadoutHasPitch_ = state.hasPitch;
        lastReadoutDrawMs_ = nowMs;
    }

    // 7. Mic input level bar (throttled ~25 Hz and only when segments/dB change)
    if (fullRedraw || (nowMs - lastLevelDrawMs_ >= 40)) {
        const int segs = static_cast<int>(std::lround(clampf(state.levelNormalized, 0.0f, 1.0f) * 48.0f));
        const int peakPx = static_cast<int>(clampf(state.peakLevel, 0.0f, 1.0f) * static_cast<float>(kLevelW - 12));
        const int dbInt = (state.rmsDb > -90.0f) ? static_cast<int>(std::lround(state.rmsDb)) : -99;
        if (fullRedraw ||
            segs != lastLevelSegs_ ||
            peakPx != lastLevelPeakPx_ ||
            dbInt != lastLevelDbInt_ ||
            std::fabs(state.noiseGateDb - lastLevelGateDb_) > 0.5f) {
            drawLevelBar(state);
            levelCanvas_.pushSprite(&M5.Display, kMainX + kLevelX, kMainY + kLevelY);
            lastLevelSegs_ = segs;
            lastLevelPeakPx_ = peakPx;
            lastLevelDbInt_ = dbInt;
            lastLevelGateDb_ = state.noiseGateDb;
        }
        lastLevelDrawMs_ = nowMs;
    }
}

void TunerUI::updateMeterStrip(const TunerViewState& state, bool forceFull) {
    const TuningStatus curStatus = state.hasPitch && state.tuning.valid ? state.tuning.status : TuningStatus::Silent;
    const bool statusChanged = (curStatus != lastDrawnNeedleStatus_) ||
                               (state.hasPitch != lastDrawnNeedleHasPitch_);
    const bool needleMoved = (std::fabs(needleCents_ - lastDrawnNeedleCents_) > 0.12f) ||
                             (std::fabs(needleAlpha_ - lastDrawnNeedleAlpha_) > 0.02f);

    if (!forceFull && !statusChanged && !needleMoved) {
        return;
    }

    // Restore clean pre-baked gauge background
    std::memcpy(meterCanvas_.getBuffer(), staticMeterCanvas_.getBuffer(), meterBufferBytes_);

    const float inTuneHalfDeg = (kInTuneCents / kMeterMaxCents) * kSweepDeg;
    if (state.hasPitch && curStatus == TuningStatus::InTune) {
        meterCanvas_.fillArc(kMeterLocalCx, kMeterLocalPivotY, kOuterR + 3, kInnerR - 3,
                             kCenterDeg - inTuneHalfDeg, kCenterDeg + inTuneHalfDeg,
                             c565(palette::kAccentGreen));
    }

    const float needleDeg = kCenterDeg + (needleCents_ / kMeterMaxCents) * kSweepDeg;
    const float needleRad = needleDeg * kDegToRad;
    const float cosN = std::cos(needleRad);
    const float sinN = std::sin(needleRad);

    // Active deviation highlight arc from 0 to needle position
    int32_t curMinX = kMeterLocalCx - 24;
    int32_t curMaxX = kMeterLocalCx + 24;
    if (state.hasPitch && state.tuning.valid) {
        const float a0 = std::min(kCenterDeg, needleDeg);
        const float a1 = std::max(kCenterDeg, needleDeg);
        if (a1 - a0 > 0.5f) {
            const uint16_t fillCol = blend565(palette::kBgPanel, statusAccentHex(state), needleAlpha_ * 0.85f);
            meterCanvas_.fillArc(kMeterLocalCx, kMeterLocalPivotY, kInnerR - 4, kInnerR - 11, a0, a1, fillCol);
        }
    }

    // Top in-tune indicator chevron
    const uint16_t chevCol = (state.hasPitch && curStatus == TuningStatus::InTune)
                                 ? c565(palette::kAccentGreen)
                                 : c565(palette::kBorderActive);
    meterCanvas_.fillTriangle(kMeterLocalCx, kMeterLocalPivotY - kOuterR - 4,
                              kMeterLocalCx - 9, kMeterLocalPivotY - kOuterR - 17,
                              kMeterLocalCx + 9, kMeterLocalPivotY - kOuterR - 17,
                              chevCol);

    // Needle starts from bottom of meter box (just above medallion) to outer arc
    const int32_t nx0 = kMeterLocalCx + static_cast<int32_t>(std::lround(cosN * 102.0f));
    const int32_t ny0 = kMeterLocalPivotY + static_cast<int32_t>(std::lround(sinN * 102.0f));
    const int32_t nx1 = kMeterLocalCx + static_cast<int32_t>(std::lround(cosN * static_cast<float>(kOuterR - 4)));
    const int32_t ny1 = kMeterLocalPivotY + static_cast<int32_t>(std::lround(sinN * static_cast<float>(kOuterR - 4)));

    const uint32_t accentHex = statusAccentHex(state);
    const uint16_t glowCol = blend565(palette::kBgPanel, accentHex, needleAlpha_ * 0.45f);
    const uint16_t coreCol = blend565(palette::kTextDim,
                                      (state.hasPitch ? palette::kNeedleWhite : palette::kTextSecondary),
                                      needleAlpha_);

    meterCanvas_.drawWideLine(nx0, ny0, nx1, ny1, 5.0f, glowCol);
    meterCanvas_.drawWideLine(nx0, ny0, nx1, ny1, 2.2f, coreCol);
    meterCanvas_.fillSmoothCircle(nx1, ny1, 5, blend565(palette::kTextDim, accentHex, needleAlpha_));

    curMinX = std::min({curMinX, nx0, nx1}) - 14;
    curMaxX = std::max({curMaxX, nx0, nx1}) + 14;
    curMinX = std::max<int32_t>(0, curMinX);
    curMaxX = std::min<int32_t>(kMeterBoxW - 1, curMaxX);

    // Push ONLY the horizontal dirty strip union(prev, curr) to M5.Display
    const int32_t pushX0 = forceFull ? 0 : std::min(curMinX, lastNeedleMinX_);
    const int32_t pushX1 = forceFull ? (kMeterBoxW - 1) : std::max(curMaxX, lastNeedleMaxX_);
    const int32_t pushW = pushX1 - pushX0 + 1;

    M5.Display.setClipRect(kMainX + kMeterBoxX + pushX0, kMainY + kMeterBoxY, pushW, kMeterBoxH);
    meterCanvas_.pushSprite(&M5.Display, kMainX + kMeterBoxX, kMainY + kMeterBoxY);
    M5.Display.clearClipRect();

    lastNeedleMinX_ = curMinX;
    lastNeedleMaxX_ = curMaxX;
    lastDrawnNeedleCents_ = needleCents_;
    lastDrawnNeedleAlpha_ = needleAlpha_;
    lastDrawnNeedleStatus_ = curStatus;
    lastDrawnNeedleHasPitch_ = state.hasPitch;
}

void TunerUI::drawMedallion(const TunerViewState& state) {
    constexpr int32_t cx = kMedSize / 2;
    constexpr int32_t cy = kMedSize / 2;
    constexpr int32_t kMedOuterR = 100;
    constexpr int32_t kMedInnerR = 92;

    medallionCanvas_.fillScreen(c565(palette::kBgPanel));

    const uint32_t accentHex = statusAccentHex(state);
    const uint32_t fillHex = (state.hasPitch && state.isLive && state.tuning.status == TuningStatus::InTune)
                                 ? palette::kAccentGreenDim
                                 : palette::kBgDeep;

    const float ringBlend = state.hasPitch ? (state.isLive ? 1.0f : 0.45f) : 0.15f;
    medallionCanvas_.fillSmoothCircle(cx, cy, kMedOuterR, blend565(palette::kBorderActive, accentHex, ringBlend));
    medallionCanvas_.fillSmoothCircle(cx, cy, kMedInnerR, c565(fillHex));

    if (!state.hasPitch || !state.tuning.valid) {
        medallionCanvas_.setTextDatum(middle_center);
        medallionCanvas_.setTextSize(1.0f);
        medallionCanvas_.setFont(&fonts::DejaVu40);
        medallionCanvas_.setTextColor(c565(palette::kTextDim));
        medallionCanvas_.drawString("--", cx, cy - 8);

        medallionCanvas_.setFont(&fonts::DejaVu18);
        medallionCanvas_.setTextColor(c565(palette::kTextDim));
        medallionCanvas_.drawString("PLAY A NOTE", cx, cy + 40);
        return;
    }

    const uint16_t noteColor = state.isLive
                                   ? c565(state.tuning.status == TuningStatus::InTune
                                              ? palette::kAccentGreen
                                              : palette::kTextPrimary)
                                   : c565(palette::kTextSecondary);

    const char* noteName = state.tuning.targetNoteName;
    const bool hasSharp = (noteName[1] == '#');

    medallionCanvas_.setTextDatum(middle_center);
    medallionCanvas_.setFont(&fonts::DejaVu72);
    medallionCanvas_.setTextSize(hasSharp ? 1.05f : 1.30f);
    medallionCanvas_.setTextColor(noteColor);
    medallionCanvas_.drawString(noteName, cx - (hasSharp ? 22 : 16), cy - 12);

    char octBuf[8];
    std::snprintf(octBuf, sizeof(octBuf), "%d", state.tuning.targetOctave);
    medallionCanvas_.setFont(&fonts::DejaVu40);
    medallionCanvas_.setTextSize(1.0f);
    medallionCanvas_.setTextColor(c565(accentHex));
    medallionCanvas_.drawString(octBuf, cx + (hasSharp ? 54 : 46), cy + 12);

    medallionCanvas_.setFont(&fonts::DejaVu18);
    medallionCanvas_.setTextColor(c565(palette::kTextSecondary));
    char badgeBuf[32];
    if (state.tuning.matchedStringNumber > 0) {
        if (state.mode == InstrumentMode::UkuleleLowG && state.tuning.matchedStringNumber == 4) {
            std::snprintf(badgeBuf, sizeof(badgeBuf), "STR 4 LOW-G");
        } else if (state.lockedStringIndex >= 0) {
            std::snprintf(badgeBuf, sizeof(badgeBuf), "LOCK STR %u", state.tuning.matchedStringNumber);
        } else {
            std::snprintf(badgeBuf, sizeof(badgeBuf), "STRING %u", state.tuning.matchedStringNumber);
        }
    } else {
        std::snprintf(badgeBuf, sizeof(badgeBuf), "CHROMATIC");
    }
    medallionCanvas_.drawString(badgeBuf, cx, cy + 54);
}

void TunerUI::drawLeftReadout(const TunerViewState& state) {
    const uint32_t accentHex = statusAccentHex(state);
    const uint32_t dimHex = statusDimHex(state);

    leftReadoutCanvas_.fillScreen(c565(palette::kBgPanel));
    leftReadoutCanvas_.fillRoundRect(0, 0, kReadoutW, kReadoutH, 14, c565(palette::kBgDeep));
    leftReadoutCanvas_.drawRoundRect(0, 0, kReadoutW, kReadoutH, 14,
                                     c565(state.hasPitch ? accentHex : palette::kBorderSubtle));

    leftReadoutCanvas_.fillRoundRect(18, 14, kReadoutW - 36, 38, 10, c565(dimHex));

    const char* statusText = "LISTENING";
    if (state.hasPitch && state.tuning.valid) {
        switch (state.tuning.status) {
            case TuningStatus::InTune:
                statusText = "IN TUNE";
                break;
            case TuningStatus::Flat:
                statusText = (state.tuning.cents < -50.0f) ? "<< TUNE UP" : "<  FLAT";
                break;
            case TuningStatus::Sharp:
                statusText = (state.tuning.cents > 50.0f) ? "TUNE DOWN >>" : "SHARP  >";
                break;
            default:
                break;
        }
    }

    leftReadoutCanvas_.setTextDatum(middle_center);
    leftReadoutCanvas_.setFont(&fonts::DejaVu24);
    leftReadoutCanvas_.setTextSize(1.0f);
    leftReadoutCanvas_.setTextColor(c565(state.hasPitch ? accentHex : palette::kTextDim));
    leftReadoutCanvas_.drawString(statusText, kReadoutW / 2, 33);

    char centsBuf[32];
    if (state.hasPitch && state.tuning.valid) {
        std::snprintf(centsBuf, sizeof(centsBuf), "%+.1f c", state.tuning.cents);
    } else {
        std::snprintf(centsBuf, sizeof(centsBuf), "--.- c");
    }
    leftReadoutCanvas_.setFont(&fonts::DejaVu40);
    leftReadoutCanvas_.setTextColor(c565(state.hasPitch ? palette::kTextPrimary : palette::kTextDim));
    leftReadoutCanvas_.drawString(centsBuf, kReadoutW / 2, 102);
}

void TunerUI::drawRightReadout(const TunerViewState& state) {
    rightReadoutCanvas_.fillScreen(c565(palette::kBgPanel));
    rightReadoutCanvas_.fillRoundRect(0, 0, kReadoutW, kReadoutH, 14, c565(palette::kBgDeep));
    rightReadoutCanvas_.drawRoundRect(0, 0, kReadoutW, kReadoutH, 14, c565(palette::kBorderSubtle));

    rightReadoutCanvas_.setTextDatum(middle_center);
    rightReadoutCanvas_.setTextSize(1.0f);
    rightReadoutCanvas_.setFont(&fonts::DejaVu18);
    rightReadoutCanvas_.setTextColor(c565(palette::kTextSecondary));
    rightReadoutCanvas_.drawString("FREQUENCY", kReadoutW / 2, 26);

    char freqBuf[32];
    if (state.hasPitch && state.tuning.valid) {
        std::snprintf(freqBuf, sizeof(freqBuf), "%.1f Hz", state.tuning.detectedHz);
    } else {
        std::snprintf(freqBuf, sizeof(freqBuf), "---.- Hz");
    }
    rightReadoutCanvas_.setFont(&fonts::DejaVu40);
    rightReadoutCanvas_.setTextColor(c565(state.hasPitch ? palette::kTextPrimary : palette::kTextDim));
    rightReadoutCanvas_.drawString(freqBuf, kReadoutW / 2, 78);

    char targetBuf[40];
    if (state.hasPitch && state.tuning.valid) {
        std::snprintf(targetBuf, sizeof(targetBuf), "TARGET  %.1f Hz", state.tuning.targetHz);
    } else {
        std::snprintf(targetBuf, sizeof(targetBuf), "TARGET  ---.- Hz");
    }
    rightReadoutCanvas_.setFont(&fonts::DejaVu18);
    rightReadoutCanvas_.setTextColor(c565(palette::kTextSecondary));
    rightReadoutCanvas_.drawString(targetBuf, kReadoutW / 2, 124);
}

void TunerUI::drawLevelBar(const TunerViewState& state) {
    constexpr int32_t barY = 18;
    constexpr int32_t barH = 18;

    levelCanvas_.fillScreen(c565(palette::kBgPanel));

    levelCanvas_.setTextDatum(bottom_left);
    levelCanvas_.setFont(&fonts::DejaVu12);
    levelCanvas_.setTextColor(c565(palette::kTextSecondary));
    levelCanvas_.drawString("MIC INPUT LEVEL", 0, barY - 4);

    char dbBuf[32];
    if (state.rmsDb > -90.0f) {
        std::snprintf(dbBuf, sizeof(dbBuf), "%.0f dB  (GATE %.0f dB)", state.rmsDb, state.noiseGateDb);
    } else {
        std::snprintf(dbBuf, sizeof(dbBuf), "-inf dB  (GATE %.0f dB)", state.noiseGateDb);
    }
    levelCanvas_.setTextDatum(bottom_right);
    levelCanvas_.drawString(dbBuf, kLevelW, barY - 4);

    levelCanvas_.fillRoundRect(0, barY, kLevelW, barH, 6, c565(palette::kBgDeep));
    levelCanvas_.drawRoundRect(0, barY, kLevelW, barH, 6, c565(palette::kBorderSubtle));

    constexpr int32_t kSegments = 48;
    const int32_t segGap = 3;
    const int32_t innerW = kLevelW - 8;
    const float segW = static_cast<float>(innerW - (kSegments - 1) * segGap) / static_cast<float>(kSegments);
    const int32_t activeSegs = static_cast<int32_t>(std::lround(clampf(state.levelNormalized, 0.0f, 1.0f) * kSegments));

    for (int32_t i = 0; i < kSegments; ++i) {
        const int32_t sx = 4 + static_cast<int32_t>(std::lround(i * (segW + segGap)));
        const int32_t sw = std::max<int32_t>(2, static_cast<int32_t>(segW));
        const float ratio = static_cast<float>(i) / static_cast<float>(kSegments);

        uint32_t segHex = palette::kBgPanelLight;
        if (i < activeSegs) {
            if (ratio < 0.65f) {
                segHex = palette::kAccentGreen;
            } else if (ratio < 0.85f) {
                segHex = palette::kAccentAmber;
            } else {
                segHex = palette::kAccentRed;
            }
        }
        levelCanvas_.fillRect(sx, barY + 3, sw, barH - 6, c565(segHex));
    }

    if (state.peakLevel > 0.02f) {
        const int32_t peakX = 4 + static_cast<int32_t>(clampf(state.peakLevel, 0.0f, 1.0f) * (innerW - 4));
        levelCanvas_.fillRect(peakX, barY + 2, 4, barH - 4, c565(palette::kNeedleWhite));
    }

    const float gateNorm = clampf((state.noiseGateDb + 60.0f) / 54.0f, 0.0f, 1.0f);
    const int32_t gateX = 4 + static_cast<int32_t>(gateNorm * innerW);
    levelCanvas_.drawFastVLine(gateX, barY - 2, barH + 4, c565(palette::kAccentCyan));
}

void TunerUI::drawHeader(const TunerViewState& state) {
    const InstrumentPreset& preset = getInstrumentPreset(state.mode);

    headerCanvas_.fillScreen(c565(palette::kBgPanel));
    headerCanvas_.drawFastHLine(0, kHeaderH - 1, kScreenWidth, c565(palette::kBorderSubtle));

    headerCanvas_.setTextDatum(middle_left);
    headerCanvas_.setFont(&fonts::Orbitron_Light_24);
    headerCanvas_.setTextSize(1.0f);
    headerCanvas_.setTextColor(c565(palette::kAccentCyan));
    headerCanvas_.drawString("TAB5", 26, 26);

    headerCanvas_.setTextColor(c565(palette::kTextPrimary));
    headerCanvas_.drawString("TUNER", 116, 26);

    headerCanvas_.setFont(&fonts::DejaVu18);
    headerCanvas_.setTextColor(c565(palette::kTextSecondary));
    char subBuf[96];
    std::snprintf(subBuf, sizeof(subBuf), "%s   |   %s", preset.name, preset.subtitle);
    headerCanvas_.drawString(subBuf, 28, 56);

    headerCanvas_.fillRoundRect(kRefPillX, kRefPillY, kRefPillW, kRefPillH, 12, c565(palette::kBgDeep));
    headerCanvas_.drawRoundRect(kRefPillX, kRefPillY, kRefPillW, kRefPillH, 12, c565(palette::kBorderSubtle));

    headerCanvas_.setTextDatum(middle_left);
    headerCanvas_.setFont(&fonts::DejaVu18);
    headerCanvas_.setTextColor(c565(palette::kTextSecondary));
    headerCanvas_.drawString("A4", kRefPillX + 18, kRefPillY + kRefPillH / 2);

    const bool canDec = state.refA4Hz > kMinRefA4Hz + 0.1f;
    headerCanvas_.fillRoundRect(kRefMinusX, kRefMinusY, kRefMinusW, kRefMinusH, 8, c565(palette::kBgPanelLight));
    headerCanvas_.drawRoundRect(kRefMinusX, kRefMinusY, kRefMinusW, kRefMinusH, 8,
                                c565(canDec ? palette::kBorderActive : palette::kBorderSubtle));
    headerCanvas_.setTextDatum(middle_center);
    headerCanvas_.setFont(&fonts::DejaVu24);
    headerCanvas_.setTextColor(c565(canDec ? palette::kTextPrimary : palette::kTextDim));
    headerCanvas_.drawString("-", kRefMinusX + kRefMinusW / 2, kRefMinusY + kRefMinusH / 2 - 1);

    char refBuf[24];
    std::snprintf(refBuf, sizeof(refBuf), "%d Hz", static_cast<int>(std::lround(state.refA4Hz)));
    headerCanvas_.setFont(&fonts::DejaVu24);
    headerCanvas_.setTextColor(c565(palette::kTextPrimary));
    headerCanvas_.drawString(refBuf, (kRefMinusX + kRefMinusW + kRefPlusX) / 2, kRefPillY + kRefPillH / 2);

    const bool canInc = state.refA4Hz < kMaxRefA4Hz - 0.1f;
    headerCanvas_.fillRoundRect(kRefPlusX, kRefPlusY, kRefPlusW, kRefPlusH, 8, c565(palette::kBgPanelLight));
    headerCanvas_.drawRoundRect(kRefPlusX, kRefPlusY, kRefPlusW, kRefPlusH, 8,
                                c565(canInc ? palette::kBorderActive : palette::kBorderSubtle));
    headerCanvas_.setTextColor(c565(canInc ? palette::kTextPrimary : palette::kTextDim));
    headerCanvas_.drawString("+", kRefPlusX + kRefPlusW / 2, kRefPlusY + kRefPlusH / 2 - 1);

    headerCanvas_.fillRoundRect(kSensBtnX, kSensBtnY, kSensBtnW, kSensBtnH, 12, c565(palette::kBgPanelLight));
    headerCanvas_.drawRoundRect(kSensBtnX, kSensBtnY, kSensBtnW, kSensBtnH, 12, c565(palette::kBorderActive));
    headerCanvas_.setFont(&fonts::DejaVu18);
    headerCanvas_.setTextColor(c565(palette::kTextPrimary));
    headerCanvas_.drawString(sensitivityLabel(state.sensitivity),
                             kSensBtnX + kSensBtnW / 2, kSensBtnY + kSensBtnH / 2);

    headerCanvas_.fillRoundRect(kFlipBtnX, kFlipBtnY, kFlipBtnW, kFlipBtnH, 12, c565(palette::kBgPanelLight));
    headerCanvas_.drawRoundRect(kFlipBtnX, kFlipBtnY, kFlipBtnW, kFlipBtnH, 12, c565(palette::kBorderActive));
    headerCanvas_.setFont(&fonts::DejaVu18);
    headerCanvas_.setTextColor(c565(palette::kTextSecondary));
    headerCanvas_.drawString("180", kFlipBtnX + kFlipBtnW / 2, kFlipBtnY + kFlipBtnH / 2);
}

void TunerUI::drawRightPanel(const TunerViewState& state) {
    const InstrumentPreset& preset = getInstrumentPreset(state.mode);

    rightCanvas_.fillScreen(c565(palette::kBgDeep));
    rightCanvas_.fillRoundRect(0, 0, kRightW, kRightH, 20, c565(palette::kBgPanel));
    rightCanvas_.drawRoundRect(0, 0, kRightW, kRightH, 20, c565(palette::kBorderSubtle));

    rightCanvas_.setTextDatum(middle_left);
    rightCanvas_.setFont(&fonts::DejaVu24);
    rightCanvas_.setTextSize(1.0f);
    rightCanvas_.setTextColor(c565(palette::kTextPrimary));
    rightCanvas_.drawString(preset.stringCount > 0 ? "STRINGS" : "NOTES", 20, 33);

    if (preset.stringCount == 0) {
        static constexpr const char* kNotes[12] = {
            "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
        };
        const int32_t gridX = 16;
        const int32_t gridY = 72;
        const int32_t gap = 10;
        const int32_t cellW = (kRightW - 32 - 2 * gap) / 3;
        const int32_t cellH = (kRightH - 92 - 3 * gap) / 4;

        int activeSemitone = -1;
        if (state.hasPitch && state.tuning.valid) {
            activeSemitone = state.tuning.targetMidi % 12;
            if (activeSemitone < 0) activeSemitone += 12;
        }

        const uint32_t accentHex = statusAccentHex(state);
        const uint32_t dimHex = statusDimHex(state);

        rightCanvas_.setTextDatum(middle_center);
        rightCanvas_.setFont(&fonts::DejaVu24);

        for (int i = 0; i < 12; ++i) {
            const int col = i % 3;
            const int row = i / 3;
            const int32_t x = gridX + col * (cellW + gap);
            const int32_t y = gridY + row * (cellH + gap);
            const bool isActive = (i == activeSemitone);

            rightCanvas_.fillRoundRect(x, y, cellW, cellH, 12,
                                       c565(isActive ? dimHex : palette::kBgDeep));
            rightCanvas_.drawRoundRect(x, y, cellW, cellH, 12,
                                       c565(isActive ? accentHex : palette::kBorderSubtle));
            rightCanvas_.setTextColor(c565(isActive ? accentHex : palette::kTextSecondary));
            rightCanvas_.drawString(kNotes[i], x + cellW / 2, y + cellH / 2);
        }
        return;
    }

    const int32_t autoLx = kAutoBtnX - kRightX;
    const int32_t autoLy = kAutoBtnY - kRightY;
    const bool isAuto = (state.lockedStringIndex < 0);
    rightCanvas_.fillRoundRect(autoLx, autoLy, kAutoBtnW, kAutoBtnH, 10,
                               c565(isAuto ? palette::kAccentCyanDim : palette::kBgPanelLight));
    rightCanvas_.drawRoundRect(autoLx, autoLy, kAutoBtnW, kAutoBtnH, 10,
                               c565(isAuto ? palette::kAccentCyan : palette::kBorderActive));
    rightCanvas_.setTextDatum(middle_center);
    rightCanvas_.setFont(&fonts::DejaVu18);
    rightCanvas_.setTextColor(c565(isAuto ? palette::kAccentCyan : palette::kTextPrimary));
    rightCanvas_.drawString(isAuto ? "AUTO" : "UNLOCK", autoLx + kAutoBtnW / 2, autoLy + kAutoBtnH / 2);

    const uint32_t statusHex = statusAccentHex(state);
    const uint32_t statusBgHex = statusDimHex(state);

    for (size_t i = 0; i < preset.stringCount; ++i) {
        const Rect sr = getStringCardRect(i, preset.stringCount);
        const int32_t rx = sr.x - kRightX;
        const int32_t ry = sr.y - kRightY;
        const StringSpec& str = preset.strings[i];
        const bool isLocked = (state.lockedStringIndex == static_cast<int>(i));
        const bool isMatched = state.hasPitch && state.tuning.valid &&
                               (state.tuning.matchedStringIndex == static_cast<int>(i));

        uint32_t cardBg = palette::kBgDeep;
        uint32_t cardBorder = palette::kBorderSubtle;
        uint32_t badgeBg = palette::kBgPanelLight;
        uint32_t badgeText = palette::kTextSecondary;

        if (isMatched) {
            cardBg = statusBgHex;
            cardBorder = statusHex;
            badgeBg = statusHex;
            badgeText = palette::kBgDeep;
        } else if (isLocked) {
            cardBg = palette::kAccentCyanDim;
            cardBorder = palette::kAccentCyan;
            badgeBg = palette::kAccentCyan;
            badgeText = palette::kBgDeep;
        }

        rightCanvas_.fillRoundRect(rx, ry, sr.w, sr.h, 12, c565(cardBg));
        rightCanvas_.drawRoundRect(rx, ry, sr.w, sr.h, 12, c565(cardBorder));

        const int32_t cy = ry + sr.h / 2;
        const int32_t badgeR = (preset.stringCount > 4) ? 18 : 22;
        const int32_t badgeCx = rx + 14 + badgeR;
        rightCanvas_.fillSmoothCircle(badgeCx, cy, badgeR, c565(badgeBg));

        char numBuf[4];
        std::snprintf(numBuf, sizeof(numBuf), "%u", str.stringNumber);
        rightCanvas_.setTextDatum(middle_center);
        rightCanvas_.setFont(&fonts::DejaVu18);
        rightCanvas_.setTextColor(c565(badgeText));
        rightCanvas_.drawString(numBuf, badgeCx, cy);

        rightCanvas_.setTextDatum(middle_left);
        rightCanvas_.setFont(preset.stringCount > 4 ? &fonts::DejaVu24 : &fonts::DejaVu40);
        rightCanvas_.setTextColor(c565((isMatched || isLocked) ? palette::kTextPrimary : palette::kTextSecondary));
        rightCanvas_.drawString(str.label, badgeCx + badgeR + 14, cy);

        const float strHz = midiToFrequency(static_cast<float>(str.midiNote), state.refA4Hz);
        char hzBuf[20];
        std::snprintf(hzBuf, sizeof(hzBuf), "%.1f Hz", strHz);

        const bool isLowGString = (state.mode == InstrumentMode::UkuleleLowG && str.stringNumber == 4);
        rightCanvas_.setTextDatum(middle_right);
        rightCanvas_.setFont(&fonts::DejaVu18);
        rightCanvas_.setTextColor(c565(palette::kTextSecondary));
        rightCanvas_.drawString(hzBuf, rx + sr.w - 14, (isLowGString || isLocked) ? (cy - 10) : cy);

        if (isLocked) {
            rightCanvas_.setFont(&fonts::DejaVu12);
            rightCanvas_.setTextColor(c565(palette::kAccentCyan));
            rightCanvas_.drawString("LOCKED", rx + sr.w - 14, cy + 14);
        } else if (isLowGString) {
            rightCanvas_.setFont(&fonts::DejaVu12);
            rightCanvas_.setTextColor(c565(palette::kAccentCyan));
            rightCanvas_.drawString("LOW-G", rx + sr.w - 14, cy + 14);
        }
    }
}

void TunerUI::drawBottomModeBar(const TunerViewState& state) {
    static constexpr const char* kSubLabels[] = {
        "All 12 Notes",
        "E A D G B E",
        "E A D G",
        "G4 C4 E4 A4",
        "G3 C4 E4 A4",
    };

    bottomCanvas_.fillScreen(c565(palette::kBgDeep));

    const size_t count = static_cast<size_t>(InstrumentMode::Count);
    for (size_t i = 0; i < count; ++i) {
        const InstrumentMode mode = static_cast<InstrumentMode>(i);
        const InstrumentPreset& preset = getInstrumentPreset(mode);
        const Rect sr = getModeTabRect(i);
        const int32_t rx = sr.x;
        const int32_t ry = sr.y - kBottomCanvasY;
        const bool active = (mode == state.mode);

        bottomCanvas_.fillRoundRect(rx, ry, sr.w, sr.h, 14,
                                    c565(active ? palette::kAccentCyanDim : palette::kBgPanel));
        bottomCanvas_.drawRoundRect(rx, ry, sr.w, sr.h, 14,
                                    c565(active ? palette::kAccentCyan : palette::kBorderSubtle));

        if (active) {
            bottomCanvas_.fillRoundRect(rx + 28, ry + 4, sr.w - 56, 4, 2, c565(palette::kAccentCyan));
        }

        bottomCanvas_.setTextDatum(middle_center);
        bottomCanvas_.setFont(&fonts::DejaVu24);
        bottomCanvas_.setTextSize(1.0f);
        bottomCanvas_.setTextColor(c565(active ? palette::kTextPrimary : palette::kTextSecondary));
        bottomCanvas_.drawString(preset.shortName, rx + sr.w / 2, ry + 32);

        bottomCanvas_.setFont(&fonts::DejaVu12);
        bottomCanvas_.setTextColor(c565(active ? palette::kAccentCyan : palette::kTextDim));
        bottomCanvas_.drawString(kSubLabels[i], rx + sr.w / 2, ry + 58);
    }
}

UIAction TunerUI::handleTouch(int32_t x, int32_t y, const TunerViewState& state) const {
    UIAction action;

    const Rect refMinus{kRefMinusX - 8, kRefMinusY - 6, kRefMinusW + 16, kRefMinusH + 12};
    if (refMinus.contains(x, y)) {
        action.refA4Delta = -1;
        return action;
    }

    const Rect refPlus{kRefPlusX - 8, kRefPlusY - 6, kRefPlusW + 16, kRefPlusH + 12};
    if (refPlus.contains(x, y)) {
        action.refA4Delta = +1;
        return action;
    }

    const Rect sensBtn{kSensBtnX, kSensBtnY, kSensBtnW, kSensBtnH};
    if (sensBtn.contains(x, y)) {
        action.cycleSensitivity = true;
        return action;
    }

    const Rect flipBtn{kFlipBtnX, kFlipBtnY, kFlipBtnW, kFlipBtnH};
    if (flipBtn.contains(x, y)) {
        action.flipDisplay = true;
        return action;
    }

    const size_t modeCount = static_cast<size_t>(InstrumentMode::Count);
    for (size_t i = 0; i < modeCount; ++i) {
        if (getModeTabRect(i).contains(x, y)) {
            action.modeChanged = true;
            action.newMode = static_cast<InstrumentMode>(i);
            return action;
        }
    }

    const InstrumentPreset& preset = getInstrumentPreset(state.mode);
    if (preset.stringCount > 0) {
        const Rect autoBtn{kAutoBtnX - 6, kAutoBtnY - 6, kAutoBtnW + 12, kAutoBtnH + 12};
        if (autoBtn.contains(x, y)) {
            action.toggleStringLock = true;
            action.clickedStringIndex = -1;
            return action;
        }

        for (size_t i = 0; i < preset.stringCount; ++i) {
            if (getStringCardRect(i, preset.stringCount).contains(x, y)) {
                action.toggleStringLock = true;
                action.clickedStringIndex = static_cast<int>(i);
                return action;
            }
        }
    }

    return action;
}

} // namespace tuner
