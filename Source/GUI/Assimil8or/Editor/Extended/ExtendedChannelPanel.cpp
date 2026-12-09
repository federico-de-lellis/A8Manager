#include "ExtendedChannelPanel.h"
#include "../../../Theme/A8ColourIds.h"
#include "../../../Theme/A8Fonts.h"
#include "../../../../Assimil8or/Preset/ChannelProperties.h"
#include "../../../../Assimil8or/Preset/PresetProperties.h"

namespace
{
    using Scope = ExtendedParameterList::Scope;

    const auto kMargin { 15 };
    const auto kButtonRowY { 6 };
    const auto kButtonGap { 4 };
    const auto kPageY { 36 };
    const auto kGraphGap { 14 };
    const auto kGraphBottomMargin { 40 }; // above CHANNEL TOOLS
    const auto kGraphMinimumHeight { 60 };

    // the filter page's columns, and the types with a fourth setting (ext/filter_page.c)
    const auto kFilterExtraColumn { 3 };
    const auto kFilterTypeBandStop { 9 };
    const auto kFilterTypeDualLowBand { 10 };

    // Time Lock's tempo sources (ext/timelock_page.c): channel 1's, Own, Speed, MIDI clock, CV clock
    const auto kTempoChannelOne { 0 };
    const auto kTempoOwn { 1 };
    const auto kTempoSpeed { 2 };
    const auto kTempoCvClock { 4 };
    const auto kTimeLockZoneColumn { 1 };
}

