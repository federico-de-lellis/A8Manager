#include "ExtendedMixPanel.h"
#include "../../../Theme/A8ColourIds.h"
#include "../../../Theme/A8Fonts.h"
#include "../../../../Assimil8or/Preset/ChannelProperties.h"
#include "../../../../Assimil8or/Preset/PresetProperties.h"

namespace
{
    using Scope = ExtendedParameterList::Scope;

    const auto kMargin { 15 };
    const auto kNoticeY { 6 };
    const auto kNoticeHeight { 19 };
    const auto kPageY { 30 };
}

ExtendedMixPanel::ExtendedMixPanel ()
{
    setOpaque (true);

    page.addColumn ("REVERB");
    page.addControl (Scope::preset, "MixReverbAlgo", "ALGO");
    page.addControl (Scope::preset, "MixReverbDecay", "DECAY");
    page.addControl (Scope::preset, "MixReverbDecayCv", "CV");
    page.addControl (Scope::preset, "MixReverbDamp", "DAMP");
    page.addControl (Scope::preset, "MixReverbDampCv", "CV");
    page.addControl (Scope::preset, "MixReverbLevel", "LEVEL");
    page.addControl (Scope::preset, "MixReverbLevelCv", "CV");
    page.addControl (Scope::preset, "MixChorusRate", "RATE");
    page.addControl (Scope::preset, "MixChorusRateCv", "CV");
    page.addControl (Scope::preset, "MixChorusDepth", "DEPTH");
    page.addControl (Scope::preset, "MixChorusDepthCv", "CV");

    page.addColumn ("DELAY");
    page.addControl (Scope::preset, "MixDelayTime", "TIME");
    page.addControl (Scope::preset, "MixDelayTimeCv", "CV");
    page.addControl (Scope::preset, "MixDelayFeedback", "FEEDBK");
    page.addControl (Scope::preset, "MixDelayFeedbackCv", "CV");
    page.addControl (Scope::preset, "MixDelayLowCut", "LOW CUT");
    page.addControl (Scope::preset, "MixDelayLowCutCv", "CV");
    page.addControl (Scope::preset, "MixDelayHighCut", "HI CUT");
    page.addControl (Scope::preset, "MixDelayHighCutCv", "CV");
    page.addControl (Scope::preset, "MixDelayLevel", "LEVEL");
    page.addControl (Scope::preset, "MixDelayLevelCv", "CV");
    page.addControl (Scope::preset, "MixDelayTempo", "TEMPO");

    page.addColumn ("MIX COMP");
    page.addControl (Scope::preset, "MixCompRatio", "RATIO");
    page.addControl (Scope::preset, "MixCompThreshold", "THRESH");
    page.addControl (Scope::preset, "MixCompAttack", "ATTACK");
    page.addControl (Scope::preset, "MixCompRelease", "RELEASE");
    page.addGap ();
    page.addControl (Scope::preset, "MixCompDrive", "DRIVE");
    page.addControl (Scope::preset, "MixCompGain", "GAIN");
    page.addControl (Scope::preset, "MixCompMix", "MIX");
    page.addGap ();
    page.addControl (Scope::preset, "MixCompSidechain", "KEY");

    // every channel's sends, as the module's Sends page shows one channel's
    for (const auto& [title, parameterName] : { std::pair<juce::String, juce::String> { "REVERB SENDS", "ReverbSend" }, { "DELAY SENDS", "DelaySend" }, { "SEND POINT", "SendPoint" } })
    {
        page.addColumn (title);
        for (auto channelIndex { 0 }; channelIndex < ExtendedFirmware::kChannels; ++channelIndex)
            controlChannels [&page.addControl (Scope::channel, parameterName, "CH " + juce::String (channelIndex + 1))] = channelIndex;
    }
    addAndMakeVisible (page);

    page.forEachControl ([this] (ExtendedControl& control)
    {
        control.onValueChosen = [this, &control] (const juce::var& value)
        {
            jassert (editManager != nullptr);
            editManager->setExtendedValue (control.getParameter (), getChannelIndex (control), 0, value);
            refresh ();
        };
        control.getRevertValue = [this, &control] ()
        {
            return control.getParameter ().getValue (*ExtendedSettings::readFromPreset (uneditedPresetVT), getChannelIndex (control), 0);
        };
    });

    noticeLabel.setBorderSize ({ 0, 0, 0, 0 });
    noticeLabel.setJustificationType (juce::Justification::centredRight);
    noticeLabel.setFont (A8Type::parameterLabel ());
    noticeLabel.setText ("These settings are in a newer format than A8Manager knows. They are kept as they are.", juce::NotificationType::dontSendNotification);
    addChildComponent (noticeLabel);
}

