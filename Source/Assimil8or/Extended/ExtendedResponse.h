#pragma once

#include <JuceHeader.h>
#include "ExtendedSettings.h"

// the level of the extended firmware's EQ and multimode filter at a frequency, as the module's response graphs work it out
// (src/eq_math.c eq_coefficients, eq_curve, and filter_design; ext/filter_curve.c. MIT license, copyright (c) 2026 Brandon
// Tallent). the graphs are logarithmic from 20 Hz to 20 kHz, at the module's 48 kHz
namespace ExtendedResponse
{
    const auto kMinimumHz { 20.0 };
    const auto kMaximumHz { 20000.0 };
    // the EQ graph's range either side of 0 dB, and the filter graph's top and bottom (src/eq.h, ext/filter_page.c)
    const auto kEqGraphDecibels { 21.0 };
    const auto kFilterGraphTopDecibels { 18.0 };
    const auto kFilterGraphBottomDecibels { -42.0 };

    // a position from 0 (20 Hz) to 1 (20 kHz) on the graphs' scale, and back
    double getPosition (double hz);
    double getFrequency (double position);

    // the EQ's level in dB, with its settings as they are, whether it is on or not (the graph shows an EQ that is off in grey)
    double getEqLevel (const ExtendedEq& eq, double hz);
    // the filter's level in dB, or for a stereo pair's right side, with its cutoff moved by the right side's offset. a filter
    // that is Off is 0 dB
    double getFilterLevel (const ExtendedFilter& filter, double hz, bool isRightSide);
}
