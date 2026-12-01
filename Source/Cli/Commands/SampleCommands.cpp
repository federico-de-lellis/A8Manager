#include "SampleCommands.h"
#include "EditSession.h"
#include "FileOps.h"
#include "PresetFiles.h"
#include "Assimil8or/FileTypeHelpers.h"
#include "Assimil8or/Preset/PresetProperties.h"

namespace Cli
{
    namespace SampleCommands
    {
        namespace
        {
            const auto kMaxSampleFileNameLength { 47 };
            const auto kBytesPerSampleInAssimil8orMemory { 4 };

            CommandResult notFound (const juce::String& commandName, const juce::String& what, juce::File file)
            {
                return CommandResult::failure (commandName, ErrorCode::notFound, what + " not found: " + file.getFullPathName (), VarObject ().set ("file", file.getFullPathName ()));
            }

            FileChange makeFileChange (juce::File file, const juce::String& action)
            {
                FileChange fileChange;
                fileChange.file = file.getFullPathName ();
                fileChange.action = action;
                return fileChange;
            }

            juce::File makeTemporaryFolder ()
            {
                auto folder { juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("a8cli", "") };
                folder.createDirectory ();
                return folder;
            }

            // the name AudioManager::stageSampleForPreset gives a sample in the preset folder
            juce::File getStagedFile (AudioManager& audioManager, juce::File sourceFile, juce::File folder)
            {
                if (audioManager.isAssimil8orSupportedAudioFile (sourceFile))
                    return folder.getChildFile (sourceFile.getFileName ());
                return folder.getChildFile (sourceFile.getFileNameWithoutExtension ()).withFileExtension ("wav");
            }

            juce::var describeSample (AudioManager& audioManager, juce::File file)
            {
                VarObject description;
                description.set ("file", file.getFullPathName ()).set ("name", file.getFileName ());
                juce::Array<juce::var> problems;
                if (file.getFileName ().length () > kMaxSampleFileNameLength)
                    problems.add ("the name is longer than " + juce::String (kMaxSampleFileNameLength) + " characters");
                if (const auto invalidCharacters { file.getFileName ().removeCharacters (FileTypeHelpers::kValidFileSystemCharacters) }; invalidCharacters.isNotEmpty ())
                    problems.add ("the name contains characters the Assimil8or does not accept: '" + invalidCharacters + "'");

                if (auto reader { audioManager.getReaderFor (file) }; reader != nullptr)
                {
                    description.set ("format", reader->getFormatName ())
                               .set ("sampleType", reader->usesFloatingPointData ? "float" : "integer")
                               .set ("bitsPerSample", static_cast<int> (reader->bitsPerSample))
                               .set ("sampleRate", reader->sampleRate)
                               .set ("channels", static_cast<int> (reader->numChannels))
                               .set ("lengthInSamples", reader->lengthInSamples)
                               .set ("seconds", reader->sampleRate > 0.0 ? static_cast<double> (reader->lengthInSamples) / reader->sampleRate : 0.0)
                               .set ("memoryBytes", reader->lengthInSamples * static_cast<juce::int64> (reader->numChannels) * kBytesPerSampleInAssimil8orMemory);
                    if (file.getFileExtension ().toLowerCase () != ".wav")
                        problems.add ("not a WAV file");
                    if (reader->usesFloatingPointData)
                        problems.add ("floating point samples. the Assimil8or needs integer samples");
                    if (reader->bitsPerSample < 8 || reader->bitsPerSample > 32)
                        problems.add ("the bit depth must be 8 to 32");
                    if (reader->numChannels < 1 || reader->numChannels > 2)
                        problems.add ("only mono and stereo are supported");
                    if (reader->sampleRate > 192000)
                        problems.add ("the sample rate must not be above 192 kHz");
                }
                else
                {
                    problems.add ("not a readable audio file");
                }
                // the playability test is the application's own
                description.set ("assimil8orReady", audioManager.isAssimil8orSupportedAudioFile (file) && problems.isEmpty ())
                           .set ("problems", problems);
                return description;
            }

