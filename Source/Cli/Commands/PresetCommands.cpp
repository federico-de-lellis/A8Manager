#include "PresetCommands.h"
#include "ExtendedParameters.h"
#include "ParameterSchema.h"
#include "PresetFiles.h"
#include "PresetEdits.h"
#include "Assimil8or/FileTypeHelpers.h"
#include "Assimil8or/Extended/ExtendedSettings.h"
#include "Assimil8or/Preset/PresetProperties.h"

namespace Cli
{
    namespace PresetCommands
    {
        namespace
        {
            juce::var getParameterValues (ParameterScope scope, juce::ValueTree sectionVT, bool includeDefaults, bool includeExtendedDefaults)
            {
                VarObject parameterValues;
                for (const auto& parameterInfo : ParameterSchema::getParameters ())
                {
                    if (parameterInfo.scope != scope)
                        continue;
                    const auto value { parameterInfo.getValue (sectionVT) };
                    // the name is always written to the preset file, so it is always reported
                    const auto isName { scope == ParameterScope::preset && parameterInfo.name == "Name" };
                    if ((parameterInfo.isExtended ? includeExtendedDefaults : includeDefaults) || isName || ! ParameterSchema::isDefaultValue (parameterInfo, value))
                        parameterValues.set (parameterInfo.name, value);
                }
                return parameterValues;
            }

            // values A8Manager could not save as they are (ie. a sample in zone 2 of a channel whose zone 1 is empty)
            juce::StringArray getUnsavableValueWarnings (const LoadedPreset& loadedPreset)
            {
                juce::StringArray warnings;
                const auto savedPresetVT { PresetEdits::reparse (PresetEdits::render (loadedPreset.file, loadedPreset.presetVT)) };
                for (const auto& fieldChange : PresetEdits::diffPresets (loadedPreset.presetVT, savedPresetVT))
                    warnings.add (fieldChange.path + " would not be kept if A8Manager saved this preset");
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

        juce::var getPresetData (juce::ValueTree presetVT, bool includeDefaults, std::optional<int> onlyChannel, bool includeExtendedDefaults)
        {
            PresetProperties presetProperties (presetVT, PresetProperties::WrapperType::client, PresetProperties::EnableCallbacks::no);
            // channels and zones with extended firmware settings are reported, also when they are not used otherwise
            const auto extendedSettings { ExtendedSettings::fromPreset (presetVT) };
            juce::Array<juce::var> channelList;
            presetProperties.forEachChannel ([includeDefaults, includeExtendedDefaults, onlyChannel, &extendedSettings, &channelList] (juce::ValueTree channelVT, int channelIndex)
            {
                const auto channelNumber { channelIndex + 1 };
                if (onlyChannel.has_value () && onlyChannel.value () != channelNumber)
                    return true;
                if (! includeDefaults && ! onlyChannel.has_value () && ! PresetFiles::isChannelWritten (channelVT) && ! extendedSettings.hasChannelSettings (channelIndex))
                    return true;

                ChannelProperties channelProperties (channelVT, ChannelProperties::WrapperType::client, ChannelProperties::EnableCallbacks::no);
                juce::Array<juce::var> zoneList;
                channelProperties.forEachZone ([includeDefaults, includeExtendedDefaults, channelIndex, &extendedSettings, &zoneList] (juce::ValueTree zoneVT, int zoneIndex)
                {
                    if (includeDefaults || PresetFiles::isZoneUsed (zoneVT) || extendedSettings.hasZoneSettings (channelIndex, zoneIndex))
                        zoneList.add (VarObject ().set ("zone", zoneIndex + 1)
                                                  .set ("parameters", getParameterValues (ParameterScope::zone, zoneVT, includeDefaults, includeExtendedDefaults)));
                    return true;
                });
                channelList.add (VarObject ().set ("channel", channelNumber)
                                             .set ("parameters", getParameterValues (ParameterScope::channel, channelVT, includeDefaults, includeExtendedDefaults))
                                             .set ("zones", zoneList));
                return true;
            });

            return VarObject ().set ("parameters", getParameterValues (ParameterScope::preset, presetVT, includeDefaults, includeExtendedDefaults))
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
                                            .set ("parseErrors", loadedPreset.parseErrorsVT.getNumChildren ())
                                            .set ("extraLines", juce::StringArray::fromLines (presetProperties.getExtraLines ()).size ()));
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
            const auto isExtendedFirmware { ExtendedParameters::isExtendedFirmware (args.firmware, args.presetFile, loadedPreset.presetVT) };
            auto presetData { getPresetData (loadedPreset.presetVT, args.includeDefaults, args.channel, args.includeDefaults && isExtendedFirmware) };
            PresetProperties presetProperties (loadedPreset.presetVT, PresetProperties::WrapperType::client, PresetProperties::EnableCallbacks::no);
            VarObject resultData;
            resultData.set ("file", args.presetFile.getFullPathName ())
                      .set ("number", loadedPreset.fileNumber)
                      .set ("id", presetProperties.getId ())
                      .set ("parseErrors", PresetFiles::getParseErrorList (loadedPreset))
                      .set ("parameters", presetData ["parameters"])
                      .set ("extendedFirmware", isExtendedFirmware)
                      .set ("extraLines", juce::var (juce::StringArray::fromLines (presetProperties.getExtraLines ())))
                      .set ("otherExtraLines", juce::var (juce::StringArray::fromLines (ExtendedSettings::fromPreset (loadedPreset.presetVT).getUncoveredText ())))
                      .set ("channels", presetData ["channels"]);

            auto result { CommandResult::success (commandName, resultData) };
            result.warnings = getUnsavableValueWarnings (loadedPreset);
            if (const auto idWarning { getPresetIdWarning (loadedPreset) }; idWarning.isNotEmpty ())
                result.warnings.add (idWarning);
            return result;
        }
    }
}
