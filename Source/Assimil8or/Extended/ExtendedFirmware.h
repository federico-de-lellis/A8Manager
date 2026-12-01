#pragma once

#include <JuceHeader.h>

// the extended firmware for the Assimil8or, Tallent Edition (https://github.com/brandon-tallent/assimil8or-extended-firmware,
// MIT license, copyright (c) 2026 Brandon Tallent). it saves its settings as lines appended to the preset file. the values,
// ranges, and defaults here follow its PRESET_FORMAT.md and src/preset_extras.c, src/eq.h, src/eq_model.c, src/eq_math.c
namespace ExtendedFirmware
{
    // the layout of the lines that the firmware writes. 1 has no ExtrasFormat line, 2 has no Time Lock lines
    const auto kExtrasFormat { 3 };

    const auto kChannels { 8 };
    const auto kZones { 8 };

    // a CV route: a source and an amount. sources are -4 Off, -3 to -1 the channel's own CV A to C, 0 to 23 inputs 1A to 8C
    const auto kCvSourceOff { -4 };
    const auto kCvSourceMax { 23 };
    const auto kCvAmountMax { 100 };

    // frequencies are steps of 1/120 octave, from 20 Hz (step 0) to 20 kHz (step 1196), and are written in hertz
    const auto kFrequencyStepMax { 1196 };
    const auto kFrequencyStep150Hz { 349 };
    const auto kFrequencyStep1kHz { 677 };
    const auto kFrequencyStep10kHz { 1076 };
    const auto kFrequencyMaxCentihertz { 2000000 };

    // EQ: three bands, Low, Mid, and High
    const auto kEqBands { 3 };
    const auto kEqBandMid { 1 };
    const auto kEqHpfMin { 20 };
    const auto kEqHpfMax { 350 };
    const auto kEqGainMax { 180 };      // tenths of a dB, for a bell
    const auto kEqShelfGainMax { 100 }; // tenths of a dB, for the Low and High bands when their Q is 0 (a shelf)
    const auto kEqQMax { 41 };
    // the EQ's routes: low frequency, low gain, mid frequency, mid gain, high frequency, high gain, HPF
    const auto kEqRoutes { 7 };

    // filter types: Off, LP 24, LP 12, BP 24, BP 12, HP 24, HP 12, Notch 24, Notch 12, Band Stop, Dual L/BP
    const auto kFilterTypes { 11 };
    const auto kFilterResonanceMax { 100 };
    const auto kFilterExtraMax { 100 };
    const auto kFilterExtraDefault { 50 };
    // the filter's routes: cutoff, resonance, extra, type
    const auto kFilterRoutes { 4 };
    // the right-side cutoff offset of a stereo pair is steps of 10 cents, written in cents
    const auto kFilterRightCentsPerStep { 10 };

    // grain: on, size (0.1 ms), overlap (%), spray (ms), detune (cents), octave (%), reverse (%), pan (%), shape (%),
    // scan (%), slide (0.1 %), skew
    enum GrainField { grainOn, grainSize, grainOverlap, grainSpray, grainDetune, grainOctave, grainReverse, grainPan, grainShape, grainScan, grainSlide, grainSkew, kGrainFields };
    struct GrainRange { int low; int high; int initial; };
    const GrainRange& getGrainRange (int grainField);
    // the grain routes: size, overlap, spray, detune, slide, scan, shape, pan
    const auto kGrainRoutes { 8 };

    // Time Lock tempo sources: channel 1's (Own on channel 1), Own, Speed, MIDI clock, CV clock
    const auto kTimeLockTempos { 5 };
    const auto kTimeLockSpeedMin { -750 };  // tenths of a percent from 100%, 25%
    const auto kTimeLockSpeedMax { 3000 };  // 400%
    const auto kTimeLockPulsesMax { 96 };   // 0 is the default, 4
    const auto kTimeLockBeatsMax { 128 };   // 0 is Auto

    // the mix effects are 256 bytes, on lines of 16
    const auto kMixEffectsBytes { 256 };
    const auto kMixEffectsLineBytes { 16 };

    // the step nearest a frequency, as the firmware reads one (eq_step_nearest)
    int getFrequencyStep (int centihertz);
    // a step's frequency in hundredths of a hertz (eq_step_centihertz)
    int getStepCentihertz (int step);
    // a step's frequency as the firmware writes it: whole hertz when that reads back as the same step, else two decimals
    juce::String formatFrequencyStep (int step);

    // "Off", "0A" to "0C" for the channel's own inputs, "1A" to "8C"
    juce::String getCvSourceName (int cvSource);
    std::optional<int> getCvSource (juce::String cvSourceName);

    // the extended firmware loads its extension from ext-<build id>.bin at the root of the card. true when that file is in
    // folder or in a folder above it
    bool isExtensionInstalled (juce::File folder);
}
