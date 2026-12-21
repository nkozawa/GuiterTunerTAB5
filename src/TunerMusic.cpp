#include "TunerMusic.h"
#include "TunerConfig.h"

#include <cmath>
#include <limits>

namespace tuner {

namespace {

constexpr const char* kNoteNames[12] = {
    "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
};

constexpr StringSpec kGuitarStrings[] = {
    {6, 40, "E2"},
    {5, 45, "A2"},
    {4, 50, "D3"},
    {3, 55, "G3"},
    {2, 59, "B3"},
    {1, 64, "E4"},
};

constexpr StringSpec kBassStrings[] = {
    {4, 28, "E1"},
    {3, 33, "A1"},
    {2, 38, "D2"},
    {1, 43, "G2"},
};

constexpr StringSpec kUkuleleHighGStrings[] = {
    {4, 67, "G4"},
    {3, 60, "C4"},
    {2, 64, "E4"},
    {1, 69, "A4"},
};

constexpr StringSpec kUkuleleLowGStrings[] = {
    {4, 55, "G3"},
    {3, 60, "C4"},
    {2, 64, "E4"},
    {1, 69, "A4"},
};

constexpr InstrumentPreset kPresets[] = {
    {
        InstrumentMode::Chromatic,
        "Chromatic",
        "CHROMATIC",
        "All 12 Notes (Auto)",
        nullptr,
        0
    },
    {
        InstrumentMode::Guitar,
        "Guitar (Standard)",
        "GUITAR",
        "E2  A2  D3  G3  B3  E4",
        kGuitarStrings,
        sizeof(kGuitarStrings) / sizeof(kGuitarStrings[0])
    },
    {
        InstrumentMode::Bass,
        "Bass (4-String)",
        "BASS",
        "E1  A1  D2  G2",
        kBassStrings,
        sizeof(kBassStrings) / sizeof(kBassStrings[0])
    },
    {
        InstrumentMode::UkuleleHighG,
        "Ukulele (High-G)",
        "UKULELE",
        "G4  C4  E4  A4 (Standard)",
        kUkuleleHighGStrings,
        sizeof(kUkuleleHighGStrings) / sizeof(kUkuleleHighGStrings[0])
    },
    {
        InstrumentMode::UkuleleLowG,
        "Ukulele (Low-G)",
        "UKE LOW-G",
        "G3  C4  E4  A4 (Low-G)",
        kUkuleleLowGStrings,
        sizeof(kUkuleleLowGStrings) / sizeof(kUkuleleLowGStrings[0])
    },
};

} // namespace

const InstrumentPreset& getInstrumentPreset(InstrumentMode mode) {
    const size_t idx = static_cast<size_t>(mode);
    if (idx < static_cast<size_t>(InstrumentMode::Count)) {
        return kPresets[idx];
    }
    return kPresets[0];
}

float midiToFrequency(float midiNote, float refA4Hz) {
    return refA4Hz * std::pow(2.0f, (midiNote - 69.0f) / 12.0f);
}

float frequencyToMidi(float freqHz, float refA4Hz) {
    if (freqHz <= 0.0f || refA4Hz <= 0.0f) {
        return 0.0f;
    }
    return 69.0f + 12.0f * std::log2(freqHz / refA4Hz);
}

const char* midiToNoteName(int midiNote) {
    int noteIdx = midiNote % 12;
    if (noteIdx < 0) {
        noteIdx += 12;
    }
    return kNoteNames[noteIdx];
}

int midiToOctave(int midiNote) {
    // Standard MIDI convention: MIDI 60 = C4, MIDI 12 = C0, MIDI 0 = C-1
    if (midiNote >= 0) {
        return (midiNote / 12) - 1;
    }
    return ((midiNote - 11) / 12) - 1;
}

TuningResult evaluatePitch(float freqHz,
                           InstrumentMode mode,
                           float refA4Hz,
                           int lockedStringIndex) {
    TuningResult result;
    if (freqHz <= 0.0f || refA4Hz <= 0.0f || !std::isfinite(freqHz)) {
        return result;
    }

    const float midiFloat = frequencyToMidi(freqHz, refA4Hz);
    const int nearestChromaticMidi = static_cast<int>(std::lround(midiFloat));

    result.valid = true;
    result.detectedHz = freqHz;
    result.detectedMidi = nearestChromaticMidi;
    result.detectedNoteName = midiToNoteName(nearestChromaticMidi);
    result.detectedOctave = midiToOctave(nearestChromaticMidi);

    const InstrumentPreset& preset = getInstrumentPreset(mode);
    if (preset.stringCount == 0 || preset.strings == nullptr) {
        // Chromatic mode: snap to nearest semitone
        result.targetMidi = nearestChromaticMidi;
        result.matchedStringIndex = -1;
        result.matchedStringNumber = 0;
    } else {
        int chosenIdx = 0;
        if (lockedStringIndex >= 0 &&
            static_cast<size_t>(lockedStringIndex) < preset.stringCount) {
            chosenIdx = lockedStringIndex;
        } else {
            float bestDist = std::numeric_limits<float>::max();
            for (size_t i = 0; i < preset.stringCount; ++i) {
                const float dist = std::fabs(midiFloat - static_cast<float>(preset.strings[i].midiNote));
                if (dist < bestDist) {
                    bestDist = dist;
                    chosenIdx = static_cast<int>(i);
                }
            }
        }
        result.matchedStringIndex = chosenIdx;
        result.matchedStringNumber = preset.strings[chosenIdx].stringNumber;
        result.targetMidi = preset.strings[chosenIdx].midiNote;
    }

    result.targetHz = midiToFrequency(static_cast<float>(result.targetMidi), refA4Hz);
    result.targetNoteName = midiToNoteName(result.targetMidi);
    result.targetOctave = midiToOctave(result.targetMidi);
    result.cents = (midiFloat - static_cast<float>(result.targetMidi)) * 100.0f;

    if (std::fabs(result.cents) <= kInTuneCents) {
        result.status = TuningStatus::InTune;
    } else if (result.cents < 0.0f) {
        result.status = TuningStatus::Flat;
    } else {
        result.status = TuningStatus::Sharp;
    }

    return result;
}

} // namespace tuner
