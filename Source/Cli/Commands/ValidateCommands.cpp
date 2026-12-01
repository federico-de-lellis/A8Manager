#include "ValidateCommands.h"
#include "DirectoryScan.h"
#include "FileOps.h"
#include "SampleCommands.h"
#include "Assimil8or/FileTypeHelpers.h"
#include "Assimil8or/Audio/AudioManager.h"
#include "Assimil8or/Fixer/FixerEntryProperties.h"
#include "Assimil8or/Fixer/FixerHelpers.h"
#include "Assimil8or/Validator/ValidatorChecks.h"
#include "Assimil8or/Validator/ValidatorResultProperties.h"

namespace Cli
{
    namespace ValidateCommands
    {
        namespace
        {
            const auto kMaxFileNameLength { 47 };
            const auto kMaxFolderNameLength { 31 };

            // the validator's results for folder, starting with the same 'Root Folder' line as the validator window
            juce::Array<juce::ValueTree> runChecks (juce::File folder, AudioManager& audioManager)
            {
                juce::Array<juce::ValueTree> results;
                ValidatorResultProperties rootResult;
                rootResult.update (ValidatorResultProperties::ResultTypeInfo, "Root Folder: " + folder.getFileName (), false);
                results.add (rootResult.getValueTree ());

                ValidatorChecks validatorChecks (&audioManager, nullptr, [] (juce::String) {}, [&results] (juce::ValueTree validatorResultVT)
                {
                    ValidatorResultProperties validatorResultProperties (validatorResultVT, ValidatorResultProperties::WrapperType::client, ValidatorResultProperties::EnableCallbacks::no);
                    if (validatorResultProperties.getType () != ValidatorResultProperties::ResultTypeNone)
                        results.add (validatorResultVT);
                });
                validatorChecks.processFolder (DirectoryScan::buildFolderTree (folder));
                return results;
            }

            struct Fix
            {
                juce::String type;
                juce::File file;
            };

            std::vector<Fix> getFixes (const juce::Array<juce::ValueTree>& results)
            {
                std::vector<Fix> fixes;
                for (auto resultVT : results)
                {
                    ValidatorResultProperties validatorResultProperties (resultVT, ValidatorResultProperties::WrapperType::client, ValidatorResultProperties::EnableCallbacks::no);
                    validatorResultProperties.forEachFixerEntry ([&fixes] (juce::ValueTree fixerEntryVT)
                    {
                        FixerEntryProperties fixerEntryProperties (fixerEntryVT, FixerEntryProperties::WrapperType::client, FixerEntryProperties::EnableCallbacks::no);
                        const Fix fix { fixerEntryProperties.getType (), juce::File (fixerEntryProperties.getFileName ()) };
                        // a file can get the same fix more than once (ie. one convert fix per format problem)
                        if (std::find_if (fixes.begin (), fixes.end (), [&fix] (const Fix& other) { return other.type == fix.type && other.file == fix.file; }) == fixes.end ())
                            fixes.push_back (fix);
                        return true;
                    });
                }
                return fixes;
            }

            juce::var describeResults (const juce::Array<juce::ValueTree>& results, int& numErrors, int& numWarnings)
            {
                juce::Array<juce::var> resultList;
                for (auto resultVT : results)
                {
                    ValidatorResultProperties validatorResultProperties (resultVT, ValidatorResultProperties::WrapperType::client, ValidatorResultProperties::EnableCallbacks::no);
                    const auto type { validatorResultProperties.getType () };
                    numErrors += type == ValidatorResultProperties::ResultTypeError ? 1 : 0;
                    numWarnings += type == ValidatorResultProperties::ResultTypeWarning ? 1 : 0;
                    juce::Array<juce::var> fixList;
                    validatorResultProperties.forEachFixerEntry ([&fixList] (juce::ValueTree fixerEntryVT)
                    {
                        FixerEntryProperties fixerEntryProperties (fixerEntryVT, FixerEntryProperties::WrapperType::client, FixerEntryProperties::EnableCallbacks::no);
                        fixList.add (VarObject ().set ("type", fixerEntryProperties.getType ()).set ("file", fixerEntryProperties.getFileName ()));
                        return true;
                    });
                    VarObject result;
                    result.set ("type", type).set ("text", validatorResultProperties.getText ());
                    if (resultVT.hasProperty ("fullFileName"))
                        result.set ("file", resultVT.getProperty ("fullFileName"));
                    result.set ("macosMetadata", resultVT.hasProperty ("fullFileName") && DirectoryScan::isMacMetadata (juce::File (resultVT.getProperty ("fullFileName").toString ())));
                    result.set ("fixes", fixList);
                    resultList.add (result);
                }
                return resultList;
            }

            juce::File findFileNamed (juce::File folder, const juce::String& name)
            {
                for (const auto& entry : juce::RangedDirectoryIterator (folder, true, "*", juce::File::findFiles))
                    if (entry.getFile ().getFileName ().equalsIgnoreCase (name) && ! entry.getFile ().getFileName ().startsWithChar ('.'))
                        return entry.getFile ();
                return {};
            }

