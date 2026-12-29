// Shared by the app and the PS-button daemon (jailbroken console only)
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string>
#include <vector>
static std::vector<std::string> history; // this app's own notifications
#include <unistd.h>
#include <orbis/libkernel.h>
#include <orbis/UserService.h>
#include <orbis/SystemService.h>
#include "i18n.h"
#define APP_ID "IFPS00001"
#define DAEMON_ID "IFPS00002"
#define FLAG "/user/data/ifps5_redirect"
#define PIN_OFF "/user/data/ifps5_redirect_off" // the user switched the pin off
#define BEAT "/user/data/ifps5_alive"           // the daemon writes the time here while it reads the pad

// linked at build time (library libSceLncUtil inside libSceSystemService);
// sceKernelDlsym cannot find these
extern "C" int sceLncUtilInitialize(void);

static void notify(const char *what, unsigned code = 0) { // system pop-up
    OrbisNotificationRequest r = {};
    r.targetId = -1;
    snprintf(r.message, sizeof(r.message), code ? "%s 0x%08X" : "%s", what, code);
    history.push_back(r.message);
    sceKernelSendNotificationRequest(0, &r, sizeof(r), 0);
}
static void *sym(const char *module, const char *name) {
    int h = sceKernelLoadStartModule(module, 0, 0, 0, 0, 0);
    void *f = 0;
    if (h > 0) sceKernelDlsym(h, name, &f);
    return f;
}
static uint64_t jail[16]; // what the process was before: its rights, its prison and its folders
static bool jailed = true;
static bool goldhen(long command) { // GoldHEN SDK: syscall 500; 2 leaves the sandbox, 3 goes back into it
    long r;
    unsigned char failed;
    asm volatile("syscall; setc %1" : "=a"(r), "=q"(failed) : "a"(500L), "D"(command), "S"(jail)
                 : "rcx", "rdx", "r8", "r9", "r10", "r11", "memory");
    return !failed && r == 0;
}
// Before the process ends: the kernel gives back the prison and the folders it finds in it, and those outside
// the sandbox were never counted for this process. Apollo Save Tool does the same right before its exit.
static void rejail() {
    if (!jailed) jailed = true, goldhen(3);
}
static bool jailbreak() {
    if (goldhen(2)) {
        jailed = false;
        if (access("/user/app", F_OK) == 0) return true;
    }
    // fallback: jb.prx from the original Itemzflow
    int (*jb)() = (int (*)())sym("/app0/Media/jb.prx", "jailbreak_me");
    return jb && jb() == 0;
}
// Ends this program the way the console wants it. The call only asks and comes back at once; from then on the
// console takes the screen and the memory away, so nothing may be drawn or read any more (a crash, 26.12.2026).
static void leave() {
    rejail();
    sceSystemServiceLoadExec("exit", 0);
    for (;;) sceKernelUsleep(1000000);
}
static void lncReady() {
    static bool ready = false;
    if (!ready) sceLncUtilInitialize(), ready = true;
}
// The autostart payload cannot look the LncUtil functions up by name. The app has them, so it
// saves which system module they are in and where inside it; that holds in every process.
// (Ported from Orbita by kiabi-design, GPL-3.0.)
#define LNC_FILE "/user/data/ifps5_lnc.txt"
static bool saveLncPlace(char *what, size_t room) { // "module init launch", also for app.log
    const char *init = (const char *)&sceLncUtilInitialize, *start = (const char *)&sceLncUtilLaunchApp;
    OrbisKernelModule list[256];
    size_t count = 0;
    snprintf(what, room, "not found");
    if (sceKernelGetModuleList(list, 256, &count) != 0) return false;
    for (size_t i = 0; i < count && i < 256; i++) {
        OrbisKernelModuleInfo m = {};
        m.size = sizeof(m);
        if (sceKernelGetModuleInfo(list[i], &m) != 0) continue;
        const char *base = (const char *)m.segmentInfo[0].address; // the code
        const size_t size = m.segmentInfo[0].size;
        if (start < base || start >= base + size || init < base || init >= base + size) continue;
        snprintf(what, room, "%.200s %ld %ld", m.name, (long)(init - base), (long)(start - base));
        FILE *f = fopen(LNC_FILE, "w");
        if (!f) return false;
        bool ok = fprintf(f, "%s\n", what) > 0;
        return fclose(f) == 0 && ok;
    }
    return false;
}
static int launch(const char *id) {
    struct { uint32_t sz; int user, opt; uint64_t crash; int flag; } p = {sizeof(p), 0, 0, 0, 2};
    lncReady();
    sceUserServiceGetForegroundUser(&p.user);
    return sceLncUtilLaunchApp(id, 0, (LncAppParam *)&p);
}
