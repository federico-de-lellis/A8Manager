#include "ParameterValues.h"
#include "Assimil8or/FileTypeHelpers.h"
#include "Assimil8or/Preset/ChannelProperties.h"
#include "Assimil8or/Preset/PresetHelpers.h"
#include "Assimil8or/Preset/ParameterPresetListProperties.h"

namespace Cli
{
    namespace
    {
        const auto kMaxSampleFileNameLength { 47 };

        ParsedValue ok (const juce::var& value)
        {
            ParsedValue parsedValue;
            parsedValue.value = value;
            return parsedValue;
        }

        ParsedValue fail (ErrorCode errorCode, const ParameterInfo& parameterInfo, const juce::String& message, VarObject details = {})
        {
            ParsedValue parsedValue;
            parsedValue.errorCode = errorCode;
            parsedValue.errorMessage = parameterInfo.name + ": " + message;
            details.set ("parameter", parameterInfo.name);
            parsedValue.errorDetails = details;
            return parsedValue;
        }

        juce::String describeInput (const juce::var& input)
        {
            return input.isString () ? "'" + input.toString () + "'" : juce::JSON::toString (input, true);
        }

        // accepts a JSON number, or text such as -12, 0.5, +3
        std::optional<double> getNumber (const juce::var& input)
        {
            if (input.isInt () || input.isInt64 () || input.isDouble ())
                return static_cast<double> (input);
            if (! input.isString ())
                return {};
            const auto text { input.toString ().trim () };
            const auto unsignedText { text.trimCharactersAtStart ("+-") };
            if (text.length () - unsignedText.length () > 1 || unsignedText.isEmpty () || ! unsignedText.containsOnly ("0123456789.") ||
                unsignedText.indexOfChar ('.') != unsignedText.lastIndexOfChar ('.') || unsignedText == ".")
                return {};
            return text.getDoubleValue ();
        }

        bool isUnsetInput (const juce::var& input)
        {
            if (input.isVoid ())
                return true;
            if (! input.isString ())
                return false;
            const auto text { input.toString ().trim () };
            return text.isEmpty () || text.equalsIgnoreCase ("unset") || text.equalsIgnoreCase ("none") || text.equalsIgnoreCase ("null");
        }

        ParsedValue checkRange (const ParameterInfo& parameterInfo, double number, const juce::var& value)
        {
            const auto minimum { ParameterSchema::getMinimum (parameterInfo) };
            const auto maximum { ParameterSchema::getMaximum (parameterInfo) };
            if (! minimum.isVoid () && (number < static_cast<double> (minimum) || number > static_cast<double> (maximum)))
                return fail (ErrorCode::valueOutOfRange, parameterInfo, juce::String (number) + " is out of range " + minimum.toString () + " to " + maximum.toString (),
                             VarObject ().set ("value", number).set ("min", minimum).set ("max", maximum));
            return ok (value);
        }

        std::optional<juce::String> getCvInput (const ParameterInfo& parameterInfo, const juce::String& text)
        {
            auto cvInput { ChannelProperties::getNormalizedCvInput (text.trim ()) };
            cvInput = cvInput.equalsIgnoreCase ("off") ? juce::String ("Off") : cvInput.toUpperCase ();
            if (ParameterSchema::getAllowedCvInputs (parameterInfo).contains (cvInput))
                return cvInput;
            return {};
        }

        ParsedValue failCvInput (const ParameterInfo& parameterInfo, const juce::String& text)
        {
            juce::Array<juce::var> allowed;
            for (const auto& cvInput : ParameterSchema::getAllowedCvInputs (parameterInfo))
                allowed.add (cvInput);
            return fail (ErrorCode::invalidValue, parameterInfo, "'" + text + "' is not a CV input. use Off, or " + allowed [1].toString () + " to 8C",
                         VarObject ().set ("value", text).set ("allowed", allowed));
        }

