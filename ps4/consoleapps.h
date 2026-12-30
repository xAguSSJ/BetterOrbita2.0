// The console's own apps (Remote Play, Media Gallery, the web browser...). They are the NPXS titles on its home screen,
// listed in app.db: that file is only read, never changed. Each one's name and picture are in its own folder.
#pragma once
#include <algorithm>
#include <set>
#include "details.h"
#include "games.h"
#define APP_DB "/system_data/priv/mms/app.db"

// The console's own titles can be opened and renamed, but never uninstalled.
static bool systemApp(const std::string &id) { return !id.compare(0, 4, "NPXS"); }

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

// Adds the console's own apps to the list, sorted by name with the rest. Their folder is on /system when it has one.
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
        list.push_back({id, name, meta, image(meta + "/icon0.png", ui::ICON, ui::ICON)});
        have.insert(id);
    }
    std::sort(list.begin(), list.end(), [](const ui::Game &a, const ui::Game &b) { return a.name < b.name; });
}
