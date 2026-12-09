#include "DirectoryScan.h"
#include "oolib/Directory/DirectoryDataProperties.h"
#include <filesystem>
#if JUCE_MAC
 #include <sys/mount.h>
#endif

namespace DirectoryScan
{
    namespace
    {
        // std::filesystem, not juce::RangedDirectoryIterator: on macOS JUCE lists folders through NSFileManager, which
        // leaves out AppleDouble ._ files, and those are exactly what has to be found on a card
        juce::Array<juce::File> getSortedChildren (juce::File folder, int whatToLookFor)
        {
            juce::Array<juce::File> children;
            std::error_code errorCode;
            for (const auto& entry : std::filesystem::directory_iterator (std::filesystem::path (folder.getFullPathName ().toStdString ()), errorCode))
            {
                const auto isDirectory { entry.is_directory (errorCode) && ! entry.is_symlink (errorCode) };
                if ((isDirectory && (whatToLookFor & juce::File::findDirectories) != 0) || (! isDirectory && (whatToLookFor & juce::File::findFiles) != 0))
                    children.add (juce::File (juce::String (juce::CharPointer_UTF8 (entry.path ().string ().c_str ()))));
            }
            std::sort (children.begin (), children.end (), [] (const juce::File& first, const juce::File& second)
            {
                return first.getFileName ().compareNatural (second.getFileName ()) < 0;
            });
            return children;
        }
    }

    juce::Array<juce::File> listFolder (juce::File folder, int whatToLookFor)
    {
        return getSortedChildren (folder, whatToLookFor);
    }

    juce::ValueTree buildFolderTree (juce::File folder)
    {
        auto folderVT { FolderProperties::create (folder.getFullPathName (), folder.getCreationTime ().toMilliseconds (), folder.getLastModificationTime ().toMilliseconds ()) };
        for (const auto& childFolder : getSortedChildren (folder, juce::File::findDirectories))
        {
            if (childFolder.getFileName ().startsWithChar ('.'))
                folderVT.appendChild (FolderProperties::create (childFolder.getFullPathName (), childFolder.getCreationTime ().toMilliseconds (),
                                                                childFolder.getLastModificationTime ().toMilliseconds ()), nullptr);
            else
                folderVT.appendChild (buildFolderTree (childFolder), nullptr);
        }
        for (const auto& file : getSortedChildren (folder, juce::File::findFiles))
            folderVT.appendChild (FileProperties::create (file.getFullPathName (), file.getCreationTime ().toMilliseconds (), file.getLastModificationTime ().toMilliseconds (), 0), nullptr);
        return folderVT;
    }

    bool isMacMetadata (juce::File file)
    {
        const auto name { file.getFileName () };
        static const juce::StringArray metadataNames { ".DS_Store", ".Spotlight-V100", ".fseventsd", ".Trashes", ".TemporaryItems", ".DocumentRevisions-V100", ".apdisk", ".VolumeIcon.icns" };
        return name.startsWith ("._") || metadataNames.contains (name);
    }

    juce::Array<juce::File> findMacMetadata (juce::File folder)
    {
        juce::Array<juce::File> metadata;
        for (const auto& child : getSortedChildren (folder, juce::File::findFilesAndDirectories))
        {
            if (isMacMetadata (child))
                metadata.add (child);
            else if (child.isDirectory () && ! child.getFileName ().startsWithChar ('.'))
                metadata.addArray (findMacMetadata (child));
        }
        return metadata;
    }

    bool storesAttributesInAppleDoubleFiles (juce::File file)
    {
       #if JUCE_MAC
        struct statfs fileSystemInfo;
        const auto path { (file.exists () ? file : file.getParentDirectory ()).getFullPathName () };
        if (statfs (path.toRawUTF8 (), &fileSystemInfo) != 0)
            return false;
        const juce::String fileSystemType { fileSystemInfo.f_fstypename };
        return fileSystemType.equalsIgnoreCase ("msdos") || fileSystemType.equalsIgnoreCase ("exfat");
       #else
        juce::ignoreUnused (file);
        return false;
       #endif
    }

    void removeAppleDoubleFile (juce::File file)
    {
        if (file.getFileName ().startsWith ("._") || ! storesAttributesInAppleDoubleFiles (file))
            return;
        if (const auto appleDoubleFile { file.getSiblingFile ("._" + file.getFileName ()) }; appleDoubleFile.existsAsFile ())
            appleDoubleFile.deleteFile ();
    }
}
