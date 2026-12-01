#pragma once

#include <JuceHeader.h>
#include <iostream>
#include "Commands/CommandResult.h"
#include "Commands/ParameterSchema.h"

// the command line front end: turns arguments into a call to the command layer, then prints the result as text or JSON.
// output goes through the given streams, so the whole front end can be run from tests
namespace Cli
{
    struct ParsedArgs
    {
        juce::StringArray positionals;
        std::map<juce::String, juce::String> options; // --name value
        std::set<juce::String> flags;                 // --name

        bool hasFlag (const juce::String& name) const { return flags.count (name) > 0; }
        std::optional<juce::String> getOption (const juce::String& name) const;
    };

    struct GlobalOptions
    {
        bool json { false };
        bool dryRun { false };
        bool verbose { false };
        bool quiet { false };
        Firmware firmware { Firmware::automatic };
    };

    class CliApp
    {
    public:
        // returns the process exit code
        // in is read when a command is given '-' as a file (ie. preset apply --patch -)
        int run (const juce::StringArray& args, std::ostream& out, std::ostream& err, std::istream& in = std::cin);

    private:
        struct CommandSpec
        {
            juce::String noun;
            juce::String verb;
            juce::String arguments;              // usage text for the positional arguments and options
            juce::String summary;
            juce::StringArray valueOptions;      // options that take a value
            juce::StringArray flagOptions;       // options that do not
            int minPositionals { 0 };
            int maxPositionals { 0 };
            std::function<CommandResult (const ParsedArgs&, const GlobalOptions&)> run;
            std::function<void (const CommandResult&, const GlobalOptions&, std::ostream&)> printText;
        };

        std::istream* input { &std::cin };

        std::vector<CommandSpec> getCommandSpecs ();
        static bool isStandardInputATerminal ();
        void printUsage (std::ostream& stream);
        void printCommandUsage (const CommandSpec& commandSpec, std::ostream& stream);
        void printResult (const CommandResult& result, const CommandSpec* commandSpec, const GlobalOptions& globalOptions, std::ostream& out, std::ostream& err);
    };

    // set by --verbose, read by the DebugLog implementation used by the command line tool
    extern std::atomic<bool> verboseLogging;
}
