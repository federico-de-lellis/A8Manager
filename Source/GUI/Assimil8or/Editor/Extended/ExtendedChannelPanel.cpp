#include "ExtendedChannelPanel.h"
#include "../../../Theme/A8ColourIds.h"
#include "../../../Theme/A8Fonts.h"
#include "../../../../Assimil8or/Preset/PresetProperties.h"

namespace
{
    using Scope = ExtendedParameterList::Scope;

    const auto kMargin { 15 };
    const auto kButtonRowY { 6 };
    const auto kButtonGap { 4 };
    const auto kPageY { 36 };
}

ExtendedChannelPanel::ExtendedChannelPanel ()
{
    setOpaque (true);

    const juce::StringArray pageNames { "EQ" };
    for (auto pageIndex { 0 }; pageIndex < numberOfPages; ++pageIndex)
    {
        auto pageButton { std::make_unique<ChromeButton> (pageNames [pageIndex], ChromeButton::Size::mini) };
        pageButton->setTooltip ("The " + pageNames [pageIndex] + " page of the extended firmware");
        pageButton->onClick = [this, pageIndex] () { showPage (pageIndex); };
        addAndMakeVisible (*pageButton);
        pageButtons [static_cast<size_t> (pageIndex)] = std::move (pageButton);
        addChildComponent (pages [static_cast<size_t> (pageIndex)]);
    }

    noticeLabel.setBorderSize ({ 0, 0, 0, 0 });
    noticeLabel.setJustificationType (juce::Justification::centredRight);
    noticeLabel.setFont (A8Type::parameterLabel ());
    noticeLabel.setText ("These settings are in a newer format than A8Manager knows. They are kept as they are.", juce::NotificationType::dontSendNotification);
    addChildComponent (noticeLabel);

    setupEqPage ();
    for (auto& page : pages)
        setupControls (page);
    showPage (eqPage);
}

ExtendedChannelPanel::~ExtendedChannelPanel ()
{
    presetVT.removeListener (this);
}

void ExtendedChannelPanel::setupEqPage ()
{
    auto& page { pages [eqPage] };
    page.addColumn ("EQ");
    page.addControl (Scope::channel, "EqOn", "EQ");
    page.addGap ();
    page.addControl (Scope::channel, "EqHpf", "HPF");
    page.addControl (Scope::channel, "EqHpfCv", "CV");
    for (const auto& bandName : { "Low", "Mid", "High" })
    {
        page.addColumn (juce::String (bandName).toUpperCase ());
        page.addControl (Scope::channel, "Eq" + juce::String (bandName) + "Freq", "FREQ");
        page.addControl (Scope::channel, "Eq" + juce::String (bandName) + "FreqCv", "CV");
        page.addGap ();
        page.addControl (Scope::channel, "Eq" + juce::String (bandName) + "Gain", "GAIN");
        page.addControl (Scope::channel, "Eq" + juce::String (bandName) + "GainCv", "CV");
        page.addGap ();
        page.addControl (Scope::channel, "Eq" + juce::String (bandName) + "Q", "Q");
    }
}

void ExtendedChannelPanel::setupControls (ExtendedPage& page)
{
    page.forEachControl ([this] (ExtendedControl& control)
    {
        control.onValueChosen = [this, &control] (const juce::var& value)
        {
            jassert (editManager != nullptr);
            editManager->setExtendedValue (control.getParameter (), channelIndex, zoneIndex, value);
            // a value the settings already had changes nothing, so the field is set back to it here
            refresh ();
        };
        control.getRevertValue = [this, &control] ()
        {
            return control.getParameter ().getValue (*ExtendedSettings::readFromPreset (uneditedPresetVT), channelIndex, zoneIndex);
        };
    });
}

void ExtendedChannelPanel::init (juce::ValueTree newPresetVT, juce::ValueTree newUneditedPresetVT, EditManager* theEditManager, int theChannelIndex)
{
    presetVT.removeListener (this);
    presetVT = newPresetVT;
    uneditedPresetVT = newUneditedPresetVT;
    editManager = theEditManager;
    channelIndex = theChannelIndex;
    presetVT.addListener (this);
    needsRefresh = true;
    if (isShowing ())
        refresh ();
}

void ExtendedChannelPanel::setZoneIndex (int newZoneIndex)
{
    if (newZoneIndex == zoneIndex)
        return;
    zoneIndex = newZoneIndex;
    needsRefresh = true;
    if (isShowing ())
        refresh ();
}

void ExtendedChannelPanel::showPage (int pageIndex)
{
    currentPageIndex = pageIndex;
    for (auto curPageIndex { 0 }; curPageIndex < numberOfPages; ++curPageIndex)
    {
        pageButtons [static_cast<size_t> (curPageIndex)]->setToggleState (curPageIndex == pageIndex, juce::NotificationType::dontSendNotification);
        pages [static_cast<size_t> (curPageIndex)].setVisible (curPageIndex == pageIndex);
    }
    refresh ();
}

void ExtendedChannelPanel::refresh ()
{
    if (! presetVT.isValid ())
        return;
    needsRefresh = false;
    const auto settings { ExtendedSettings::readFromPreset (presetVT) };
    // a layout newer than A8Manager knows can be looked at, but not edited
    const auto canEdit { settings->canEdit () };
    noticeLabel.setVisible (! canEdit);
    auto& page { pages [static_cast<size_t> (currentPageIndex)] };
    page.setEnabled (canEdit);
    page.forEachControl ([this, &settings] (ExtendedControl& control)
    {
        control.refresh (*settings, channelIndex, zoneIndex, false);
    });
}

void ExtendedChannelPanel::valueTreePropertyChanged (juce::ValueTree& treeWhosePropertyHasChanged, const juce::Identifier& property)
{
    if (treeWhosePropertyHasChanged != presetVT || property != PresetProperties::ExtraLinesPropertyId)
        return;
    needsRefresh = true;
    if (isShowing ())
        refresh ();
}

void ExtendedChannelPanel::visibilityChanged ()
{
    if (isShowing () && needsRefresh)
        refresh ();
}

void ExtendedChannelPanel::lookAndFeelChanged ()
{
    juce::Component::lookAndFeelChanged ();
    noticeLabel.setColour (juce::Label::ColourIds::textColourId, findColour (A8Colours::warning));
}

void ExtendedChannelPanel::paint (juce::Graphics& g)
{
    g.fillAll (findColour (A8Colours::windowBackground));
}

void ExtendedChannelPanel::resized ()
{
    auto xOffset { kMargin };
    for (auto& pageButton : pageButtons)
    {
        const auto buttonWidth { std::max (pageButton->getIdealWidth (), 44) };
        pageButton->setBounds (xOffset, kButtonRowY, buttonWidth, ChromeButton::kMiniHeight);
        xOffset += buttonWidth + kButtonGap;
    }
    noticeLabel.setBounds (juce::Rectangle<int> (xOffset + kMargin, kButtonRowY, getWidth () - xOffset - kMargin * 2, ChromeButton::kMiniHeight));
    for (auto& page : pages)
        page.setBounds (kMargin, kPageY, getWidth () - kMargin * 2, std::max (page.getPreferredHeight (), getHeight () - kPageY));
}
