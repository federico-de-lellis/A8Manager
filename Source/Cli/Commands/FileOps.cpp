#include "FileOps.h"
#include <sys/mount.h>

namespace Cli
{
    namespace FileOps
    {
        namespace
        {
            std::function<bool (juce::File)>& getTrashHandler ()
            {
                static std::function<bool (juce::File)> trashHandler { [] (juce::File file) { return file.moveToTrash (); } };
                return trashHandler;
            }
        }

        bool moveToTrash (juce::File file)
        {
            return getTrashHandler () (file);
        }

        void setTrashHandler (std::function<bool (juce::File)> trashHandler)
        {
            getTrashHandler () = trashHandler;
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

        void removeAppleDoubleFiles (const CommandResult& result)
        {
            if (! result.isOk () || result.dryRun)
                return;
            for (const auto& fileChange : result.changes)
                if (fileChange.action != "trashed" && fileChange.action != "deleted")
                    removeAppleDoubleFile (juce::File (fileChange.file));
        }

        juce::String copyFileData (juce::File source, juce::File destination)
        {
            if (destination.exists ())
                return destination.getFullPathName () + " already exists";

            juce::FileInputStream inputStream (source);
            if (! inputStream.openedOk ())
                return "could not read " + source.getFullPathName ();

            {
                juce::FileOutputStream outputStream (destination);
                if (! outputStream.openedOk ())
                    return "could not create " + destination.getFullPathName ();
                const auto numWritten { outputStream.writeFromInputStream (inputStream, -1) };
                outputStream.flush ();
                if (numWritten != source.getSize () || outputStream.getStatus ().failed ())
                {
                    destination.deleteFile ();
                    return "could not write " + destination.getFullPathName ();
                }
            }

            if (destination.getSize () != source.getSize ())
            {
                destination.deleteFile ();
                return "the copy of " + source.getFullPathName () + " is incomplete";
            }
            return {};
        }

        bool haveSameContents (juce::File first, juce::File second)
        {
            if (! first.existsAsFile () || ! second.existsAsFile () || first.getSize () != second.getSize ())
                return false;
            juce::FileInputStream firstStream (first);
            juce::FileInputStream secondStream (second);
            if (! firstStream.openedOk () || ! secondStream.openedOk ())
                return false;
            juce::HeapBlock<char> firstBuffer (65536);
            juce::HeapBlock<char> secondBuffer (65536);
            while (! firstStream.isExhausted ())
            {
                const auto numRead { firstStream.read (firstBuffer, 65536) };
                if (numRead <= 0 || secondStream.read (secondBuffer, numRead) != numRead)
                    return false;
                if (std::memcmp (firstBuffer, secondBuffer, static_cast<size_t> (numRead)) != 0)
                    return false;
            }
            return true;
        }
    }
}
