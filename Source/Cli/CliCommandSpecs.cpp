#include "CliApp.h"
#include "CliText.h"
#include "Commands/ParameterSchema.h"
#include "Commands/ParamsCommands.h"
#include "Commands/PresetCommands.h"
#include "Commands/PresetPath.h"
#include "Commands/BuildCommands.h"
#include "Commands/MidiCommands.h"
#include "Commands/SampleCommands.h"
#include "Commands/SyncCommands.h"
#include "Commands/ValidateCommands.h"
#include "Commands/ZoneCommands.h"

// the commands the command line tool offers: their arguments, how they call the command layer, and how their results
// are printed as text
namespace Cli
{
    namespace
    {
        ////////////////////////////////////////////////////////////////////
        // text output
        ////////////////////////////////////////////////////////////////////
        juce::String formatParameter (ParameterScope scope, const juce::String& name, const juce::var& value)
        {
            if (const auto parameterInfo { ParameterSchema::findParameter (scope, name) }; parameterInfo != nullptr)
                return ParameterSchema::formatValue (*parameterInfo, value);
            return value.toString ();
        }

        juce::String formatPathValue (const juce::String& path, const juce::var& value)
        {
            if (const auto resolvedPath { PresetPath::resolve (path) }; resolvedPath.errorCode == ErrorCode::none && ! resolvedPath.targets.empty ())
                return ParameterSchema::formatValue (*resolvedPath.targets.front ().parameterInfo, value);
            return value.toString ();
        }

        void printParameters (std::ostream& out, ParameterScope scope, const juce::var& parameters, int indent)
        {
            if (auto parameterObject { parameters.getDynamicObject () }; parameterObject != nullptr)
                for (const auto& property : parameterObject->getProperties ())
                    writeLine (out, juce::String::repeatedString ("  ", indent) + property.name.toString () + ": " + formatParameter (scope, property.name.toString (), property.value));
        }

        void printParamsList (const CommandResult& result, const GlobalOptions& globalOptions, std::ostream& out)
        {
            for (const auto& parameter : *result.data ["parameters"].getArray ())
            {
                juce::String line { parameter ["scope"].toString ().paddedRight (' ', 8) + parameter ["name"].toString ().paddedRight (' ', 18) +
                                    parameter ["type"].toString ().paddedRight (' ', 17) };
                line += "default " + formatParameter (ParameterSchema::getScopeFromName (parameter ["scope"].toString ()).value (), parameter ["name"].toString (), parameter ["default"]);
                if (! parameter ["min"].isVoid ())
                    line += ", range " + parameter ["min"].toString () + " to " + parameter ["max"].toString ();
                if (parameter ["labels"].isArray ())
                {
                    juce::StringArray labels;
                    for (auto labelIndex { 0 }; labelIndex < parameter ["labels"].size (); ++labelIndex)
                        labels.add (juce::String (labelIndex) + "=" + parameter ["labels"][labelIndex].toString ());
                    line += ", values " + labels.joinIntoString (" ");
                }
                if (parameter ["choices"].isArray ())
                {
                    juce::StringArray choices;
                    for (const auto& choice : *parameter ["choices"].getArray ())
                        choices.add (choice.toString ());
                    line += ", one of " + choices.joinIntoString ("/");
                }
                writeLine (out, line);
                if (globalOptions.verbose && parameter ["description"].toString ().isNotEmpty ())
                    writeLine (out, "        " + parameter ["description"].toString ());
            }
        }

        void printPresetList (const CommandResult& result, const GlobalOptions&, std::ostream& out)
        {
            const auto& presets { *result.data ["presets"].getArray () };
            if (presets.isEmpty ())
            {
                writeLine (out, "no presets in " + result.data ["folder"].toString ());
                return;
            }
            for (const auto& preset : presets)
            {
                juce::String line { juce::String (static_cast<int> (preset ["number"])).paddedLeft ('0', 3) + "  " + preset ["name"].toString ().paddedRight (' ', 14) +
                                    juce::String (static_cast<int> (preset ["channels"])) + " channels, " +
                                    juce::String (static_cast<int> (preset ["zones"])) + " zones, " +
                                    juce::String (static_cast<int> (preset ["samples"])) + " samples" };
                if (const auto numParseErrors { static_cast<int> (preset ["parseErrors"]) }; numParseErrors > 0)
                    line += ", " + juce::String (numParseErrors) + " parse errors";
                if (const auto numExtraLines { static_cast<int> (preset ["extraLines"]) }; numExtraLines > 0)
                    line += ", " + juce::String (numExtraLines) + " extra lines";
                writeLine (out, line);
            }
        }

        void printPresetShow (const CommandResult& result, const GlobalOptions&, std::ostream& out)
        {
            const auto& data { result.data };
            writeLine (out, juce::File (data ["file"].toString ()).getFileName () + " (preset " + data ["number"].toString () + ")");
            for (const auto& parseError : *data ["parseErrors"].getArray ())
                writeLine (out, "parse error: " + parseError ["description"].toString ());
            printParameters (out, ParameterScope::preset, data ["parameters"], 0);
            for (const auto& channel : *data ["channels"].getArray ())
            {
                writeLine (out, "Channel " + channel ["channel"].toString () + ":");
                printParameters (out, ParameterScope::channel, channel ["parameters"], 1);
                for (const auto& zone : *channel ["zones"].getArray ())
                {
                    writeLine (out, "  Zone " + zone ["zone"].toString () + ":");
                    printParameters (out, ParameterScope::zone, zone ["parameters"], 2);
                }
            }
            if (const auto& extraLines { *data ["otherExtraLines"].getArray () }; ! extraLines.isEmpty ())
            {
                writeLine (out, "Other extra lines (kept as they are):");
                for (const auto& extraLine : extraLines)
                    writeLine (out, "  " + extraLine.toString ());
            }
        }

        // for every command that changes files
        void printChanges (const CommandResult& result, const GlobalOptions& globalOptions, std::ostream& out)
        {
            if (result.changes.empty ())
            {
                writeLine (out, "no changes" + (result.data ["file"].isString () ? ": " + juce::File (result.data ["file"].toString ()).getFileName () : juce::String ()));
                return;
            }
            // what each action is called before and after it happens
            const std::map<juce::String, std::pair<juce::String, juce::String>> actionNames {
                { "created", { "would create", "created" } },
                { "modified", { "would modify", "modified" } },
                { "replaced", { "would replace", "replaced" } },
                { "trashed", { "would move to the trash", "moved to the trash" } },
                { "copied", { "would copy", "copied" } },
                { "converted", { "would convert", "converted" } },
                { "deleted", { "would delete", "deleted" } },
                { "renamed", { "would rename", "renamed" } }
            };
            for (const auto& fileChange : result.changes)
            {
                const auto actionName { actionNames.count (fileChange.action) > 0 ? actionNames.at (fileChange.action) : std::make_pair (fileChange.action, fileChange.action) };
                writeLine (out, (result.dryRun ? actionName.first : actionName.second) + " " + (fileChange.from.isNotEmpty () ? fileChange.from + " -> " : juce::String ()) + fileChange.file);
                for (const auto& fieldChange : fileChange.fields)
                    writeLine (out, "  " + fieldChange.path + ": " + formatPathValue (fieldChange.path, fieldChange.oldValue) + " -> " + formatPathValue (fieldChange.path, fieldChange.newValue));
                if ((result.dryRun || globalOptions.verbose) && fileChange.textDiff.isNotEmpty ())
                    for (const auto& diffLine : juce::StringArray::fromLines (fileChange.textDiff))
                        writeLine (out, "    " + diffLine);
            }
        }

