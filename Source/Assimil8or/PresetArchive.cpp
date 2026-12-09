#include "PresetArchive.h"
#include "Assimil8orPreset.h"

namespace PresetArchive
{
    void exportArchive (juce::File archiveFile, juce::ValueTree presetPropertiesVT, const std::set<juce::File>& sampleFiles)
    {
        // create temp folder to hold temp preset file
        auto tempFolder { archiveFile.getParentDirectory ().getChildFile ("temp_" + juce::String::toHexString (juce::Random::getSystemRandom ().nextInt ())) };
        tempFolder.createDirectory ();

        // write out temp preset file
        Assimil8orPreset assimil8orPreset;
        auto presetFile { tempFolder.getChildFile (archiveFile.getFileNameWithoutExtension () + (".yml")) };
        assimil8orPreset.write (presetFile, presetPropertiesVT);

        juce::ZipFile::Builder exportContainerBuilder;
        // add preset file to zip file
        exportContainerBuilder.addFile (presetFile, 9);
        // add samples to zip file
        for (auto& sampleFile : sampleFiles)
            exportContainerBuilder.addFile (sampleFile, 9);

        // write out zip file
        {
            auto outputStream { archiveFile.createOutputStream () };
            exportContainerBuilder.writeToStream (*outputStream, nullptr);
        }
        // clean up temp folder
        tempFolder.deleteRecursively ();
    }

    void importArchive (juce::File archiveFile, juce::File sampleFolder, bool overwriteExistingFiles, std::function<void (juce::ValueTree presetPropertiesVT)> onPreset)
    {
        juce::ZipFile importContainerReader (archiveFile);

        for (auto curEntryIndex { 0 }; curEntryIndex < importContainerReader.getNumEntries (); ++curEntryIndex)
        {
            auto entry { importContainerReader.getEntry (curEntryIndex) };
            if (entry->filename.endsWithIgnoreCase (".yml"))
            {
                auto tempFolder { sampleFolder.getChildFile ("temp_" + juce::String::toHexString (juce::Random::getSystemRandom ().nextInt ())) };
                tempFolder.createDirectory ();

                // extract the preset file into the temp folder and read it
                importContainerReader.uncompressEntry (curEntryIndex, tempFolder, true);
                auto tempPresetFile { tempFolder.getChildFile (entry->filename) };
                juce::StringArray fileContents;
                tempPresetFile.readLines (fileContents);
                // TODO - check for import errors and handle accordingly
                Assimil8orPreset assimil8orPreset;
                assimil8orPreset.parse (fileContents);
                onPreset (assimil8orPreset.getPresetVT ());

                tempFolder.deleteRecursively ();
            }
            else
            {
                // extract this file into the sample folder
                importContainerReader.uncompressEntry (curEntryIndex, sampleFolder, overwriteExistingFiles);
            }
        }
    }

    ImportCheck checkImport (juce::File archiveFile, juce::File sampleFolder)
    {
        ImportCheck importCheck;
        juce::ZipFile archive (archiveFile);
        for (auto entryIndex { 0 }; entryIndex < archive.getNumEntries (); ++entryIndex)
        {
            const auto entryName { archive.getEntry (entryIndex)->filename };
            if (entryName.endsWithIgnoreCase (".yml"))
            {
                ++importCheck.numPresets;
                continue;
            }
            if (entryName.containsAnyOf ("/\\") || entryName.contains ("..") || entryName.isEmpty ())
            {
                importCheck.entriesNotFileNames.add (entryName);
                continue;
            }
            const auto destinationFile { sampleFolder.getChildFile (entryName) };
            if (! destinationFile.exists ())
            {
                importCheck.samplesToExtract.add (entryName);
                continue;
            }
            std::unique_ptr<juce::InputStream> entryStream { archive.createStreamForEntry (entryIndex) };
            juce::FileInputStream existingStream (destinationFile);
            juce::MemoryBlock entryData;
            juce::MemoryBlock existingData;
            if (entryStream != nullptr)
                entryStream->readIntoMemoryBlock (entryData);
            if (existingStream.openedOk ())
                existingStream.readIntoMemoryBlock (existingData);
            if (entryStream == nullptr || entryData != existingData)
                importCheck.samplesThatDiffer.add (entryName);
            else
                importCheck.samplesAlreadyThere.add (entryName);
        }
        return importCheck;
    }
}
