#include "CliApp.h"
#include "CliText.h"
#include "Commands/ExtendedParameters.h"
#include "Commands/FileOps.h"
#include <unistd.h>

namespace Cli
{
    std::atomic<bool> verboseLogging { false };

    std::optional<juce::String> ParsedArgs::getOption (const juce::String& name) const
    {
        if (const auto option { options.find (name) }; option != options.end ())
            return option->second;
        return {};
    }

    bool CliApp::isStandardInputATerminal ()
    {
        return isatty (STDIN_FILENO) != 0;
    }

    void CliApp::printUsage (std::ostream& stream)
    {
        writeLine (stream, "usage: " + kToolName + " <command> [arguments] [--json] [--dry-run] [--verbose] [--quiet] [--firmware auto|stock|extended]");
        writeLine (stream, "");
        writeLine (stream, "commands:");
        // grouped by noun, in the order the nouns first appear
        auto commandSpecs { getCommandSpecs () };
        juce::StringArray nouns;
        for (const auto& commandSpec : commandSpecs)
            nouns.addIfNotAlreadyThere (commandSpec.noun);
        std::stable_sort (commandSpecs.begin (), commandSpecs.end (), [&nouns] (const CommandSpec& first, const CommandSpec& second)
        {
            return nouns.indexOf (first.noun) < nouns.indexOf (second.noun);
        });
        for (const auto& commandSpec : commandSpecs)
            writeLine (stream, "  " + (commandSpec.noun + " " + commandSpec.verb).trim ().paddedRight (' ', 21) + commandSpec.summary);
        writeLine (stream, "");
        writeLine (stream, "global options:");
        writeLine (stream, "  --json      print the result as JSON (errors as JSON on stderr)");
        writeLine (stream, "  --dry-run   show what a command would change, without changing anything");
        writeLine (stream, "  --verbose   more detail, including file diffs and log lines");
        writeLine (stream, "  --quiet     print nothing but warnings and errors");
        writeLine (stream, "  --firmware  auto (the default), stock, or extended: whether presets are for the extended firmware (Tallent Edition).");
        writeLine (stream, "              auto treats a preset as one for it when it has its settings, or its card has the firmware's ext-*.bin");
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
                commandSpec->printText (result, globalOptions, out);
            else
                writeLine (out, toJson (result.data));
        }
        for (const auto& warning : result.warnings)
            writeLine (err, kToolName + ": warning: " + warning);
    }

    int CliApp::run (const juce::StringArray& args, std::ostream& out, std::ostream& err, std::istream& in)
    {
        input = &in;
        GlobalOptions globalOptions;
        auto wantsHelp { false };
        juce::StringArray commandArgs;
        auto endOfOptions { false };
        juce::String globalOptionError;
        for (auto argIndex { 0 }; argIndex < args.size (); ++argIndex)
        {
            const auto& arg { args [argIndex] };
            if (! endOfOptions && (arg == "--firmware" || arg.startsWith ("--firmware=")))
            {
                const auto firmwareName { arg.containsChar ('=') ? arg.fromFirstOccurrenceOf ("=", false, false) : argIndex + 1 < args.size () ? args [++argIndex] : juce::String () };
                if (const auto firmware { ExtendedParameters::getFirmwareFromName (firmwareName) }; firmware.has_value ())
                    globalOptions.firmware = firmware.value ();
                else
                    globalOptionError = "--firmware must be auto, stock, or extended, not '" + firmwareName + "'";
            }
            else if (! endOfOptions && arg == "--json")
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
        if (globalOptionError.isNotEmpty ())
        {
            printResult (usageError (kToolName, globalOptionError), nullptr, globalOptions, out, err);
            return getExitCode (ErrorCode::usage);
        }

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
        // files written to a card should not get ._ files
        FileOps::removeAppleDoubleFiles (result);
        printResult (result, commandSpec, globalOptions, out, err);
        return result.getExitCode ();
    }
}
