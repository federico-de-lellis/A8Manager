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
    };

    // every parameter, in a fixed order
    const std::vector<Parameter>& getParameters ();
    // name is matched without regard to case
    const Parameter* findParameter (Scope scope, juce::String name);

    // a CV route as a value: { "input": "1A", "amount": 0.5 }
    juce::var makeCvRouteValue (const ExtendedCvRoute& cvRoute);
    ExtendedCvRoute getCvRoute (const juce::var& value);
}
