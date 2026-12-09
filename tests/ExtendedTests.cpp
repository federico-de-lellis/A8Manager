#include "Assimil8or/Extended/ExtendedParameterList.h"
#include "Assimil8or/Extended/ExtendedResponse.h"
#include "Assimil8or/Extended/ExtendedSettings.h"
#include "Assimil8or/Preset/ParameterPresetsSingleton.h"
#include "Assimil8or/Preset/PresetProperties.h"
#include "oolib/Debug/DebugLog.h"
#include <iostream>
#include <stdexcept>

// the tests do not need the application's file logger
void DebugLog (juce::String, juce::String) {}
void FlushDebugLog () {}

namespace
{
    void require (bool condition, const juce::String& message)
    {
        if (! condition)
            throw std::runtime_error (message.toStdString ());
    }

    juce::File getFixtureFolder ()
    {
        return juce::File (A8_TEST_DATA_DIR).getChildFile ("ExtendedFirmware");
    }

    // the lines of a fixture after its stock lines, as a preset keeps them
    juce::String getExtraLines (const juce::String& fixtureName)
    {
        juce::StringArray lines;
        getFixtureFolder ().getChildFile (fixtureName).readLines (lines);
        lines.removeEmptyStrings ();
        juce::StringArray extraLines;
        auto inExtraLines { false };
        for (const auto& line : lines)
        {
            inExtraLines = inExtraLines || (line.startsWith ("  ") && ! line.startsWith ("   ") && ! line.startsWith ("  Channel ") && ! line.startsWith ("  Name "));
            if (inExtraLines)
                extraLines.add (line.trim ());
        }
        return extraLines.joinIntoString ("\n");
    }

    void testFrequencies ()
    {
        using namespace ExtendedFirmware;
        // computed from the firmware's formulas (src/eq_math.c): the step a frequency reads as, and what is written for it
        const std::vector<std::tuple<int, int, juce::String>> expectedSteps { { 15000, 349, "150" }, { 15035, 349, "150" }, { 100000, 677, "1000" }, { 1000000, 1076, "10021" },
                                                                              { 80000, 638, "798" }, { 300000, 867, "2997" }, { 250000, 836, "2505" }, { 44000, 535, "440" },
                                                                              { 6130, 194, "61.43" }, { 2000, 0, "20" }, { 2000000, 1196, "20000" }, { 0, 0, "20" } };
        for (const auto& [centihertz, step, text] : expectedSteps)
        {
            require (getFrequencyStep (centihertz) == step, juce::String (centihertz) + " centihertz should be step " + juce::String (step) + ", not " + juce::String (getFrequencyStep (centihertz)));
            require (formatFrequencyStep (step) == text, "step " + juce::String (step) + " should be written as " + text + ", not " + formatFrequencyStep (step));
        }
        for (auto step { 0 }; step <= kFrequencyStepMax; ++step)
        {
            require (getFrequencyStep (getStepCentihertz (step)) == step, "step " + juce::String (step) + " does not read back as itself");
            const auto written { formatFrequencyStep (step) };
            const auto writtenCentihertz { written.containsChar ('.') ? written.upToFirstOccurrenceOf (".", false, false).getIntValue () * 100 + written.fromFirstOccurrenceOf (".", false, false).getIntValue ()
                                                                      : written.getIntValue () * 100 };
            require (getFrequencyStep (writtenCentihertz) == step, "step " + juce::String (step) + " is written as " + written + ", which does not read back as the same step");
        }
        for (auto cvSource { kCvSourceOff }; cvSource <= kCvSourceMax; ++cvSource)
            require (getCvSource (getCvSourceName (cvSource)) == cvSource, "CV source " + juce::String (cvSource) + " does not read back from " + getCvSourceName (cvSource));
        require (getCvSourceName (-3) == "0A" && getCvSourceName (0) == "1A" && getCvSourceName (23) == "8C" && ! getCvSource ("9A").has_value (), "CV source names are wrong");
        std::cout << "PASS: frequency steps, the text written for them, and CV sources\n";
    }

