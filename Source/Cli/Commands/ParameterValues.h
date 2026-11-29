#pragma once

#include "CommandResult.h"
#include "ParameterSchema.h"

// turns a value given on the command line (text) or in a JSON patch (any JSON value) into the value a parameter
// stores, checking it against the parameter's type, allowed values, and range
namespace Cli
{
    struct ParsedValue
    {
        juce::var value;
        ErrorCode errorCode { ErrorCode::none };
        juce::String errorMessage;
        juce::var errorDetails;

        bool isOk () const { return errorCode == ErrorCode::none; }
    };

    namespace ParameterValues
    {
        // currentValue fills in what the input leaves out, ie. '1A' keeps the current CV amount
        ParsedValue parse (const ParameterInfo& parameterInfo, const juce::var& input, const juce::var& currentValue);
        bool areEqual (const ParameterInfo& parameterInfo, const juce::var& first, const juce::var& second);
    }
}
