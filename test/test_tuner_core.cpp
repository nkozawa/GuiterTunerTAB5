#include "PitchDetector.h"
#include "TunerConfig.h"
#include "TunerMusic.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

using namespace tuner;

constexpr double kPi = 3.14159265358979323846;

int gFailures = 0;

void expectTrue(bool cond, const char* msg) {
    if (!cond) {
        std::fprintf(stderr, "[FAIL] %s\n", msg);
        ++gFailures;
    }
}

void expectNear(double actual, double expected, double tol, const char* msg) {
    if (std::fabs(actual - expected) > tol) {
        std::fprintf(stderr, "[FAIL] %s: actual=%.4f expected=%.4f (tol=%.4f)\n",
                     msg, actual, expected, tol);
        ++gFailures;
    }
}

double centsError(double detectedHz, double expectedHz) {
    return 1200.0 * std::log2(detectedHz / expectedHz);
}

// Synthesize a realistic plucked-string waveform with harmonics and optional DC bias / noise.
std::vector<int16_t> synthStringWave(double freqHz,
                                     uint32_t sampleRate,
                                     size_t count,
                                     const std::vector<double>& harmonicAmps,
                                     double amplitude = 0.55,
                                     double dcOffset = 0.0,
                                     double noiseAmp = 0.0) {
    std::vector<int16_t> buf(count, 0);
    uint32_t rng = 0x12345678u;

    double ampSum = 0.0;
    for (double a : harmonicAmps) ampSum += a;
    if (ampSum <= 0.0) ampSum = 1.0;

    for (size_t i = 0; i < count; ++i) {
        const double t = static_cast<double>(i) / static_cast<double>(sampleRate);
        double sample = 0.0;
        for (size_t h = 0; h < harmonicAmps.size(); ++h) {
            const double harmNum = static_cast<double>(h + 1);
            // Slight phase variation per harmonic like a real string
            const double phase = 0.35 * static_cast<double>(h);
            sample += harmonicAmps[h] * std::sin(2.0 * kPi * freqHz * harmNum * t + phase);
        }
        sample = (sample / ampSum) * amplitude + dcOffset;

        if (noiseAmp > 0.0) {
            // Simple deterministic LCG white noise in [-1, 1]
            rng = rng * 1664525u + 1013904223u;
            const double n = (static_cast<double>(rng & 0xFFFFu) / 32767.5) - 1.0;
            sample += n * noiseAmp;
        }

        if (sample > 0.99) sample = 0.99;
        if (sample < -0.99) sample = -0.99;
        buf[i] = static_cast<int16_t>(std::lround(sample * 32767.0));
    }
    return buf;
}

