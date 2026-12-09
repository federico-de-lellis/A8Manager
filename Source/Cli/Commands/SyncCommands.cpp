#include "SyncCommands.h"
#include "Assimil8or/DirectoryScan.h"
#include "FileOps.h"
#include "Assimil8or/FileTypeHelpers.h"

namespace Cli
{
    namespace SyncCommands
    {
        namespace
        {
            // the files under root that are synced, by their relative path in lower case (cards are not case sensitive).
            // hidden (dot) files and folders are never synced
            struct Listing
            {
                std::map<juce::String, juce::File> files;
                std::map<juce::String, juce::File> folders;
            };

            void listRecursively (juce::File root, juce::File folder, Listing& listing)
            {
                for (const auto& child : DirectoryScan::listFolder (folder, juce::File::findFilesAndDirectories))
                {
                    if (child.getFileName ().startsWithChar ('.'))
                        continue;
                    const auto relativePath { child.getRelativePathFrom (root) };
                    if (child.isDirectory ())
                    {
                        listing.folders [relativePath.toLowerCase ()] = child;
                        listRecursively (root, child, listing);
                    }
                    else
                    {
                        listing.files [relativePath.toLowerCase ()] = child;
                    }
                }
            }

            Listing list (juce::File root)
            {
                Listing listing;
                listRecursively (root, root, listing);
                return listing;
            }

            // the module's software and preferences, and the extended firmware's extension, at the root of the card. a
            // local folder rarely has them, and the card does not start without them, so they are never extra files
            bool isCardSystemFile (juce::File card, juce::File file)
            {
                return file.getParentDirectory () == card &&
                       (FileTypeHelpers::isSoftwareFile (file) || FileTypeHelpers::isPreferencesFile (file) || FileTypeHelpers::isFirmwareExtensionFile (file));
            }

            juce::var toVarList (const juce::StringArray& strings)
            {
                juce::Array<juce::var> list;
                for (const auto& string : strings)
                    list.add (string);
                return list;
            }

            struct Plan
            {
                juce::StringArray newFiles;       // relative paths, as in the source
                juce::StringArray changedFiles;
                juce::StringArray extraFiles;     // relative paths, as on the card
                juce::StringArray extraFolders;
                int numUnchanged { 0 };
                juce::int64 bytesToCopy { 0 };
            };

            CommandResult checkArgs (const juce::String& commandName, const SyncArgs& args)
            {
                auto refuse = [&commandName] (const juce::String& message) { return CommandResult::failure (commandName, ErrorCode::refused, message); };
                if (! args.source.isDirectory ())
                    return CommandResult::failure (commandName, ErrorCode::notFound, "folder not found: " + args.source.getFullPathName ());
                if (! args.destination.isDirectory ())
                    return CommandResult::failure (commandName, ErrorCode::notFound, "card not found: " + args.destination.getFullPathName () + ". is it mounted?");
                if (! args.allowAnyDestination && ! args.destination.getFullPathName ().startsWith ("/Volumes/"))
                    return refuse ("the destination is not under /Volumes, so it does not look like a card. use --allow-any-dest to sync to " + args.destination.getFullPathName ());
                if (args.destination == args.source || args.destination.isAChildOf (args.source) || args.source.isAChildOf (args.destination))
                    return refuse ("the local folder and the card must not contain one another");
                const auto backupFolder { args.backupFolder != juce::File () ? args.backupFolder : getDefaultBackupFolder () };
                if (args.backup && (backupFolder == args.destination || backupFolder.isAChildOf (args.destination) || backupFolder == args.source || backupFolder.isAChildOf (args.source)))
                    return refuse ("the backup folder must not be on the card or in the local folder");
                return CommandResult::success (commandName, {});
            }

            Plan makePlan (const SyncArgs& args)
            {
                Plan plan;
                const auto sourceListing { list (args.source) };
                const auto destinationListing { list (args.destination) };
                for (const auto& [key, sourceFile] : sourceListing.files)
                {
                    const auto relativePath { sourceFile.getRelativePathFrom (args.source) };
                    const auto destination { destinationListing.files.find (key) };
                    if (destination == destinationListing.files.end ())
                    {
                        plan.newFiles.add (relativePath);
                        plan.bytesToCopy += sourceFile.getSize ();
                    }
                    else if (destination->second.getFileName () != sourceFile.getFileName () || ! FileOps::haveSameContents (sourceFile, destination->second))
                    {
                        plan.changedFiles.add (relativePath);
                        plan.bytesToCopy += sourceFile.getSize ();
                    }
                    else
                    {
                        ++plan.numUnchanged;
                    }
                }
                for (const auto& [key, destinationFile] : destinationListing.files)
                    if (sourceListing.files.count (key) == 0 && ! isCardSystemFile (args.destination, destinationFile))
                        plan.extraFiles.add (destinationFile.getRelativePathFrom (args.destination));
                for (const auto& [key, destinationFolder] : destinationListing.folders)
                    if (sourceListing.folders.count (key) == 0)
                        plan.extraFolders.add (destinationFolder.getRelativePathFrom (args.destination));
                return plan;
            }

