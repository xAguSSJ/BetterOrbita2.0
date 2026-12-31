// Installed titles, their art, and PS-button daemon install
#pragma once
#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <string>
#include <vector>
#include <algorithm>
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#include "stb_image.h"
#include "system.h"
#include "ui.h"

static std::string sfoGet(const std::string &path, const char *key) {
    std::vector<char> buffer(65536, 0); // local: also called from the loading thread
    char *b = buffer.data();
    std::string real = path; // the system keeps param.sfo under /system_data
    if (!real.compare(0, 14, "/user/appmeta/")) real.replace(0, 14, "/system_data/priv/appmeta/");
    FILE *f = fopen(real.c_str(), "rb");
    if (!f) f = fopen(path.c_str(), "rb");
    if (!f) return "";
    size_t n = fread(b, 1, buffer.size() - 1, f);
    fclose(f);
    b[n] = 0;
    auto u32 = [&](size_t o) { uint32_t v = 0; if (o + 4 <= n) memcpy(&v, b + o, 4); return v; };
    uint32_t keys = u32(8), data = u32(12), count = u32(16);
    for (uint32_t i = 0; i < count && i < 64; i++) {
        size_t e = 20 + i * 16, k = keys + (u32(e) & 0xffff), v = data + u32(e + 12);
        if (k < n && v < n && !strcmp(b + k, key)) return b + v;
    }
    return "";
}
// loads a picture into a w*h XRGB buffer, averaged when it is larger, smooth when it is smaller; NULL if missing
static uint32_t *image(const std::string &path, int w, int h) {
    int iw, ih, c;
    unsigned char *p = stbi_load(path.c_str(), &iw, &ih, &c, 3);
    if (!p) return 0;
    uint32_t *out = (uint32_t *)malloc((size_t)w * h * 4);
    const bool larger = iw >= w && ih >= h;
    for (int y = 0; out && !larger && y < h; y++) {
        const int v = std::min(std::max((int)((y * 2 + 1) * 128ll * ih / h) - 128, 0), (ih - 1) * 256), j = std::min(v >> 8, std::max(ih - 2, 0));
        const unsigned char *a = p + (size_t)j * iw * 3, *b = ih > 1 ? a + iw * 3 : a;
        for (int x = 0; x < w; x++) {
            const int u = std::min(std::max((int)((x * 2 + 1) * 128ll * iw / w) - 128, 0), (iw - 1) * 256), i = std::min(u >> 8, std::max(iw - 2, 0)), next = iw > 1 ? 3 : 0;
            auto at = [&](const unsigned char *s) { return (uint32_t)(s[i * 3] << 16 | s[i * 3 + 1] << 8 | s[i * 3 + 2]); };
            const int s = std::min(u - i * 256, 255), t = std::min(v - j * 256, 255);
            out[y * w + x] = ui::mix(ui::mix(at(a), at(a + next), s), ui::mix(at(b), at(b + next), s), t);
        }
    }
    for (int y = 0; out && larger && y < h; y++)
        for (int x = 0; x < w; x++) {
            const int x0 = x * iw / w, x1 = std::max(x0 + 1, (x + 1) * iw / w), y0 = y * ih / h, y1 = std::max(y0 + 1, (y + 1) * ih / h);
            unsigned sum[3] = {0, 0, 0}, n = (x1 - x0) * (y1 - y0);
            for (int j = y0; j < y1; j++) {
                const unsigned char *s = p + ((size_t)j * iw + x0) * 3;
                for (int i = x0; i < x1; i++, s += 3) sum[0] += s[0], sum[1] += s[1], sum[2] += s[2];
            }
            out[y * w + x] = sum[0] / n << 16 | sum[1] / n << 8 | sum[2] / n;
        }
    stbi_image_free(p);
    return out;
}
static void scan(std::vector<ui::Game> &list, const char *apps, const std::string &meta) {
    DIR *d = opendir(apps);
    if (!d) return;
    while (dirent *e = readdir(d)) {
        std::string id = e->d_name, dir = meta + id;
        if (id.size() != 9 || id == APP_ID) continue;
        char key[16];
        snprintf(key, sizeof(key), "TITLE_%02d", g_language); // title in the system language, if the game has one
        std::string name = g_language >= 0 ? sfoGet(dir + "/param.sfo", key) : "";
        if (name.empty()) name = sfoGet(dir + "/param.sfo", "TITLE");
        if (name.empty()) name = id;
        list.push_back({id, name, dir, image(dir + "/icon0.png", ui::ICON, ui::ICON)});
    }
    closedir(d);
}
static std::vector<ui::Game> loadGames() {
    std::vector<ui::Game> list;
    scan(list, "/user/app", "/user/appmeta/");
    scan(list, "/mnt/ext0/user/app", "/user/appmeta/external/");
    std::sort(list.begin(), list.end(), [](const ui::Game &a, const ui::Game &b) { return a.name < b.name; });
    return list;
}
static bool sameFile(const std::string &a, const std::string &b) {
    FILE *x = fopen(a.c_str(), "rb"), *y = fopen(b.c_str(), "rb");
    bool same = x && y;
    char p[4096], q[4096];
    while (same) {
        size_t n = fread(p, 1, sizeof(p), x), m = fread(q, 1, sizeof(q), y);
        same = n == m && !memcmp(p, q, n);
        if (!n) break;
    }
    if (x) fclose(x);
    if (y) fclose(y);
    return same;
}
static bool copy(const std::string &from, const std::string &to) {
    int in = open(from.c_str(), O_RDONLY), out = in < 0 ? -1 : open(to.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0777);
    static char b[65536];
    ssize_t n = -1;
    if (out >= 0)
        while ((n = read(in, b, sizeof(b))) > 0)
            if (write(out, b, n) != n) { n = -1; break; }
    if (in >= 0) close(in);
    if (out >= 0) {
        if (fsync(out) != 0) n = -1;
        close(out);
    }
    if (n == 0 && !sameFile(from, to)) n = -1; // read back: a half written file must not be started
    if (n != 0) notify((tr("Copy failed: ", "Ошибка копирования: ") + from).c_str());
    return n == 0;
}
static bool remountSystem() { // nmount with MNT_UPDATE, read-write
    const char *kv[] = {"fstype", "exfatfs", "fspath", "/system", "from", "/dev/da0x4.crypt", "large", "yes",
                        "timezone", "static", "async", "", "ignoreacl", "", "dirmask", "511", "mask", "511"};
    iovec v[18];
    for (int i = 0; i < 18; i++) v[i] = {(void *)kv[i], strlen(kv[i]) + 1};
    long r;
    unsigned char failed;
    long flags = 0x10000; // MNT_UPDATE, third argument goes in rdx
    asm volatile("syscall; setc %1" : "=a"(r), "=q"(failed), "+d"(flags) : "a"(378L), "D"(v), "S"(18L)
                 : "rcx", "r8", "r9", "r10", "r11", "memory");
    if (failed) notify(tr("Remount /system failed, errno", "Не удалось перемонтировать /system, errno"), (unsigned)r);
    return !failed;
}
static bool installDaemon() {
    const std::string app = "/mnt/sandbox/pfsmnt/" APP_ID "-app0/", dst = "/system/vsh/app/" DAEMON_ID "/";
    const std::pair<std::string, std::string> files[] = { // the program itself last: it starts only with the rest in place
        {app + "Media/jb.prx", dst + "Media/jb.prx"},
        {app + "sce_module/libc.prx", dst + "sce_module/libc.prx"},
        {app + "sce_module/libSceFios2.prx", dst + "sce_module/libSceFios2.prx"},
        {"/system/vsh/app/NPXS21007/sce_sys/param.sfo", dst + "sce_sys/param.sfo"},
        {app + "daemon/daemon.self", dst + "eboot.bin"}};
    bool writable = false;
    for (auto &f : files) {
        if (sameFile(f.first, f.second)) continue; // nothing to change: /system stays read-only
        if (!writable) {
            if (!remountSystem()) return false;
            for (const char *s : {"", "sce_sys", "sce_module", "Media"}) mkdir((dst + s).c_str(), 0777);
            writable = true;
        }
        if (!copy(f.first, f.second)) return false;
    }
    return true;
}
static const char *setRedirect(bool on) {
    if (!on) {
        int off = open(PIN_OFF, O_WRONLY | O_CREAT, 0777); // remember the choice
        if (off >= 0) close(off);
        unlink(FLAG);
        return tr("Main menu is not pinned", "Главное меню не зафиксировано");
    }
    unlink(PIN_OFF);
    if (!installDaemon()) return tr("Could not pin the main menu", "Не удалось зафиксировать главное меню");
    int f = open(FLAG, O_WRONLY | O_CREAT, 0777);
    if (f < 0) return tr("Could not write settings", "Не удалось записать настройки");
    close(f);
    int r = launch(DAEMON_ID);
    if (r < 0 && (unsigned)r != 0x8094000c) { // 0x8094000c: already running
        notify(tr("Daemon start error", "Ошибка запуска службы"), r);
        return tr("The main menu pin did not start", "Фиксация главного меню не запустилась");
    }
    return tr("Main menu pinned: the PS button opens Prospery Launcher", "Главное меню зафиксировано: кнопка PS открывает Prospery Launcher");
}
static bool daemonAlive() {
    FILE *f = fopen(BEAT, "r");
    long long t = 0;
    if (f) {
        if (fscanf(f, "%lld", &t) != 1) t = 0;
        fclose(f);
    }
    return t && llabs((long long)time(0) - t) < 10;
}
// pinned unless the user switched it off; restarts a dead or outdated daemon
static void ensurePin() {
    if (access(PIN_OFF, F_OK) == 0) return;
    bool current = sameFile("/mnt/sandbox/pfsmnt/" APP_ID "-app0/daemon/daemon.self", "/system/vsh/app/" DAEMON_ID "/eboot.bin");
    if (current && access(FLAG, F_OK) == 0 && daemonAlive()) return;
    unlink(FLAG); // a daemon that is still running leaves when the flag is gone
    unlink(BEAT);
    sceKernelUsleep(1200000);
    if (!current) { // first start or a new version: install it
        const char *result = setRedirect(true);
        if (access(FLAG, F_OK) != 0) notify(result);
        return;
    }
    int f = open(FLAG, O_WRONLY | O_CREAT, 0777);
    if (f >= 0) close(f);
    int r = launch(DAEMON_ID);
    if (r < 0 && (unsigned)r != 0x8094000c) notify(tr("Daemon start error", "Ошибка запуска службы"), r);
}