        ParsedValue parseLabel (const ParameterInfo& parameterInfo, const juce::var& input)
        {
            // a number is the stored value, text can be the number or one of the labels
            if (const auto number { getNumber (input) }; number.has_value ())
            {
                const auto index { static_cast<int> (number.value ()) };
                if (! juce::exactlyEqual (static_cast<double> (index), number.value ()) || ! juce::isPositiveAndBelow (index, parameterInfo.labels.size ()))
                    return fail (ErrorCode::valueOutOfRange, parameterInfo, describeInput (input) + " must be 0 to " + juce::String (parameterInfo.labels.size () - 1),
                                 VarObject ().set ("value", input).set ("min", 0).set ("max", parameterInfo.labels.size () - 1));
                return ok (parameterInfo.type == ParameterType::boolean ? juce::var (index == 1) : juce::var (index));
            }
            if (input.isBool () && parameterInfo.type == ParameterType::boolean)
                return ok (input);

            const auto text { input.toString ().trim () };
            for (auto labelIndex { 0 }; labelIndex < parameterInfo.labels.size (); ++labelIndex)
                if (parameterInfo.labels [labelIndex].equalsIgnoreCase (text))
                    return ok (parameterInfo.type == ParameterType::boolean ? juce::var (labelIndex == 1) : juce::var (labelIndex));
            if (parameterInfo.type == ParameterType::boolean)
            {
                if (text.equalsIgnoreCase ("true") || text.equalsIgnoreCase ("on") || text.equalsIgnoreCase ("yes"))
                    return ok (true);
                if (text.equalsIgnoreCase ("false") || text.equalsIgnoreCase ("off") || text.equalsIgnoreCase ("no"))
                    return ok (false);
            }

            juce::Array<juce::var> allowed;
            for (const auto& label : parameterInfo.labels)
                allowed.add (label);
            return fail (ErrorCode::invalidValue, parameterInfo, describeInput (input) + " is not one of: " + parameterInfo.labels.joinIntoString (", "),
                         VarObject ().set ("value", input).set ("allowed", allowed));
        }
    }

