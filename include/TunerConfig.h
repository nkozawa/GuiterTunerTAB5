#pragma once

#include <cstddef>
#include <cstdint>

namespace tuner {

// ============================================================================
// Display geometry (M5Stack Tab5 Landscape)
// ============================================================================
constexpr int32_t kScreenWidth = 1280;
constexpr int32_t kScreenHeight = 720;

// ============================================================================
// Audio & DSP parameters
// ============================================================================
// 16 kHz is natively supported by Tab5's ES7210 ADC via M5Unified.
// Window of 1024 samples = 64 ms (fast response + > 1.6 periods overlap at Bass E1 41.2 Hz).
// Hop of 256 samples = 16 ms (~62.5 Hz pitch update rate).
constexpr uint32_t kSampleRate = 16000;
constexpr size_t kAnalysisWindow = 1024;
constexpr size_t kHopSize = 256;

// Supported fundamental frequency range (Hz):
// Covers 5-string bass B0 (~30.9 Hz) / 4-string bass E1 (41.2 Hz)
// up through Ukulele High-G A4 (440 Hz) and upper frets/harmonics.
constexpr float kMinFrequencyHz = 30.0f;
constexpr float kMaxFrequencyHz = 1100.0f;

// Noise gate & clarity thresholds
constexpr float kDefaultNoiseGateDb = -52.0f;  // dBFS below which audio is treated as silence
constexpr float kMinClarity = 0.72f;           // Minimum NSDF peak clarity to accept pitch
constexpr float kMpmPeakThresholdRatio = 0.88f;// MPM key-maximum relative threshold

// Tuning tolerance (cents)
constexpr float kInTuneCents = 3.0f;           // |cents| <= 3.0 -> IN TUNE (green)
constexpr float kNearTuneCents = 12.0f;        // |cents| <= 12.0 -> close (amber)
constexpr float kMeterMaxCents = 50.0f;        // Full-scale deflection on analog meter

// Reference pitch bounds (Hz)
constexpr float kDefaultRefA4Hz = 440.0f;
constexpr float kMinRefA4Hz = 430.0f;
constexpr float kMaxRefA4Hz = 450.0f;

// Note hold duration after signal fades below noise gate (ms)
constexpr uint32_t kHoldDurationMs = 1500;

// ============================================================================
// Modern Dark Color Palette (24-bit RGB888, converted via M5Canvas::color565)
// ============================================================================
namespace palette {
constexpr uint32_t kBgDeep         = 0x0B0E14; // Deep obsidian canvas background
constexpr uint32_t kBgPanel        = 0x131922; // Elevated dark card surface
constexpr uint32_t kBgPanelLight   = 0x1C2533; // Hover / button surface
constexpr uint32_t kBorderSubtle   = 0x283447; // Subtle hairline dividers
constexpr uint32_t kBorderActive   = 0x3F5370; // Emphasized card border

constexpr uint32_t kTextPrimary    = 0xF3F6FC; // Crisp off-white
constexpr uint32_t kTextSecondary  = 0x8B9BB4; // Muted cool slate
constexpr uint32_t kTextDim        = 0x4E5D75; // Inactive / dim captions

constexpr uint32_t kAccentGreen    = 0x00E676; // Neon emerald (IN TUNE)
constexpr uint32_t kAccentGreenDim = 0x0B3D24; // Subtle emerald glow fill
constexpr uint32_t kAccentAmber    = 0xFFB300; // Warm amber (FLAT / NEAR)
constexpr uint32_t kAccentAmberDim = 0x422F05; // Subtle amber glow fill
constexpr uint32_t kAccentRed      = 0xFF4757; // High-contrast coral red (SHARP)
constexpr uint32_t kAccentRedDim   = 0x45121A; // Subtle red glow fill
constexpr uint32_t kAccentCyan     = 0x29B6F6; // Cool cyan (Active mode / UI accent)
constexpr uint32_t kAccentCyanDim  = 0x0E2F44; // Subtle cyan pill fill
constexpr uint32_t kNeedleWhite    = 0xFFFFFF; // Needle core highlight
} // namespace palette

} // namespace tuner
