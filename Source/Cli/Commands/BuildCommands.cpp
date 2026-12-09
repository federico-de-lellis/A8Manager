#include "BuildCommands.h"
#include "EditSession.h"
#include "FileOps.h"
#include "ParameterSchema.h"
#include "ParameterValues.h"
#include "PresetCommands.h"
#include "PresetFiles.h"
#include "PresetPath.h"
#include "SampleCommands.h"
#include "Assimil8or/FileTypeHelpers.h"
#include "Assimil8or/Preset/PresetProperties.h"

namespace Cli
{
    namespace BuildCommands
    {
        namespace
        {
            CommandResult notFound (const juce::String& commandName, const juce::String& what, juce::File file)
            {
                return CommandResult::failure (commandName, ErrorCode::notFound, what + " not found: " + file.getFullPathName (), VarObject ().set ("file", file.getFullPathName ()));
            }

            CommandResult checkChannel (const juce::String& commandName, int channel)
            {
                if (channel < 1 || channel > kNumChannels)
                    return CommandResult::failure (commandName, ErrorCode::valueOutOfRange, "channel must be between 1 and " + juce::String (kNumChannels),
                                                   VarObject ().set ("channel", channel).set ("min", 1).set ("max", kNumChannels));
                return CommandResult::success (commandName, {});
            }

            bool isStereoRight (juce::ValueTree presetVT, int channelIndex)
            {
                PresetProperties presetProperties (presetVT, PresetProperties::WrapperType::client, PresetProperties::EnableCallbacks::no);
                ChannelProperties channelProperties (presetProperties.getChannelVT (channelIndex), ChannelProperties::WrapperType::client, ChannelProperties::EnableCallbacks::no);
                return channelProperties.getChannelMode () == ChannelProperties::ChannelMode::stereoRight;
            }

            void setParameter (juce::ValueTree presetVT, const juce::String& path, const juce::var& value)
            {
                const auto resolvedPath { PresetPath::resolve (path) };
                jassert (resolvedPath.errorCode == ErrorCode::none);
                for (const auto& target : resolvedPath.targets)
                    target.parameterInfo->setValue (target.getSection (presetVT), value);
            }

            juce::var getParameter (juce::ValueTree presetVT, const juce::String& path)
            {
                const auto target { PresetPath::resolve (path).targets.front () };
                return target.parameterInfo->getValue (target.getSection (presetVT));
            }

            // checks the samples can be read, and that none in folder would have to be replaced to be used
            CommandResult checkSamples (const juce::String& commandName, const juce::Array<juce::File>& samples, juce::File folder, AudioManager& audioManager)
            {
                if (samples.isEmpty ())
                    return CommandResult::failure (commandName, ErrorCode::usage, "no samples were given");
                for (const auto& sample : samples)
                {
                    if (! sample.existsAsFile ())
                        return notFound (commandName, "sample", sample);
                    if (! audioManager.isA8ManagerSupportedAudioFile (sample) || audioManager.getReaderFor (sample) == nullptr)
                        return CommandResult::failure (commandName, ErrorCode::invalidValue, sample.getFileName () + " is not an audio file A8Manager can read", VarObject ().set ("file", sample.getFullPathName ()));
                    if (sample.getParentDirectory () == folder && ! audioManager.isAssimil8orSupportedAudioFile (sample))
                        return CommandResult::failure (commandName, ErrorCode::refused, sample.getFileName () + " is in the preset folder and has to be converted. run 'a8cli sample convert --replace' on it first",
                                                       VarObject ().set ("file", sample.getFullPathName ()));
                    const auto stagedFile { SampleCommands::getStagedFile (audioManager, sample, folder) };
                    if (stagedFile != sample && stagedFile.exists () && audioManager.isAssimil8orSupportedAudioFile (sample) && ! FileOps::haveSameContents (stagedFile, sample))
                        return CommandResult::failure (commandName, ErrorCode::refused, "a different file named '" + stagedFile.getFileName () + "' is already in " + folder.getFullPathName () +
                                                       ". samples are never overwritten. rename one of them first", VarObject ().set ("file", stagedFile.getFullPathName ()));
                }
                return CommandResult::success (commandName, {});
            }

