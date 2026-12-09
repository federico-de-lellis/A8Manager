#include "PresetEdits.h"
#include "ExtendedParameters.h"
#include "FileOps.h"
#include "ParameterValues.h"
#include "PresetPath.h"
#include "Assimil8or/Assimil8orPreset.h"
#include "Assimil8or/Extended/ExtendedSettings.h"
#include "Assimil8or/Preset/PresetProperties.h"

namespace Cli
{
    namespace PresetEdits
    {
        namespace
        {
            const auto kRoundingTolerance { 1e-5 }; // the writer keeps about six significant digits
        }

        std::vector<FieldChange> diffPresets (juce::ValueTree oldPresetVT, juce::ValueTree newPresetVT, double tolerance)
        {
            auto areNear = [tolerance] (double first, double second)
            {
                return std::abs (first - second) <= tolerance * std::max (1.0, std::max (std::abs (first), std::abs (second)));
            };
            std::vector<FieldChange> fieldChanges;
            // the sections are looked up once for all of their parameters
            auto compare = [&fieldChanges, &areNear, tolerance] (const ParameterInfo& parameterInfo, int channelIndex, int zoneIndex, juce::ValueTree oldSectionVT, juce::ValueTree newSectionVT)
            {
                const ParameterTarget target { &parameterInfo, channelIndex, zoneIndex };
                const auto oldValue { parameterInfo.getValue (oldSectionVT) };
                const auto newValue { parameterInfo.getValue (newSectionVT) };
                if (ParameterValues::areEqual (parameterInfo, oldValue, newValue))
                    return;
                if (tolerance > 0.0)
                {
                    if ((parameterInfo.type == ParameterType::real || parameterInfo.type == ParameterType::loopLength) && ! oldValue.isVoid () && ! newValue.isVoid () &&
                        areNear (static_cast<double> (oldValue), static_cast<double> (newValue)))
                        return;
                    if (parameterInfo.type == ParameterType::cvInputAndAmount && oldValue ["input"] == newValue ["input"] &&
                        areNear (static_cast<double> (oldValue ["amount"]), static_cast<double> (newValue ["amount"])))
                        return;
                }
                fieldChanges.push_back ({ target.getPath (), oldValue, newValue });
            };

            auto compareSection = [&compare, &oldPresetVT, &newPresetVT] (ParameterScope scope, int channelIndex, int zoneIndex)
            {
                const auto oldSectionVT { ParameterTarget { nullptr, channelIndex, zoneIndex }.getSection (oldPresetVT) };
                const auto newSectionVT { ParameterTarget { nullptr, channelIndex, zoneIndex }.getSection (newPresetVT) };
                for (const auto& parameterInfo : ParameterSchema::getParameters ())
                    if (parameterInfo.scope == scope)
                        compare (parameterInfo, channelIndex, zoneIndex, oldSectionVT, newSectionVT);
            };
            compareSection (ParameterScope::preset, -1, -1);
            for (auto channelIndex { 0 }; channelIndex < kNumChannels; ++channelIndex)
            {
                compareSection (ParameterScope::channel, channelIndex, -1);
                for (auto zoneIndex { 0 }; zoneIndex < kNumZones; ++zoneIndex)
                    compareSection (ParameterScope::zone, channelIndex, zoneIndex);
            }

            // the extra lines kept from the end of the file that are not compared above, compared as text
            const auto oldExtraLines { ExtendedSettings::fromPreset (oldPresetVT).getUncoveredText () };
            const auto newExtraLines { ExtendedSettings::fromPreset (newPresetVT).getUncoveredText () };
            if (oldExtraLines != newExtraLines)
                fieldChanges.push_back ({ PresetEdits::kExtraLinesPath, oldExtraLines, newExtraLines });
            return fieldChanges;
        }

