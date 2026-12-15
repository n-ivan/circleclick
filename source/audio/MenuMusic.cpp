#include "audio/MenuMusic.hpp"
#include "core/Menu.hpp"

namespace practice {

void MenuMusic::update(Menu& menu, const std::vector<Beatmap>& songs, bool paused, MenuStream& stream)
{
    if (menu.groups.empty())
        return;
    bool library = menu.page == Page::Library;
    bool changed = song != menu.song || (preview && !library);
    bool ended = active && !changed && !paused && stream.finishedPlaying();
    if (changed || ended) {
        if (ended && !library)
            menu.move(1);
        draining = draining || active;
        active = false;
        song = menu.song;
        preview = library;
        delay = ended ? 30 : (library ? 20 : 0);
    }
    if (draining) {
        if (!stream.tryStop())
            return;
        draining = false;
    }
    if (paused || active)
        return;
    if (delay > 0 && --delay)
        return;
    stream.play(songs[menu.selected()], preview);
    active = true;
}

}
