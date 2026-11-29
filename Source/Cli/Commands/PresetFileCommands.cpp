#include "PresetCommands.h"
#include "FileOps.h"
#include "ParameterValues.h"
#include "Assimil8or/FileTypeHelpers.h"
#include "Assimil8or/Preset/ParameterPresetsSingleton.h"
#include "Assimil8or/Preset/PresetProperties.h"

namespace Cli
{
    namespace PresetCommands
    {
        namespace
        {
            juce::File getPresetFile (juce::File folder, int presetNumber)
            {
                return folder.getChildFile (FileTypeHelpers::getPresetFileName (presetNumber) + FileTypeHelpers::kYmlFileExtension);
            }

            // the existing file for presetNumber, whatever the case of its name (ie. PRST074.yml)
            juce::File findExistingPresetFile (juce::File folder, int presetNumber)
            {
                for (const auto& presetFile : PresetFiles::findPresetFiles (folder))
                    if (FileTypeHelpers::getPresetNumberFromName (presetFile) == presetNumber)
                        return presetFile;
                return {};
            }

            CommandResult checkPresetNumber (const juce::String& commandName, int presetNumber)
            {
                if (presetNumber < 1 || presetNumber > FileTypeHelpers::kMaxPresets)
                    return CommandResult::failure (commandName, ErrorCode::valueOutOfRange, "preset numbers must be between 1 and " + juce::String (FileTypeHelpers::kMaxPresets),
                                                   VarObject ().set ("number", presetNumber).set ("min", 1).set ("max", FileTypeHelpers::kMaxPresets));
                return CommandResult::success (commandName, {});
            }

            CommandResult fromWriteResult (const juce::String& commandName, const PresetEdits::WriteResult& writeResult)
            {
                return CommandResult::failure (commandName, writeResult.errorCode, writeResult.errorMessage);
            }

            // the samples used by the channels that are saved in the preset file
            juce::StringArray getUsedSamples (juce::ValueTree presetVT)
            {
                juce::StringArray sampleList;
                PresetProperties presetProperties (presetVT, PresetProperties::WrapperType::client, PresetProperties::EnableCallbacks::no);
                presetProperties.forEachChannel ([&sampleList] (juce::ValueTree channelVT, int)
                {
                    if (! PresetFiles::isChannelWritten (channelVT))
                        return true;
                    ChannelProperties channelProperties (channelVT, ChannelProperties::WrapperType::client, ChannelProperties::EnableCallbacks::no);
                    channelProperties.forEachZone ([&sampleList] (juce::ValueTree zoneVT, int)
                    {
                        ZoneProperties zoneProperties (zoneVT, ZoneProperties::WrapperType::client, ZoneProperties::EnableCallbacks::no);
                        if (zoneProperties.getSample ().isNotEmpty ())
                            sampleList.addIfNotAlreadyThere (zoneProperties.getSample ());
                        return true;
                    });
                    return true;
                });
                return sampleList;
            }

            CommandResult notFound (const juce::String& commandName, const juce::String& what, juce::File file)
            {
                return CommandResult::failure (commandName, ErrorCode::notFound, what + " not found: " + file.getFullPathName (), VarObject ().set ("file", file.getFullPathName ()));
            }
        }

        std::optional<int> findFreePresetNumber (juce::File folder)
        {
            std::set<int> usedNumbers;
            for (const auto& presetFile : PresetFiles::findPresetFiles (folder))
                usedNumbers.insert (FileTypeHelpers::getPresetNumberFromName (presetFile));
            for (auto presetNumber { 1 }; presetNumber <= FileTypeHelpers::kMaxPresets; ++presetNumber)
                if (usedNumbers.count (presetNumber) == 0)
                    return presetNumber;
            return {};
        }

