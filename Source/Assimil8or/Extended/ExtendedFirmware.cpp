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

    namespace
    {
        // the offsets in struct mix_settings (ext/mix_fx.h): format, 8 channel compressors and the mix's (8 bytes each), reverb
        // sends, delay sends, the 12 reverb and delay settings, the channels' send routes (2 routes each), the 10 bus routes,
        // and the channels' send points
        const auto kMixCompOffset { 1 };
        const auto kMixReverbSendOffset { 73 };
        const auto kMixDelaySendOffset { 81 };
        const auto kMixBusOffset { 89 };
        const auto kMixSendRouteOffset { 101 };
        const auto kMixBusRouteOffset { 133 };
        const auto kMixSendPointOffset { 153 };
    }

    const MixRange& getMixCompRange (int compField)
    {
        // ext/mix_page.c, comp_fields
        static const std::array<MixRange, kMixCompFields> compRanges {{ { 0, 8 }, { 0, 40 }, { 0, 10 }, { 0, 6 }, { 0, 100 }, { 0, 24 }, { 0, 100 }, { 0, 9 } }};
        jassert (juce::isPositiveAndBelow (compField, kMixCompFields));
        return compRanges [static_cast<size_t> (compField)];
    }

    const MixRange& getMixBusRange (int busField)
    {
        // ext/mix_page.c, reverb_fields and delay_fields
        static const std::array<MixRange, kMixBusFields> busRanges {{ { 0, 9 }, { 2, 100 }, { 0, 100 }, { 0, 100 }, { 0, 100 }, { 0, 100 },
                                                                     { 0, 10 }, { 0, 120 }, { 0, 6 }, { 0, 6 }, { 0, 100 }, { 0, 209 } }};
        jassert (juce::isPositiveAndBelow (busField, kMixBusFields));
        return busRanges [static_cast<size_t> (busField)];
    }

    int getMixCompOffset (int channelIndex, int compField) { return kMixCompOffset + channelIndex * kMixCompFields + compField; }
    int getMixBusOffset (int busField) { return kMixBusOffset + busField; }
    int getMixSendOffset (int channelIndex, bool isDelay) { return (isDelay ? kMixDelaySendOffset : kMixReverbSendOffset) + channelIndex; }
    int getMixSendPointOffset (int channelIndex) { return kMixSendPointOffset + channelIndex; }
    int getMixSendRouteOffset (int channelIndex, bool isDelay) { return kMixSendRouteOffset + channelIndex * 4 + (isDelay ? 2 : 0); }
    int getMixBusRouteOffset (int busRoute) { return kMixBusRouteOffset + busRoute * 2; }

    const std::array<uint8_t, kMixEffectsBytes>& getMixDefaults ()
    {
        // mix_fx_init in ext/mix_fx.c
        static const auto mixDefaults { []
        {
            std::array<uint8_t, kMixEffectsBytes> defaults {};
            auto set = [&defaults] (int offset, int value) { defaults [static_cast<size_t> (offset)] = static_cast<uint8_t> (value & 0xff); };
            set (0, kMixFormat);
            const std::array<int, kMixCompFields> compDefaults { 0, 20, 4, 3, 0, 0, 100, 0 };
            for (auto channelIndex { 0 }; channelIndex <= kChannels; ++channelIndex)
                for (auto field { 0 }; field < kMixCompFields; ++field)
                    set (getMixCompOffset (channelIndex, field), compDefaults [static_cast<size_t> (field)]);
            const std::array<int, kMixBusFields> busDefaults { 1, 25, 20, 80, 40, 50, 5, 45, 3, 2, 80, 0 };
            for (auto field { 0 }; field < kMixBusFields; ++field)
                set (getMixBusOffset (field), busDefaults [static_cast<size_t> (field)]);
            // routes start off, with an amount of 0
            for (auto channelIndex { 0 }; channelIndex < kChannels; ++channelIndex)
                for (const auto isDelay : { false, true })
                    set (getMixSendRouteOffset (channelIndex, isDelay), kCvSourceOff);
            for (auto route { 0 }; route < kMixBusRoutes; ++route)
                set (getMixBusRouteOffset (route), kCvSourceOff);
            return defaults;
        } () };
        return mixDefaults;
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
