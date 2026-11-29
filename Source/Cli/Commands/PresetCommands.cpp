#include "PresetCommands.h"
#include "ParameterSchema.h"
#include "PresetFiles.h"
#include "Assimil8or/FileTypeHelpers.h"
#include "Assimil8or/Preset/PresetProperties.h"

namespace Cli
{
    namespace PresetCommands
    {
        namespace
        {
            juce::var getParameterValues (ParameterScope scope, juce::ValueTree sectionVT, bool includeDefaults)
            {
                VarObject parameterValues;
                for (const auto& parameterInfo : ParameterSchema::getParameters ())
                {
                    if (parameterInfo.scope != scope)
                        continue;
                    const auto value { parameterInfo.getValue (sectionVT) };
                    // the name is always written to the preset file, so it is always reported
                    const auto isName { scope == ParameterScope::preset && parameterInfo.name == "Name" };
                    if (includeDefaults || isName || ! ParameterSchema::isDefaultValue (parameterInfo, value))
                        parameterValues.set (parameterInfo.name, value);
                }
                return parameterValues;
            }

            // channels whose first zone is empty are not written, so any samples in their later zones would be lost
            juce::StringArray getDroppedChannelWarnings (juce::ValueTree presetVT)
            {
                juce::StringArray warnings;
                PresetProperties presetProperties (presetVT, PresetProperties::WrapperType::client, PresetProperties::EnableCallbacks::no);
                presetProperties.forEachChannel ([&warnings] (juce::ValueTree channelVT, int channelIndex)
                {
                    if (PresetFiles::isChannelWritten (channelVT))
                        return true;
                    ChannelProperties channelProperties (channelVT, ChannelProperties::WrapperType::client, ChannelProperties::EnableCallbacks::no);
                    channelProperties.forEachZone ([&warnings, channelIndex] (juce::ValueTree zoneVT, int zoneIndex)
                    {
                        if (! PresetFiles::isZoneUsed (zoneVT))
                            return true;
                        warnings.add ("channel " + juce::String (channelIndex + 1) + " has a sample in zone " + juce::String (zoneIndex + 1) +
                                      " but zone 1 is empty, so the channel is not saved in the preset file");
                        return false;
                    });
                    return true;
                });
                return warnings;
            }

            juce::String getPresetIdWarning (const LoadedPreset& loadedPreset)
            {
                PresetProperties presetProperties (loadedPreset.presetVT, PresetProperties::WrapperType::client, PresetProperties::EnableCallbacks::no);
                if (loadedPreset.fileNumber != 0 && presetProperties.getId () != loadedPreset.fileNumber)
                    return "the file is preset " + juce::String (loadedPreset.fileNumber) + " but says 'Preset " + juce::String (presetProperties.getId ()) +
                           "'. the file name is what the Assimil8or uses, and A8Manager corrects the number when saving";
                return {};
            }
        }

        juce::var getPresetData (juce::ValueTree presetVT, bool includeDefaults, std::optional<int> onlyChannel)
        {
            PresetProperties presetProperties (presetVT, PresetProperties::WrapperType::client, PresetProperties::EnableCallbacks::no);
            juce::Array<juce::var> channelList;
            presetProperties.forEachChannel ([includeDefaults, onlyChannel, &channelList] (juce::ValueTree channelVT, int channelIndex)
            {
                const auto channelNumber { channelIndex + 1 };
                if (onlyChannel.has_value () && onlyChannel.value () != channelNumber)
                    return true;
                if (! includeDefaults && ! onlyChannel.has_value () && ! PresetFiles::isChannelWritten (channelVT))
                    return true;

                ChannelProperties channelProperties (channelVT, ChannelProperties::WrapperType::client, ChannelProperties::EnableCallbacks::no);
                juce::Array<juce::var> zoneList;
                channelProperties.forEachZone ([includeDefaults, &zoneList] (juce::ValueTree zoneVT, int zoneIndex)
                {
                    if (includeDefaults || PresetFiles::isZoneUsed (zoneVT))
                        zoneList.add (VarObject ().set ("zone", zoneIndex + 1)
                                                  .set ("parameters", getParameterValues (ParameterScope::zone, zoneVT, includeDefaults)));
                    return true;
                });
                channelList.add (VarObject ().set ("channel", channelNumber)
                                             .set ("parameters", getParameterValues (ParameterScope::channel, channelVT, includeDefaults))
                                             .set ("zones", zoneList));
                return true;
            });

            return VarObject ().set ("parameters", getParameterValues (ParameterScope::preset, presetVT, includeDefaults))
                               .set ("channels", channelList);
        }