            CommandResult checkChannelAndZone (const juce::String& commandName, int channel, int zone)
            {
                if (channel < 1 || channel > kNumChannels)
                    return CommandResult::failure (commandName, ErrorCode::valueOutOfRange, "channel must be between 1 and " + juce::String (kNumChannels),
                                                   VarObject ().set ("channel", channel).set ("min", 1).set ("max", kNumChannels));
                if (zone < 1 || zone > kNumZones)
                    return CommandResult::failure (commandName, ErrorCode::valueOutOfRange, "zone must be between 1 and " + juce::String (kNumZones),
                                                   VarObject ().set ("zone", zone).set ("min", 1).set ("max", kNumZones));
                return CommandResult::success (commandName, {});
            }

            CommandResult writeStereoOutputs (const juce::String& commandName, const StereoArgs& args, const juce::StringArray& suffixes, std::function<void (AudioManager&, juce::File)> process)
            {
                if (! args.file.existsAsFile ())
                    return notFound (commandName, "audio file", args.file);
                AudioManager audioManager;
                {
                    auto reader { audioManager.getReaderFor (args.file) };
                    if (reader == nullptr)
                        return CommandResult::failure (commandName, ErrorCode::invalidValue, args.file.getFileName () + " is not a readable audio file");
                    if (reader->numChannels != 2)
                        return CommandResult::failure (commandName, ErrorCode::invalidValue, args.file.getFileName () + " is not stereo (it has " + juce::String (reader->numChannels) + " channels)");
                }

                juce::Array<juce::File> outputFiles;
                for (const auto& suffix : suffixes)
                    outputFiles.add (args.file.getParentDirectory ().getChildFile (args.file.getFileNameWithoutExtension () + suffix).withFileExtension ("wav"));

                auto result { CommandResult::success (commandName, {}) };
                for (const auto& outputFile : outputFiles)
                {
                    if (! outputFile.exists ())
                        continue;
                    if (! args.overwrite)
                        return CommandResult::failure (commandName, ErrorCode::refused, outputFile.getFileName () + " already exists. use --overwrite to replace it (the old file is moved to the trash)",
                                                       VarObject ().set ("file", outputFile.getFullPathName ()));
                    if (! args.dryRun && ! FileOps::moveToTrash (outputFile))
                        return CommandResult::failure (commandName, ErrorCode::ioFailure, "could not move " + outputFile.getFullPathName () + " to the trash");
                    result.changes.push_back (makeFileChange (outputFile, "trashed"));
                }

                if (! args.dryRun)
                {
                    process (audioManager, args.file);
                    for (const auto& outputFile : outputFiles)
                    {
                        auto reader { audioManager.getReaderFor (outputFile) };
                        if (reader == nullptr || reader->numChannels != 1)
                            return CommandResult::failure (commandName, ErrorCode::ioFailure, "could not write " + outputFile.getFullPathName ());
                    }
                }
                juce::Array<juce::var> outputList;
                for (const auto& outputFile : outputFiles)
                {
                    result.changes.push_back (makeFileChange (outputFile, "created"));
                    outputList.add (outputFile.getFullPathName ());
                }
                result.data = VarObject ().set ("file", args.file.getFullPathName ()).set ("outputs", outputList);
                return result;
            }
        }

        CommandResult info (const InfoArgs& args)
        {
            const juce::String commandName { "sample.info" };
            AudioManager audioManager;
            if (args.target.existsAsFile ())
                return CommandResult::success (commandName, VarObject ().set ("samples", juce::Array<juce::var> { describeSample (audioManager, args.target) }));
            if (! args.target.isDirectory ())
                return notFound (commandName, "file or folder", args.target);

            juce::Array<juce::File> audioFiles;
            for (const auto& entry : juce::RangedDirectoryIterator (args.target, false, "*", juce::File::findFiles))
                if (! entry.getFile ().getFileName ().startsWithChar ('.') && audioManager.isA8ManagerSupportedAudioFile (entry.getFile ()))
                    audioFiles.add (entry.getFile ());
            audioFiles.sort ();
            juce::Array<juce::var> sampleList;
            for (const auto& audioFile : audioFiles)
                sampleList.add (describeSample (audioManager, audioFile));
            return CommandResult::success (commandName, VarObject ().set ("folder", args.target.getFullPathName ()).set ("samples", sampleList));
        }