        juce::String makeTextDiff (const juce::String& oldText, const juce::String& newText)
        {
            const auto oldLines { juce::StringArray::fromLines (oldText) };
            const auto newLines { juce::StringArray::fromLines (newText) };
            const auto numOld { static_cast<size_t> (oldLines.size ()) };
            const auto numNew { static_cast<size_t> (newLines.size ()) };

            // longest common subsequence of lines. preset files are a few hundred lines at most
            std::vector<std::vector<int>> common (numOld + 1, std::vector<int> (numNew + 1, 0));
            for (auto oldIndex { numOld }; oldIndex-- > 0;)
                for (auto newIndex { numNew }; newIndex-- > 0;)
                    common [oldIndex][newIndex] = oldLines [static_cast<int> (oldIndex)] == newLines [static_cast<int> (newIndex)]
                                                ? common [oldIndex + 1][newIndex + 1] + 1
                                                : std::max (common [oldIndex + 1][newIndex], common [oldIndex][newIndex + 1]);

            struct DiffLine
            {
                char kind;
                juce::String text;
            };
            std::vector<DiffLine> diffLines;
            size_t oldIndex { 0 };
            size_t newIndex { 0 };
            while (oldIndex < numOld || newIndex < numNew)
            {
                if (oldIndex < numOld && newIndex < numNew && oldLines [static_cast<int> (oldIndex)] == newLines [static_cast<int> (newIndex)])
                {
                    diffLines.push_back ({ ' ', oldLines [static_cast<int> (oldIndex)] });
                    ++oldIndex;
                    ++newIndex;
                }
                else if (oldIndex < numOld && (newIndex == numNew || common [oldIndex + 1][newIndex] >= common [oldIndex][newIndex + 1]))
                {
                    diffLines.push_back ({ '-', oldLines [static_cast<int> (oldIndex)] });
                    ++oldIndex;
                }
                else
                {
                    diffLines.push_back ({ '+', newLines [static_cast<int> (newIndex)] });
                    ++newIndex;
                }
            }

            // keep one line of context around each change
            juce::StringArray output;
            auto lastOutputIndex { -2 };
            for (auto lineIndex { 0 }; lineIndex < static_cast<int> (diffLines.size ()); ++lineIndex)
            {
                auto isNearChange { false };
                for (auto nearIndex { std::max (0, lineIndex - 1) }; nearIndex <= std::min (static_cast<int> (diffLines.size ()) - 1, lineIndex + 1); ++nearIndex)
                    isNearChange = isNearChange || diffLines [static_cast<size_t> (nearIndex)].kind != ' ';
                if (! isNearChange)
                    continue;
                if (lastOutputIndex >= 0 && lineIndex != lastOutputIndex + 1)
                    output.add ("...");
                const auto& diffLine { diffLines [static_cast<size_t> (lineIndex)] };
                output.add (juce::String::charToString (diffLine.kind) + " " + diffLine.text);
                lastOutputIndex = lineIndex;
            }
            return output.joinIntoString ("\n");
        }

        juce::ValueTree reparse (const juce::String& fileText)
        {
            Assimil8orPreset assimil8orPreset;
            assimil8orPreset.parse (juce::StringArray::fromLines (fileText));
            return assimil8orPreset.getPresetVT ().createCopy ();
        }

        juce::String render (juce::File presetFile, juce::ValueTree presetVT)
        {
            Assimil8orPreset assimil8orPreset;
            // getFileContents sets the preset number from the file name, so it is given a copy
            return assimil8orPreset.getFileContents (presetFile, presetVT.createCopy ());
        }

        CommandResult parseErrorFailure (const juce::String& commandName, const LoadedPreset& loadedPreset)
        {
            return CommandResult::failure (commandName, ErrorCode::parseErrors,
                                           loadedPreset.file.getFileName () + " has lines that could not be read, and saving it would remove them. "
                                           "fix the file, or use --allow-parse-errors to save it anyway",
                                           VarObject ().set ("file", loadedPreset.file.getFullPathName ()).set ("parseErrors", PresetFiles::getParseErrorList (loadedPreset)));
        }