    void testReadsFixtures ()
    {
        const auto fullText { getExtraLines ("prst001.yml") };
        const auto full { ExtendedSettings::fromText (fullText) };
        require (full.problems.isEmpty () && full.otherLines.isEmpty () && full.getFormat () == 3, "prst001 should read with no problems: " + full.problems.joinIntoString ("; "));
        const auto& first { full.channels [0] };
        require (first.eq.on && first.eq.hpf == 80 && first.eq.gain [0] == 30 && first.eq.gain [1] == -45 && first.eq.q [1] == 12 &&
                 first.eq.routes [2] == ExtendedCvRoute { 0, 50 } && first.eq.routes [0] == ExtendedCvRoute {}, "channel 1's EQ was not read");
        require (first.zones [1].eq.own && first.zones [1].eq.gain [1] == 60 && ! first.zones [0].eq.own, "zone 2's own EQ was not read");
        require (first.filter.type == 1 && first.filter.cutoff == 638 && first.filter.routes [0] == ExtendedCvRoute { 1, 50 } && first.filter.right == -12, "channel 1's filter was not read");
        require (first.zones [0].filter.own && first.zones [0].filter.type == 6 && first.zones [0].filter.cutoff == 867, "zone 1's own filter was not read");
        require (first.grain.values [ExtendedFirmware::grainOn] == 1 && first.grain.values [ExtendedFirmware::grainSize] == 800 && first.grain.values [ExtendedFirmware::grainSkew] == -60 &&
                 first.grain.routes [0] == ExtendedCvRoute { 3, 40 }, "channel 1's grain was not read");
        require (first.timeLock.on && first.timeLock.tempo == 3 && first.timeLock.clockInput == ExtendedFirmware::kCvSourceOff, "channel 1's Time Lock was not read");
        require (full.channels [1].timeLock.on && full.channels [1].zones [0].beats == 8, "channel 2's Time Lock was not read");
        require (full.mixEffects [0] == 1 && full.mixEffects [1] == 3 && full.mixEffects [73] == 30 && full.mixEffects [101] == 0 && full.mixEffects [102] == 50 && full.mixEffects [103] == 252,
                 "the mix effects were not read");
        require (full.getSummary () == "EQ ch 1; Filter ch 1; Grain ch 1; Time Lock ch 1, 2; Mix FX", "unexpected summary: " + full.getSummary ());
        require (full.hasChannelSettings (0) && full.hasChannelSettings (1) && ! full.hasChannelSettings (2) && full.hasZoneSettings (0, 1) && ! full.hasZoneSettings (0, 2), "the channels with settings are wrong");
        // the firmware's own file is written again exactly
        require (full.toText () == fullText, "prst001's lines are not written back as the firmware wrote them:\n" + full.toText ());
        require (full.getUncoveredText ().isEmpty (), "every line of prst001 is covered by the settings: " + full.getUncoveredText ());
        auto newerMix { full };
        newerMix.mixEffects [0] = 2;
        require (newerMix.getUncoveredText ().startsWith ("MixFX1 : 2 3 20") && newerMix.getMixValue (ExtendedFirmware::getMixCompOffset (0, ExtendedFirmware::compRatio)) == 0,
                 "mix effects in a newer format should be kept as text, and read as the defaults");

        const auto oddText { getExtraLines ("prst004.yml") };
        const auto odd { ExtendedSettings::fromText (oddText) };
        require (odd.problems.size () == 3 && odd.otherLines == juce::StringArray { "EQ2 : 1 0 150 30 0 1000 0 0 10021 0", "FILT9 : 1 1000 0 50", "Fancy1 : 3" },
                 "lines the firmware ignores should be kept as they are, with a problem each: " + odd.problems.joinIntoString ("; "));
        require (odd.channels [0].eq.frequency [0] == 194 && odd.toText () == oddText, "a frequency with decimals should be read and written back as it was");
        std::cout << "PASS: the fixtures are read, and the firmware's own lines are written back exactly\n";
    }

    void testOlderAndNewerFormats ()
    {
        const auto formatTwo { ExtendedSettings::fromText (getExtraLines ("prst002.yml")) };
        require (formatTwo.getFormat () == 2 && formatTwo.problems.isEmpty () && formatTwo.channels [0].filter.cutoff == 836, "format 2 was not read");
        require (formatTwo.toText () == getExtraLines ("prst002.yml").replace ("ExtrasFormat : 2", "ExtrasFormat : 3"), "format 2 should be written as format 3");

        // format 1 grain lines have the playing channel first, and are read into every channel
        const auto formatOne { ExtendedSettings::fromText (getExtraLines ("prst003.yml")) };
        require (formatOne.getFormat () == 1 && formatOne.problems.isEmpty (), "format 1 was not read: " + formatOne.problems.joinIntoString ("; "));
        for (auto channelIndex { 0 }; channelIndex < ExtendedFirmware::kChannels; ++channelIndex)
        {
            const auto& grain { formatOne.channels [static_cast<size_t> (channelIndex)].grain };
            require (grain.values [ExtendedFirmware::grainOn] == (channelIndex == 1 ? 1 : 0) && grain.values [ExtendedFirmware::grainSize] == 800 && grain.routes [0] == ExtendedCvRoute { 3, 40 },
                     "format 1 grain settings should be in every channel, on in channel 2");
        }
        const auto formatOneLines { juce::StringArray::fromLines (formatOne.toText ()) };
        require (formatOneLines [0] == "ExtrasFormat : 3" && formatOneLines.contains ("Grain2 : 1 800 400 20 0 0 25 50 100 0 0 0") && formatOneLines.contains ("Grain8 : 0 800 400 20 0 0 25 50 100 0 0 0") &&
                 formatOneLines.contains ("GrainCV5 : 3 40 -4 100 -4 100 -4 100 -4 100 -4 100 -4 100 -4 100") && ! formatOneLines.contains ("Grain : 2 800 400 20 0 0 25 50 100 0 0 0"),
                 "format 1 should be written as format 3:\n" + formatOne.toText ());

        const juce::String newerText { "ExtrasFormat : 4\nEQ1 : 1 2 3\nSomething : new" };
        const auto newer { ExtendedSettings::fromText (newerText) };
        require (! newer.canEdit () && newer.toText () == newerText && newer.getUncoveredText () == newerText && newer.problems.size () == 1 && ! newer.hasSettings (),
                 "a newer format should be kept exactly, and not be read");
        std::cout << "PASS: formats 1 and 2 are read and written as 3, a newer format is kept as it is\n";
    }

