#pragma once

#include <JuceHeader.h>
#include "ExtendedSettings.h"

// the extended firmware's settings (see ExtendedFirmware.h) as a list of named parameters, in the units the firmware shows
// (Hz, dB, ms, %), for every editor of them: a8cli's parameters, and the application's editor. values are read from and
// written to ExtendedSettings, at a channel and zone index
namespace ExtendedParameterList
{
    enum class Scope
    {
        preset,
        channel,
        zone
    };

    enum class Kind
    {
        integer,     // int
        real,        // double
        boolean,     // bool, labels [0] = false, [1] = true
        enumeration, // int index into labels
        cvInput,     // a CV input name: "Off", "0A" to "8C"
        cvRoute      // an object of a CV input name, "input", and an amount from -1 to 1, "amount"
    };

    // where an editor shows a parameter, as the module's pages group them
    enum class Page
    {
        eq,
        filter,
        grain,
        timeLock,
        comp,
        sends,
        reverb,
        delay,
        mixComp,
        playback
    };

    struct Parameter
    {
        juce::String name; // ie. "EqLowFreq"
        Scope scope;
        Kind kind;
        juce::var minimum; // void for enumerations, booleans, and CV inputs
        juce::var maximum;
        juce::StringArray labels;
        bool allowsRelativeCvInputs { true }; // 0A to 0C need a channel, so the mix effects' own routes can not use them
        juce::String description;
        std::function<juce::var (const ExtendedSettings& settings, int channelIndex, int zoneIndex)> getValue;
        std::function<void (ExtendedSettings& settings, int channelIndex, int zoneIndex, const juce::var& value)> setValue;
        // the channel's stock settings the module changes with this one (ie. Ping-Pong sets the Loop Mode to Loop), which every
        // editor applies after setValue, and their names in the preset file
        std::function<void (juce::ValueTree channelVT, const juce::var& value)> setStockValues;
        juce::StringArray stockParameterNames;

        // for editors
        Page page { Page::eq };
        double step { 1.0 };       // the smallest change of a number, ie. 0.1 dB, or 0.01 for a CV amount
        bool isFrequency { false }; // a frequency in Hz, which moves in the firmware's steps of 1/120 octave
        juce::String unit;          // shown after a number, ie. " dB"
        juce::Array<int> valueSteps; // when not empty, the only values the module steps through, in order (ie. PPQN 1, 2, 4 ... 96)
        // the text the module shows for a value, when it is not the number and its unit (ie. "Shelf" for a Q of 0). the
        // settings give the context, ie. the reverb's algorithm for its Decay
        std::function<juce::String (const juce::var& value, const ExtendedSettings& settings)> getValueText;
        // the value of a text typed in the units getValueText shows, when they are not the value's (ie. a Q of "2.0")
        std::function<std::optional<juce::var> (const juce::String& text, const ExtendedSettings& settings)> getValueFromText;
    };

    // every parameter, in a fixed order
    const std::vector<Parameter>& getParameters ();
    // name is matched without regard to case
    const Parameter* findParameter (Scope scope, juce::String name);

    // the value as the module shows it: labels, a CV route as "1A +0.50", or the number with its unit
    juce::String getText (const Parameter& parameter, const ExtendedSettings& settings, int channelIndex, int zoneIndex);
    juce::String getText (const Parameter& parameter, const juce::var& value, const ExtendedSettings& settings);
    // a number typed as the module shows it, ie. "1.2k" or "1.2 kHz", "Shelf", "-4.5 dB", "Off". nothing when the text is not
    // a number of an integer or real parameter. the value is not limited to the parameter's range
    std::optional<juce::var> getValueFromText (const Parameter& parameter, const juce::String& text, const ExtendedSettings& settings);

    // a CV route as a value: { "input": "1A", "amount": 0.5 }
    juce::var makeCvRouteValue (const ExtendedCvRoute& cvRoute);
    ExtendedCvRoute getCvRoute (const juce::var& value);
}
