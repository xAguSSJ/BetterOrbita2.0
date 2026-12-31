#include <sstream>
#include <orbis/Sysmodule.h>
#include <orbis/SystemService.h>
#include <orbis/Pad.h>
#include "graphics.h"
#include "menu.h"
#include "extra.h"
#include "look.h"
#include "guard.h"
#include "once.h"
#include "places.h"
#include "details.h"
#include "dash.h"
#include "sfx.h"
#include "folders.h"
#include "patches.h"
#include "hen.h"
#include "autorun.h"
#include "library.h"
#include "consoleapps.h"
#include "intro.h"
#include "clock.h"
#include "update.h"
#include "settings.h"
#include "quickbar.h"

std::stringstream debugLogStream; // used by the SDK graphics code

static void die(const char *msg) {
    sceKernelDebugOutText(0, msg);
    for (;;) sceKernelUsleep(1000000);
}

// menu actions
enum Act { CANCEL, CLOSE_APP, INFO, RENAME, DELETE, DELETE_YES, NEW_FOLDER, PICK, RENAME_FOLDER, DELETE_FOLDER, DELETE_FOLDER_YES,
           TAKE_OUT, PATCHES, REST, OFF, RESTART, PS4_HOME, MOVE_TAB, TO_TAB, TO_FOUND = TO_TAB + TABS };
// Titles that may be removed by writing them to this file (over FTP), a line each: the ones a new version of which was
// just copied. Nothing else can be, so the file is no way to lose a game.
#define REMOVE "/data/orbita/remove"
static const std::set<std::string> removable = {"DCPS00001", "DCPS00002"};
typedef std::vector<std::pair<std::string, Act>> Menu;

