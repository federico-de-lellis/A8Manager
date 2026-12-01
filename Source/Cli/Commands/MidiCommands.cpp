#include "MidiCommands.h"
#include "Assimil8or/MidiSetup/MidiSetupFile.h"
#include "Assimil8or/MidiSetup/MidiSetupProperties.h"

namespace Cli
{
    namespace MidiCommands
    {
        namespace
        {
            // a MIDI setup value. labels are those of the MIDI configuration window. displayOffset is added to the stored value
            // to give the number shown, and typed (the basic channel is stored as 0-15, and shown as 1-16)
            struct MidiParameter
            {
                juce::String name;
                int minimum { 0 };
                int maximum { 0 };
                int displayOffset { 0 };
                std::map<int, juce::String> labels;
                std::function<int (MidiSetupProperties&)> getValue;
                std::function<void (MidiSetupProperties&, int)> setValue;
            };

            std::map<int, juce::String> makeLabels (int firstValue, const juce::StringArray& labels)
            {
                std::map<int, juce::String> labelMap;
                for (auto labelIndex { 0 }; labelIndex < labels.size (); ++labelIndex)
                    labelMap [firstValue + labelIndex] = labels [labelIndex];
                return labelMap;
            }

            std::map<int, juce::String> makeCCLabels ()
            {
                std::map<int, juce::String> labels { { -1, "<= CV in Jacks" } };
                for (auto ccNumber { 0 }; ccNumber < 96; ++ccNumber)
                    labels [ccNumber] = "<= CC# " + juce::String (ccNumber);
                const juce::StringArray otherLabels { "<= CC# 16 - 23", "<= CC# 24-31", "<= CC# 104-111", "<= CC# 112-119", "<= Pressure", "<= Velocity", "<= Note #",
                                                      "0..5V => Tx 16+", "0..5V => Tx 24+", "0..5V => Tx 104+", "0..5V => Tx 112+",
                                                      "-5..5V => Tx 16+", "-5..5V => Tx 24+", "-5..5V => Tx 104+", "-5..5V => Tx 112+",
                                                      "0..5V => multi 16", "0..5V => multi 24", "0..5V => multi 104+", "0..5V => multi 112+",
                                                      "-5..5V => multi 16", "-5..5V => multi 24", "-5..5V => multi 104+", "-5..5V => multi 112+" };
                for (auto labelIndex { 0 }; labelIndex < otherLabels.size (); ++labelIndex)
                    labels [96 + labelIndex] = otherLabels [labelIndex];
                return labels;
            }

            const std::vector<MidiParameter>& getMidiParameters ()
            {
                using MP = MidiSetupProperties;
                static const std::vector<MidiParameter> parameters {
                    { "mode", 0, 2, 0, makeLabels (0, { "Omni", "Uni", "Multi" }), [] (MP& mp) { return mp.getMode (); }, [] (MP& mp, int value) { mp.setMode (value, false); } },
                    { "assign", 0, 14, 0, [] ()
                        {
                            auto labels { makeLabels (0, { "Dynamic", "Dynamic II", "Chroma 8", "Chroma VZ", "Chroma KZ", "SP - 1200", "SP - 1200 X" }) };
                            labels.merge (makeLabels (10, { "Multi", "Multi VZ", "Multi KZ", "No Trigger", "Indexed KZ" }));
                            return labels;
                        } (), [] (MP& mp) { return mp.getAssign (); }, [] (MP& mp, int value) { mp.setAssign (value, false); } },
                    { "basicChannel", 0, 15, 1, {}, [] (MP& mp) { return mp.getBasicChannel (); }, [] (MP& mp, int value) { mp.setBasicChannel (value, false); } },
                    { "rcvProgramChange", 0, 2, 0, makeLabels (0, { "Off", "Exists", "Any" }), [] (MP& mp) { return mp.getRcvProgramChange (); }, [] (MP& mp, int value) { mp.setRcvProgramChange (value, false); } },
                    { "xmtProgramChange", 0, 1, 0, makeLabels (0, { "Off", "On" }), [] (MP& mp) { return mp.getXmtProgramChange (); }, [] (MP& mp, int value) { mp.setXmtProgramChange (value, false); } },
                    { "colACC", -1, 118, 0, makeCCLabels (), [] (MP& mp) { return mp.getColACC (); }, [] (MP& mp, int value) { mp.setColACC (value, false); } },
                    { "colBCC", -1, 118, 0, makeCCLabels (), [] (MP& mp) { return mp.getColBCC (); }, [] (MP& mp, int value) { mp.setColBCC (value, false); } },
                    { "colCCC", -1, 118, 0, makeCCLabels (), [] (MP& mp) { return mp.getColCCC (); }, [] (MP& mp, int value) { mp.setColCCC (value, false); } },
                    { "pitchWheelSemi", 0, 48, 0, {}, [] (MP& mp) { return mp.getPitchWheelSemi (); }, [] (MP& mp, int value) { mp.setPitchWheelSemi (value, false); } },
                    { "velocityDepth", 0, 127, 0, {}, [] (MP& mp) { return mp.getVelocityDepth (); }, [] (MP& mp, int value) { mp.setVelocityDepth (value, false); } },
                    { "notifications", 0, 1, 0, makeLabels (0, { "Off", "On" }), [] (MP& mp) { return mp.getNotifications (); }, [] (MP& mp, int value) { mp.setNotifications (value, false); } },
                    { "indexBaseKey", 0, 120, 0, [] ()
                        {
                            std::map<int, juce::String> labels;
                            for (auto baseKey { 0 }; baseKey <= 120; ++baseKey)
                                labels [baseKey] = juce::String (baseKey) + " (" + juce::MidiMessage::getMidiNoteName (baseKey, true, true, 3) + ")";
                            return labels;
                        } (), [] (MP& mp) { return mp.getIndexBaseKey (); }, [] (MP& mp, int value) { mp.setIndexBaseKey (value, false); } }
                };
                return parameters;
            }