            void addChanges (CommandResult& result, const CommandResult& fixResult)
            {
                for (const auto& fileChange : fixResult.changes)
                    result.changes.push_back (fileChange);
                for (const auto& warning : fixResult.warnings)
                    result.warnings.add (warning);
            }

            // applies the requested fixes. problems with single fixes are reported as warnings, so the others still happen
            void applyFixes (const ValidateArgs& args, const std::vector<Fix>& fixes, AudioManager& audioManager, CommandResult& result)
            {
                const juce::String commandName { "validate" };
                auto reportFailure = [&result] (const juce::String& what, const CommandResult& fixResult)
                {
                    result.warnings.add ("could not " + what + ": " + fixResult.errorMessage);
                };

                // conversions first, since they can change a file's name
                if (args.fixFormats)
                {
                    for (const auto& fix : fixes)
                    {
                        if (fix.type != FixerEntryProperties::FixerTypeConvert || ! fix.file.existsAsFile ())
                            continue;
                        SampleCommands::ConvertArgs convertArgs;
                        convertArgs.files = { fix.file };
                        convertArgs.replace = true;
                        convertArgs.writeOptions = args.writeOptions;
                        if (const auto convertResult { SampleCommands::convert (convertArgs) }; convertResult.isOk ())
                            addChanges (result, convertResult);
                        else
                            reportFailure ("convert " + fix.file.getFileName (), convertResult);
                    }
                }

                if (args.fixNames)
                {
                    // files, then folders, the deepest first, so a rename never moves something still to be renamed
                    std::vector<Fix> renames;
                    for (const auto& fix : fixes)
                        if ((fix.type == FixerEntryProperties::FixerTypeRenameFile || fix.type == FixerEntryProperties::FixerTypeRenameFolder) && fix.file.exists ())
                            renames.push_back (fix);
                    std::stable_sort (renames.begin (), renames.end (), [] (const Fix& first, const Fix& second)
                    {
                        if (first.file.isDirectory () != second.file.isDirectory ())
                            return ! first.file.isDirectory ();
                        return first.file.getFullPathName ().length () > second.file.getFullPathName ().length ();
                    });

                    for (const auto& fix : renames)
                    {
                        const auto& file { fix.file };
                        if (DirectoryScan::isMacMetadata (file))
                            continue;
                        if (file.isDirectory ())
                        {
                            const auto newFolder { FixerHelpers::getAutoRenamedFile (file, kMaxFolderNameLength) };
                            if (! args.writeOptions.dryRun && ! file.moveFileTo (newFolder))
                            {
                                result.warnings.add ("could not rename the folder " + file.getFullPathName ());
                                continue;
                            }
                            FileChange fileChange;
                            fileChange.file = newFolder.getFullPathName ();
                            fileChange.action = "renamed";
                            fileChange.from = file.getFullPathName ();
                            result.changes.push_back (fileChange);
                        }
                        else if (file.getFileExtension ().equalsIgnoreCase (FileTypeHelpers::kYmlFileExtension) && file.getFileNameWithoutExtension ().startsWithIgnoreCase (FileTypeHelpers::kPresetFileNamePrefix))
                        {
                            // a preset file needs its own name, not a shortened one: prst followed by its number
                            const auto lowerCaseFile { file.getSiblingFile (file.getFileName ().toLowerCase ()) };
                            const auto presetNumber { FileTypeHelpers::getPresetNumberFromName (lowerCaseFile) };
                            if (lowerCaseFile.getFileName () != file.getFileName () && presetNumber >= 1 && presetNumber <= FileTypeHelpers::kMaxPresets)
                            {
                                if (! args.writeOptions.dryRun && ! file.moveFileTo (lowerCaseFile))
                                {
                                    result.warnings.add ("could not rename " + file.getFullPathName ());
                                    continue;
                                }
                                FileChange fileChange;
                                fileChange.file = lowerCaseFile.getFullPathName ();
                                fileChange.action = "renamed";
                                fileChange.from = file.getFullPathName ();
                                result.changes.push_back (fileChange);
                            }
                            else
                            {
                                result.warnings.add (file.getFileName () + " was not renamed. preset numbers must be 1 to " + juce::String (FileTypeHelpers::kMaxPresets) +
                                                     ". use 'a8cli preset move' to give it a number");
                            }
                        }
                        else if (audioManager.isA8ManagerSupportedAudioFile (file))
                        {
                            SampleCommands::RenameArgs renameArgs;
                            renameArgs.file = file;
                            renameArgs.newName = FixerHelpers::getAutoRenamedFile (file, kMaxFileNameLength).getFileName ();
                            renameArgs.writeOptions = args.writeOptions;
                            if (const auto renameResult { SampleCommands::rename (renameArgs) }; renameResult.isOk ())
                                addChanges (result, renameResult);
                            else
                                reportFailure ("rename " + file.getFileName (), renameResult);
                        }
                        else
                        {
                            result.warnings.add (file.getFileName () + " was not renamed, since it is not a preset or a sample");
                        }
                    }
                }

                if (args.locateFolder != juce::File ())
                {
                    for (const auto& fix : fixes)
                    {
                        if (fix.type != FixerEntryProperties::FixerTypeFileNotFound || fix.file.exists ())
                            continue;
                        const auto foundFile { findFileNamed (args.locateFolder, fix.file.getFileName ()) };
                        if (foundFile == juce::File ())
                        {
                            result.warnings.add (fix.file.getFileName () + " was not found in " + args.locateFolder.getFullPathName ());
                            continue;
                        }
                        if (! args.writeOptions.dryRun)
                        {
                            if (const auto copyError { FileOps::copyFileData (foundFile, fix.file) }; copyError.isNotEmpty ())
                            {
                                result.warnings.add ("could not copy " + foundFile.getFullPathName () + ": " + copyError);
                                continue;
                            }
                        }
                        FileChange fileChange;
                        fileChange.file = fix.file.getFullPathName ();
                        fileChange.action = "copied";
                        fileChange.from = foundFile.getFullPathName ();
                        result.changes.push_back (fileChange);
                    }
                }
            }
        }