static bool isFolder(const std::string &id) { return !id.compare(0, 2, "F:"); }
// A title has a picture of its own when its folder has one under a name Wallpaper::read looks for. The system apps, the
// folders and the library have none: they show the PS5's video instead.
static bool hasPicture(const ui::Game &g) {
    const std::string where = look::folder(g);
    if (where.empty() || isFolder(g.id) || systemApp(g.id)) return false;
    for (const char *name : {"/pic1.png", "/pic0.png", "/pic1.jpg", ".png", ".jpg"})
        if (access((where + name).c_str(), F_OK) == 0) return true;
    return false;
}
static std::string cleanName(std::string s) { // names are stored one per line, tab separated
    for (auto &c : s)
        if (c == '\t' || c == '\n' || c == '\r') c = ' ';
    size_t a = s.find_first_not_of(' '), b = s.find_last_not_of(' ');
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

int main() {
    initLanguage();
    if (sceSysmoduleLoadModule(ORBIS_SYSMODULE_FREETYPE_OL) < 0) die("freetype\n");
    Scene2D *scene = new Scene2D(1920, 1080, 4);
    if (!scene->Init(0x4000000, 2)) die("video\n");
    FT_Face face;
    if (!scene->InitFont(&face, "/app0/assets/fonts/default.ttf", 32)) die("font\n");
    sceUserServiceInitialize(0);
    int user = 0;
    sceUserServiceGetInitialUser(&user);
    scePadInit();
    int pad = scePadOpen(user, ORBIS_PAD_PORT_TYPE_STANDARD, 0, NULL);
    if (pad < 0) die("pad\n");

    sceSysmoduleLoadModule(ORBIS_SYSMODULE_IME_DIALOG);
    std::vector<ui::Game> all, games; // everything installed / the tiles on screen
    std::set<std::string> apps;       // ids in "all" that are apps, not games
    std::map<std::string, int> found_at, places; // the tab of every title: as found out, and as chosen by hand
    std::vector<Folder> folders;     // read after the jailbreak: /user is closed until then
    std::vector<int> counts;          // per tile: -1, or the number of items in a folder
    int tab = 0, opened = -1;         // index of the open folder
    sceCommonDialogInitialize();
    art::load("/app0/assets/trophies/"); // before the jailbreak changes what /app0 means
    sfx::start("/app0/assets/sounds/");
    video::readPacks(); // the PS5's videos, before the jailbreak changes what /app0 means
    bool root = jailbreak();
    if (root) guard::start(), sfx::loadSetting(), look::load();
    // The console's own interface font. It is read where the console keeps it, never copied; the font of the
    // package stays for a console without it and for letters it lacks.
    ui::fonts.spare = face;
    auto weight = [&](const char *name) {
        FT_Face x = NULL;
        const std::string file = std::string("/preinst/common/font/") + name;
        return root && access(file.c_str(), F_OK) == 0 && scene->InitFont(&x, file.c_str(), 32) && x ? x : (FT_Face)NULL;
    };
    ui::fonts.light = weight("SST-Light.otf"), ui::fonts.roman = weight("SST-Roman.otf"), ui::fonts.medium = weight("SST-Medium.otf");
    if (ui::fonts.roman) face = ui::fonts.roman;
    std::set<std::string> running, found; // open apps; "found" is the check in progress
    std::map<std::string, int> open;
    std::set<std::string> behind;       // Media titles that go on in the background (Spotify)
    std::vector<std::string> ask;       // the ones still to be asked about in this check
    uint64_t askedAt = 0;
    bool scanning = false, busy = false; // busy: the outline or a button is still moving
    uint64_t checked = 0;
    struct { int count = 0; double total = 0, most = 0; } took[3]; // ms to draw a picture: without and with a menu, and the focus alone
    int told = 0;
    bool lent = false; // Dcord has the screen and the controller
    std::string dcordLine;
    if (root) lncReady();
    if (root) {
        all = loadGames();
        consoleGames(user, all); // Remote Play, Media Gallery and the rest of the console's own apps
        discord::add(all);
        folders = loadFolders();
        applyNames(all);
        look::arrange(all);
        tab = look::now[look::FIRST_TAB];
        for (auto &g : all)
            if ((found_at[g.id] = foundPlace(g)) != GAMES) apps.insert(g.id);
        places = loadPlaces();
    }
    const char *hen = activeHen();
    ui::logo = henLogo(hen);
    bool redirect = root && access(FLAG, F_OK) == 0;
    std::string status = !root ? tr("Jailbreak failed: enable GoldHEN and restart the app",
                                    "Нет доступа: включите GoldHEN и перезапустите приложение")
                               : "";
    int page = 0; // 0 home, 1 information, 2 trophies, 3 all games, 4 one game from that list, 5 the library, 6 a title of it, 7 settings, 8 Customize, 9 notifications
    int setItem = 0, setTop = 0; // the settings page: the row in focus, and the first row shown
    quick::Bar quickBar;         // the bottom bar, opened with the triangle
    int libRow = 0, libTop = 0;
    Details libDetails;
    ui::Game libGame = {"", "", "", 0};
    bool menuAtDots = false, connected = false;
    static TotalsLoader totalsLoader;
    Totals totals;
    bool totalsReady = false;
    ui::Motion &m = ui::motion; // widgets: focus 11; the hub rises for focus 8, 1, 9 and 10
    std::string leaving;     // the game that is about to start
    uint64_t leftAt = 0;     // when it was started
    float liftSpeed = 0;
    int back = 9;   // where "up" returns from the widgets
    std::map<std::string, Details> cache;
    static DetailsLoader loader;
    static UpdateCheck update;
    std::string updateInfo; // line in the settings menu
    uint64_t updateAt = 0;  // when to ask GitHub next
    bool patching = false; // GoldHEN patch menu
    std::vector<Patch> patches;
    int patchRow = 0;
    ui::Game patchGame = {"", "", "", 0};
    std::string patchVersion, patchError;
    std::string shownId;
    int scroll = 0;
    Details details;
    int focus = 0, item = -1; // item >= 0: menu is open
    Menu rows;
    bool powerMenu = false;
    std::string target;       // id of the tile the menu was opened for
    bool picking = false;     // folder contents screen
    std::set<std::string> chosen;
    int pickFolder = -1, pickRow = 0, pickTop = 0;
    if (root) ensurePin(); // on by default; the daemon does not survive a reboot
    redirect = root && access(FLAG, F_OK) == 0;
    bool autostart = root && access(AUTOSTART_OFF, F_OK) != 0; // open the launcher when the HEN has loaded
    auto settingsState = [&] { return settings::State{redirect, autostart, sfx::enabled, music::wanted, updateInfo}; };
    auto setUpAutostart = [&] {
        bool fresh = false;
        if (!installAutostart(fresh))
            notify(tr("Autostart could not be set up", "Не удалось настроить автозапуск"));
        else if (fresh)
            notify(tr("Autostart added. Keep AutoRun switched on in the HEN settings",
                      "Автозапуск добавлен. Включите AutoRun в настройках HEN"));
    };
    if (root) { // the payload needs these before it can open anything
        char place[240];
        if (!saveLncPlace(place, sizeof(place))) unlink(LNC_FILE);
    }
    if (root) setUpAutostart(); // the HEN runs the payload after the next boot
    time_t clockSeen = ::time(0), pinAt = 0; // to notice rest mode
    // Whole screens change places, they are not copied: 8 MB in the middle of a move would cost a picture.
    static uint32_t screens[5][ui::W * ui::H];
    uint32_t *fb = screens[0], *base = screens[1];
    uint32_t *from = screens[2]; // what is leaving: the last wallpaper, or the whole last screen
    uint32_t *lit = screens[3];  // the surroundings of the focus, before they go to the screen
    float turn = 1, turnTime = 0.33f; // 0..1: the wallpaper, from "from" to "base", in so many seconds
    float melt = 1, meltTime = 0.13f; // 0..1: the screen, from "from" to "fb", when a menu or a page opens
    static Wallpaper wall;
    wall.out = screens[4];
    std::string loaded, soft;   // ids of the wallpaper on the screen, and of the small copy that stands in for it
    static video::Player loopClip; // the PS5's 7 minute background: the system apps and the titles with no picture
    bool videoShown = false;    // the background is that video now
    Picture plain;              // that wallpaper with all its light, for the start of the game
    int view = 0, menuNumber = 0;
    int stale = 2;              // how many of the two screens do not have the last picture
    bool again = false;         // only the focus moved, inside a menu
    std::vector<ui::Area> litAt[2]; // where the focus was drawn, on each of the two
    uint64_t shownAt = 0;
    bool armed = false;         // X is down
    loopClip.open(&video::loopPack, true); // runs from now on; the start has its own clip (intro.h)
    ui::compose(base, 0);
    int sel = 0, frame = 0, dirty = 2;
    float pos = 0, speed = 0;
    std::vector<uint32_t *> folderIcons;
    const auto ease = [](float t) { return (int)(255 * t * t * (3 - 2 * t)); };
    // the wallpaper as it is now becomes the one that is leaving; what comes is written to "base" after this
    auto turnFrom = [&](float seconds) {
        const int t = ease(turn);
        const uint32_t *a = from;
        uint32_t *b = base;
        melt = 1; // that one uses "from" as well
        if (turn < 1) eachRows(ui::H, [=](int y0, int y1) { for (int i = y0 * ui::W; i < y1 * ui::W; i++) b[i] = ui::mix(a[i], b[i], t); });
        std::swap(from, base);
        turn = 0, turnTime = seconds, dirty = 2;
    };
    auto placeOf = [&](const std::string &id) { return places.count(id) ? places[id] : found_at[id]; };
    static Library lib; // the PS5-style library page, opened from the Library tile at the end of the home row
    // rebuild the row of tiles, keeping "keep" selected when it is still there
    auto rebuild = [&](const std::string &keep) {
        lib.changed();
        for (auto *p : folderIcons) ui::forget(p), free(p);
        folderIcons.clear(), games.clear(), counts.clear();
        std::set<std::string> installed;
        for (auto &g : all) installed.insert(g.id);
        if (opened < 0) // the pinned titles come first, on every tab: the PlayStation Store, then Explorar
            for (auto &id : pinnedIds())
                for (auto &g : all)
                    if (g.id == id) games.push_back(g), counts.push_back(-1);
        if (opened < 0) // folders come next, on every tab
            for (int i = 0; i < (int)folders.size(); i++) {
                int n = 0;
                for (auto &id : folders[i].ids) n += installed.count(id);
                folderIcons.push_back(folderIcon(folders[i], all));
                games.push_back({"F:" + std::to_string(i), folders[i].name, "", folderIcons.back()});
                counts.push_back(n);
            }
        for (auto &g : all) {
            if (opened < 0 && pinnedApp(g.id)) continue; // already at the start of the row
            bool show = opened >= 0 ? folders[opened].ids.count(g.id) != 0
                                    : placeOf(g.id) == tab && folderOf(folders, g.id) < 0;
            if (show) games.push_back(g), counts.push_back(-1);
        }
        if (opened < 0) // the library is always last, on every tab; counts >= 0 keeps it from being played
            games.push_back({LIB_ID, tr("Game Library", "Game Library"), "", libraryIcon()}), counts.push_back((int)all.size());
        sel = 0;
        for (int i = 0; i < (int)games.size(); i++)
            if (games[i].id == keep) sel = i;
        pos = sel, speed = 0, shownId = "", dirty = 2;
        if (games.empty()) turnFrom(0.33f), ui::compose(base, 0), loaded = soft = "";
        if (games.empty() && (focus == 1 || focus >= 8)) focus = 0;
        if (!games.empty() && counts[sel] >= 0 && (focus == 9 || focus == 10)) focus = 0;
    };
    auto present = [&] { scene->SubmitFlip(frame); scene->FrameWait(frame); scene->FrameBufferSwap(); frame++; };
    auto save = [&] { if (!saveFolders(folders)) status = tr("Could not save folders", "Не удалось сохранить папки"); };
    auto startPicker = [&](int folder) {
        picking = true, pickFolder = folder, chosen = folders[folder].ids, pickRow = pickTop = 0, dirty = 2;
    };
    auto removed = [&](const std::string &id, const std::string &keep) { // uninstalled: no trace of it here either
        for (int i = 0; i < (int)all.size(); i++)
            if (all[i].id == id) {
                ui::forget(all[i].icon), free(all[i].icon);
                all.erase(all.begin() + i);
                break;
            }
        apps.erase(id);
        for (auto &fd : folders) fd.ids.erase(id);
        save();
        rebuild(keep);
    };
    bool changed = false; // a choice of Customize: the wallpaper is made again
    uint64_t lookedAt = 0;
    rebuild(exploreId); // Explorar is the one selected when the launcher starts
    unsigned prev = 0;
    sceSystemServiceHideSplashScreen();
    // What the bottom bar's icon in focus does, as the PS4's: GoldHEN's page (the HEN may have loaded since the start),
    // the notifications, the trophies. The social one opens its own menu instead, which the bar handles.
    auto quickAct = [&] {
        switch (quickBar.sel) {
        case quick::GOLDHEN: {
            const char *now = activeHen();
            if (strcmp(now, hen)) hen = now, free((void *)ui::logo), ui::logo = henLogo(hen);
            if (!strcmp(hen, "nexHEN")) // page name from nexHEN's source
                openSettings(user, "pssettings:play?mode=settings&function=nexhen_toolbox");
            else // GoldHEN's own page, as in Orbita's source
                openSettings(user, "pssettings:play?mode=settings&function=goldhen_menu");
            break;
        }
        case quick::BELL: page = 9, setItem = setTop = 0; break;
        case quick::TROPHY:
            if (totalsReady) page = 3, libRow = libTop = 0;
            else { // the trophies are read first: the widgets do the same
                if (totalsLoader.state == 0) totalsLoader.request(user, all);
                status = tr("Loading the trophies", "Загружаем трофеи");
            }
            break;
        }
    };
    // spring animation, independent of the frame rate
    uint64_t last = sceKernelGetProcessTime(), moved = last;
    for (;;) {
        uint64_t time = sceKernelGetProcessTime();
        float dt = (time - last) / 1000000.f;
        last = time;
        if (dt > 0.05f) dt = 0.05f;
        if (readClock(ui::clockTime, ui::clockDate)) dirty = 2;
        time_t seconds = ::time(0);
        if (seconds - clockSeen > 5) pinAt = seconds + 8; // just woke up: give the daemon time to recover
        clockSeen = seconds;
        if (pinAt && seconds >= pinAt) {
            pinAt = 0;
            if (root) ensurePin(), redirect = access(FLAG, F_OK) == 0, clockSeen = ::time(0), dirty = 2;
        }
        music::quiet = !leaving.empty() || dcord::shown() || dcord::now().call;
        if (lent != dcord::shown()) {
            lent = !lent;
            if (!lent) prev = ~0u, armed = false, leftAt = 1, dirty = 2; // back from it: the interface comes in again
        }
        if (lent) { // it draws and reads the buttons; here only the clock and the PS button's service go on
            if (wall.state == 0) wall.kept.clear(); // it can use the memory better
            sceKernelUsleep(33000);
            continue;
        }
        if (dcordLine != discord::line()) dcordLine = discord::line(), dirty = 2;
        OrbisPadData d = {};
        if (scePadReadState(pad, &d) == 0) {
            // left stick works like the d-pad (dominant direction only)
            int sx = d.leftStick.x - 128, sy = d.leftStick.y - 128;
            if (d.connected && abs(sx) > 70 && abs(sx) >= abs(sy))
                d.buttons |= sx < 0 ? ORBIS_PAD_BUTTON_LEFT : ORBIS_PAD_BUTTON_RIGHT;
            else if (d.connected && abs(sy) > 70)
                d.buttons |= sy < 0 ? ORBIS_PAD_BUTTON_UP : ORBIS_PAD_BUTTON_DOWN;
            if ((bool)d.connected != connected) connected = d.connected, dirty = 2;
            unsigned down = d.buttons & ~prev;
            prev = d.buttons;
            // X acts when it is let go, as on the PS5: while it is down the outline is pressed in. Another button cancels.
            if (down & ORBIS_PAD_BUTTON_CROSS) armed = true;
            else if (down) armed = false;
            const bool letGo = armed && !(d.buttons & ORBIS_PAD_BUTTON_CROSS);
            down &= ~ORBIS_PAD_BUTTON_CROSS;
            if (letGo) down |= ORBIS_PAD_BUTTON_CROSS, armed = false;
            ui::focus.held = armed;
            // holding left/right keeps scrolling until the end of the row
            static uint64_t repeat = 0;
            unsigned arrows = page == 5 ? ORBIS_PAD_BUTTON_UP | ORBIS_PAD_BUTTON_DOWN | ORBIS_PAD_BUTTON_LEFT | ORBIS_PAD_BUTTON_RIGHT
                            : picking || patching || page ? ORBIS_PAD_BUTTON_UP | ORBIS_PAD_BUTTON_DOWN : ORBIS_PAD_BUTTON_LEFT | ORBIS_PAD_BUTTON_RIGHT;
            unsigned held = d.buttons & arrows;
            if (down & held) repeat = sceKernelGetProcessTime() + 350000;
            else if (held && sceKernelGetProcessTime() >= repeat) down |= held, repeat = sceKernelGetProcessTime() + 100000;
            if (!leaving.empty()) down = 0; // a game is starting
            const unsigned pressed = down;
            // The bottom bar (triangle): the launcher's own menu, as the PS4's. Once it is open it takes the buttons.
            if (quickBar.open) {
                if (down & ORBIS_PAD_BUTTON_TRIANGLE) quickBar.open = quickBar.social = false, dirty = 2, sfx::play(sfx::PROMPT_BACK);
                else if (quickBar.social) { // its menu: friends, groups and events
                    if ((down & ORBIS_PAD_BUTTON_UP) && quickBar.row > 0) quickBar.row--, dirty = 2, sfx::play(sfx::NAV);
                    if ((down & ORBIS_PAD_BUTTON_DOWN) && quickBar.row + 1 < quick::POPUP_ROWS) quickBar.row++, dirty = 2, sfx::play(sfx::NAV);
                    if (down & ORBIS_PAD_BUTTON_CIRCLE) quickBar.social = false, dirty = 2, sfx::play(sfx::PROMPT_BACK);
                    else if (down & ORBIS_PAD_BUTTON_CROSS) { // not built yet: the menu says so and the bar closes
                        quickBar.open = quickBar.social = false, dirty = 2, sfx::play(sfx::PROMPT_BACK);
                        status = tr("Not available yet", "Пока недоступно");
                    }
                } else {
                    if ((down & ORBIS_PAD_BUTTON_LEFT) && quickBar.sel > 0) quickBar.sel--, dirty = 2, sfx::play(sfx::NAV);
                    if ((down & ORBIS_PAD_BUTTON_RIGHT) && quickBar.sel + 1 < quick::ITEMS) quickBar.sel++, dirty = 2, sfx::play(sfx::NAV);
                    if (down & ORBIS_PAD_BUTTON_CIRCLE) quickBar.open = false, dirty = 2, sfx::play(sfx::PROMPT_BACK);
                    else if (down & ORBIS_PAD_BUTTON_CROSS) {
                        dirty = 2, sfx::play(sfx::ENTER);
                        if (quickBar.sel == quick::SOCIAL) quickBar.social = true, quickBar.row = 0;
                        else quickBar.open = false, quickAct();
                    }
                }
                down = 0;
            } else if ((down & ORBIS_PAD_BUTTON_TRIANGLE) && item < 0 && !picking && !patching && leaving.empty()) {
                quickBar.open = true, quickBar.sel = 0, quickBar.social = false, dirty = 2, sfx::play(sfx::PROMPT);
                down = 0;
            }
            if (down & ORBIS_PAD_BUTTON_CROSS) ui::focus.press();
            if (down & (ORBIS_PAD_BUTTON_LEFT | ORBIS_PAD_BUTTON_RIGHT)) ui::focus.way(down & ORBIS_PAD_BUTTON_LEFT ? -1 : 1, 0);
            else if (down) ui::focus.way(0, down & ORBIS_PAD_BUTTON_UP ? -1 : 1);
            auto where = [&] { return std::vector<int>{focus, sel, tab, scroll, pickRow, patchRow, libRow}; };
            const std::vector<int> wasAt = where();
            const int wasItem = item, wasFocus = focus, wasFolder = opened;
            const int wasScreen = picking || patching ? 1 : page == 4 ? 2 : page ? 1 : 0; // depth
            if (picking) { // choosing what goes into a folder
                int n = all.size();
                if ((down & ORBIS_PAD_BUTTON_UP) && pickRow > 0) pickRow--, dirty = 2;
                if ((down & ORBIS_PAD_BUTTON_DOWN) && pickRow + 1 < n) pickRow++, dirty = 2;
                if (pickRow < pickTop) pickTop = pickRow;
                if (pickRow >= pickTop + 8) pickTop = pickRow - 7;
                if ((down & ORBIS_PAD_BUTTON_CROSS) && n) {
                    if (!chosen.erase(all[pickRow].id)) chosen.insert(all[pickRow].id);
                    dirty = 2;
                }
                if (down & ORBIS_PAD_BUTTON_OPTIONS) {
                    for (int i = 0; i < (int)folders.size(); i++)
                        if (i != pickFolder)
                            for (auto &id : chosen) folders[i].ids.erase(id);
                    folders[pickFolder].ids = chosen;
                    save();
                    picking = false, focus = 0, rebuild("F:" + std::to_string(pickFolder));
                }
                if (down & ORBIS_PAD_BUTTON_CIRCLE) picking = false, dirty = 2;
                down = 0;
            }
            if (patching) {
                int n = patches.size();
                if ((down & ORBIS_PAD_BUTTON_UP) && patchRow > 0) patchRow--, dirty = 2;
                if ((down & ORBIS_PAD_BUTTON_DOWN) && patchRow + 1 < n) patchRow++, dirty = 2;
                if ((down & ORBIS_PAD_BUTTON_CROSS) && n) {
                    Patch &x = patches[patchRow];
                    if (writeOn(x.file, !x.on)) {
                        x.on = !x.on, patchError = "";
                        bool on = x.on;
                        for (auto &other : patches) // entries that share one file change together
                            if (other.file == x.file) other.on = on;
                    } else patchError = tr("Could not save the setting", "Не удалось сохранить настройку");
                    dirty = 2;
                }
                if (down & ORBIS_PAD_BUTTON_CIRCLE) patching = false, dirty = 2;
                down = 0;
            }
            if (page == 5 && item < 0) { // the library: sections, grid and sort
                if (down & ORBIS_PAD_BUTTON_OPTIONS) { // a menu of the title in focus, as on the home screen
                    if (const ui::Game *g = lib.selected(all, apps)) {
                        target = g->id, rows.clear(), item = 0, menuNumber++, dirty = 2, powerMenu = false, menuAtDots = false;
                        auto add = [&](const char *label, Act a) { rows.push_back({label, a}); };
                        if (!apps.count(target)) add("\xe2\x98\x85 GoldHEN Patch Menu \xe2\x98\x85", PATCHES); // games only
                        if (running.count(target) && target != DCORD_ID) add(tr("Close app", "Закрыть приложение"), CLOSE_APP);
                        add(tr("Information", "Сведения"), INFO);
                        add(tr("Rename", "Переименовать"), RENAME);
                        add(tr("Move to another tab", "Переместить в другой раздел"), MOVE_TAB);
                        if (target != DCORD_ID && !systemApp(target)) add(tr("Delete", "Удалить"), DELETE);
                        add(tr("Cancel", "Отмена"), CANCEL);
                    }
                    down = 0;
                }
                bool close = false;
                std::string id = down ? lib.input(down, all, apps, close) : "";
                if (close) page = 0;
                if (!id.empty()) { // one game at a time, as on the home screen
                    std::string other_game;
                    if (!apps.count(id))
                        for (auto &g : all)
                            if (g.id != id && !apps.count(g.id) && running.count(g.id)) other_game = g.name;
                    if (!other_game.empty())
                        status = tr("First close ", "Сначала закройте ") + other_game +
                                 tr(" (Options > Close app)", " (Options > Закрыть приложение)");
                    else page = 0, leaving = id, m.away = m.bare = m.dark = 0, leftAt = 0; // it starts when the interface has gone
                }
                if (down) dirty = 2;
                down = 0;
            }
            if (page == 7 || page == 8) { // the settings, and Customize inside them: a list, as the PS5's
                const std::vector<settings::Row> list = page == 7 ? settings::launcher(settingsState()) : settings::customize();
                const int n = list.size();
                if ((down & ORBIS_PAD_BUTTON_UP) && setItem > 0) setItem--, dirty = 2;
                if ((down & ORBIS_PAD_BUTTON_DOWN) && setItem + 1 < n) setItem++, dirty = 2;
                if (setItem < setTop) setTop = setItem;
                if (setItem >= setTop + settings::VISIBLE) setTop = setItem - settings::VISIBLE + 1;
                if (down & ORBIS_PAD_BUTTON_CIRCLE) { // Customize goes back to the settings, and they to the home screen
                    page = page == 8 ? 7 : 0;
                    setItem = page == 7 ? 1 : 0, setTop = 0, dirty = 2;
                } else if ((down & ORBIS_PAD_BUTTON_CROSS) && setItem < n) {
                    const int kind = list[setItem].kind;
                    dirty = 2;
                    if (kind == settings::CUSTOMIZE) page = 8, setItem = setTop = 0;
                    else if (kind == settings::OWN) openSettings(user);
                    else if (kind == settings::AUTOSTART) {
                        autostart = !autostart;
                        if (autostart) unlink(AUTOSTART_OFF), setUpAutostart();
                        else writeText(AUTOSTART_OFF, "off\n");
                        autostart = access(AUTOSTART_OFF, F_OK) != 0;
                    } else if (kind == settings::REDIRECT) {
                        const bool wanted = !redirect;
                        const char *result = setRedirect(wanted);
                        redirect = access(FLAG, F_OK) == 0;
                        if (redirect != wanted) notify(result);
                    } else if (kind == settings::SOUND) {
                        sfx::setEnabled(!sfx::enabled);
                        sfx::play(sfx::PROMPT_ENTER);
                    } else if (kind == settings::MUSIC) sfx::setMusic(!music::wanted);
                    else if (kind >= settings::LOOK_AT) { // a choice of Customize: the next value, at once; the wallpaper is made again
                        const int k = kind - settings::LOOK_AT;
                        if (!look::choose(k, 1)) notify(tr("Could not save", "Не удалось сохранить"));
                        changed = true;
                        if (k == look::ORDER) look::arrange(all), rebuild(games.empty() ? "" : games[sel].id);
                        status = k == look::BACKGROUND && look::now[k] == look::OWN && look::ownPicture().empty()
                                     ? tr("Put your picture in /data/orbita, as wallpaper.png or wallpaper.jpg", "Положите картинку в /data/orbita: wallpaper.png или wallpaper.jpg") : "";
                    }
                }
                down = 0;
            }
            if (page == 9) { // notifications: a list; circle goes back to the home screen
                const int n = quick::notifications().size();
                if ((down & ORBIS_PAD_BUTTON_UP) && setItem > 0) setItem--, dirty = 2;
                if ((down & ORBIS_PAD_BUTTON_DOWN) && setItem + 1 < n) setItem++, dirty = 2;
                if (setItem < setTop) setTop = setItem;
                if (setItem >= setTop + settings::VISIBLE) setTop = setItem - settings::VISIBLE + 1;
                if (down & ORBIS_PAD_BUTTON_CIRCLE) page = 0, dirty = 2;
                down = 0;
            }
            if (page == 3) { // every game with trophies
                int n = totals.sets.size();
                if ((down & ORBIS_PAD_BUTTON_UP) && libRow > 0) libRow--, dirty = 2;
                if ((down & ORBIS_PAD_BUTTON_DOWN) && libRow + 1 < n) libRow++, dirty = 2;
                if (libRow >= n) libRow = n ? n - 1 : 0;
                if (libRow < libTop) libTop = libRow;
                if (libRow >= libTop + 7) libTop = libRow - 6;
                if ((down & ORBIS_PAD_BUTTON_CROSS) && n) {
                    const TrophySet &set = totals.sets[libRow];
                    libDetails.trophies = set.trophies;
                    libGame = {set.game.empty() ? set.np : set.game, set.name, "", 0};
                    for (auto &g : all)
                        if (g.id == set.game) libGame.icon = g.icon;
                    page = 4, scroll = 0, dirty = 2;
                }
                if (down & ORBIS_PAD_BUTTON_CIRCLE) page = 0, dirty = 2;
                down = 0;
            }
            if (page && page != 5) { // information or trophies of one game; the library has its own input and its menu
                int count = page == 4 ? libDetails.trophies.size() : page == 2 ? details.trophies.size() : 0;
                if ((down & ORBIS_PAD_BUTTON_UP) && scroll > 0) scroll--, dirty = 2;
                if ((down & ORBIS_PAD_BUTTON_DOWN) && scroll + 6 < count) scroll++, dirty = 2;
                if (down & ORBIS_PAD_BUTTON_CIRCLE) page = page == 4 ? 3 : page == 6 ? 5 : 0, dirty = 2;
                down = 0;
            }
            if (item >= 0) { // menu
                int n = rows.size();
                if ((down & ORBIS_PAD_BUTTON_UP) && item > 0) item--, again = true;
                if ((down & ORBIS_PAD_BUTTON_DOWN) && item + 1 < n) item++, again = true;
                if (down & ORBIS_PAD_BUTTON_CIRCLE) item = -1, dirty = 2;
                if (down & ORBIS_PAD_BUTTON_CROSS) {
                    Act pick = rows[item].second;
                    sfx::play(sfx::PROMPT_ENTER); // at once: some actions open the keyboard
                    item = -1, dirty = 2;
                    int t = -1, dir = -1; // the tile and folder the menu belongs to
                    for (int i = 0; i < (int)games.size(); i++)
                        if (games[i].id == target) t = i;
                    if (isFolder(target)) dir = atoi(target.c_str() + 2);
                    // the title the menu belongs to: on the home row, or only in the library
                    ui::Game title = {"", "", "", 0};
                    bool hasTitle = t >= 0;
                    if (t >= 0) title = games[t];
                    else if (!target.empty() && !isFolder(target))
                        for (auto &g : all)
                            if (g.id == target) title = g, hasTitle = true;
                    if (pick == REST || pick == OFF || pick == RESTART) {
                        // The PS button's daemon ends first: it keeps reading the pad while the console goes down, and
                        // a shutdown with it still running may not be clean. The next start of the launcher brings it back.
                        unlink(FLAG);
                        sceKernelUsleep(300000);
                        power(pick == REST ? POWER_REST : pick == OFF ? POWER_OFF : POWER_RESTART);
                    }
                    else if (pick == PS4_HOME) {
                        // Without the flag the service behind the PS button ends, so the console's own menu stays;
                        // the next start of Prospery Launcher brings it back. Nothing is written to /system.
                        unlink(FLAG);
                        sceKernelUsleep(300000);
                        leave();
                    }
                    else if (pick == NEW_FOLDER) {
                        std::string name = cleanName(keyboard(user, tr("Folder name", "Название папки"), present));
                        prev = ~0u; // ignore buttons still held from the keyboard
                        if (!name.empty()) {
                            folders.push_back({name, {}});
                            save();
                            opened = -1, rebuild("F:" + std::to_string(folders.size() - 1));
                            startPicker(folders.size() - 1);
                        }
                    } else if (hasTitle && pick == PATCHES) {
                        patchGame = title;
                        patchVersion = sfoGet(patchGame.meta + "/param.sfo", "APP_VER");
                        patches = loadPatches(patchGame.id, patchVersion);
                        patching = true, patchRow = 0, patchError = "";
                    } else if (pick == PICK) startPicker(opened >= 0 ? opened : dir);
                    else if (pick == RENAME_FOLDER && dir >= 0) {
                        std::string name = cleanName(keyboard(user, tr("Folder name", "Название папки"), present));
                        prev = ~0u;
                        if (!name.empty()) folders[dir].name = name, save(), rebuild(target);
                    } else if (pick == DELETE_FOLDER && dir >= 0) {
                        rows = {{tr("No, keep it", "Нет, оставить"), CANCEL},
                                {tr("Yes, delete the folder", "Да, удалить папку"), DELETE_FOLDER_YES}};
                        item = 0, menuNumber++;
                    } else if (pick == DELETE_FOLDER_YES && dir >= 0) {
                        folders.erase(folders.begin() + dir);
                        save();
                        rebuild("");
                        status = tr("Folder deleted, its contents are back on the home screen",
                                    "Папка удалена, её содержимое вернулось на главный экран");
                    } else if (hasTitle && pick == MOVE_TAB) {
                        rows.clear();
                        for (int i = 0; i < TABS; i++)
                            if (i != placeOf(target)) rows.push_back({std::string(tr("To ", "В раздел ")) + tabName(i), (Act)(TO_TAB + i)});
                        if (places.count(target)) rows.push_back({tr("Where Prospery Launcher put it", "Куда поместил Prospery Launcher"), TO_FOUND});
                        rows.push_back({tr("Cancel", "Отмена"), CANCEL});
                        item = 0, menuNumber++;
                    } else if (hasTitle && pick >= TO_TAB && pick <= TO_FOUND) {
                        const int to = pick == TO_FOUND ? -1 : pick - TO_TAB;
                        if (savePlace(target, to)) {
                            if (to < 0) places.erase(target);
                            else places[target] = to;
                            const std::string beside = t < 0 ? std::string() : t + 1 < (int)games.size() ? games[t + 1].id : t ? games[t - 1].id : ""; // stay where we were
                            status = title.name + tr(" is now in ", ": теперь в разделе ") + tabName(placeOf(target));
                            rebuild(beside);
                        } else status = tr("Could not save", "Не удалось сохранить");
                    } else if (hasTitle && pick == CLOSE_APP) closeApp(target), behind.erase(target), checked = 0, scanning = false;
                    else if (hasTitle && pick == INFO) {
                        if (page == 5) libGame = title, libDetails = loadDetails(title, user), page = 6; // back to the library later
                        else details = loadDetails(title, user), page = 1;
                        scroll = 0;
                    }
                    else if (pick == TAKE_OUT && opened >= 0) folders[opened].ids.erase(target), save(), rebuild("");
                    else if (hasTitle && pick == RENAME) {
                        std::string name = cleanName(keyboard(user, tr("New name", "Новое название"), present));
                        FILE *f = name.empty() ? 0 : fopen(NAMES, "a");
                        if (f) {
                            fprintf(f, "%s=%s\n", target.c_str(), name.c_str()), fclose(f);
                            for (auto &g : all)
                                if (g.id == target) g.name = name;
                            rebuild(target);
                        }
                        prev = ~0u;
                    } else if (hasTitle && pick == DELETE && !systemApp(target)) {
                        rows = {{tr("No, keep it", "Нет, оставить"), CANCEL},
                                {tr("Yes, delete ", "Да, удалить ") + target, DELETE_YES}};
                        item = 0, menuNumber++;
                    } else if (hasTitle && pick == DELETE_YES && !systemApp(target)) {
                        if (uninstall(target) == 0) removed(target, ""), status = tr("Deleted", "Удалено");
                        else status = tr("Delete failed", "Не удалось удалить");
                    }
                }
                down = 0;
            }
            bool left = down & ORBIS_PAD_BUTTON_LEFT, right = down & ORBIS_PAD_BUTTON_RIGHT;
            bool up = down & ORBIS_PAD_BUTTON_UP, dn = down & ORBIS_PAD_BUTTON_DOWN;
            bool cross = down & ORBIS_PAD_BUTTON_CROSS;
            int was = focus;
            // L1 and R1 go to the other tab from anywhere on the home screen
            const int side = opened >= 0 || focus == 11 ? 0 : down & ORBIS_PAD_BUTTON_R1 ? 1 : down & ORBIS_PAD_BUTTON_L1 ? -1 : 0;
            auto openTab = [&](int to) { // the new row comes in from the side it lies on; the light falls on its first tile
                const int way = to > tab ? 1 : -1;
                tab = to, focus = 0, status = "", m.row = 0;
                rebuild("");
                if (!games.empty()) pos = -way;
                ui::focus.way(0, 1);
                left = right = up = dn = cross = false, down = 0;
            };
            if (side && tab + side >= 0 && tab + side < TABS) openTab(tab + side);
            if (focus == 11) { // widgets: only "up" or circle leave; Options is off
                if (down & ORBIS_PAD_BUTTON_CIRCLE) up = true;
                if ((down & ORBIS_PAD_BUTTON_CROSS) && totalsReady) page = 3, libRow = libTop = 0, dirty = 2;
                down = 0, cross = left = right = dn = false;
            }
            bool onFolder = !games.empty() && counts[sel] >= 0;
            if (opened >= 0 && (down & ORBIS_PAD_BUTTON_CIRCLE) && item < 0) { // leave the folder
                std::string id = "F:" + std::to_string(opened);
                opened = -1, focus = 0, status = "", rebuild(id);
                down = 0, left = right = up = dn = cross = false;
            }
            if (focus >= 2 && focus <= 7) { // top bar; a tab opens with X, as on the PS5
                int at = 0;
                while (ui::TOP_BAR[at] != focus) at++;
                if (left && at > (opened >= 0 ? TABS : 0)) at--;
                if (right && at < 4) at++; // the last button, power
                focus = ui::TOP_BAR[at];
                if (dn) focus = 0;
                if (cross && at < TABS) {
                    if (at != tab) openTab(at);
                    else focus = 0, ui::focus.way(0, 1);
                    cross = false;
                }
            } else if (focus == 0) { // row of tiles
                if (left && sel > 0) sel--, dirty = 2;
                if (right && sel + 1 < (int)games.size()) sel++, dirty = 2;
                if (up) focus = opened >= 0 ? 5 : ui::tabFocus(tab);
                else if (dn && !games.empty()) focus = 8;
            } else if (focus == 8 || focus == 1) { // Play and "..."
                if (left) focus = 8;
                if (right) focus = 1;
                if (up) focus = 0;
                if (dn) {
                    if (onFolder) back = focus, focus = 11; // folders have no cards
                    else focus = 9;
                }
            } else if (focus == 11) { // widgets
                if (up) focus = back;
            } else { // cards
                if (dn) back = focus, focus = 11;
                if (left) focus = 9;
                if (right) focus = 10;
                if (up) focus = 8;
            }
            if (focus != was) dirty = 2;
            if (focus == 11 && was != 11 && totalsLoader.state == 0) totalsLoader.request(user, all); // fresh numbers
            if (cross && focus == 5) // this app's own settings: a page, as the PS5's
                page = 7, setItem = 0, setTop = 0, dirty = 2;
            else if (cross && focus == 6)
                rows = {{tr("Rest mode", "Режим покоя"), REST}, {tr("Turn off", "Выключить"), OFF},
                        {tr("Restart", "Перезагрузить"), RESTART}, {tr("Go to the PS4 home menu", "Выйти в меню PS4"), PS4_HOME},
                        {tr("Cancel", "Отмена"), CANCEL}},
                item = 4, menuNumber++, powerMenu = true, dirty = 2;
            else if (cross && (focus == 9 || focus == 10) && !games.empty() && counts[sel] < 0)
                details = loadDetails(games[sel], user), page = focus == 9 ? 1 : 2, scroll = 0, dirty = 2;
            else if ((down & ORBIS_PAD_BUTTON_OPTIONS) || (cross && focus == 1 && !games.empty())) {
                rows.clear(), item = 0, menuNumber++, dirty = 2, powerMenu = false;
                menuAtDots = cross && focus == 1;
                target = games.empty() || games[sel].id == LIB_ID ? "" : games[sel].id;
                auto add = [&](const char *label, Act a) { rows.push_back({label, a}); };
                if (!target.empty() && !isFolder(target) && !apps.count(target))
                    add("\xe2\x98\x85 GoldHEN Patch Menu \xe2\x98\x85", PATCHES); // games only
                if (opened >= 0) add(tr("Choose games and apps", "Выбрать игры и приложения"), PICK);
                if (isFolder(target)) {
                    add(tr("Choose games and apps", "Выбрать игры и приложения"), PICK);
                    add(tr("Create folder", "Создать папку"), NEW_FOLDER);
                    add(tr("Rename folder", "Переименовать папку"), RENAME_FOLDER);
                    add(tr("Delete folder", "Удалить папку"), DELETE_FOLDER);
                } else {
                    if (!target.empty()) {
                        if (running.count(target) && target != DCORD_ID) // known already: asking the console now held up the menu
                            add(tr("Close app", "Закрыть приложение"), CLOSE_APP); // only while it is open
                        add(tr("Information", "Сведения"), INFO);
                        add(tr("Rename", "Переименовать"), RENAME);
                    }
                    if (opened >= 0 && !target.empty()) add(tr("Remove from folder", "Убрать из папки"), TAKE_OUT);
                    if (opened < 0 && !target.empty()) add(tr("Move to another tab", "Переместить в другой раздел"), MOVE_TAB);
                    if (opened < 0) add(tr("Create folder", "Создать папку"), NEW_FOLDER);
                    if (!target.empty() && target != DCORD_ID && !systemApp(target)) add(tr("Delete", "Удалить"), DELETE);
                }
                add(tr("Cancel", "Отмена"), CANCEL);
            } else if (cross && (focus == 0 || focus == 8) && !games.empty() && games[sel].id == LIB_ID) {
                lib.open(tab), page = 5, status = "", dirty = 2;
            } else if (cross && (focus == 0 || focus == 8) && !games.empty() && counts[sel] >= 0) { // open a folder
                opened = atoi(games[sel].id.c_str() + 2), focus = 0, status = "", m.row = 0;
                rebuild("");
            } else if (cross && (focus == 0 || focus == 8) && !games.empty()) {
                std::string id = games[sel].id, other_game; // only one game can be open at a time
                if (!apps.count(id))
                    for (auto &g : all)
                        if (g.id != id && !apps.count(g.id) && running.count(g.id)) other_game = g.name;
                if (!other_game.empty())
                    status = tr("First close ", "Сначала закройте ") + other_game +
                             tr(" (Options > Close app)", " (Options > Закрыть приложение)");
                else leaving = id, m.away = m.bare = m.dark = 0, leftAt = 0; // it starts when the interface has gone
                dirty = 2;
            }
            const int screen = picking || patching ? 1 : page == 4 ? 2 : page ? 1 : 0;
            const bool ok = pressed & ORBIS_PAD_BUTTON_CROSS;
            if (wasItem >= 0) { // a popup menu was open; choosing has already sounded
                if (pressed & ORBIS_PAD_BUTTON_CIRCLE) sfx::play(sfx::PROMPT_BACK);
                else if (item >= 0 && item != wasItem && !ok) sfx::play(sfx::NAV);
            } else if (item >= 0) sfx::play(sfx::PROMPT);
            else if (screen != wasScreen) sfx::play(screen > wasScreen ? sfx::ENTER : sfx::BACK);
            else if (opened != wasFolder) sfx::play(opened >= 0 ? sfx::ENTER : sfx::BACK);
            else if ((focus == 11) != (wasFocus == 11)) sfx::play(focus == 11 ? sfx::WIDGETS_ON : sfx::WIDGETS_OFF);
            else if (ok && (picking || patching || ((focus == 0 || focus == 8) && !games.empty()))) sfx::play(sfx::ENTER);
            else if (where() != wasAt) sfx::play(sfx::NAV);
        }
        // A game starts: the interface goes in 0.17 s, then its picture comes to its full light, then the game. Dcord
        // draws its own screen, so there the light goes out instead. If we are still here two seconds later, back in.
        if (!leaving.empty()) {
            dirty = 2;
            float &light = m.bare > 0 || (plain && m.dark <= 0 && leaving != DCORD_ID) ? m.bare : m.dark;
            if (!leftAt) {
                if (m.away < 1) m.away = fminf(1, m.away + dt / 0.17f);
                else if (light < 1) light = fminf(1, light + dt / 0.25f);
                else {
                    leftAt = time;
                    if (leaving == DCORD_ID) discord::show(scene->video, pad, user);
                    const int r = leaving == DCORD_ID ? 0 : launch(leaving.c_str());
                    if (r < 0 && (unsigned)r != 0x8094000c) {
                        notify(tr("Launch error", "Ошибка запуска"), r);
                        status = tr("Could not start: see the pop-up code", "Не удалось запустить: код во всплывающем окне");
                    } else { // move it to the front
                        remember(leaving);
                        look::arrange(all);
                        rebuild(leaving), checked = 0, status = "";
                    }
                }
            } else if (time - leftAt > 2000000) {
                if (light > 0) light = fmaxf(0, light - dt / 0.25f);
                else if ((m.away -= dt / 0.17f) <= 0) m.away = 0, leaving = "";
            } else dirty = 0; // nothing moves meanwhile
        }
        // Springs, critically damped, as stiff as the PS5's: 51 for the row, 32 for what moves up and down.
        auto spring = [&](float &at, float &v, float to, float w, float still) {
            if (at == to && v == 0) return false;
            const float t = dt > 0 ? dt : 0.016f, d = at - to, c = v + w * d, gone = expf(-w * t);
            at = to + (d + c * t) * gone, v = (v - w * c * t) * gone;
            if (fabsf(to - at) < still && fabsf(v) < still * 20) at = to, v = 0;
            return true;
        };
        if (spring(pos, speed, sel, 51, 0.003f)) dirty = 2, moved = time;
        bool resting = pos == sel && time - moved > 180000; // heavy work waits until scrolling stops
        if (changed && wall.state != 1) changed = false, wall.state = 0, loaded = soft = "", wall.kept.erase("own"), wall.small.erase("own");
        if (root && resting && !busy && !page && !picking && !patching && item < 0 && leaving.empty() && time - lookedAt > 3000000) {
            lookedAt = time;
            char line[32];
            std::vector<std::string> asked;
            FILE *f = fopen(REMOVE, "r");
            while (f && fgets(line, sizeof(line), f)) line[strcspn(line, "\r\n")] = 0, asked.push_back(line);
            if (f) fclose(f), unlink(REMOVE);
            for (auto &id : asked) {
                if (!removable.count(id)) continue;
                const int r = uninstall(id);
                if (r == 0) removed(id, games.empty() ? "" : games[sel].id);
                if (FILE *out = fopen(REMOVE "d.txt", "a")) fprintf(out, "%s 0x%x\n", id.c_str(), (unsigned)r), fclose(out);
            }
        }
        // The PS5's video is the background of the system apps and of the titles with no picture of their own. Its frames go
        // to the screen as they are, without the shade a picture gets; a new one comes each eighth of a second.
        static std::string checkedId;      // the title whose picture was looked for last: its folder is not read every frame
        static bool checkedPicture = false;
        if (!games.empty() && games[sel].id != checkedId) checkedId = games[sel].id, checkedPicture = hasPicture(games[sel]);
        const bool videoNow = look::now[look::BACKGROUND] == look::PICTURES && !games.empty() && !checkedPicture;
        if (videoNow != videoShown) {
            videoShown = videoNow;
            loaded = soft = "", plain.reset(); // the picture that was asked for is not the one on the screen now
            if (videoNow) {
                loopClip.again();
                if (melt >= 1) turnFrom(0.33f); // it melts in from what was on the screen
                if (!loopClip.take(base)) ui::compose(base, 0);
            }
            dirty = 2;
        }
        if (videoShown && loopClip.take(base)) dirty = 2;
        if (wall.state == 2 && melt >= 1 && leaving.empty() && !videoShown) {
            const bool full = wall.job == Wallpaper::FULL;
            if (!games.empty() && wall.id == look::picture(games[sel]) && loaded != wall.id) { // one picture melts into the other
                turnFrom(full && soft == wall.id ? 0.2f : 0.33f);
                std::swap(base, wall.out), soft = wall.id;
                if (full) loaded = wall.id, plain = wall.plain, wall.plain.reset();
            }
            wall.state = 0;
        }
        if (wall.state == 0 && !games.empty() && leaving.empty() && !videoShown) {
            const std::string id = look::picture(games[sel]), where = look::folder(games[sel]);
            const auto small = wall.small.find(id);
            if (loaded != id) { // the picture itself if it is there; else the small copy at once, and the picture when the row rests
                if (wall.kept.count(id)) wall.request(id, where, Wallpaper::FULL);
                else if (soft != id && small != wall.small.end() && !small->second.empty()) wall.request(id, where, Wallpaper::SOFT);
                else if (resting) wall.request(id, where, Wallpaper::FULL);
            } else if (resting && look::now[look::BACKGROUND] == look::PICTURES) {
                // Then the ones on both sides, for the next move. Folders, and titles without a picture, have none.
                std::set<std::string> near;
                const ui::Game *next = 0;
                for (int i = sel - 1; i <= sel + 1; i++) {
                    if (i < 0 || i >= (int)games.size()) continue;
                    near.insert(games[i].id);
                    const auto s = wall.small.find(games[i].id);
                    if (counts[i] < 0 && !wall.kept.count(games[i].id) && (s == wall.small.end() || !s->second.empty())) next = &games[i];
                }
                for (auto k = wall.kept.begin(); k != wall.kept.end();) k = near.count(k->first) ? std::next(k) : wall.kept.erase(k);
                if (next) wall.request(next->id, next->meta, Wallpaper::BESIDE);
                else if (item < 0 && time - moved > 1000000) // nothing to do: the small copies of the others
                    for (auto &other : games)
                        if (!wall.small.count(other.id) && counts[&other - &games[0]] < 0) { wall.request(other.id, other.meta, Wallpaper::AHEAD); break; }
            }
        }
        if (root && resting && !busy && !scanning && time - checked > 1500000) { // which apps are open?
            open = systemApps(), ask.clear(), scanning = true;
            // The console names the game and the app it has open. Only a Media title can go on behind them, and asking
            // about one costs: every "no" is a line of its serial log, 12 ms, and we wait for it. So, seldom.
            if (!askedAt || time - askedAt > 15000000) {
                askedAt = time, behind.clear();
                for (auto &g : all)
                    if (found_at[g.id] == MEDIA && g.id != DCORD_ID && !open.count(g.id)) ask.push_back(g.id);
            }
        }
        if (scanning && resting && !busy && !ask.empty()) { // one per picture
            if (sceLncUtilGetAppId(ask.back().c_str()) > 0) behind.insert(ask.back());
            ask.pop_back();
        }
        if (scanning && resting && ask.empty()) {
            scanning = false, checked = time, found = behind;
            for (auto &s : open) found.insert(s.first);
            if (dcord::now().started && !dcord::now().failed) found.insert(DCORD_ID);
            if (found != running) {
                std::string started;
                for (auto &id : found)
                    if (!running.count(id)) { // newly opened (also from the PS4 menu): move to the front
                        remember(id);
                        started = id;
                    }
                if (!started.empty() && item < 0 && !picking && !patching) {
                    std::string keep = games.empty() ? "" : games[sel].id;
                    look::arrange(all);
                    rebuild(started);
                    if (games.empty() || games[sel].id != started) rebuild(keep);
                }
                running = found, dirty = 2;
                cache.clear(), shownId = ""; // trophies may have changed
            }
        }
        m.born += dt, m.row += dt, m.since += dt;
        if (!games.empty() && games[sel].id != shownId) shownId = games[sel].id, m.since = 0; // its name and its hub come in again
        if (m.born < 1.2f || m.row < 0.15f || m.since < 0.55f) dirty = 2;
        if (root && UPDATE_REPO[0] && update.state == 0 && time >= updateAt) {
            updateAt = time + 6ull * 3600 * 1000000;
            update.start();
        }
        if (update.state == 2) {
            if (update.latest.empty()) {
                char code[32];
                snprintf(code, sizeof(code), "0x%X / %X", (unsigned)update.error, (unsigned)update.verify);
                updateInfo = std::string(tr("update check failed ", "обновления не проверены ")) + code;
            } else if (update.newer()) {
                updateInfo = tr("new version ", "доступна версия ") + update.latest;
                status = std::string(tr("Update available: version ", "Доступно обновление: версия ")) + update.latest +
                         "  (github.com/" UPDATE_REPO "/releases)";
                if (firstTimeToday(update.latest, ui::clockDate))
                    notify((std::string(tr("A new version of Prospery Launcher is available: ", "Доступна новая версия Prospery Launcher: ")) + update.latest).c_str());
            } else updateInfo = tr("latest version", "последняя версия");
            update.state = 0, dirty = 2;
        }
        if (totalsLoader.state == 2) totals = totalsLoader.out, totalsReady = true, totalsLoader.state = 0, dirty = 2;
        if (m.dash != (focus == 11)) { // 0.3 s up or down
            m.dash += (focus == 11 ? dt : -dt) / 0.3f;
            m.dash = m.dash > 1 ? 1 : m.dash < 0 ? 0 : m.dash;
            dirty = 2;
        }
        if (spring(m.lift, liftSpeed, focus == 1 || focus >= 8, 32, 0.002f)) dirty = 2;
        if (turn < 1) turn = fminf(1, turn + dt / turnTime), dirty = 2;
        if (ui::warm(dt)) dirty = 2;
        // A menu or a page opens or closes: the screen as it was melts into the new one.
        const int now = item >= 0 ? 1000 + menuNumber : picking ? 1 : patching ? 2 : page ? 10 + page : 0;
        if (now != view) {
            const int t = ease(melt);
            if (melt < 1) eachRows(ui::H, [=](int y0, int y1) { for (int i = y0 * ui::W; i < y1 * ui::W; i++) fb[i] = ui::mix(from[i], fb[i], t); });
            std::swap(from, fb);
            meltTime = now >= 1000 || view >= 1000 ? 0.13f : 0.2f;
            view = now, melt = 0, turn = 1, dirty = 2;
        }
        if (melt < 1) melt = fminf(1, melt + dt / meltTime), stale = 2;
        const int pace = ui::focus.step(dt);
        busy = pace == ui::Focus::FAST || melt < 1;
        if (loader.state == 2) {
            cache[loader.game.id] = loader.out, loader.state = 0, dirty = 2;
        }
        if (loader.state == 0 && resting && !games.empty() && counts[sel] < 0 && !cache.count(games[sel].id))
            loader.request(games[sel], user);
        if (dcord::shown()) continue; // it has the screen from this moment: a picture of ours would wait for its turn for ever
        if (intro::running()) { // the start: the PS5's video, while the apps load; no picture of the launcher yet
            const bool more = intro::step(fb, dt, !games.empty());
            uint32_t *screen = (uint32_t *)scene->frameBuffers[scene->activeFrameBufferIdx];
            for (int i = 0; i < ui::W * ui::H; i++) screen[i] = fb[i] | 0x80000000;
            if (!more) // the start is over: the launcher's screen melts in from its last picture
                memcpy(from, fb, (size_t)ui::W * ui::H * 4), melt = 0, meltTime = 0.6f, stale = 2, dirty = 2;
            present();
            continue;
        }
        if (!dirty && !again && !stale && (pace == ui::Focus::STILL || (pace == ui::Focus::SLOW && time - shownAt < 30000))) {
            if (took[0].count + took[1].count >= told + 300) { // at rest, for whoever wants to know how smooth it is
                told = took[0].count + took[1].count;
                if (FILE *f = root ? fopen("/data/orbita-frames.txt", "w") : 0) {
                    const char *what[3] = {"without", "with a menu", "only the focus"};
                    for (int k = 0; k < 3; k++)
                        fprintf(f, "%s: %d pictures, %.1f ms each, at most %.1f\n", what[k], took[k].count, took[k].total / (took[k].count ? took[k].count : 1), took[k].most);
                    fclose(f);
                }
            }
            // A letter is read from the disc when it is first drawn: the first menu took 192 ms on the console. So they are
            // drawn ahead, one at a time, while nothing moves.
            const std::pair<FT_Face, int> kinds[] = {{face, 28}, {ui::light(face), 30}, {ui::light(face), 60}, {face, 24}, {face, 26}, {ui::medium(face), 28}, {ui::medium(face), 26}};
            enum { FIRST = '!', LETTERS = '~' - FIRST + 1 };
            static int ahead = 0;
            if (ahead < LETTERS * 7) ui::glyph(kinds[ahead / LETTERS].first, kinds[ahead / LETTERS].second, FIRST + ahead % LETTERS), ahead++;
            sceKernelUsleep(pace == ui::Focus::STILL ? 16000 : 8000);
            continue;
        }
        const uint64_t began = shownAt = sceKernelGetProcessTime();
        const bool whole = dirty || stale;
        std::vector<std::string> labels;
        if (item >= 0)
            for (auto &row : rows) labels.push_back(row.first);
        int below = ui::PLAY + ui::PLAY_H - (24 + 64 * (int)rows.size()); // beside "..." or beside the tile (Options)
        if (below < 20) below = 20;
        const bool inLib = page == 5; // a menu from the library stands beside the cover in focus, as in Orbita
        const int libCol = LIB_X + lib.cell % LIB_COLS * LIB_PITCH; // the left edge of that cover
        const int menuX = powerMenu ? 1300 : inLib ? (lib.cell % LIB_COLS < 3 ? libCol + LIB_COVER + 24 : libCol - 464)
                                                   : menuAtDots ? 620 : ui::NEXT,
                  menuY = powerMenu ? 140 : inLib ? 180 : menuAtDots ? below : ui::ROW;
        if (!dirty && again && item >= 0) ui::panel(0, face, labels, item, menuX, menuY, menuNumber), ui::focus.take();
        again = false;
        if (dirty) {
        dirty = 0, stale = 2;
        std::string card1, card2;
        int percent = -1;
        if (!games.empty() && cache.count(games[sel].id)) cardText(cache[games[sel].id], card1, card2, percent);
        if (!games.empty() && games[sel].id == DCORD_ID) card1 = dcordLine;
        if (!games.empty() && games[sel].id == LIB_ID) card1 = tr("Games and apps", "Игры и приложения");
        if (picking)
            drawPicker(fb, face, base, folders[pickFolder].name, all, placeOf, folders, pickFolder, chosen, pickRow, pickTop);
        else if (patching) drawPatches(fb, face, base, patchGame, patchVersion, patches, patchRow, patchError);
        else if (page == 7 || page == 8)
            settings::draw(fb, face, base, page == 7 ? tr("Settings", "Настройки") : tr("Customize", "Оформление"),
                           page == 7 ? settings::launcher(settingsState()) : settings::customize(), setItem, setTop);
        else if (page == 9) settings::draw(fb, face, base, tr("Notifications", "Уведомления"), quick::notifications(), setItem, setTop);
        else if (page == 5) lib.draw(fb, face, base, all, apps, running, status);
        else if (page == 6) drawDetails(fb, face, base, libGame, libDetails, scroll, 1); // information of a title in the library
        else if (page == 3) drawLibrary(fb, face, base, totals, all, libRow, libTop);
        else if (page == 4) drawDetails(fb, face, base, libGame, libDetails, scroll, 2);
        else if (page) drawDetails(fb, face, base, games[sel], details, scroll, page);
        else {
            static const std::vector<std::string> tabs = {tabName(GAMES), tabName(MEDIA), tabName(HOMEBREW)};
            const ui::Paper behind = m.bare > 0 ? ui::Paper{base, plain.get(), ease(m.bare)} : ui::Paper{from, base, ease(turn)};
            ui::draw(fb, face, games, counts, opened >= 0 ? folders[opened].name : "", sel, pos, behind, status, focus, tabs, tab,
                     running, hen, card1, card2, percent);
            if (m.dash > 0) drawDash(fb, face, totals, totalsReady, connected, m.dash);
        }
        if (item >= 0) { // what is behind a menu steps back
            eachRows(ui::H, [=](int y0, int y1) { for (int i = y0 * ui::W; i < y1 * ui::W; i++) fb[i] = ui::mix(fb[i], 0x04060c, 135); });
            ui::panel(fb, face, labels, item, menuX, menuY, menuNumber);
        }
        if (quickBar.open) quick::draw(fb, face, quickBar); // over whatever is on the screen, the focus included
        ui::focus.take();
        }
        // The last picture goes to the screen. When only the focus lives, just what is around it does.
        const int index = scene->activeFrameBufferIdx, t = ease(melt);
        uint32_t *screen = (uint32_t *)scene->frameBuffers[index];
        std::vector<ui::Area> around = ui::focus.areas(), areas = around;
        if (stale) {
            eachRows(ui::H, [=](int y0, int y1) {
                if (t >= 255) for (int i = y0 * ui::W; i < y1 * ui::W; i++) screen[i] = fb[i] | 0x80000000;
                else for (int i = y0 * ui::W; i < y1 * ui::W; i++) screen[i] = ui::mix(from[i], fb[i], t) | 0x80000000;
            });
            stale--;
        } else areas.insert(areas.end(), litAt[index].begin(), litAt[index].end());
        litAt[index] = around;
        ui::focus.prepare();
        for (const ui::Area &r : areas) {
            auto part = [=](int y0, int y1) {
                for (int y = r.y0 + y0; y < r.y0 + y1; y++) {
                    const uint32_t *a = from + y * ui::W, *b = fb + y * ui::W;
                    uint32_t *c = lit + y * ui::W;
                    if (t >= 255) memcpy(c + r.x0, b + r.x0, (r.x1 - r.x0) * 4);
                    else for (int x = r.x0; x < r.x1; x++) c[x] = ui::mix(a[x], b[x], t);
                }
                ui::focus.rows(lit, {r.x0, r.y0 + y0, r.x1, r.y0 + y1});
                for (int y = r.y0 + y0; y < r.y0 + y1; y++)
                    for (int x = r.x0; x < r.x1; x++) screen[y * ui::W + x] = lit[y * ui::W + x] | 0x80000000;
            };
            if ((r.x1 - r.x0) * (r.y1 - r.y0) > 100000) eachRows(r.y1 - r.y0, part);
            else part(0, r.y1 - r.y0);
        }
        const double cost = (sceKernelGetProcessTime() - began) / 1000.0;
        auto &mine = took[whole ? item >= 0 : 2];
        mine.count++, mine.total += cost, mine.most = cost > mine.most ? cost : mine.most;
        scene->SubmitFlip(frame);
        scene->FrameWait(frame);
        scene->FrameBufferSwap();
        frame++;
    }
}
