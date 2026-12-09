#pragma once

#include <JuceHeader.h>
#include "ExtendedControl.h"

// one of the module's extended pages (ie. EQ), as titled columns of controls, laid out as the stock channel columns are
class ExtendedPage : public juce::Component
{
public:
    // starts a new column, under a section title
    void addColumn (juce::String title);
    // adds a control to the last column, for the named parameter of the scope, ie. "EqLowFreq". its label is labelText
    ExtendedControl& addControl (ExtendedParameterList::Scope scope, juce::String parameterName, juce::String labelText);
    // leaves a gap in the last column, before the next control
    void addGap ();

    void forEachControl (std::function<void (ExtendedControl& control)> controlCallback);
    ExtendedControl* findControl (juce::String parameterName);
    // a column's title, and whether it is shown, ie. Spread or Offset for the filter type
    void setColumnTitle (int columnIndex, juce::String title);
    void setColumnVisible (int columnIndex, bool isVisible);
    // lays the controls out again after some were shown or hidden: a hidden control takes no room
    void updateLayout ();
    // the height the tallest column needs
    int getPreferredHeight () const;

    static constexpr int kColumnGap { 24 };

private:
    struct Row
    {
        std::unique_ptr<ExtendedControl> control; // none for a gap
    };
    struct Column
    {
        std::unique_ptr<juce::Label> titleLabel;
        std::vector<Row> rows;
    };
    std::vector<Column> columns;

    void lookAndFeelChanged () override;
    void resized () override;
};
