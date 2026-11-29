#pragma once

#include "CommandResult.h"

namespace Cli
{
    namespace PresetCommands
    {
        struct ListArgs
        {
            juce::File folder;
        };
        CommandResult list (const ListArgs& args);

        struct ShowArgs
        {
            juce::File presetFile;
            bool includeDefaults { false }; // also report parameters at their default value, and unused channels/zones
            std::optional<int> channel;     // 1-8, when only one channel is wanted
        };
        CommandResult show (const ShowArgs& args);

        // the preset as data: the preset parameters, then each channel with its zones. used by show, and by commands that
        // report what a preset contains
        juce::var getPresetData (juce::ValueTree presetVT, bool includeDefaults, std::optional<int> onlyChannel);
    }
}
