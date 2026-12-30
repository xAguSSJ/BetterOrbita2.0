// Recent order, PS4 settings, power, background wallpaper loading
#pragma once
#include <pthread.h>
#include <errno.h>
#include <signal.h>
#include <atomic>
#include <map>
#include <memory>
#include "games.h"
#define RECENT "/user/data/ifps5_recent.txt"

static void sortRecent(std::vector<ui::Game> &games) { // last launched first
    std::map<std::string, int> rank;
    char line[64];
    int n = 0;
    FILE *f = fopen(RECENT, "r");
    while (f && fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\n")] = 0;
        rank[line] = ++n;
    }
    if (f) fclose(f);
    std::stable_sort(games.begin(), games.end(), [&](const ui::Game &a, const ui::Game &b) { return rank[a.id] > rank[b.id]; });
}
static void remember(const std::string &id) {
    FILE *f = fopen(RECENT, "a");
    if (f) fprintf(f, "%s\n", id.c_str()), fclose(f);
}
static void openSettings(int user, const char *uri = "pssettings:play?mode=settings") {
    const char *lib = "/system/common/lib/libSceShellUIUtil.sprx";
    int (*init)() = (int (*)())sym(lib, "sceShellUIUtilInitialize");
    int (*run)(const char *, void *) = (int (*)(const char *, void *))sym(lib, "sceShellUIUtilLaunchByUri");
    struct { uint32_t size, user; } p = {sizeof(p), (uint32_t)user};
    if (!init || !run) return notify(tr("Settings are not available", "Настройки недоступны"));
    init();
    int r = run(uri, &p);
    if (r < 0) notify(tr("Settings error", "Ошибка настроек"), r);
}
// signals to SceSysCore (pid 1), the way Itemzflow does it: needs the jailbreak
enum { POWER_REST = 1, POWER_RESTART = 30, POWER_OFF = 31 };
static void power(int signal) {
    if (kill(1, signal)) notify(tr("Power error", "Ошибка питания"), errno);
}
extern "C" int sceLncUtilGetAppId(const char *id);
extern "C" int sceLncUtilKillApp(int app);
extern "C" int sceLncUtilGetAppTitleId(int app, char *title);
// title ids of the game (big app) and media app (mini app) the system has open
static std::map<std::string, int> systemApps() {
    std::map<std::string, int> out;
    for (int app : {sceSystemServiceGetAppIdOfBigApp(), sceSystemServiceGetAppIdOfMiniApp()}) {
        char title[32] = {0};
        if (app > 0 && sceLncUtilGetAppTitleId(app, title) == 0 && strcmp(title, APP_ID)) out[title] = app;
    }
    return out;
}
static void closeApp(const std::string &id) {
    int app = sceLncUtilGetAppId(id.c_str());
    std::map<std::string, int> open = systemApps();
    if (open.count(id)) app = open[id];
    if (app <= 0) return notify(tr("Close: this app is not running", "Приложение не запущено"), app);
    int r = sceSystemServiceKillApp(app, -1, 0, 0); // same call as the original Itemzflow
    if (r != 0) r = sceLncUtilKillApp(app);
    notify(r < 0 ? tr("Close error", "Ошибка закрытия") : tr("App closed", "Приложение закрыто"), r < 0 ? r : 0);
}
// The picture behind the interface, read in a thread so scrolling never stalls. A PNG of the whole screen takes
// longer than a move to the next tile, so the ones beside it are read ahead and kept. For whoever scrolls faster
// than that there is a small copy of every picture: it comes at once, out of focus, and the sharp one melts over it.
typedef std::shared_ptr<uint32_t> Picture;
struct Wallpaper {
    enum { FULL, SOFT, AHEAD, BESIDE };   // AHEAD: only the small copy, for later; BESIDE: the sharp one, for later
    enum { SW = ui::W / 8, SH = ui::H / 8 };
    std::atomic<int> state{0}; // 0 idle, 1 working, 2 ready
    int job = FULL;
    std::string id, meta;
    std::atomic<bool> sky{false}; // a title with no picture of its own shows the PS5's background, not the plain one
    uint32_t *out = 0; // a whole screen, given by who uses it
    Picture plain; // after FULL: the picture itself, with all its light
    std::map<std::string, Picture> kept; // sharp ones, 8 MB each. Only while idle, or in the thread; so is "small"
    std::map<std::string, std::vector<uint32_t>> small; // empty: the title has no picture
    static uint32_t *read(const std::string &meta) {
        uint32_t *img = 0;
        for (const char *name : {"/pic1.png", "/pic0.png", "/pic1.jpg", ".png", ".jpg"}) // the last two: the user's own
            if (!img && !meta.empty()) img = image(meta + name, ui::W, ui::H);
        return img;
    }
    void keepSmall(const uint32_t *img) {
        std::vector<uint32_t> &s = small[id];
        if (!img || !s.empty()) return;
        s.resize(SW * SH);
        for (int y = 0; y < SH; y++)
            for (int x = 0; x < SW; x++) {
                unsigned sum[3] = {0, 0, 0};
                for (int j = 0; j < 8; j++)
                    for (int i = 0; i < 8; i++) {
                        const uint32_t c = img[(y * 8 + j) * ui::W + x * 8 + i];
                        sum[0] += c >> 16 & 255, sum[1] += c >> 8 & 255, sum[2] += c & 255;
                    }
                s[y * SW + x] = sum[0] / 64 << 16 | sum[1] / 64 << 8 | sum[2] / 64;
            }
        // Out of focus, or its 240 x 135 dots show as squares on a television: a mean of 7, twice each way.
        std::vector<uint32_t> t(s.size());
        for (int pass = 0; pass < 4; pass++, s.swap(t)) {
            const int step = pass & 1 ? SW : 1, n = pass & 1 ? SH : SW, lines = pass & 1 ? SW : SH, next = pass & 1 ? 1 : SW;
            for (int l = 0; l < lines; l++)
                for (int i = 0; i < n; i++) {
                    unsigned sum[3] = {0, 0, 0};
                    for (int k = i - 3; k <= i + 3; k++) {
                        const uint32_t c = s[l * next + (k < 0 ? 0 : k >= n ? n - 1 : k) * step];
                        sum[0] += c >> 16 & 255, sum[1] += c >> 8 & 255, sum[2] += c & 255;
                    }
                    t[l * next + i * step] = sum[0] / 7 << 16 | sum[1] / 7 << 8 | sum[2] / 7;
                }
        }
    }
    static uint32_t *enlarge(const std::vector<uint32_t> &s) {
        uint32_t *img = s.empty() ? 0 : (uint32_t *)malloc((size_t)ui::W * ui::H * 4);
        for (int y = 0; img && y < ui::H; y++) {
            const int v = y * 32 - 112 < 0 ? 0 : y * 32 - 112 > (SH - 1) * 256 - 1 ? (SH - 1) * 256 - 1 : y * 32 - 112;
            const uint32_t *a = &s[(v >> 8) * SW], *b = a + SW;
            uint32_t left = 0, right = 0;
            for (int x = 0, at = -1; x < ui::W; x++) {
                const int u = x * 32 - 112 < 0 ? 0 : x * 32 - 112 > (SW - 1) * 256 - 1 ? (SW - 1) * 256 - 1 : x * 32 - 112;
                if (u >> 8 != at) at = u >> 8, left = ui::mix(a[at], b[at], v & 255), right = ui::mix(a[at + 1], b[at + 1], v & 255);
                img[y * ui::W + x] = ui::mix(left, right, u & 255);
            }
        }
        return img;
    }
    static void *work(void *arg) {
        Wallpaper *w = (Wallpaper *)arg;
        Picture &old = w->kept[w->id];
        const Picture img = w->job == SOFT ? Picture(enlarge(w->small[w->id]), free) : old ? old : Picture(read(w->meta), free);
        if (w->job != SOFT) w->keepSmall(img.get());
        if (w->job == FULL || w->job == BESIDE) old = img;
        if (!old) w->kept.erase(w->id);
        const uint32_t *fill = w->sky ? ui::backdrop : 0; // no picture of its own: the PS5's background, if it is in the modes that have it
        if (w->job == FULL || w->job == SOFT) ui::compose(w->out, img ? img.get() : fill);
        if (w->job == FULL) w->plain = img;
        w->state = w->job == AHEAD || w->job == BESIDE ? 0 : 2;
        return 0;
    }
    void request(const std::string &picture, const std::string &where, int what) {
        id = picture, meta = where, job = what, state = 1;
        pthread_t t;
        if (pthread_create(&t, 0, work, this)) state = 0;
        else pthread_detach(t);
    }
};