        CommandResult create (const CreateArgs& args)
        {
            const juce::String commandName { "preset.create" };
            if (! args.folder.isDirectory ())
                return notFound (commandName, "folder", args.folder);

            auto presetNumber { args.number.value_or (0) };
            if (args.number.has_value ())
            {
                if (const auto numberCheck { checkPresetNumber (commandName, presetNumber) }; ! numberCheck.isOk ())
                    return numberCheck;
            }
            else if (const auto freeNumber { findFreePresetNumber (args.folder) }; freeNumber.has_value ())
            {
                presetNumber = freeNumber.value ();
            }
            else
            {
                return CommandResult::failure (commandName, ErrorCode::refused, args.folder.getFullPathName () + " already has " + juce::String (FileTypeHelpers::kMaxPresets) + " presets");
            }

            juce::ValueTree presetVT;
            if (args.fromPresetFile != juce::File ())
            {
                if (! args.fromPresetFile.existsAsFile ())
                    return notFound (commandName, "preset file", args.fromPresetFile);
                const auto loadedPreset { PresetFiles::load (args.fromPresetFile) };
                if (loadedPreset.hasParseErrors () && ! args.writeOptions.allowParseErrors)
                    return PresetEdits::parseErrorFailure (commandName, loadedPreset);
                presetVT = loadedPreset.presetVT;
            }
            else
            {
                presetVT = ParameterPresetsSingleton::getInstance ()->getParameterPresetListProperties ().getParameterPreset (ParameterPresetListProperties::DefaultParameterPresetType).createCopy ();
            }

            if (args.name.has_value ())
            {
                const auto nameParameter { ParameterSchema::findParameter (ParameterScope::preset, "Name") };
                const auto parsedName { ParameterValues::parse (*nameParameter, args.name.value (), {}) };
                if (! parsedName.isOk ())
                    return CommandResult::failure (commandName, parsedName.errorCode, parsedName.errorMessage, parsedName.errorDetails);
                nameParameter->setValue (presetVT, parsedName.value);
            }

            const auto presetFile { getPresetFile (args.folder, presetNumber) };
            const auto existingFile { findExistingPresetFile (args.folder, presetNumber) };
            const auto writeResult { PresetEdits::writePresetFile (existingFile.exists () ? existingFile : presetFile, presetVT, args.overwrite, args.writeOptions.dryRun) };
            if (writeResult.errorCode != ErrorCode::none)
                return fromWriteResult (commandName, writeResult);

            PresetProperties presetProperties (presetVT, PresetProperties::WrapperType::client, PresetProperties::EnableCallbacks::no);
            auto result { CommandResult::success (commandName, VarObject ().set ("file", writeResult.fileChange.file).set ("number", presetNumber).set ("name", presetProperties.getName ())) };
            result.changes.push_back (writeResult.fileChange);
            return result;
        }

