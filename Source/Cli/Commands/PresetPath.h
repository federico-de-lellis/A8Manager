#pragma once

#include "CommandResult.h"
#include "ParameterSchema.h"

// parameter paths name one or more parameters in a preset:
//
//     Name                       preset parameter (also preset.Name)
//     channel.3.Pitch            channel parameter, channels are 1-8
//     channel.3.zone.2.Sample    zone parameter, zones are 1-8
//
// channel and zone numbers can also be '*' (all), a range '1-4', or a list '1,3,5'. names ignore case
namespace Cli
{
    struct ParameterTarget
    {
        const ParameterInfo* parameterInfo { nullptr };
        int channelIndex { -1 }; // 0 based, -1 for preset parameters
        int zoneIndex { -1 };    // 0 based, -1 for preset and channel parameters

        // the canonical path, ie. channel.3.zone.2.Sample
        juce::String getPath () const;
        juce::ValueTree getSection (juce::ValueTree presetVT) const;
    };

    struct ResolvedPath
    {
        std::vector<ParameterTarget> targets;
        ErrorCode errorCode { ErrorCode::none };
        juce::String errorMessage;
    };

    namespace PresetPath
    {
        ResolvedPath resolve (const juce::String& path);
        juce::String makePath (const ParameterInfo& parameterInfo, int channelIndex, int zoneIndex);
    }
}
