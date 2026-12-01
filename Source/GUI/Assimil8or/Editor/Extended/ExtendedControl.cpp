#include "ExtendedControl.h"
#include "../FormatHelpers.h"
#include "../../../Theme/A8ColourIds.h"
#include "../../../Theme/A8Fonts.h"
#include "../../../Theme/UiComponents.h"
#include "oolib/GUI/ErrorHelpers.h"

namespace
{
    using Kind = ExtendedParameterList::Kind;

    // the list shows "CV A" for the channel's own input 0A
    juce::String getCvInputName (juce::String listText)
    {
        if (listText.startsWithIgnoreCase ("CV "))
            return "0" + listText.substring (3, 4).toUpperCase ();
        return listText;
    }
}

ExtendedControl::ExtendedControl (const ExtendedParameterList::Parameter& parameter, juce::String labelText)
    : editParameter (&parameter), shownParameter (&parameter)
{
    label.setBorderSize ({ 0, 0, 0, 0 });
    label.setJustificationType (juce::Justification::centredRight);
    label.setFont (A8Type::parameterLabel ());
    label.setMinimumHorizontalScale (0.75f);
    label.setText (labelText, juce::NotificationType::dontSendNotification);
    addAndMakeVisible (label);
    const auto tooltip { parameter.description.substring (0, 1).toUpperCase () + parameter.description.substring (1) };

    if (isNumber ())
    {
        numberEditor.getMinValueCallback = [this] () { return getMinimumPosition (); };
        numberEditor.getMaxValueCallback = [this] () { return getMaximumPosition (); };
        numberEditor.toStringCallback = [this] (double position) { return ExtendedParameterList::getText (*shownParameter, getValue (position), shownSettings); };
        numberEditor.updateDataCallback = [this] (double position) { chooseValue (getValue (position)); };
        numberEditor.getIncrementCallback = [this] () { return editParameter->isFrequency || ! editParameter->valueSteps.isEmpty () ? 1.0 : editParameter->step; };
        numberEditor.onDragCallback = [this] (double positionDelta) { numberEditor.setValue (shownPosition + positionDelta); };
        numberEditor.onPopupMenuCallback = [this] () { showEditMenu (); };
        // a value is typed as the module shows it, ie. 1.2k, or Shelf
        numberEditor.onFocusLost = [this] () { readTypedNumber (); };
        numberEditor.onReturnKey = [this] () { readTypedNumber (); };
        numberEditor.onTextChange = [this] ()
        {
            const auto typedValue { ExtendedParameterList::getValueFromText (*editParameter, numberEditor.getText (), shownSettings) };
            const auto isInRange { typedValue.has_value () && getPosition (typedValue.value ()) >= getMinimumPosition () &&
                                   getPosition (typedValue.value ()) <= getMaximumPosition () };
            ErrorHelpers::setColorIfError (numberEditor, isInRange);
        };
        numberEditor.setJustification (juce::Justification::centred);
        numberEditor.setIndents (1, 0);
        numberEditor.setFont (A8Type::value ());
        numberEditor.setTooltip (tooltip);
        HoverHighlight::attach (numberEditor);
        addAndMakeVisible (numberEditor);
    }
    else if (isList ())
    {
        const auto& labels { parameter.labels };
        for (auto labelIndex { 0 }; labelIndex < labels.size (); ++labelIndex)
            listComboBox.addItem (labels [labelIndex], labelIndex + 1);
        listComboBox.onChange = [this] ()
        {
            const auto itemIndex { listComboBox.getSelectedItemIndex () };
            if (editParameter->kind == Kind::boolean)
                chooseValue (itemIndex == 1);
            else
                chooseValue (itemIndex);
        };
        listComboBox.onDragCallback = [this] (double valueDelta)
        {
            const auto itemIndex { std::clamp (listComboBox.getSelectedItemIndex () + static_cast<int> (valueDelta), 0, listComboBox.getNumItems () - 1) };
            listComboBox.setSelectedItemIndex (itemIndex, juce::NotificationType::sendNotificationSync);
        };
        listComboBox.onPopupMenuCallback = [this] () { showEditMenu (); };
        listComboBox.getProperties ().set (A8LnFProperties::noCaret, true);
        listComboBox.setTooltip (tooltip);
        HoverHighlight::attach (listComboBox);
        addAndMakeVisible (listComboBox);
    }
    else
    {
        // the mix effects' own routes have no channel, so they do not offer its CV A to C
        if (parameter.allowsRelativeCvInputs)
            cvInputComboBox = std::make_unique<CvInputChannelComboBox> ();
        else
            cvInputComboBox = std::make_unique<CvInputGlobalComboBox> ();
        cvInputComboBox->onChange = [this] ()
        {
            if (isCvRoute ())
                chooseCvRoute (getCvInputName (cvInputComboBox->getSelectedItemText ()), static_cast<double> (getShownValue () ["amount"]));
            else
                chooseValue (getCvInputName (cvInputComboBox->getSelectedItemText ()));
        };
        cvInputComboBox->onDragCallback = [this] (double valueDelta)
        {
            cvInputComboBox->setSelectedItemIndex (std::clamp (cvInputComboBox->getSelectedItemIndex () + static_cast<int> (valueDelta), 0, cvInputComboBox->getNumItems () - 1));
        };
        cvInputComboBox->onPopupMenuCallback = [this] () { showEditMenu (); };
        cvInputComboBox->setTooltip (tooltip);
        addAndMakeVisible (*cvInputComboBox);

        if (isCvRoute ())
        {
            amountEditor.getMinValueCallback = [] () { return -1.0; };
            amountEditor.getMaxValueCallback = [] () { return 1.0; };
            amountEditor.toStringCallback = [] (double amount) { return FormatHelpers::formatDouble (amount, 2, true); };
            amountEditor.updateDataCallback = [this] (double amount) { chooseCvRoute (getShownValue () ["input"].toString (), amount); };
            amountEditor.getIncrementCallback = [] () { return 0.01; };
            amountEditor.onDragCallback = [this] (double amountDelta) { amountEditor.setValue (static_cast<double> (getShownValue () ["amount"]) + amountDelta); };
            amountEditor.onPopupMenuCallback = [this] () { showEditMenu (); };
            amountEditor.setJustification (juce::Justification::centred);
            amountEditor.setIndents (1, 0);
            amountEditor.setFont (A8Type::value ());
            amountEditor.setInputRestrictions (0, "+-.0123456789");
            amountEditor.setTooltip (tooltip);
            HoverHighlight::attach (amountEditor);
            addAndMakeVisible (amountEditor);
        }
    }
    applyColours ();
}