        CommandResult assign (const AssignArgs& args)
        {
            const juce::String commandName { "sample.assign" };
            if (! args.presetFile.existsAsFile ())
                return notFound (commandName, "preset file", args.presetFile);
            if (const auto check { checkChannelAndZone (commandName, args.channel, args.zone) }; ! check.isOk ())
                return check;
            if (args.files.isEmpty ())
                return CommandResult::failure (commandName, ErrorCode::usage, "no samples were given");
            if (args.zone + args.files.size () - 1 > kNumZones)
                return CommandResult::failure (commandName, ErrorCode::valueOutOfRange, juce::String (args.files.size ()) + " samples starting at zone " + juce::String (args.zone) +
                                               " do not fit in the " + juce::String (kNumZones) + " zones", VarObject ().set ("zone", args.zone).set ("samples", args.files.size ()));

            const auto loadedPreset { PresetFiles::load (args.presetFile) };
            if (loadedPreset.hasParseErrors () && ! args.writeOptions.allowParseErrors)
                return PresetEdits::parseErrorFailure (commandName, loadedPreset);
            {
                PresetProperties presetProperties (loadedPreset.presetVT, PresetProperties::WrapperType::client, PresetProperties::EnableCallbacks::no);
                ChannelProperties channelProperties (presetProperties.getChannelVT (args.channel - 1), ChannelProperties::WrapperType::client, ChannelProperties::EnableCallbacks::no);
                if (channelProperties.getChannelMode () == ChannelProperties::ChannelMode::stereoRight)
                    return CommandResult::failure (commandName, ErrorCode::refused, "channel " + juce::String (args.channel) + " is the right side of a stereo pair. assign samples to channel " +
                                                   juce::String (args.channel - 1) + ", and the right side follows", VarObject ().set ("channel", args.channel));
            }

            const auto presetFolder { args.presetFile.getParentDirectory () };
            AudioManager audioManager;
            juce::StringArray fileNames;
            for (const auto& file : args.files)
            {
                if (! file.existsAsFile ())
                    return notFound (commandName, "sample", file);
                if (! audioManager.isA8ManagerSupportedAudioFile (file))
                    return CommandResult::failure (commandName, ErrorCode::invalidValue, file.getFileName () + " is not an audio file A8Manager can read (" + audioManager.getFileTypesList () + ")",
                                                   VarObject ().set ("file", file.getFullPathName ()));
                // converting a sample that is already in the preset folder replaces it, which needs to be asked for
                if (file.getParentDirectory () == presetFolder && ! audioManager.isAssimil8orSupportedAudioFile (file) && ! args.replace)
                    return CommandResult::failure (commandName, ErrorCode::refused, file.getFileName () + " is in the preset's folder and has to be converted, which replaces it" +
                                                   juce::String (file.getFileExtension ().equalsIgnoreCase (".wav") ? "" : " (the original is moved to the trash)") + ". use --replace to allow it",
                                                   VarObject ().set ("file", file.getFullPathName ()));
                fileNames.add (file.getFullPathName ());
            }

            // a dry run assigns into a temporary folder, so nothing is copied into the preset's folder
            const auto workFolder { args.writeOptions.dryRun ? makeTemporaryFolder () : presetFolder };
            const juce::ScopeGuard removeTemporaryFolder { [&workFolder, &args] () { if (args.writeOptions.dryRun) workFolder.deleteRecursively (); } };

            std::vector<FileChange> sampleChanges;
            for (const auto& file : args.files)
            {
                const auto stagedFile { getStagedFile (audioManager, file, presetFolder) };
                if (stagedFile == file || (stagedFile.exists () && FileOps::haveSameContents (stagedFile, file)))
                    continue;
                if (stagedFile.exists () && audioManager.isAssimil8orSupportedAudioFile (file))
                    return CommandResult::failure (commandName, ErrorCode::refused, "a different file named '" + stagedFile.getFileName () +
                                                   "' is already in the preset folder. samples are never overwritten. rename one of them first",
                                                   VarObject ().set ("file", stagedFile.getFullPathName ()));
                if (! stagedFile.exists ())
                    sampleChanges.push_back (makeFileChange (stagedFile, audioManager.isAssimil8orSupportedAudioFile (file) ? "copied" : "converted"));
                if (file.getParentDirectory () == presetFolder && stagedFile != file)
                    sampleChanges.push_back (makeFileChange (file, "trashed"));
            }

            EditSession editSession (workFolder);
            editSession.load (loadedPreset.presetVT);
            const auto assigned { editSession.getEditManager ().assignSamples (args.channel - 1, args.zone - 1, fileNames) };
            const auto userMessages { editSession.takeUserMessages () };
            if (! assigned)
                return CommandResult::failure (commandName, ErrorCode::refused, userMessages.isEmpty () ? juce::String ("the samples could not be assigned") : userMessages.joinIntoString (" "));

            auto result { PresetEdits::saveEditedPreset (commandName, args.presetFile, loadedPreset.presetVT, editSession.getPresetVT ().createCopy (), args.writeOptions, sampleChanges) };
            for (const auto& userMessage : userMessages)
                result.warnings.add (userMessage);
            return result;
        }