            const MidiParameter* findMidiParameter (const juce::String& name)
            {
                for (const auto& parameter : getMidiParameters ())
                    if (parameter.name.equalsIgnoreCase (name))
                        return &parameter;
                return nullptr;
            }

            // the assignments the configuration window offers for a mode
            bool isAssignValidForMode (int assign, int mode)
            {
                return mode < 2 ? (assign >= 0 && assign <= 6) : (assign >= 10 && assign <= 14);
            }

            juce::File getMidiSetupFile (juce::File folder, int setup)
            {
                return folder.getChildFile ("midi" + juce::String (setup)).withFileExtension ("yml");
            }

            juce::ValueTree loadMidiSetup (juce::File folder, int setup)
            {
                if (const auto midiSetupFile { getMidiSetupFile (folder, setup) }; midiSetupFile.existsAsFile ())
                {
                    juce::StringArray lines;
                    midiSetupFile.readLines (lines);
                    MidiSetupFile midiSetupFileParser;
                    return midiSetupFileParser.parse (lines).createCopy ();
                }
                return MidiSetupProperties ({}, MidiSetupProperties::WrapperType::owner, MidiSetupProperties::EnableCallbacks::no).getValueTree ();
            }

            juce::String formatMidiValue (const MidiParameter& parameter, int storedValue)
            {
                if (const auto label { parameter.labels.find (storedValue) }; label != parameter.labels.end ())
                    return label->second;
                return juce::String (storedValue + parameter.displayOffset);
            }

            juce::var getMidiValues (juce::ValueTree midiSetupVT)
            {
                MidiSetupProperties midiSetupProperties (midiSetupVT, MidiSetupProperties::WrapperType::client, MidiSetupProperties::EnableCallbacks::no);
                VarObject values;
                for (const auto& parameter : getMidiParameters ())
                    values.set (parameter.name, parameter.getValue (midiSetupProperties) + parameter.displayOffset);
                return values;
            }

            // a typed value, as a number (as shown) or a label. returns the stored value
            std::optional<int> parseMidiValue (const MidiParameter& parameter, const juce::String& text)
            {
                const auto trimmed { text.trim () };
                if (trimmed.isNotEmpty () && trimmed.trimCharactersAtStart ("-").containsOnly ("0123456789"))
                    return trimmed.getIntValue () - parameter.displayOffset;
                const auto compact { trimmed.removeCharacters (" ") };
                for (const auto& [value, label] : parameter.labels)
                {
                    if (label.removeCharacters (" ").equalsIgnoreCase (compact))
                        return value;
                    // index base keys can also be given as a note name, ie. C3
                    if (parameter.name == "indexBaseKey" && label.fromFirstOccurrenceOf ("(", false, false).upToFirstOccurrenceOf (")", false, false).equalsIgnoreCase (compact))
                        return value;
                }
                return {};
            }