bool ExtendedControl::isNumber () const
{
    return editParameter->kind == Kind::integer || editParameter->kind == Kind::real;
}

bool ExtendedControl::isList () const
{
    return editParameter->kind == Kind::boolean || editParameter->kind == Kind::enumeration;
}

bool ExtendedControl::isCvRoute () const
{
    return editParameter->kind == Kind::cvRoute;
}

void ExtendedControl::setParameters (const ExtendedParameterList::Parameter& newEditParameter, const ExtendedParameterList::Parameter& newShownParameter)
{
    // the zone's and the channel's are the same setting, so the field stays the same kind
    jassert (newEditParameter.kind == editParameter->kind && newShownParameter.kind == editParameter->kind);
    editParameter = &newEditParameter;
    shownParameter = &newShownParameter;
}

double ExtendedControl::getPosition (const juce::var& value) const
{
    if (editParameter->isFrequency)
        return ExtendedFirmware::getFrequencyStep (juce::roundToInt (static_cast<double> (value) * 100.0));
    // a value of a stepped parameter is the step it is shown as (ie. 0 PPQN is shown as 4)
    if (const auto& valueSteps { editParameter->valueSteps }; ! valueSteps.isEmpty ())
    {
        const auto shownValue { ExtendedParameterList::getValueFromText (*editParameter, ExtendedParameterList::getText (*editParameter, value, shownSettings), shownSettings) };
        return std::max (0, valueSteps.indexOf (static_cast<int> (shownValue.value_or (valueSteps.getFirst ()))));
    }
    return static_cast<double> (value);
}

double ExtendedControl::getMinimumPosition () const
{
    return editParameter->valueSteps.isEmpty () ? getPosition (editParameter->minimum) : 0.0;
}

double ExtendedControl::getMaximumPosition () const
{
    return editParameter->valueSteps.isEmpty () ? getPosition (editParameter->maximum) : editParameter->valueSteps.size () - 1.0;
}

juce::var ExtendedControl::getValue (double position) const
{
    if (const auto& valueSteps { editParameter->valueSteps }; ! valueSteps.isEmpty ())
        return valueSteps [std::clamp (juce::roundToInt (position), 0, valueSteps.size () - 1)];
    if (editParameter->isFrequency)
        return ExtendedFirmware::formatFrequencyStep (juce::roundToInt (position)).getDoubleValue ();
    if (editParameter->kind == Kind::integer)
        return juce::roundToInt (position);
    return position;
}

