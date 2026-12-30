// PS5-style Game Library: its icon and title, the Games and Apps tabs, a count and a sort, and a grid of square covers.
// Ported from Orbita (GPL-3.0).
#pragma once
#include <map>
#include <set>
#include <algorithm>
#include "details.h"
#include "rtl.h"
#include "library_icon.h"
#define LIB_ID "L:" // the last tile of the home row
#define LIB_SORT "/user/data/ifps5_library.txt"
// the grid, as the PS5 shows it on a 1920x1080 screen: five square covers across, and a third row cut by the bottom edge
#define LIB_COLS 5
#define LIB_ROWS 3
#define LIB_COVER 296
#define LIB_PITCH 320
#define LIB_X 172
#define LIB_Y 300
static uint32_t *libraryIcon(); // the picture of the title, at the end of this file

struct Library {
    int section = 1, zone = 1, cell = 0, top = 0, row = 0; // section: 1 Games, 2 Apps; zone: 0 tabs, 1 covers, 2 count and sort, 3 sort list, 4 launch question
    std::string ask, askName;                              // the title the question is about
    int sort[3] = {0, 0, 0};                               // per section: recent, A-Z, Z-A, size
    std::map<std::string, uint64_t> sizes;
    std::vector<const ui::Game *> list; // what items() built last
    int listed = -1;                    // section * 4 + sort of "list"; -1: build again
    void changed() { listed = -1; }     // the installed titles moved or changed

