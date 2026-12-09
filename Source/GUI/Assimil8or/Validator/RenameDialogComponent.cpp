#include "RenameDialogComponent.h"
#include "../../Theme/A8ColourIds.h"
#include "../../../Assimil8or/DirectoryScan.h"
#include "../../../Assimil8or/FileTypeHelpers.h"
#include "../../../Assimil8or/Fixer/FixerHelpers.h"

RenameDialogContent::RenameDialogContent (juce::File oldFile, int theMaxNameLength, std::function<void (bool)> theDoneCallback)
{
    doneCallback = theDoneCallback;
    maxNameLength = theMaxNameLength;

    oldNameLabel.setText ("Current Name: " + oldFile.getFileName (), juce::NotificationType::dontSendNotification);
    addAndMakeVisible (oldNameLabel);
    newNamePromptLabel.setText ("New Name:", juce::NotificationType::dontSendNotification);
    addAndMakeVisible (newNamePromptLabel);

    newNameEditor.setIndents (2, 0);
    // only the characters the Assimil8or accepts can be typed
    newNameEditor.setInputRestrictions (maxNameLength, FileTypeHelpers::kValidFileSystemCharacters);
    newNameEditor.setJustification (juce::Justification::centredLeft);
    newNameEditor.onReturnKey = [this, oldFile] () { doRename (oldFile); };
    newNameEditor.onTextChange = [this, oldFile] () { checkNameAvailable (oldFile); };
    addAndMakeVisible (newNameEditor);

    okButton.setButtonText ("OK");
    okButton.setEnabled (false);
    addAndMakeVisible (okButton);
    cancelButton.setButtonText ("Cancel");
    addAndMakeVisible (cancelButton);

    cancelButton.onClick = [this] () { closeDialog (false); };
    okButton.onClick = [this, oldFile] () { doRename (oldFile); };

    newNameEditor.setWantsKeyboardFocus (true);
}

void RenameDialogContent::doRename (juce::File oldFile)
{
    // the Return key gets here too, so a name OK is not enabled for is not used
    if (! okButton.isEnabled ())
        return;
    jassert (! newNameEditor.getText ().trim ().isEmpty ());
    const auto newFile { oldFile.getSiblingFile (FixerHelpers::getNameKeepingExtension (oldFile, newNameEditor.getText ().trim ())) };

    // try to do rename. a sample's presets are given its new name
    juce::String error;
    if (oldFile.isDirectory ())
    {
        if (! oldFile.moveFileTo (newFile))
            error = "Unable to rename '" + oldFile.getFileName () + "' to '" + newFile.getFileName () + "'";
        // on a card, macOS renames the folder's ._ file with it
        DirectoryScan::removeAppleDoubleFile (newFile);
    }
    else
    {
        error = FixerHelpers::renameSample (oldFile, newFile);
    }

    if (error.isNotEmpty ())
        juce::AlertWindow::showMessageBoxAsync (juce::AlertWindow::WarningIcon, "Rename Failed", error, {}, nullptr,
                                                juce::ModalCallbackFunction::create ([] (int) {}));
    // the sample can be renamed with some of its presets not saved
    if (! oldFile.exists ())
        closeDialog (true);
}

void RenameDialogContent::checkNameAvailable (juce::File oldFile)
{
    const auto newFileName { newNameEditor.getText ().trim () };
    // a name typed without an extension keeps the file's
    const auto newFile { oldFile.getSiblingFile (FixerHelpers::getNameKeepingExtension (oldFile, newFileName)) };
    // the extension added to a typed name counts towards the longest name
    okButton.setEnabled (newFileName.isNotEmpty () && ! newFile.exists () && FixerHelpers::getNameProblem (newFile.getFileName (), maxNameLength).isEmpty ());
}

void RenameDialogContent::closeDialog (bool renamed)
{
    if (doneCallback != nullptr)
        doneCallback (renamed);
    if (juce::DialogWindow * dw { findParentComponentOfClass<juce::DialogWindow> () })
        dw->exitModalState (0);
    delete this;
}

void RenameDialogContent::paint (juce::Graphics& g)
{
    if (isVisible () && neverVisible)
    {
        neverVisible = true;
        newNameEditor.grabKeyboardFocus ();
    }
    g.fillAll (findColour (A8Colours::dialogBackground));
}

void RenameDialogContent::resized ()
{
    auto localBounds { getLocalBounds () };
    auto bottomRow { localBounds.removeFromBottom (28).withTrimmedBottom (5) };
    okButton.setBounds (bottomRow.removeFromLeft (65).withTrimmedLeft (5));
    cancelButton.setBounds (bottomRow.removeFromLeft (65).withTrimmedLeft (5));

    oldNameLabel.setBounds (localBounds.removeFromTop (35).withTrimmedTop (5));

    //localBounds.removeFromTop (5);
    auto newNameRow { localBounds.removeFromTop (35).withTrimmedTop (5) };
    newNamePromptLabel.setBounds (newNameRow.removeFromLeft (80).withTrimmedLeft (5));
    newNameEditor.setBounds (newNameRow.reduced (5, 2));
}