            // the samples that will be copied, or converted, into folder
            std::vector<FileChange> getSampleChanges (const juce::Array<juce::File>& samples, juce::File folder, AudioManager& audioManager)
            {
                std::vector<FileChange> sampleChanges;
                for (const auto& sample : samples)
                {
                    const auto stagedFile { SampleCommands::getStagedFile (audioManager, sample, folder) };
                    if (stagedFile == sample || stagedFile.exists ())
                        continue;
                    FileChange fileChange;
                    fileChange.file = stagedFile.getFullPathName ();
                    fileChange.action = audioManager.isAssimil8orSupportedAudioFile (sample) ? "copied" : "converted";
                    fileChange.from = sample.getFullPathName ();
                    sampleChanges.push_back (fileChange);
                }
                return sampleChanges;
            }

            juce::File makeTemporaryFolder ()
            {
                auto folder { juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("a8cli", "") };
                folder.createDirectory ();
                return folder;
            }

            juce::StringArray getFileNames (const juce::Array<juce::File>& files)
            {
                juce::StringArray fileNames;
                for (const auto& file : files)
                    fileNames.add (file.getFullPathName ());
                return fileNames;
            }
        }

        juce::String getNoteNamingName (NoteNaming noteNaming)
        {
            return noteNaming == NoteNaming::rossum ? "rossum" : "a8manager";
        }

        juce::String getNoteName (int note, NoteNaming noteNaming)
        {
            return juce::MidiMessage::getMidiNoteName (note, true, true, noteNaming == NoteNaming::rossum ? 4 : 3);
        }

        double getMaximumUpwardTransposition (double sampleRate)
        {
            if (sampleRate <= 0.0)
                return 72.0;
            return 12.0 * (6.0 + std::log2 (48000.0 / sampleRate));
        }

        std::optional<int> parseNoteName (const juce::String& noteName, NoteNaming noteNaming)
        {
            const auto text { noteName.trim () };
            if (text.isEmpty ())
                return {};
            static const std::map<juce::juce_wchar, int> semitones { { 'C', 0 }, { 'D', 2 }, { 'E', 4 }, { 'F', 5 }, { 'G', 7 }, { 'A', 9 }, { 'B', 11 } };
            const auto letter { juce::CharacterFunctions::toUpperCase (text [0]) };
            if (semitones.count (letter) == 0)
                return {};
            auto semitone { semitones.at (letter) };
            auto rest { text.substring (1) };
            if (rest.startsWithChar ('#') || rest.startsWithIgnoreCase ("s"))
            {
                ++semitone;
                rest = rest.substring (1);
            }
            else if (rest.startsWithChar ('b'))
            {
                --semitone;
                rest = rest.substring (1);
            }
            if (rest.isEmpty () || ! rest.trimCharactersAtStart ("-").containsOnly ("0123456789") || rest.trimCharactersAtStart ("-").isEmpty () || rest.length () > 2)
                return {};
            // middle C, note 60, is C3 as A8Manager names notes (and the MIDI index base key), and C4 in Rossum's manuals
            const auto note { 12 * (rest.getIntValue () + (noteNaming == NoteNaming::rossum ? 1 : 2)) + semitone };
            if (note < 0 || note > 127)
                return {};
            return note;
        }

        std::optional<int> findNoteInName (const juce::String& name, NoteNaming noteNaming)
        {
            // the last note-like word: a letter A-G not following a letter, an optional sharp or flat, and an octave
            std::optional<int> lastNote;
            const auto text { name };
            for (auto index { 0 }; index < text.length (); ++index)
            {
                const auto letter { juce::CharacterFunctions::toUpperCase (text [index]) };
                if (letter < 'A' || letter > 'G' || (index > 0 && juce::CharacterFunctions::isLetter (text [index - 1])))
                    continue;
                auto end { index + 1 };
                if (end < text.length () && (text [end] == '#' || text [end] == 'b'))
                    ++end;
                if (end < text.length () && text [end] == '-')
                    ++end;
                const auto digitsStart { end };
                while (end < text.length () && juce::CharacterFunctions::isDigit (text [end]))
                    ++end;
                if (end == digitsStart || end - digitsStart > 1 || (end < text.length () && juce::CharacterFunctions::isLetterOrDigit (text [end]) && text [end] != '_'))
                    continue;
                if (const auto note { parseNoteName (text.substring (index, end), noteNaming) }; note.has_value ())
                    lastNote = note;
            }
            return lastNote;
        }