void testMusicTheoryAndPresets() {
    std::printf("Running testMusicTheoryAndPresets...\n");

    // Standard A4 = 440 Hz
    expectNear(midiToFrequency(69.0f, 440.0f), 440.0, 1e-4, "A4=440Hz");
    expectNear(midiToFrequency(40.0f, 440.0f), 82.4069, 1e-3, "Guitar E2");
    expectNear(midiToFrequency(28.0f, 440.0f), 41.2034, 1e-3, "Bass E1");
    expectNear(midiToFrequency(67.0f, 440.0f), 391.9954, 1e-3, "Ukulele High-G G4");
    expectNear(midiToFrequency(55.0f, 440.0f), 195.9977, 1e-3, "Ukulele Low-G G3");

    // Reference pitch A4 = 442 Hz
    expectNear(midiToFrequency(69.0f, 442.0f), 442.0, 1e-4, "A4=442Hz");
    expectNear(frequencyToMidi(442.0f, 442.0f), 69.0, 1e-4, "Freq->MIDI A4=442Hz");

    // Guitar preset auto-matching
    {
        const auto res = evaluatePitch(82.4069f, InstrumentMode::Guitar, 440.0f);
        expectTrue(res.valid, "Guitar E2 valid");
        expectTrue(res.matchedStringNumber == 6, "Guitar E2 matched string 6");
        expectTrue(std::strcmp(res.targetNoteName, "E") == 0 && res.targetOctave == 2, "Guitar E2 label");
        expectTrue(res.status == TuningStatus::InTune, "Guitar E2 in tune");
        expectNear(res.cents, 0.0, 0.05, "Guitar E2 cents");
    }

    // Bass preset auto-matching
    {
        const auto res = evaluatePitch(41.2034f, InstrumentMode::Bass, 440.0f);
        expectTrue(res.valid && res.matchedStringNumber == 4, "Bass E1 matched string 4");
        expectTrue(res.status == TuningStatus::InTune, "Bass E1 in tune");
    }

    // Ukulele High-G vs Low-G disambiguation
    {
        const auto hiG = evaluatePitch(391.9954f, InstrumentMode::UkuleleHighG, 440.0f);
        expectTrue(hiG.matchedStringNumber == 4 && hiG.targetOctave == 4, "Uke High-G matches 4th string G4");
        expectTrue(hiG.status == TuningStatus::InTune, "Uke High-G in tune");

        const auto loG = evaluatePitch(195.9977f, InstrumentMode::UkuleleLowG, 440.0f);
        expectTrue(loG.matchedStringNumber == 4 && loG.targetOctave == 3, "Uke Low-G matches 4th string G3");
        expectTrue(loG.status == TuningStatus::InTune, "Uke Low-G in tune");
    }

    // Manual string lock: severely detuned 6th string (C#2, 3 semitones flat of E2)
    {
        const float cs2 = midiToFrequency(37.0f, 440.0f);
        const auto locked = evaluatePitch(cs2, InstrumentMode::Guitar, 440.0f, 0); // index 0 = 6th string E2
        expectTrue(locked.matchedStringNumber == 6, "Locked to string 6");
        expectNear(locked.cents, -300.0, 0.2, "Locked string reports -300 cents");
        expectTrue(locked.status == TuningStatus::Flat, "Locked string is Flat");
    }

    // Chromatic mode: A#3 +15 cents
    {
        const float freq = midiToFrequency(58.15f, 440.0f);
        const auto chr = evaluatePitch(freq, InstrumentMode::Chromatic, 440.0f);
        expectTrue(chr.matchedStringIndex == -1, "Chromatic has no string index");
        expectTrue(std::strcmp(chr.targetNoteName, "A#") == 0 && chr.targetOctave == 3, "Chromatic A#3");
        expectNear(chr.cents, 15.0, 0.1, "Chromatic +15 cents");
        expectTrue(chr.status == TuningStatus::Sharp, "Chromatic Sharp");
    }
}

void testPitchDetectorAllInstruments() {
    std::printf("Running testPitchDetectorAllInstruments...\n");

    PitchDetector detector(kSampleRate, kAnalysisWindow, kMinFrequencyHz, kMaxFrequencyHz);

    struct TestCase {
        const char* name;
        double freqHz;
        std::vector<double> harmonics;
        double maxCentError;
    };

    const std::vector<TestCase> cases = {
        // Bass 4-string (including weak-fundamental acoustic/electric bass!)
        {"Bass E1 (weak fundamental)", 41.2034, {0.25, 1.00, 0.65, 0.40, 0.20}, 1.0},
        {"Bass A1 (rich harmonics)",   55.0000, {0.45, 1.00, 0.55, 0.30},       1.0},
        {"Bass D2",                    73.4162, {0.60, 0.90, 0.50, 0.25},       1.0},
        {"Bass G2",                    97.9989, {0.75, 0.85, 0.45, 0.20},       1.0},

        // Guitar 6-string standard
        {"Guitar E2",                  82.4069, {0.50, 1.00, 0.60, 0.35, 0.15}, 0.8},
        {"Guitar A2",                 110.0000, {0.70, 0.90, 0.45, 0.25},       0.8},
        {"Guitar D3",                 146.8324, {0.85, 0.70, 0.40, 0.20},       0.8},
        {"Guitar G3",                 195.9977, {0.90, 0.60, 0.30, 0.15},       0.8},
        {"Guitar B3",                 246.9417, {0.95, 0.55, 0.25, 0.10},       0.8},
        {"Guitar E4",                 329.6276, {1.00, 0.50, 0.20, 0.10},       0.8},

        // Ukulele Low-G & High-G
        {"Ukulele Low-G (G3)",        195.9977, {0.75, 0.85, 0.40, 0.20},       0.8},
        {"Ukulele C4",                261.6256, {1.00, 0.60, 0.25, 0.10},       0.8},
        {"Ukulele High-G (G4)",       391.9954, {1.00, 0.45, 0.20, 0.10},       0.8},
        {"Ukulele A4",                440.0000, {1.00, 0.40, 0.15, 0.08},       0.8},

        // Slightly detuned cases (+18c and -15c)
        {"Guitar A2 -15c",            110.0 * std::pow(2.0, -15.0 / 1200.0), {0.7, 0.9, 0.4}, 0.8},
        {"Ukulele A4 +18c",           440.0 * std::pow(2.0, +18.0 / 1200.0), {1.0, 0.4, 0.2}, 0.8},
    };

    for (const auto& tc : cases) {
        // Include slight ambient noise and DC offset to mirror real mic input
        const auto pcm = synthStringWave(tc.freqHz, kSampleRate, kAnalysisWindow,
                                         tc.harmonics, 0.45, 0.08, 0.005);
        const auto res = detector.analyzeFrame(pcm.data(), pcm.size());
        const double err = res.detected ? centsError(res.frequencyHz, tc.freqHz) : 9999.0;

        std::printf("  %-28s target=%7.2f Hz -> det=%7.2f Hz  err=%+6.2f c  clarity=%.3f  dB=%5.1f\n",
                    tc.name, tc.freqHz, res.frequencyHz, err, res.clarity, res.rmsDb);

        expectTrue(res.detected, tc.name);
        expectNear(err, 0.0, tc.maxCentError, tc.name);
        expectTrue(res.clarity >= kMinClarity, tc.name);
    }
}