        CommandResult convert (const ConvertArgs& args)
        {
            const juce::String commandName { "sample.convert" };
            if (args.files.isEmpty ())
                return CommandResult::failure (commandName, ErrorCode::usage, "no files were given");
            if (args.outputFolder != juce::File () && ! args.outputFolder.isDirectory ())
                return notFound (commandName, "folder", args.outputFolder);

            AudioManager audioManager;
            auto result { CommandResult::success (commandName, {}) };
            juce::Array<juce::var> convertedList;
            for (const auto& file : args.files)
            {
                if (! file.existsAsFile ())
                    return notFound (commandName, "audio file", file);
                if (audioManager.isAssimil8orSupportedAudioFile (file))
                {
                    result.warnings.add (file.getFileName () + " is already in a format the Assimil8or plays, so it was not converted");
                    continue;
                }
                if (audioManager.getReaderFor (file) == nullptr)
                    return CommandResult::failure (commandName, ErrorCode::invalidValue, file.getFileName () + " is not a readable audio file", VarObject ().set ("file", file.getFullPathName ()));

                const auto folder { args.outputFolder != juce::File () ? args.outputFolder : file.getParentDirectory () };
                const auto destinationFile { getStagedFile (audioManager, file, folder) };
                const auto replacesSource { destinationFile == file };
                if (replacesSource && ! args.replace)
                    return CommandResult::failure (commandName, ErrorCode::refused, "converting " + file.getFileName () + " in its folder replaces it. use --replace (the original is moved to the trash), or --out-folder",
                                                   VarObject ().set ("file", file.getFullPathName ()));

                // convert into a temporary folder first, so neither the original nor an existing file is touched if anything fails
                const auto temporaryFolder { makeTemporaryFolder () };
                const juce::ScopeGuard removeTemporaryFolder { [&temporaryFolder] () { temporaryFolder.deleteRecursively (); } };
                const auto stagedSample { audioManager.stageSampleForPreset (file, temporaryFolder) };
                if (stagedSample.file == juce::File ())
                    return CommandResult::failure (commandName, ErrorCode::ioFailure, stagedSample.errorMessage, VarObject ().set ("file", file.getFullPathName ()));

                if (! replacesSource && destinationFile.exists ())
                {
                    if (FileOps::haveSameContents (stagedSample.file, destinationFile))
                    {
                        result.warnings.add (destinationFile.getFileName () + " already holds the converted " + file.getFileName ());
                        continue;
                    }
                    return CommandResult::failure (commandName, ErrorCode::refused, "a different file named '" + destinationFile.getFileName () + "' is already in " +
                                                   folder.getFullPathName () + ". files are never overwritten", VarObject ().set ("file", destinationFile.getFullPathName ()));
                }

                const auto trashOriginal { args.replace && file.getParentDirectory () == folder };
                if (! args.writeOptions.dryRun)
                {
                    if (trashOriginal && ! FileOps::moveToTrash (file))
                        return CommandResult::failure (commandName, ErrorCode::ioFailure, "could not move " + file.getFullPathName () + " to the trash, so it was not replaced");
                    if (! stagedSample.file.moveFileTo (destinationFile))
                        return CommandResult::failure (commandName, ErrorCode::ioFailure, "could not move the converted file to " + destinationFile.getFullPathName ());
                }
                if (trashOriginal)
                    result.changes.push_back (makeFileChange (file, "trashed"));
                result.changes.push_back (makeFileChange (destinationFile, replacesSource ? "replaced" : "created"));
                convertedList.add (VarObject ().set ("source", file.getFullPathName ()).set ("file", destinationFile.getFullPathName ()));

                // presets in the folder that used the original now use the converted file
                if (trashOriginal && ! replacesSource)
                {
                    for (const auto& [presetFile, paths] : PresetFiles::findSampleReferences (folder, file.getFileName ()))
                    {
                        std::vector<PresetEdit> edits;
                        for (const auto& path : paths)
                            edits.push_back ({ path, destinationFile.getFileName (), false });
                        auto editResult { PresetEdits::applyEdits (commandName, presetFile, edits, args.writeOptions) };
                        if (! editResult.isOk ())
                            return editResult;
                        for (const auto& fileChange : editResult.changes)
                            result.changes.push_back (fileChange);
                    }
                }
                else if (! trashOriginal)
                {
                    if (const auto references { PresetFiles::findSampleReferences (file.getParentDirectory (), file.getFileName ()) }; ! references.empty ())
                        result.warnings.add (juce::String (static_cast<int> (references.size ())) + " preset(s) still use " + file.getFileName () + ". use --replace to switch them to the converted file");
                }
            }
            result.data = VarObject ().set ("converted", convertedList);
            return result;
        }

