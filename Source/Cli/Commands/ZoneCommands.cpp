#include "ZoneCommands.h"
#include "EditSession.h"
#include "PresetFiles.h"
#include "Assimil8or/Editor/SampleManager/SampleProperties.h"
#include "Assimil8or/Preset/PresetProperties.h"

namespace Cli
{
    namespace ZoneCommands
    {
        juce::String getCommandName (Operation operation)
        {
            switch (operation)
            {
                case Operation::remove: return "zone.delete";
                case Operation::duplicate: return "zone.duplicate";
                case Operation::explode: return "zone.explode";
                case Operation::flip: return "zone.flip";
                case Operation::clear: return "zone.clear";
                case Operation::balance: return "zone.balance";
            }
            jassertfalse;
            return {};
        }

        CommandResult run (const ZoneArgs& args)
        {
            const auto commandName { getCommandName (args.operation) };
            auto fail = [&commandName] (ErrorCode errorCode, const juce::String& message, juce::var details = {})
            {
                return CommandResult::failure (commandName, errorCode, message, details);
            };

            if (! args.presetFile.existsAsFile ())
                return fail (ErrorCode::notFound, "preset file not found: " + args.presetFile.getFullPathName (), VarObject ().set ("file", args.presetFile.getFullPathName ()));
            if (args.channel < 1 || args.channel > kNumChannels)
                return fail (ErrorCode::valueOutOfRange, "channel must be between 1 and " + juce::String (kNumChannels), VarObject ().set ("channel", args.channel).set ("min", 1).set ("max", kNumChannels));
            const auto usesZone { args.operation != Operation::clear && args.operation != Operation::balance };
            if (usesZone && (args.zone < 1 || args.zone > kNumZones))
                return fail (ErrorCode::valueOutOfRange, "zone must be between 1 and " + juce::String (kNumZones), VarObject ().set ("zone", args.zone).set ("min", 1).set ("max", kNumZones));

            const auto loadedPreset { PresetFiles::load (args.presetFile) };
            if (loadedPreset.hasParseErrors () && ! args.writeOptions.allowParseErrors)
                return PresetEdits::parseErrorFailure (commandName, loadedPreset);

            EditSession editSession (args.presetFile.getParentDirectory ());
            editSession.load (loadedPreset.presetVT);
            auto& editManager { editSession.getEditManager () };
            const auto channelIndex { args.channel - 1 };
            const auto zoneIndex { args.zone - 1 };
            const auto numUsedZones { editManager.getNumUsedZones (channelIndex) };

            {
                PresetProperties presetProperties (editSession.getPresetVT (), PresetProperties::WrapperType::client, PresetProperties::EnableCallbacks::no);
                ChannelProperties channelProperties (presetProperties.getChannelVT (channelIndex), ChannelProperties::WrapperType::client, ChannelProperties::EnableCallbacks::no);
                if (channelProperties.getChannelMode () == ChannelProperties::ChannelMode::stereoRight)
                    return fail (ErrorCode::refused, "channel " + juce::String (args.channel) + " is the right side of a stereo pair. edit the zones of channel " +
                                 juce::String (args.channel - 1) + ", and the right side follows", VarObject ().set ("channel", args.channel));
                if (usesZone && ! PresetFiles::isZoneUsed (channelProperties.getZoneVT (zoneIndex)))
                    return fail (ErrorCode::refused, "zone " + juce::String (args.zone) + " of channel " + juce::String (args.channel) + " has no sample",
                                 VarObject ().set ("channel", args.channel).set ("zone", args.zone));
            }

            // the same limits as the channel editor's zone tools menu
            switch (args.operation)
            {
                case Operation::remove:
                    editManager.deleteZone (channelIndex, zoneIndex);
                    break;
                case Operation::duplicate:
                {
                    if (zoneIndex == 0 || zoneIndex == kNumZones - 1)
                        return fail (ErrorCode::refused, "zones 2 to 7 can be duplicated", VarObject ().set ("zone", args.zone));
                    if (numUsedZones == kNumZones && ! args.writeOptions.allowDataLoss)
                        return fail (ErrorCode::refused, "channel " + juce::String (args.channel) + " uses all 8 zones, so duplicating would remove zone 8. use --allow-data-loss to do it anyway");
                    editManager.duplicateZone (channelIndex, zoneIndex);
                    break;
                }
                case Operation::explode:
                {
                    const auto maxCount { kNumZones - zoneIndex };
                    if (zoneIndex == kNumZones - 1 || args.count < 2 || args.count > maxCount)
                        return fail (ErrorCode::valueOutOfRange, "zone " + juce::String (args.zone) + " can be exploded into 2 to " + juce::String (maxCount) + " zones",
                                     VarObject ().set ("count", args.count).set ("min", 2).set ("max", maxCount));
                    SampleProperties sampleProperties (editSession.getSampleProperties (channelIndex, zoneIndex), SampleProperties::WrapperType::client, SampleProperties::EnableCallbacks::no);
                    if (sampleProperties.getStatus () != SampleStatus::exists || sampleProperties.getLengthInSamples () < args.count)
                        return fail (ErrorCode::refused, "the sample of zone " + juce::String (args.zone) + " could not be read from the preset's folder, so its length is not known");
                    // the slices go into the zones after this one, replacing any that are used
                    if (zoneIndex + 1 < numUsedZones && ! args.writeOptions.allowDataLoss)
                        return fail (ErrorCode::refused, "exploding zone " + juce::String (args.zone) + " into " + juce::String (args.count) + " zones replaces zones " + juce::String (args.zone + 1) +
                                     " to " + juce::String (juce::jmin (numUsedZones, args.zone + args.count - 1)) + ". use --allow-data-loss to do it anyway");
                    editManager.explodeZone (channelIndex, zoneIndex, args.count);
                    break;
                }
                case Operation::flip:
                {
                    const auto maxCount { numUsedZones - zoneIndex };
                    if (zoneIndex == kNumZones - 1 || args.count < 2 || args.count > maxCount)
                        return fail (ErrorCode::valueOutOfRange, "starting at zone " + juce::String (args.zone) + ", 2 to " + juce::String (maxCount) + " zones can be flipped",
                                     VarObject ().set ("count", args.count).set ("min", 2).set ("max", maxCount));
                    editManager.flipZones (channelIndex, zoneIndex, args.count);
                    break;
                }
                case Operation::balance:
                    if (numUsedZones < 2)
                        return fail (ErrorCode::refused, "channel " + juce::String (args.channel) + " needs at least 2 zones to balance");
                    editManager.balanceVoltages (channelIndex, args.balanceType);
                    break;
                case Operation::clear:
                    if (numUsedZones == 0)
                        return fail (ErrorCode::refused, "channel " + juce::String (args.channel) + " has no zones");
                    editManager.clearAllZones (channelIndex);
                    break;
            }

            auto result { PresetEdits::saveEditedPreset (commandName, args.presetFile, loadedPreset.presetVT, editSession.getPresetVT ().createCopy (), args.writeOptions) };
            for (const auto& userMessage : editSession.takeUserMessages ())
                result.warnings.add (userMessage);
            return result;
        }
    }
}