        CommandResult copyChannel (const ChannelCopyArgs& args)
        {
            const juce::String commandName { "channel.copy" };
            if (! args.presetFile.existsAsFile ())
                return notFound (commandName, "preset file", args.presetFile);
            if (const auto check { checkChannel (commandName, args.sourceChannel) }; ! check.isOk ())
                return check;
            if (args.destinationChannels.empty ())
                return CommandResult::failure (commandName, ErrorCode::usage, "no channels to copy to were given");
            for (const auto destinationChannel : args.destinationChannels)
                if (const auto check { checkChannel (commandName, destinationChannel) }; ! check.isOk ())
                    return check;

            const auto loadedPreset { PresetFiles::load (args.presetFile) };
            if (loadedPreset.hasParseErrors () && ! args.writeOptions.allowParseErrors)
                return PresetEdits::parseErrorFailure (commandName, loadedPreset);

            EditSession editSession (args.presetFile.getParentDirectory ());
            editSession.load (loadedPreset.presetVT);
            auto& editManager { editSession.getEditManager () };
            for (const auto destinationChannel : args.destinationChannels)
            {
                if (destinationChannel == args.sourceChannel)
                    continue;
                const auto sourceIndex { args.sourceChannel - 1 };
                const auto destinationIndex { destinationChannel - 1 };
                switch (args.what)
                {
                    case CopyWhat::settings: editManager.cloneChannelSettings (sourceIndex, destinationIndex); break;
                    case CopyWhat::zones: editManager.cloneChannelZones (sourceIndex, destinationIndex); break;
                    case CopyWhat::settingsAndZones:
                        editManager.cloneChannelSettings (sourceIndex, destinationIndex);
                        editManager.cloneChannelZones (sourceIndex, destinationIndex);
                        break;
                    case CopyWhat::minVoltages: editManager.cloneChannelMinVoltages (sourceIndex, destinationIndex); break;
                }
            }
            return PresetEdits::saveEditedPreset (commandName, args.presetFile, loadedPreset.presetVT, editSession.getPresetVT ().createCopy (), args.writeOptions);
        }

