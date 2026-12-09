#include "ExtendedResponse.h"
#include <complex>

namespace ExtendedResponse
{
    namespace
    {
        const auto kSampleRate { 48000.0 };
        const auto kPi { juce::MathConstants<double>::pi };
        // the EQ's coefficients are fixed point, Q4.28 (EQ_UNITY), and its graph is worked out from them
        const auto kEqUnity { 268435456.0 };
        // the most sections an EQ has: the high pass's two, and one for each band. only checked in debug builds
        [[maybe_unused]] const auto kEqSections { 5 };
        const auto kEqQStepsPerOctave { 8 };

        double getStepHz (int step)
        {
            return ExtendedFirmware::getStepCentihertz (step) / 100.0;
        }

        double getDecibels (double powerGain)
        {
            return 10.0 * std::log10 (std::max (powerGain, 1e-12));
        }

        using Section = std::array<double, 5>; // b0, b1, b2, -a1, -a2, each divided by a0

        Section makeSection (double b0, double b1, double b2, double a0, double a1, double a2)
        {
            const std::array<double, 5> row { b0 / a0, b1 / a0, b2 / a0, -a1 / a0, -a2 / a0 };
            Section section;
            for (auto coefficientIndex { 0 }; coefficientIndex < 5; ++coefficientIndex)
                section [static_cast<size_t> (coefficientIndex)] = std::round (row [static_cast<size_t> (coefficientIndex)] * kEqUnity) / kEqUnity;
            return section;
        }

        // eq_coefficients: the high pass (a second and a first order section), then a section for each band with gain
        std::vector<Section> getEqSections (const ExtendedEq& eq)
        {
            std::vector<Section> sections;
            if (eq.hpf > 0)
            {
                const auto w { eq.hpf * (2.0 * kPi / kSampleRate) };
                const auto c { std::cos (w) };
                const auto a { std::sin (w) * 0.5 };
                sections.push_back (makeSection ((1.0 + c) * 0.5, -(1.0 + c), (1.0 + c) * 0.5, 1.0 + a, -2.0 * c, 1.0 - a));
                const auto t { std::tan (w * 0.5) };
                sections.push_back (makeSection (1.0, -1.0, 0.0, 1.0 + t, t - 1.0, 0.0));
            }
            for (auto band { 0 }; band < ExtendedFirmware::kEqBands; ++band)
            {
                const auto bandIndex { static_cast<size_t> (band) };
                if (eq.gain [bandIndex] == 0)
                    continue;
                const auto a { std::pow (10.0, eq.gain [bandIndex] / 400.0) };
                const auto w { getStepHz (eq.frequency [bandIndex]) * (2.0 * kPi / kSampleRate) };
                const auto c { std::cos (w) };
                const auto s { std::sin (w) };
                const auto p { a + 1.0 };
                const auto m { a - 1.0 };
                const auto b { s * std::sqrt (2.0 * a) };
                const auto q { eq.q [bandIndex] };
                if (band == ExtendedFirmware::kEqBandMid || q != 0)
                {
                    // a bell: its own Q, or the Mid band's, which narrows as its gain grows
                    const auto bellQ { q != 0 ? 0.5 * std::pow (2.0, (q - 1) / static_cast<double> (kEqQStepsPerOctave)) : 0.5 * (a >= 1.0 ? a * a : 1.0 / (a * a)) };
                    const auto alpha { s / (2.0 * bellQ) };
                    sections.push_back (makeSection (1.0 + alpha * a, -2.0 * c, 1.0 - alpha * a, 1.0 + alpha / a, -2.0 * c, 1.0 - alpha / a));
                }
                else if (band == 0)
                {
                    sections.push_back (makeSection (a * (p - m * c + b), 2.0 * a * (m - p * c), a * (p - m * c - b), p + m * c + b, -2.0 * (m + p * c), p + m * c - b));
                }
                else
                {
                    sections.push_back (makeSection (a * (p + m * c + b), -2.0 * a * (m + p * c), a * (p + m * c - b), p - m * c + b, 2.0 * (m - p * c), p - m * c - b));
                }
            }
            jassert (sections.size () <= static_cast<size_t> (kEqSections));
            return sections;
        }

        // filter_design: the two state variable sections' cutoffs and dampings, and the taps mixed into each
        enum MixTap { mixInput, mixLowPass, mixBandPass, mixHighPass, mixLowPassOne, kMixTaps };
        struct FilterDesign
        {
            std::array<double, 2> cutoff {};
            std::array<double, 2> damping {};
            std::array<double, kMixTaps> mixOne {};
            std::array<double, kMixTaps> mixTwo {};
        };

        enum FilterType { filterOff, filterLowPass24, filterLowPass12, filterBandPass24, filterBandPass12, filterHighPass24, filterHighPass12, filterNotch24, filterNotch12,
                          filterBandStop, filterDual };

