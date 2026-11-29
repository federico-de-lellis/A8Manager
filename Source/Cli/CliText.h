#pragma once

#include <JuceHeader.h>
#include <ostream>
#include "Commands/CommandResult.h"

// small helpers shared by the front end files
namespace Cli
{
    inline const juce::String kToolName { "a8cli" };

    inline void writeLine (std::ostream& stream, const juce::String& text)
    {
        stream << text.toStdString () << "\n";
    }

    inline juce::String toJson (const juce::var& value)
    {
        return juce::JSON::toString (value, juce::JSON::FormatOptions {}.withSpacing (juce::JSON::Spacing::multiLine).withMaxDecimalPlaces (6));
    }

    // paths are relative to the current folder
    inline juce::File getFileArgument (const juce::String& path)
    {
        return juce::File::getCurrentWorkingDirectory ().getChildFile (path);
    }

    inline std::optional<int> parseInteger (const juce::String& text)
    {
        const auto trimmed { text.trim () };
        if (trimmed.isEmpty () || ! trimmed.trimCharactersAtStart ("-").containsOnly ("0123456789") || trimmed.length () > 9)
            return {};
        return trimmed.getIntValue ();
    }

    inline CommandResult usageError (const juce::String& commandName, const juce::String& message)
    {
        return CommandResult::failure (commandName, ErrorCode::usage, message);
    }
}