    void testEditsAndLimits ()
    {
        ExtendedSettings settings;
        require (settings.toText ().isEmpty () && ! settings.hasSettings () && settings.getSummary ().isEmpty (), "default settings should have no lines");
        settings.channels [0].eq.gain [0] = -45;
        require (settings.toText () == "ExtrasFormat : 3\nEQ1 : 0 0 150 -45 0 1000 0 0 10021 0 0", "an edited EQ gain gave: " + settings.toText ());
        settings.channels [0].eq.gain [0] = 0;
        settings.channels [2].zones [3].eq.own = true;
        settings.channels [2].zones [3].filter.own = true;
        settings.channels [2].timeLock.speed = -500;
        settings.channels [4].grain.values [ExtendedFirmware::grainOn] = 1;
        require (settings.toText () == "ExtrasFormat : 3\nEQ3Z4 : 0 0 150 0 0 1000 0 0 10021 0 0\nFILT3Z4 : 0 1000 0 50\nGrain5 : 1 600 400 20 0 0 0 50 100 100 0 0\nTimeLock3 : 0 0 -500 -4 0",
                 "zone lines should always be written for a zone with its own EQ or filter, gave:\n" + settings.toText ());

        // the firmware's limits: a shelf allows 10 dB, a bell 18 dB, a high pass filter starts at 20 Hz
        settings.channels [0].eq.gain = { 150, 200, -150 };
        settings.channels [0].eq.q = { 0, 0, 5 };
        settings.channels [0].eq.hpf = 10;
        settings.applyLimits ();
        require (settings.channels [0].eq.gain == std::array<int, 3> { 100, 180, -150 } && settings.channels [0].eq.hpf == 20, "the EQ limits were not applied");
        const auto limited { ExtendedSettings::fromText ("ExtrasFormat : 3\nEQ1 : 1 400 150 300 0 1000 0 0 10021 0 0\nTimeLock1Z1 : 200") };
        require (limited.problems.size () == 2 && limited.channels [0].eq.hpf == 350 && limited.channels [0].eq.gain [0] == 100 && limited.channels [0].zones [0].beats == 128,
                 "values outside the firmware's ranges should be limited and reported: " + limited.problems.joinIntoString ("; "));

        PresetProperties presetProperties;
        settings.writeToPreset (presetProperties.getValueTree ());
        require (presetProperties.getExtraLines () == settings.toText () && ExtendedSettings::fromPreset (presetProperties.getValueTree ()).toText () == settings.toText (),
                 "settings should be written to and read from a preset");
        std::cout << "PASS: edits are written in the firmware's order, with its limits\n";
    }

