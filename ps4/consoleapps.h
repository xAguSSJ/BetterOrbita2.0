// The console's own apps (Remote Play, the gallery, the Store, Explorar...). They are the NPXS titles on its home
// screen, listed in app.db: that file is only read, never changed. Each one's name and picture are in its own folder.
#pragma once
#include <algorithm>
#include <cctype>
#include <set>
#include "console_icons.h"
#include "tile_icons.h"
#include "details.h"
#include "games.h"
#define APP_DB "/system_data/priv/mms/app.db"
#define HOMEBREW_STORE "NPXS39041" // an app of the home row like the others: found by its id
#define GOLDHEN_ID "G:"            // the GoldHEN tile of the home row: it opens GoldHEN's own page, and is not played
#define GOLDHEN_PAGE "pssettings:play?mode=settings&function=goldhen_menu" // page name from Orbita's source

// The console's own titles can be opened and renamed, but never uninstalled.
static bool systemApp(const std::string &id) { return !id.compare(0, 4, "NPXS"); }

static std::string storeId, exploreId; // the PlayStation Store and Explorar of this console, once consoleGames has found them

// The titles kept at the start of the home row on every tab: the PlayStation Store, then Explorar, which is the one
// selected when the launcher starts
static std::vector<std::string> pinnedIds() {
    std::vector<std::string> ids;
    if (!storeId.empty()) ids.push_back(storeId);
    if (!exploreId.empty()) ids.push_back(exploreId);
    return ids;
}
static bool pinnedApp(const std::string &id) {
    for (auto &p : pinnedIds())
        if (p == id) return true;
    return false;
}

// in-memory copy of app.db, the same way the trophy database is read
static sqlite3 *openAppDb() {
    uint64_t size = fileSize(APP_DB);
    unsigned char *data = size > 20 ? (unsigned char *)sqlite3_malloc64(size) : 0;
    FILE *f = data ? fopen(APP_DB, "rb") : 0;
    bool ok = f && fread(data, 1, size, f) == size;
    if (f) fclose(f);
    if (!ok) return sqlite3_free(data), nullptr;
    data[18] = data[19] = 1;
    sqlite3 *db = 0;
    sqlite3_open(":memory:", &db);
    if (sqlite3_deserialize(db, "main", data, size, size, SQLITE_DESERIALIZE_FREEONCLOSE | SQLITE_DESERIALIZE_READONLY) != SQLITE_OK)
        return sqlite3_close(db), nullptr;
    return db;
}

// The NPXS titles of this user's home screen, with the name app.db gives each. isVisible is the console's own flag for
// hiding a title from the home screen; it is used when this version of app.db has it.
static std::vector<std::pair<std::string, std::string>> consoleTitles(int user) {
    std::vector<std::pair<std::string, std::string>> out;
    pthread_mutex_lock(&trophyLock); // SQLite is built single-threaded
    sqlite3 *db = openAppDb();
    sqlite3_stmt *s = 0;
    char q[256];
    snprintf(q, sizeof(q), "SELECT titleId, titleName FROM tbl_appbrowse_%010d WHERE titleId LIKE 'NPXS%%' AND isVisible = 1", user);
    if (!db || sqlite3_prepare_v2(db, q, -1, &s, 0) != SQLITE_OK) {
        sqlite3_finalize(s), s = 0;
        snprintf(q, sizeof(q), "SELECT titleId, titleName FROM tbl_appbrowse_%010d WHERE titleId LIKE 'NPXS%%'", user);
        if (!db || sqlite3_prepare_v2(db, q, -1, &s, 0) != SQLITE_OK) s = 0;
    }
    while (s && sqlite3_step(s) == SQLITE_ROW) out.push_back({column(s, 0), column(s, 1)});
    sqlite3_finalize(s);
    sqlite3_close(db);
    pthread_mutex_unlock(&trophyLock);
    return out;
}

