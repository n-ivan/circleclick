#include "core/Application.hpp"

namespace practice {

const Record& Application::libraryRecord() const
{
    int index = menu.selected();
    static const Record empty;
    return index < 0 ? empty : profile.record(songs[index].path);
}

const std::vector<std::string>& Application::collectionSongs() const
{
    if (menu.openedCollection < 0)
        return profile.favouriteSongs();
    return profile.collections()[menu.openedCollection].songs;
}

void Application::updateProgressionRows()
{
    if (menu.page == Page::Stats) {
        menu.progressionRows(menu.progressionTab == Menu::History ? profile.history().size() :
                             menu.progressionTab == Menu::Achievements ? achievements(profile.totals).size() : 0);
    } else if (menu.page == Page::Records) {
        if (menu.progressionTab == Menu::Collections)
            menu.progressionRows(profile.collections().size() + 2);
        else if (menu.progressionTab == Menu::Miis)
            menu.progressionRows(leaderboard.size());
        else {
            const auto& entry = libraryRecord();
            menu.progressionRows(menu.progressionTab == Menu::MyScores ? entry.top.size() : entry.byMods.size());
        }
    } else if (menu.page == Page::Collection) {
        menu.progressionRows(menu.collectionActions() + collectionSongs().size());
    }
}

void Application::editProgression(Action action)
{
    const auto& lists = profile.collections();
    int index = menu.openedCollection;
    switch (action) {
    case Action::OpenCollection:
        menu.openCollection(menu.progressionRow - 2);
        return;
    case Action::BrowseCollection:
        menu.filter = Filter::All;
        menu.collectionFilter.clear();
        menu.query.clear();
        if (menu.page == Page::Collection) {
            if (index < 0)
                menu.filter = Filter::Favourites;
            else
                menu.collectionFilter = lists[index].name;
        }
        menu.show(Page::Library);
        menu.refresh(songs, profile);
        return;
    case Action::NewCollection:
    case Action::RenameCollection: {
        bool creating = action == Action::NewCollection;
        if (creating && lists.size() >= Profile::collectionLimit) {
            progressionMessage = "Collection limit reached";
            return;
        }
        std::string oldName = creating ? std::string{} : lists[index].name;
        SwkbdState keyboard;
        swkbdInit(&keyboard, SWKBD_TYPE_QWERTY, 2, Profile::collectionNameLimit);
        swkbdSetValidation(&keyboard, SWKBD_NOTEMPTY_NOTBLANK, 0, 0);
        swkbdSetHintText(&keyboard, "Collection name");
        swkbdSetInitialText(&keyboard, oldName.c_str());
        char name[Profile::collectionNameLimit * 4 + 1]{};
        music.pause(true);
        auto answer = swkbdInputText(&keyboard, name, sizeof(name));
        music.pause(controls.menuMusicPaused);
        waitForLift = true;
        if (answer != SWKBD_BUTTON_CONFIRM)
            return;
        bool changed = creating ? profile.createCollection(name) : profile.renameCollection(index, name);
        if (!changed) {
            progressionMessage = "Use a unique name of up to 28 characters";
            return;
        }
        if (creating)
            menu.openCollection(lists.size() - 1);
        else if (menu.collectionFilter == oldName)
            menu.collectionFilter = lists[index].name;
        break;
    }
    case Action::DeleteCollection:
        if (menu.collectionFilter == lists[index].name)
            menu.collectionFilter.clear();
        profile.deleteCollection(index);
        menu.returnToCollections();
        break;
    case Action::ToggleCollectionSong:
    case Action::RemoveCollectionSong: {
        int map = menu.selected();
        bool remove = action == Action::RemoveCollectionSong;
        if (!remove && map < 0) {
            progressionMessage = "Select a song in the Library first";
            return;
        }
        // Copy because removing membership can invalidate the string in the list.
        std::string path = remove ? collectionSongs()[menu.progressionRow - menu.collectionActions()] : songs[map].audio;
        bool changed = index < 0 ? profile.toggleFavourite(path) : profile.toggleCollectionSong(index, path);
        if (!changed) {
            progressionMessage = "This song could not be added";
            return;
        }
        break;
    }
    default:
        return;
    }
    progressionMessage = nullptr;
    saveProfile();
}

}