            juce::var describePlan (const SyncArgs& args, const Plan& plan)
            {
                return VarObject ().set ("source", args.source.getFullPathName ())
                                   .set ("destination", args.destination.getFullPathName ())
                                   .set ("summary", VarObject ().set ("new", plan.newFiles.size ())
                                                                .set ("changed", plan.changedFiles.size ())
                                                                .set ("unchanged", plan.numUnchanged)
                                                                .set ("extraOnCard", plan.extraFiles.size ())
                                                                .set ("bytesToCopy", plan.bytesToCopy)
                                                                .set ("deleteExtra", args.deleteExtra))
                                   .set ("newFiles", toVarList (plan.newFiles))
                                   .set ("changedFiles", toVarList (plan.changedFiles))
                                   .set ("extraFiles", toVarList (plan.extraFiles));
            }

            FileChange makeFileChange (juce::File file, const juce::String& action, juce::File from = {})
            {
                FileChange fileChange;
                fileChange.file = file.getFullPathName ();
                fileChange.action = action;
                if (from != juce::File ())
                    fileChange.from = from.getFullPathName ();
                return fileChange;
            }

            // copies the card's synced files into a new dated folder, and checks the copy
            juce::String backUp (const SyncArgs& args, juce::File& backupFolderUsed)
            {
                const auto backupRoot { args.backupFolder != juce::File () ? args.backupFolder : getDefaultBackupFolder () };
                const auto name { args.destination.getFileName ().isEmpty () ? juce::String ("card") : args.destination.getFileName () };
                backupFolderUsed = backupRoot.getNonexistentChildFile (name + "-" + juce::Time::getCurrentTime ().formatted ("%Y%m%d-%H%M%S"), "", false);
                if (! backupFolderUsed.createDirectory ().wasOk ())
                    return "could not create the backup folder " + backupFolderUsed.getFullPathName ();
                const auto cardListing { list (args.destination) };
                for (const auto& [key, folder] : cardListing.folders)
                    if (! backupFolderUsed.getChildFile (folder.getRelativePathFrom (args.destination)).createDirectory ().wasOk ())
                        return "could not create a folder in the backup";
                for (const auto& [key, file] : cardListing.files)
                {
                    if (args.onProgress != nullptr)
                        args.onProgress ("backing up " + file.getRelativePathFrom (args.destination));
                    if (const auto copyError { FileOps::copyFileData (file, backupFolderUsed.getChildFile (file.getRelativePathFrom (args.destination))) }; copyError.isNotEmpty ())
                        return "the backup failed: " + copyError;
                }
                const auto backupListing { list (backupFolderUsed) };
                if (backupListing.files.size () != cardListing.files.size ())
                    return "the backup is incomplete: " + juce::String (static_cast<int> (backupListing.files.size ())) + " of " + juce::String (static_cast<int> (cardListing.files.size ())) + " files";
                return {};
            }

            // copies through a temporary file next to the destination, so an interrupted copy never leaves a partial sample
            juce::String copyToCard (juce::File source, juce::File destination)
            {
                const auto temporaryFile { destination.getSiblingFile (destination.getFileName () + ".a8sync") };
                temporaryFile.deleteFile ();
                if (const auto copyError { FileOps::copyFileData (source, temporaryFile) }; copyError.isNotEmpty ())
                    return copyError;
                if (destination.exists () && ! destination.deleteFile ())
                {
                    temporaryFile.deleteFile ();
                    FileOps::removeAppleDoubleFile (temporaryFile);
                    return "could not replace " + destination.getFullPathName ();
                }
                if (! temporaryFile.moveFileTo (destination) || destination.getSize () != source.getSize ())
                    return "could not write " + destination.getFullPathName ();
                return {};
            }
        }

        juce::File getDefaultBackupFolder ()
        {
            return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("A8Manager Backups");
        }

        CommandResult plan (const SyncArgs& args)
        {
            const juce::String commandName { "sync" };
            if (const auto check { checkArgs (commandName, args) }; ! check.isOk ())
                return check;
            return CommandResult::success (commandName, describePlan (args, makePlan (args)));
        }

