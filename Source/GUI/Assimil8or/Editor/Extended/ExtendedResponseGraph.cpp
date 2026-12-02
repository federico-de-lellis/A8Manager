#include "ExtendedResponseGraph.h"
#include "../../../Theme/A8ColourIds.h"
#include "../../../Theme/A8Fonts.h"

namespace
{
    const auto kLabelHeight { 12.0f };
    const auto kHandleSize { 6.0f };
    const auto kCurveThickness { 1.5f };
}

void ExtendedResponseGraph::showEq (const ExtendedEq& eq, bool dimmed)
{
    shows = Shows::eq;
    shownEq = eq;
    isDimmed = dimmed;
    repaint ();
}

void ExtendedResponseGraph::showFilter (const ExtendedFilter& filter, bool shouldShowRightSide, bool dimmed)
{
    shows = Shows::filter;
    shownFilter = filter;
    showsRightSide = shouldShowRightSide;
    isDimmed = dimmed;
    repaint ();
}

juce::Rectangle<float> ExtendedResponseGraph::getPlotBounds () const
{
    // the frequencies are labelled under the plot
    return getLocalBounds ().toFloat ().reduced (0.5f).withTrimmedBottom (kLabelHeight);
}

double ExtendedResponseGraph::getTopDecibels () const
{
    return shows == Shows::eq ? ExtendedResponse::kEqGraphDecibels : ExtendedResponse::kFilterGraphTopDecibels;
}

double ExtendedResponseGraph::getBottomDecibels () const
{
    return shows == Shows::eq ? -ExtendedResponse::kEqGraphDecibels : ExtendedResponse::kFilterGraphBottomDecibels;
}

float ExtendedResponseGraph::getY (double decibels, juce::Rectangle<float> plotBounds) const
{
    const auto clampedDecibels { std::clamp (decibels, getBottomDecibels (), getTopDecibels ()) };
    const auto proportion { (getTopDecibels () - clampedDecibels) / (getTopDecibels () - getBottomDecibels ()) };
    return plotBounds.getY () + static_cast<float> (proportion) * plotBounds.getHeight ();
}

juce::Path ExtendedResponseGraph::makeCurve (std::function<double (double hz)> getLevel, juce::Rectangle<float> plotBounds) const
{
    // a point for each pixel across
    juce::Path curve;
    const auto points { std::max (2, static_cast<int> (plotBounds.getWidth ())) };
    for (auto pointIndex { 0 }; pointIndex < points; ++pointIndex)
    {
        const auto position { pointIndex / static_cast<double> (points - 1) };
        const auto x { plotBounds.getX () + static_cast<float> (position) * plotBounds.getWidth () };
        const auto y { getY (getLevel (ExtendedResponse::getFrequency (position)), plotBounds) };
        if (pointIndex == 0)
            curve.startNewSubPath (x, y);
        else
            curve.lineTo (x, y);
    }
    return curve;
}

void ExtendedResponseGraph::paint (juce::Graphics& g)
{
    const auto plotBounds { getPlotBounds () };
    g.setColour (findColour (A8Colours::fieldBackground));
    g.fillRect (plotBounds);
    g.setColour (findColour (A8Colours::outline));
    g.drawRect (plotBounds, 1.0f);
    if (shows == Shows::nothing)
        return;

    // the decades, labelled under the plot, and 0 dB
    g.setFont (A8Type::ruler ());
    for (const auto hz : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
    {
        const auto x { plotBounds.getX () + static_cast<float> (ExtendedResponse::getPosition (hz)) * plotBounds.getWidth () };
        const auto isDecade { hz == 100.0 || hz == 1000.0 || hz == 10000.0 };
        g.setColour (findColour (isDecade ? A8Colours::waveformGrid : A8Colours::outlineDim));
        g.drawVerticalLine (juce::roundToInt (x), plotBounds.getY () + 1.0f, plotBounds.getBottom () - 1.0f);
        g.setColour (findColour (A8Colours::textGhost));
        const auto label { hz >= 1000.0 ? juce::String (static_cast<int> (hz / 1000.0)) + "k" : juce::String (static_cast<int> (hz)) };
        g.drawText (label, juce::Rectangle<float> (x - 20.0f, plotBounds.getBottom (), 40.0f, kLabelHeight), juce::Justification::centred, false);
    }
    g.setColour (findColour (A8Colours::waveformGrid));
    const auto zeroY { getY (0.0, plotBounds) };
    for (auto x { plotBounds.getX () + 1.0f }; x < plotBounds.getRight () - 1.0f; x += 4.0f)
        g.fillRect (x, zeroY, 2.0f, 1.0f);

    const auto curveColour { findColour (isDimmed ? A8Colours::textGhost : A8Colours::accent) };
    g.saveState ();
    g.reduceClipRegion (plotBounds.toNearestInt ());
    if (shows == Shows::eq)
    {
        g.setColour (curveColour);
        g.strokePath (makeCurve ([this] (double hz) { return ExtendedResponse::getEqLevel (shownEq, hz); }, plotBounds), juce::PathStrokeType (kCurveThickness));
        // a handle on the curve at each band's frequency, as on the module
        for (auto band { 0 }; band < ExtendedFirmware::kEqBands; ++band)
        {
            const auto hz { ExtendedFirmware::getStepCentihertz (shownEq.frequency [static_cast<size_t> (band)]) / 100.0 };
            const auto x { plotBounds.getX () + static_cast<float> (ExtendedResponse::getPosition (hz)) * plotBounds.getWidth () };
            const auto y { getY (ExtendedResponse::getEqLevel (shownEq, hz), plotBounds) };
            g.fillRect (juce::Rectangle<float> (kHandleSize, kHandleSize).withCentre ({ x, y }));
        }
    }
    else
    {
        // the right side first, so the side being edited is drawn over it
        if (showsRightSide)
        {
            g.setColour (findColour (A8Colours::markerLoop).withMultipliedAlpha (isDimmed ? 0.5f : 1.0f));
            g.strokePath (makeCurve ([this] (double hz) { return ExtendedResponse::getFilterLevel (shownFilter, hz, true); }, plotBounds), juce::PathStrokeType (kCurveThickness));
        }
        g.setColour (curveColour);
        g.strokePath (makeCurve ([this] (double hz) { return ExtendedResponse::getFilterLevel (shownFilter, hz, false); }, plotBounds), juce::PathStrokeType (kCurveThickness));
    }
    g.restoreState ();
}