        void printPresetDiff (const CommandResult& result, const GlobalOptions&, std::ostream& out)
        {
            if (static_cast<bool> (result.data ["identical"]))
            {
                writeLine (out, "the presets are the same");
                return;
            }
            writeLine (out, "first:  " + result.data ["first"].toString ());
            writeLine (out, "second: " + result.data ["second"].toString ());
            for (const auto& difference : *result.data ["differences"].getArray ())
            {
                const auto path { difference ["path"].toString () };
                writeLine (out, "  " + path + ": " + formatPathValue (path, difference ["first"]) + " | " + formatPathValue (path, difference ["second"]));
            }
        }

        void printSampleInfo (const CommandResult& result, const GlobalOptions& globalOptions, std::ostream& out)
        {
            for (const auto& sample : *result.data ["samples"].getArray ())
            {
                juce::String line { sample ["name"].toString () };
                if (sample.hasProperty ("format"))
                    line += "  " + sample ["sampleType"].toString () + " " + sample ["bitsPerSample"].toString () + "-bit " +
                            juce::String (static_cast<double> (sample ["sampleRate"]) / 1000.0, 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " kHz " +
                            (static_cast<int> (sample ["channels"]) == 1 ? juce::String ("mono") : static_cast<int> (sample ["channels"]) == 2 ? juce::String ("stereo") : sample ["channels"].toString () + " channels") +
                            ", " + juce::String (static_cast<double> (sample ["seconds"]), 2) + " s";
                line += static_cast<bool> (sample ["assimil8orReady"]) ? "  ready" : "  NOT READY";
                writeLine (out, line);
                for (const auto& problem : *sample ["problems"].getArray ())
                    writeLine (out, "    " + problem.toString ());
                if (globalOptions.verbose)
                    writeLine (out, "    " + sample ["file"].toString ());
            }
        }

        void printUnusedSamples (const CommandResult& result, const GlobalOptions& globalOptions, std::ostream& out)
        {
            if (! result.changes.empty ())
            {
                printChanges (result, globalOptions, out);
                return;
            }
            const auto& unusedList { *result.data ["unused"].getArray () };
            if (unusedList.isEmpty ())
                writeLine (out, "every sample is used by a preset");
            for (const auto& file : unusedList)
                writeLine (out, juce::File (file.toString ()).getFileName ());
        }

        void printMidiShow (const CommandResult& result, const GlobalOptions&, std::ostream& out)
        {
            for (const auto& setup : *result.data ["setups"].getArray ())
            {
                writeLine (out, "MIDI setup " + setup ["setup"].toString () + (static_cast<bool> (setup ["exists"]) ? juce::String () : juce::String (" (no file, default values)")));
                if (auto labels { setup ["labels"].getDynamicObject () }; labels != nullptr)
                    for (const auto& property : labels->getProperties ())
                        writeLine (out, "  " + property.name.toString () + ": " + property.value.toString ());
            }
        }

        void printMidiParams (const CommandResult& result, const GlobalOptions& globalOptions, std::ostream& out)
        {
            for (const auto& parameter : *result.data ["parameters"].getArray ())
            {
                writeLine (out, parameter ["name"].toString ().paddedRight (' ', 18) + "default " + parameter ["default"].toString () + ", range " +
                                parameter ["min"].toString () + " to " + parameter ["max"].toString ());
                if (globalOptions.verbose)
                    if (auto labels { parameter ["labels"].getDynamicObject () }; labels != nullptr)
                        for (const auto& property : labels->getProperties ())
                            writeLine (out, "    " + property.name.toString () + " = " + property.value.toString ());
            }
        }

        void printValidate (const CommandResult& result, const GlobalOptions& globalOptions, std::ostream& out)
        {
            const auto folder { juce::File (result.data ["folder"].toString ()) };
            const auto& summary { result.data ["summary"] };
            if (! result.changes.empty ())
            {
                printChanges (result, globalOptions, out);
                writeLine (out, "");
            }
            for (const auto& entry : *result.data ["results"].getArray ())
            {
                const auto type { entry ["type"].toString () };
                // macOS metadata is summarised below, and information only shown with --verbose
                if (static_cast<bool> (entry ["macosMetadata"]) || (type == "info" && ! globalOptions.verbose))
                    continue;
                const auto file { juce::File (entry ["file"].toString ()) };
                const auto name { entry ["file"].toString ().isEmpty () ? juce::String () : file.getRelativePathFrom (folder) + ": " };
                writeLine (out, type.toUpperCase ().paddedRight (' ', 8) + name + entry ["text"].toString ());
            }
            writeLine (out, juce::String (static_cast<int> (summary ["errors"])) + " errors, " + juce::String (static_cast<int> (summary ["warnings"])) + " warnings in " + folder.getFullPathName ());
            if (const auto numMetadata { static_cast<int> (summary ["macosMetadata"]) }; numMetadata > 0)
                writeLine (out, juce::String (numMetadata) + " macOS metadata files/folders. 'a8cli clean-macos " + folder.getFullPathName () + "' removes them");
        }

        void printSyncPlan (const juce::var& data, std::ostream& out)
        {
            const auto& summary { data ["summary"] };
            writeLine (out, "sync " + data ["source"].toString () + " -> " + data ["destination"].toString ());
            writeLine (out, "  " + summary ["new"].toString () + " new, " + summary ["changed"].toString () + " changed, " + summary ["unchanged"].toString () + " unchanged, " +
                            summary ["extraOnCard"].toString () + " only on the card" + (static_cast<bool> (summary ["deleteExtra"]) ? juce::String (" (to be deleted)") : juce::String (" (kept)")) +
                            ", " + juce::File::descriptionOfSizeInBytes (static_cast<juce::int64> (summary ["bytesToCopy"])) + " to copy");
            for (const auto& [listName, label] : std::vector<std::pair<juce::String, juce::String>> { { "newFiles", "new" }, { "changedFiles", "changed" }, { "extraFiles", "only on card" } })
            {
                const auto& files { *data [juce::Identifier (listName)].getArray () };
                for (auto fileIndex { 0 }; fileIndex < files.size () && fileIndex < 20; ++fileIndex)
                    writeLine (out, "    " + label.paddedRight (' ', 13) + files [fileIndex].toString ());
                if (files.size () > 20)
                    writeLine (out, "    " + label.paddedRight (' ', 13) + "... and " + juce::String (files.size () - 20) + " more");
            }
        }

        void printSync (const CommandResult& result, const GlobalOptions& globalOptions, std::ostream& out)
        {
            printSyncPlan (result.data, out);
            if (result.dryRun)
                return;
            if (result.data ["backup"].isString ())
                writeLine (out, "the card's previous contents were backed up to " + result.data ["backup"].toString ());
            if (globalOptions.verbose)
                printChanges (result, globalOptions, out);
            else
                writeLine (out, juce::String (static_cast<int> (result.changes.size ())) + " change(s) made");
        }

        void printBuild (const CommandResult& result, const GlobalOptions& globalOptions, std::ostream& out)
        {
            if (result.data ["layout"].isArray ())
                for (const auto& entry : *result.data ["layout"].getArray ())
                    writeLine (out, "channel " + entry ["channel"].toString () + " zone " + entry ["zone"].toString () + ": " + entry ["sample"].toString ());
            if (result.data ["zones"].isArray ())
                for (const auto& zone : *result.data ["zones"].getArray ())
                    writeLine (out, "zone " + zone ["zone"].toString () + ": " + zone ["note"].toString ().paddedRight (' ', 4) + " MinVoltage " +
                                    juce::String (static_cast<double> (zone ["minVoltage"]), 3) + ", PitchOffset " + zone ["pitchOffset"].toString () + "  " + zone ["sample"].toString ());
            printChanges (result, globalOptions, out);
        }

        // samples given as files, or as one folder whose audio files are used, sorted by name
        juce::Array<juce::File> getSampleArguments (const juce::StringArray& paths)
        {
            juce::Array<juce::File> samples;
            if (paths.size () == 1 && getFileArgument (paths [0]).isDirectory ())
            {
                AudioManager audioManager;
                for (const auto& entry : juce::RangedDirectoryIterator (getFileArgument (paths [0]), false, "*", juce::File::findFiles))
                    if (! entry.getFile ().getFileName ().startsWithChar ('.') && audioManager.isA8ManagerSupportedAudioFile (entry.getFile ()))
                        samples.add (entry.getFile ());
                std::sort (samples.begin (), samples.end (), [] (const juce::File& first, const juce::File& second) { return first.getFileName ().compareNatural (second.getFileName ()) < 0; });
                return samples;
            }
            for (const auto& path : paths)
                samples.add (getFileArgument (path));
            return samples;
        }

        ////////////////////////////////////////////////////////////////////
        // argument helpers
        ////////////////////////////////////////////////////////////////////
        WriteOptions getWriteOptions (const ParsedArgs& parsedArgs, const GlobalOptions& globalOptions)
        {
            WriteOptions writeOptions;
            writeOptions.dryRun = globalOptions.dryRun;
            writeOptions.allowParseErrors = parsedArgs.hasFlag ("--allow-parse-errors");
            writeOptions.allowDataLoss = parsedArgs.hasFlag ("--allow-data-loss");
            writeOptions.firmware = globalOptions.firmware;
            return writeOptions;
        }

        // reads an optional number option. returns false (and sets the error) if it is there but not a number
        bool getNumberOption (const ParsedArgs& parsedArgs, const juce::String& optionName, const juce::String& commandName, std::optional<int>& number, CommandResult& error)
        {
            if (const auto text { parsedArgs.getOption (optionName) }; text.has_value ())
            {
                number = parseInteger (text.value ());
                if (! number.has_value ())
                {
                    error = usageError (commandName, optionName + " must be a number");
                    return false;
                }
            }
            return true;
        }
    }

