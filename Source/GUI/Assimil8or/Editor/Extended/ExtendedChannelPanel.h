#pragma once

#include <JuceHeader.h>
#include "ExtendedPage.h"
#include "ExtendedResponseGraph.h"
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
    // shows the settings, if they changed while the panel was not on screen. the owner calls it when it is shown, as a
    // component is not told when its parent is
    void refreshIfNeeded ();
    // called when the preset's extended settings change, shown or not, ie. for the zone tabs' marks
    std::function<void ()> onSettingsChanged;

private:
    enum PageIndex
    {
        eqPage,
        filterPage,
        grainPage,
        timeLockPage,
        compPage,
        playbackPage,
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
    // under the EQ and filter pages, the response of what they show
    ExtendedResponseGraph responseGraph;
    void updateResponseGraph (const ExtendedSettings& settings);

    // the EQ and filter pages edit the channel's, or the selected zone's, as the module's EDIT field does. a zone follows its
    // channel's until one of its values is edited, and FOLLOW CHANNEL lets it follow again
    bool editZone { false };
    juce::Label editLabel;
    ChromeButton editChannelButton { "CHAN" };
    ChromeButton editZoneButton { "ZONE 1" };
    ChromeButton followChannelButton { "FOLLOW CHANNEL" };
    juce::Label followsChannelLabel;
    void setEditZone (bool shouldEditZone);
    bool isZonePage () const;
    void updateEditControls (const ExtendedSettings& settings);

    void setupEqPage ();
    void setupFilterPage ();
    void setupGrainPage ();
    void setupTimeLockPage ();
    void setupCompPage ();
    void setupPlaybackPage ();
    // the compressor's settings that do nothing while its Ratio is Off are dimmed, as on the module
    void updateCompPage (const ExtendedSettings& settings);
    void updatePlaybackPage (const ExtendedSettings& settings);
    // the fields Time Lock's tempo uses, and the page dimmed while Time Lock is off, as on the module
    void updateTimeLockPage (const ExtendedSettings& settings);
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
