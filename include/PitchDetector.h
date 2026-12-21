#pragma once

#include "TunerConfig.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace tuner {

struct PitchFrameResult {
    bool detected = false;
    float frequencyHz = 0.0f;
    float clarity = 0.0f;          // 0.0 .. 1.0 (NSDF peak quality)
    float rmsDb = -100.0f;         // Signal RMS level in dBFS
    float levelNormalized = 0.0f;  // 0.0 .. 1.0 mapped for UI level meter
};

// FFT-accelerated McLeod Pitch Method (MPM / NSDF) detector.
// Zero-allocation during analyzeFrame() once constructed.
class PitchDetector {
public:
    explicit PitchDetector(uint32_t sampleRate = kSampleRate,
                           size_t windowSize = kAnalysisWindow,
                           float minFreqHz = kMinFrequencyHz,
                           float maxFreqHz = kMaxFrequencyHz);

    // Analyze a full window of 16-bit PCM samples (length must equal windowSize()).
    PitchFrameResult analyzeFrame(const int16_t* samples, size_t count);

    // Analyze a full window of normalized float samples in [-1.0, 1.0].
    PitchFrameResult analyzeFrame(const float* samples, size_t count);

    void setNoiseGateDb(float gateDb) { noiseGateDb_ = gateDb; }
    float noiseGateDb() const { return noiseGateDb_; }

    void setMinClarity(float clarity) { minClarity_ = clarity; }
    float minClarity() const { return minClarity_; }

    void setPeakThresholdRatio(float ratio) { peakThresholdRatio_ = ratio; }
    float peakThresholdRatio() const { return peakThresholdRatio_; }

    size_t windowSize() const { return windowSize_; }
    uint32_t sampleRate() const { return sampleRate_; }

private:
    struct KeyMaximum {
        int tau;
        float value;
    };

    void initFftTables();
    void computeFft(bool inverse);
    PitchFrameResult analyzeNormalizedBuffer();

    uint32_t sampleRate_;
    size_t windowSize_;
    size_t fftSize_;
    float minFreqHz_;
    float maxFreqHz_;

    float noiseGateDb_ = kDefaultNoiseGateDb;
    float minClarity_ = kMinClarity;
    float peakThresholdRatio_ = 0.92f;

    // Pre-allocated DSP work buffers
    std::vector<float> signal_;
    std::vector<float> fftRe_;
    std::vector<float> fftIm_;
    std::vector<float> nsdf_;
    std::vector<uint32_t> bitRev_;
    std::vector<float> twiddleCos_;
    std::vector<float> twiddleSin_;
    std::vector<KeyMaximum> keyMaxima_;
};

// Temporal stabilizer for smooth, glitch-free tuner readings.
// Combines 3-point median outlier rejection, adaptive smoothing,
// fast note-change reset, and decay hold.
class PitchTracker {
public:
    PitchTracker() = default;

    // Feed a new frame result and current timestamp (ms).
    // Returns true if a pitch is active (either live or held).
    bool update(const PitchFrameResult& frame, uint32_t nowMs);

    void reset();

    bool hasPitch() const { return hasPitch_; }
    bool isLive() const { return isLive_; }
    float smoothedFrequencyHz() const { return smoothedHz_; }
    float clarity() const { return lastClarity_; }
    float rmsDb() const { return lastRmsDb_; }
    float levelNormalized() const { return lastLevel_; }
    float peakLevelHold() const { return peakLevel_; }

private:
    bool hasPitch_ = false;
    bool isLive_ = false;
    float smoothedHz_ = 0.0f;
    float lastClarity_ = 0.0f;
    float lastRmsDb_ = -100.0f;
    float lastLevel_ = 0.0f;
    float peakLevel_ = 0.0f;
    uint32_t lastValidMs_ = 0;

    // 3-sample median history for glitch rejection
    float hist_[3] = {0.0f, 0.0f, 0.0f};
    int histCount_ = 0;
    int jumpConfirmCount_ = 0;
};

} // namespace tuner
