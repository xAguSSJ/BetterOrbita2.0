// PS5-style home screen. Draws into a 1920x1080 XRGB buffer (same code on PS4 and PC).
#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <string>
#include <set>
#include <vector>
#include <map>
#include <ft2build.h>
#include FT_FREETYPE_H
#include "i18n.h"
#include "crew.h"

namespace ui {
const int W = 1920, H = 1080;
const int ICON = 220; // side of the icons in memory
// Sizes and places of the PS5 home screen, measured on Sony's own picture of it (1720x968) and brought to
// 1920x1080. Everything on the home screen stands on these.
enum {
    EDGE = 93,                                     // left edge of the top bar
    COLUMN = 171,                                  // left edge of the tile in focus, the title and Play
    RIGHT = 1834,                                  // right edge of the clock
    ROW = 126, SMALL = 106, BIG = 170, STEP = 114, // tiles: top, two sizes, distance between two small ones
    NEXT = 356,                                    // first tile after the one in focus; its name stands below
    BASE_TOP = 76, BASE_NAME = 273, BASE_TITLE = 716, BASE_LINE = 770,
    PLAY = 834, PLAY_W = 335, PLAY_H = 72,
    CARDS = 948, CARD_H = 236, CARD_GAP = 24,
    LIFT = 168, CORNER = 48, CORNER_SIZE = 80 // the hub rises this much; there the tile stands then, and so large it is
};
const uint32_t WHITE = 0xffffff, INK = 0x111318, CARD = 0x1b1d24, GREEN = 0x2ecc71;
struct Game { std::string id, name, meta; uint32_t *icon; };

// Chosen in Settings > Customize (look.h): the colours without a picture, the outline's (0: white, warm and cold), and
// the light behind everything: 0 as it comes, 1 more, 2 less.
static struct { uint32_t top, bottom, outline; int light; } shades = {0x16356f, 0x0a1130, 0, 0};
static uint32_t mix(uint32_t a, uint32_t b, int t) { // t: 0..255
    uint32_t rb = (((a & 0xff00ff) * (255 - t) + (b & 0xff00ff) * t) >> 8) & 0xff00ff;
    uint32_t g = (((a & 0x00ff00) * (255 - t) + (b & 0x00ff00) * t) >> 8) & 0x00ff00;
    return rb | g;
}
static void put(uint32_t *fb, int x, int y, uint32_t c, int a) {
    if (a <= 0 || x < 0 || y < 0 || x >= W || y >= H) return;
    fb[y * W + x] = a >= 255 ? c : mix(fb[y * W + x], c, a);
}
// While the interface leaves for a game it draws together a little, towards the middle of the screen.
static float shrink = 0;
static int inwards(int v, int size) { return v + (int)((size / 2 - v) * shrink); }
// rounded rectangle; img (220x220) is stretched over it when given
static void rrect(uint32_t *fb, int x, int y, int w, int h, int r, uint32_t c, int a, const uint32_t *img = 0) {
    if (a <= 0 || w <= 0 || h <= 0) return;
    x = inwards(x, W), y = inwards(y, H);
    int i0 = x < 0 ? -x : 0, i1 = x + w > W ? W - x : w, j0 = y < 0 ? -y : 0, j1 = y + h > H ? H - y : h;
    if (i0 >= i1 || j0 >= j1) return;
    static int column[W]; // image column for every pixel column, so no division per pixel
    if (img)
        for (int i = i0; i < i1; i++) column[i] = i * 220 / w;
    for (int j = j0; j < j1; j++) {
        uint32_t *line = fb + (y + j) * W + x;
        const uint32_t *src = img ? img + j * 220 / h * 220 : 0;
        int dy = j < r ? r - j : (j >= h - r ? j - (h - r - 1) : 0);
        auto corner = [&](int i) { // smooth rounded corners
            int dx = i < r ? r - i : (i >= w - r ? i - (w - r - 1) : 0);
            float cov = dx && dy ? 0.5f + r - sqrtf((float)(dx * dx + dy * dy)) : 1.f;
            if (cov > 0) put(fb, x + i, y + j, src ? src[column[i]] : c, cov < 1 ? (int)(a * cov) : a);
        };
        int left = dy ? r : 0, right = dy ? w - r : w; // the straight part of this line
        if (left < i0) left = i0;
        if (right > i1) right = i1;
        if (left > right) left = right = i1;
        for (int i = i0; i < left; i++) corner(i);
        if (a >= 255) {
            if (src)
                for (int i = left; i < right; i++) line[i] = src[column[i]];
            else
                for (int i = left; i < right; i++) line[i] = c;
        } else {
            for (int i = left; i < right; i++) line[i] = mix(line[i], src ? src[column[i]] : c, a);
        }
        for (int i = right; i < i1; i++) corner(i);
    }
}
// The console's own interface font in three weights; the font of the package stands in for any that is
// missing, and for letters they do not have.
static struct Fonts { FT_Face light = 0, roman = 0, medium = 0, spare = 0; } fonts;
static FT_Face light(FT_Face f) { return fonts.light ? fonts.light : f; }
static FT_Face medium(FT_Face f) { return fonts.medium ? fonts.medium : f; }
// letters are rendered by FreeType once and kept
struct Glyph { int left, top, w, h, advance; std::vector<uint8_t> a; };
static const Glyph &glyph(FT_Face f, int size, uint32_t ch) {
    static std::map<std::pair<FT_Face, uint64_t>, Glyph> cache;
    const std::pair<FT_Face, uint64_t> key(f, (uint64_t)size << 32 | ch);
    auto found = cache.find(key);
    if (found != cache.end()) return found->second;
    if (fonts.spare && f != fonts.spare && !FT_Get_Char_Index(f, ch)) f = fonts.spare;
    FT_Set_Pixel_Sizes(f, 0, size);
    Glyph g = {0, 0, 0, 0, 0, {}};
    if (!FT_Load_Char(f, ch, FT_LOAD_RENDER | FT_LOAD_NO_HINTING)) {
        FT_GlyphSlot s = f->glyph;
        g.left = s->bitmap_left, g.top = s->bitmap_top, g.w = s->bitmap.width, g.h = s->bitmap.rows, g.advance = (s->advance.x + 32) >> 6;
        g.a.resize((size_t)g.w * g.h);
        for (int j = 0; j < g.h; j++)
            for (int i = 0; i < g.w; i++) g.a[j * g.w + i] = s->bitmap.buffer[j * s->bitmap.pitch + i];
    }
    return cache[key] = g;
}
static uint32_t next(const std::string &s, size_t &p) { // one UTF-8 letter
    unsigned char b = s[p++];
    int extra = b >= 0xf0 ? 3 : b >= 0xe0 ? 2 : b >= 0xc0 ? 1 : 0;
    uint32_t ch = extra ? b & (0x3f >> extra) : b;
    while (extra-- && p < s.size()) ch = ch << 6 | (s[p++] & 0x3f);
    return ch;
}
static int text(uint32_t *fb, FT_Face f, int size, int x, int y, const std::string &s, uint32_t c, int a) {
    const int dx = inwards(x, W) - x, dy = inwards(y, H) - y;
    for (size_t p = 0; p < s.size();) {
        const Glyph &g = glyph(f, size, next(s, p));
        if (a > 0)
            for (int j = 0; j < g.h; j++)
                for (int i = 0; i < g.w; i++)
                    if (g.a[j * g.w + i]) put(fb, x + dx + g.left + i, y + dy - g.top + j, c, g.a[j * g.w + i] * a / 255);
        x += g.advance;
    }
    return x;
}
static int width(FT_Face f, int size, const std::string &s) {
    int x = 0;
    for (size_t p = 0; p < s.size();) x += glyph(f, size, next(s, p)).advance;
    return x;
}
// as much of s as fits in w pixels, with an ellipsis
static std::string fit(FT_Face f, int size, const std::string &s, int w) {
    if (width(f, size, s) <= w) return s;
    std::string out;
    for (size_t p = 0; p < s.size();) {
        size_t from = p;
        next(s, p);
        std::string more = out + s.substr(from, p - from);
        if (width(f, size, more + "\xe2\x80\xa6") > w) break;
        out = more;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out + "\xe2\x80\xa6";
}
static void centered(uint32_t *fb, FT_Face f, int size, int cx, int y, const std::string &s, uint32_t c, int a) {
    text(fb, f, size, cx - width(f, size, s) / 2, y, s, c, a);
}
// at most n characters; never cuts a UTF-8 letter in half
static std::string clip(const std::string &s, size_t n) {
    size_t count = 0;
    for (size_t p = 0; p < s.size(); p++)
        if ((s[p] & 0xc0) != 0x80 && count++ == n) return s.substr(0, p) + "...";
    return s;
}
// PS5-like button glyphs, drawn from shapes so they stay sharp
static float seg(float px, float py, float ax, float ay, float bx, float by) {
    float dx = bx - ax, dy = by - ay, t = ((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy);
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return hypotf(px - ax - t * dx, py - ay - t * dy);
}
static float box(float px, float py, float hw, float hh, float r) {
    float qx = fabsf(px) - hw + r, qy = fabsf(py) - hh + r;
    return (qx > 0 && qy > 0 ? sqrtf(qx * qx + qy * qy) : fmaxf(qx, qy)) - r; // only a corner needs the root
}
static int cover(float d) { return d < -0.5f ? 255 : d > 0.5f ? 0 : (int)((0.5f - d) * 255); }
static float between(float v, float from, float to) { v = (v - from) / (to - from); return v < 0 ? 0 : v > 1 ? 1 : v; } // 0..1
// The focus, measured picture by picture on a PS5 at 60 a second. Nothing travels between two buttons there. What
// had the focus loses its outline at once. Into the new one comes a light from the side the person came from, a
// band with a curved front that is gone in 0.2 s; then the outline appears and opens by four pixels. On another
// surface (a menu, a page, the hub) there is no light: the outline closes in from outside. Let go of X and it
// opens outwards and is gone. At rest a warm and a cold light go round it, and every five seconds a wide gleam
// crosses what is inside.
struct Area { int x0, y0, x1, y1; };
static struct Focus {
    enum Style { LIT, FILLED };                 // FILLED: Play and the round buttons, which turn white themselves
    enum { STILL, SLOW, FAST };                 // what step() says: SLOW, only the lights go round
    struct At { float x, y, w, h, r, out; Style style; } at, next, gone; // out: from the edge to the outer side of the outline
    int surface = -1, id = -1, nextSurface = -1, nextId = -1;
    bool asked = false, enters = false, held = false;
    float age = 0, wait = 0, pressed = 0, goneFor = 9; // seconds; pressed: 0..1
    double lights = 0;
    int dx = 0, dy = 1; // where the last button went

    void aim(int s, int i, float x, float y, float w, float h, float r, Style style = LIT, float out = 5.6f) {
        next = {x, y, w, h, r, out, style}, nextSurface = s, nextId = i, asked = true;
    }
    void way(int x, int y) { dx = x, dy = y; }
    void press() { // X was let go
        if (id < 0) return;
        gone = at, goneFor = 0;
        enters = true, wait = 0.12f, age = 0; // if the focus stays where it is, its outline comes back
    }
    void take() { // after the picture was drawn: the last one that asked has it, so a menu takes it from what lies under
        if (!asked) { id = surface = -1; return; }
        if (nextId != id || nextSurface != surface) {
            enters = nextSurface != surface, wait = enters ? 0.18f : 0.13f, age = 0, pressed = 0;
            id = nextId, surface = nextSurface;
        }
        at = next, asked = false;
    }
    int step(float dt) {
        age += dt, goneFor += dt, lights += dt;
        const float to = held ? 1 : 0;
        const bool pressing = pressed != to;
        if (pressing) pressed = held ? fminf(1, pressed + dt / 0.13f) : fmaxf(0, pressed - dt / 0.06f);
        if (goneFor < 0.2f) return FAST;
        return id < 0 ? STILL : age < 0.40f || pressing || (at.style == LIT && fmod(lights, 5) < 1.25) ? FAST : SLOW;
    }
    // Where the outline is and how clear: x and y are how much further out than at rest.
    void outline(float &x, float &y, float &a) const {
        a = between(age, wait, wait + 0.15f);
        if (enters) {
            const float left = (1 - a) * (1 - a);
            x = left * fminf(34, fmaxf(8, at.w * 0.06f)), y = left * fminf(30, fmaxf(6, at.h * 0.06f));
        } else x = y = -3.8f * (1 - a);
        x -= 4.5f * pressed, y -= 4.5f * pressed;
    }
    static Area around(const At &p, float x, float y) {
        x += p.out + 2, y += p.out + 2;
        Area r = {(int)(p.x - x), (int)(p.y - y), (int)(p.x + p.w + x) + 2, (int)(p.y + p.h + y) + 2};
        r.x0 = r.x0 < 0 ? 0 : r.x0, r.y0 = r.y0 < 0 ? 0 : r.y0, r.x1 = r.x1 > W ? W : r.x1, r.y1 = r.y1 > H ? H : r.y1;
        return r;
    }
    std::vector<Area> areas() const { // all it touches on the screen
        std::vector<Area> all;
        if (id >= 0) all.push_back(around(at, fminf(34, fmaxf(8, at.w * 0.06f)), fminf(30, fmaxf(8, at.h * 0.06f))));
        if (goneFor < 0.17f) all.push_back(around(gone, 34, 30));
        for (size_t i = 0; i < all.size(); i++)
            if (all[i].x0 >= all[i].x1 || all[i].y0 >= all[i].y1) all.erase(all.begin() + i--);
        return all;
    }

    struct { uint32_t colour; float power; } round[128]; // the light on the outline, clockwise from the right
    std::vector<float> across, front; // the band of light: how bright along its front, and how far the front has come
    float strength = 0, gleam = 9;
    void prepare() { // once for a picture, before rows()
        const float n = age * 60; // pictures since the button
        strength = 0, gleam = 9;
        const float warm = (float)(1 - fmod(lights / 10, 1)), cold = (float)fmod(lights / 7 + 0.35, 1);
        for (int i = 0; i < 128; i++) { // each is 1 at its light and 0 on the other side
            const float one = 0.5f + 0.5f * cosf(6.2831853f * (i / 128.f - warm)), two = 0.5f + 0.5f * cosf(6.2831853f * (i / 128.f - cold));
            round[i] = {mix(shades.outline ? mix(shades.outline, 0, 40) : 0xb4bcd8, shades.outline ? mix(shades.outline, WHITE, 90) : 0xfff3ea, (int)(255 * one * one)), fminf(1, 0.52f + 0.48f * one * one + 0.22f * two * two)};
        }
        if (id < 0 || at.style != LIT) return;
        const double t = fmod(lights, 5);
        if (t < 1.2) gleam = (float)(t / 1.2) * 2.8f - 0.9f;
        if (enters || n >= 12) return;
        strength = 54 * powf(1 - n / 12, 1.6f);
        const float length = dx ? at.w : at.h, wide = dx ? at.h : at.w;
        const float reached = length * (1 - 0.30f * powf(0.70f, n)), bend = 4 * fminf(28, wide * 0.1f), flat = fminf(1, n / 9);
        across.resize((size_t)wide + 2), front.resize((size_t)wide + 2);
        for (size_t i = 0; i < across.size(); i++) {
            const float u = (i + 0.5f) / wide - 0.5f, c = fmaxf(0, cosf(3.1415927f * u));
            across[i] = c + (1 - c) * flat, front[i] = reached - bend * u * u;
        }
    }
    void inside(uint32_t *fb, const Area &c) const {
        const float flood = 20 * pressed;
        if (strength <= 0 && gleam > 2 && flood <= 0) return;
        const int x0 = c.x0 > at.x ? c.x0 : (int)at.x, y0 = c.y0 > at.y ? c.y0 : (int)at.y;
        const int x1 = c.x1 < at.x + at.w ? c.x1 : (int)(at.x + at.w), y1 = c.y1 < at.y + at.h ? c.y1 : (int)(at.y + at.h);
        const float length = dx ? at.w : at.h, soft = fmaxf(24, length * 0.5f);
        for (int j = y0; j < y1; j++) {
            const float py = j + 0.5f - at.y;
            const bool corner = py < at.r || py > at.h - at.r;
            uint32_t *line = fb + j * W;
            for (int i = x0; i < x1; i++) {
                const float px = i + 0.5f - at.x;
                float k = flood;
                if (strength > 0) {
                    const int s = (int)(dx ? py : px);
                    const float behind = front[s] - (dx > 0 ? px : dx < 0 ? at.w - px : dy > 0 ? py : at.h - py);
                    if (behind > 0 && behind < soft) k += strength * across[s] * (behind < 1 ? behind : 1) * (1 - behind / soft);
                }
                if (gleam < 2) {
                    const float q = (0.8f * px / at.w + 0.2f * py / at.h - gleam) / 0.9f;
                    if (q > -1 && q < 1) k += 46 * (1 - q * q) * (1 - q * q);
                }
                if (corner && (px < at.r || px > at.w - at.r)) k = k * cover(box(px - at.w / 2, py - at.h / 2, at.w / 2, at.h / 2, at.r)) / 255;
                if (k >= 1) line[i] = mix(line[i], WHITE, (int)k);
            }
        }
    }
    // An outline 2.6 pixels thick with a dark line inside it, so it shows on any picture.
    void ring(uint32_t *fb, const Area &c, const At &p, float ex, float ey, float a) const {
        if (a <= 0) return;
        const float x = p.x - p.out - ex, y = p.y - p.out - ey, w = p.w + 2 * (p.out + ex), h = p.h + 2 * (p.out + ey), t = 2.6f;
        const float r = fmaxf(p.out < 1 ? 4 : 2, p.r + p.out + fminf(ex, ey)), cx = x + w / 2, cy = y + h / 2, inner = t + 2.5f;
        const int y0 = c.y0 > y - 1 ? c.y0 : (int)y - 1, y1 = c.y1 < y + h + 2 ? c.y1 : (int)(y + h) + 2;
        const int x0 = c.x0 > x - 1 ? c.x0 : (int)x - 1, x1 = c.x1 < x + w + 2 ? c.x1 : (int)(x + w) + 2;
        for (int j = y0; j < y1; j++) {
            const bool edge = j < y + r || j > y + h - r || j < y + inner + 1 || j > y + h - inner - 1;
            for (int i = x0; i < x1; i++) {
                if (!edge && i > x + inner + 1 && i < x + w - inner - 2) i = (int)(x + w - inner - 2); // nothing inside
                const float d = box(i + 0.5f - cx, j + 0.5f - cy, w / 2, h / 2, r);
                const int dark = p.out > 1 ? cover(fmaxf(d + t - 1, -d - inner)) : 0, k = cover(fmaxf(d, -d - t));
                if (dark) put(fb, i, j, 0, (int)(dark * a * 0.45f));
                if (!k) continue;
                const float u = (i - cx) / w, v = (j - cy) / h, s = v / (fabsf(u) + fabsf(v) + 1e-6f);
                const auto &light = round[(int)((u > 0 ? s + 4 : 2 - s) * 32) & 127];
                put(fb, i, j, light.colour, (int)(k * light.power * a));
            }
        }
    }
    void rows(uint32_t *fb, const Area &c) const { // what of it lies in c
        if (id >= 0) {
            float x, y, a;
            inside(fb, c), outline(x, y, a), ring(fb, c, at, x, y, a);
        }
        if (goneFor < 0.17f) {
            const float t = goneFor / 0.17f, far = 1 - (1 - t) * (1 - t);
            ring(fb, c, gone, far * fminf(34, fmaxf(10, gone.w * 0.06f)), far * fminf(30, fmaxf(8, gone.h * 0.06f)), 1 - t);
        }
    }
} focus;
// surfaces of the screen, for Focus::aim: a move inside one brings the light, a move to another the outline from outside
enum { HOME, HUB, WIDGETS, LIST, MENU = 10 }; // several lists, and every menu that opens is another one
// How white Play and the round buttons are, by their number: 0.25 s to turn white, 0.1 s back.
static float heat[16];
static int heated = -1; // the one in focus
static bool warm(float dt) {
    bool moving = false;
    for (int i = 0; i < 16; i++) {
        const float to = i == heated ? 1.f : 0.f;
        if (heat[i] == to) continue;
        heat[i] = to ? fminf(1, heat[i] + dt / 0.25f) : fmaxf(0, heat[i] - dt / 0.10f), moving = true;
    }
    return moving;
}
// The icon at half its size, averaged: the small tiles are drawn from it and do not shimmer.
static std::map<const uint32_t *, std::vector<uint32_t>> halves;
static std::map<const uint32_t *, std::vector<uint32_t>> smalls; // and as a small tile, corners included
static void forget(const uint32_t *icon) { halves.erase(icon), smalls.erase(icon); } // before an icon is freed
static const uint32_t *half(const uint32_t *icon) {
    std::vector<uint32_t> &h = halves[icon];
    if (h.empty()) {
        const int n = ICON / 2;
        h.resize(n * n);
        for (int j = 0; j < n; j++)
            for (int i = 0; i < n; i++) {
                const uint32_t *p = icon + j * 2 * ICON + i * 2;
                const uint32_t four[4] = {p[0], p[1], p[ICON], p[ICON + 1]};
                uint32_t rb = 0, g = 0;
                for (uint32_t c : four) rb += c >> 2 & 0x3f003f, g += c >> 2 & 0x003f00;
                h[j * n + i] = rb | g;
            }
    }
    return h.data();
}
// A picture n x n, smoothly scaled to a square of side s with round corners. x, y and s may be fractions, so
// a tile glides instead of jumping from pixel to pixel.
static void tile(uint32_t *fb, float x, float y, float s, float r, const uint32_t *icon, int a) {
    if (a <= 0 || x > W || x + s < 0) return;
    x = inwards((int)x, W) + x - (int)x, y = inwards((int)y, H) + y - (int)y;
    const uint32_t *src = icon ? s <= ICON * 0.6f ? half(icon) : icon : 0;
    const int n = s <= ICON * 0.6f ? ICON / 2 : ICON;
    const float step = n / s, c = s / 2;
    const int i0 = x < 0 ? 0 : (int)x, i1 = fminf(x + s + 1, W), j0 = y < 0 ? 0 : (int)y, j1 = fminf(y + s + 1, H);
    for (int j = j0; j < j1; j++) {
        float v = (j + 0.5f - y) * step - 0.5f;
        v = v < 0 ? 0 : v > n - 1.001f ? n - 1.001f : v;
        const int v0 = (int)v, fv = (int)((v - v0) * 255);
        const bool edge = j < y + r || j > y + s - r - 1;
        for (int i = i0; i < i1; i++) {
            int k = a;
            if (edge || i < x + 1 || i > x + s - 2) k = cover(box(i + 0.5f - x - c, j + 0.5f - y - c, c, c, r)) * a / 255;
            if (!k) continue;
            uint32_t p = 0x2a2d36;
            if (src) {
                float u = (i + 0.5f - x) * step - 0.5f;
                u = u < 0 ? 0 : u > n - 1.001f ? n - 1.001f : u;
                const int u0 = (int)u, fu = (int)((u - u0) * 255);
                const uint32_t *q = src + v0 * n + u0;
                p = mix(mix(q[0], q[1], fu), mix(q[n], q[n + 1], fu), fv);
            }
            put(fb, i, j, p, k);
        }
    }
}
// The same for a small tile, of which there are up to seventeen in every frame: scaled once, then copied.
static void smallTile(uint32_t *fb, int x, int y, const uint32_t *icon, int a) {
    std::vector<uint32_t> &t = smalls[icon];
    if (t.empty()) { // drawn over black and over white: the difference is how much of the corner it covers
        static uint32_t dark[W * SMALL], pale[W * SMALL];
        for (int i = 0; i < W * SMALL; i++) dark[i] = 0, pale[i] = 0xffffff;
        tile(dark, 0, 0, SMALL, 14, icon, 255), tile(pale, 0, 0, SMALL, 14, icon, 255);
        t.resize(SMALL * SMALL);
        for (int j = 0; j < SMALL; j++)
            for (int i = 0; i < SMALL; i++) {
                const uint32_t d = dark[j * W + i], p = pale[j * W + i];
                const int clear = (p >> 8 & 255) - (d >> 8 & 255);
                t[j * SMALL + i] = clear <= 0 ? 0xff000000 | d : 0;
                if (clear > 0 && clear < 255) { // a corner's edge: its own colour again
                    const int k = 255 - clear;
                    auto full = [k](uint32_t c) { c = c * 255 / k; return c > 255 ? 255u : c; };
                    t[j * SMALL + i] = (uint32_t)k << 24 | full(d >> 16 & 255) << 16 | full(d >> 8 & 255) << 8 | full(d & 255);
                }
            }
    }
    x = inwards(x, W), y = inwards(y, H);
    const int i0 = x < 0 ? -x : 0, i1 = x + SMALL > W ? W - x : SMALL;
    for (int j = 0; j < SMALL; j++) {
        if (y + j < 0 || y + j >= H) continue;
        const uint32_t *src = &t[j * SMALL];
        uint32_t *line = fb + (y + j) * W + x;
        const bool edge = j < 14 || j >= SMALL - 14;
        if (a >= 255 && !edge && i1 > i0) memcpy(line + i0, src + i0, (i1 - i0) * 4);
        else
            for (int i = i0; i < i1; i++) put(fb, x + i, y + j, src[i] & 0xffffff, (src[i] >> 24) * a / 255);
    }
}
// 0 L1, 1 R1, 2 cross, 3 square, 4 triangle, 5 options, 6 circle; returns x after the glyph
static int icon(uint32_t *fb, FT_Face f, int b, int x, int y) {
    const int w = b < 2 ? 64 : 44;
    for (int j = 0; j < 44; j++)
        for (int i = 0; i < w; i++) {
            float px = i + 0.5f - w / 2.f, py = j + 0.5f - 22, s = 100;
            float d = b < 2 ? box(px, py, 32, 19, 12) : b == 5 ? box(px, py, 22, 14, 14) : hypotf(px, py) - 21.5f;
            put(fb, x + i, y + j, 0xf4f5f8, cover(d));
            if (b == 2) s = fminf(seg(px, py, -8, -8, 8, 8), seg(px, py, 8, -8, -8, 8)) - 1.6f;
            if (b == 3) s = fabsf(box(px, py, 9, 9, 1)) - 1.6f;
            if (b == 4) s = fminf(seg(px, py, 0, -11, 10.5f, 7), fminf(seg(px, py, 10.5f, 7, -10.5f, 7), seg(px, py, -10.5f, 7, 0, -11))) - 1.6f;
            if (b == 5) s = fminf(seg(px, py, -8, -6, 8, -6), fminf(seg(px, py, -8, 0, 8, 0), seg(px, py, -8, 6, 8, 6))) - 1.3f;
            if (b == 6) s = fabsf(hypotf(px, py) - 10) - 1.6f;
            put(fb, x + i, y + j, 0x141824, cover(s));
        }
    if (b < 2) text(fb, f, 28, x + 17, y + 32, b ? "R1" : "L1", 0x141824, 255);
    return x + w + 12;
}
// round top-bar buttons: 0 HEN (star), 1 settings (gear), 2 power; 4x4 supersampled
static bool shape(int kind, float x, float y) {
    float r = hypotf(x, y);
    if (kind == 0) { // five-pointed star
        float t = fabsf(remainderf(atan2f(x, -y), 1.256637f));
        return (7.6f * 0.809f - 18) * r * sinf(t) - 7.6f * 0.5878f * (r * cosf(t) - 18) > 0;
    }
    if (kind == 1) return r > 6 && r < (cosf(8 * atan2f(y, x)) > 0 ? 17.5f : 13.5f);
    return (r > 11.5f && r < 15.5f && !(fabsf(x) < 6 && y < 0)) || (fabsf(x) < 2.3f && y > -18 && y < -1);
}
// (x, y) is its centre; lit: 0..1, how white it is
static void roundButton(uint32_t *fb, int kind, int x, int y, float lit, int a, const uint32_t *logo = 0) {
    static uint8_t mask[3][64 * 64];
    static bool ready[3];
    if (!ready[kind]) {
        ready[kind] = true;
        for (int j = 12; j < 52; j++)
            for (int i = 12; i < 52; i++) {
                int hits = 0;
                for (int s = 0; s < 16; s++)
                    hits += shape(kind, i + 0.5f - 32 + (s % 4) / 4.f - 0.375f, j + 0.5f - 32 + (s / 4) / 4.f - 0.375f);
                mask[kind][j * 64 + i] = hits * 255 / 16;
            }
    }
    x = inwards(x, W) - 32, y = inwards(y, H) - 32;
    if (!logo) // soft shadow keeps white icons visible on a light wallpaper
        for (int j = 0; j < 62; j++)
            for (int i = 0; i < 62; i++) put(fb, x + i + 2, y + j + 2, 0, (int)(mask[kind][j * 64 + i] * (1 - lit) * a / 510));
    const uint32_t ink = mix(WHITE, 0x30343c, (int)(255 * lit));
    for (int j = 0; j < 64; j++)
        for (int i = 0; i < 64; i++) {
            if (lit > 0) put(fb, x + i, y + j, 0xffffff, (int)(cover(hypotf(i + 0.5f - 32, j + 0.5f - 32) - 28.5f) * lit * a / 255));
            if (!logo) put(fb, x + i, y + j, ink, mask[kind][j * 64 + i] * a / 255);
            else if (i >= 10 && i < 54 && j >= 10 && j < 54) {
                uint32_t p = logo[(j - 10) * 44 + i - 10];
                put(fb, x + i, y + j, p & 0xffffff, (int)(p >> 24) * a / 255);
            }
        }
}
// The shadow around a panel, 8 px lower than it: only where it shows, each pixel once. Six whole rectangles over
// each other cost more than the rest of the screen, and the outline stuttered while a menu was open.
static void shadow(uint32_t *fb, int x, int y, int w, int h, int r) {
    enum { WIDE = 12, DOWN = 8, DARK = 73 };
    for (int j = y - WIDE + DOWN; j < y + h + WIDE + DOWN; j++) {
        const bool beside = j >= y && j < y + h, corner = beside && (j < y + r || j >= y + h - r);
        for (int i = x - WIDE; i < x + w + WIDE; i++) {
            if (beside && i == x + (corner ? r : 0)) i = x + w - (corner ? r : 0); // under the panel
            const float d = box(i + 0.5f - x - w / 2.f, j + 0.5f - y - DOWN - h / 2.f, w / 2.f, h / 2.f, r);
            if (d < WIDE) put(fb, i, j, 0, d > 0 ? (int)(DARK * (1 - d / WIDE)) : DARK);
        }
    }
}
// A menu. Without fb nothing is drawn: only the focus learns where the row is, which is all that changes when it
// moves. number: of this menu, so that the next one is another surface.
static void panel(uint32_t *fb, FT_Face f, const std::vector<std::string> &rows, int sel, int left, int top, int number) {
    enum { ROW_H = 64, EDGES = 12, R = 10 };
    int w = 440;
    for (auto &row : rows)
        if (width(f, 28, row) + 88 > w) w = width(f, 28, row) + 88;
    if (left + w > W - 60) left = W - 60 - w;
    focus.aim(MENU + number, sel, left, top + EDGES + sel * ROW_H, w, ROW_H, 4, Focus::LIT, 0);
    if (!fb) return;
    const int h = 2 * EDGES + ROW_H * (int)rows.size();
    shadow(fb, left, top, w, h, R);
    for (int j = 0; j < h; j++) { // dark at the top, a little light from the bottom left
        uint32_t *line = fb + (top + j) * W + left;
        const int far = j < R || j >= h - R ? R : 0;
        for (int i = 0; i < w; i++) {
            const uint32_t c = mix(0x151b1e, 0x2f3635, (int)(255.f * j / h * (1 - 0.75f * i / w)));
            if (i < far || i >= w - far) put(fb, left + i, top + j, c, cover(box(i + 0.5f - w / 2.f, j + 0.5f - h / 2.f, w / 2.f, h / 2.f, R)));
            else line[i] = c;
        }
    }
    for (int i = 0; i < (int)rows.size(); i++) {
        const int y = top + EDGES + i * ROW_H;
        if (i) rrect(fb, left + 40, y, w - 64, 1, 0, WHITE, 26);
        text(fb, f, 28, left + 40, y + 42, rows[i], WHITE, 240);
    }
}
// The game's picture keeps its light; only the places where text stands are darkened: the left side, the
// top bar and the bottom. Prepared once per selection.
static void compose(uint32_t *out, const uint32_t *wall) {
    static uint8_t side[W];
    if (!side[0])
        for (int x = 0; x < W; x++) {
            float t = 1 - x / 1150.f;
            side[x] = t <= 0 ? 0 : (int)(206 * t * t * (3 - 2 * t)) + 1;
        }
    const int part = shades.light == 1 ? 150 : 256, all = shades.light == 2 ? 110 : 0;
    for (int y = 0; y < H; y++) {
        const float top = y < 300 ? 1 - y / 300.f : 0, low = y > 620 ? (y - 620) / 460.f : 0;
        int shade = (int)(120 * top * top + 150 * low) * part >> 8;
        shade += (255 - shade) * all / 255;
        for (int x = 0; x < W; x++) {
            const uint32_t c = wall ? wall[y * W + x] : mix(shades.top, shades.bottom, (x + y * 2) * 255 / (W + 2 * H));
            out[y * W + x] = mix(mix(c, 0x04060c, side[x] * part >> 8), 0x04060c, shade);
        }
    }
}
// What lies behind everything: one picture, or one melting into the next (t: 0..255), darker by dark (0..255).
struct Paper { const uint32_t *from, *to; int t; };
static void paper(uint32_t *fb, const Paper &p, int dark) {
    eachRows(H, [=](int y0, int y1) {
        const uint32_t *a = p.from, *b = p.to;
        const int t = p.t;
        if (t >= 255 && !dark) return (void)memcpy(fb + y0 * W, b + y0 * W, (size_t)(y1 - y0) * W * 4);
        if (!dark) for (int i = y0 * W; i < y1 * W; i++) fb[i] = mix(a[i], b[i], t);
        else if (t >= 255) for (int i = y0 * W; i < y1 * W; i++) fb[i] = mix(b[i], dark >= 255 ? 0 : 0x04060c, dark);
        else for (int i = y0 * W; i < y1 * W; i++) fb[i] = mix(mix(a[i], b[i], t), 0x04060c, dark);
    });
}
static const uint32_t *logo = 0; // the user's picture for the top bar (avatar.h); without one the star is drawn
static const uint32_t *backdrop = 0; // the PS5's background (intro.h): what a title with no picture of its own shows
static std::string clockTime, clockDate; // the time stands in the top right corner
// what the trophy card under Play shows; filled by cardText() in details.h
static struct TrophyCard {
    std::string name, when; // the trophy earned last
    int grade = 0, got[5] = {0};
    void (*cup)(uint32_t *fb, int grade, int x, int y, int size, int alpha) = 0; // grade 0: the plain cup
} trophyCard;
// What moves on the home screen. Seconds, but the ones that go from 0 to 1 say so.
static struct Motion {
    float born = 0;  // since the first picture: the tiles arrive one after another
    float since = 9; // since another tile has the focus: its name comes, then what is under it
    float row = 9;   // since another tab was opened: the new row comes in
    float lift = 0;  // 0..1, the hub has risen and the tile stands small beside its name
    float dash = 0;  // 0..1, the widgets are up
    float away = 0;  // 0..1, the interface has left for the game that starts
    float bare = 0;  // 0..1, the game's picture has its full light
    float dark = 0;  // 0..1, or, without a picture, nothing is left on the screen
} motion;
static const int BUTTONS[3] = {1373, 1477, 1581}; // centres: the profile, settings, power
// the order of the top bar, by the number of the focus: the tabs, then the buttons
static const int TOP_BAR[6] = {2, 3, 7, 4, 5, 6};
static int tabFocus(int tab) { return TOP_BAR[tab]; }
static void roundButtons(uint32_t *fb, FT_Face f, int on, int up, int a) {
    if (a <= 0) return;
    const char *name[3] = {tr("Profile", "Профиль"), tr("Settings", "Настройки"), tr("Power", "Питание")};
    for (int i = 0; i < 3; i++) {
        const int x = BUTTONS[i];
        const float lit = heat[4 + i];
        roundButton(fb, i, x, 64 - up, lit, a, i ? 0 : logo);
        if (on == 4 + i) focus.aim(HOME, 4 + i, x - 28.5f, 35.5f - up, 57, 57, 28.5f, Focus::FILLED, 4.6f);
        centered(fb, light(f), 22, x, 119 - up, name[i], WHITE, (int)(a * between(lit, 0.5f, 0.9f))); // above the tiles, clear of them
    }
    text(fb, light(f), 36, RIGHT - width(light(f), 36, clockTime), BASE_TOP - up, clockTime, WHITE, a);
}
// where a tile stands and how large it is, for its distance from the one in focus
static void place(float rel, float &x, float &s) {
    const float d = fabsf(rel), k = d < 1 ? 1 - d : 0, before = COLUMN - 16 - SMALL;
    s = SMALL + (BIG - SMALL) * k;
    x = rel >= 1 ? NEXT + (rel - 1) * STEP : rel >= 0 ? COLUMN + (NEXT - COLUMN) * rel
      : rel > -1 ? COLUMN + (COLUMN - before) * rel : before + (rel + 1) * STEP;
}
static uint32_t ink(float lit) { return mix(WHITE, INK, (int)(255 * lit)); }
static void pill(uint32_t *fb, FT_Face f, int x, int y, int w, int h, const char *label, int number, int on, int a) {
    if (on == number && a >= 250) focus.aim(HUB, number, x, y, w, h, h / 2.f, Focus::FILLED, 6); // not while it fades
    const float lit = heat[number];
    rrect(fb, x, y, w, h, h / 2, WHITE, a * (52 + (int)(203 * lit)) / 255);
    if (label) centered(fb, medium(f), 28, x + w / 2, y + h / 2 + 10, label, ink(lit), a);
}
static void card(uint32_t *fb, int x, int y, int w, int h, int number, int on, int a) {
    if (on == number && a >= 250) focus.aim(HUB, number, x, y, w, h, 14);
    rrect(fb, x, y, w, h, 14, CARD, a * 225 / 255);
}
// folder != "" means a folder is open; counts[i] >= 0 means tile i is a folder with that many items.
static void draw(uint32_t *fb, FT_Face f, const std::vector<Game> &games, const std::vector<int> &counts, const std::string &folder,
                 int sel, float pos, const Paper &behind, const std::string &status, int on, const std::vector<std::string> &tabs, int tab,
                 const std::set<std::string> &running,
                 const std::string &card1, const std::string &card2, int percent) {
    const Motion &m = motion;
    const float e = m.lift;
    const int up = (int)(LIFT * e + 0.5f), stay = (int)(255 * (1 - m.away));
    const int bar = (int)(stay * fmaxf(0, 1 - 1.3f * e) * between(m.born, 0.25f, 0.55f)); // the top bar and the row leave first
    const int row = (int)(stay * fmaxf(0, 1 - 1.3f * e) * between(m.row, 0, 0.13f));
    shrink = 0.02f * m.away; // the interface steps back a little as it goes
    heated = on;
    paper(fb, behind, m.dark > 0 ? (int)(255 * m.dark) : (int)(70 * e * (1 - m.bare)));
    if (folder.empty()) {
        for (int i = 0, x = EDGE; i < (int)tabs.size(); i++) {
            FT_Face face = i == tab ? medium(f) : light(f);
            const int w = width(face, 36, tabs[i]);
            if (on == tabFocus(i)) focus.aim(HOME, on, x - 14, 26 - up, w + 28, 74, 3, Focus::LIT, 0);
            text(fb, face, 36, x, BASE_TOP - up, tabs[i], WHITE, i == tab ? bar : bar * 175 / 255);
            x += w + 82;
        }
    } else {
        int x = text(fb, medium(f), 36, EDGE, BASE_TOP - up, fit(medium(f), 36, folder, 700), WHITE, bar);
        if (bar > 128) x = icon(fb, f, 6, x + 40, 42 - up), text(fb, f, 26, x, BASE_TOP - 4 - up, tr("Back", "Назад"), WHITE, bar * 180 / 255);
    }
    // The row: the tile in focus keeps its place and the others pass by it. When the hub rises that tile shrinks
    // into the corner and its name with it.
    for (int i = 0; i < (int)games.size(); i++) {
        float x, s;
        place(i - pos, x, s);
        if (x > W || x + s < 0) continue;
        const float k = (s - SMALL) / (BIG - SMALL), came = between(m.born, 0.03f * (i - sel < 0 ? 0 : i - sel), 0.03f * (i - sel < 0 ? 0 : i - sel) + 0.22f);
        const float grown = 1 - (1 - came) * (1 - came) * (1 - came);
        float y = ROW - k - up, r = 14 + 6 * k;
        int a = row;
        if (i == sel && e > 0) {
            y = ROW - k, a = stay;
            x += (CORNER - x) * e, y += (CORNER - y) * e, s += (CORNER_SIZE - s) * e, r += (9 - r) * e;
        }
        if (grown < 1) x += s * (1 - grown) / 2, y += s * (1 - grown) / 2, s *= fmaxf(0.02f, grown), r *= grown, a = (int)(a * came);
        if (a <= 0) continue;
        if (k == 0 && grown >= 1 && !(i == sel && e > 0)) smallTile(fb, (int)floorf(x + 0.5f), (int)y, games[i].icon, a);
        else tile(fb, x, y, s, r, games[i].icon, a);
        if (running.count(games[i].id)) // a line under what is open
            rrect(fb, (int)(x + s * 0.14f), (int)(y + s + (k > 0.5f ? 13 : 8)), (int)(s * 0.72f), 4, 2, WHITE, row * 220 / 255);
        if (i == sel && on == 0 && grown >= 1 && m.away <= 0) focus.aim(HOME, 100 + sel, x, y, s, s, r);
    }
    roundButtons(fb, f, on, up, bar); // over the tiles: their names stand right above them
    if (games.empty()) {
        text(fb, light(f), 60, COLUMN, BASE_TITLE, folder.empty() ? tr("Nothing here", "Здесь пусто") : tr("The folder is empty", "Папка пуста"), WHITE, 255);
        int x = icon(fb, f, 5, COLUMN, 750);
        text(fb, f, 28, x, 782, folder.empty() ? tr("Create a folder", "Создать папку") : tr("Choose games and apps", "Выбрать игры и приложения"), WHITE, 200);
        if (!status.empty()) text(fb, f, 24, COLUMN, BASE_TITLE - 78, status, WHITE, 220);
        return;
    }
    text(fb, light(f), 30, (int)(NEXT + (COLUMN - NEXT) * e), (int)(BASE_NAME + (99 - BASE_NAME) * e), fit(light(f), 30, games[sel].name, 900), WHITE,
         (int)(stay * between(m.since, 0.135f, 0.335f)));
    const float come = between(m.since, 0.30f, 0.50f);
    const int shown = m.dash < 0.5f ? (int)(stay * come * (1 - m.dash * 2)) : 0; // gives way to the widgets
    if (!shown) return;                                  // nothing to draw while the row moves
    auto a = [shown](int v) { return v * shown / 255; }; // the whole hub fades in, and slides up as it does
    const int off = (int)(28 * (1 - come) * (1 - come)) - up;
    const bool dir = counts[sel] >= 0, open = running.count(games[sel].id);
    if (!status.empty()) text(fb, f, 24, COLUMN, BASE_TITLE - 78 + off, fit(f, 24, status, 1100), WHITE, a(220));
    text(fb, light(f), 60, COLUMN - 3, BASE_TITLE + off, fit(light(f), 60, games[sel].name, 1000), WHITE, a(255));
    // a folder has no card1 of its own; the Library tile is a tile like a folder, and says what it holds in card1
    const std::string sub = dir && card1.empty() ? std::string(tr("Folder. Items: ", "Папка. Элементов: ")) + std::to_string(counts[sel]) : card1;
    int x = COLUMN;
    if (open) x = text(fb, medium(f), 26, x, BASE_LINE + off, tr("Running now", "Запущено"), WHITE, a(255)) + 28;
    text(fb, f, 26, x, BASE_LINE + off, sub, WHITE, a(185));
    const char *label = dir ? tr("Open", "Открыть") : open ? tr("Resume", "Вернуться") : tab ? tr("Open", "Открыть") : tr("Play", "Играть");
    pill(fb, f, COLUMN, PLAY + off, PLAY_W, PLAY_H, label, 8, on, a(255));
    const int dots = COLUMN + PLAY_W + 18;
    pill(fb, f, dots, PLAY + off, PLAY_H, PLAY_H, 0, 1, on, a(255));
    for (int i = -1; i < 2; i++) rrect(fb, dots + PLAY_H / 2 - 4 + i * 14, PLAY + off + PLAY_H / 2 - 4, 8, 8, 4, ink(heat[1]), a(255));
    if (dir) return;
    const int y = CARDS + off;
    { // information
        const int w = 420;
        card(fb, COLUMN, y, w, CARD_H, 9, on, a(255));
        text(fb, medium(f), 26, COLUMN + 28, y + 50, tr("Information", "Сведения"), WHITE, a(255));
        text(fb, f, 24, COLUMN + 28, y + 96, fit(f, 24, card1.empty() ? tr("Loading...", "Загрузка...") : card1, w - 56), WHITE, a(190));
        text(fb, f, 24, COLUMN + 28, y + CARD_H - 30, games[sel].id, WHITE, a(130));
    }
    const TrophyCard &t = trophyCard;
    const int cx = COLUMN + 420 + CARD_GAP, cw = 960;
    card(fb, cx, y, cw, CARD_H, 10, on, a(255));
    text(fb, medium(f), 26, cx + 28, y + 50, tr("Trophies", "Трофеи"), WHITE, a(255));
    if (card2.empty() || percent < 0 || !t.cup) { // still loading, or the game has no trophies
        text(fb, f, 24, cx + 28, y + 96, card2.empty() ? std::string(tr("Loading...", "Загрузка...")) : card2, WHITE, a(190));
        return;
    }
    text(fb, f, 24, cx + cw - 28 - width(f, 24, card2), y + 50, card2, WHITE, a(190));
    const std::string much = std::to_string(percent) + "%";
    const int after = text(fb, light(f), 64, cx + 26, y + 138, much, WHITE, a(255)) + 34;
    rrect(fb, cx + 28, y + 164, cw - 56, 6, 3, WHITE, a(50));
    if (percent) rrect(fb, cx + 28, y + 164, percent < 1 ? 6 : (cw - 56) * percent / 100, 6, 3, WHITE, a(255));
    t.cup(fb, t.grade, after, y + 76, 66, a(t.grade ? 255 : 110)); // the latest one
    text(fb, f, 26, after + 80, y + 106, t.name.empty() ? std::string(tr("Nothing earned yet", "Пока ничего не получено")) : fit(f, 26, t.name, cx + cw - 28 - after - 80), WHITE, a(255));
    text(fb, f, 22, after + 80, y + 138, t.when, WHITE, a(165));
    for (int k = 1, px = cx + 22; k < 5; k++) { // earned of each kind
        t.cup(fb, k, px, y + 182, 40, a(255));
        px = text(fb, f, 24, px + 46, y + 211, std::to_string(t.got[k]), WHITE, a(255)) + 34;
    }
}
}