        CommandResult copy (const CopyArgs& args)
        {
            const juce::String commandName { "preset.copy" };
            if (! args.sourceFile.existsAsFile ())
                return notFound (commandName, "preset file", args.sourceFile);
            const auto loadedPreset { PresetFiles::load (args.sourceFile) };
            if (loadedPreset.hasParseErrors () && ! args.writeOptions.allowParseErrors)
                return PresetEdits::parseErrorFailure (commandName, loadedPreset);

            // work out the file being written
            juce::File destinationFile;
            if (args.destination.isDirectory ())
            {
                auto presetNumber { 0 };
                if (args.number.has_value ())
                {
                    if (const auto numberCheck { checkPresetNumber (commandName, args.number.value ()) }; ! numberCheck.isOk ())
                        return numberCheck;
                    presetNumber = args.number.value ();
                }
                else if (args.destination != args.sourceFile.getParentDirectory () && loadedPreset.fileNumber > 0 &&
                         ! findExistingPresetFile (args.destination, loadedPreset.fileNumber).exists ())
                {
                    // to another folder, the preset keeps its number when it is free there
                    presetNumber = loadedPreset.fileNumber;
                }
                else if (const auto freeNumber { findFreePresetNumber (args.destination) }; freeNumber.has_value ())
                {
                    presetNumber = freeNumber.value ();
                }
                else
                {
                    return CommandResult::failure (commandName, ErrorCode::refused, args.destination.getFullPathName () + " already has " + juce::String (FileTypeHelpers::kMaxPresets) + " presets");
                }
                const auto existingFile { findExistingPresetFile (args.destination, presetNumber) };
                destinationFile = existingFile.exists () ? existingFile : getPresetFile (args.destination, presetNumber);
            }
            else if (FileTypeHelpers::isPresetFile (args.destination))
            {
                if (args.number.has_value ())
                    return CommandResult::failure (commandName, ErrorCode::usage, "--number can only be used when copying to a folder");
                if (const auto numberCheck { checkPresetNumber (commandName, FileTypeHelpers::getPresetNumberFromName (args.destination)) }; ! numberCheck.isOk ())
                    return numberCheck;
                destinationFile = args.destination;
            }
            else
            {
                return CommandResult::failure (commandName, ErrorCode::usage, "the destination must be an existing folder, or a preset file name such as prst005.yml",
                                               VarObject ().set ("destination", args.destination.getFullPathName ()));
            }

            if (destinationFile == args.sourceFile)
                return CommandResult::failure (commandName, ErrorCode::refused, "the source and destination are the same file");
            if (destinationFile.exists () && ! args.overwrite)
                return CommandResult::failure (commandName, ErrorCode::refused, destinationFile.getFileName () + " already exists in " + destinationFile.getParentDirectory ().getFullPathName () +
                                               ". use --overwrite to replace it (the old file is moved to the trash), or --number to choose another number",
                                               VarObject ().set ("file", destinationFile.getFullPathName ()));

            // check the samples before anything is written, so the copy either happens completely or not at all
            juce::StringArray warnings;
            std::vector<std::pair<juce::File, juce::File>> samplesToCopy;
            juce::StringArray samplesAlreadyThere;
            const auto sourceFolder { args.sourceFile.getParentDirectory () };
            const auto destinationFolder { destinationFile.getParentDirectory () };
            if (destinationFolder != sourceFolder)
            {
                for (const auto& sampleName : getUsedSamples (loadedPreset.presetVT))
                {
                    const auto sourceSample { sourceFolder.getChildFile (sampleName) };
                    const auto destinationSample { destinationFolder.getChildFile (sampleName) };
                    if (! args.withSamples)
                    {
                        if (! destinationSample.existsAsFile ())
                            warnings.add ("sample '" + sampleName + "' is not in " + destinationFolder.getFullPathName () + ". use --with-samples to copy the samples too");
                        continue;
                    }
                    if (! sourceSample.existsAsFile ())
                        warnings.add ("sample '" + sampleName + "' is missing from " + sourceFolder.getFullPathName () + ", so it was not copied");
                    else if (destinationSample.exists () && FileOps::haveSameContents (sourceSample, destinationSample))
                        samplesAlreadyThere.add (sampleName);
                    else if (destinationSample.exists ())
                        return CommandResult::failure (commandName, ErrorCode::refused, "a different file named '" + sampleName + "' is already in " + destinationFolder.getFullPathName () +
                                                       ". samples are never overwritten. rename one of them first",
                                                       VarObject ().set ("sample", destinationSample.getFullPathName ()));
                    else
                        samplesToCopy.emplace_back (sourceSample, destinationSample);
                }
            }

            auto result { CommandResult::success (commandName, {}) };
            for (const auto& [sourceSample, destinationSample] : samplesToCopy)
            {
                if (! args.writeOptions.dryRun)
                    if (const auto copyError { FileOps::copyFileData (sourceSample, destinationSample) }; copyError.isNotEmpty ())
                        return CommandResult::failure (commandName, ErrorCode::ioFailure, copyError);
                FileChange fileChange;
                fileChange.file = destinationSample.getFullPathName ();
                fileChange.action = "copied";
                result.changes.push_back (fileChange);
            }

            const auto writeResult { PresetEdits::writePresetFile (destinationFile, loadedPreset.presetVT, args.overwrite, args.writeOptions.dryRun) };
            if (writeResult.errorCode != ErrorCode::none)
                return fromWriteResult (commandName, writeResult);
            result.changes.push_back (writeResult.fileChange);

            juce::Array<juce::var> samplesAlreadyThereList;
            for (const auto& sampleName : samplesAlreadyThere)
                samplesAlreadyThereList.add (sampleName);
            result.data = VarObject ().set ("source", args.sourceFile.getFullPathName ())
                                      .set ("file", destinationFile.getFullPathName ())
                                      .set ("number", FileTypeHelpers::getPresetNumberFromName (destinationFile))
                                      .set ("samplesCopied", static_cast<int> (samplesToCopy.size ()))
                                      .set ("samplesAlreadyThere", samplesAlreadyThereList);
            result.warnings = warnings;
            return result;
        }

