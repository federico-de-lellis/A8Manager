#include "ExtendedPage.h"
#include "../../../Theme/A8ColourIds.h"
#include "../../../Theme/A8Fonts.h"

namespace
{
    // as the stock channel columns (ChannelEditor.cpp)
    const auto kTitleHeight { 20 };
    const auto kFirstControlYOffset { 3 };
    const auto kParameterLineHeight { 20 };
    const auto kInterControlYOffset { 3 };
    const auto kGapHeight { 8 };
}

void ExtendedPage::addColumn (juce::String title)
{
    Column column;
    column.titleLabel = std::make_unique<juce::Label> ();
    column.titleLabel->setBorderSize ({ 0, 0, 0, 0 });
    column.titleLabel->setJustificationType (juce::Justification::centred);
    column.titleLabel->setFont (A8Type::sectionHeader ());
    column.titleLabel->setMinimumHorizontalScale (0.75f);
    column.titleLabel->setText (title, juce::NotificationType::dontSendNotification);
    column.titleLabel->setColour (juce::Label::ColourIds::textColourId, findColour (A8Colours::accentText));
    addAndMakeVisible (*column.titleLabel);
    columns.emplace_back (std::move (column));
}

ExtendedControl& ExtendedPage::addControl (ExtendedParameterList::Scope scope, juce::String parameterName, juce::String labelText)
{
    jassert (! columns.empty ());
    const auto* parameter { ExtendedParameterList::findParameter (scope, parameterName) };
    jassert (parameter != nullptr);
    auto control { std::make_unique<ExtendedControl> (*parameter, labelText) };
    addAndMakeVisible (*control);
    auto& addedControl { *control };
    columns.back ().rows.push_back ({ std::move (control) });
    return addedControl;
}

void ExtendedPage::addGap ()
{
    jassert (! columns.empty ());
    columns.back ().rows.push_back ({});
}

void ExtendedPage::forEachControl (std::function<void (ExtendedControl& control)> controlCallback)
{
    for (auto& column : columns)
        for (auto& row : column.rows)
            if (row.control != nullptr)
                controlCallback (*row.control);
}

ExtendedControl* ExtendedPage::findControl (juce::String parameterName)
{
    for (auto& column : columns)
        for (auto& row : column.rows)
            if (row.control != nullptr && row.control->getParameter ().name == parameterName)
                return row.control.get ();
    return nullptr;
}

void ExtendedPage::setColumnTitle (int columnIndex, juce::String title)
{
    columns [static_cast<size_t> (columnIndex)].titleLabel->setText (title, juce::NotificationType::dontSendNotification);
}

void ExtendedPage::setColumnVisible (int columnIndex, bool isVisible)
{
    auto& column { columns [static_cast<size_t> (columnIndex)] };
    column.titleLabel->setVisible (isVisible);
    for (auto& row : column.rows)
        if (row.control != nullptr)
            row.control->setVisible (isVisible);
}

void ExtendedPage::updateLayout ()
{
    resized ();
}

int ExtendedPage::getPreferredHeight () const
{
    auto height { 0 };
    for (const auto& column : columns)
    {
        auto columnHeight { kTitleHeight + kFirstControlYOffset };
        for (const auto& row : column.rows)
            columnHeight += row.control != nullptr ? kParameterLineHeight + kInterControlYOffset : kGapHeight;
        height = std::max (height, columnHeight);
    }
    return height;
}

void ExtendedPage::lookAndFeelChanged ()
{
    juce::Component::lookAndFeelChanged ();
    for (auto& column : columns)
        column.titleLabel->setColour (juce::Label::ColourIds::textColourId, findColour (A8Colours::accentText));
}

void ExtendedPage::resized ()
{
    auto xOffset { 0 };
    for (auto& column : columns)
    {
        auto yOffset { 0 };
        column.titleLabel->setBounds (xOffset, yOffset, ExtendedControl::kWidth, kTitleHeight);
        yOffset += kTitleHeight + kFirstControlYOffset;
        for (auto& row : column.rows)
        {
            if (row.control == nullptr)
            {
                yOffset += kGapHeight;
                continue;
            }
            // a control that is not shown (ie. Speed, for a Time Lock tempo without it) takes no room
            row.control->setBounds (xOffset, yOffset, ExtendedControl::kWidth, kParameterLineHeight);
            if (row.control->isVisible ())
                yOffset += kParameterLineHeight + kInterControlYOffset;
        }
        xOffset += ExtendedControl::kWidth + kColumnGap;
    }
}