ExtendedChannelPanel::ExtendedChannelPanel ()
{
    setOpaque (true);

    const juce::StringArray pageNames { "EQ", "FILTER", "GRAIN", "TIME LOCK", "COMP / SENDS", "PLAYBACK" };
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
    addChildComponent (responseGraph);

    editLabel.setBorderSize ({ 0, 0, 0, 0 });
    editLabel.setJustificationType (juce::Justification::centredRight);
    editLabel.setFont (A8Type::parameterLabel ());
    editLabel.setText ("EDIT", juce::NotificationType::dontSendNotification);
    addChildComponent (editLabel);
    editChannelButton.setTooltip ("Edit the channel's settings, which its zones use unless they have their own");
    editChannelButton.onClick = [this] () { setEditZone (false); };
    addChildComponent (editChannelButton);
    editZoneButton.setTooltip ("Edit the selected zone's own settings. A zone uses its channel's until one of its values is edited");
    editZoneButton.onClick = [this] () { setEditZone (true); };
    addChildComponent (editZoneButton);
    followChannelButton.setTooltip ("The zone uses its channel's settings again, instead of its own");
    followChannelButton.onClick = [this] ()
    {
        editManager->setExtendedZoneOwn (channelIndex, zoneIndex, currentPageIndex == eqPage, false);
        refresh ();
    };
    addChildComponent (followChannelButton);
    followsChannelLabel.setBorderSize ({ 0, 0, 0, 0 });
    followsChannelLabel.setJustificationType (juce::Justification::centredLeft);
    followsChannelLabel.setFont (A8Type::parameterLabel ());
    followsChannelLabel.setText ("USES THE CHANNEL'S", juce::NotificationType::dontSendNotification);
    followsChannelLabel.setTooltip ("Edit a value to give the zone its own, starting from the channel's");
    addChildComponent (followsChannelLabel);

    setupEqPage ();
    setupFilterPage ();
    setupGrainPage ();
    setupTimeLockPage ();
    setupCompPage ();
    setupPlaybackPage ();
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

void ExtendedChannelPanel::setupFilterPage ()
{
    auto& page { pages [filterPage] };
    page.addColumn ("FILTER");
    page.addControl (Scope::channel, "FilterType", "TYPE");
    page.addControl (Scope::channel, "FilterTypeCv", "CV");
    page.addColumn ("CUTOFF");
    page.addControl (Scope::channel, "FilterCutoff", "FREQ");
    page.addControl (Scope::channel, "FilterCutoffCv", "CV");
    page.addGap ();
    page.addControl (Scope::channel, "FilterRightOffset", "RIGHT");
    page.addColumn ("RES");
    page.addControl (Scope::channel, "FilterResonance", "RES");
    page.addControl (Scope::channel, "FilterResonanceCv", "CV");
    page.addColumn ("SPREAD");
    page.addControl (Scope::channel, "FilterExtra", "AMOUNT");
    page.addControl (Scope::channel, "FilterExtraCv", "CV");
}

void ExtendedChannelPanel::setupGrainPage ()
{
    // as the module's Grain and Grain CV pages, each value with its route under it
    auto& page { pages [grainPage] };
    page.addColumn ("GRAIN");
    page.addControl (Scope::channel, "GrainOn", "GRAIN");
    page.addGap ();
    page.addControl (Scope::channel, "GrainSize", "SIZE");
    page.addControl (Scope::channel, "GrainSizeCv", "CV");
    page.addGap ();
    page.addControl (Scope::channel, "GrainOverlap", "OVERLAP");
    page.addControl (Scope::channel, "GrainOverlapCv", "CV");
    page.addColumn ("POSITION");
    page.addControl (Scope::channel, "GrainSpray", "SPRAY");
    page.addControl (Scope::channel, "GrainSprayCv", "CV");
    page.addGap ();
    page.addControl (Scope::channel, "GrainScan", "SCAN");
    page.addControl (Scope::channel, "GrainScanCv", "CV");
    page.addGap ();
    page.addControl (Scope::channel, "GrainSlide", "SLIDE");
    page.addControl (Scope::channel, "GrainSlideCv", "CV");
    page.addColumn ("PITCH");
    page.addControl (Scope::channel, "GrainDetune", "DETUNE");
    page.addControl (Scope::channel, "GrainDetuneCv", "CV");
    page.addGap ();
    page.addControl (Scope::channel, "GrainOctave", "OCTAVE");
    page.addControl (Scope::channel, "GrainReverse", "REVERSE");
    page.addColumn ("SHAPE");
    page.addControl (Scope::channel, "GrainShape", "SHAPE");
    page.addControl (Scope::channel, "GrainShapeCv", "CV");
    page.addGap ();
    page.addControl (Scope::channel, "GrainSkew", "SKEW");
    page.addGap ();
    page.addControl (Scope::channel, "GrainPan", "PAN");
    page.addControl (Scope::channel, "GrainPanCv", "CV");
}

void ExtendedChannelPanel::setupTimeLockPage ()
{
    auto& page { pages [timeLockPage] };
    page.addColumn ("TIME LOCK");
    page.addControl (Scope::channel, "TimeLockOn", "LOCK");
    page.addGap ();
    page.addControl (Scope::channel, "TimeLockTempo", "TEMPO");
    page.addControl (Scope::channel, "TimeLockSpeed", "SPEED");
    page.addControl (Scope::channel, "TimeLockClockInput", "INPUT");
    page.addControl (Scope::channel, "TimeLockClockPulses", "PPQN");
    page.addColumn ("ZONE 1");
    page.addControl (Scope::zone, "TimeLockBeats", "BEATS");
}

void ExtendedChannelPanel::updateTimeLockPage (const ExtendedSettings& settings)
{
    auto& page { pages [timeLockPage] };
    const auto& timeLock { settings.channels [static_cast<size_t> (channelIndex)].timeLock };
    // channel 1 has no channel 1 to follow: its default tempo is its Own
    auto* tempoControl { page.findControl ("TimeLockTempo") };
    const auto isChannelOne { channelIndex == 0 };
    tempoControl->setListItemEnabled (kTempoChannelOne, ! isChannelOne);
    tempoControl->adjustShownValue = [isChannelOne] (const juce::var& tempo) { return isChannelOne && static_cast<int> (tempo) == kTempoChannelOne ? juce::var (kTempoOwn) : tempo; };
    const auto tempo { isChannelOne && timeLock.tempo == kTempoChannelOne ? kTempoOwn : timeLock.tempo };
    page.findControl ("TimeLockSpeed")->setVisible (tempo == kTempoSpeed);
    page.findControl ("TimeLockClockInput")->setVisible (tempo == kTempoCvClock);
    page.findControl ("TimeLockClockPulses")->setVisible (tempo == kTempoCvClock);
    page.setColumnTitle (kTimeLockZoneColumn, "ZONE " + juce::String (zoneIndex + 1));
    page.forEachControl ([this, &settings, &timeLock] (ExtendedControl& control)
    {
        control.refresh (settings, channelIndex, zoneIndex, ! timeLock.on && control.getParameter ().name != "TimeLockOn");
    });
    page.updateLayout ();
}

void ExtendedChannelPanel::setupCompPage ()
{
    // the module's Comp and Sends pages: the channel's compressor, and its sends to the mix effects
    auto& page { pages [compPage] };
    page.addColumn ("COMP");
    page.addControl (Scope::channel, "CompRatio", "RATIO");
    page.addControl (Scope::channel, "CompThreshold", "THRESH");
    page.addControl (Scope::channel, "CompAttack", "ATTACK");
    page.addControl (Scope::channel, "CompRelease", "RELEASE");
    page.addColumn ("LEVEL");
    page.addControl (Scope::channel, "CompDrive", "DRIVE");
    page.addControl (Scope::channel, "CompGain", "GAIN");
    page.addControl (Scope::channel, "CompMix", "MIX");
    page.addGap ();
    page.addControl (Scope::channel, "CompSidechain", "KEY");
    page.addColumn ("SENDS");
    page.addControl (Scope::channel, "ReverbSend", "REVERB");
    page.addControl (Scope::channel, "ReverbSendCv", "CV");
    page.addGap ();
    page.addControl (Scope::channel, "DelaySend", "DELAY");
    page.addControl (Scope::channel, "DelaySendCv", "CV");
    page.addGap ();
    page.addControl (Scope::channel, "SendPoint", "POINT");
}

void ExtendedChannelPanel::updateCompPage (const ExtendedSettings& settings)
{
    auto& page { pages [compPage] };
    const auto isCompressorOff { static_cast<int> (page.findControl ("CompRatio")->getParameter ().getValue (settings, channelIndex, zoneIndex)) == 0 };
    // Drive and Mix still work with the Ratio Off (ext/mix_page.c)
    for (const auto& name : { "CompThreshold", "CompAttack", "CompRelease", "CompGain", "CompSidechain" })
        page.findControl (name)->refresh (settings, channelIndex, zoneIndex, isCompressorOff);
}

void ExtendedChannelPanel::setupPlaybackPage ()
{
    // from version 1.3.0: the Poly page (after Zones), and the direction settings on the Envelope and Bits pages
    auto& page { pages [playbackPage] };
    page.addColumn ("POLY");
    page.addControl (Scope::channel, "Poly", "POLY");
    page.addColumn ("DIRECTION");
    page.addControl (Scope::channel, "PingPong", "PING-PONG");
    page.addControl (Scope::channel, "ReverseCv", "REV CV");
}

void ExtendedChannelPanel::updatePlaybackPage (const ExtendedSettings& settings)
{
    // dimmed where the module does not use the setting: a Stereo/Right channel plays as its master, Ping-Pong needs the Loop
    // Mode Loop, and the stock Reverse On ends the Reverse CV (ext/poly_page.c, ext/direction.c)
    auto& page { pages [playbackPage] };
    PresetProperties presetProperties (presetVT, PresetProperties::WrapperType::client, PresetProperties::EnableCallbacks::no);
    ChannelProperties channelProperties (presetProperties.getChannelVT (channelIndex), ChannelProperties::WrapperType::client, ChannelProperties::EnableCallbacks::no);
    const auto kChannelModeStereoRight { 2 };
    const auto kLoopModeLoop { 1 };
    page.findControl ("Poly")->refresh (settings, channelIndex, zoneIndex, channelProperties.getChannelMode () == kChannelModeStereoRight);
    page.findControl ("PingPong")->refresh (settings, channelIndex, zoneIndex, channelProperties.getLoopMode () != kLoopModeLoop);
    page.findControl ("ReverseCv")->refresh (settings, channelIndex, zoneIndex, channelProperties.getReverse ());
}

void ExtendedChannelPanel::updateResponseGraph (const ExtendedSettings& settings)
{
    responseGraph.setVisible (isZonePage () && responseGraph.getHeight () >= kGraphMinimumHeight);
    if (! isZonePage ())
        return;
    // the channel's, or the zone's own, or for a zone that follows its channel, the channel's in grey
    const auto& channel { settings.channels [static_cast<size_t> (channelIndex)] };
    const auto& zone { channel.zones [static_cast<size_t> (zoneIndex)] };
    if (currentPageIndex == eqPage)
    {
        const auto showsZone { editZone && zone.eq.own };
        const auto& eq { showsZone ? zone.eq : channel.eq };
        responseGraph.showEq (eq, ! eq.on || (editZone && ! zone.eq.own));
    }
    else
    {
        const auto showsZone { editZone && zone.filter.own };
        const auto& filter { showsZone ? zone.filter : channel.filter };
        responseGraph.showFilter (filter, hasStereoRightChannel () && filter.right != 0, filter.type == 0 || (editZone && ! zone.filter.own));
    }
}

bool ExtendedChannelPanel::hasStereoRightChannel ()
{
    if (channelIndex + 1 >= ExtendedFirmware::kChannels)
        return false;
    PresetProperties presetProperties (presetVT, PresetProperties::WrapperType::client, PresetProperties::EnableCallbacks::no);
    ChannelProperties nextChannelProperties (presetProperties.getChannelVT (channelIndex + 1), ChannelProperties::WrapperType::client, ChannelProperties::EnableCallbacks::no);
    return nextChannelProperties.getChannelMode () == ChannelProperties::ChannelMode::stereoRight;
}

void ExtendedChannelPanel::updateFilterPage (const ExtendedSettings& settings)
{
    auto& page { pages [filterPage] };
    const auto filterType { static_cast<int> (page.findControl ("FilterType")->getParameter ().getValue (settings, channelIndex, zoneIndex)) };
    page.setColumnVisible (kFilterExtraColumn, filterType == kFilterTypeBandStop || filterType == kFilterTypeDualLowBand);
    page.setColumnTitle (kFilterExtraColumn, filterType == kFilterTypeBandStop ? "SPREAD" : "OFFSET");
    // on the module, CUTOFF R is edited from the master channel's page, with the right channel's button
    page.findControl ("FilterRightOffset")->setVisible (hasStereoRightChannel ());
    page.updateLayout ();
}

bool ExtendedChannelPanel::isZonePage () const
{
    return currentPageIndex == eqPage || currentPageIndex == filterPage;
}

void ExtendedChannelPanel::setEditZone (bool shouldEditZone)
{
    editZone = shouldEditZone;
    refresh ();
}

void ExtendedChannelPanel::updateEditControls (const ExtendedSettings& settings)
{
    const auto showsEdit { isZonePage () };
    const auto& zone { settings.channels [static_cast<size_t> (channelIndex)].zones [static_cast<size_t> (zoneIndex)] };
    const auto zoneHasOwn { currentPageIndex == eqPage ? zone.eq.own : zone.filter.own };
    editLabel.setVisible (showsEdit);
    editChannelButton.setVisible (showsEdit);
    editZoneButton.setVisible (showsEdit);
    editChannelButton.setToggleState (! editZone, juce::NotificationType::dontSendNotification);
    editZoneButton.setToggleState (editZone, juce::NotificationType::dontSendNotification);
    editZoneButton.setButtonText ("ZONE " + juce::String (zoneIndex + 1));
    followChannelButton.setVisible (showsEdit && editZone && zoneHasOwn);
    followsChannelLabel.setVisible (showsEdit && editZone && ! zoneHasOwn);
    if (! showsEdit)
        return;

    // the zone's own values, or its channel's, dimmed, while it follows them
    pages [static_cast<size_t> (currentPageIndex)].forEachControl ([this, &settings, zoneHasOwn] (ExtendedControl& control)
    {
        const auto& name { control.getParameter ().name };
        const auto* channelParameter { ExtendedParameterList::findParameter (Scope::channel, name) };
        const auto* zoneParameter { ExtendedParameterList::findParameter (Scope::zone, name) };
        jassert (channelParameter != nullptr && zoneParameter != nullptr);
        if (editZone)
            control.setParameters (*zoneParameter, zoneHasOwn ? *zoneParameter : *channelParameter);
        else
            control.setParameters (*channelParameter, *channelParameter);
        control.refresh (settings, channelIndex, zoneIndex, editZone && ! zoneHasOwn);
    });
    resized ();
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
    updateEditControls (*settings);
    updateResponseGraph (*settings);
    if (currentPageIndex == filterPage)
        updateFilterPage (*settings);
    else if (currentPageIndex == timeLockPage)
        updateTimeLockPage (*settings);
    else if (currentPageIndex == compPage)
        updateCompPage (*settings);
    else if (currentPageIndex == playbackPage)
        updatePlaybackPage (*settings);
}

void ExtendedChannelPanel::valueTreePropertyChanged (juce::ValueTree& treeWhosePropertyHasChanged, const juce::Identifier& property)
{
    // the settings, or a channel mode, which says whether there is a stereo pair, or the stock settings the playback page's
    // depend on
    const auto isExtraLines { treeWhosePropertyHasChanged == presetVT && property == PresetProperties::ExtraLinesPropertyId };
    if (! isExtraLines && property != ChannelProperties::ChannelModePropertyId && property != ChannelProperties::LoopModePropertyId &&
        property != ChannelProperties::ReversePropertyId)
        return;
    needsRefresh = true;
    if (isShowing ())
        refresh ();
    if (isExtraLines && onSettingsChanged != nullptr)
        onSettingsChanged ();
}

void ExtendedChannelPanel::refreshIfNeeded ()
{
    if (isShowing () && needsRefresh)
        refresh ();
}

void ExtendedChannelPanel::visibilityChanged ()
{
    refreshIfNeeded ();
}

void ExtendedChannelPanel::lookAndFeelChanged ()
{
    juce::Component::lookAndFeelChanged ();
    noticeLabel.setColour (juce::Label::ColourIds::textColourId, findColour (A8Colours::warning));
    editLabel.setColour (juce::Label::ColourIds::textColourId, findColour (A8Colours::textDim));
    followsChannelLabel.setColour (juce::Label::ColourIds::textColourId, findColour (A8Colours::textGhost));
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

    // EDIT, at the right of the button row: EDIT [CHAN] [ZONE n] and FOLLOW CHANNEL, or a note that the zone uses the channel's
    auto editRow { juce::Rectangle<int> (0, kButtonRowY, getWidth () - kMargin, ChromeButton::kMiniHeight) };
    const auto followWidth { std::max (followChannelButton.getIdealWidth (), 120) };
    const auto followBounds { editRow.removeFromRight (followWidth) };
    followChannelButton.setBounds (followBounds);
    followsChannelLabel.setBounds (followBounds);
    editRow.removeFromRight (10);
    editZoneButton.setBounds (editRow.removeFromRight (std::max (editZoneButton.getIdealWidth (), 54)));
    editRow.removeFromRight (2);
    editChannelButton.setBounds (editRow.removeFromRight (std::max (editChannelButton.getIdealWidth (), 44)));
    editRow.removeFromRight (6);
    editLabel.setBounds (editRow.removeFromRight (40));
    for (auto& page : pages)
        page.setBounds (kMargin, kPageY, getWidth () - kMargin * 2, page.getPreferredHeight ());

    // the graph takes the room under the EQ and filter pages, when there is enough
    const auto graphY { kPageY + std::max (pages [eqPage].getPreferredHeight (), pages [filterPage].getPreferredHeight ()) + kGraphGap };
    const auto graphHeight { getHeight () - graphY - kGraphBottomMargin };
    responseGraph.setBounds (kMargin, graphY, getWidth () - kMargin * 2, std::max (graphHeight, 0));
    responseGraph.setVisible (isZonePage () && graphHeight >= kGraphMinimumHeight);
}
