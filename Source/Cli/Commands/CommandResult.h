#pragma once

#include <JuceHeader.h>

// the result of running a command. commands never print, parse arguments, or exit. they fill one of these, and the
// front end (the command line tool now, an MCP server later) decides how to present it
namespace Cli
{
    constexpr auto kSchemaVersion { 1 };

    enum class ErrorCode
    {
        none,
        internal,
        usage,
        notFound,
        invalidValue,
        valueOutOfRange,
        unknownParameter,
        validationFailed,
        refused,
        ioFailure,
        parseErrors
    };

    juce::String getErrorCodeString (ErrorCode errorCode);
    int getExitCode (ErrorCode errorCode);

    struct FieldChange
    {
        juce::String path;
        juce::var oldValue;
        juce::var newValue;
    };

    struct FileChange
    {
        juce::String file;
        juce::String action; // created, modified, replaced, trashed, deleted, copied, converted, renamed
        juce::String from;   // for renamed, the old path
        std::vector<FieldChange> fields;
        juce::String textDiff;
    };

    struct CommandResult
    {
        juce::String command;
        bool dryRun { false };
        juce::var data;
        juce::StringArray warnings;
        std::vector<FileChange> changes;
        ErrorCode errorCode { ErrorCode::none };
        // for a command that ran, but found problems (ie. validate found errors). the exit code says so, while the result
        // is still reported as data
        std::optional<ErrorCode> outcome;
        juce::String errorMessage;
        juce::var errorDetails;

        bool isOk () const { return errorCode == ErrorCode::none; }
        int getExitCode () const { return Cli::getExitCode (isOk () && outcome.has_value () ? outcome.value () : errorCode); }
        juce::var toVar () const;

        static CommandResult success (juce::String commandName, juce::var resultData);
        static CommandResult failure (juce::String commandName, ErrorCode code, juce::String message, juce::var details = {});
    };

    // small helper for building juce::var objects with a stable key order
    class VarObject
    {
    public:
        VarObject ();
        VarObject& set (const juce::Identifier& name, const juce::var& value);
        juce::var get () const { return object; }
        operator juce::var () const { return object; }

    private:
        juce::var object;
    };
}