        CommandResult list (const ListArgs& args)
        {
            const juce::String commandName { "preset.list" };
            if (! args.folder.isDirectory ())
                return CommandResult::failure (commandName, ErrorCode::notFound, "folder not found: " + args.folder.getFullPathName (),
                                               VarObject ().set ("folder", args.folder.getFullPathName ()));

            juce::StringArray warnings;
            juce::Array<juce::var> presetList;
            for (const auto& presetFile : PresetFiles::findPresetFiles (args.folder))
            {
                const auto loadedPreset { PresetFiles::load (presetFile) };
                PresetProperties presetProperties (loadedPreset.presetVT, PresetProperties::WrapperType::client, PresetProperties::EnableCallbacks::no);

                auto numChannels { 0 };
                auto numZones { 0 };
                juce::StringArray sampleList;
                presetProperties.forEachChannel ([&numChannels, &numZones, &sampleList] (juce::ValueTree channelVT, int)
                {
                    if (! PresetFiles::isChannelWritten (channelVT))
                        return true;
                    ++numChannels;
                    ChannelProperties channelProperties (channelVT, ChannelProperties::WrapperType::client, ChannelProperties::EnableCallbacks::no);
                    channelProperties.forEachZone ([&numZones, &sampleList] (juce::ValueTree zoneVT, int)
                    {
                        ZoneProperties zoneProperties (zoneVT, ZoneProperties::WrapperType::client, ZoneProperties::EnableCallbacks::no);
                        if (zoneProperties.getSample ().isNotEmpty ())
                        {
                            ++numZones;
                            sampleList.addIfNotAlreadyThere (zoneProperties.getSample ());
                        }
                        return true;
                    });
                    return true;
                });

                if (loadedPreset.fileNumber < 1 || loadedPreset.fileNumber > FileTypeHelpers::kMaxPresets)
                    warnings.add (presetFile.getFileName () + ": preset numbers must be between 1 and " + juce::String (FileTypeHelpers::kMaxPresets) + ". the Assimil8or ignores this file");
                if (const auto idWarning { getPresetIdWarning (loadedPreset) }; idWarning.isNotEmpty ())
                    warnings.add (presetFile.getFileName () + ": " + idWarning);

                presetList.add (VarObject ().set ("number", loadedPreset.fileNumber)
                                            .set ("file", presetFile.getFullPathName ())
                                            .set ("name", presetProperties.getName ())
                                            .set ("channels", numChannels)
                                            .set ("zones", numZones)
                                            .set ("samples", sampleList.size ())
                                            .set ("parseErrors", loadedPreset.parseErrorsVT.getNumChildren ()));
            }

            auto result { CommandResult::success (commandName, VarObject ().set ("folder", args.folder.getFullPathName ()).set ("presets", presetList)) };
            result.warnings = warnings;
            return result;
        }

        CommandResult show (const ShowArgs& args)
        {
            const juce::String commandName { "preset.show" };
            if (! args.presetFile.existsAsFile ())
                return CommandResult::failure (commandName, ErrorCode::notFound, "preset file not found: " + args.presetFile.getFullPathName (),
                                               VarObject ().set ("file", args.presetFile.getFullPathName ()));
            if (args.channel.has_value () && (args.channel.value () < 1 || args.channel.value () > kNumChannels))
                return CommandResult::failure (commandName, ErrorCode::valueOutOfRange, "channel must be between 1 and " + juce::String (kNumChannels),
                                               VarObject ().set ("channel", args.channel.value ()).set ("min", 1).set ("max", kNumChannels));

            const auto loadedPreset { PresetFiles::load (args.presetFile) };
            auto presetData { getPresetData (loadedPreset.presetVT, args.includeDefaults, args.channel) };
            PresetProperties presetProperties (loadedPreset.presetVT, PresetProperties::WrapperType::client, PresetProperties::EnableCallbacks::no);
            VarObject resultData;
            resultData.set ("file", args.presetFile.getFullPathName ())
                      .set ("number", loadedPreset.fileNumber)
                      .set ("id", presetProperties.getId ())
                      .set ("parseErrors", PresetFiles::getParseErrorList (loadedPreset))
                      .set ("parameters", presetData ["parameters"])
                      .set ("channels", presetData ["channels"]);

            auto result { CommandResult::success (commandName, resultData) };
            result.warnings = getDroppedChannelWarnings (loadedPreset.presetVT);
            if (const auto idWarning { getPresetIdWarning (loadedPreset) }; idWarning.isNotEmpty ())
                result.warnings.add (idWarning);
            return result;
        }
    }
}
