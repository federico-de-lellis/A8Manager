#pragma once

#include <JuceHeader.h>
#include "../../../../Assimil8or/Extended/ExtendedResponse.h"

// the response of the EQ or the filter from 20 Hz to 20 kHz, as the module's EQ and Filter pages draw it. the EQ's bands have
// a handle on the curve, and a stereo pair's right side, when its cutoff is its own, has a second curve
class ExtendedResponseGraph : public juce::Component
{
public:
    // dimmed draws the curve in grey: an EQ or filter that is off, or a zone's that follows its channel's
    void showEq (const ExtendedEq& eq, bool dimmed);
    void showFilter (const ExtendedFilter& filter, bool showsRightSide, bool dimmed);

private:
    enum class Shows { nothing, eq, filter };
    Shows shows { Shows::nothing };
    ExtendedEq shownEq;
    ExtendedFilter shownFilter;
    bool showsRightSide { false };
    bool isDimmed { false };

    juce::Rectangle<float> getPlotBounds () const;
    double getTopDecibels () const;
    double getBottomDecibels () const;
    float getY (double decibels, juce::Rectangle<float> plotBounds) const;
    juce::Path makeCurve (std::function<double (double hz)> getLevel, juce::Rectangle<float> plotBounds) const;

    void paint (juce::Graphics& g) override;
};
