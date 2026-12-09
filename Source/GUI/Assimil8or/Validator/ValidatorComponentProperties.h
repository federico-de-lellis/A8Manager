#pragma once

#include <JuceHeader.h>
#include "oolib/ValueTree/ValueTreeWrapper.h"

class ValidatorComponentProperties : public ValueTreeWrapper<ValidatorComponentProperties>
{
public:
    ValidatorComponentProperties () noexcept : ValueTreeWrapper<ValidatorComponentProperties> (ValidatorComponentTypeId)
    {
    }
    ValidatorComponentProperties (juce::ValueTree vt, WrapperType wrapperType, EnableCallbacks shouldEnableCallbacks) noexcept
        : ValueTreeWrapper<ValidatorComponentProperties> (ValidatorComponentTypeId, vt, wrapperType, shouldEnableCallbacks)
    {
    }

    void setViewInfo (bool shouldView, bool includeSelfCallback);
    void setViewWarning (bool shouldView, bool includeSelfCallback);
    void setViewError (bool shouldView, bool includeSelfCallback);
    void enableConvertAll (bool enabled, bool includeSelfCallback);
    void enableLocateAll (bool enabled, bool includeSelfCallback);
    void enableRenameAll (bool enabled, bool includeSelfCallback);
    void enableCleanMacMetadata (bool enabled, bool includeSelfCallback);
    void triggerConvertAll (bool includeSelfCallback);
    void triggerLocateAll (bool includeSelfCallback);
    void triggerRenameAll (bool includeSelfCallback);
    void triggerCleanMacMetadata (bool includeSelfCallback);

    bool getViewInfo ();
    bool getViewWarning ();
    bool getViewError ();
    bool getEnabledRenameAll ();
    bool getEnabledLocateAll ();
    bool getEnabledConvertAll ();
    bool getEnabledCleanMacMetadata ();

    std::function<void (bool shouldFilter)> onViewInfoChange;
    std::function<void (bool shouldFilter)> onViewWarningChange;
    std::function<void (bool shouldFilter)> onViewErrorChange;
    std::function<void (bool enabled)> onEnableConvertAllChange;
    std::function<void (bool enabled)> onEnableLocateAllChange;
    std::function<void (bool enabled)> onEnableRenameAllChange;
    std::function<void (bool enabled)> onEnableCleanMacMetadataChange;
    std::function<void ()> onConvertAllTrigger;
    std::function<void ()> onLocateAllTrigger;
    std::function<void ()> onRenameAllTrigger;
    std::function<void ()> onCleanMacMetadataTrigger;

    static inline const juce::Identifier ValidatorComponentTypeId { "ValidatorComponent" };
    static inline const juce::Identifier ViewInfoPropertyId         { "viewInfo" };
    static inline const juce::Identifier ViewWarningPropertyId      { "viewWarning" };
    static inline const juce::Identifier ViewErrorPropertyId        { "viewError" };
    static inline const juce::Identifier EnableConvertAllPropertyId { "enableConvertAll" };
    static inline const juce::Identifier EnableLocateAllPropertyId  { "enableLocateAll" };
    static inline const juce::Identifier EnableRenameAllPropertyId  { "enableRenameAll" };
    static inline const juce::Identifier EnableCleanMacMetadataPropertyId { "enableCleanMacMetadata" };
    static inline const juce::Identifier ConvertAllPropertyId       { "convertAll" };
    static inline const juce::Identifier LocateAllPropertyId        { "locateAll" };
    static inline const juce::Identifier RenameAllPropertyId        { "renameAll" };
    static inline const juce::Identifier CleanMacMetadataPropertyId { "cleanMacMetadata" };

    void initValueTree ();
    void processValueTree () {}

private:
    void valueTreePropertyChanged (juce::ValueTree& vt, const juce::Identifier& property) override;
};