        CommandResult applyEdits (const juce::String& commandName, juce::File presetFile, const std::vector<PresetEdit>& edits, const WriteOptions& writeOptions)
        {
            if (! presetFile.existsAsFile ())
                return CommandResult::failure (commandName, ErrorCode::notFound, "preset file not found: " + presetFile.getFullPathName (),
                                               VarObject ().set ("file", presetFile.getFullPathName ()));
            if (edits.empty ())
                return CommandResult::failure (commandName, ErrorCode::usage, "no changes were given");

            const auto loadedPreset { PresetFiles::load (presetFile) };
            if (loadedPreset.hasParseErrors () && ! writeOptions.allowParseErrors)
                return parseErrorFailure (commandName, loadedPreset);

            // every edit is checked before anything is changed, so a patch is applied completely or not at all
            auto editedPresetVT { loadedPreset.presetVT.createCopy () };
            std::vector<std::pair<ParameterTarget, juce::var>> appliedValues;
            for (const auto& edit : edits)
            {
                const auto resolvedPath { PresetPath::resolve (edit.path) };
                if (resolvedPath.errorCode != ErrorCode::none)
                    return CommandResult::failure (commandName, resolvedPath.errorCode, resolvedPath.errorMessage, VarObject ().set ("path", edit.path));

                for (const auto& target : resolvedPath.targets)
                {
                    if (target.parameterInfo->isExtended)
                    {
                        if (const auto extendedSettings { ExtendedSettings::fromPreset (editedPresetVT) }; ! extendedSettings.canEdit ())
                            return CommandResult::failure (commandName, ErrorCode::refused, presetFile.getFileName () + "'s extended firmware settings are in format " +
                                                           juce::String (extendedSettings.getFormat ()) + ", which is newer than A8Manager knows. they are kept as they are, but can not be edited",
                                                           VarObject ().set ("path", target.getPath ()).set ("format", extendedSettings.getFormat ()));
                        if (! ExtendedParameters::isExtendedFirmware (writeOptions.firmware, presetFile, loadedPreset.presetVT))
                            return CommandResult::failure (commandName, ErrorCode::refused, target.getPath () + " is a setting of the extended firmware (Tallent Edition), which " +
                                                           (writeOptions.firmware == Firmware::stock ? juce::String ("--firmware stock leaves out")
                                                                                                     : "this preset and its card do not use. use --firmware extended to set it anyway"),
                                                           VarObject ().set ("path", target.getPath ()).set ("firmware", ExtendedParameters::getFirmwareName (writeOptions.firmware)));
                    }
                    auto sectionVT { target.getSection (editedPresetVT) };
                    juce::var newValue;
                    if (edit.resetToDefault)
                    {
                        newValue = ParameterSchema::getDefaultValue (*target.parameterInfo);
                    }
                    else
                    {
                        const auto parsedValue { ParameterValues::parse (*target.parameterInfo, edit.value, target.parameterInfo->getValue (sectionVT)) };
                        if (! parsedValue.isOk ())
                        {
                            auto details { parsedValue.errorDetails };
                            if (auto detailsObject { details.getDynamicObject () }; detailsObject != nullptr)
                                detailsObject->setProperty ("path", target.getPath ());
                            return CommandResult::failure (commandName, parsedValue.errorCode, target.getPath () + ": " + parsedValue.errorMessage.fromFirstOccurrenceOf (": ", false, false), details);
                        }
                        newValue = parsedValue.value;
                    }
                    target.parameterInfo->setValue (sectionVT, newValue);
                    appliedValues.emplace_back (target, newValue);
                }
            }

            const auto oldText { presetFile.loadFileAsString () };
            const auto newText { render (presetFile, editedPresetVT) };
            const auto savedPresetVT { reparse (newText) };

            juce::StringArray warnings;
            for (const auto& [target, requestedValue] : appliedValues)
            {
                const auto savedValue { target.parameterInfo->getValue (target.getSection (savedPresetVT)) };
                if (ParameterValues::areEqual (*target.parameterInfo, requestedValue, savedValue))
                    continue;
                if (target.parameterInfo->isExtended && target.zoneIndex >= 0)
                {
                    // a zone's EQ and filter settings are only kept when the zone has its own
                    const auto& zone { ExtendedSettings::fromPreset (savedPresetVT).channels [static_cast<size_t> (target.channelIndex)].zones [static_cast<size_t> (target.zoneIndex)] };
                    const auto isEq { target.parameterInfo->name.startsWith ("Eq") };
                    if ((isEq && ! zone.eq.own) || (target.parameterInfo->name.startsWith ("Filter") && ! zone.filter.own))
                    {
                        warnings.addIfNotAlreadyThere ("channel " + juce::String (target.channelIndex + 1) + " zone " + juce::String (target.zoneIndex + 1) + " has no " +
                                                       (isEq ? "EQ" : "filter") + " of its own, so its " + (isEq ? "Eq" : "Filter") + " settings are not saved. set " +
                                                       (isEq ? "EqOwn" : "FilterOwn") + " On too");
                        continue;
                    }
                }
                if (target.channelIndex >= 0 && ! target.parameterInfo->isExtended && ! PresetFiles::isChannelWritten (PresetProperties (editedPresetVT, PresetProperties::WrapperType::client,
                                                                                                    PresetProperties::EnableCallbacks::no).getChannelVT (target.channelIndex)))
                    warnings.addIfNotAlreadyThere ("channel " + juce::String (target.channelIndex + 1) + " has no sample and only default settings, so it is not saved in the preset file");
                else
                    warnings.add (target.getPath () + ": " + ParameterSchema::formatValue (*target.parameterInfo, requestedValue) + " is saved as " +
                                  ParameterSchema::formatValue (*target.parameterInfo, savedValue));
            }
            for (const auto& [target, requestedValue] : appliedValues)
                if (target.parameterInfo->name == "Sample" && requestedValue.toString ().isNotEmpty () &&
                    ! presetFile.getParentDirectory ().getChildFile (requestedValue.toString ()).existsAsFile ())
                    warnings.addIfNotAlreadyThere ("sample '" + requestedValue.toString () + "' is not in the preset's folder");

            const auto fieldChanges { diffPresets (loadedPreset.presetVT, savedPresetVT) };

            // anything that changes which was not asked for is lost data (ie. something the writer can not save)
            juce::StringArray editedPaths;
            for (const auto& [target, requestedValue] : appliedValues)
            {
                editedPaths.add (target.getPath ());
                // the stock settings the module changes with an extended one (ie. PingPong sets LoopMode) are meant to change
                for (const auto& stockName : target.parameterInfo->changesStockParameters)
                    editedPaths.add (target.getPath ().upToLastOccurrenceOf (".", true, false) + stockName);
            }
            // turning off a zone's own EQ or filter (extended firmware) is meant to drop the zone's EQ or filter settings
            auto isDroppedWithOwnSetting = [&editedPaths] (const juce::String& path)
            {
                const auto name { path.fromLastOccurrenceOf (".", false, false) };
                const auto zonePath { path.upToLastOccurrenceOf (".", true, false) };
                if (! path.contains (".zone.") || name.endsWith ("Own"))
                    return false;
                return (name.startsWith ("Eq") && editedPaths.contains (zonePath + "EqOwn")) || (name.startsWith ("Filter") && editedPaths.contains (zonePath + "FilterOwn"));
            };
            juce::Array<juce::var> unintendedChanges;
            for (const auto& fieldChange : fieldChanges)
                if (! editedPaths.contains (fieldChange.path) && ! isDroppedWithOwnSetting (fieldChange.path))
                    unintendedChanges.add (VarObject ().set ("path", fieldChange.path).set ("old", fieldChange.oldValue).set ("new", fieldChange.newValue));
            if (! unintendedChanges.isEmpty () && ! writeOptions.allowDataLoss)
            {
                juce::StringArray lostPaths;
                for (const auto& unintendedChange : unintendedChanges)
                    lostPaths.add (unintendedChange ["path"].toString ());
                return CommandResult::failure (commandName, ErrorCode::refused, "saving " + presetFile.getFileName () + " would also change values that were not edited: " +
                                               lostPaths.joinIntoString (", ") + ". use --allow-data-loss to save anyway",
                                               VarObject ().set ("file", presetFile.getFullPathName ()).set ("unintendedChanges", unintendedChanges));
            }
            auto result { CommandResult::success (commandName, VarObject ().set ("file", presetFile.getFullPathName ()).set ("changed", ! fieldChanges.empty ())) };
            result.warnings = warnings;
            if (fieldChanges.empty ())
                return result; // nothing to save, so the file is left exactly as it is

            FileChange fileChange;
            fileChange.file = presetFile.getFullPathName ();
            fileChange.action = "modified";
            fileChange.fields = fieldChanges;
            fileChange.textDiff = makeTextDiff (oldText, newText);
            result.changes.push_back (fileChange);

            if (! writeOptions.dryRun)
            {
                Assimil8orPreset assimil8orPreset;
                assimil8orPreset.write (presetFile, editedPresetVT.createCopy ());
                if (presetFile.loadFileAsString () != newText)
                    return CommandResult::failure (commandName, ErrorCode::ioFailure, "could not write " + presetFile.getFullPathName (),
                                                   VarObject ().set ("file", presetFile.getFullPathName ()));
            }
            return result;
        }

