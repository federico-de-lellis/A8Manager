#pragma once

#include <JuceHeader.h>
#include "ExtendedPage.h"
#include "../../../../Assimil8or/Editor/EditManager.h"
#include "../../../Theme/UiComponents.h"

// a channel's extended firmware settings (Tallent Edition), in place of its stock columns: the module's extended pages, picked
// by the buttons along the top. edits go through the EditManager, and the pages follow the preset's extra lines
class ExtendedChannelPanel : public juce::Component,
                             private juce::ValueTree::Listener
{
public:
    ExtendedChannelPanel ();
    ~ExtendedChannelPanel () override;

    void init (juce::ValueTree presetVT, juce::ValueTree uneditedPresetVT, EditManager* theEditManager, int theChannelIndex);
    // the zone selected in the zone tabs
    void setZoneIndex (int newZoneIndex);

private:
    enum PageIndex
    {
        eqPage,
        filterPage,
        numberOfPages
    };

    juce::ValueTree presetVT;
    juce::ValueTree uneditedPresetVT;
    EditManager* editManager { nullptr };
    int channelIndex { 0 };
    int zoneIndex { 0 };
    int currentPageIndex { eqPage };
    // the settings changed while the panel was not on screen
    bool needsRefresh { true };

    std::array<std::unique_ptr<ChromeButton>, numberOfPages> pageButtons;
    std::array<ExtendedPage, numberOfPages> pages;
    juce::Label noticeLabel;

    void setupEqPage ();
    void setupFilterPage ();
    // the filter's fourth setting is Spread or Offset, for two of its types, and a stereo pair's right side can have its own cutoff
    void updateFilterPage (const ExtendedSettings& settings);
    bool hasStereoRightChannel ();
    void setupControls (ExtendedPage& page);
    void showPage (int pageIndex);
    void refresh ();

    void valueTreePropertyChanged (juce::ValueTree& treeWhosePropertyHasChanged, const juce::Identifier& property) override;
    void visibilityChanged () override;
    void lookAndFeelChanged () override;
    void paint (juce::Graphics& g) override;
    void resized () override;
};