    void testMoves ()
    {
        auto settings { ExtendedSettings::fromText (getExtraLines ("prst001.yml")) };
        const auto original { settings };

        // a channel's settings, but not its zones', and Grain On stays with the destination
        settings.copyChannelSettings (0, 4);
        const auto& copied { settings.channels [4] };
        require (copied.eq.hasSameSettings (original.channels [0].eq) && copied.filter.hasSameSettings (original.channels [0].filter) && copied.timeLock.on &&
                 copied.grain.values [ExtendedFirmware::grainSize] == 800 && copied.grain.values [ExtendedFirmware::grainOn] == 0 && ! copied.zones [1].eq.own,
                 "copyChannelSettings should copy the channel's settings, but not Grain On or the zones");
        using namespace ExtendedFirmware;
        require (settings.getMixValue (getMixCompOffset (4, compRatio)) == 3 && settings.getMixValue (getMixSendOffset (4, false)) == 30 &&
                 settings.getMixSignedValue (getMixSendRouteOffset (4, false)) == 0 && settings.getMixSignedValue (getMixSendRouteOffset (4, false) + 1) == 50 &&
                 settings.getMixValue (getMixCompOffset (0, compRatio)) == 3, "copyChannelSettings should copy the channel's mix effects");
        // a held channel's settings, put back with Grain On, and the defaults, which clear the mix effects too
        auto held { ExtendedSettings::fromText (getExtraLines ("prst001.yml")) };
        const auto heldChannel { held.getChannelSettings (0) };
        held.setChannelSettings (6, heldChannel, false);
        require (held.channels [6].grain.values [grainOn] == 1 && held.getMixValue (getMixCompOffset (6, compRatio)) == 3, "setChannelSettings should put back Grain On and the mix part");
        held.setChannelSettings (0, ExtendedSettings {}.getChannelSettings (0), false);
        held.setChannelSettings (6, ExtendedSettings {}.getChannelSettings (6), false);
        require (! held.hasChannelSettings (6) && held.channels [0].grain.values [grainOn] == 0 && ! held.hasMixEffects (), "the default channel settings should clear the channel and its mix part");
        auto noMix { ExtendedSettings::fromText ("ExtrasFormat : 3\nEQ1 : 1 0 150 0 0 1000 0 0 10021 0 0") };
        noMix.copyChannelSettings (0, 1);
        require (! noMix.hasMixEffects (), "copying a channel's default mix effects should not write any");

        settings.copyZone (0, 1, 4, 5);
        require (settings.channels [4].zones [5].eq.own && settings.channels [4].zones [5].eq.gain [1] == 60, "copyZone should copy the zone's own EQ");
        settings.swapZones (0, 0, 1);
        require (settings.channels [0].zones [0].eq.own && settings.channels [0].zones [1].filter.own && ! settings.channels [0].zones [1].eq.own, "swapZones should swap the zones' settings");
        settings.clearZone (1, 0);
        require (settings.channels [1].zones [0].beats == 0 && ! settings.hasZoneSettings (1, 0), "clearZone should leave the zone with no settings of its own");
        const auto lines { juce::StringArray::fromLines (settings.toText ()) };
        require (lines.contains ("EQ5 : 1 80 150 30 0 1000 -45 12 10021 0 0") && lines.contains ("EQ5Z6 : 1 0 150 0 0 1000 60 0 10021 0 0") && lines.contains ("EQ1Z1 : 1 0 150 0 0 1000 60 0 10021 0 0") &&
                 lines.contains ("FILT1Z2 : 6 2997 55 50") && lines.contains ("Grain5 : 0 800 400 20 0 0 25 50 100 0 0 -60") && ! lines.contains ("TimeLock2Z1 : 8"),
                 "the moved settings are not written as expected:\n" + settings.toText ());
        std::cout << "PASS: zone and channel settings are copied, swapped, and cleared\n";
    }