        CommandResult saveEditedPreset (const juce::String& commandName, juce::File presetFile, juce::ValueTree originalPresetVT, juce::ValueTree editedPresetVT,
                                        const WriteOptions& writeOptions, std::vector<FileChange> extraChanges)
        {
            const auto oldText { presetFile.existsAsFile () ? presetFile.loadFileAsString () : juce::String () };
            const auto newText { render (presetFile, editedPresetVT) };
            const auto savedPresetVT { reparse (newText) };
            // computed values (ie. minimum voltages spread over zones) are rounded a little when written, which is not a loss
            if (const auto lostChanges { diffPresets (editedPresetVT, savedPresetVT, kRoundingTolerance) }; ! lostChanges.empty () && ! writeOptions.allowDataLoss)
            {
                juce::Array<juce::var> lostList;
                juce::StringArray lostPaths;
                for (const auto& fieldChange : lostChanges)
                {
                    lostPaths.add (fieldChange.path);
                    lostList.add (VarObject ().set ("path", fieldChange.path).set ("edited", fieldChange.oldValue).set ("saved", fieldChange.newValue));
                }
                return CommandResult::failure (commandName, ErrorCode::refused, "the edited preset can not be saved exactly. these values would change: " + lostPaths.joinIntoString (", ") +
                                               ". use --allow-data-loss to save anyway", VarObject ().set ("file", presetFile.getFullPathName ()).set ("unsavedChanges", lostList));
            }

            const auto fieldChanges { diffPresets (originalPresetVT, savedPresetVT) };
            auto result { CommandResult::success (commandName, VarObject ().set ("file", presetFile.getFullPathName ()).set ("changed", ! fieldChanges.empty ())) };
            result.changes = extraChanges;
            if (fieldChanges.empty ())
                return result;

            FileChange fileChange;
            fileChange.file = presetFile.getFullPathName ();
            fileChange.action = "modified";
            fileChange.fields = fieldChanges;
            fileChange.textDiff = makeTextDiff (oldText, newText);
            result.changes.push_back (fileChange);
            if (! writeOptions.dryRun)
            {
                Assimil8orPreset assimil8orPreset;
                assimil8orPreset.write (presetFile, editedPresetVT.createCopy ());
                if (presetFile.loadFileAsString () != newText)
                    return CommandResult::failure (commandName, ErrorCode::ioFailure, "could not write " + presetFile.getFullPathName (), VarObject ().set ("file", presetFile.getFullPathName ()));
            }
            return result;
        }

