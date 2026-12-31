// The launcher's settings, in the list the PS5 keeps its own in: one row a line, its value on the right, the row in focus
// outlined. Customize is a list of its own, the same way. The rows are made from the state main.cpp holds, each time,
// so the page and the buttons always agree.
#pragma once
#include "look.h"

namespace settings {
enum Kind { OWN, CUSTOMIZE, AUTOSTART, REDIRECT, SOUND, MUSIC, ABOUT, CREDITS, LOOK_AT }; // LOOK_AT + k: the row of look::k
const int VISIBLE = 8, ROW = 96, TOP = 200, LEFT = 300, WIDTH = 1320; // rows on the page, their height, where the list stands

struct Row {
    std::string label, value;
    int kind;
};
struct State {
    bool redirect, autostart, sound, music;
    std::string update; // the update check's answer, for the version row
};

// The launcher's settings, the console's own first.
static std::vector<Row> launcher(const State &s) {
    auto onOff = [](bool on) { return std::string(on ? tr("On", "Вкл") : tr("Off", "Выкл")); };
    return {
        {tr("PS4 settings", "Настройки PS4"), "", OWN},
        {tr("Customize", "Оформление"), ">", CUSTOMIZE},
        {tr("Open after boot", "Открывать после загрузки"), onOff(s.autostart), AUTOSTART},
        {tr("Pin main menu", "Зафиксировать главное меню"), onOff(s.redirect), REDIRECT},
        {tr("Sounds", "Звуки"), onOff(s.sound), SOUND},
        {tr("Music", "Музыка"), onOff(s.music), MUSIC},
        {"Prospery Launcher", std::string(APP_VERSION) + (s.update.empty() ? "" : "  " + s.update), ABOUT},
        {tr("Based on Orbita by kiabi-design", "На основе Orbita от kiabi-design"), "", CREDITS},
    };
}

// Customize: each row is one choice, and its value is the one now kept.
static std::vector<Row> customize() {
    std::vector<Row> rows;
    for (int k = 0; k < look::COUNT; k++) {
        const char *const *v = look::all[k].values[look::now[k]];
        rows.push_back({tr(look::all[k].en, look::all[k].ru), tr(v[0], v[1]), LOOK_AT + k});
    }
    return rows;
}

// The title, the rows from top, the row in focus outlined, and the two buttons at the foot, over the screen as it was.
static void draw(uint32_t *fb, FT_Face f, const uint32_t *base, const char *title, const std::vector<Row> &rows, int item, int top) {
    using namespace ui;
    memcpy(fb, base, W * H * 4);
    text(fb, light(f), 64, LEFT - 4, 150, title, WHITE, 255);
    const int n = rows.size(), shown = n < VISIBLE ? n : VISIBLE;
    rrect(fb, LEFT - 24, TOP - 24, WIDTH + 48, shown * ROW + 48, 28, 0x000000, 120);
    for (int i = top; i < n && i < top + VISIBLE; i++) {
        const Row &r = rows[i];
        const int y = TOP + (i - top) * ROW;
        if (i == item) focus.aim(LIST + 4, i, LEFT, y + 6, WIDTH, ROW - 12, 14, Focus::LIT, 0);
        text(fb, f, 36, LEFT + 48, y + 60, fit(f, 36, r.label, WIDTH - 260), WHITE, 255);
        if (!r.value.empty()) {
            const std::string v = fit(f, 32, r.value, WIDTH / 2);
            text(fb, f, 32, LEFT + WIDTH - 48 - width(f, 32, v), y + 60, v, WHITE, 170);
        }
        if (i + 1 < n && i + 1 < top + VISIBLE) rrect(fb, LEFT + 48, y + ROW - 1, WIDTH - 96, 1, 0, WHITE, 40);
    }
    if (n > VISIBLE) { // how far down the list the page is
        const int track = shown * ROW, thumb = track * VISIBLE / n;
        rrect(fb, LEFT + WIDTH + 36, TOP, 6, track, 3, WHITE, 50);
        rrect(fb, LEFT + WIDTH + 36, TOP + (track - thumb) * top / (n - VISIBLE), 6, thumb, 3, WHITE, 220);
    }
    int x = icon(fb, f, 2, LEFT, 996);
    x = text(fb, f, 28, x, 1028, tr("Open", "Открыть"), WHITE, 220) + 48;
    x = icon(fb, f, 6, x, 996);
    text(fb, f, 28, x, 1028, tr("Back", "Назад"), WHITE, 220);
}
} // namespace settings
