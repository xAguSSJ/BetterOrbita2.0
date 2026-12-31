// The PS5's videos, played from the packs made by tools/video/make_packs.py (video/loop.pack and video/start.pack in the
// package). The packs are read into memory before the jailbreak, with the sounds. A thread of the player decodes the
// frame for the time now, a 960 x 540 JPEG doubled to full HD, into one of three pictures, and the launcher takes the
// newest of them when it draws, so it never waits for a decode. A frame costs about 25 ms on the console, which is why
// the loop plays 8 frames a second and the start 24, not 60. stb_image comes from games.h, which comes first.
#pragma once
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <atomic>
#include <vector>
#include "ui.h"

namespace video {

// The file: "BOVIDEO1", then width, height, frames a second and the frame count (four little-endian u32), then the
// count + 1 offsets of the frames from the start of the file (the last one is the end), then the JPEG frames.
struct Pack {
    std::vector<unsigned char> bytes;
    uint32_t w = 0, h = 0, fps = 0, count = 0;
    std::vector<uint32_t> at;
    bool read(const char *path) {
        bytes.clear(), at.clear(), w = h = fps = count = 0;
        FILE *f = fopen(path, "rb");
        if (!f) return false;
        fseek(f, 0, SEEK_END);
        const long size = ftell(f);
        fseek(f, 0, SEEK_SET);
        if (size > 24) bytes.resize((size_t)size);
        const bool whole = size > 24 && fread(bytes.data(), 1, bytes.size(), f) == bytes.size();
        fclose(f);
        if (!whole || memcmp(bytes.data(), "BOVIDEO1", 8)) return bytes.clear(), false;
        auto u32 = [&](size_t i) {
            uint32_t v;
            memcpy(&v, bytes.data() + i, 4);
            return v;
        };
        w = u32(8), h = u32(12), fps = u32(16), count = u32(20);
        if ((int)w * 2 != ui::W || (int)h * 2 != ui::H || !fps || !count || 24 + 4 * ((size_t)count + 1) > bytes.size())
            return bytes.clear(), false;
        at.resize(count + 1);
        for (uint32_t i = 0; i <= count; i++) at[i] = u32(24 + 4 * (size_t)i);
        for (uint32_t i = 0; i < count; i++)
            if (at[i] >= at[i + 1] || at[i + 1] > bytes.size()) return bytes.clear(), at.clear(), false;
        return true;
    }
};

// Read before the jailbreak, when /app0 can still be reached.
static Pack startPack, loopPack;
static void readPacks() {
    startPack.read("/app0/assets/video/start.pack");
    loopPack.read("/app0/assets/video/loop.pack");
}

// Frame i of the pack into out (ui::W x ui::H, XRGB): each of the 960 x 540 pixels becomes four, the first is the
// pixel itself and the others are the means with its right, lower and lower-right neighbours. No shade, no filter.
static bool decode(const Pack &p, uint32_t i, uint32_t *out) {
    int w = 0, h = 0, c = 0;
    unsigned char *s = stbi_load_from_memory(p.bytes.data() + p.at[i], (int)(p.at[i + 1] - p.at[i]), &w, &h, &c, 3);
    if (!s) return false;
    const bool same = w == (int)p.w && h == (int)p.h;
    for (int y = 0; same && y < h; y++) {
        const unsigned char *r0 = s + (size_t)y * w * 3, *r1 = y + 1 < h ? r0 + w * 3 : r0;
        uint32_t *o0 = out + (size_t)(2 * y) * ui::W, *o1 = o0 + ui::W;
        for (int x = 0; x < w; x++) {
            const int x1 = x + 1 < w ? x + 1 : x;
            const unsigned char *a = r0 + x * 3, *b = r0 + x1 * 3, *d = r1 + x * 3, *e = r1 + x1 * 3;
            uint32_t pa = 0, pb = 0, pc = 0, pd = 0;
            for (int k = 0; k < 3; k++) {
                const int sh = 16 - 8 * k;
                pa |= (uint32_t)a[k] << sh;
                pb |= (uint32_t)((a[k] + b[k] + 1) >> 1) << sh;
                pc |= (uint32_t)((a[k] + d[k] + 1) >> 1) << sh;
                pd |= (uint32_t)((a[k] + b[k] + d[k] + e[k] + 2) >> 2) << sh;
            }
            o0[2 * x] = pa, o0[2 * x + 1] = pb, o1[2 * x] = pc, o1[2 * x + 1] = pd;
        }
    }
    stbi_image_free(s);
    return same;
}

// Plays a pack in a thread of its own. A pack that does not loop stops after its last frame.
class Player {
public:
    ~Player() { close(); } // the thread must not decode into pictures that are being freed
    // Starts the thread on the frame for the time now. False if there is no pack or no thread.
    bool open(const Pack *p, bool loops) {
        if (!p || !p->count || running) return false;
        pack = p, loop = loops, quit = ended = false, seq = 0, newest = 0, taken = 0;
        for (auto &b : pics) b.assign((size_t)ui::W * ui::H, 0u);
        if (pthread_create(&thread, 0, run, this)) return close(), false;
        running = true;
        return true;
    }
    // True until a clip that does not loop has shown its last frame.
    bool playing() const { return running && !ended.load(); }
    // Copies the newest frame into dst, if it is not the one copied last: true then.
    bool take(uint32_t *dst) {
        const uint32_t s = seq.load();
        if (!running || s == taken) return false;
        memcpy(dst, pics[newest.load()].data(), (size_t)ui::W * ui::H * 4);
        taken = s;
        return true;
    }
    // The next take copies the newest frame again, even if it was copied before: the picture it was copied to is gone.
    void again() { taken = 0; }
    // Stops the thread (after the frame it decodes) and frees the pictures.
    void close() {
        if (running) quit = true, pthread_join(thread, 0);
        running = false;
        for (auto &b : pics) std::vector<uint32_t>().swap(b);
    }

private:
    static void *run(void *arg) {
        Player *p = (Player *)arg;
        const Pack &pk = *p->pack;
        const uint64_t t0 = sceKernelGetProcessTime();
        int64_t shown = -1;
        while (!p->quit.load()) {
            const uint64_t n = (sceKernelGetProcessTime() - t0) * pk.fps / 1000000;
            if (!p->loop && n >= pk.count) {
                p->ended = true;
                break;
            }
            const int64_t i = p->loop ? (int64_t)(n % pk.count) : (int64_t)n;
            if (i == shown) {
                sceKernelUsleep(2000);
                continue;
            }
            shown = i;
            const int k = (p->newest.load() + 1) % 3; // not the newest, which the launcher may be copying
            if (decode(pk, (uint32_t)i, p->pics[k].data())) p->newest = k, p->seq.fetch_add(1);
        }
        return 0;
    }

    const Pack *pack = 0;
    bool loop = false, running = false;
    pthread_t thread = 0;
    std::atomic<bool> quit{false}, ended{false};
    std::atomic<int> newest{0};
    std::atomic<uint32_t> seq{0};
    uint32_t taken = 0;
    std::vector<uint32_t> pics[3];
};

} // namespace video