juce::var ExtendedControl::getShownValue () const
{
    const auto value { shownParameter->getValue (shownSettings, shownChannelIndex, shownZoneIndex) };
    return adjustShownValue != nullptr ? adjustShownValue (value) : value;
}

void ExtendedControl::setListItemEnabled (int itemIndex, bool isEnabled)
{
    listComboBox.setItemEnabled (itemIndex + 1, isEnabled);
}

void ExtendedControl::refresh (const ExtendedSettings& settings, int channelIndex, int zoneIndex, bool dimmed)
{
    shownSettings = settings;
    shownChannelIndex = channelIndex;
    shownZoneIndex = zoneIndex;
    const auto value { getShownValue () };
    if (isNumber ())
    {
        shownPosition = getPosition (value);
        numberEditor.setText (ExtendedParameterList::getText (*shownParameter, value, settings), false);
        ErrorHelpers::setColorIfError (numberEditor, true);
    }
    else if (isList ())
    {
        const auto itemIndex { editParameter->kind == Kind::boolean ? (static_cast<bool> (value) ? 1 : 0) : static_cast<int> (value) };
        listComboBox.setSelectedItemIndex (itemIndex, juce::NotificationType::dontSendNotification);
    }
    else
    {
        cvInputComboBox->setSelectedItemText (isCvRoute () ? value ["input"].toString () : value.toString ());
        if (isCvRoute ())
        {
            amountEditor.setText (FormatHelpers::formatDouble (static_cast<double> (value ["amount"]), 2, true), false);
            ErrorHelpers::setColorIfError (amountEditor, true);
        }
    }
    if (dimmed != isDimmed)
    {
        isDimmed = dimmed;
        applyColours ();
    }
}

void ExtendedControl::chooseValue (const juce::var& value)
{
    if (onValueChosen != nullptr)
        onValueChosen (value);
}

void ExtendedControl::chooseCvRoute (juce::String cvInput, double amount)
{
    chooseValue (ExtendedParameterList::makeCvRouteValue ({ ExtendedFirmware::getCvSource (cvInput).value_or (ExtendedFirmware::kCvSourceOff),
                                                            juce::roundToInt (std::clamp (amount, -1.0, 1.0) * 100.0) }));
}

void ExtendedControl::readTypedNumber ()
{
    const auto typedValue { ExtendedParameterList::getValueFromText (*editParameter, numberEditor.getText (), shownSettings) };
    if (typedValue.has_value ())
        numberEditor.setValue (getPosition (typedValue.value ()));
    else
        refresh (shownSettings, shownChannelIndex, shownZoneIndex, isDimmed);
}

void ExtendedControl::showEditMenu ()
{
    juce::PopupMenu editMenu;
    editMenu.addItem ("Default", true, false, [this] () { chooseValue (editParameter->getValue (ExtendedSettings {}, shownChannelIndex, shownZoneIndex)); });
    if (getRevertValue != nullptr)
        editMenu.addItem ("Revert", true, false, [this] () { chooseValue (getRevertValue ()); });
    editMenu.showMenuAsync ({}, [] (int) {});
}

void ExtendedControl::applyColours ()
{
    label.setColour (juce::Label::ColourIds::textColourId, findColour (A8Colours::textDim));
    // a zone that follows its channel shows the channel's values, quieter, until one is edited
    const auto alpha { isDimmed ? 0.45f : 1.0f };
    for (auto* component : std::initializer_list<juce::Component*> { &numberEditor, &listComboBox, cvInputComboBox.get (), &amountEditor })
        if (component != nullptr)
            component->setAlpha (alpha);
}

void ExtendedControl::lookAndFeelChanged ()
{
    juce::Component::lookAndFeelChanged ();
    applyColours ();
}

void ExtendedControl::resized ()
{
    auto localBounds { getLocalBounds () };
    label.setBounds (localBounds.removeFromLeft (kLabelWidth));
    localBounds.removeFromLeft (kGap);
    if (isNumber ())
        numberEditor.setBounds (localBounds);
    else if (isList ())
        listComboBox.setBounds (localBounds);
    else if (isCvRoute ())
    {
        const auto halfWidth { (localBounds.getWidth () - kGap) / 2 };
        cvInputComboBox->setBounds (localBounds.removeFromLeft (halfWidth));
        localBounds.removeFromLeft (kGap);
        amountEditor.setBounds (localBounds);
    }
    else
        cvInputComboBox->setBounds (localBounds.removeFromLeft ((localBounds.getWidth () - kGap) / 2));
}