ExtendedMixPanel::~ExtendedMixPanel ()
{
    presetVT.removeListener (this);
}

void ExtendedMixPanel::init (juce::ValueTree newPresetVT, juce::ValueTree newUneditedPresetVT, EditManager* theEditManager)
{
    presetVT.removeListener (this);
    presetVT = newPresetVT;
    uneditedPresetVT = newUneditedPresetVT;
    editManager = theEditManager;
    presetVT.addListener (this);
    needsRefresh = true;
    refreshIfNeeded ();
}

int ExtendedMixPanel::getChannelIndex (ExtendedControl& control) const
{
    const auto controlChannel { controlChannels.find (&control) };
    return controlChannel != controlChannels.end () ? controlChannel->second : 0;
}

bool ExtendedMixPanel::isStereoRightChannel (int channelIndex)
{
    PresetProperties presetProperties (presetVT, PresetProperties::WrapperType::client, PresetProperties::EnableCallbacks::no);
    ChannelProperties channelProperties (presetProperties.getChannelVT (channelIndex), ChannelProperties::WrapperType::client, ChannelProperties::EnableCallbacks::no);
    return channelProperties.getChannelMode () == ChannelProperties::ChannelMode::stereoRight;
}

void ExtendedMixPanel::refresh ()
{
    if (! presetVT.isValid ())
        return;
    needsRefresh = false;
    const auto settings { ExtendedSettings::readFromPreset (presetVT) };
    // a layout newer than A8Manager knows can be looked at, but not edited
    noticeLabel.setVisible (! settings->canEdit ());
    page.setEnabled (settings->canEdit ());

    using namespace ExtendedFirmware;
    const auto currentReverbAlgo { settings->getMixValue (getMixBusOffset (reverbAlgo)) };
    const auto isCompressorOff { settings->getMixValue (getMixCompOffset (kChannels, compRatio)) == 0 };
    page.forEachControl ([this, &settings, currentReverbAlgo, isCompressorOff] (ExtendedControl& control)
    {
        const auto& name { control.getParameter ().name };
        const auto channelIndex { getChannelIndex (control) };
        // as on the module: the chorus settings on algorithms without a chorus, the compressor's while its Ratio is Off
        // (Drive and Mix still work), and the sends of a stereo pair's right channel, which sends at its master's settings
        const auto isDimmed { (name.startsWith ("MixChorus") && ! hasMixAlgoChorus (currentReverbAlgo)) ||
                              (isCompressorOff && (name == "MixCompThreshold" || name == "MixCompAttack" || name == "MixCompRelease" || name == "MixCompGain" ||
                                                   name == "MixCompSidechain")) ||
                              (control.getParameter ().scope == Scope::channel && isStereoRightChannel (channelIndex)) };
        control.refresh (*settings, channelIndex, 0, isDimmed);
    });
}

void ExtendedMixPanel::refreshIfNeeded ()
{
    if (isShowing () && needsRefresh)
        refresh ();
}

void ExtendedMixPanel::valueTreePropertyChanged (juce::ValueTree& treeWhosePropertyHasChanged, const juce::Identifier& property)
{
    // the settings, or a channel mode, which says which channels are the right of a stereo pair
    const auto isExtraLines { treeWhosePropertyHasChanged == presetVT && property == PresetProperties::ExtraLinesPropertyId };
    if (! isExtraLines && property != ChannelProperties::ChannelModePropertyId)
        return;
    needsRefresh = true;
    refreshIfNeeded ();
}

void ExtendedMixPanel::visibilityChanged ()
{
    refreshIfNeeded ();
}

void ExtendedMixPanel::lookAndFeelChanged ()
{
    juce::Component::lookAndFeelChanged ();
    noticeLabel.setColour (juce::Label::ColourIds::textColourId, findColour (A8Colours::warning));
}

void ExtendedMixPanel::paint (juce::Graphics& g)
{
    g.fillAll (findColour (A8Colours::windowBackground));
}

void ExtendedMixPanel::resized ()
{
    noticeLabel.setBounds (kMargin, kNoticeY, getWidth () - kMargin * 2, kNoticeHeight);
    page.setBounds (kMargin, kPageY, getWidth () - kMargin * 2, std::max (page.getPreferredHeight (), getHeight () - kPageY));
}