        WriteResult writePresetFile (juce::File presetFile, juce::ValueTree presetVT, bool overwrite, const WriteOptions& writeOptions)
        {
            const auto dryRun { writeOptions.dryRun };
            WriteResult writeResult;
            auto fail = [&writeResult] (ErrorCode errorCode, const juce::String& message)
            {
                writeResult.errorCode = errorCode;
                writeResult.errorMessage = message;
                return writeResult;
            };

            if (! presetFile.getParentDirectory ().isDirectory ())
                return fail (ErrorCode::notFound, "folder not found: " + presetFile.getParentDirectory ().getFullPathName ());
            const auto fileExists { presetFile.exists () };
            if (fileExists && ! overwrite)
                return fail (ErrorCode::refused, presetFile.getFileName () + " already exists in " + presetFile.getParentDirectory ().getFullPathName () + ". use --overwrite to replace it (the old file is moved to the trash)");
            if (fileExists && presetFile.isDirectory ())
                return fail (ErrorCode::refused, presetFile.getFullPathName () + " is a folder");

            const auto newText { render (presetFile, presetVT) };
            // the preset must read back exactly as it was given, or something would be lost by saving it
            if (const auto lostChanges { diffPresets (presetVT, reparse (newText)) }; ! lostChanges.empty () && ! writeOptions.allowDataLoss)
            {
                juce::StringArray lostPaths;
                for (const auto& fieldChange : lostChanges)
                    lostPaths.add (fieldChange.path);
                return fail (ErrorCode::refused, "the preset can not be saved exactly as it was read. these values would change: " + lostPaths.joinIntoString (", ") +
                             ". use --allow-data-loss to save anyway");
            }

            writeResult.fileChange.file = presetFile.getFullPathName ();
            writeResult.fileChange.action = fileExists ? "replaced" : "created";
            writeResult.fileChange.textDiff = makeTextDiff (fileExists ? presetFile.loadFileAsString () : juce::String (), newText);

            if (! dryRun)
            {
                if (fileExists && ! FileOps::moveToTrash (presetFile))
                    return fail (ErrorCode::ioFailure, "could not move the existing " + presetFile.getFullPathName () + " to the trash, so it was not replaced");
                Assimil8orPreset assimil8orPreset;
                assimil8orPreset.write (presetFile, presetVT.createCopy ());
                if (presetFile.loadFileAsString () != newText)
                    return fail (ErrorCode::ioFailure, "could not write " + presetFile.getFullPathName ());
            }
            return writeResult;
        }
    }
}