        CommandResult validate (const ValidateArgs& args)
        {
            const juce::String commandName { "validate" };
            if (! args.folder.isDirectory ())
                return CommandResult::failure (commandName, ErrorCode::notFound, "folder not found: " + args.folder.getFullPathName (), VarObject ().set ("folder", args.folder.getFullPathName ()));
            if (args.locateFolder != juce::File () && ! args.locateFolder.isDirectory ())
                return CommandResult::failure (commandName, ErrorCode::notFound, "folder not found: " + args.locateFolder.getFullPathName (), VarObject ().set ("folder", args.locateFolder.getFullPathName ()));

            AudioManager audioManager;
            auto results { runChecks (args.folder, audioManager) };
            auto result { CommandResult::success (commandName, {}) };
            if (args.fixNames || args.fixFormats || args.locateFolder != juce::File ())
            {
                applyFixes (args, getFixes (results), audioManager, result);
                // report what is left after the fixes
                if (! args.writeOptions.dryRun && ! result.changes.empty ())
                    results = runChecks (args.folder, audioManager);
            }

            auto numErrors { 0 };
            auto numWarnings { 0 };
            const auto resultList { describeResults (results, numErrors, numWarnings) };
            juce::Array<juce::var> metadataList;
            for (const auto& file : DirectoryScan::findMacMetadata (args.folder))
                metadataList.add (file.getFullPathName ());
            result.data = VarObject ().set ("folder", args.folder.getFullPathName ())
                                      .set ("summary", VarObject ().set ("errors", numErrors).set ("warnings", numWarnings).set ("macosMetadata", metadataList.size ()))
                                      .set ("results", resultList)
                                      .set ("macosMetadata", metadataList);
            if (numErrors > 0)
                result.outcome = ErrorCode::validationFailed;
            return result;
        }

        CommandResult cleanMacMetadata (const CleanArgs& args)
        {
            const juce::String commandName { "clean-macos" };
            if (! args.folder.isDirectory ())
                return CommandResult::failure (commandName, ErrorCode::notFound, "folder not found: " + args.folder.getFullPathName (), VarObject ().set ("folder", args.folder.getFullPathName ()));

            auto result { CommandResult::success (commandName, VarObject ().set ("folder", args.folder.getFullPathName ())) };
            // these are written by macOS for its own use, so they are deleted, not moved to the trash (which on a card would add a .Trashes folder)
            for (const auto& file : DirectoryScan::findMacMetadata (args.folder))
            {
                if (! args.dryRun && ! (file.isDirectory () ? file.deleteRecursively () : file.deleteFile ()))
                {
                    result.warnings.add ("could not delete " + file.getFullPathName () + ". macOS may be using it; eject and reinsert the card, then try again");
                    continue;
                }
                FileChange fileChange;
                fileChange.file = file.getFullPathName ();
                fileChange.action = "deleted";
                result.changes.push_back (fileChange);
            }
            if (args.preventIndexing)
            {
                if (const auto neverIndexFile { args.folder.getChildFile (".metadata_never_index") }; ! neverIndexFile.exists ())
                {
                    if (! args.dryRun && ! neverIndexFile.create ().wasOk ())
                        return CommandResult::failure (commandName, ErrorCode::ioFailure, "could not create " + neverIndexFile.getFullPathName ());
                    if (! args.dryRun)
                        FileOps::removeAppleDoubleFile (neverIndexFile);
                    FileChange fileChange;
                    fileChange.file = neverIndexFile.getFullPathName ();
                    fileChange.action = "created";
                    result.changes.push_back (fileChange);
                }
            }
            return result;
        }
    }
}
