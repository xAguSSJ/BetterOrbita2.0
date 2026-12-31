// The bar at the bottom of the screen, as the PS4's, opened with the triangle: the launcher stays on screen.
// Its icons are the PS4's, drawn again from the pictures sent for it (quick_icons.h); the first one is the HEN's logo.
#pragma once
#include <stdlib.h>
#include <string>
#include <vector>
// stb_image comes from games.h, which comes first (it has no include guard, so it is not included twice)
#include "quick_icons.h"
#include "settings.h"
#include "system.h"

namespace quick {
enum Item { GOLDHEN, BELL, SOCIAL, TROPHY, ITEMS }; // from the left
enum { FRIENDS, GROUPS, EVENTS, POPUP_ROWS };        // the social menu
const int CENTRE_X[ITEMS] = {705, 875, 1045, 1215}; // the icons' centres, along the bottom
const int CENTRE_Y = 930, SIZE = 64;

struct Bar {
    bool open = false;   // the bar is on the screen
    bool social = false; // its menu of friends, groups and events is open
    int sel = 0;         // the icon in focus
    int row = 0;         // the row of that menu in focus
};

static uint32_t *art[ITEMS]; // ARGB, SIZE x SIZE; the HEN's logo is the console's own picture, not one of these
static bool loaded = false;

static uint32_t *decode(const unsigned char *png, size_t size) {
    int w = 0, h = 0, c = 0;
    unsigned char *px = stbi_load_from_memory(png, (int)size, &w, &h, &c, 4);
    if (!px) return nullptr;
    uint32_t *out = nullptr;
    if (w == SIZE && h == SIZE) {
        out = (uint32_t *)malloc(SIZE * SIZE * 4);
        for (int i = 0; i < SIZE * SIZE; i++) {
            const unsigned char *p = px + i * 4;
            out[i] = (uint32_t)p[3] << 24 | (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
        }
    }
    stbi_image_free(px);
    return out;
}

static void load() {
    if (loaded) return;
    loaded = true;
    art[BELL] = decode(QUICK_BELL_PNG, sizeof(QUICK_BELL_PNG));
    art[SOCIAL] = decode(QUICK_SOCIAL_PNG, sizeof(QUICK_SOCIAL_PNG));
    art[TROPHY] = decode(QUICK_TROPHY_PNG, sizeof(QUICK_TROPHY_PNG));
}

// a picture of w x h pixels (ARGB), drawn SIZE x SIZE around (cx, cy); a: its strength, 0..255
static void paint(uint32_t *fb, const uint32_t *pic, int w, int h, int cx, int cy, int a) {
    for (int j = 0; j < SIZE; j++)
        for (int i = 0; i < SIZE; i++) {
            const uint32_t p = pic[(j * h / SIZE) * w + i * w / SIZE];
            ui::put(fb, cx - SIZE / 2 + i, cy - SIZE / 2 + j, p & 0xffffff, (int)(p >> 24) * a / 255);
        }
}

static const char *label(int item) {
    switch (item) {
    case BELL: return tr("Notifications", "Уведомления");
    case SOCIAL: return tr("Social", "Соцсети");
    case TROPHY: return tr("Trophies", "Трофеи");
    default: return "GoldHEN";
    }
}

// The bar over the screen: a shade at the bottom, the four icons, the name of the one in focus, and the social menu.
static void draw(uint32_t *fb, FT_Face f, const Bar &bar) {
    load();
    const int top = ui::H - 250;
    for (int y = top; y < ui::H; y++) {
        const float t = (y - top) / 250.f;
        const int k = (int)(215 * t * t * (3 - 2 * t)); // nothing at the top of the shade, dark at the bottom
        for (int x = 0; x < ui::W; x++) fb[y * ui::W + x] = ui::mix(fb[y * ui::W + x], 0x04060c, k);
    }
    for (int i = 0; i < ITEMS; i++) {
        const int a = i == bar.sel && !bar.social ? 255 : 150;
        if (i == GOLDHEN) {
            if (ui::logo) paint(fb, ui::logo, 44, 44, CENTRE_X[i], CENTRE_Y, a);
        } else if (art[i]) paint(fb, art[i], SIZE, SIZE, CENTRE_X[i], CENTRE_Y, a);
    }
    if (!bar.social) // the focus is the bar's own, not the one of the screen below it
        ui::focus.aim(ui::MENU + 90, bar.sel, CENTRE_X[bar.sel] - 46.f, CENTRE_Y - 46.f, 92, 92, 46, ui::Focus::FILLED, 4.6f);
    ui::centered(fb, ui::light(f), 26, CENTRE_X[bar.sel], CENTRE_Y + 74, label(bar.sel), ui::WHITE, 255);
    if (bar.social) // the menu comes up over the social icon, as an Options menu does
        ui::panel(fb, f, {tr("Friends", "Друзья"), tr("Groups", "Группы"), tr("Events", "События")}, bar.row,
                  CENTRE_X[SOCIAL] - 220, 600, 91);
}

// the notifications of this launcher, the newest first: the page the bell opens
static std::vector<settings::Row> notifications() {
    std::vector<settings::Row> rows;
    for (auto it = history.rbegin(); it != history.rend(); ++it) rows.push_back({*it, "", -1});
    if (rows.empty()) rows.push_back({tr("No notifications", "Нет уведомлений"), "", -1});
    return rows;
}
} // namespace quick
