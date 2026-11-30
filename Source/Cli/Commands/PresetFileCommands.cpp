#include "PresetCommands.h"
#include "FileOps.h"
#include "ParameterValues.h"
#include "Assimil8or/FileTypeHelpers.h"
#include "Assimil8or/PresetArchive.h"
#include "Assimil8or/Audio/AudioManager.h"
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
            const auto writeResult { PresetEdits::writePresetFile (existingFile.exists () ? existingFile : presetFile, presetVT, args.overwrite, args.writeOptions) };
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

            const auto writeResult { PresetEdits::writePresetFile (destinationFile, loadedPreset.presetVT, args.overwrite, args.writeOptions) };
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
                const auto firstWrite { PresetEdits::writePresetFile (existingDestination, loadedPreset.presetVT, true, args.writeOptions) };
                if (firstWrite.errorCode != ErrorCode::none)
                    return fromWriteResult (commandName, firstWrite);
                const auto secondWrite { PresetEdits::writePresetFile (args.presetFile, otherPreset.presetVT, true, args.writeOptions) };
                if (secondWrite.errorCode != ErrorCode::none)
                    return fromWriteResult (commandName, secondWrite);
                result.changes.push_back (firstWrite.fileChange);
                result.changes.push_back (secondWrite.fileChange);
                result.data = VarObject ().set ("file", existingDestination.getFullPathName ()).set ("swappedWith", args.presetFile.getFullPathName ()).set ("changed", true);
                return result;
            }

            const auto destinationFile { getPresetFile (folder, args.number) };
            const auto writeResult { PresetEdits::writePresetFile (destinationFile, loadedPreset.presetVT, false, args.writeOptions) };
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

        CommandResult exportArchive (const ExportArgs& args)
        {
            const juce::String commandName { "preset.export" };
            if (! args.presetFile.existsAsFile ())
                return notFound (commandName, "preset file", args.presetFile);
            if (! args.archiveFile.getParentDirectory ().isDirectory ())
                return notFound (commandName, "folder", args.archiveFile.getParentDirectory ());
            if (! args.archiveFile.getFileExtension ().equalsIgnoreCase (".zip"))
                return CommandResult::failure (commandName, ErrorCode::usage, "the archive file name must end in .zip");
            if (args.archiveFile.exists () && ! args.overwrite)
                return CommandResult::failure (commandName, ErrorCode::refused, args.archiveFile.getFileName () + " already exists. use --overwrite to replace it (the old file is moved to the trash)",
                                               VarObject ().set ("file", args.archiveFile.getFullPathName ()));

            const auto loadedPreset { PresetFiles::load (args.presetFile) };
            if (loadedPreset.hasParseErrors () && ! args.writeOptions.allowParseErrors)
                return PresetEdits::parseErrorFailure (commandName, loadedPreset);
            if (const auto lostChanges { PresetEdits::diffPresets (loadedPreset.presetVT, PresetEdits::reparse (PresetEdits::render (args.presetFile, loadedPreset.presetVT))) };
                ! lostChanges.empty () && ! args.writeOptions.allowDataLoss)
            {
                juce::StringArray lostPaths;
                for (const auto& fieldChange : lostChanges)
                    lostPaths.add (fieldChange.path);
                return CommandResult::failure (commandName, ErrorCode::refused, "the preset can not be saved exactly as it was read. these values would change: " + lostPaths.joinIntoString (", ") +
                                               ". use --allow-data-loss to export anyway");
            }

            // the samples the editor would include: those used by the preset that can be read
            auto result { CommandResult::success (commandName, {}) };
            AudioManager audioManager;
            std::set<juce::File> sampleFiles;
            juce::Array<juce::var> sampleList;
            for (const auto& sampleName : getUsedSamples (loadedPreset.presetVT))
            {
                const auto sampleFile { args.presetFile.getParentDirectory ().getChildFile (sampleName) };
                if (! sampleFile.existsAsFile () || audioManager.getReaderFor (sampleFile) == nullptr)
                {
                    result.warnings.add ("sample '" + sampleName + "' is missing or can not be read, so it is not in the archive");
                    continue;
                }
                sampleFiles.insert (sampleFile);
                sampleList.add (sampleName);
            }

            const auto archiveExisted { args.archiveFile.exists () };
            if (! args.writeOptions.dryRun)
            {
                if (archiveExisted && ! FileOps::moveToTrash (args.archiveFile))
                    return CommandResult::failure (commandName, ErrorCode::ioFailure, "could not move the existing " + args.archiveFile.getFullPathName () + " to the trash");
                PresetArchive::exportArchive (args.archiveFile, loadedPreset.presetVT.createCopy (), sampleFiles);
                if (juce::ZipFile (args.archiveFile).getNumEntries () != static_cast<int> (sampleFiles.size ()) + 1)
                    return CommandResult::failure (commandName, ErrorCode::ioFailure, "could not write " + args.archiveFile.getFullPathName ());
            }
            FileChange fileChange;
            fileChange.file = args.archiveFile.getFullPathName ();
            fileChange.action = archiveExisted ? "replaced" : "created";
            result.changes.push_back (fileChange);
            result.data = VarObject ().set ("file", args.archiveFile.getFullPathName ()).set ("samples", sampleList);
            return result;
        }

        CommandResult importArchive (const ImportArgs& args)
        {
            const juce::String commandName { "preset.import" };
            if (! args.archiveFile.existsAsFile ())
                return notFound (commandName, "archive", args.archiveFile);
            if (! args.folder.isDirectory ())
                return notFound (commandName, "folder", args.folder);

            // check every entry before anything is extracted
            juce::ZipFile archive (args.archiveFile);
            auto numPresets { 0 };
            juce::StringArray samplesToExtract;
            juce::StringArray samplesAlreadyThere;
            for (auto entryIndex { 0 }; entryIndex < archive.getNumEntries (); ++entryIndex)
            {
                const auto entryName { archive.getEntry (entryIndex)->filename };
                if (entryName.endsWithIgnoreCase (".yml"))
                {
                    ++numPresets;
                    continue;
                }
                if (entryName.containsAnyOf ("/\\") || entryName.contains ("..") || entryName.isEmpty ())
                    return CommandResult::failure (commandName, ErrorCode::refused, "the archive contains '" + entryName + "', which is not a file name. only files at the top of the archive are imported");
                const auto destinationFile { args.folder.getChildFile (entryName) };
                if (destinationFile.exists ())
                {
                    std::unique_ptr<juce::InputStream> entryStream { archive.createStreamForEntry (entryIndex) };
                    juce::FileInputStream existingStream (destinationFile);
                    juce::MemoryBlock entryData;
                    juce::MemoryBlock existingData;
                    if (entryStream != nullptr)
                        entryStream->readIntoMemoryBlock (entryData);
                    if (existingStream.openedOk ())
                        existingStream.readIntoMemoryBlock (existingData);
                    if (entryStream == nullptr || entryData != existingData)
                        return CommandResult::failure (commandName, ErrorCode::refused, "a different file named '" + entryName + "' is already in " + args.folder.getFullPathName () +
                                                       ". samples are never overwritten. rename one of them first", VarObject ().set ("file", destinationFile.getFullPathName ()));
                    samplesAlreadyThere.add (entryName);
                    continue;
                }
                samplesToExtract.add (entryName);
            }
            if (numPresets == 0)
                return CommandResult::failure (commandName, ErrorCode::invalidValue, args.archiveFile.getFileName () + " contains no preset (.yml) file");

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
            const auto existingFile { findExistingPresetFile (args.folder, presetNumber) };
            const auto presetFile { existingFile.exists () ? existingFile : getPresetFile (args.folder, presetNumber) };
            if (presetFile.exists () && ! args.overwrite)
                return CommandResult::failure (commandName, ErrorCode::refused, presetFile.getFileName () + " already exists. use --overwrite to replace it, or --number to choose another number",
                                               VarObject ().set ("file", presetFile.getFullPathName ()));

            // a dry run extracts into a temporary folder
            const auto extractFolder { args.writeOptions.dryRun ? juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("a8cli", "") : args.folder };
            if (args.writeOptions.dryRun)
                extractFolder.createDirectory ();
            const juce::ScopeGuard removeTemporaryFolder { [&extractFolder, &args] () { if (args.writeOptions.dryRun) extractFolder.deleteRecursively (); } };
            juce::ValueTree importedPresetVT;
            PresetArchive::importArchive (args.archiveFile, extractFolder, false, [&importedPresetVT] (juce::ValueTree presetVT) { importedPresetVT = presetVT.createCopy (); });

            auto result { CommandResult::success (commandName, {}) };
            for (const auto& sampleName : samplesToExtract)
            {
                if (! extractFolder.getChildFile (sampleName).existsAsFile ())
                    return CommandResult::failure (commandName, ErrorCode::ioFailure, "could not extract '" + sampleName + "'");
                FileChange fileChange;
                fileChange.file = args.folder.getChildFile (sampleName).getFullPathName ();
                fileChange.action = "created";
                result.changes.push_back (fileChange);
            }
            if (numPresets > 1)
                result.warnings.add (args.archiveFile.getFileName () + " contains " + juce::String (numPresets) + " presets. the last one was imported, as the editor does");

            const auto writeResult { PresetEdits::writePresetFile (presetFile, importedPresetVT, args.overwrite, args.writeOptions) };
            if (writeResult.errorCode != ErrorCode::none)
                return fromWriteResult (commandName, writeResult);
            result.changes.push_back (writeResult.fileChange);

            juce::Array<juce::var> alreadyThereList;
            for (const auto& sampleName : samplesAlreadyThere)
                alreadyThereList.add (sampleName);
            PresetProperties presetProperties (importedPresetVT, PresetProperties::WrapperType::client, PresetProperties::EnableCallbacks::no);
            result.data = VarObject ().set ("file", presetFile.getFullPathName ()).set ("number", presetNumber).set ("name", presetProperties.getName ())
                                      .set ("samplesExtracted", samplesToExtract.size ()).set ("samplesAlreadyThere", alreadyThereList);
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
