#include "Trash.h"

namespace Trash
{
    namespace
    {
        std::function<bool (juce::File)>& getHandler ()
        {
            static std::function<bool (juce::File)> trashHandler { [] (juce::File file) { return file.moveToTrash (); } };
            return trashHandler;
        }
    }

    bool moveToTrash (juce::File file)
    {
        return getHandler () (file);
    }

    void setHandler (std::function<bool (juce::File)> trashHandler)
    {
        getHandler () = trashHandler;
    }
}
