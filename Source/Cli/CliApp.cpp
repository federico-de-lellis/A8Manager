#include "CliApp.h"
#include "Commands/ParameterSchema.h"
#include "Commands/ParamsCommands.h"
#include "Commands/PresetCommands.h"

namespace Cli
{
    std::atomic<bool> verboseLogging { false };

    namespace
    {
        const juce::String kToolName { "a8cli" };

        void writeLine (std::ostream& stream, const juce::String& text)
        {
            stream << text.toStdString () << "\n";
        }

        juce::String toJson (const juce::var& value)
        {
            return juce::JSON::toString (value, juce::JSON::FormatOptions {}.withSpacing (juce::JSON::Spacing::multiLine).withMaxDecimalPlaces (6));
        }

        juce::File getFileArgument (const juce::String& path)
        {
            return juce::File::getCurrentWorkingDirectory ().getChildFile (path);
        }

        std::optional<int> parseInteger (const juce::String& text)
        {
            const auto trimmed { text.trim () };
            if (trimmed.isEmpty () || ! trimmed.trimCharactersAtStart ("-").containsOnly ("0123456789"))
                return {};
            return trimmed.getIntValue ();
        }

        CommandResult usageError (const juce::String& commandName, const juce::String& message)
        {
            return CommandResult::failure (commandName, ErrorCode::usage, message);
        }

        juce::String formatParameter (ParameterScope scope, const juce::String& name, const juce::var& value)
        {
            if (const auto parameterInfo { ParameterSchema::findParameter (scope, name) }; parameterInfo != nullptr)
                return ParameterSchema::formatValue (*parameterInfo, value);
            return value.toString ();
        }

        void printParameters (std::ostream& out, ParameterScope scope, const juce::var& parameters, int indent)
        {
            if (auto parameterObject { parameters.getDynamicObject () }; parameterObject != nullptr)
                for (const auto& property : parameterObject->getProperties ())
                    writeLine (out, juce::String::repeatedString ("  ", indent) + property.name.toString () + ": " + formatParameter (scope, property.name.toString (), property.value));
        }

        void printParamsList (const CommandResult& result, std::ostream& out)
        {
            for (const auto& parameter : *result.data ["parameters"].getArray ())
            {
                juce::String line { parameter ["scope"].toString ().paddedRight (' ', 8) + parameter ["name"].toString ().paddedRight (' ', 18) +
                                    parameter ["type"].toString ().paddedRight (' ', 17) };
                const auto parameterInfo { ParameterSchema::findParameter (ParameterSchema::getScopeFromName (parameter ["scope"].toString ()).value (), parameter ["name"].toString ()) };
                line += "default " + ParameterSchema::formatValue (*parameterInfo, parameter ["default"]);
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
            }
        }

