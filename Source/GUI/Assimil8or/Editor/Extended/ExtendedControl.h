#pragma once

#include <JuceHeader.h>
#include "../CvInputComboBox.h"
#include "../../../../Assimil8or/Extended/ExtendedParameterList.h"
#include "oolib/GUI/CustomComboBox.h"
#include "oolib/GUI/CustomTextEditor.h"

// one of the extended firmware's settings (ExtendedParameterList), with its label: a number field, a list, or a CV route's
// input and amount. it shows a value as the module does, and hands a chosen value to onValueChosen. the owner writes it, and
// calls refresh when the settings change
class ExtendedControl : public juce::Component
{
public:
    ExtendedControl (const ExtendedParameterList::Parameter& parameter, juce::String labelText);

    // the parameter that is edited, and the one that is shown, which is the channel's for a zone that follows its channel
    void setParameters (const ExtendedParameterList::Parameter& editParameter, const ExtendedParameterList::Parameter& shownParameter);
    const ExtendedParameterList::Parameter& getParameter () const { return *editParameter; }

    // the value at channelIndex and zoneIndex in settings. dimmed shows it in grey, ie. a zone's EQ that follows its channel's
    void refresh (const ExtendedSettings& settings, int channelIndex, int zoneIndex, bool dimmed);

    // a list item that can not be chosen, ie. Time Lock's Channel 1 tempo on channel 1
    void setListItemEnabled (int itemIndex, bool isEnabled);

    std::function<void (const juce::var& value)> onValueChosen;
    // the value shown for a value, when the module shows it as another (ie. Channel 1's tempo on channel 1 is its Own)
    std::function<juce::var (const juce::var& value)> adjustShownValue;
    // the value as loaded, for Revert
    std::function<juce::var ()> getRevertValue;

    static constexpr int kLabelWidth { 46 };
    static constexpr int kGap { 3 };
    static constexpr int kWidgetWidth { 100 };
    static constexpr int kWidth { kLabelWidth + kGap + kWidgetWidth };

private:
    const ExtendedParameterList::Parameter* editParameter;
    const ExtendedParameterList::Parameter* shownParameter;
    ExtendedSettings shownSettings;
    int shownChannelIndex { 0 };
    int shownZoneIndex { 0 };
    // what the number field holds: the value, or for a frequency its step, so that it moves in the firmware's steps
    double shownPosition { 0.0 };
    bool isDimmed { false };

    juce::Label label;
    CustomTextEditorDouble numberEditor;
    CustomComboBox listComboBox;
    std::unique_ptr<CvInputComboBox> cvInputComboBox;
    CustomTextEditorDouble amountEditor;

    bool isNumber () const;
    bool isList () const;
    bool isCvRoute () const;
    double getPosition (const juce::var& value) const;
    double getMinimumPosition () const;
    double getMaximumPosition () const;
    juce::var getValue (double position) const;
    juce::var getShownValue () const;
    void chooseValue (const juce::var& value);
    void chooseCvRoute (juce::String cvInput, double amount);
    void readTypedNumber ();
    void showEditMenu ();
    void applyColours ();

    void lookAndFeelChanged () override;
    void resized () override;
};