            CommandResult checkFolderAndSetup (const juce::String& commandName, juce::File folder, int setup)
            {
                if (! folder.isDirectory ())
                    return CommandResult::failure (commandName, ErrorCode::notFound, "folder not found: " + folder.getFullPathName (), VarObject ().set ("folder", folder.getFullPathName ()));
                if (setup < 1 || setup > kNumMidiSetups)
                    return CommandResult::failure (commandName, ErrorCode::valueOutOfRange, "MIDI setups are numbered 1 to " + juce::String (kNumMidiSetups),
                                                   VarObject ().set ("setup", setup).set ("min", 1).set ("max", kNumMidiSetups));
                return CommandResult::success (commandName, {});
            }

            // writes a setup through MidiSetupFile, unless nothing changed. adds what changed to result
            CommandResult writeMidiSetup (CommandResult result, juce::File folder, int setup, juce::ValueTree oldSetupVT, juce::ValueTree newSetupVT, bool dryRun)
            {
                const auto midiSetupFile { getMidiSetupFile (folder, setup) };
                MidiSetupProperties oldProperties (oldSetupVT, MidiSetupProperties::WrapperType::client, MidiSetupProperties::EnableCallbacks::no);
                MidiSetupProperties newProperties (newSetupVT, MidiSetupProperties::WrapperType::client, MidiSetupProperties::EnableCallbacks::no);
                FileChange fileChange;
                for (const auto& parameter : getMidiParameters ())
                    if (parameter.getValue (oldProperties) != parameter.getValue (newProperties))
                        fileChange.fields.push_back ({ "midi" + juce::String (setup) + "." + parameter.name, parameter.getValue (oldProperties) + parameter.displayOffset,
                                                       parameter.getValue (newProperties) + parameter.displayOffset });
                if (fileChange.fields.empty ())
                    return result;

                MidiSetupFile midiSetupFileWriter;
                const auto newText { midiSetupFileWriter.getFileContents (newSetupVT.createCopy ()) };
                fileChange.file = midiSetupFile.getFullPathName ();
                fileChange.action = midiSetupFile.existsAsFile () ? "modified" : "created";
                fileChange.textDiff = PresetEdits::makeTextDiff (midiSetupFile.existsAsFile () ? midiSetupFile.loadFileAsString () : juce::String (), newText);
                if (! dryRun)
                {
                    midiSetupFileWriter.write (midiSetupFile, newSetupVT.createCopy ());
                    if (midiSetupFile.loadFileAsString () != newText)
                        return CommandResult::failure (result.command, ErrorCode::ioFailure, "could not write " + midiSetupFile.getFullPathName ());
                }
                result.changes.push_back (fileChange);
                return result;
            }
        }

        juce::var describeParameters ()
        {
            juce::Array<juce::var> parameterList;
            for (const auto& parameter : getMidiParameters ())
            {
                MidiSetupProperties defaultProperties ({}, MidiSetupProperties::WrapperType::owner, MidiSetupProperties::EnableCallbacks::no);
                VarObject description;
                description.set ("name", parameter.name)
                           .set ("min", parameter.minimum + parameter.displayOffset)
                           .set ("max", parameter.maximum + parameter.displayOffset)
                           .set ("default", parameter.getValue (defaultProperties) + parameter.displayOffset);
                if (! parameter.labels.empty ())
                {
                    VarObject labels;
                    for (const auto& [value, label] : parameter.labels)
                        labels.set (juce::String (value), label);
                    description.set ("labels", labels);
                }
                parameterList.add (description);
            }
            return parameterList;
        }

        CommandResult show (const ShowArgs& args)
        {
            const juce::String commandName { "midi.show" };
            if (args.setup.has_value ())
                if (const auto check { checkFolderAndSetup (commandName, args.folder, args.setup.value ()) }; ! check.isOk ())
                    return check;
            if (! args.folder.isDirectory ())
                return checkFolderAndSetup (commandName, args.folder, 1);

            juce::Array<juce::var> setupList;
            for (auto setup { 1 }; setup <= kNumMidiSetups; ++setup)
            {
                if (args.setup.has_value () && args.setup.value () != setup)
                    continue;
                const auto midiSetupFile { getMidiSetupFile (args.folder, setup) };
                VarObject labels;
                const auto midiSetupVT { loadMidiSetup (args.folder, setup) };
                MidiSetupProperties midiSetupProperties (midiSetupVT, MidiSetupProperties::WrapperType::client, MidiSetupProperties::EnableCallbacks::no);
                for (const auto& parameter : getMidiParameters ())
                    labels.set (parameter.name, formatMidiValue (parameter, parameter.getValue (midiSetupProperties)));
                setupList.add (VarObject ().set ("setup", setup)
                                           .set ("file", midiSetupFile.getFullPathName ())
                                           .set ("exists", midiSetupFile.existsAsFile ())
                                           .set ("values", getMidiValues (midiSetupVT))
                                           .set ("labels", labels));
            }
            return CommandResult::success (commandName, VarObject ().set ("folder", args.folder.getFullPathName ()).set ("setups", setupList));
        }

