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
    const auto kTimeLockPulsesDefault { 4 };
    // the clock's pulses a beat that the module steps through
    const std::array<int, 9> kTimeLockPulseSteps { 1, 2, 4, 8, 12, 16, 24, 48, 96 };
    const auto kTimeLockBeatsMax { 128 };   // 0 is Auto

    // the mix effects are 256 bytes, on lines of 16 (ext/mix_fx.h, struct mix_settings, of which 161 bytes are used). when the
    // first byte is not kMixFormat (ie. all zero), the firmware uses its defaults. an edit writes the defaults, then the change
    const auto kMixEffectsBytes { 256 };
    const auto kMixEffectsLineBytes { 16 };
    const auto kMixFormat { 1 };
    // reverb algorithms from this one (7 NonLin) up are gated: their Decay is the gate's length
    const auto kMixAlgoGated { 6 };
    const auto kMixSettingsBytes { 161 };
    // from version 1.3.0, the bytes after the mix settings hold each channel's Poly (a byte, 1 On) and playback direction (two
    // bytes: flags, 2 Ping-Pong, and the Reverse CV source + 4, 0 Off). they are not mix settings: they are kept whatever the
    // first byte is, and move with a channel when it is copied (PRESET_FORMAT.md, ext/records.c)
    const auto kChannelPlaybackBytes { 3 };
    // Poly (ext/voices.c, ext/poly_page.c): one zone at a time (Off), zones overlap (On), or Key, which only a firmware built
    // with key notes plays (others play it as Off). a Stereo/Right channel plays as its master's
    const auto kPolyOff { 0 };
    const auto kPolyKey { 2 };
    // the direction's flags (ext/direction.c): Ping-Pong, which the module keeps only while the channel's Loop Mode is Loop
    const auto kDirectionPingPong { 2 };
    int getPolyOffset (int channelIndex);
    int getDirectionOffset (int channelIndex);
    // a compressor's settings: one for each channel, and one for the mix
    enum MixCompField { compRatio, compThreshold, compAttack, compRelease, compDrive, compGain, compMix, compSidechain, kMixCompFields };
    // the reverb's and the delay's settings
    enum MixBusField { reverbAlgo, reverbDecay, reverbDamp, reverbLevel, chorusRate, chorusDepth, delayTime, delayFeedback, delayLowCut, delayHighCut, delayLevel, delayTempo, kMixBusFields };
    // the CV routes of the reverb's and the delay's settings
    enum MixBusRoute { routeReverbDecay, routeReverbDamp, routeReverbLevel, routeDelayTime, routeDelayFeedback, routeDelayLowCut, routeDelayHighCut, routeDelayLevel,
                       routeChorusRate, routeChorusDepth, kMixBusRoutes };
    struct MixRange { int low; int high; };
    const MixRange& getMixCompRange (int compField);
    const MixRange& getMixBusRange (int busField);
    // where each setting is in the bytes. a compressor of channel kChannels is the mix's. a route's amount follows its source
    int getMixCompOffset (int channelIndex, int compField);
    int getMixBusOffset (int busField);
    int getMixSendOffset (int channelIndex, bool isDelay);
    int getMixSendPointOffset (int channelIndex);
    int getMixSendRouteOffset (int channelIndex, bool isDelay);
    int getMixBusRouteOffset (int busRoute);
    // the bytes the firmware uses when a preset has none, with kMixFormat first
    const std::array<uint8_t, kMixEffectsBytes>& getMixDefaults ();

    // the step nearest a frequency, as the firmware reads one (eq_step_nearest)
    int getFrequencyStep (int centihertz);
    // a step's frequency in hundredths of a hertz (eq_step_centihertz)
    int getStepCentihertz (int step);
    // a step's frequency as the firmware writes it: whole hertz when that reads back as the same step, else two decimals
    juce::String formatFrequencyStep (int step);

    // the texts the module's pages show for a value (src/eq_panel.c, src/eq_math.c, ext/grain_page.c, ext/timelock_page.c,
    // ext/mix_page.c, ext/mix_fx.c)
    // a frequency step: "61.4 Hz", "150 Hz", "1.000 kHz", "10.02 kHz"
    juce::String getFrequencyText (int step);
    // a band's Q: 0 is its own shape, "Shelf" for Low and High, "Auto" for Mid. 1 to 41 are a bell's Q, "0.50" to "16.0"
    juce::String getQText (int band, int q);
    // a bell's Q in hundredths, 50 to 1600 (eq_q_hundredths)
    int getQHundredths (int q);
    // a grain setting with its unit, ie. "60.0 ms", "4.00 grains", "+0.0 %"
    juce::String getGrainText (int grainField, int value);
    bool isMixAlgoGated (int reverbAlgo);
    bool hasMixAlgoChorus (int reverbAlgo);
    // the reverb's Decay: "2.5 s", or on the gated algorithms the gate's length, "125 ms"
    juce::String getReverbDecayText (int decay, int reverbAlgo);

    // "Off", "0A" to "0C" for the channel's own inputs, "1A" to "8C"
    juce::String getCvSourceName (int cvSource);
    std::optional<int> getCvSource (juce::String cvSourceName);

    // the extended firmware loads its extension from ext-<build id>.bin at the root of the card. true when that file is in
    // folder or in a folder above it
    bool isExtensionInstalled (juce::File folder);
}