        CommandResult splitStereo (const StereoArgs& args)
        {
            return writeStereoOutputs ("sample.split-stereo", args, { "-L", "-R" }, [] (AudioManager& audioManager, juce::File file) { audioManager.splitStereoIntoTwoMono (file); });
        }

        CommandResult mixToMono (const StereoArgs& args)
        {
            return writeStereoOutputs ("sample.mix-mono", args, { "-mono" }, [] (AudioManager& audioManager, juce::File file) { audioManager.mixStereoToMono (file); });
        }

        CommandResult importSamples (const ImportArgs& args)
        {
            const juce::String commandName { "sample.import" };
            if (! args.folder.isDirectory ())
                return notFound (commandName, "folder", args.folder);
            if (args.files.isEmpty ())
                return CommandResult::failure (commandName, ErrorCode::usage, "no files were given");

            AudioManager audioManager;
            for (const auto& file : args.files)
            {
                if (! file.existsAsFile ())
                    return notFound (commandName, "audio file", file);
                if (! audioManager.isA8ManagerSupportedAudioFile (file))
                    return CommandResult::failure (commandName, ErrorCode::invalidValue, file.getFileName () + " is not an audio file A8Manager can read", VarObject ().set ("file", file.getFullPathName ()));
                if (file.getParentDirectory () == args.folder)
                    return CommandResult::failure (commandName, ErrorCode::refused, file.getFileName () + " is already in " + args.folder.getFullPathName () + ". use 'sample convert' to convert it there",
                                                   VarObject ().set ("file", file.getFullPathName ()));
            }

            // a dry run imports into a temporary folder, and compares the results with what is in the folder
            const auto workFolder { args.dryRun ? makeTemporaryFolder () : args.folder };
            const juce::ScopeGuard removeTemporaryFolder { [&workFolder, &args] () { if (args.dryRun) workFolder.deleteRecursively (); } };

            auto result { CommandResult::success (commandName, {}) };
            juce::Array<juce::var> importedList;
            for (const auto& file : args.files)
            {
                const auto destinationFile { getStagedFile (audioManager, file, args.folder) };
                const auto alreadyThere { destinationFile.exists () };
                if (args.dryRun && alreadyThere && audioManager.isAssimil8orSupportedAudioFile (file) && ! FileOps::haveSameContents (file, destinationFile))
                    return CommandResult::failure (commandName, ErrorCode::refused, "a different file named '" + destinationFile.getFileName () + "' is already in " + args.folder.getFullPathName (),
                                                   VarObject ().set ("file", destinationFile.getFullPathName ()));

                const auto stagedSample { audioManager.stageSampleForPreset (file, workFolder) };
                if (stagedSample.file == juce::File ())
                    return CommandResult::failure (commandName, stagedSample.errorMessage.contains ("already in the preset folder") ? ErrorCode::refused : ErrorCode::ioFailure,
                                                   stagedSample.errorMessage, VarObject ().set ("file", file.getFullPathName ()).set ("imported", importedList));
                if (alreadyThere)
                {
                    result.warnings.add (destinationFile.getFileName () + " is already in the folder");
                    continue;
                }
                result.changes.push_back (makeFileChange (destinationFile, audioManager.isAssimil8orSupportedAudioFile (file) ? "copied" : "converted"));
                importedList.add (VarObject ().set ("source", file.getFullPathName ()).set ("file", destinationFile.getFullPathName ()));
            }
            result.data = VarObject ().set ("folder", args.folder.getFullPathName ()).set ("imported", importedList);
            return result;
        }

