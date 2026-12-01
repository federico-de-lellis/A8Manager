#pragma once

#include "ParameterSchema.h"

// the settings of the extended firmware (Tallent Edition), as parameters. they are listed in ExtendedParameterList, kept in
// the preset's extra lines, and read and written through ExtendedSettings, in the units the firmware shows (Hz, dB, ms, %)
namespace Cli
{
    namespace ExtendedParameters
    {
        void addParameters (std::vector<ParameterInfo>& parameterList);

        // whether to treat a preset as one for the extended firmware: as firmware says, or, when it is automatic, when the
        // preset has extended settings or the card it is on has the firmware's extension
        bool isExtendedFirmware (Firmware firmware, juce::File presetFile, juce::ValueTree presetVT);
        juce::String getFirmwareName (Firmware firmware);
        std::optional<Firmware> getFirmwareFromName (juce::String firmwareName);
    }
}