    void testMixEffects ()
    {
        using namespace ExtendedFirmware;
        // no mix effects bytes: the firmware's defaults
        ExtendedSettings settings;
        require (settings.getMixValue (getMixCompOffset (0, compThreshold)) == 20 && settings.getMixValue (getMixBusOffset (reverbDecay)) == 25 &&
                 settings.getMixSignedValue (getMixBusRouteOffset (routeDelayLevel)) == kCvSourceOff && settings.getMixValue (getMixSendOffset (3, true)) == 0,
                 "a preset without mix effects should read as the defaults");

        // an edit writes the defaults with it, and going back to the defaults removes the lines
        settings.setMixValue (getMixCompOffset (0, compRatio), 3);
        settings.setMixValue (getMixSendOffset (0, false), 30);
        settings.setMixValue (getMixSendRouteOffset (0, false), 0);
        settings.setMixValue (getMixSendRouteOffset (0, false) + 1, 50);
        const auto fixture { ExtendedSettings::fromText (getExtraLines ("prst001.yml")) };
        require (settings.mixEffects == fixture.mixEffects && settings.problems.isEmpty () && fixture.problems.isEmpty (), "the edits should give the fixture's mix effects bytes");
        require (settings.toText ().contains ("MixFX1 : 1 3 20 4 3 0 0 100 0 0 20 4 3 0 0 100"), "the mix effects lines were not written: " + settings.toText ());
        settings.setMixValue (getMixCompOffset (0, compRatio), 0);
        settings.setMixValue (getMixSendOffset (0, false), 0);
        settings.setMixValue (getMixSendRouteOffset (0, false), kCvSourceOff);
        settings.setMixValue (getMixSendRouteOffset (0, false) + 1, 0);
        require (! settings.hasMixEffects () && settings.toText ().isEmpty (), "the defaults should leave no mix effects lines");

        const auto outOfRange { ExtendedSettings::fromText ("ExtrasFormat : 3\nMixFX1 : 1 20 20 4 3 0 0 100 0 0 20 4 3 0 0 100") };
        require (outOfRange.problems.size () == 1 && outOfRange.getMixValue (getMixCompOffset (0, compRatio)) == 20, "mix values outside the ranges should be kept, and reported");
        // from version 1.3.0, the bytes after the mix settings hold each channel's Poly and playback direction. a mix edit keeps
        // them, as the firmware's mix_edit does, and they move with a channel copy (ext/records.c)
        const juce::String polyLine { "MixFX15 : 0 0 0 0 0 0 0 0 1 0 0 0 0 0 0 0" };
        const juce::String directionLine { "MixFX16 : 2 4 0 0 0 0 0 0 0 0 0 0 0 0 0 0" };
        auto playback { ExtendedSettings::fromText ("ExtrasFormat : 3\n" + polyLine + "\n" + directionLine) };
        require (playback.problems.isEmpty () && ! playback.hasMixEffects () && playback.hasSettings () && playback.getMixValue (getMixBusOffset (reverbDecay)) == 25,
                 "Poly and direction alone are not mix settings, and the mix settings are the defaults");
        const auto playbackText { playback.getUncoveredText () };
        playback.setMixValue (getMixBusOffset (reverbDecay), 50);
        auto playbackLines { juce::StringArray::fromLines (playback.toText ()) };
        require (playback.hasMixEffects () && playbackLines.contains (polyLine) && playbackLines.contains (directionLine) && playbackLines.contains ("MixFX6 : 0 0 0 0 0 0 0 0 0 1 50 20 80 40 50 5") &&
                 playback.getUncoveredText () == playbackText, "a mix edit should keep Poly and direction:\n" + playback.toText ());
        playback.setMixValue (getMixBusOffset (reverbDecay), 25);
        playbackLines = juce::StringArray::fromLines (playback.toText ());
        require (! playback.hasMixEffects () && playbackLines.contains (polyLine) && playbackLines.contains (directionLine) && ! playbackLines.contains ("MixFX1 : 1 0 20 4 3 0 0 100 0 0 20 4 3 0 0 100"),
                 "the mix settings back at their defaults should leave Poly and direction:\n" + playback.toText ());
        playback.copyChannelSettings (0, 2);
        playbackLines = juce::StringArray::fromLines (playback.toText ());
        require (playbackLines.contains ("MixFX15 : 0 0 0 0 0 0 0 0 1 0 1 0 0 0 0 0") && playbackLines.contains ("MixFX16 : 2 4 0 0 2 4 0 0 0 0 0 0 0 0 0 0") && ! playback.hasMixEffects (),
                 "a channel copy should move its Poly and direction, and write no mix settings:\n" + playback.toText ());
        std::cout << "PASS: the mix effects read as the firmware's defaults, and edits write them\n";
    }