        FilterDesign getFilterDesign (const ExtendedFilter& filter, int cutoffStep)
        {
            const auto kDampingMax { 2.0 };   // resonance 0: critically damped
            const auto kDampingMin { 0.05 };  // resonance 100: Q 20
            const auto kDampingPower { 1.35 };
            const auto kDampingFixed { 2.0 }; // the 24 dB types' second section
            const auto kExtraOctavesPerStep { 0.1104 };
            const auto kDualCentre { 50.4 };

            FilterDesign design;
            const auto r { filter.resonance / static_cast<double> (ExtendedFirmware::kFilterResonanceMax) };
            const auto k { std::max (r < 1.0 ? kDampingMax * std::pow (1.0 - r, kDampingPower) : 0.0, kDampingMin) };
            design.cutoff = { getStepHz (cutoffStep), getStepHz (cutoffStep) };
            design.damping = { k, k };
            switch (filter.type)
            {
                case filterLowPass24: design.mixOne [mixLowPass] = 1.0; design.mixTwo [mixLowPass] = 1.0; design.damping [1] = kDampingFixed; break;
                case filterLowPass12: design.mixOne [mixLowPass] = 1.0; design.mixTwo [mixInput] = 1.0; break;
                case filterBandPass24: design.mixOne [mixBandPass] = 1.45; design.mixTwo [mixLowPass] = 1.45; design.damping [1] = kDampingFixed; break;
                case filterBandPass12: design.mixOne [mixBandPass] = 1.8; design.mixTwo [mixInput] = 1.0; break;
                case filterHighPass24: design.mixOne [mixHighPass] = 1.0; design.mixTwo [mixHighPass] = 1.0; design.damping [1] = kDampingFixed; break;
                case filterHighPass12: design.mixOne [mixHighPass] = 0.95; design.mixTwo [mixInput] = 1.0; break;
                case filterNotch24:
                    design.mixOne [mixLowPass] = design.mixOne [mixHighPass] = 1.0;
                    design.mixTwo [mixLowPass] = design.mixTwo [mixHighPass] = 1.15;
                    design.damping = { k * 0.5, kDampingFixed + 0.85 * k };
                    break;
                case filterNotch12: design.mixOne [mixLowPass] = design.mixOne [mixHighPass] = 0.51; design.mixTwo [mixInput] = 1.0; break;
                case filterBandStop:
                    design.mixOne [mixInput] = 1.0;
                    design.mixTwo [mixLowPassOne] = 0.5;
                    design.mixTwo [mixHighPass] = 0.55;
                    design.damping = { k * 0.5, std::min (k * 1.25, 1.1) };
                    design.cutoff [1] = design.cutoff [0] * std::pow (2.0, filter.extra * kExtraOctavesPerStep);
                    break;
                case filterDual:
                    design.damping = { k * 0.5, std::min (k * 1.25, 1.1) };
                    design.mixOne [mixInput] = 1.0;
                    design.mixTwo [mixLowPassOne] = 0.5;
                    design.mixTwo [mixBandPass] = 0.5 * design.damping [1];
                    design.cutoff [1] = design.cutoff [0] * std::pow (2.0, (filter.extra - kDualCentre) * kExtraOctavesPerStep);
                    break;
                default: break;
            }
            return design;
        }
    }

    double getPosition (double hz)
    {
        return std::log (hz / kMinimumHz) / std::log (kMaximumHz / kMinimumHz);
    }

    double getFrequency (double position)
    {
        return kMinimumHz * std::pow (kMaximumHz / kMinimumHz, position);
    }

    double getEqLevel (const ExtendedEq& eq, double hz)
    {
        // eq_curve: each section's power gain at w, multiplied
        const auto w { hz * (2.0 * kPi / kSampleRate) };
        const std::complex<double> z1 { std::polar (1.0, -w) };
        const auto z2 { z1 * z1 };
        auto powerGain { 1.0 };
        for (const auto& section : getEqSections (eq))
        {
            const auto numerator { section [0] + section [1] * z1 + section [2] * z2 };
            const auto denominator { 1.0 - section [3] * z1 - section [4] * z2 };
            powerGain *= std::norm (numerator) / std::norm (denominator);
        }
        return getDecibels (powerGain);
    }

    double getFilterLevel (const ExtendedFilter& filter, double hz, bool isRightSide)
    {
        if (filter.type == filterOff)
            return 0.0;
        const auto cutoffStep { std::clamp (filter.cutoff + (isRightSide ? filter.right : 0), 0, ExtendedFirmware::kFrequencyStepMax) };
        const auto design { getFilterDesign (filter, cutoffStep) };
        // filter_taps: a section's low, band, and high pass at w, with s = j * t, t the warped frequency over the cutoff
        const auto w { hz * (2.0 * kPi / kSampleRate) };
        std::array<std::complex<double>, 2> sectionOutputs;
        std::complex<double> lowPassOne;
        for (auto sectionIndex { 0 }; sectionIndex < 2; ++sectionIndex)
        {
            const auto section { static_cast<size_t> (sectionIndex) };
            const auto x { std::min (design.cutoff [section], kMaximumHz) * (kPi / kSampleRate) };
            const auto t { std::tan (w * 0.5) / std::tan (x) };
            const std::complex<double> s { 0.0, t };
            const auto denominator { s * s + design.damping [section] * s + 1.0 };
            const auto lowPass { 1.0 / denominator };
            const auto bandPass { s / denominator };
            const auto highPass { s * s / denominator };
            const auto& mix { section == 0 ? design.mixOne : design.mixTwo };
            sectionOutputs [section] = mix [mixInput] + mix [mixLowPass] * lowPass + mix [mixBandPass] * bandPass + mix [mixHighPass] * highPass;
            if (section == 0)
                lowPassOne = lowPass;
        }
        // section 2 after section 1, and section 1's low pass beside it
        const auto output { sectionOutputs [0] * sectionOutputs [1] + design.mixTwo [mixLowPassOne] * lowPassOne };
        return getDecibels (std::norm (output));
    }
}
