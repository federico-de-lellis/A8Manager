#include "PresetFiles.h"
#include "CommandResult.h"
#include "Assimil8or/Assimil8orPreset.h"
#include "Assimil8or/FileTypeHelpers.h"
#include "Assimil8or/Fixer/FixerHelpers.h"
#include "ParameterSchema.h"
#include "Assimil8or/Preset/ParameterPresetListProperties.h"
#include "Assimil8or/Preset/PresetHelpers.h"
#include "Assimil8or/Preset/PresetProperties.h"
#include "oolib/ValueTree/ValueTreeHelpers.h"

namespace Cli
{
    namespace PresetFiles
    {
        LoadedPreset load (juce::File presetFile)
        {
            juce::StringArray fileContents;
            presetFile.readLines (fileContents);

            Assimil8orPreset assimil8orPreset;
            assimil8orPreset.parse (fileContents);

            LoadedPreset loadedPreset;
            loadedPreset.file = presetFile;
            loadedPreset.presetVT = assimil8orPreset.getPresetVT ().createCopy ();
            loadedPreset.parseErrorsVT = assimil8orPreset.getParseErrorsVT ().createCopy ();
            if (FileTypeHelpers::isPresetFile (presetFile))
                if (const auto presetNumber { FileTypeHelpers::getPresetNumberFromName (presetFile) }; presetNumber != FileTypeHelpers::kBadPresetNumber)
                    loadedPreset.fileNumber = presetNumber;
            return loadedPreset;
        }

        juce::Array<juce::File> findPresetFiles (juce::File folder)
        {
            return FixerHelpers::findPresetFiles (folder);
        }

        juce::var getParseErrorList (const LoadedPreset& loadedPreset)
        {
            juce::Array<juce::var> parseErrorList;
            ValueTreeHelpers::forEachChildOfType (loadedPreset.parseErrorsVT, "ParseError", [&parseErrorList] (juce::ValueTree parseErrorVT)
            {
                parseErrorList.add (VarObject ().set ("type", parseErrorVT.getProperty ("type"))
                                                .set ("description", parseErrorVT.getProperty ("description")));
                return true;
            });
            return parseErrorList;
        }

        bool isZoneUsed (juce::ValueTree zoneVT)
        {
            ZoneProperties zoneProperties (zoneVT, ZoneProperties::WrapperType::client, ZoneProperties::EnableCallbacks::no);
            return zoneProperties.getSample ().isNotEmpty ();
        }

        std::vector<std::pair<juce::File, juce::StringArray>> findSampleReferences (juce::File folder, const juce::String& sampleName)
        {
            std::vector<std::pair<juce::File, juce::StringArray>> references;
            for (const auto& reference : FixerHelpers::findSampleReferences (folder, sampleName))
            {
                juce::StringArray paths;
                for (const auto& [channelIndex, zoneIndex] : reference.zones)
                    paths.add ("channel." + juce::String (channelIndex + 1) + ".zone." + juce::String (zoneIndex + 1) + ".Sample");
                references.emplace_back (reference.presetFile, paths);
            }
            return references;
        }

        bool isChannelWritten (juce::ValueTree channelVT)
        {
            // the same test Assimil8orPreset::getFileContents makes
            ChannelProperties channelProperties (channelVT, ChannelProperties::WrapperType::client, ChannelProperties::EnableCallbacks::no);
            const auto defaultChannelVT { ParameterSchema::getParameterPresetSection (ParameterPresetListProperties::DefaultParameterPresetType, ParameterScope::channel) };
            return isZoneUsed (channelProperties.getZoneVT (0)) || ! PresetHelpers::areChannelsEqual (channelVT, defaultChannelVT);
        }
    }
}