    void testParameters ()
    {
        using namespace ExtendedParameterList;
        const ExtendedSettings defaults;
        for (const auto& parameter : getParameters ())
        {
            const auto zoneIndex { parameter.scope == Scope::zone ? 2 : 0 };
            const auto channelIndex { parameter.scope == Scope::preset ? 0 : 3 };
            require (findParameter (parameter.scope, parameter.name.toLowerCase ()) == &parameter, parameter.name + " is not found by its name");

            // the default value, set again, leaves a preset with no settings
            auto settings { defaults };
            parameter.setValue (settings, channelIndex, zoneIndex, parameter.getValue (defaults, channelIndex, zoneIndex));
            require (settings.toText ().isEmpty (), parameter.name + " at its default should write nothing: " + settings.toText ());
            require (getText (parameter, defaults, channelIndex, zoneIndex).isNotEmpty (), parameter.name + " has no text");

            // the ends of its range, or its last label, read back as they were set
            std::vector<juce::var> values;
            switch (parameter.kind)
            {
                case Kind::boolean: values = { true }; break;
                case Kind::enumeration: values = { parameter.labels.size () - 1 }; break;
                case Kind::cvInput: values = { "8C" }; break;
                case Kind::cvRoute: values = { makeCvRouteValue ({ ExtendedFirmware::kCvSourceMax, -100 }), makeCvRouteValue ({ 0, 37 }) }; break;
                case Kind::integer:
                case Kind::real: values = { parameter.minimum, parameter.maximum }; break;
            }
            for (const auto& value : values)
            {
                auto edited { defaults };
                parameter.setValue (edited, channelIndex, zoneIndex, value);
                const auto readBack { parameter.getValue (edited, channelIndex, zoneIndex) };
                const auto isSame { parameter.kind == Kind::cvRoute ? getCvRoute (readBack) == getCvRoute (value)
                                                                    : (parameter.kind == Kind::real ? juce::approximatelyEqual (static_cast<double> (readBack), static_cast<double> (value))
                                                                                                    : readBack == value) };
                require (isSame, parameter.name + " set to " + juce::JSON::toString (value) + " reads back as " + juce::JSON::toString (readBack));
            }
        }

        // the pages
        const auto pageOf = [] (Scope scope, const char* name) { return findParameter (scope, name)->page; };
        require (pageOf (Scope::zone, "EqOwn") == Page::eq && pageOf (Scope::channel, "FilterRightOffset") == Page::filter && pageOf (Scope::channel, "GrainPanCv") == Page::grain &&
                 pageOf (Scope::zone, "TimeLockBeats") == Page::timeLock && pageOf (Scope::channel, "CompSidechain") == Page::comp && pageOf (Scope::channel, "SendPoint") == Page::sends &&
                 pageOf (Scope::channel, "DelaySendCv") == Page::sends && pageOf (Scope::preset, "MixChorusRate") == Page::reverb && pageOf (Scope::preset, "MixDelayTempo") == Page::delay &&
                 pageOf (Scope::preset, "MixCompRatio") == Page::mixComp, "a parameter is on the wrong page");

        // the texts the module shows
        using namespace ExtendedFirmware;
        require (getQText (0, 0) == "Shelf" && getQText (kEqBandMid, 0) == "Auto" && getQText (2, 1) == "0.50" && getQText (1, 9) == "1.00" && getQText (1, 41) == "16.0" && getQText (1, 17) == "2.00",
                 "Q texts should be as the module shows them: " + getQText (2, 1) + " " + getQText (1, 9) + " " + getQText (1, 41));
        require (getFrequencyText (0) == "20.0 Hz" && getFrequencyText (kFrequencyStep150Hz) == "150.4 Hz" && getFrequencyText (638) == "798 Hz" &&
                 getFrequencyText (kFrequencyStep1kHz) == "1.000 kHz" && getFrequencyText (kFrequencyStep10kHz) == "10.02 kHz" && getFrequencyText (kFrequencyStepMax) == "20.00 kHz",
                 "frequency texts should be as the module shows them: " + getFrequencyText (kFrequencyStep150Hz) + " " + getFrequencyText (kFrequencyStep10kHz));
        require (getReverbDecayText (25, 1) == "2.5 s" && getReverbDecayText (25, kMixAlgoGated) == "125 ms" && hasMixAlgoChorus (0) && ! hasMixAlgoChorus (1) && hasMixAlgoChorus (8),
                 "reverb texts should be as the module shows them");
        auto textOf = [&defaults] (Scope scope, const char* name, juce::var value) { return getText (*findParameter (scope, name), value, defaults); };
        require (textOf (Scope::channel, "EqMidGain", -4.5) == "-4.5 dB" && textOf (Scope::channel, "EqHpf", 0) == "Off" && textOf (Scope::channel, "EqHpf", 80) == "80 Hz" &&
                 textOf (Scope::channel, "EqLowFreq", 150) == "150.4 Hz" && textOf (Scope::channel, "EqLowQ", 0) == "Shelf" && textOf (Scope::channel, "FilterType", 1) == "LP 24" &&
                 textOf (Scope::channel, "GrainSize", 60.0) == "60.0 ms" && textOf (Scope::channel, "GrainOverlap", 400) == "4.00 grains" && textOf (Scope::channel, "GrainSlide", -5.5) == "-5.5 %" &&
                 textOf (Scope::channel, "GrainSkew", 0) == "+0" && textOf (Scope::channel, "TimeLockSpeed", 100.0) == "100.0%" && textOf (Scope::channel, "TimeLockClockPulses", 0) == "4 PPQN" &&
                 textOf (Scope::zone, "TimeLockBeats", 0) == "Auto" && textOf (Scope::channel, "CompThreshold", 20) == "-20 dB" && textOf (Scope::channel, "CompGain", 6) == "+6 dB" &&
                 textOf (Scope::channel, "ReverbSend", 30) == "30%" && textOf (Scope::preset, "MixReverbDecay", 2.5) == "2.5 s" && textOf (Scope::channel, "GrainOn", true) == "On" &&
                 textOf (Scope::channel, "EqLowFreqCv", makeCvRouteValue ({ 0, 50 })) == "1A +0.50" && textOf (Scope::preset, "MixDelayLevelCv", makeCvRouteValue ({})) == "Off +1.00",
                 "parameter texts should be as the module shows them");

        // typed values, in the units the module shows
        auto valueOf = [&defaults] (Scope scope, const char* name, const char* text) { return getValueFromText (*findParameter (scope, name), text, defaults); };
        require (valueOf (Scope::channel, "EqLowFreq", "1.2k") == juce::var (1200.0) && valueOf (Scope::channel, "FilterCutoff", "2.5 kHz") == juce::var (2500.0) &&
                 valueOf (Scope::channel, "EqLowFreq", "150.4 Hz") == juce::var (150.4) && ! valueOf (Scope::channel, "EqLowFreq", "abc").has_value () &&
                 valueOf (Scope::channel, "EqMidQ", "Auto") == juce::var (0) && valueOf (Scope::channel, "EqMidQ", "1.00") == juce::var (9) && valueOf (Scope::channel, "EqMidQ", "16") == juce::var (41) &&
                 valueOf (Scope::channel, "EqMidQ", "0.1") == juce::var (1) && valueOf (Scope::channel, "EqHpf", "Off") == juce::var (0) && valueOf (Scope::channel, "EqHpf", "80 Hz") == juce::var (80) &&
                 valueOf (Scope::channel, "EqMidGain", "-4.5 dB") == juce::var (-4.5) && valueOf (Scope::channel, "GrainOverlap", "4.00 grains") == juce::var (400) &&
                 valueOf (Scope::zone, "TimeLockBeats", "auto") == juce::var (0) && valueOf (Scope::channel, "CompThreshold", "-20 dB") == juce::var (20) &&
                 valueOf (Scope::preset, "MixReverbDecay", "2.5 s") == juce::var (2.5) && ! valueOf (Scope::channel, "FilterType", "1").has_value () &&
                 valueOf (Scope::channel, "TimeLockClockPulses", "5") == juce::var (4) && valueOf (Scope::channel, "TimeLockClockPulses", "30 PPQN") == juce::var (24) &&
                 findParameter (Scope::channel, "TimeLockClockPulses")->valueSteps.size () == 9,
                 "typed values should read as the module shows them");
        auto gated { defaults };
        gated.setMixValue (getMixBusOffset (reverbAlgo), kMixAlgoGated);
        require (getValueFromText (*findParameter (Scope::preset, "MixReverbDecay"), "125 ms", gated) == juce::var (2.5), "a gate's length should read back as its Decay");
        // every number shown reads back as a value shown the same (0 and 4 PPQN are the same to the module)
        for (const auto& parameter : getParameters ())
            if (parameter.kind == Kind::integer || parameter.kind == Kind::real)
                for (const auto& value : { parameter.minimum, parameter.maximum })
                {
                    auto settings { defaults };
                    parameter.setValue (settings, 0, 0, value);
                    const auto shownText { getText (parameter, settings, 0, 0) };
                    const auto readBack { getValueFromText (parameter, shownText, settings) };
                    require (readBack.has_value () && getText (parameter, readBack.value (), settings) == shownText,
                             parameter.name + " shown as " + shownText + " does not read back as the same value");
                }

        // a zone edited while it follows its channel takes a copy of the channel's EQ or filter first
        auto settings { ExtendedSettings::fromText (getExtraLines ("prst001.yml")) };
        settings.takeChannelEq (0, 2);
        settings.takeChannelFilter (0, 2);
        require (settings.channels [0].zones [2].eq.own && settings.channels [0].zones [2].eq.hasSameSettings (settings.channels [0].eq) && settings.channels [0].zones [2].filter.own &&
                 settings.channels [0].zones [2].filter.hasSameSettings (settings.channels [0].filter) && settings.toText ().contains ("EQ1Z3 : 1 80 150 30 0 1000 -45 12 10021 0 0"),
                 "the zone should have a copy of its channel's EQ and filter:\n" + settings.toText ());
        settings.channels [0].zones [2].eq.own = false;
        settings.channels [0].zones [2].filter.own = false;
        require (settings.toText () == ExtendedSettings::fromText (getExtraLines ("prst001.yml")).toText (), "a zone that follows its channel again writes no lines of its own");
        std::cout << "PASS: every parameter reads back what is set, and shows the module's text\n";
    }

