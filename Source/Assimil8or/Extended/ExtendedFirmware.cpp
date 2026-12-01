#include "ExtendedFirmware.h"
#include "../FileTypeHelpers.h"

namespace ExtendedFirmware
{
    namespace
    {
        const auto kLn2 { 0.6931471805599453 };
        const auto kStepsPerOctave { 120 };
        const auto kStepHz1k { 1000 };
        const auto kFrequencyMaxHz { 20000 };
        const auto kCentihertzPerHz { 100 };

        // the firmware computes frequencies with these series (src/eq_math.c), not the C library's exp and log. they are
        // repeated here exactly, so a value rounds to the same step and is written with the same digits
        double exponential (double x)
        {
            double term { 1 };
            double sum { 1 };
            for (auto n { 1 }; n <= 32; ++n)
            {
                term *= x / n;
                sum += term;
            }
            return sum;
        }

        double logarithm (double x)
        {
            uint64_t bits {};
            std::memcpy (&bits, &x, sizeof (bits));
            const auto exponent { static_cast<int> ((bits >> 52) & 2047) - 1023 };
            bits = (bits & 0x000fffffffffffffull) | 0x3ff0000000000000ull;
            double mantissa {};
            std::memcpy (&mantissa, &bits, sizeof (mantissa));
            const auto z { (mantissa - 1) / (mantissa + 1) };
            auto term { z };
            auto sum { z };
            for (auto n { 3 }; n <= 21; n += 2)
            {
                term *= z * z;
                sum += term / n;
            }
            return exponent * kLn2 + 2 * sum;
        }

        double getStepHz (int step)
        {
            step = std::min (step, kFrequencyStepMax);
            const auto hz { kStepHz1k * exponential ((step - kFrequencyStep1kHz) * (kLn2 / kStepsPerOctave)) };
            return hz > kFrequencyMaxHz ? kFrequencyMaxHz : hz;
        }

        int getNearestStep (double hz)
        {
            const auto step { kFrequencyStep1kHz + logarithm (hz * (1.0 / kStepHz1k)) * (kStepsPerOctave / kLn2) };
            return step <= 0 ? 0 : step >= kFrequencyStepMax ? kFrequencyStepMax : static_cast<int> (step + 0.5);
        }
    }

    const GrainRange& getGrainRange (int grainField)
    {
        // src/preset_extras.c, grain_ranges
        static const std::array<GrainRange, kGrainFields> grainRanges {{
            { 0, 1, 0 },          // on
            { 5, 20000, 600 },    // size
            { 25, 800, 400 },     // overlap
            { 0, 2000, 20 },      // spray
            { 0, 1200, 0 },       // detune
            { 0, 100, 0 },        // octave
            { 0, 100, 0 },        // reverse
            { 0, 100, 50 },       // pan
            { 1, 100, 100 },      // shape
            { -400, 400, 100 },   // scan
            { -1000, 1000, 0 },   // slide
            { -100, 100, 0 }      // skew
        }};
        jassert (juce::isPositiveAndBelow (grainField, kGrainFields));
        return grainRanges [static_cast<size_t> (grainField)];
    }

    int getFrequencyStep (int centihertz)
    {
        return centihertz > 0 ? getNearestStep (centihertz * (1.0 / kCentihertzPerHz)) : 0;
    }

    int getStepCentihertz (int step)
    {
        return static_cast<int> (getStepHz (step) * kCentihertzPerHz + 0.5);
    }

    juce::String formatFrequencyStep (int step)
    {
        // every value of every frequency is formatted when presets are compared, so the text of each step is kept
        static const auto stepTexts { []
        {
            std::array<juce::String, kFrequencyStepMax + 1> texts;
            for (auto curStep { 0 }; curStep <= kFrequencyStepMax; ++curStep)
            {
                const auto centihertz { getStepCentihertz (curStep) };
                const auto wholeHz { (centihertz + kCentihertzPerHz / 2) / kCentihertzPerHz };
                if (getFrequencyStep (wholeHz * kCentihertzPerHz) == getFrequencyStep (centihertz))
                    texts [static_cast<size_t> (curStep)] = juce::String (wholeHz);
                else
                    texts [static_cast<size_t> (curStep)] = juce::String (centihertz / kCentihertzPerHz) + "." + juce::String (centihertz % kCentihertzPerHz).paddedLeft ('0', 2);
            }
            return texts;
        } () };
        return stepTexts [static_cast<size_t> (std::clamp (step, 0, kFrequencyStepMax))];
    }

    juce::String getCvSourceName (int cvSource)
    {
        if (cvSource <= kCvSourceOff || cvSource > kCvSourceMax)
            return "Off";
        if (cvSource < 0)
            return "0" + juce::String::charToString (static_cast<juce::juce_wchar> ('A' + cvSource + 3));
        return juce::String (cvSource / 3 + 1) + juce::String::charToString (static_cast<juce::juce_wchar> ('A' + cvSource % 3));
    }

    std::optional<int> getCvSource (juce::String cvSourceName)
    {
        cvSourceName = cvSourceName.trim ().toUpperCase ();
        if (cvSourceName == "OFF")
            return kCvSourceOff;
        if (cvSourceName.length () != 2 || ! juce::CharacterFunctions::isDigit (cvSourceName [0]) || cvSourceName [1] < 'A' || cvSourceName [1] > 'C')
            return {};
        const auto bank { cvSourceName [0] - '0' };
        const auto input { static_cast<int> (cvSourceName [1] - 'A') };
        if (bank == 0)
            return input - 3;
        if (bank > 8)
            return {};
        return (bank - 1) * 3 + input;
    }

    bool isExtensionInstalled (juce::File folder)
    {
        for (auto curFolder { folder }; curFolder.isDirectory (); curFolder = curFolder.getParentDirectory ())
        {
            for (const auto& file : curFolder.findChildFiles (juce::File::findFiles, false, FileTypeHelpers::kFirmwareExtensionFileNamePrefix + "*" + FileTypeHelpers::kFirmwareExtensionFileExtension))
                if (FileTypeHelpers::isFirmwareExtensionFile (file))
                    return true;
            if (curFolder.isRoot ())
                break;
        }
        return false;
    }
}
