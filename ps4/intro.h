// The start animation: the PS5's background, with golden particles drifting over it while the apps load. Then the
// particles go and the launcher's own screen comes in. The background is one frame of the PS5 video, full HD, kept in
// sky_picture.h and decoded once at start.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <math.h>
#include <vector>
#include "ui.h"
#include "sky_picture.h"

namespace intro {
struct Dot { float x, y, r, speed, drift, phase, alpha, cr, cg, cb; };
static std::vector<Dot> dots;
static uint32_t *picture = 0;         // the background, made once: ui::W x ui::H
static uint32_t seed = 2026;          // the particles start in the same places every time
static float age = 0, gone = 0;       // seconds since the start, and since the particles began to go
static bool leaving = false, finished = false;

static float random01() {
    seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5;
    return (seed & 0xffffff) / 16777216.f;
}
static float clamp255(float v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
static uint32_t pack(float r, float g, float b) {
    return (uint32_t)clamp255(r) << 16 | (uint32_t)clamp255(g) << 8 | (uint32_t)clamp255(b);
}

// The PS5's background: the frame of its video, already full HD, so it is only decoded here (stb_image comes from games.h).
static void makePicture() {
    int w = 0, h = 0, c = 0;
    unsigned char *s = stbi_load_from_memory(SKY_PNG, (int)sizeof(SKY_PNG), &w, &h, &c, 3);
    const bool ok = s && w == ui::W && h == ui::H;
    picture = (uint32_t *)malloc((size_t)ui::W * ui::H * 4);
    for (int i = 0; picture && i < ui::W * ui::H; i++)
        picture[i] = ok ? (uint32_t)(s[i * 3] << 16 | s[i * 3 + 1] << 8 | s[i * 3 + 2]) : 0x06080d; // no picture: the dark
    stbi_image_free(s);
    ui::backdrop = picture;
}
// Made before the first screen, so that every title with no picture of its own has the background from the start
static void prepare() {
    if (!picture) makePicture();
}

// Most of the particles sit in the band the video's fill: the middle and the lower part of the screen, and a few are
// large and faint, as the out-of-focus ones are.
static void makeDots() {
    for (int i = 0; i < 240; i++) {
        Dot d;
        d.x = random01() * ui::W;
        d.y = ui::H * (0.22f + 0.73f * random01());
        const bool large = random01() < 0.12f;
        d.r = large ? 6 + 8 * random01() : 1.8f + 3.2f * random01();
        d.speed = 6 + 18 * random01();
        d.drift = (random01() - 0.5f) * 10;
        d.phase = random01() * 6.283f;
        d.alpha = large ? 0.3f : 0.6f + 0.4f * random01();
        const float k = random01();
        if (k < 0.6f) d.cr = 255, d.cg = 214, d.cb = 150;       // gold
        else if (k < 0.85f) d.cr = 255, d.cg = 240, d.cb = 220; // white
        else d.cr = 255, d.cg = 170, d.cb = 110;                // amber
        dots.push_back(d);
    }
}

static void moveDots(float dt) {
    for (auto &d : dots) {
        d.y -= d.speed * dt, d.x += d.drift * dt;
        if (d.y < -2 * d.r) d.y = ui::H + 2 * d.r, d.x = random01() * ui::W; // up and out: back in from the bottom
        if (d.x < -20) d.x += ui::W + 40;
        if (d.x > ui::W + 20) d.x -= ui::W + 40;
    }
}

// One picture: the background, then the particles at this strength (0..1) over it, each a soft round light.
static void draw(uint32_t *fb, float light) {
    if (picture) memcpy(fb, picture, (size_t)ui::W * ui::H * 4);
    else std::fill(fb, fb + (size_t)ui::W * ui::H, 0x06080d); // no memory for the picture: the same dark, without the light
    if (light <= 0) return;
    for (auto &d : dots) {
        const float a = light * d.alpha * (0.75f + 0.25f * sinf(age * 2.f + d.phase));
        const int R = (int)d.r + 1, cx = (int)d.x, cy = (int)d.y;
        for (int y = cy - R; y <= cy + R; y++) {
            if (y < 0 || y >= ui::H) continue;
            for (int x = cx - R; x <= cx + R; x++) {
                if (x < 0 || x >= ui::W) continue;
                const float dx = x + 0.5f - d.x, dy = y + 0.5f - d.y, dist = sqrtf(dx * dx + dy * dy) / d.r;
                if (dist >= 1) continue;
                const float f = a * (1 - dist) * (1 - dist);
                uint32_t &p = fb[(size_t)y * ui::W + x];
                p = pack((p >> 16 & 255) + d.cr * f, (p >> 8 & 255) + d.cg * f, (p & 255) + d.cb * f);
            }
        }
    }
}

// True until the animation has ended.
static bool running() { return !finished; }

// One frame of the start, into fb: it lasts at least three seconds, and ends once the apps are ready, eight at most.
// It returns false on the last frame, which is the background with no particles.
static bool step(uint32_t *fb, float dt, bool ready) {
    if (!picture) makePicture();
    if (dots.empty()) makeDots();
    age += dt;
    if (!leaving && ((ready && age >= 3.f) || age >= 8.f)) leaving = true;
    if (leaving) gone += dt;
    // the particles come in during the first second, and go during the last 0.8 s
    const float light = leaving ? 1 - gone / 0.8f : fminf(1.f, age);
    moveDots(dt);
    draw(fb, fmaxf(0.f, light));
    if (leaving && gone >= 0.8f) {
        finished = true;
        return false;
    }
    return true;
}
} // namespace intro
