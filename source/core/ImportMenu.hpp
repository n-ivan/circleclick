#pragma once

#include "core/Menu.hpp"
#include "storage/Import.hpp"
#include <3ds.h>

namespace practice {

struct Canvas;

class ImportMenu {
public:
    ~ImportMenu();
    void open();
    bool active() const { return screen != Screen::Closed; }
    bool update(Button button, bool tapped, int x, int y);
    void draw(const Canvas& canvas) const;

private:
    enum class Screen { Closed, Options, Running, Results };
    Screen screen = Screen::Closed;
    Import::Options options{true, true};
    Import::ArchiveList archives;
    Import::Progress progress;
    Import::Result result;
    std::vector<std::string> reports;
    Thread worker = nullptr;
    int focus = 0;
    int choice = 0;
    int first = 0;
    int current = 0;
    int end = 0;
    int imported = 0;
    int skipped = 0;
    int failed = 0;
    bool skinAdded = false;

    void startFile();
    bool poll();
    void cancel();
};

}