// Which of the console's own titles the launcher shows. The ids differ between firmwares, so the names are used too,
// in any language; the rest of the console's titles stay out of the launcher.
enum { OWN_HIDDEN, OWN_REMOTE_PLAY, OWN_GALLERY, OWN_EXPLORE, OWN_STORE, OWN_PLUS, OWN_HOMEBREW };
static std::string lowerCase(std::string s) {
    for (auto &c : s) c = (char)tolower((unsigned char)c);
    return s;
}
static int shownKind(const std::string &id, const std::string &name) {
    if (id == HOMEBREW_STORE) return OWN_HOMEBREW;
    const std::string n = lowerCase(name);
    auto has = [&](const char *word) { return n.find(word) != std::string::npos; };
    if (has("remote")) return OWN_REMOTE_PLAY;
    if (has("galer") || has("gallery") || has("foto") || has("photo")) return OWN_GALLERY;
    if (has("explor")) return OWN_EXPLORE;
    if (has("store") && !has("homebrew")) return OWN_STORE; // the PlayStation Store, not the Homebrew one
    if (has("plus") && (has("playstation") || has("ps"))) return OWN_PLUS;
    return OWN_HIDDEN;
}

// A picture kept in the program, in the size of the icons in memory (ui::ICON); NULL if it cannot be read
static uint32_t *embeddedIcon(const unsigned char *png, size_t size) {
    int w = 0, h = 0, c = 0;
    unsigned char *s = stbi_load_from_memory(png, (int)size, &w, &h, &c, 3);
    const int n = ui::ICON;
    uint32_t *out = (uint32_t *)malloc((size_t)n * n * 4);
    for (int i = 0; out && i < n * n; i++)
        out[i] = s && w == n && h == n ? (uint32_t)(s[i * 3] << 16 | s[i * 3 + 1] << 8 | s[i * 3 + 2]) : 0x1c2c55;
    stbi_image_free(s);
    return out;
}

// The picture of the GoldHEN tile, made once and kept for the whole run
static uint32_t *goldhenTile() {
    static uint32_t *tile = embeddedIcon(GOLDHEN_PNG_TILE, sizeof(GOLDHEN_PNG_TILE));
    return tile;
}

// Adds the console's own apps that the launcher shows (Remote Play, the gallery, Explorar, the PlayStation Store, PS Plus
// and the Homebrew Store), sorted by name with the rest. Their folder is on /system when it has one.
static void consoleGames(int user, std::vector<ui::Game> &list) {
    std::set<std::string> have;
    for (auto &g : list) have.insert(g.id);
    for (auto &t : consoleTitles(user)) {
        const std::string &id = t.first;
        if (id.size() != 9 || have.count(id)) continue;
        const std::string system = "/system/vsh/app/" + id + "/sce_sys";
        const std::string meta = access((system + "/param.sfo").c_str(), F_OK) == 0 ? system : "/system_data/priv/appmeta/" + id;
        char key[16];
        snprintf(key, sizeof(key), "TITLE_%02d", g_language); // the title in the system language, if it has one
        std::string name = g_language >= 0 ? sfoGet(meta + "/param.sfo", key) : "";
        if (name.empty()) name = sfoGet(meta + "/param.sfo", "TITLE");
        if (name.empty()) name = t.second.empty() ? id : t.second;
        int kind = shownKind(id, name);
        if (kind == OWN_HIDDEN) kind = shownKind(id, t.second);
        if (kind == OWN_HIDDEN) continue;
        uint32_t *icon = kind == OWN_REMOTE_PLAY ? embeddedIcon(REMOTE_PNG, sizeof(REMOTE_PNG))
                       : kind == OWN_GALLERY     ? embeddedIcon(PHOTOS_PNG, sizeof(PHOTOS_PNG))
                       : kind == OWN_EXPLORE     ? embeddedIcon(EXPLORE_PNG, sizeof(EXPLORE_PNG))
                       : kind == OWN_STORE       ? embeddedIcon(STORE_PNG, sizeof(STORE_PNG))
                                                 : image(meta + "/icon0.png", ui::ICON, ui::ICON);
        if (kind == OWN_EXPLORE && exploreId.empty()) exploreId = id;
        if (kind == OWN_STORE && storeId.empty()) storeId = id;
        list.push_back({id, name, meta, icon});
        have.insert(id);
    }
    std::sort(list.begin(), list.end(), [](const ui::Game &a, const ui::Game &b) { return a.name < b.name; });
}
