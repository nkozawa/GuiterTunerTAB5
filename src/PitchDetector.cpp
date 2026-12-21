#include "PitchDetector.h"

#include <algorithm>
#include <cmath>

namespace tuner {

namespace {

constexpr float kPi = 3.14159265358979323846f;

size_t nextPowerOfTwo(size_t v) {
    size_t p = 1;
    while (p < v) {
        p <<= 1;
    }
    return p;
}

float medianOf3(float a, float b, float c) {
    if (a > b) std::swap(a, b);
    if (b > c) std::swap(b, c);
    if (a > b) std::swap(a, b);
    return b;
}

float clampf(float v, float lo, float hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

} // namespace

PitchDetector::PitchDetector(uint32_t sampleRate,
                             size_t windowSize,
                             float minFreqHz,
                             float maxFreqHz)
    : sampleRate_(sampleRate),
      windowSize_(nextPowerOfTwo(windowSize)),
      fftSize_(windowSize_ * 2),
      minFreqHz_(minFreqHz),
      maxFreqHz_(maxFreqHz),
      signal_(windowSize_, 0.0f),
      fftRe_(fftSize_, 0.0f),
      fftIm_(fftSize_, 0.0f),
      nsdf_(windowSize_, 0.0f),
      bitRev_(fftSize_, 0),
      twiddleCos_(fftSize_ / 2, 0.0f),
      twiddleSin_(fftSize_ / 2, 0.0f) {
    keyMaxima_.reserve(256);
    initFftTables();
}

void PitchDetector::initFftTables() {
    uint32_t log2n = 0;
    for (size_t s = fftSize_; s > 1; s >>= 1) {
        ++log2n;
    }

    for (size_t i = 0; i < fftSize_; ++i) {
        uint32_t x = static_cast<uint32_t>(i);
        uint32_t rev = 0;
        for (uint32_t b = 0; b < log2n; ++b) {
            rev = (rev << 1) | (x & 1u);
            x >>= 1;
        }
        bitRev_[i] = rev;
    }

    const size_t half = fftSize_ / 2;
    for (size_t k = 0; k < half; ++k) {
        const double angle = -2.0 * static_cast<double>(kPi) * static_cast<double>(k) /
                             static_cast<double>(fftSize_);
        twiddleCos_[k] = static_cast<float>(std::cos(angle));
        twiddleSin_[k] = static_cast<float>(std::sin(angle));
    }
}

void PitchDetector::computeFft(bool inverse) {
    const size_t n = fftSize_;

    // Bit-reversal permutation
    for (size_t i = 0; i < n; ++i) {
        const size_t j = bitRev_[i];
        if (i < j) {
            std::swap(fftRe_[i], fftRe_[j]);
            std::swap(fftIm_[i], fftIm_[j]);
        }
    }

    // Iterative Cooley-Tukey radix-2 butterfly stages
    for (size_t len = 2; len <= n; len <<= 1) {
        const size_t halfLen = len >> 1;
        const size_t step = n / len;

        for (size_t i = 0; i < n; i += len) {
            size_t twIdx = 0;
            for (size_t j = 0; j < halfLen; ++j) {
                const float wr = twiddleCos_[twIdx];
                const float wi = inverse ? -twiddleSin_[twIdx] : twiddleSin_[twIdx];
                twIdx += step;

                const size_t u = i + j;
                const size_t v = u + halfLen;

                const float tr = wr * fftRe_[v] - wi * fftIm_[v];
                const float ti = wr * fftIm_[v] + wi * fftRe_[v];

                fftRe_[v] = fftRe_[u] - tr;
                fftIm_[v] = fftIm_[u] - ti;
                fftRe_[u] += tr;
                fftIm_[u] += ti;
            }
        }
    }

    if (inverse) {
        const float invN = 1.0f / static_cast<float>(n);
        for (size_t i = 0; i < n; ++i) {
            fftRe_[i] *= invN;
            fftIm_[i] *= invN;
        }
    }
}

PitchFrameResult PitchDetector::analyzeFrame(const int16_t* samples, size_t count) {
    PitchFrameResult res;
    if (samples == nullptr || count < windowSize_) {
        return res;
    }

    constexpr float kInv32768 = 1.0f / 32768.0f;
    for (size_t i = 0; i < windowSize_; ++i) {
        signal_[i] = static_cast<float>(samples[i]) * kInv32768;
    }
    return analyzeNormalizedBuffer();
}

PitchFrameResult PitchDetector::analyzeFrame(const float* samples, size_t count) {
    PitchFrameResult res;
    if (samples == nullptr || count < windowSize_) {
        return res;
    }

    std::copy_n(samples, windowSize_, signal_.begin());
    return analyzeNormalizedBuffer();
}

PitchFrameResult PitchDetector::analyzeNormalizedBuffer() {
    PitchFrameResult res;
    const size_t n = windowSize_;

    // 1. Remove DC offset and compute signal energy / RMS level
    double meanSum = 0.0;
    for (size_t i = 0; i < n; ++i) {
        meanSum += static_cast<double>(signal_[i]);
    }
    const float mean = static_cast<float>(meanSum / static_cast<double>(n));

    double energySum = 0.0;
    for (size_t i = 0; i < n; ++i) {
        const float v = signal_[i] - mean;
        signal_[i] = v;
        energySum += static_cast<double>(v) * static_cast<double>(v);
    }

    const float rms = static_cast<float>(std::sqrt(energySum / static_cast<double>(n)));
    res.rmsDb = 20.0f * std::log10(rms + 1e-9f);
    // Map -60 dBFS .. -6 dBFS onto 0.0 .. 1.0 for level meter
    res.levelNormalized = clampf((res.rmsDb + 60.0f) / 54.0f, 0.0f, 1.0f);

    if (res.rmsDb < noiseGateDb_ || energySum < 1e-12) {
        return res;
    }

    // 2. Exact autocorrelation r(tau) via zero-padded FFT
    std::copy_n(signal_.begin(), n, fftRe_.begin());
    std::fill(fftRe_.begin() + static_cast<std::ptrdiff_t>(n), fftRe_.end(), 0.0f);
    std::fill(fftIm_.begin(), fftIm_.end(), 0.0f);

    computeFft(false);

    for (size_t k = 0; k < fftSize_; ++k) {
        const float re = fftRe_[k];
        const float im = fftIm_[k];
        fftRe_[k] = re * re + im * im;
        fftIm_[k] = 0.0f;
    }

    computeFft(true);

    // 3. Exact NSDF(tau) = 2 * r(tau) / m(tau)
    const int minLag = std::max(2, static_cast<int>(std::floor(static_cast<float>(sampleRate_) / maxFreqHz_)));
    // Keep at least 1/3 window overlap for reliable low-frequency estimation
    const int maxPossibleLag = static_cast<int>((n * 2) / 3);
    const int maxLag = std::min(maxPossibleLag,
                                static_cast<int>(std::ceil(static_cast<float>(sampleRate_) / minFreqHz_)) + 2);

    double m = 2.0 * energySum;
    nsdf_[0] = 1.0f;
    for (int tau = 1; tau <= maxLag; ++tau) {
        const double xFront = static_cast<double>(signal_[static_cast<size_t>(tau - 1)]);
        const double xBack = static_cast<double>(signal_[n - static_cast<size_t>(tau)]);
        m -= (xFront * xFront + xBack * xBack);
        if (m > 1e-12) {
            nsdf_[static_cast<size_t>(tau)] = static_cast<float>((2.0 * static_cast<double>(fftRe_[static_cast<size_t>(tau)])) / m);
        } else {
            nsdf_[static_cast<size_t>(tau)] = 0.0f;
        }
    }

    // 4. MPM peak picking: skip the initial positive lobe around tau = 0
    int tau = 1;
    while (tau < maxLag && nsdf_[static_cast<size_t>(tau)] > 0.0f) {
        ++tau;
    }

    keyMaxima_.clear();
    float globalMax = 0.0f;

    while (tau < maxLag) {
        // Advance past negative region
        while (tau < maxLag && nsdf_[static_cast<size_t>(tau)] <= 0.0f) {
            ++tau;
        }
        if (tau >= maxLag) {
            break;
        }

        // Track maximum within this positive lobe
        int bestTau = -1;
        float bestVal = -1.0f;
        while (tau < maxLag && nsdf_[static_cast<size_t>(tau)] > 0.0f) {
            const float val = nsdf_[static_cast<size_t>(tau)];
            if (val > bestVal) {
                bestVal = val;
                bestTau = tau;
            }
            ++tau;
        }

        if (bestTau >= minLag && bestTau <= maxLag - 1 && bestVal > 0.0f) {
            keyMaxima_.push_back({bestTau, bestVal});
            if (bestVal > globalMax) {
                globalMax = bestVal;
            }
        }
    }

    if (keyMaxima_.empty() || globalMax < minClarity_) {
        return res;
    }

    // Pick the first key maximum exceeding peakThresholdRatio_ * globalMax
    const float threshold = peakThresholdRatio_ * globalMax;
    int chosenTau = -1;
    float chosenVal = 0.0f;
    for (const auto& peak : keyMaxima_) {
        if (peak.value >= threshold) {
            chosenTau = peak.tau;
            chosenVal = peak.value;
            break;
        }
    }

    if (chosenTau < minLag || chosenTau >= maxLag) {
        return res;
    }

    // 5. Parabolic interpolation around chosenTau for sub-sample precision
    const float y0 = nsdf_[static_cast<size_t>(chosenTau - 1)];
    const float y1 = nsdf_[static_cast<size_t>(chosenTau)];
    const float y2 = nsdf_[static_cast<size_t>(chosenTau + 1)];
    const float denom = y0 - 2.0f * y1 + y2;

    float refinedTau = static_cast<float>(chosenTau);
    float refinedClarity = chosenVal;
    if (std::fabs(denom) > 1e-12f) {
        const float delta = clampf(0.5f * (y0 - y2) / denom, -0.5f, 0.5f);
        refinedTau += delta;
        refinedClarity = clampf(y1 - 0.25f * (y0 - y2) * delta, 0.0f, 1.0f);
    }

    const float freqHz = static_cast<float>(sampleRate_) / refinedTau;
    if (freqHz < minFreqHz_ || freqHz > maxFreqHz_ || refinedClarity < minClarity_) {
        return res;
    }

    res.detected = true;
    res.frequencyHz = freqHz;
    res.clarity = refinedClarity;
    return res;
}

// ============================================================================
// PitchTracker
// ============================================================================

void PitchTracker::reset() {
    hasPitch_ = false;
    isLive_ = false;
    smoothedHz_ = 0.0f;
    lastClarity_ = 0.0f;
    lastRmsDb_ = -100.0f;
    lastLevel_ = 0.0f;
    peakLevel_ = 0.0f;
    lastValidMs_ = 0;
    histCount_ = 0;
    jumpConfirmCount_ = 0;
}

bool PitchTracker::update(const PitchFrameResult& frame, uint32_t nowMs) {
    lastRmsDb_ = frame.rmsDb;
    // Smooth level meter with fast attack, moderate release
    if (frame.levelNormalized > lastLevel_) {
        lastLevel_ = frame.levelNormalized;
    } else {
        lastLevel_ = lastLevel_ * 0.80f + frame.levelNormalized * 0.20f;
    }

    if (frame.levelNormalized > peakLevel_) {
        peakLevel_ = frame.levelNormalized;
    } else {
        peakLevel_ = std::max(0.0f, peakLevel_ - 0.015f);
    }

    if (frame.detected && frame.frequencyHz > 0.0f) {
        lastClarity_ = frame.clarity;
        lastValidMs_ = nowMs;

        if (!hasPitch_ || !isLive_) {
            smoothedHz_ = frame.frequencyHz;
            hist_[0] = hist_[1] = hist_[2] = frame.frequencyHz;
            histCount_ = 1;
            hasPitch_ = true;
            isLive_ = true;
            jumpConfirmCount_ = 0;
            return true;
        }

        // Measure pitch step from current smoothed frequency (in cents)
        const float rawDiffCents = std::fabs(1200.0f * std::log2(frame.frequencyHz / smoothedHz_));

        if (rawDiffCents > 60.0f) {
            // Large pitch jump (string switch or octave glitch):
            // Snap quickly if clarity is very high, or require 2 frames for uncertain/noisy jumps.
            ++jumpConfirmCount_;
            const bool highConfidenceJump = (frame.clarity >= 0.90f && jumpConfirmCount_ >= 1);
            if (highConfidenceJump || jumpConfirmCount_ >= 2) {
                smoothedHz_ = frame.frequencyHz;
                hist_[0] = hist_[1] = hist_[2] = frame.frequencyHz;
                histCount_ = 1;
                jumpConfirmCount_ = 0;
            }
            return true;
        }

        jumpConfirmCount_ = 0;

        // Shift into 3-sample history; apply median only for moderate/noisy steps
        // so smooth peg turns have near-zero lag.
        hist_[0] = hist_[1];
        hist_[1] = hist_[2];
        hist_[2] = frame.frequencyHz;
        if (histCount_ < 3) {
            ++histCount_;
        }

        float targetHz = frame.frequencyHz;
        if (histCount_ >= 3 && rawDiffCents > 18.0f && frame.clarity < 0.90f) {
            targetHz = medianOf3(hist_[0], hist_[1], hist_[2]);
        }

        // Fast adaptive EMA at 62.5 Hz update rate:
        // Snappy response when tuning pegs, steady lock when close to target.
        const float diffCents = std::fabs(1200.0f * std::log2(targetHz / smoothedHz_));
        const float alpha = (diffCents > 4.0f) ? 0.68f : 0.45f;
        smoothedHz_ = smoothedHz_ + alpha * (targetHz - smoothedHz_);
        return true;
    }

    // No live pitch in this frame: hold the last valid reading briefly
    isLive_ = false;
    jumpConfirmCount_ = 0;
    if (hasPitch_ && (nowMs - lastValidMs_ > kHoldDurationMs)) {
        hasPitch_ = false;
        histCount_ = 0;
    }
    return hasPitch_;
}

} // namespace tuner
