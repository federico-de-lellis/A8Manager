#include "CommandResult.h"

namespace Cli
{
    juce::String getErrorCodeString (ErrorCode errorCode)
    {
        switch (errorCode)
        {
            case ErrorCode::none: return "NONE";
            case ErrorCode::internal: return "INTERNAL";
            case ErrorCode::usage: return "USAGE";
            case ErrorCode::notFound: return "NOT_FOUND";
            case ErrorCode::invalidValue: return "INVALID_VALUE";
            case ErrorCode::valueOutOfRange: return "VALUE_OUT_OF_RANGE";
            case ErrorCode::unknownParameter: return "UNKNOWN_PARAMETER";
            case ErrorCode::validationFailed: return "VALIDATION_FAILED";
            case ErrorCode::refused: return "REFUSED";
            case ErrorCode::ioFailure: return "IO_FAILURE";
            case ErrorCode::parseErrors: return "PARSE_ERRORS";
        }
        jassertfalse;
        return "INTERNAL";
    }

    int getExitCode (ErrorCode errorCode)
    {
        switch (errorCode)
        {
            case ErrorCode::none: return 0;
            case ErrorCode::internal: return 1;
            case ErrorCode::usage: return 2;
            case ErrorCode::notFound: return 3;
            case ErrorCode::invalidValue:
            case ErrorCode::valueOutOfRange:
            case ErrorCode::unknownParameter: return 4;
            case ErrorCode::validationFailed: return 5;
            case ErrorCode::refused: return 6;
            case ErrorCode::ioFailure: return 7;
            case ErrorCode::parseErrors: return 8;
        }
        jassertfalse;
        return 1;
    }

    VarObject::VarObject () : object (new juce::DynamicObject ())
    {
    }

    VarObject& VarObject::set (const juce::Identifier& name, const juce::var& value)
    {
        object.getDynamicObject ()->setProperty (name, value);
        return *this;
    }

    juce::var CommandResult::toVar () const
    {
        VarObject resultObject;
        resultObject.set ("schemaVersion", kSchemaVersion)
                    .set ("ok", isOk ())
                    .set ("command", command)
                    .set ("dryRun", dryRun);

        if (isOk ())
        {
            if (outcome.has_value ())
                resultObject.set ("outcome", getErrorCodeString (outcome.value ()));
            resultObject.set ("data", data);
            juce::Array<juce::var> warningList;
            for (const auto& warning : warnings)
                warningList.add (warning);
            resultObject.set ("warnings", warningList);

            juce::Array<juce::var> changeList;
            for (const auto& fileChange : changes)
            {
                juce::Array<juce::var> fieldList;
                for (const auto& fieldChange : fileChange.fields)
                    fieldList.add (VarObject ().set ("path", fieldChange.path).set ("old", fieldChange.oldValue).set ("new", fieldChange.newValue));
                VarObject changeObject;
                changeObject.set ("file", fileChange.file).set ("action", fileChange.action);
                if (fileChange.from.isNotEmpty ())
                    changeObject.set ("from", fileChange.from);
                changeObject.set ("fields", fieldList);
                if (fileChange.textDiff.isNotEmpty ())
                    changeObject.set ("textDiff", fileChange.textDiff);
                changeList.add (changeObject);
            }
            resultObject.set ("changes", changeList);
        }
        else
        {
            VarObject errorObject;
            errorObject.set ("code", getErrorCodeString (errorCode)).set ("message", errorMessage);
            if (! errorDetails.isVoid ())
                errorObject.set ("details", errorDetails);
            resultObject.set ("error", errorObject);
        }
        return resultObject;
    }

    CommandResult CommandResult::success (juce::String commandName, juce::var resultData)
    {
        CommandResult result;
        result.command = commandName;
        result.data = resultData;
        return result;
    }

    CommandResult CommandResult::failure (juce::String commandName, ErrorCode code, juce::String message, juce::var details)
    {
        jassert (code != ErrorCode::none);
        CommandResult result;
        result.command = commandName;
        result.errorCode = code;
        result.errorMessage = message;
        result.errorDetails = details;
        return result;
    }
}