        CommandResult buildKit (const KitArgs& args)
        {
            const juce::String commandName { "kit.build" };
            if (! args.folder.isDirectory ())
                return notFound (commandName, "folder", args.folder);
            if (const auto check { checkChannel (commandName, args.firstChannel) }; ! check.isOk ())
                return check;
            AudioManager audioManager;
            if (const auto check { checkSamples (commandName, args.samples, args.folder, audioManager) }; ! check.isOk ())
                return check;

            // a stereo sample uses its channel and the next one, as its right side
            auto channelsNeeded { 0 };
            auto anyStereo { false };
            for (const auto& sample : args.samples)
            {
                const auto isStereo { audioManager.getReaderFor (sample)->numChannels >= 2 };
                anyStereo = anyStereo || isStereo;
                channelsNeeded += isStereo ? 2 : 1;
            }
            const auto channelsAvailable { kNumChannels - args.firstChannel + 1 };
            if (args.layout == KitLayout::channels && channelsNeeded > channelsAvailable)
                return CommandResult::failure (commandName, ErrorCode::valueOutOfRange, juce::String (args.samples.size ()) + " samples need " + juce::String (channelsNeeded) +
                                               " channels (stereo samples use two), but " + juce::String (channelsAvailable) + " are free from channel " + juce::String (args.firstChannel),
                                               VarObject ().set ("channelsNeeded", channelsNeeded).set ("channelsAvailable", channelsAvailable));
            if (args.layout == KitLayout::zones && args.samples.size () > kNumZones)
                return CommandResult::failure (commandName, ErrorCode::valueOutOfRange, "a channel has " + juce::String (kNumZones) + " zones, and " + juce::String (args.samples.size ()) + " samples were given");
            if (args.layout == KitLayout::zones && anyStereo && args.firstChannel == kNumChannels)
                return CommandResult::failure (commandName, ErrorCode::refused, "stereo samples need the channel after channel " + juce::String (args.firstChannel) + " for their right side");

            auto presetNumber { args.number.value_or (0) };
            if (! args.number.has_value ())
            {
                const auto freeNumber { PresetCommands::findFreePresetNumber (args.folder) };
                if (! freeNumber.has_value ())
                    return CommandResult::failure (commandName, ErrorCode::refused, args.folder.getFullPathName () + " already has " + juce::String (FileTypeHelpers::kMaxPresets) + " presets");
                presetNumber = freeNumber.value ();
            }
            else if (presetNumber < 1 || presetNumber > FileTypeHelpers::kMaxPresets)
            {
                return CommandResult::failure (commandName, ErrorCode::valueOutOfRange, "preset numbers must be between 1 and " + juce::String (FileTypeHelpers::kMaxPresets));
            }
            const auto presetFile { args.folder.getChildFile (FileTypeHelpers::getPresetFileName (presetNumber) + FileTypeHelpers::kYmlFileExtension) };
            if (presetFile.exists ())
                return CommandResult::failure (commandName, ErrorCode::refused, presetFile.getFileName () + " already exists. choose another --number", VarObject ().set ("file", presetFile.getFullPathName ()));

            // a dry run assigns into a temporary folder, so nothing is copied
            const auto workFolder { args.writeOptions.dryRun ? makeTemporaryFolder () : args.folder };
            const juce::ScopeGuard removeTemporaryFolder { [&workFolder, &args] () { if (args.writeOptions.dryRun) workFolder.deleteRecursively (); } };
            const auto sampleChanges { getSampleChanges (args.samples, args.folder, audioManager) };

            EditSession editSession (workFolder);
            auto& editManager { editSession.getEditManager () };
            if (args.name.has_value ())
            {
                const auto nameParameter { ParameterSchema::findParameter (ParameterScope::preset, "Name") };
                const auto parsedName { ParameterValues::parse (*nameParameter, args.name.value (), {}) };
                if (! parsedName.isOk ())
                    return CommandResult::failure (commandName, parsedName.errorCode, parsedName.errorMessage, parsedName.errorDetails);
                nameParameter->setValue (editSession.getPresetVT (), parsedName.value);
            }

            juce::Array<juce::var> layoutList;
            auto channelIndex { args.firstChannel - 1 };
            std::vector<int> usedChannels;
            if (args.layout == KitLayout::channels)
            {
                for (const auto& sample : args.samples)
                {
                    if (! editManager.assignSamples (channelIndex, 0, { sample.getFullPathName () }))
                        return CommandResult::failure (commandName, ErrorCode::refused, editSession.takeUserMessages ().joinIntoString (" "));
                    layoutList.add (VarObject ().set ("channel", channelIndex + 1).set ("zone", 1).set ("sample", SampleCommands::getStagedFile (audioManager, sample, args.folder).getFileName ()));
                    usedChannels.push_back (channelIndex);
                    // a stereo sample made the next channel its right side
                    const auto madeRightSide { channelIndex + 1 < kNumChannels && isStereoRight (editSession.getPresetVT (), channelIndex + 1) };
                    channelIndex += madeRightSide ? 2 : 1;
                }
            }
            else
            {
                if (! editManager.assignSamples (channelIndex, 0, getFileNames (args.samples)))
                    return CommandResult::failure (commandName, ErrorCode::refused, editSession.takeUserMessages ().joinIntoString (" "));
                for (auto sampleIndex { 0 }; sampleIndex < args.samples.size (); ++sampleIndex)
                    layoutList.add (VarObject ().set ("channel", channelIndex + 1).set ("zone", sampleIndex + 1)
                                                .set ("sample", SampleCommands::getStagedFile (audioManager, args.samples [sampleIndex], args.folder).getFileName ()));
                usedChannels.push_back (channelIndex);
            }
            if (args.oneShot)
                for (const auto usedChannel : usedChannels)
                    setParameter (editSession.getPresetVT (), "channel." + juce::String (usedChannel + 1) + ".PlayMode", 1);

            auto result { CommandResult::success (commandName, {}) };
            for (const auto& userMessage : editSession.takeUserMessages ())
                result.warnings.add (userMessage);
            result.changes = sampleChanges;
            const auto writeResult { PresetEdits::writePresetFile (presetFile, editSession.getPresetVT ().createCopy (), false, args.writeOptions) };
            if (writeResult.errorCode != ErrorCode::none)
                return CommandResult::failure (commandName, writeResult.errorCode, writeResult.errorMessage);
            result.changes.push_back (writeResult.fileChange);
            result.data = VarObject ().set ("file", presetFile.getFullPathName ()).set ("number", presetNumber).set ("layout", layoutList);
            return result;
        }