    void testResponse ()
    {
        using namespace ExtendedResponse;
        auto requireLevel = [] (double level, double expected, juce::String what)
        {
            require (std::abs (level - expected) < 0.02, what + " should be " + juce::String (expected, 3) + " dB, not " + juce::String (level, 3));
        };
        require (std::abs (getPosition (kMinimumHz)) < 1e-9 && std::abs (getPosition (kMaximumHz) - 1.0) < 1e-9 && std::abs (getFrequency (getPosition (1000.0)) - 1000.0) < 1e-6,
                 "the graph's scale should run from 20 Hz to 20 kHz");

        // the expected levels were worked out with a transcription of the firmware's src/eq_math.c and ext/filter_curve.c
        ExtendedEq flat;
        for (const auto hz : { 20.0, 1000.0, 20000.0 })
            requireLevel (getEqLevel (flat, hz), 0.0, "a flat EQ at " + juce::String (hz));
        ExtendedEq eq;
        eq.on = true;
        eq.hpf = 80;
        eq.gain = { 30, -45, 100 };
        eq.q = { 0, 12, 0 };
        const std::vector<std::pair<double, double>> eqLevels { { 30.0, -22.58 }, { 80.0, -0.255 }, { 150.0, 1.344 }, { 1000.0, -4.498 }, { 10000.0, 4.953 }, { 15000.0, 9.222 } };
        for (const auto& [hz, expected] : eqLevels)
            requireLevel (getEqLevel (eq, hz), expected, "the EQ at " + juce::String (hz) + " Hz");
        ExtendedEq midEq;
        midEq.gain = { 0, 60, 0 };
        requireLevel (getEqLevel (midEq, 1000.0), 6.0, "the Mid band's own bell at its frequency");
        requireLevel (getEqLevel (midEq, 100.0), 0.065, "the Mid band's own bell three octaves away");

        struct FilterCase { int type; int cutoff; int resonance; int extra; std::array<double, 3> levels; };
        const std::vector<FilterCase> filterCases {
            { 2, 677, 0, 50, { -0.086, -6.021, -20.181 } },  // LP 12, 6 dB down at the cutoff
            { 1, 677, 0, 50, { -0.172, -12.041, -40.361 } }, // LP 24, 12 dB down
            { 7, 638, 55, 50, { 0.762, -15.905, -0.674 } },  // Notch 24
            { 9, 677, 30, 30, { -5.951, -1.842, -20.464 } }, // Band Stop
            { 10, 677, 40, 70, { -5.948, -1.119, -9.32 } },  // Dual L/BP
            { 5, 800, 80, 50, { -104.891, -24.421, 1.672 } } };
        for (const auto& filterCase : filterCases)
        {
            ExtendedFilter filter;
            filter.type = filterCase.type;
            filter.cutoff = filterCase.cutoff;
            filter.resonance = filterCase.resonance;
            filter.extra = filterCase.extra;
            const std::array<double, 3> frequencies { 100.0, 1000.0, 3000.0 };
            for (auto index { 0 }; index < 3; ++index)
                requireLevel (getFilterLevel (filter, frequencies [static_cast<size_t> (index)], false), filterCase.levels [static_cast<size_t> (index)],
                              "filter type " + juce::String (filterCase.type) + " at " + juce::String (frequencies [static_cast<size_t> (index)]) + " Hz");
        }
        ExtendedFilter rightFilter;
        rightFilter.type = 1;
        rightFilter.cutoff = 638;
        rightFilter.resonance = 55;
        rightFilter.right = -12;
        requireLevel (getFilterLevel (rightFilter, 700.0, true), -1.757, "the right side, 120 cents lower");
        require (std::abs (getFilterLevel (rightFilter, 700.0, false) + 1.757) > 0.5, "the left side should not move with the right's offset");
        require (std::abs (getFilterLevel (ExtendedFilter {}, 1000.0, false)) < 1e-9, "a filter that is Off is 0 dB");
        std::cout << "PASS: the EQ and filter responses are the firmware's\n";
    }