    static const char *sortName(int i) {
        return i == 0 ? tr("Recent", "Недавние") : i == 1 ? tr("Name A-Z", "Название А-Я")
             : i == 2 ? tr("Name Z-A", "Название Я-А") : tr("Size", "Размер");
    }
    static std::string key(const std::string &s) { // ignores case, both Latin and Cyrillic
        std::string out;
        for (size_t p = 0; p < s.size();) {
            unsigned c = rtl::utf8(s, p);
            if (c >= 'A' && c <= 'Z') c += 32;
            else if (c >= 0x410 && c <= 0x42f) c += 32;
            else if (c == 0x401 || c == 0x451) c = 0x435;
            out += (char)(c >> 8), out += (char)c;
        }
        return out;
    }
    void open(int tab) {
        FILE *f = fopen(LIB_SORT, "r");
        if (f) {
            if (fscanf(f, "%d %d %d", &sort[0], &sort[1], &sort[2]) != 3) sort[0] = sort[1] = sort[2] = 0;
            fclose(f);
        }
        for (int &s : sort) s = s < 0 || s > 3 ? 0 : s;
        section = tab ? 2 : 1, zone = 1, cell = top = 0, sizes.clear(), changed();
    }
    const std::vector<const ui::Game *> &items(const std::vector<ui::Game> &all, const std::set<std::string> &apps) {
        const int how = sort[section];
        if (listed == section * 4 + how) return list;
        listed = section * 4 + how;
        list.clear(); // "all" is already newest first
        for (auto &g : all)
            if ((apps.count(g.id) != 0) == (section == 2)) list.push_back(&g);
        if (!how) return list;
        // every key is made once, not once per comparison
        std::vector<std::pair<std::string, const ui::Game *>> named;
        std::vector<std::pair<uint64_t, const ui::Game *>> sized;
        for (auto *g : list) {
            if (how != 3) { named.push_back({key(g->name), g}); continue; }
            if (!sizes.count(g->id)) {
                std::string root = g->meta.find("external") != std::string::npos ? "/mnt/ext0/user/" : "/user/";
                sizes[g->id] = fileSize(root + "app/" + g->id + "/app.pkg") + fileSize(root + "patch/" + g->id + "/patch.pkg");
            }
            sized.push_back({sizes[g->id], g});
        }
        std::stable_sort(named.begin(), named.end(), [how](const std::pair<std::string, const ui::Game *> &a,
                                                           const std::pair<std::string, const ui::Game *> &b) {
            return how == 1 ? a.first < b.first : b.first < a.first;
        });
        std::stable_sort(sized.begin(), sized.end(), [](const std::pair<uint64_t, const ui::Game *> &a,
                                                        const std::pair<uint64_t, const ui::Game *> &b) { return a.first > b.first; });
        for (size_t i = 0; i < named.size(); i++) list[i] = named[i].second;
        for (size_t i = 0; i < sized.size(); i++) list[i] = sized[i].second;
        return list;
    }
    // the title under the frame in the grid, or NULL
    const ui::Game *selected(const std::vector<ui::Game> &all, const std::set<std::string> &apps) {
        if (zone != 1) return 0;
        const auto &l = items(all, apps);
        return cell < (int)l.size() ? l[cell] : 0;
    }
    // handles the pad; returns the title to start, or ""; "close" is set on leaving
    std::string input(unsigned down, const std::vector<ui::Game> &all, const std::set<std::string> &apps, bool &close) {
        const bool up = down & ORBIS_PAD_BUTTON_UP, dn = down & ORBIS_PAD_BUTTON_DOWN;
        const bool left = down & ORBIS_PAD_BUTTON_LEFT, right = down & ORBIS_PAD_BUTTON_RIGHT;
        const bool ok = down & ORBIS_PAD_BUTTON_CROSS, back = down & ORBIS_PAD_BUTTON_CIRCLE;
        if (zone == 3) { // sort list
            if (up && row > 0) row--;
            if (dn && row < 3) row++;
            if (ok) {
                sort[section] = row, cell = top = 0, zone = 1;
                FILE *f = fopen(LIB_SORT, "w");
                if (f) fprintf(f, "%d %d %d\n", sort[0], sort[1], sort[2]), fclose(f);
            }
            if (back) zone = 2;
            return "";
        }
        if (zone == 4) { // row: 0 start, 1 cancel
            if (left) row = 0;
            if (right) row = 1;
            if (!ok && !back) return "";
            zone = 1;
            return ok && row == 0 ? ask : "";
        }
        if (back) return close = true, "";
        if (down & ORBIS_PAD_BUTTON_SQUARE) return zone = 3, row = sort[section], "";
        const auto &list = items(all, apps);
        const int n = list.size();
        if (cell >= n) cell = n ? n - 1 : 0;
        if (zone == 0) { // the tabs: Games, Apps
            if (left && section > 1) section--, cell = top = 0;
            if (right && section < 2) section++, cell = top = 0;
            if (dn) zone = 2;
            if (ok) zone = 1;
        } else if (zone == 2) { // the count and the sort
            if (dn) zone = 1;
            if (up) zone = 0;
            if (ok) zone = 3, row = sort[section];
        } else { // the covers
            if (left && cell % LIB_COLS) cell--;
            if (right && cell + 1 < n) cell++;
            if (up) cell >= LIB_COLS ? cell -= LIB_COLS : zone = 2;
            if (dn && n && cell / LIB_COLS < (n - 1) / LIB_COLS) cell = cell + LIB_COLS < n ? cell + LIB_COLS : n - 1;
            if (ok && n) zone = 4, row = 0, ask = list[cell]->id, askName = list[cell]->name;
        }
        // the row in focus stays whole on the screen: the third row is the one that may be cut
        if (cell / LIB_COLS < top) top = cell / LIB_COLS;
        if (cell / LIB_COLS > top + 1) top = cell / LIB_COLS - 1;
        return "";
    }
    void draw(uint32_t *fb, FT_Face f, const uint32_t *base, const std::vector<ui::Game> &all, const std::set<std::string> &apps,
              const std::set<std::string> &running, const std::string &status) {
        using namespace ui;
        memcpy(fb, base, W * H * 4);
        const auto &list = items(all, apps);
        if (cell >= (int)list.size()) cell = list.empty() ? 0 : list.size() - 1; // a title was deleted
        if (top > cell / LIB_COLS) top = cell / LIB_COLS;
        const int right = LIB_X + (LIB_COLS - 1) * LIB_PITCH + LIB_COVER; // the right edge of the grid
        // the icon and the title of the page
        tile(fb, 51, 46, 78, 16, libraryIcon(), 255);
        text(fb, f, 28, LIB_X, 100, tr("Game Library", "Game Library"), 0xffffff, 255);
        text(fb, f, 22, right - width(f, 22, status), 100, status, 0xffffff, 220);
        // the tabs: the one in use is white, and it has a line under it while the pad is on them
        const char *names[2] = {tr("Games", "Игры"), tr("Apps", "Приложения")};
        int tx = LIB_X;
        for (int i = 0; i < 2; i++) {
            const bool on = i + 1 == section;
            text(fb, f, 26, tx, 170, names[i], 0xffffff, on ? 255 : 110);
            if (on && zone == 0) rrect(fb, tx, 182, width(f, 26, names[i]), 4, 2, 0xffffff, 255);
            tx += width(f, 26, names[i]) + 68;
        }
        // the count at the left of the grid, the sort at its right edge, and the sort button at the left
        text(fb, f, 22, LIB_X, 268, std::string(tr("All: ", "Все: ")) + std::to_string(list.size()), 0xffffff, 200);
        const std::string label = std::string(tr("Sort by: ", "Сортировка: ")) + sortName(sort[section]);
        text(fb, f, 24, right - width(f, 24, label), 268, label, 0xffffff, zone == 2 ? 255 : 200);
        rrect(fb, 54, 418, 60, 60, 30, 0xffffff, zone == 2 ? 90 : 35);
        for (int i = 0; i < 3; i++) {
            const int w = 28 - i * 4;
            rrect(fb, 84 - w / 2, 436 + i * 12, w, 4, 2, 0xffffff, zone == 2 ? 255 : 170);
        }
        if (list.empty()) text(fb, f, 30, LIB_X, LIB_Y + 60, tr("Nothing here", "Здесь пусто"), 0xffffff, 220);
        for (int i = top * LIB_COLS; i < (int)list.size() && i < (top + LIB_ROWS) * LIB_COLS; i++) {
            const Game &g = *list[i];
            const int cx = LIB_X + (i % LIB_COLS) * LIB_PITCH, y = LIB_Y + (i / LIB_COLS - top) * LIB_PITCH;
            // square covers with the small corner of the PS5 library; the focus outline has the same corner
            if (i == cell && zone == 1) focus.aim(LIST + 5, i, cx, y, LIB_COVER, LIB_COVER, 8); // the focus outline of this page
            tile(fb, cx, y, LIB_COVER, 8, g.icon, 255);
            if (running.count(g.id)) rrect(fb, cx + LIB_COVER - 36, y + 12, 24, 24, 12, 0x2ecc71, 255);
            // the name of the title in focus, in the space under its cover
            if (i == cell && zone == 1) text(fb, f, 20, cx, y + LIB_COVER + 20, clip(g.name, 26), 0xffffff, 255);
        }
        if (zone == 3) {
            std::vector<std::string> rows;
            for (int i = 0; i < 4; i++) rows.push_back(sortName(i));
            panel(fb, f, rows, row, right - 440, 290, 9); // a menu of its own on the focus's surfaces, under the sort
        }
        if (zone == 4) {
            rrect(fb, 0, 0, W, H, 0, 0x000000, 150);
            shadow(fb, 560, 370, 800, 320, 32);
            rrect(fb, 560, 370, 800, 320, 32, 0x151b1e, 245); // the same dark card as the menus
            centered(fb, f, 40, 960, 450, running.count(ask) ? tr("Return to it?", "Вернуться?") : tr("Start?", "Запустить?"), 0xffffff, 255);
            centered(fb, f, 30, 960, 515, clip(askName, 40), 0xffffff, 190);
            for (int i = 0; i < 2; i++) {
                int x = 610 + i * 370;
                rrect(fb, x, 570, 330, 76, 38, 0xffffff, row == i ? 255 : 50);
                centered(fb, f, 32, x + 165, 620, i ? tr("Cancel", "Отмена") : tr("Yes", "Да"), row == i ? 0x10131c : 0xffffff, 255);
            }
        }
    }
};
// home tile
static uint32_t *libraryIcon() {
    static uint32_t p[220 * 220];
    static bool ready = false;
    if (ready) return p;
    ready = true;
    int w = 0, h = 0, c = 0;
    unsigned char *s = stbi_load_from_memory(LIBRARY_PNG, sizeof(LIBRARY_PNG), &w, &h, &c, 3);
    for (int i = 0; i < 220 * 220; i++)
        p[i] = s && w == 220 && h == 220 ? s[i * 3] << 16 | s[i * 3 + 1] << 8 | s[i * 3 + 2] : 0x1c2c55;
    stbi_image_free(s);
    return p;
}
