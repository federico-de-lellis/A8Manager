#pragma once

#include <JuceHeader.h>
#include "ExtendedPage.h"
#include "../../../../Assimil8or/Editor/EditManager.h"

// the extended firmware's mix effects (Tallent Edition), for the whole preset: the reverb, the delay, the mix outputs'
// compressor, and every channel's sends to them, as the module's Reverb, Delay, Mix Comp, and Sends pages
class ExtendedMixPanel : public juce::Component,
                         private juce::ValueTree::Listener
{
public:
    ExtendedMixPanel ();
    ~ExtendedMixPanel () override;

    void init (juce::ValueTree presetVT, juce::ValueTree uneditedPresetVT, EditManager* theEditManager);
    // shows the settings, if they changed while the panel was not on screen
    void refreshIfNeeded ();

private:
    juce::ValueTree presetVT;
    juce::ValueTree uneditedPresetVT;
    EditManager* editManager { nullptr };
    bool needsRefresh { true };

    ExtendedPage page;
    // the sends' channel, for the controls of the sends columns. the others are the preset's, at channel 0
    std::map<ExtendedControl*, int> controlChannels;
    juce::Label noticeLabel;

    int getChannelIndex (ExtendedControl& control) const;
    bool isStereoRightChannel (int channelIndex);
    void refresh ();

    void valueTreePropertyChanged (juce::ValueTree& treeWhosePropertyHasChanged, const juce::Identifier& property) override;
    void visibilityChanged () override;
    void lookAndFeelChanged () override;
    void paint (juce::Graphics& g) override;
    void resized () override;
};
