#pragma once

#include <JuceHeader.h>

// describes every preset, channel, and zone parameter: its name in the preset file, its type, and how to read and write
// it through the Preset/Channel/ZoneProperties wrappers. ranges and defaults are not stored here, they are read from the
// Min/Max/Default parameter presets (Source/Assimil8or/Preset/Data/*.xml), so there is one source of truth for them
namespace Cli
{
    enum class ParameterScope
    {
        preset,
        channel,
        zone
    };

    // the firmware a preset is for. automatic decides from the preset and the card (see ExtendedParameters)
    enum class Firmware
    {
        automatic,
        stock,
        extended
    };

    enum class ParameterType
    {
        integer,          // int
        real,             // double
        boolean,          // bool, labels [0] = false, [1] = true
        enumeration,      // int index into labels
        choice,           // one of the strings in labels
        text,             // free text
        cvInput,          // "Off", or a CV input such as "1A"
        cvInputAndAmount, // { input, amount }
        sampleOffset,     // sample position, or null when not set
        loopLength        // number of samples (fractional below 2048), or null when not set
    };

    struct ParameterInfo
    {
        juce::String name;           // the key used in the preset file, ie. "Pitch"
        juce::Identifier propertyId; // the ValueTree property, ie. "pitch"
        ParameterScope scope;
        ParameterType type;
        juce::StringArray labels;
        bool allowsRelativeCvInputs { true }; // 0A, 0B, 0C are only valid for channel parameters
        // a setting of the extended firmware, kept in the preset's extra lines. its range and description are given here, as
        // it is not in the parameter presets or the application's tooltips
        bool isExtended { false };
        juce::var minimum;
        juce::var maximum;
        juce::String description;
        std::function<juce::var (juce::ValueTree)> getValue;
        std::function<void (juce::ValueTree, const juce::var&)> setValue;
        // the channel's stock parameters that an extended one changes with it (ie. PingPong sets LoopMode)
        juce::StringArray changesStockParameters;
    };

    namespace ParameterSchema
    {
        const std::vector<ParameterInfo>& getParameters ();
        // name is matched without regard to case
        const ParameterInfo* findParameter (ParameterScope scope, juce::String name);

        juce::String getScopeName (ParameterScope scope);
        std::optional<ParameterScope> getScopeFromName (juce::String scopeName);
        juce::String getTypeName (ParameterType type);

        // the parameter's ValueTree in the default/min/max parameter presets
        juce::ValueTree getParameterPresetSection (juce::String parameterPresetType, ParameterScope scope);
        juce::var getDefaultValue (const ParameterInfo& parameterInfo);
        // void when the parameter has no fixed numeric range (ie. text, or sample positions which depend on the sample)
        juce::var getMinimum (const ParameterInfo& parameterInfo);
        juce::var getMaximum (const ParameterInfo& parameterInfo);
        juce::StringArray getAllowedCvInputs (const ParameterInfo& parameterInfo);
        juce::String getDescription (const ParameterInfo& parameterInfo);

        bool isDefaultValue (const ParameterInfo& parameterInfo, const juce::var& value);
        // the value as text, using labels for enumerations and booleans
        juce::String formatValue (const ParameterInfo& parameterInfo, const juce::var& value);
        // everything known about a parameter, for 'params list'
        juce::var describe (const ParameterInfo& parameterInfo);
    }
}