        CommandResult rename (const RenameArgs& args)
        {
            const juce::String commandName { "sample.rename" };
            if (! args.file.existsAsFile ())
                return notFound (commandName, "sample", args.file);
            auto newName { args.newName.trim () };
            if (newName.isEmpty () || newName.containsAnyOf ("/\\"))
                return CommandResult::failure (commandName, ErrorCode::invalidValue, "the new name must be a file name, not a path", VarObject ().set ("name", newName));
            if (! newName.containsChar ('.'))
                newName += args.file.getFileExtension ();
            if (newName.length () > kMaxSampleFileNameLength)
                return CommandResult::failure (commandName, ErrorCode::invalidValue, "'" + newName + "' is longer than " + juce::String (kMaxSampleFileNameLength) + " characters",
                                               VarObject ().set ("name", newName).set ("maxLength", kMaxSampleFileNameLength));
            if (const auto invalidCharacters { newName.removeCharacters (FileTypeHelpers::kValidFileSystemCharacters) }; invalidCharacters.isNotEmpty ())
                return CommandResult::failure (commandName, ErrorCode::invalidValue, "'" + newName + "' contains characters the Assimil8or does not accept: '" + invalidCharacters + "'",
                                               VarObject ().set ("name", newName).set ("invalidCharacters", invalidCharacters));
            const auto newFile { args.file.getSiblingFile (newName) };
            if (newFile.getFileName () == args.file.getFileName ())
                return CommandResult::success (commandName, VarObject ().set ("file", args.file.getFullPathName ()).set ("changed", false));
            // on a file system that ignores case, a change of case only finds the file itself
            if (newFile.exists () && ! newFile.getFileName ().equalsIgnoreCase (args.file.getFileName ()))
                return CommandResult::failure (commandName, ErrorCode::refused, newName + " already exists. files are never overwritten", VarObject ().set ("file", newFile.getFullPathName ()));

            // check the presets can be changed before anything is renamed
            const auto references { PresetFiles::findSampleReferences (args.file.getParentDirectory (), args.file.getFileName ()) };
            for (const auto& [presetFile, paths] : references)
            {
                const auto loadedPreset { PresetFiles::load (presetFile) };
                if (loadedPreset.hasParseErrors () && ! args.writeOptions.allowParseErrors)
                    return PresetEdits::parseErrorFailure (commandName, loadedPreset);
            }

            if (! args.writeOptions.dryRun && ! args.file.moveFileTo (newFile))
                return CommandResult::failure (commandName, ErrorCode::ioFailure, "could not rename " + args.file.getFullPathName ());
            auto result { CommandResult::success (commandName, VarObject ().set ("file", newFile.getFullPathName ()).set ("changed", true)) };
            auto renamedChange { makeFileChange (newFile, "renamed") };
            renamedChange.from = args.file.getFullPathName ();
            result.changes.push_back (renamedChange);
            for (const auto& [presetFile, paths] : references)
            {
                std::vector<PresetEdit> edits;
                for (const auto& path : paths)
                    edits.push_back ({ path, newName, false });
                const auto editResult { PresetEdits::applyEdits (commandName, presetFile, edits, args.writeOptions) };
                if (! editResult.isOk ())
                    return editResult;
                for (const auto& fileChange : editResult.changes)
                    result.changes.push_back (fileChange);
            }
            return result;
        }