        void printPresetList (const CommandResult& result, std::ostream& out)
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
                writeLine (out, line);
            }
        }

        void printPresetShow (const CommandResult& result, std::ostream& out)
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
        }
    }

    std::optional<juce::String> ParsedArgs::getOption (const juce::String& name) const
    {
        if (const auto option { options.find (name) }; option != options.end ())
            return option->second;
        return {};
    }

    std::vector<CliApp::CommandSpec> CliApp::getCommandSpecs ()
    {
        std::vector<CommandSpec> commandSpecs;

        {
            CommandSpec commandSpec;
            commandSpec.noun = "params";
            commandSpec.verb = "list";
            commandSpec.arguments = "[--scope preset|channel|zone] [--name TEXT]";
            commandSpec.summary = "list every parameter with its type, range, default, and allowed values";
            commandSpec.valueOptions = { "--scope", "--name" };
            commandSpec.run = [] (const ParsedArgs& parsedArgs, const GlobalOptions&)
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
            };
            commandSpec.printText = printParamsList;
            commandSpecs.emplace_back (commandSpec);
        }
        {
            CommandSpec commandSpec;
            commandSpec.noun = "preset";
            commandSpec.verb = "list";
            commandSpec.arguments = "<folder>";
            commandSpec.summary = "list the presets in a folder";
            commandSpec.minPositionals = 1;
            commandSpec.maxPositionals = 1;
            commandSpec.run = [] (const ParsedArgs& parsedArgs, const GlobalOptions&)
            {
                return PresetCommands::list ({ getFileArgument (parsedArgs.positionals [0]) });
            };
            commandSpec.printText = printPresetList;
            commandSpecs.emplace_back (commandSpec);
        }
        {
            CommandSpec commandSpec;
            commandSpec.noun = "preset";
            commandSpec.verb = "show";
            commandSpec.arguments = "<preset-file> [--all] [--channel N]";
            commandSpec.summary = "show a preset's settings (only values that differ from the defaults, unless --all)";
            commandSpec.valueOptions = { "--channel" };
            commandSpec.flagOptions = { "--all" };
            commandSpec.minPositionals = 1;
            commandSpec.maxPositionals = 1;
            commandSpec.run = [] (const ParsedArgs& parsedArgs, const GlobalOptions&)
            {
                PresetCommands::ShowArgs showArgs;
                showArgs.presetFile = getFileArgument (parsedArgs.positionals [0]);
                showArgs.includeDefaults = parsedArgs.hasFlag ("--all");
                if (const auto channelText { parsedArgs.getOption ("--channel") }; channelText.has_value ())
                {
                    showArgs.channel = parseInteger (channelText.value ());
                    if (! showArgs.channel.has_value ())
                        return usageError ("preset.show", "--channel must be a number from 1 to 8");
                }
                return PresetCommands::show (showArgs);
            };
            commandSpec.printText = printPresetShow;
            commandSpecs.emplace_back (commandSpec);
        }

        return commandSpecs;
    }

    void CliApp::printUsage (std::ostream& stream)
    {
        writeLine (stream, "usage: " + kToolName + " <command> [arguments] [--json] [--dry-run] [--verbose] [--quiet]");
        writeLine (stream, "");
        writeLine (stream, "commands:");
        for (const auto& commandSpec : getCommandSpecs ())
            writeLine (stream, "  " + (commandSpec.noun + " " + commandSpec.verb).trim ().paddedRight (' ', 16) + commandSpec.summary);
        writeLine (stream, "");
        writeLine (stream, "run '" + kToolName + " <command> --help' for a command's arguments");
    }

    void CliApp::printCommandUsage (const CommandSpec& commandSpec, std::ostream& stream)
    {
        writeLine (stream, "usage: " + kToolName + " " + (commandSpec.noun + " " + commandSpec.verb).trim () + " " + commandSpec.arguments);
        writeLine (stream, "");
        writeLine (stream, commandSpec.summary);
    }

    void CliApp::printResult (const CommandResult& result, const CommandSpec* commandSpec, const GlobalOptions& globalOptions, std::ostream& out, std::ostream& err)
    {
        if (globalOptions.json)
        {
            // results go to stdout, errors to stderr, both as JSON
            writeLine (result.isOk () ? out : err, toJson (result.toVar ()));
            return;
        }

        if (! result.isOk ())
        {
            writeLine (err, kToolName + ": error: " + result.errorMessage);
            if (result.errorCode == ErrorCode::usage && commandSpec != nullptr)
                printCommandUsage (*commandSpec, err);
            return;
        }

        if (! globalOptions.quiet)
        {
            if (commandSpec != nullptr && commandSpec->printText != nullptr)
                commandSpec->printText (result, out);
            else
                writeLine (out, toJson (result.data));
        }
        for (const auto& warning : result.warnings)
            writeLine (err, kToolName + ": warning: " + warning);
    }

    int CliApp::run (const juce::StringArray& args, std::ostream& out, std::ostream& err)
    {
        GlobalOptions globalOptions;
        auto wantsHelp { false };
        juce::StringArray commandArgs;
        auto endOfOptions { false };
        for (const auto& arg : args)
        {
            if (! endOfOptions && arg == "--json")
                globalOptions.json = true;
            else if (! endOfOptions && arg == "--dry-run")
                globalOptions.dryRun = true;
            else if (! endOfOptions && arg == "--verbose")
                globalOptions.verbose = true;
            else if (! endOfOptions && arg == "--quiet")
                globalOptions.quiet = true;
            else if (! endOfOptions && (arg == "--help" || arg == "-h"))
                wantsHelp = true;
            else
            {
                if (arg == "--")
                    endOfOptions = true;
                commandArgs.add (arg);
            }
        }
        verboseLogging = globalOptions.verbose;

        if (commandArgs.isEmpty ())
        {
            printUsage (wantsHelp ? out : err);
            return wantsHelp ? 0 : getExitCode (ErrorCode::usage);
        }

        const auto commandSpecs { getCommandSpecs () };
        const CommandSpec* commandSpec { nullptr };
        auto numCommandWords { 0 };
        for (const auto& candidate : commandSpecs)
        {
            if (candidate.noun != commandArgs [0])
                continue;
            if (candidate.verb.isEmpty ())
            {
                commandSpec = &candidate;
                numCommandWords = 1;
                break;
            }
            if (commandArgs.size () > 1 && candidate.verb == commandArgs [1])
            {
                commandSpec = &candidate;
                numCommandWords = 2;
                break;
            }
        }

        if (commandSpec == nullptr)
        {
            const auto commandName { commandArgs.size () > 1 ? commandArgs [0] + " " + commandArgs [1] : commandArgs [0] };
            if (wantsHelp)
            {
                printUsage (out);
                return 0;
            }
            printResult (usageError (commandName, "unknown command '" + commandName + "'. run '" + kToolName + " --help' for the list of commands"), nullptr, globalOptions, out, err);
            return getExitCode (ErrorCode::usage);
        }

        if (wantsHelp)
        {
            printCommandUsage (*commandSpec, out);
            return 0;
        }

        const auto commandName { (commandSpec->noun + "." + commandSpec->verb).trimCharactersAtEnd (".") };
        ParsedArgs parsedArgs;
        endOfOptions = false;
        for (auto argIndex { numCommandWords }; argIndex < commandArgs.size (); ++argIndex)
        {
            const auto arg { commandArgs [argIndex] };
            if (! endOfOptions && arg == "--")
            {
                endOfOptions = true;
                continue;
            }
            if (endOfOptions || ! arg.startsWith ("--"))
            {
                parsedArgs.positionals.add (arg);
                continue;
            }

            const auto optionName { arg.upToFirstOccurrenceOf ("=", false, false) };
            if (commandSpec->valueOptions.contains (optionName))
            {
                if (arg.containsChar ('='))
                {
                    parsedArgs.options [optionName] = arg.fromFirstOccurrenceOf ("=", false, false);
                }
                else if (argIndex + 1 < commandArgs.size ())
                {
                    parsedArgs.options [optionName] = commandArgs [++argIndex];
                }
                else
                {
                    printResult (usageError (commandName, optionName + " needs a value"), commandSpec, globalOptions, out, err);
                    return getExitCode (ErrorCode::usage);
                }
            }
            else if (commandSpec->flagOptions.contains (arg))
            {
                parsedArgs.flags.insert (arg);
            }
            else
            {
                printResult (usageError (commandName, "unknown option '" + arg + "'"), commandSpec, globalOptions, out, err);
                return getExitCode (ErrorCode::usage);
            }
        }

        if (parsedArgs.positionals.size () < commandSpec->minPositionals || parsedArgs.positionals.size () > commandSpec->maxPositionals)
        {
            printResult (usageError (commandName, "wrong number of arguments"), commandSpec, globalOptions, out, err);
            return getExitCode (ErrorCode::usage);
        }

        CommandResult result;
        try
        {
            result = commandSpec->run (parsedArgs, globalOptions);
        }
        catch (const std::exception& exception)
        {
            result = CommandResult::failure (commandName, ErrorCode::internal, juce::String ("internal error: ") + exception.what ());
        }
        result.dryRun = globalOptions.dryRun;
        printResult (result, commandSpec, globalOptions, out, err);
        return getExitCode (result.errorCode);
    }
}
