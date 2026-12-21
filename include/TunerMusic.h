#pragma once

#include <cstddef>
#include <cstdint>

namespace tuner {

enum class InstrumentMode : uint8_t {
    Chromatic = 0,
    Guitar,
    Bass,
    UkuleleHighG,
    UkuleleLowG,
    Count
};

enum class TuningStatus : uint8_t {
    Silent = 0,
    Flat,
    InTune,
    Sharp
};

struct StringSpec {
    uint8_t stringNumber; // 6..1 for Guitar, 4..1 for Bass & Ukulele
    int midiNote;         // Standard MIDI note (A4 = 69)
    const char* label;    // e.g. "E2", "G4", "G3"
};

struct InstrumentPreset {
    InstrumentMode mode;
    const char* name;         // Full display name
    const char* shortName;    // Tab label
    const char* subtitle;     // Tuning summary, e.g. "G4 C4 E4 A4 (High-G)"
    const StringSpec* strings;
    size_t stringCount;
};

struct TuningResult {
    bool valid = false;
    float detectedHz = 0.0f;
    float targetHz = 0.0f;
    float cents = 0.0f;          // Exact cent offset relative to target (can exceed +-50 in preset/locked mode)
    int targetMidi = 0;
    int detectedMidi = 0;
    int matchedStringIndex = -1; // -1 for Chromatic
    uint8_t matchedStringNumber = 0;
    const char* targetNoteName = "--";
    int targetOctave = 0;
    const char* detectedNoteName = "--";
    int detectedOctave = 0;
    TuningStatus status = TuningStatus::Silent;
};

// Retrieve metadata and string definitions for a given instrument mode.
const InstrumentPreset& getInstrumentPreset(InstrumentMode mode);

// Convert MIDI note number (e.g. 69 -> A4) to frequency in Hz using refA4Hz.
float midiToFrequency(float midiNote, float refA4Hz);

// Convert frequency in Hz to fractional MIDI note number using refA4Hz.
float frequencyToMidi(float freqHz, float refA4Hz);

// Return note name ("C", "C#", ..., "B") for a MIDI note number.
const char* midiToNoteName(int midiNote);

// Return octave number for a MIDI note number (MIDI 60 -> C4 -> 4).
int midiToOctave(int midiNote);

// Evaluate a detected pitch against the active mode, reference A4 frequency,
// and optional manual string lock (-1 for automatic string selection).
TuningResult evaluatePitch(float freqHz,
                           InstrumentMode mode,
                           float refA4Hz,
                           int lockedStringIndex = -1);

} // namespace tuner