        CommandResult move (const MoveArgs& args)
        {
            const juce::String commandName { "preset.move" };
            if (! args.presetFile.existsAsFile ())
                return notFound (commandName, "preset file", args.presetFile);
            if (! FileTypeHelpers::isPresetFile (args.presetFile))
                return CommandResult::failure (commandName, ErrorCode::usage, args.presetFile.getFileName () + " is not a preset file (prstNNN.yml)");
            if (const auto numberCheck { checkPresetNumber (commandName, args.number) }; ! numberCheck.isOk ())
                return numberCheck;

            const auto loadedPreset { PresetFiles::load (args.presetFile) };
            if (loadedPreset.hasParseErrors () && ! args.writeOptions.allowParseErrors)
                return PresetEdits::parseErrorFailure (commandName, loadedPreset);

            const auto folder { args.presetFile.getParentDirectory () };
            auto result { CommandResult::success (commandName, {}) };
            if (loadedPreset.fileNumber == args.number)
            {
                result.data = VarObject ().set ("file", args.presetFile.getFullPathName ()).set ("changed", false);
                return result;
            }

            const auto existingDestination { findExistingPresetFile (folder, args.number) };
            if (existingDestination.exists ())
            {
                if (! args.swap)
                    return CommandResult::failure (commandName, ErrorCode::refused, "preset " + juce::String (args.number) + " already exists (" + existingDestination.getFileName () +
                                                   "). use --swap to swap the two presets", VarObject ().set ("file", existingDestination.getFullPathName ()));
                const auto otherPreset { PresetFiles::load (existingDestination) };
                if (otherPreset.hasParseErrors () && ! args.writeOptions.allowParseErrors)
                    return PresetEdits::parseErrorFailure (commandName, otherPreset);

                // both files are replaced, and the old ones go to the trash
                const auto firstWrite { PresetEdits::writePresetFile (existingDestination, loadedPreset.presetVT, true, args.writeOptions.dryRun) };
                if (firstWrite.errorCode != ErrorCode::none)
                    return fromWriteResult (commandName, firstWrite);
                const auto secondWrite { PresetEdits::writePresetFile (args.presetFile, otherPreset.presetVT, true, args.writeOptions.dryRun) };
                if (secondWrite.errorCode != ErrorCode::none)
                    return fromWriteResult (commandName, secondWrite);
                result.changes.push_back (firstWrite.fileChange);
                result.changes.push_back (secondWrite.fileChange);
                result.data = VarObject ().set ("file", existingDestination.getFullPathName ()).set ("swappedWith", args.presetFile.getFullPathName ()).set ("changed", true);
                return result;
            }

            const auto destinationFile { getPresetFile (folder, args.number) };
            const auto writeResult { PresetEdits::writePresetFile (destinationFile, loadedPreset.presetVT, false, args.writeOptions.dryRun) };
            if (writeResult.errorCode != ErrorCode::none)
                return fromWriteResult (commandName, writeResult);
            if (! args.writeOptions.dryRun && ! FileOps::moveToTrash (args.presetFile))
                return CommandResult::failure (commandName, ErrorCode::ioFailure, destinationFile.getFileName () + " was written, but " + args.presetFile.getFullPathName () +
                                               " could not be moved to the trash, so the preset is now in both files");
            result.changes.push_back (writeResult.fileChange);
            FileChange trashedChange;
            trashedChange.file = args.presetFile.getFullPathName ();
            trashedChange.action = "trashed";
            result.changes.push_back (trashedChange);
            result.data = VarObject ().set ("file", destinationFile.getFullPathName ()).set ("changed", true);
            return result;
        }

        CommandResult deletePreset (const DeleteArgs& args)
        {
            const juce::String commandName { "preset.delete" };
            if (! args.presetFile.existsAsFile ())
                return notFound (commandName, "preset file", args.presetFile);
            if (! FileTypeHelpers::isPresetFile (args.presetFile))
                return CommandResult::failure (commandName, ErrorCode::refused, args.presetFile.getFileName () + " is not a preset file (prstNNN.yml), so it was not deleted");
            if (! args.dryRun && ! FileOps::moveToTrash (args.presetFile))
                return CommandResult::failure (commandName, ErrorCode::ioFailure, "could not move " + args.presetFile.getFullPathName () + " to the trash");

            auto result { CommandResult::success (commandName, VarObject ().set ("file", args.presetFile.getFullPathName ())) };
            FileChange fileChange;
            fileChange.file = args.presetFile.getFullPathName ();
            fileChange.action = "trashed";
            result.changes.push_back (fileChange);
            return result;
        }

        CommandResult diff (const DiffArgs& args)
        {
            const juce::String commandName { "preset.diff" };
            if (! args.firstFile.existsAsFile ())
                return notFound (commandName, "preset file", args.firstFile);
            if (! args.secondFile.existsAsFile ())
                return notFound (commandName, "preset file", args.secondFile);

            const auto firstPreset { PresetFiles::load (args.firstFile) };
            const auto secondPreset { PresetFiles::load (args.secondFile) };
            juce::Array<juce::var> differenceList;
            for (const auto& fieldChange : PresetEdits::diffPresets (firstPreset.presetVT, secondPreset.presetVT))
                differenceList.add (VarObject ().set ("path", fieldChange.path).set ("first", fieldChange.oldValue).set ("second", fieldChange.newValue));

            auto result { CommandResult::success (commandName, VarObject ().set ("first", args.firstFile.getFullPathName ())
                                                                           .set ("second", args.secondFile.getFullPathName ())
                                                                           .set ("identical", differenceList.isEmpty ())
                                                                           .set ("differences", differenceList)) };
            for (const auto& loadedPreset : { firstPreset, secondPreset })
                if (loadedPreset.hasParseErrors ())
                    result.warnings.add (loadedPreset.file.getFileName () + " has " + juce::String (loadedPreset.parseErrorsVT.getNumChildren ()) + " parse errors, which are not compared");
            return result;
        }
    }
}
