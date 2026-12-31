// Dcord, a Discord client for the PS4 (https://github.com/Bib5/dcord-ps4), as an add-on of Prospery Launcher: a tile in Media
// that opens at once. The console closes the app it has open when Orbita comes to the front, so Dcord as an app
// of its own ends, and the call with it, whenever PS is pressed; here it stays and the call goes on.
// Only in the package "Prospery Launcher + Dcord" (build-mac.sh with DCORD=...); without it the tile is not there.
#pragma once
#include "games.h"
#define DCORD_ID "DCORD-APP" // nine characters, like the others, and no title can have it
#ifndef DCORD_FILES // tools/run has them elsewhere
#define DCORD_FILES "/mnt/sandbox/pfsmnt/" APP_ID "-app0/dcord/"
#endif
#ifdef WITH_DCORD
#include "inside.hpp"
#include "dcord_version.h"
#else
namespace dcord {
struct Now { bool started, failed, call; int unread; };
static Now now() { return {false, false, false, 0}; }
static bool shown() { return false; }
}
#endif

namespace discord {
#ifdef WITH_DCORD
static void add(std::vector<ui::Game> &all) { // first in Media until something else is used; the app itself steps aside
    for (size_t i = 0; i < all.size(); i++)
        if (all[i].id == "DCPS00001") {
            ui::forget(all[i].icon), free(all[i].icon);
            all.erase(all.begin() + i--);
        }
    all.insert(all.begin(), {DCORD_ID, "Dcord", DCORD_FILES "meta", image(DCORD_FILES "meta/icon0.png", ui::ICON, ui::ICON)});
}
static void show(int video, int pad, int user) {
    dcord::Host host;
    host.video = video, host.first_picture = 4, host.pad = pad, host.user = user; // Orbita's own pictures are 0 and 1
    host.assets = DCORD_FILES "assets", host.name = "Prospery Launcher";
    dcord::show(host);
}
static std::string version() { return DCORD_VERSION; }
#else
static void add(std::vector<ui::Game> &) {}
static void show(int, int, int) {}
static std::string version() { return ""; }
#endif
// The line under its name.
static std::string line() {
    const dcord::Now n = dcord::now();
    if (n.failed) return tr("It stopped. Restart Prospery Launcher to open it again", "Остановлено. Перезапустите Prospery Launcher");
    if (!n.started) return tr("Discord, without leaving Prospery Launcher", "Discord, не выходя из Prospery Launcher");
    std::string s = n.call ? tr("In a call", "В звонке") : tr("Connected", "Подключено");
    if (n.unread > 0) s += "   " + std::to_string(n.unread) + tr(" unread", " непрочитанных");
    return s;
}
}