    std::vector<CliApp::CommandSpec> CliApp::getCommandSpecs ()
    {
        std::vector<CommandSpec> commandSpecs;
        auto add = [&commandSpecs] (juce::String noun, juce::String verb, juce::String arguments, juce::String summary,
                                    juce::StringArray valueOptions, juce::StringArray flagOptions, int minPositionals, int maxPositionals,
                                    std::function<CommandResult (const ParsedArgs&, const GlobalOptions&)> run,
                                    std::function<void (const CommandResult&, const GlobalOptions&, std::ostream&)> printText)
        {
            commandSpecs.push_back ({ noun, verb, arguments, summary, valueOptions, flagOptions, minPositionals, maxPositionals, run, printText });
        };
        const auto kManyArguments { 1000 };

        add ("params", "list", "[--scope preset|channel|zone] [--name TEXT]",
             "list every parameter with its type, range, default, and allowed values",
             { "--scope", "--name" }, {}, 0, 0,
             [] (const ParsedArgs& parsedArgs, const GlobalOptions&)
             {
                 ParamsCommands::ListArgs listArgs;
                 if (const auto scopeName { parsedArgs.getOption ("--scope") }; scopeName.has_value ())
                 {
                     listArgs.scope = ParameterSchema::getScopeFromName (scopeName.value ());
                     if (! listArgs.scope.has_value ())
                         return usageError ("params.list", "--scope must be preset, channel, or zone");
                 }
                 listArgs.name = parsedArgs.getOption ("--name").value_or ("");
                 return ParamsCommands::list (listArgs);
             }, printParamsList);

        add ("preset", "list", "<folder>", "list the presets in a folder", {}, {}, 1, 1,
             [] (const ParsedArgs& parsedArgs, const GlobalOptions&)
             {
                 return PresetCommands::list ({ getFileArgument (parsedArgs.positionals [0]) });
             }, printPresetList);

        add ("preset", "show", "<preset-file> [--all] [--channel N]",
             "show a preset's settings (only values that differ from the defaults, unless --all)",
             { "--channel" }, { "--all" }, 1, 1,
             [] (const ParsedArgs& parsedArgs, const GlobalOptions& globalOptions)
             {
                 PresetCommands::ShowArgs showArgs;
                 showArgs.presetFile = getFileArgument (parsedArgs.positionals [0]);
                 showArgs.includeDefaults = parsedArgs.hasFlag ("--all");
                 showArgs.firmware = globalOptions.firmware;
                 CommandResult error;
                 if (! getNumberOption (parsedArgs, "--channel", "preset.show", showArgs.channel, error))
                     return error;
                 return PresetCommands::show (showArgs);
             }, printPresetShow);

        add ("preset", "set", "<preset-file> <path> <value> [<path> <value> ...] [--allow-parse-errors] [--allow-data-loss]",
             "set parameters. paths are Name, channel.N.Param, or channel.N.zone.N.Param, and N can be *, 1-4, or 1,3,5",
             {}, { "--allow-parse-errors", "--allow-data-loss" }, 3, kManyArguments,
             [] (const ParsedArgs& parsedArgs, const GlobalOptions& globalOptions)
             {
                 if (parsedArgs.positionals.size () % 2 != 1)
                     return usageError ("preset.set", "every path needs a value");
                 PresetCommands::SetArgs setArgs;
                 setArgs.presetFile = getFileArgument (parsedArgs.positionals [0]);
                 for (auto argIndex { 1 }; argIndex < parsedArgs.positionals.size (); argIndex += 2)
                     setArgs.values.emplace_back (parsedArgs.positionals [argIndex], parsedArgs.positionals [argIndex + 1]);
                 setArgs.writeOptions = getWriteOptions (parsedArgs, globalOptions);
                 return PresetCommands::set (setArgs);
             }, printChanges);

        add ("preset", "reset", "<preset-file> <path> [<path> ...] [--allow-parse-errors] [--allow-data-loss]",
             "set parameters back to their default values",
             {}, { "--allow-parse-errors", "--allow-data-loss" }, 2, kManyArguments,
             [] (const ParsedArgs& parsedArgs, const GlobalOptions& globalOptions)
             {
                 PresetCommands::ResetArgs resetArgs;
                 resetArgs.presetFile = getFileArgument (parsedArgs.positionals [0]);
                 for (auto argIndex { 1 }; argIndex < parsedArgs.positionals.size (); ++argIndex)
                     resetArgs.paths.add (parsedArgs.positionals [argIndex]);
                 resetArgs.writeOptions = getWriteOptions (parsedArgs, globalOptions);
                 return PresetCommands::reset (resetArgs);
             }, printChanges);

        add ("preset", "apply", "<preset-file> --patch <file.json|-> [--allow-parse-errors] [--allow-data-loss]",
             "apply a JSON patch in one write: {\"path\": value, ...} or [{\"path\": ..., \"value\": ...}, {\"path\": ..., \"default\": true}]",
             { "--patch" }, { "--allow-parse-errors", "--allow-data-loss" }, 1, 1,
             [this] (const ParsedArgs& parsedArgs, const GlobalOptions& globalOptions)
             {
                 const juce::String commandName { "preset.apply" };
                 const auto patchSource { parsedArgs.getOption ("--patch") };
                 if (! patchSource.has_value ())
                     return usageError (commandName, "--patch is required");
                 juce::String patchText;
                 if (patchSource.value () == "-")
                 {
                     std::string line;
                     while (std::getline (*input, line))
                         patchText += juce::String (line) + "\n";
                 }
                 else
                 {
                     const auto patchFile { getFileArgument (patchSource.value ()) };
                     if (! patchFile.existsAsFile ())
                         return CommandResult::failure (commandName, ErrorCode::notFound, "patch file not found: " + patchFile.getFullPathName ());
                     patchText = patchFile.loadFileAsString ();
                 }
                 PresetCommands::ApplyArgs applyArgs;
                 if (const auto parseResult { juce::JSON::parse (patchText, applyArgs.patch) }; parseResult.failed ())
                     return CommandResult::failure (commandName, ErrorCode::invalidValue, "the patch is not valid JSON: " + parseResult.getErrorMessage ());
                 applyArgs.presetFile = getFileArgument (parsedArgs.positionals [0]);
                 applyArgs.writeOptions = getWriteOptions (parsedArgs, globalOptions);
                 return PresetCommands::apply (applyArgs);
             }, printChanges);

        add ("preset", "rename", "<preset-file> <name> [--allow-parse-errors] [--allow-data-loss]",
             "set the preset's name (up to 12 characters)",
             {}, { "--allow-parse-errors", "--allow-data-loss" }, 2, 2,
             [] (const ParsedArgs& parsedArgs, const GlobalOptions& globalOptions)
             {
                 return PresetCommands::rename ({ getFileArgument (parsedArgs.positionals [0]), parsedArgs.positionals [1], getWriteOptions (parsedArgs, globalOptions) });
             }, printChanges);

        add ("preset", "create", "<folder> [--number N] [--name NAME] [--from PRESET-FILE] [--overwrite]",
             "create a preset with the default settings, or a copy of --from, in the first free (or given) number",
             { "--number", "--name", "--from" }, { "--overwrite", "--allow-parse-errors", "--allow-data-loss" }, 1, 1,
             [] (const ParsedArgs& parsedArgs, const GlobalOptions& globalOptions)
             {
                 PresetCommands::CreateArgs createArgs;
                 createArgs.folder = getFileArgument (parsedArgs.positionals [0]);
                 CommandResult error;
                 if (! getNumberOption (parsedArgs, "--number", "preset.create", createArgs.number, error))
                     return error;
                 createArgs.name = parsedArgs.getOption ("--name");
                 if (const auto fromPath { parsedArgs.getOption ("--from") }; fromPath.has_value ())
                     createArgs.fromPresetFile = getFileArgument (fromPath.value ());
                 createArgs.overwrite = parsedArgs.hasFlag ("--overwrite");
                 createArgs.writeOptions = getWriteOptions (parsedArgs, globalOptions);
                 return PresetCommands::create (createArgs);
             }, printChanges);

        add ("preset", "copy", "<preset-file> <folder|prstNNN.yml> [--number N] [--with-samples] [--overwrite]",
             "copy a preset. to another folder it keeps its number when free; --with-samples copies the samples it uses",
             { "--number" }, { "--with-samples", "--overwrite", "--allow-parse-errors", "--allow-data-loss" }, 2, 2,
             [] (const ParsedArgs& parsedArgs, const GlobalOptions& globalOptions)
             {
                 PresetCommands::CopyArgs copyArgs;
                 copyArgs.sourceFile = getFileArgument (parsedArgs.positionals [0]);
                 copyArgs.destination = getFileArgument (parsedArgs.positionals [1]);
                 CommandResult error;
                 if (! getNumberOption (parsedArgs, "--number", "preset.copy", copyArgs.number, error))
                     return error;
                 copyArgs.withSamples = parsedArgs.hasFlag ("--with-samples");
                 copyArgs.overwrite = parsedArgs.hasFlag ("--overwrite");
                 copyArgs.writeOptions = getWriteOptions (parsedArgs, globalOptions);
                 return PresetCommands::copy (copyArgs);
             }, printChanges);

        add ("preset", "move", "<preset-file> <number> [--swap]",
             "give a preset a new number in its folder. --swap swaps it with the preset already using that number",
             {}, { "--swap", "--allow-parse-errors", "--allow-data-loss" }, 2, 2,
             [] (const ParsedArgs& parsedArgs, const GlobalOptions& globalOptions)
             {
                 const auto number { parseInteger (parsedArgs.positionals [1]) };
                 if (! number.has_value ())
                     return usageError ("preset.move", "the preset number must be a number");
                 PresetCommands::MoveArgs moveArgs;
                 moveArgs.presetFile = getFileArgument (parsedArgs.positionals [0]);
                 moveArgs.number = number.value ();
                 moveArgs.swap = parsedArgs.hasFlag ("--swap");
                 moveArgs.writeOptions = getWriteOptions (parsedArgs, globalOptions);
                 return PresetCommands::move (moveArgs);
             }, printChanges);

        add ("preset", "delete", "<preset-file>", "move a preset file to the trash", {}, {}, 1, 1,
             [] (const ParsedArgs& parsedArgs, const GlobalOptions& globalOptions)
             {
                 return PresetCommands::deletePreset ({ getFileArgument (parsedArgs.positionals [0]), globalOptions.dryRun });
             }, printChanges);

        add ("preset", "export", "<preset-file> <archive.zip> [--overwrite]", "write a preset and the samples it uses into a zip file, as the editor's export does",
             {}, { "--overwrite", "--allow-parse-errors", "--allow-data-loss" }, 2, 2,
             [] (const ParsedArgs& parsedArgs, const GlobalOptions& globalOptions)
             {
                 return PresetCommands::exportArchive ({ getFileArgument (parsedArgs.positionals [0]), getFileArgument (parsedArgs.positionals [1]),
                                                         parsedArgs.hasFlag ("--overwrite"), getWriteOptions (parsedArgs, globalOptions) });
             }, printChanges);

        add ("preset", "import", "<archive.zip> <folder> [--number N] [--overwrite]",
             "add the preset in a zip file to a folder, with its samples. samples already there must be the same file",
             { "--number" }, { "--overwrite", "--allow-parse-errors", "--allow-data-loss" }, 2, 2,
             [] (const ParsedArgs& parsedArgs, const GlobalOptions& globalOptions)
             {
                 PresetCommands::ImportArgs importArgs;
                 importArgs.archiveFile = getFileArgument (parsedArgs.positionals [0]);
                 importArgs.folder = getFileArgument (parsedArgs.positionals [1]);
                 CommandResult error;
                 if (! getNumberOption (parsedArgs, "--number", "preset.import", importArgs.number, error))
                     return error;
                 importArgs.overwrite = parsedArgs.hasFlag ("--overwrite");
                 importArgs.writeOptions = getWriteOptions (parsedArgs, globalOptions);
                 return PresetCommands::importArchive (importArgs);
             }, printChanges);

        add ("preset", "diff", "<preset-file> <preset-file>", "list the parameters that differ between two presets", {}, {}, 2, 2,
             [] (const ParsedArgs& parsedArgs, const GlobalOptions&)
             {
                 return PresetCommands::diff ({ getFileArgument (parsedArgs.positionals [0]), getFileArgument (parsedArgs.positionals [1]) });
             }, printPresetDiff);

        add ("sample", "info", "<file|folder>", "show the format of a sample, or of every sample in a folder, and whether the Assimil8or can play it", {}, {}, 1, 1,
             [] (const ParsedArgs& parsedArgs, const GlobalOptions&)
             {
                 return SampleCommands::info ({ getFileArgument (parsedArgs.positionals [0]) });
             }, printSampleInfo);

        add ("sample", "assign", "<preset-file> <channel> <zone> <file> [<file> ...] [--replace]",
             "assign samples to zones as the editor does: copied (or converted) into the preset folder, stereo set up, minimum voltages spread",
             {}, { "--replace", "--allow-parse-errors", "--allow-data-loss" }, 4, kManyArguments,
             [] (const ParsedArgs& parsedArgs, const GlobalOptions& globalOptions)
             {
                 const auto channel { parseInteger (parsedArgs.positionals [1]) };
                 const auto zone { parseInteger (parsedArgs.positionals [2]) };
                 if (! channel.has_value () || ! zone.has_value ())
                     return usageError ("sample.assign", "the channel and zone must be numbers");
                 SampleCommands::AssignArgs assignArgs;
                 assignArgs.presetFile = getFileArgument (parsedArgs.positionals [0]);
                 assignArgs.channel = channel.value ();
                 assignArgs.zone = zone.value ();
                 for (auto argIndex { 3 }; argIndex < parsedArgs.positionals.size (); ++argIndex)
                     assignArgs.files.add (getFileArgument (parsedArgs.positionals [argIndex]));
                 assignArgs.replace = parsedArgs.hasFlag ("--replace");
                 assignArgs.writeOptions = getWriteOptions (parsedArgs, globalOptions);
                 return SampleCommands::assign (assignArgs);
             }, printChanges);

        add ("sample", "convert", "<file> [<file> ...] [--out-folder FOLDER] [--replace]",
             "convert to a format the Assimil8or plays. --replace trashes the original and updates the presets in its folder",
             { "--out-folder" }, { "--replace", "--allow-parse-errors", "--allow-data-loss" }, 1, kManyArguments,
             [] (const ParsedArgs& parsedArgs, const GlobalOptions& globalOptions)
             {
                 SampleCommands::ConvertArgs convertArgs;
                 for (const auto& path : parsedArgs.positionals)
                     convertArgs.files.add (getFileArgument (path));
                 if (const auto outputFolder { parsedArgs.getOption ("--out-folder") }; outputFolder.has_value ())
                     convertArgs.outputFolder = getFileArgument (outputFolder.value ());
                 convertArgs.replace = parsedArgs.hasFlag ("--replace");
                 convertArgs.writeOptions = getWriteOptions (parsedArgs, globalOptions);
                 return SampleCommands::convert (convertArgs);
             }, printChanges);

        add ("sample", "split-stereo", "<file> [--overwrite]", "write the sides of a stereo file as <name>-L.wav and <name>-R.wav", {}, { "--overwrite" }, 1, 1,
             [] (const ParsedArgs& parsedArgs, const GlobalOptions& globalOptions)
             {
                 return SampleCommands::splitStereo ({ getFileArgument (parsedArgs.positionals [0]), parsedArgs.hasFlag ("--overwrite"), globalOptions.dryRun });
             }, printChanges);

        add ("sample", "mix-mono", "<file> [--overwrite]", "mix a stereo file to <name>-mono.wav", {}, { "--overwrite" }, 1, 1,
             [] (const ParsedArgs& parsedArgs, const GlobalOptions& globalOptions)
             {
                 return SampleCommands::mixToMono ({ getFileArgument (parsedArgs.positionals [0]), parsedArgs.hasFlag ("--overwrite"), globalOptions.dryRun });
             }, printChanges);

        add ("sample", "import", "<folder> <file> [<file> ...]", "copy (or convert) samples into a folder. existing files are never overwritten", {}, {}, 2, kManyArguments,
             [] (const ParsedArgs& parsedArgs, const GlobalOptions& globalOptions)
             {
                 SampleCommands::ImportArgs importArgs;
                 importArgs.folder = getFileArgument (parsedArgs.positionals [0]);
                 for (auto argIndex { 1 }; argIndex < parsedArgs.positionals.size (); ++argIndex)
                     importArgs.files.add (getFileArgument (parsedArgs.positionals [argIndex]));
                 importArgs.dryRun = globalOptions.dryRun;
                 return SampleCommands::importSamples (importArgs);
             }, printChanges);

        add ("sample", "unused", "<folder> [--trash]", "list the samples no preset in the folder uses. --trash moves them to the trash", {}, { "--trash" }, 1, 1,
             [] (const ParsedArgs& parsedArgs, const GlobalOptions& globalOptions)
             {
                 return SampleCommands::unused ({ getFileArgument (parsedArgs.positionals [0]), parsedArgs.hasFlag ("--trash"), globalOptions.dryRun });
             }, printUnusedSamples);

        add ("midi", "params", "", "list the MIDI setup values, with their ranges (--verbose for the labels)", {}, {}, 0, 0,
             [] (const ParsedArgs&, const GlobalOptions&)
             {
                 return CommandResult::success ("midi.params", VarObject ().set ("parameters", MidiCommands::describeParameters ()));
             }, printMidiParams);

        add ("midi", "show", "<folder> [--setup N]", "show the MIDI setups (midi1.yml to midi9.yml) of a folder", { "--setup" }, {}, 1, 1,
             [] (const ParsedArgs& parsedArgs, const GlobalOptions&)
             {
                 MidiCommands::ShowArgs showArgs;
                 showArgs.folder = getFileArgument (parsedArgs.positionals [0]);
                 CommandResult error;
                 if (! getNumberOption (parsedArgs, "--setup", "midi.show", showArgs.setup, error))
                     return error;
                 return MidiCommands::show (showArgs);
             }, printMidiShow);

        add ("midi", "set", "<folder> <setup> <name> <value> [<name> <value> ...]",
             "set MIDI setup values by name (mode, assign, basicChannel, ...), as a number or a label",
             {}, {}, 4, kManyArguments,
             [] (const ParsedArgs& parsedArgs, const GlobalOptions& globalOptions)
             {
                 const auto setup { parseInteger (parsedArgs.positionals [1]) };
                 if (! setup.has_value ())
                     return usageError ("midi.set", "the setup must be a number from 1 to 9");
                 if (parsedArgs.positionals.size () % 2 != 0)
                     return usageError ("midi.set", "every name needs a value");
                 MidiCommands::SetArgs setArgs;
                 setArgs.folder = getFileArgument (parsedArgs.positionals [0]);
                 setArgs.setup = setup.value ();
                 for (auto argIndex { 2 }; argIndex < parsedArgs.positionals.size (); argIndex += 2)
                     setArgs.values.emplace_back (parsedArgs.positionals [argIndex], parsedArgs.positionals [argIndex + 1]);
                 setArgs.dryRun = globalOptions.dryRun;
                 return MidiCommands::set (setArgs);
             }, printChanges);

        add ("midi", "copy", "<folder> <from-setup> <to-setup> [<to-setup> ...]", "copy one MIDI setup's values to others", {}, {}, 3, kManyArguments,
             [] (const ParsedArgs& parsedArgs, const GlobalOptions& globalOptions)
             {
                 MidiCommands::CopyArgs copyArgs;
                 copyArgs.folder = getFileArgument (parsedArgs.positionals [0]);
                 for (auto argIndex { 1 }; argIndex < parsedArgs.positionals.size (); ++argIndex)
                 {
                     const auto setup { parseInteger (parsedArgs.positionals [argIndex]) };
                     if (! setup.has_value ())
                         return usageError ("midi.copy", "setups must be numbers from 1 to 9");
                     if (argIndex == 1)
                         copyArgs.fromSetup = setup.value ();
                     else
                         copyArgs.toSetups.push_back (setup.value ());
                 }
                 copyArgs.dryRun = globalOptions.dryRun;
                 return MidiCommands::copy (copyArgs);
             }, printChanges);

        add ("sample", "rename", "<file> <new-name>", "rename a sample, and update the presets in its folder that use it", {}, { "--allow-parse-errors", "--allow-data-loss" }, 2, 2,
             [] (const ParsedArgs& parsedArgs, const GlobalOptions& globalOptions)
             {
                 return SampleCommands::rename ({ getFileArgument (parsedArgs.positionals [0]), parsedArgs.positionals [1], getWriteOptions (parsedArgs, globalOptions) });
             }, printChanges);

        add ("validate", "", "<folder> [--fix names,formats] [--locate FOLDER]",
             "check a card or folder as A8Manager's validator does. exits with 5 when there are errors. --fix renames and converts; --locate copies in missing samples",
             { "--fix", "--locate" }, { "--allow-parse-errors", "--allow-data-loss" }, 1, 1,
             [] (const ParsedArgs& parsedArgs, const GlobalOptions& globalOptions)
             {
                 ValidateCommands::ValidateArgs validateArgs;
                 validateArgs.folder = getFileArgument (parsedArgs.positionals [0]);
                 if (const auto fixes { parsedArgs.getOption ("--fix") }; fixes.has_value ())
                 {
                     for (const auto& fix : juce::StringArray::fromTokens (fixes.value (), ",", ""))
                     {
                         if (fix.trim () == "names")
                             validateArgs.fixNames = true;
                         else if (fix.trim () == "formats")
                             validateArgs.fixFormats = true;
                         else if (fix.trim () == "all")
                             validateArgs.fixNames = validateArgs.fixFormats = true;
                         else
                             return usageError ("validate", "--fix takes names, formats, or all");
                     }
                 }
                 if (const auto locateFolder { parsedArgs.getOption ("--locate") }; locateFolder.has_value ())
                     validateArgs.locateFolder = getFileArgument (locateFolder.value ());
                 validateArgs.writeOptions = getWriteOptions (parsedArgs, globalOptions);
                 return ValidateCommands::validate (validateArgs);
             }, printValidate);

        add ("clean-macos", "", "<folder> [--no-index]",
             "delete the files macOS writes to a card (._ files, .DS_Store, .Spotlight-V100, .fseventsd, .Trashes). --no-index also stops Spotlight indexing it",
             {}, { "--no-index" }, 1, 1,
             [] (const ParsedArgs& parsedArgs, const GlobalOptions& globalOptions)
             {
                 return ValidateCommands::cleanMacMetadata ({ getFileArgument (parsedArgs.positionals [0]), parsedArgs.hasFlag ("--no-index"), globalOptions.dryRun });
             }, printChanges);

        add ("sync", "", "<local-folder> <card> [--delete] [--backup-dir DIR] [--no-backup] [--clean-macos] [--no-index] [--yes] [--allow-any-dest]",
             "copy a local folder to the card, after backing the card up. shows what will change and asks first (--yes to skip, required when not interactive)",
             { "--backup-dir" }, { "--delete", "--no-backup", "--clean-macos", "--no-index", "--yes", "--allow-any-dest" }, 2, 2,
             [this] (const ParsedArgs& parsedArgs, const GlobalOptions& globalOptions)
             {
                 SyncCommands::SyncArgs syncArgs;
                 syncArgs.source = getFileArgument (parsedArgs.positionals [0]);
                 syncArgs.destination = getFileArgument (parsedArgs.positionals [1]);
                 if (const auto backupFolder { parsedArgs.getOption ("--backup-dir") }; backupFolder.has_value ())
                     syncArgs.backupFolder = getFileArgument (backupFolder.value ());
                 syncArgs.backup = ! parsedArgs.hasFlag ("--no-backup");
                 syncArgs.deleteExtra = parsedArgs.hasFlag ("--delete");
                 syncArgs.cleanMacMetadata = parsedArgs.hasFlag ("--clean-macos");
                 syncArgs.preventIndexing = parsedArgs.hasFlag ("--no-index");
                 syncArgs.allowAnyDestination = parsedArgs.hasFlag ("--allow-any-dest");
                 syncArgs.dryRun = globalOptions.dryRun;
                 if (globalOptions.dryRun)
                     return SyncCommands::sync (syncArgs);

                 // the summary comes first, and the sync only happens once it is confirmed
                 if (! parsedArgs.hasFlag ("--yes"))
                 {
                     const auto plan { SyncCommands::plan (syncArgs) };
                     if (! plan.isOk ())
                         return plan;
                     const auto isInteractive { input == &std::cin && isStandardInputATerminal () && ! globalOptions.json };
                     if (! isInteractive)
                         return CommandResult::failure ("sync", ErrorCode::refused, "sync changes the card, so it has to be confirmed. run it with --dry-run to see what it would do, then with --yes", plan.data);
                     printSyncPlan (plan.data, std::cerr);
                     std::cerr << "continue? [y/N] ";
                     std::string answer;
                     std::getline (*input, answer);
                     if (! juce::String (answer).trim ().equalsIgnoreCase ("y") && ! juce::String (answer).trim ().equalsIgnoreCase ("yes"))
                         return CommandResult::failure ("sync", ErrorCode::refused, "the sync was not confirmed. nothing was changed");
                 }
                 if (! globalOptions.quiet && ! globalOptions.json)
                     syncArgs.onProgress = [] (juce::String progress) { std::cerr << progress.toStdString () << "\n"; };
                 return SyncCommands::sync (syncArgs);
             }, printSync);

        add ("channel", "copy", "<preset-file> <channel> <to-channel|all> [<to-channel> ...] [--what settings|zones|all|minvoltages]",
             "copy a channel's settings (default), zones, both, or zone minimum voltages to other channels, as the channel Clone menu does",
             { "--what" }, { "--allow-parse-errors", "--allow-data-loss" }, 3, kManyArguments,
             [] (const ParsedArgs& parsedArgs, const GlobalOptions& globalOptions)
             {
                 const juce::String commandName { "channel.copy" };
                 BuildCommands::ChannelCopyArgs copyArgs;
                 copyArgs.presetFile = getFileArgument (parsedArgs.positionals [0]);
                 const auto sourceChannel { parseInteger (parsedArgs.positionals [1]) };
                 if (! sourceChannel.has_value ())
                     return usageError (commandName, "channels must be numbers from 1 to 8");
                 copyArgs.sourceChannel = sourceChannel.value ();
                 for (auto argIndex { 2 }; argIndex < parsedArgs.positionals.size (); ++argIndex)
                 {
                     if (parsedArgs.positionals [argIndex] == "all")
                     {
                         for (auto channel { 1 }; channel <= kNumChannels; ++channel)
                             copyArgs.destinationChannels.push_back (channel);
                         continue;
                     }
                     const auto channel { parseInteger (parsedArgs.positionals [argIndex]) };
                     if (! channel.has_value ())
                         return usageError (commandName, "channels must be numbers from 1 to 8, or all");
                     copyArgs.destinationChannels.push_back (channel.value ());
                 }
                 const auto what { parsedArgs.getOption ("--what").value_or ("settings") };
                 if (what == "settings") copyArgs.what = BuildCommands::CopyWhat::settings;
                 else if (what == "zones") copyArgs.what = BuildCommands::CopyWhat::zones;
                 else if (what == "all") copyArgs.what = BuildCommands::CopyWhat::settingsAndZones;
                 else if (what == "minvoltages") copyArgs.what = BuildCommands::CopyWhat::minVoltages;
                 else return usageError (commandName, "--what takes settings, zones, all, or minvoltages");
                 copyArgs.writeOptions = getWriteOptions (parsedArgs, globalOptions);
                 return BuildCommands::copyChannel (copyArgs);
             }, printChanges);

        add ("kit", "build", "<folder> <sample-folder|file> [<file> ...] [--layout channels|zones] [--first-channel N] [--number N] [--name NAME] [--one-shot]",
             "make a new preset from samples: one per channel (a drum kit, stereo samples use two), or one per zone of a channel",
             { "--layout", "--first-channel", "--number", "--name" }, { "--one-shot" }, 2, kManyArguments,
             [] (const ParsedArgs& parsedArgs, const GlobalOptions& globalOptions)
             {
                 const juce::String commandName { "kit.build" };
                 BuildCommands::KitArgs kitArgs;
                 kitArgs.folder = getFileArgument (parsedArgs.positionals [0]);
                 kitArgs.samples = getSampleArguments (juce::StringArray (parsedArgs.positionals.begin () + 1, parsedArgs.positionals.size () - 1));
                 const auto layout { parsedArgs.getOption ("--layout").value_or ("channels") };
                 if (layout != "channels" && layout != "zones")
                     return usageError (commandName, "--layout takes channels or zones");
                 kitArgs.layout = layout == "zones" ? BuildCommands::KitLayout::zones : BuildCommands::KitLayout::channels;
                 CommandResult error;
                 std::optional<int> firstChannel;
                 if (! getNumberOption (parsedArgs, "--first-channel", commandName, firstChannel, error) || ! getNumberOption (parsedArgs, "--number", commandName, kitArgs.number, error))
                     return error;
                 kitArgs.firstChannel = firstChannel.value_or (1);
                 kitArgs.name = parsedArgs.getOption ("--name");
                 kitArgs.oneShot = parsedArgs.hasFlag ("--one-shot");
                 kitArgs.writeOptions = getWriteOptions (parsedArgs, globalOptions);
                 return BuildCommands::buildKit (kitArgs);
             }, printBuild);

        add ("multisample", "map", "<preset-file> <channel> <sample-folder|file> [<file> ...] [--note-names a8manager|rossum] [--zero-volt-note NOTE] [--zones-cv INPUT]",
             "assign samples to a channel's zones by the note in their names (C3, F#2), with minimum voltages at 1V/octave and pitch offsets to match. --zones-cv also sets PitchCV",
             { "--zero-volt-note", "--zones-cv", "--note-names" }, { "--allow-parse-errors", "--allow-data-loss" }, 3, kManyArguments,
             [] (const ParsedArgs& parsedArgs, const GlobalOptions& globalOptions)
             {
                 BuildCommands::MultisampleArgs multisampleArgs;
                 multisampleArgs.presetFile = getFileArgument (parsedArgs.positionals [0]);
                 const auto channel { parseInteger (parsedArgs.positionals [1]) };
                 if (! channel.has_value ())
                     return usageError ("multisample.map", "the channel must be a number from 1 to 8");
                 multisampleArgs.channel = channel.value ();
                 multisampleArgs.samples = getSampleArguments (juce::StringArray (parsedArgs.positionals.begin () + 2, parsedArgs.positionals.size () - 2));
                 multisampleArgs.zeroVoltNote = parsedArgs.getOption ("--zero-volt-note");
                 const auto noteNames { parsedArgs.getOption ("--note-names").value_or ("a8manager") };
                 if (noteNames != "a8manager" && noteNames != "rossum")
                     return usageError ("multisample.map", "--note-names takes a8manager (middle C is C3) or rossum (middle C is C4)");
                 multisampleArgs.noteNaming = noteNames == "rossum" ? BuildCommands::NoteNaming::rossum : BuildCommands::NoteNaming::a8manager;
                 multisampleArgs.zonesCv = parsedArgs.getOption ("--zones-cv");
                 multisampleArgs.writeOptions = getWriteOptions (parsedArgs, globalOptions);
                 return BuildCommands::mapMultisample (multisampleArgs);
             }, printBuild);

        // the zone tools
        auto addZoneCommand = [&add] (ZoneCommands::Operation operation, juce::String verb, juce::String arguments, juce::String summary, bool takesZone, bool takesCount)
        {
            const auto numArguments { 2 + (takesZone ? 1 : 0) + (takesCount ? 1 : 0) };
            add ("zone", verb, arguments, summary, {}, { "--allow-parse-errors", "--allow-data-loss" }, numArguments, numArguments,
                 [operation, verb, takesZone, takesCount] (const ParsedArgs& parsedArgs, const GlobalOptions& globalOptions)
                 {
                     ZoneCommands::ZoneArgs zoneArgs;
                     zoneArgs.presetFile = getFileArgument (parsedArgs.positionals [0]);
                     zoneArgs.operation = operation;
                     std::vector<std::optional<int>> numbers;
                     for (auto argIndex { 1 }; argIndex < parsedArgs.positionals.size (); ++argIndex)
                         numbers.push_back (parseInteger (parsedArgs.positionals [argIndex]));
                     for (const auto& number : numbers)
                         if (! number.has_value ())
                             return usageError ("zone." + verb, "the channel, zone, and count must be numbers");
                     zoneArgs.channel = numbers [0].value ();
                     if (takesZone)
                         zoneArgs.zone = numbers [1].value ();
                     if (takesCount)
                         zoneArgs.count = numbers [2].value ();
                     zoneArgs.writeOptions = getWriteOptions (parsedArgs, globalOptions);
                     return ZoneCommands::run (zoneArgs);
                 }, printChanges);
        };
        addZoneCommand (ZoneCommands::Operation::remove, "delete", "<preset-file> <channel> <zone>", "delete a zone; the zones after it move up", true, false);
        addZoneCommand (ZoneCommands::Operation::duplicate, "duplicate", "<preset-file> <channel> <zone>", "insert a copy of zone 2-7 before it, between its neighbours' voltages", true, false);
        addZoneCommand (ZoneCommands::Operation::explode, "explode", "<preset-file> <channel> <zone> <count>", "slice a zone's sample into count zones", true, true);
        addZoneCommand (ZoneCommands::Operation::flip, "flip", "<preset-file> <channel> <zone> <count>", "reverse the order of count zones; minimum voltages stay in place", true, true);
        addZoneCommand (ZoneCommands::Operation::clear, "clear", "<preset-file> <channel>", "delete every zone of a channel", false, false);

        add ("zone", "balance", "<preset-file> <channel> <5v|10v|kbd|maj>",
             "spread the minimum voltages of a channel's zones, as the Balance menu does: over 5V or 10V, in semitones (kbd), or a major scale (maj)",
             {}, { "--allow-parse-errors", "--allow-data-loss" }, 3, 3,
             [] (const ParsedArgs& parsedArgs, const GlobalOptions& globalOptions)
             {
                 ZoneCommands::ZoneArgs zoneArgs;
                 zoneArgs.presetFile = getFileArgument (parsedArgs.positionals [0]);
                 zoneArgs.operation = ZoneCommands::Operation::balance;
                 const auto channel { parseInteger (parsedArgs.positionals [1]) };
                 if (! channel.has_value ())
                     return usageError ("zone.balance", "the channel must be a number from 1 to 8");
                 zoneArgs.channel = channel.value ();
                 const std::map<juce::String, EditManager::VoltageBalanceType> balanceTypes { { "5v", EditManager::VoltageBalanceType::distributeAcross5V },
                                                                                             { "10v", EditManager::VoltageBalanceType::distributeAcross10V },
                                                                                             { "kbd", EditManager::VoltageBalanceType::distribute1vPerOct },
                                                                                             { "maj", EditManager::VoltageBalanceType::distribute1vPerOctMajor } };
                 const auto balanceType { balanceTypes.find (parsedArgs.positionals [2].toLowerCase ()) };
                 if (balanceType == balanceTypes.end ())
                     return usageError ("zone.balance", "the balance must be 5v, 10v, kbd, or maj");
                 zoneArgs.balanceType = balanceType->second;
                 zoneArgs.writeOptions = getWriteOptions (parsedArgs, globalOptions);
                 return ZoneCommands::run (zoneArgs);
             }, printChanges);

        return commandSpecs;
    }
}