        CommandResult unused (const UnusedArgs& args)
        {
            const juce::String commandName { "sample.unused" };
            if (! args.folder.isDirectory ())
                return notFound (commandName, "folder", args.folder);

            // every sample any preset in the folder uses, in any zone
            juce::StringArray usedSamples;
            for (const auto& presetFile : PresetFiles::findPresetFiles (args.folder))
            {
                PresetProperties presetProperties (PresetFiles::load (presetFile).presetVT, PresetProperties::WrapperType::client, PresetProperties::EnableCallbacks::no);
                presetProperties.forEachChannel ([&usedSamples] (juce::ValueTree channelVT, int)
                {
                    ChannelProperties (channelVT, ChannelProperties::WrapperType::client, ChannelProperties::EnableCallbacks::no).forEachZone ([&usedSamples] (juce::ValueTree zoneVT, int)
                    {
                        if (const auto sample { ZoneProperties (zoneVT, ZoneProperties::WrapperType::client, ZoneProperties::EnableCallbacks::no).getSample () }; sample.isNotEmpty ())
                            usedSamples.addIfNotAlreadyThere (sample);
                        return true;
                    });
                    return true;
                });
            }

            AudioManager audioManager;
            auto result { CommandResult::success (commandName, {}) };
            juce::Array<juce::var> unusedList;
            juce::Array<juce::File> audioFiles;
            for (const auto& entry : juce::RangedDirectoryIterator (args.folder, false, "*", juce::File::findFiles))
                if (! entry.getFile ().getFileName ().startsWithChar ('.') && audioManager.isA8ManagerSupportedAudioFile (entry.getFile ()))
                    audioFiles.add (entry.getFile ());
            audioFiles.sort ();
            for (const auto& audioFile : audioFiles)
            {
                if (usedSamples.contains (audioFile.getFileName ()))
                    continue;
                if (usedSamples.contains (audioFile.getFileName (), true))
                    result.warnings.add (audioFile.getFileName () + " is used by a preset with a different upper/lower case spelling, so it is counted as used");
                if (usedSamples.contains (audioFile.getFileName (), true))
                    continue;
                unusedList.add (audioFile.getFullPathName ());
                if (args.trash)
                {
                    if (! args.dryRun && ! FileOps::moveToTrash (audioFile))
                        return CommandResult::failure (commandName, ErrorCode::ioFailure, "could not move " + audioFile.getFullPathName () + " to the trash");
                    result.changes.push_back (makeFileChange (audioFile, "trashed"));
                }
            }
            result.data = VarObject ().set ("folder", args.folder.getFullPathName ()).set ("unused", unusedList);
            return result;
        }
    }
}