        CommandResult mapMultisample (const MultisampleArgs& args)
        {
            const juce::String commandName { "multisample.map" };
            if (! args.presetFile.existsAsFile ())
                return notFound (commandName, "preset file", args.presetFile);
            if (const auto check { checkChannel (commandName, args.channel) }; ! check.isOk ())
                return check;
            if (args.samples.size () > kNumZones)
                return CommandResult::failure (commandName, ErrorCode::valueOutOfRange, "a channel has " + juce::String (kNumZones) + " zones, and " + juce::String (args.samples.size ()) + " samples were given");
            const auto zeroVoltNote { args.zeroVoltNote.has_value () ? parseNoteName (args.zeroVoltNote.value (), args.noteNaming) : std::optional<int> { 60 } };
            if (! zeroVoltNote.has_value ())
                return CommandResult::failure (commandName, ErrorCode::invalidValue, "'" + args.zeroVoltNote.value_or ("") + "' is not a note name, such as C3 or F#2");
            const auto zeroVoltNoteName { getNoteName (zeroVoltNote.value (), args.noteNaming) };

            const auto folder { args.presetFile.getParentDirectory () };
            AudioManager audioManager;
            if (const auto check { checkSamples (commandName, args.samples, folder, audioManager) }; ! check.isOk ())
                return check;

            // the samples, highest note first
            std::vector<std::pair<int, juce::File>> notesAndSamples;
            juce::Array<juce::var> unnamed;
            for (const auto& sample : args.samples)
            {
                if (const auto note { findNoteInName (sample.getFileNameWithoutExtension (), args.noteNaming) }; note.has_value ())
                    notesAndSamples.emplace_back (note.value (), sample);
                else
                    unnamed.add (sample.getFileName ());
            }
            if (! unnamed.isEmpty ())
                return CommandResult::failure (commandName, ErrorCode::invalidValue, "no note name (such as C3 or F#2) was found in some sample names", VarObject ().set ("samples", unnamed));
            std::sort (notesAndSamples.begin (), notesAndSamples.end (), [] (const auto& first, const auto& second) { return first.first > second.first; });
            for (size_t sampleIndex { 1 }; sampleIndex < notesAndSamples.size (); ++sampleIndex)
                if (notesAndSamples [sampleIndex].first == notesAndSamples [sampleIndex - 1].first)
                    return CommandResult::failure (commandName, ErrorCode::invalidValue, notesAndSamples [sampleIndex].second.getFileName () + " and " +
                                                   notesAndSamples [sampleIndex - 1].second.getFileName () + " have the same note");

            const auto loadedPreset { PresetFiles::load (args.presetFile) };
            if (loadedPreset.hasParseErrors () && ! args.writeOptions.allowParseErrors)
                return PresetEdits::parseErrorFailure (commandName, loadedPreset);
            if (isStereoRight (loadedPreset.presetVT, args.channel - 1))
                return CommandResult::failure (commandName, ErrorCode::refused, "channel " + juce::String (args.channel) + " is the right side of a stereo pair");

            // the zones' voltages and pitches, checked before anything changes
            std::vector<std::pair<double, double>> minVoltagesAndPitchOffsets;
            for (size_t zoneIndex { 0 }; zoneIndex < notesAndSamples.size (); ++zoneIndex)
            {
                const auto note { notesAndSamples [zoneIndex].first };
                auto minVoltage { -5.0 };
                if (zoneIndex + 1 < notesAndSamples.size ())
                {
                    // this zone starts at the note halfway (rounded up) between its note and the next lower one
                    const auto lowestNote { (note + notesAndSamples [zoneIndex + 1].first) / 2 + 1 };
                    minVoltage = (lowestNote - 0.5 - zeroVoltNote.value ()) / 12.0;
                }
                const auto pitchOffset { static_cast<double> (zeroVoltNote.value () - note) };
                if (minVoltage <= -5.0 && zoneIndex + 1 < notesAndSamples.size ())
                    return CommandResult::failure (commandName, ErrorCode::valueOutOfRange, "the notes reach too far below " + zeroVoltNoteName + " (the lowest minimum voltage is -5V). use a lower --zero-volt-note");
                if (minVoltage > 4.99)
                    return CommandResult::failure (commandName, ErrorCode::valueOutOfRange, "the notes reach too far above " + zeroVoltNoteName + " (the highest minimum voltage is 4.99V). use a higher --zero-volt-note");
                if (pitchOffset < -96.0 || pitchOffset > 60.0)
                    return CommandResult::failure (commandName, ErrorCode::valueOutOfRange, notesAndSamples [zoneIndex].second.getFileName () + " needs a pitch offset of " + juce::String (pitchOffset) + ", outside -96 to 60");
                minVoltagesAndPitchOffsets.emplace_back (minVoltage, pitchOffset);
            }

            const auto workFolder { args.writeOptions.dryRun ? makeTemporaryFolder () : folder };
            const juce::ScopeGuard removeTemporaryFolder { [&workFolder, &args] () { if (args.writeOptions.dryRun) workFolder.deleteRecursively (); } };
            const auto sampleChanges { getSampleChanges (args.samples, folder, audioManager) };

            EditSession editSession (workFolder);
            editSession.load (loadedPreset.presetVT);
            auto& editManager { editSession.getEditManager () };
            const auto channelIndex { args.channel - 1 };
            if (editManager.getNumUsedZones (channelIndex) > 0 && ! args.writeOptions.allowDataLoss)
                return CommandResult::failure (commandName, ErrorCode::refused, "channel " + juce::String (args.channel) + " already has zones. use --allow-data-loss to replace them");
            editManager.clearAllZones (channelIndex);
            juce::Array<juce::File> sortedSamples;
            for (const auto& [note, sample] : notesAndSamples)
                sortedSamples.add (sample);
            if (! editManager.assignSamples (channelIndex, 0, getFileNames (sortedSamples)))
                return CommandResult::failure (commandName, ErrorCode::refused, editSession.takeUserMessages ().joinIntoString (" "));

            // the zones, and their stereo right side when there is one
            auto presetVT { editSession.getPresetVT () };
            const auto hasRightSide { channelIndex + 1 < kNumChannels && isStereoRight (presetVT, channelIndex + 1) };
            juce::Array<juce::var> zoneList;
            for (size_t zoneIndex { 0 }; zoneIndex < notesAndSamples.size (); ++zoneIndex)
            {
                const auto [minVoltage, pitchOffset] { minVoltagesAndPitchOffsets [zoneIndex] };
                juce::StringArray channels { juce::String (args.channel) };
                const auto zonePath { ".zone." + juce::String (static_cast<int> (zoneIndex) + 1) + "." };
                if (hasRightSide && getParameter (presetVT, "channel." + juce::String (args.channel + 1) + zonePath + "Sample") == getParameter (presetVT, "channel." + juce::String (args.channel) + zonePath + "Sample"))
                    channels.add (juce::String (args.channel + 1));
                for (const auto& channel : channels)
                {
                    setParameter (presetVT, "channel." + channel + zonePath + "MinVoltage", minVoltage);
                    setParameter (presetVT, "channel." + channel + zonePath + "PitchOffset", pitchOffset);
                }
                zoneList.add (VarObject ().set ("zone", static_cast<int> (zoneIndex) + 1)
                                          .set ("sample", SampleCommands::getStagedFile (audioManager, notesAndSamples [zoneIndex].second, folder).getFileName ())
                                          .set ("note", getNoteName (notesAndSamples [zoneIndex].first, args.noteNaming))
                                          .set ("minVoltage", minVoltage)
                                          .set ("pitchOffset", pitchOffset));
            }
            if (args.zonesCv.has_value ())
            {
                const auto zonesCvParameter { ParameterSchema::findParameter (ParameterScope::channel, "ZonesCV") };
                const auto parsedCv { ParameterValues::parse (*zonesCvParameter, args.zonesCv.value (), {}) };
                if (! parsedCv.isOk ())
                    return CommandResult::failure (commandName, parsedCv.errorCode, parsedCv.errorMessage, parsedCv.errorDetails);
                setParameter (presetVT, "channel." + juce::String (args.channel) + ".ZonesCV", parsedCv.value);
                // the same CV plays the sample at pitch: 0.50 is 1V per octave (manual, Pitch CV), the default amount
                setParameter (presetVT, "channel." + juce::String (args.channel) + ".PitchCV", VarObject ().set ("input", parsedCv.value).set ("amount", 0.5));
            }

            // the Assimil8or limits how far a sample is transposed up (manual, Pitch): warn about zones whose pitch offset,
            // with the channel's Pitch, goes past that
            juce::StringArray transposedTooFar;
            const auto channelPitch { static_cast<double> (getParameter (presetVT, "channel." + juce::String (args.channel) + ".Pitch")) };
            for (size_t zoneIndex { 0 }; zoneIndex < notesAndSamples.size (); ++zoneIndex)
            {
                const auto sampleRate { audioManager.getReaderFor (notesAndSamples [zoneIndex].second)->sampleRate };
                const auto upwardTransposition { channelPitch + minVoltagesAndPitchOffsets [zoneIndex].second };
                if (upwardTransposition > getMaximumUpwardTransposition (sampleRate))
                    transposedTooFar.add ("zone " + juce::String (static_cast<int> (zoneIndex) + 1) + " (" + juce::String (upwardTransposition) + " semitones, at most " +
                                          juce::String (getMaximumUpwardTransposition (sampleRate), 1) + " at " + juce::String (sampleRate / 1000.0, 1) + " kHz)");
            }

            auto result { PresetEdits::saveEditedPreset (commandName, args.presetFile, loadedPreset.presetVT, presetVT.createCopy (), args.writeOptions, sampleChanges) };
            if (result.isOk ())
            {
                result.data.getDynamicObject ()->setProperty ("zones", zoneList);
                result.data.getDynamicObject ()->setProperty ("zeroVoltNote", zeroVoltNoteName);
                result.data.getDynamicObject ()->setProperty ("noteNames", getNoteNamingName (args.noteNaming));
                if (args.zonesCv.has_value ())
                    result.warnings.add ("the zones follow 1V per octave with " + zeroVoltNoteName + " at 0V on " + args.zonesCv.value ().toUpperCase () + ", which also sets the pitch (PitchCV 0.50)");
                else
                    result.warnings.add ("the zones follow 1V per octave with " + zeroVoltNoteName + " at 0V. use --zones-cv to choose the CV input, which also sets PitchCV, so the samples track pitch");
                if (! transposedTooFar.isEmpty ())
                    result.warnings.add ("these zones are transposed up further than the Assimil8or allows, and will be limited: " + transposedTooFar.joinIntoString (", ") +
                                         ". use a higher --zero-volt-note");
            }
            return result;
        }
    }
}