void testNoiseGateAndTracker() {
    std::printf("Running testNoiseGateAndTracker...\n");

    PitchDetector detector(kSampleRate, kAnalysisWindow, kMinFrequencyHz, kMaxFrequencyHz);

    // Silence must not trigger detection
    std::vector<int16_t> silence(kAnalysisWindow, 0);
    const auto silRes = detector.analyzeFrame(silence.data(), silence.size());
    expectTrue(!silRes.detected, "Silence rejected");
    expectTrue(silRes.rmsDb < -80.0f, "Silence dB very low");

    // Low white noise below gate must not trigger detection
    const auto quietNoise = synthStringWave(440.0, kSampleRate, kAnalysisWindow,
                                            {0.0}, 0.0, 0.0, 0.0005);
    const auto noiseRes = detector.analyzeFrame(quietNoise.data(), quietNoise.size());
    expectTrue(!noiseRes.detected, "Quiet noise rejected");

    // PitchTracker outlier rejection, fast responsiveness & hold behavior
    PitchTracker tracker;
    PitchFrameResult goodA4{true, 440.0f, 0.96f, -20.0f, 0.7f};
    PitchFrameResult glitchOctave{true, 880.0f, 0.80f, -20.0f, 0.7f};
    PitchFrameResult cleanE4{true, 329.63f, 0.95f, -20.0f, 0.7f};
    PitchFrameResult silentFrame{false, 0.0f, 0.0f, -90.0f, 0.0f};

    tracker.update(goodA4, 100);
    tracker.update(goodA4, 116);
    tracker.update(goodA4, 132);
    expectNear(tracker.smoothedFrequencyHz(), 440.0, 0.5, "Tracker locked onto 440 Hz");

    // Single-frame lower-clarity octave glitch must be rejected
    tracker.update(glitchOctave, 148);
    expectNear(tracker.smoothedFrequencyHz(), 440.0, 1.0, "Single-frame glitch ignored");

    // High-clarity deliberate string switch snaps immediately
    tracker.update(cleanE4, 164);
    expectNear(tracker.smoothedFrequencyHz(), 329.63, 0.5, "Clean string switch snaps immediately");

    // Hold lasts briefly after signal fades, then clears after kHoldDurationMs
    tracker.update(silentFrame, 500);
    expectTrue(tracker.hasPitch() && !tracker.isLive(), "Tracker holds last pitch during decay");

    tracker.update(silentFrame, 500 + kHoldDurationMs + 200);
    expectTrue(!tracker.hasPitch(), "Tracker clears after hold duration");
}

} // namespace

int main() {
    testMusicTheoryAndPresets();
    testPitchDetectorAllInstruments();
    testNoiseGateAndTracker();

    if (gFailures == 0) {
        std::printf("\nALL TESTS PASSED!\n");
        return 0;
    }
    std::fprintf(stderr, "\n%d TEST(S) FAILED.\n", gFailures);
    return 1;
}