        CommandResult sync (const SyncArgs& args)
        {
            const juce::String commandName { "sync" };
            if (const auto check { checkArgs (commandName, args) }; ! check.isOk ())
                return check;

            const auto syncPlan { makePlan (args) };
            auto result { CommandResult::success (commandName, describePlan (args, syncPlan)) };
            const auto hasCardChanges { ! syncPlan.newFiles.isEmpty () || ! syncPlan.changedFiles.isEmpty () || (args.deleteExtra && (! syncPlan.extraFiles.isEmpty () || ! syncPlan.extraFolders.isEmpty ())) };

            // the backup comes before anything on the card changes. if it fails, the card is not touched
            juce::File backupFolderUsed;
            if (hasCardChanges && args.backup && ! args.dryRun)
            {
                if (const auto backupError { backUp (args, backupFolderUsed) }; backupError.isNotEmpty ())
                    return CommandResult::failure (commandName, ErrorCode::ioFailure, backupError + ". nothing on the card was changed",
                                                   VarObject ().set ("backup", backupFolderUsed.getFullPathName ()));
            }

            // folders are created one level at a time, so each new one can have its ._ file removed
            std::function<bool (juce::File)> createFolderOnCard = [&createFolderOnCard] (juce::File folder) -> bool
            {
                if (folder.isDirectory ())
                    return true;
                if (! createFolderOnCard (folder.getParentDirectory ()) || ! folder.createDirectory ().wasOk ())
                    return false;
                FileOps::removeAppleDoubleFile (folder);
                return true;
            };
            auto copyFiles = [&] (const juce::StringArray& relativePaths, const juce::String& action) -> juce::String
            {
                for (const auto& relativePath : relativePaths)
                {
                    const auto sourceFile { args.source.getChildFile (relativePath) };
                    const auto destinationFile { args.destination.getChildFile (relativePath) };
                    if (! args.dryRun)
                    {
                        if (args.onProgress != nullptr)
                            args.onProgress ("copying " + relativePath);
                        if (! createFolderOnCard (destinationFile.getParentDirectory ()))
                            return "could not create " + destinationFile.getParentDirectory ().getFullPathName ();
                        if (const auto copyError { copyToCard (sourceFile, destinationFile) }; copyError.isNotEmpty ())
                            return copyError;
                        FileOps::removeAppleDoubleFile (destinationFile);
                    }
                    result.changes.push_back (makeFileChange (destinationFile, action));
                }
                return {};
            };
            auto copyError { copyFiles (syncPlan.newFiles, "copied") };
            if (copyError.isEmpty ())
                copyError = copyFiles (syncPlan.changedFiles, "replaced");
            if (copyError.isNotEmpty ())
                return CommandResult::failure (commandName, ErrorCode::ioFailure, copyError + (backupFolderUsed == juce::File () ? juce::String ()
                                               : ". the card's previous contents are in " + backupFolderUsed.getFullPathName ()));

            if (args.deleteExtra)
            {
                for (const auto& relativePath : syncPlan.extraFiles)
                {
                    const auto extraFile { args.destination.getChildFile (relativePath) };
                    if (! args.dryRun && ! extraFile.deleteFile ())
                    {
                        result.warnings.add ("could not delete " + extraFile.getFullPathName ());
                        continue;
                    }
                    result.changes.push_back (makeFileChange (extraFile, "deleted"));
                }
                // folders that are now empty, the deepest first
                auto extraFolders { syncPlan.extraFolders };
                extraFolders.sort (true);
                for (auto folderIndex { extraFolders.size () - 1 }; folderIndex >= 0; --folderIndex)
                {
                    const auto extraFolder { args.destination.getChildFile (extraFolders [folderIndex]) };
                    if (args.dryRun || (DirectoryScan::listFolder (extraFolder, juce::File::findFilesAndDirectories).isEmpty () && extraFolder.deleteFile ()))
                        result.changes.push_back (makeFileChange (extraFolder, "deleted"));
                }
            }
            else if (! syncPlan.extraFiles.isEmpty ())
            {
                result.warnings.add (juce::String (syncPlan.extraFiles.size ()) + " file(s) on the card are not in the local folder. they were left alone; --delete removes them");
            }

            // every file and folder written above had its ._ file removed. anything left was there before, or made by something else
            juce::Array<juce::var> metadataList;
            for (const auto& metadataFile : DirectoryScan::findMacMetadata (args.destination))
            {
                if (args.cleanMacMetadata)
                {
                    if (! args.dryRun && ! (metadataFile.isDirectory () ? metadataFile.deleteRecursively () : metadataFile.deleteFile ()))
                        result.warnings.add ("could not delete " + metadataFile.getFullPathName ());
                    else
                        result.changes.push_back (makeFileChange (metadataFile, "deleted"));
                    continue;
                }
                metadataList.add (metadataFile.getFullPathName ());
            }
            if (! metadataList.isEmpty ())
                result.warnings.add (juce::String (metadataList.size ()) + " macOS metadata file(s) on the card. --clean-macos (or 'a8cli clean-macos') removes them");
            if (args.preventIndexing)
            {
                if (const auto neverIndexFile { args.destination.getChildFile (".metadata_never_index") }; ! neverIndexFile.exists ())
                {
                    if (! args.dryRun && ! neverIndexFile.create ().wasOk ())
                    {
                        result.warnings.add ("could not create " + neverIndexFile.getFullPathName ());
                    }
                    else
                    {
                        if (! args.dryRun)
                            FileOps::removeAppleDoubleFile (neverIndexFile);
                        result.changes.push_back (makeFileChange (neverIndexFile, "created"));
                    }
                }
            }

            if (auto dataObject { result.data.getDynamicObject () }; dataObject != nullptr)
            {
                dataObject->setProperty ("backup", backupFolderUsed == juce::File () ? juce::var () : juce::var (backupFolderUsed.getFullPathName ()));
                dataObject->setProperty ("macosMetadata", metadataList);
            }
            return result;
        }
    }
}