    void testExtensionDetection ()
    {
        const auto card { juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("A8ExtendedTests", "") };
        const auto folder { card.getChildFile ("Drums") };
        require (folder.createDirectory ().wasOk (), "could not create the test folder");
        require (! ExtendedFirmware::isExtensionInstalled (folder), "a card without ext-*.bin should not have the extension");
        require (card.getChildFile ("ext-0123456789abcdef.bin").replaceWithText ("x"), "could not write the extension");
        const auto found { ExtendedFirmware::isExtensionInstalled (folder) && ExtendedFirmware::isExtensionInstalled (card) };
        card.deleteRecursively ();
        require (found, "ext-*.bin at the root of the card should be found from its folders");
        std::cout << "PASS: the extension is found at the root of a card\n";
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI initialise;
    auto result { 0 };
    try
    {
        require (argc == 2, "Usage: A8ManagerExtendedTests --frequencies | --read | --formats | --edits | --moves | --mix | --detect | --parameters | --response");
        const juce::String selection { argv[1] };
        if (selection == "--frequencies")
            testFrequencies ();
        else if (selection == "--read")
            testReadsFixtures ();
        else if (selection == "--formats")
            testOlderAndNewerFormats ();
        else if (selection == "--edits")
            testEditsAndLimits ();
        else if (selection == "--moves")
            testMoves ();
        else if (selection == "--mix")
            testMixEffects ();
        else if (selection == "--detect")
            testExtensionDetection ();
        else if (selection == "--parameters")
            testParameters ();
        else if (selection == "--response")
            testResponse ();
        else
            require (false, "Unknown test selection: " + selection);
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL: " << error.what () << '\n';
        result = 1;
    }
    ParameterPresetsSingleton::deleteInstance ();
    return result;
}