    namespace ParameterValues
    {
        ParsedValue parse (const ParameterInfo& parameterInfo, const juce::var& input, const juce::var& currentValue)
        {
            switch (parameterInfo.type)
            {
                case ParameterType::integer:
                {
                    const auto number { getNumber (input) };
                    if (! number.has_value () || ! juce::exactlyEqual (std::floor (number.value ()), number.value ()))
                        return fail (ErrorCode::invalidValue, parameterInfo, describeInput (input) + " is not a whole number", VarObject ().set ("value", input));
                    return checkRange (parameterInfo, number.value (), static_cast<int> (number.value ()));
                }
                case ParameterType::real:
                {
                    const auto number { getNumber (input) };
                    if (! number.has_value ())
                        return fail (ErrorCode::invalidValue, parameterInfo, describeInput (input) + " is not a number", VarObject ().set ("value", input));
                    return checkRange (parameterInfo, number.value (), number.value ());
                }
                case ParameterType::boolean:
                case ParameterType::enumeration:
                    return parseLabel (parameterInfo, input);
                case ParameterType::choice:
                {
                    for (const auto& label : parameterInfo.labels)
                        if (label.equalsIgnoreCase (input.toString ().trim ()))
                            return ok (label);
                    juce::Array<juce::var> allowed;
                    for (const auto& label : parameterInfo.labels)
                        allowed.add (label);
                    return fail (ErrorCode::invalidValue, parameterInfo, describeInput (input) + " is not one of: " + parameterInfo.labels.joinIntoString (", "),
                                 VarObject ().set ("value", input).set ("allowed", allowed));
                }
                case ParameterType::text:
                {
                    if (! input.isString () && ! input.isVoid ())
                        return fail (ErrorCode::invalidValue, parameterInfo, describeInput (input) + " is not text", VarObject ().set ("value", input));
                    const auto text { input.toString () };
                    if (parameterInfo.name == "Name")
                    {
                        if (text.length () > PresetHelpers::kMaxPresetNameLength)
                            return fail (ErrorCode::invalidValue, parameterInfo, "'" + text + "' is longer than " + juce::String (PresetHelpers::kMaxPresetNameLength) + " characters",
                                         VarObject ().set ("value", text).set ("maxLength", PresetHelpers::kMaxPresetNameLength));
                        if (const auto invalidCharacters { text.removeCharacters (PresetHelpers::kValidPresetNameCharacters) }; invalidCharacters.isNotEmpty ())
                            return fail (ErrorCode::invalidValue, parameterInfo, "'" + text + "' contains characters that are not allowed: '" + invalidCharacters + "'",
                                         VarObject ().set ("value", text).set ("invalidCharacters", invalidCharacters));
                    }
                    else if (parameterInfo.name == "Sample" && text.isNotEmpty ())
                    {
                        // samples are file names in the preset's folder
                        if (text.containsAnyOf ("/\\"))
                            return fail (ErrorCode::invalidValue, parameterInfo, "'" + text + "' must be a file name in the preset's folder, not a path", VarObject ().set ("value", text));
                        if (text.length () > kMaxSampleFileNameLength)
                            return fail (ErrorCode::invalidValue, parameterInfo, "'" + text + "' is longer than " + juce::String (kMaxSampleFileNameLength) + " characters",
                                         VarObject ().set ("value", text).set ("maxLength", kMaxSampleFileNameLength));
                        if (const auto invalidCharacters { text.removeCharacters (FileTypeHelpers::kValidFileSystemCharacters) }; invalidCharacters.isNotEmpty ())
                            return fail (ErrorCode::invalidValue, parameterInfo, "'" + text + "' contains characters the Assimil8or does not accept: '" + invalidCharacters + "'",
                                         VarObject ().set ("value", text).set ("invalidCharacters", invalidCharacters));
                    }
                    return ok (text);
                }
                case ParameterType::cvInput:
                {
                    const auto text { input.toString () };
                    if (const auto cvInput { getCvInput (parameterInfo, text) }; cvInput.has_value ())
                        return ok (cvInput.value ());
                    return failCvInput (parameterInfo, text);
                }
                case ParameterType::cvInputAndAmount:
                {
                    // '1A 0.5', '1A' (keeps the amount), 'Off', or { "input": "1A", "amount": 0.5 } with either part optional
                    auto cvInputText { currentValue ["input"].toString () };
                    juce::var amountInput { currentValue ["amount"] };
                    if (input.isObject ())
                    {
                        if (input.hasProperty ("input"))
                            cvInputText = input ["input"].toString ();
                        if (input.hasProperty ("amount"))
                            amountInput = input ["amount"];
                    }
                    else
                    {
                        const auto text { input.toString ().trim () };
                        cvInputText = text.upToFirstOccurrenceOf (" ", false, false);
                        if (text.containsChar (' '))
                            amountInput = text.fromFirstOccurrenceOf (" ", false, false).trim ();
                        // 'CV A 0.5' is the long form of '0A 0.5'
                        if (cvInputText.equalsIgnoreCase ("CV") && text.length () >= 4)
                        {
                            cvInputText = text.substring (0, 4);
                            amountInput = text.length () > 4 ? juce::var (text.substring (4).trim ()) : currentValue ["amount"];
                        }
                    }
                    const auto cvInput { getCvInput (parameterInfo, cvInputText) };
                    if (! cvInput.has_value ())
                        return failCvInput (parameterInfo, cvInputText);
                    const auto amount { getNumber (amountInput) };
                    if (! amount.has_value ())
                        return fail (ErrorCode::invalidValue, parameterInfo, "the CV amount " + describeInput (amountInput) + " is not a number", VarObject ().set ("value", amountInput));
                    const auto rangeCheck { checkRange (parameterInfo, amount.value (), {}) };
                    if (! rangeCheck.isOk ())
                        return rangeCheck;
                    return ok (VarObject ().set ("input", cvInput.value ()).set ("amount", amount.value ()));
                }
                case ParameterType::sampleOffset:
                {
                    if (isUnsetInput (input))
                        return ok ({});
                    const auto number { getNumber (input) };
                    if (! number.has_value () || number.value () < 0.0 || ! juce::exactlyEqual (std::floor (number.value ()), number.value ()))
                        return fail (ErrorCode::invalidValue, parameterInfo, describeInput (input) + " must be a sample position (a whole number, 0 or more), or 'unset'",
                                     VarObject ().set ("value", input));
                    return ok (static_cast<juce::int64> (number.value ()));
                }
                case ParameterType::loopLength:
                {
                    if (isUnsetInput (input))
                        return ok ({});
                    const auto number { getNumber (input) };
                    const auto minimum { static_cast<double> (ParameterSchema::getParameterPresetSection (ParameterPresetListProperties::MinParameterPresetType, parameterInfo.scope)
                                                                  .getProperty (parameterInfo.propertyId)) };
                    if (! number.has_value () || number.value () < minimum)
                        return fail (ErrorCode::invalidValue, parameterInfo, describeInput (input) + " must be a number of samples, " + juce::String (minimum) + " or more, or 'unset'",
                                     VarObject ().set ("value", input).set ("min", minimum));
                    return ok (number.value ());
                }
            }
            jassertfalse;
            return fail (ErrorCode::internal, parameterInfo, "unknown parameter type");
        }

        bool areEqual (const ParameterInfo& parameterInfo, const juce::var& first, const juce::var& second)
        {
            if (parameterInfo.type == ParameterType::cvInputAndAmount)
                return first ["input"] == second ["input"] && juce::exactlyEqual (static_cast<double> (first ["amount"]), static_cast<double> (second ["amount"]));
            if (first.isVoid () || second.isVoid ())
                return first.isVoid () == second.isVoid ();
            if (parameterInfo.type == ParameterType::real || parameterInfo.type == ParameterType::loopLength)
                return juce::exactlyEqual (static_cast<double> (first), static_cast<double> (second));
            return first == second;
        }
    }
}