        CommandResult set (const SetArgs& args)
        {
            const juce::String commandName { "midi.set" };
            if (const auto check { checkFolderAndSetup (commandName, args.folder, args.setup) }; ! check.isOk ())
                return check;
            if (args.values.empty ())
                return CommandResult::failure (commandName, ErrorCode::usage, "no values were given");

            const auto oldSetupVT { loadMidiSetup (args.folder, args.setup) };
            auto newSetupVT { oldSetupVT.createCopy () };
            MidiSetupProperties newProperties (newSetupVT, MidiSetupProperties::WrapperType::client, MidiSetupProperties::EnableCallbacks::no);

            // the mode is applied first, since the assignments that are allowed depend on it
            auto orderedValues { args.values };
            std::stable_partition (orderedValues.begin (), orderedValues.end (), [] (const auto& nameAndValue) { return nameAndValue.first.equalsIgnoreCase ("mode"); });
            auto assignWasGiven { false };
            for (const auto& [name, text] : orderedValues)
            {
                const auto parameter { findMidiParameter (name) };
                if (parameter == nullptr)
                {
                    juce::StringArray names;
                    for (const auto& midiParameter : getMidiParameters ())
                        names.add (midiParameter.name);
                    return CommandResult::failure (commandName, ErrorCode::unknownParameter, "unknown MIDI setup value '" + name + "'. the values are: " + names.joinIntoString (", "));
                }
                const auto value { parseMidiValue (*parameter, text) };
                if (! value.has_value ())
                    return CommandResult::failure (commandName, ErrorCode::invalidValue, parameter->name + ": '" + text + "' is not a number or one of its labels", VarObject ().set ("value", text));
                const auto isOutOfRange { value.value () < parameter->minimum || value.value () > parameter->maximum ||
                                          (parameter->name == "assign" && ! isAssignValidForMode (value.value (), newProperties.getMode ())) };
                if (isOutOfRange)
                {
                    const auto rangeText { parameter->name == "assign" ? juce::String (newProperties.getMode () < 2 ? "0 to 6 in Omni and Uni mode" : "10 to 14 in Multi mode")
                                                                       : juce::String (parameter->minimum + parameter->displayOffset) + " to " + juce::String (parameter->maximum + parameter->displayOffset) };
                    return CommandResult::failure (commandName, ErrorCode::valueOutOfRange, parameter->name + ": '" + text + "' is out of range " + rangeText,
                                                   VarObject ().set ("value", text).set ("parameter", parameter->name));
                }
                parameter->setValue (newProperties, value.value ());
                assignWasGiven = assignWasGiven || parameter->name == "assign";
            }

            auto result { CommandResult::success (commandName, VarObject ().set ("file", getMidiSetupFile (args.folder, args.setup).getFullPathName ())) };
            // as in the configuration window, changing the mode picks the first assignment of the new mode when the current one does not fit
            if (! assignWasGiven && ! isAssignValidForMode (newProperties.getAssign (), newProperties.getMode ()))
            {
                newProperties.setAssign (newProperties.getMode () < 2 ? 0 : 10, false);
                result.warnings.add ("the assignment was changed to " + formatMidiValue (*findMidiParameter ("assign"), newProperties.getAssign ()) + ", to fit the new mode");
            }
            return writeMidiSetup (result, args.folder, args.setup, oldSetupVT, newSetupVT, args.dryRun);
        }

        CommandResult copy (const CopyArgs& args)
        {
            const juce::String commandName { "midi.copy" };
            if (const auto check { checkFolderAndSetup (commandName, args.folder, args.fromSetup) }; ! check.isOk ())
                return check;
            if (args.toSetups.empty ())
                return CommandResult::failure (commandName, ErrorCode::usage, "no setups to copy to were given");
            const auto sourceVT { loadMidiSetup (args.folder, args.fromSetup) };
            auto result { CommandResult::success (commandName, VarObject ().set ("from", args.fromSetup)) };
            for (const auto toSetup : args.toSetups)
            {
                if (const auto check { checkFolderAndSetup (commandName, args.folder, toSetup) }; ! check.isOk ())
                    return check;
                if (toSetup == args.fromSetup)
                    continue;
                result = writeMidiSetup (result, args.folder, toSetup, loadMidiSetup (args.folder, toSetup), sourceVT.createCopy (), args.dryRun);
                if (! result.isOk ())
                    return result;
            }
            return result;
        }
    }
}
