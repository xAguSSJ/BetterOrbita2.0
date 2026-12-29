// Arabic for a renderer that draws one glyph after another: joins the letters and puts them in visual order.
// A reduced form of the Unicode bidirectional algorithm: enough for interface lines and game titles.
#pragma once
#include <stdint.h>
#include <string>
#include <vector>

namespace rtl {
static uint32_t utf8(const std::string &s, size_t &p) { // one UTF-8 letter
    unsigned char b = s[p++];
    int extra = b >= 0xf0 ? 3 : b >= 0xe0 ? 2 : b >= 0xc0 ? 1 : 0;
    uint32_t ch = extra ? b & (0x3f >> extra) : b;
    while (extra-- && p < s.size()) ch = ch << 6 | (s[p++] & 0x3f);
    return ch;
}
// U+0621..U+064A: first presentation form and how many there are (2: joins to the right only, 4: both sides)
static const struct { uint16_t first; uint8_t forms; } LETTER[] = {
    {0xfe80, 1}, {0xfe81, 2}, {0xfe83, 2}, {0xfe85, 2}, {0xfe87, 2}, {0xfe89, 4}, {0xfe8d, 2}, {0xfe8f, 4},
    {0xfe93, 2}, {0xfe95, 4}, {0xfe99, 4}, {0xfe9d, 4}, {0xfea1, 4}, {0xfea5, 4}, {0xfea9, 2}, {0xfeab, 2},
    {0xfead, 2}, {0xfeaf, 2}, {0xfeb1, 4}, {0xfeb5, 4}, {0xfeb9, 4}, {0xfebd, 4}, {0xfec1, 4}, {0xfec5, 4},
    {0xfec9, 4}, {0xfecd, 4}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 4},
    {0xfed1, 4}, {0xfed5, 4}, {0xfed9, 4}, {0xfedd, 4}, {0xfee1, 4}, {0xfee5, 4}, {0xfee9, 4}, {0xfeed, 2},
    {0xfeef, 2}, {0xfef1, 4}};
static int forms(uint32_t c) { return c >= 0x621 && c <= 0x64a ? LETTER[c - 0x621].forms : 0; }
static bool mark(uint32_t c) { return (c >= 0x64b && c <= 0x65f) || c == 0x670; }

static std::vector<uint32_t> shape(const std::vector<uint32_t> &in) {
    std::vector<uint32_t> out;
    const int n = in.size();
    bool before = false; // the previous letter connects to the next one
    for (int i = 0; i < n; i++) {
        const uint32_t c = in[i];
        if (mark(c)) { out.push_back(c); continue; }
        const int count = forms(c);
        int j = i + 1;
        while (j < n && mark(in[j])) j++;
        const bool joinsBefore = before && count >= 2;
        if (c == 0x644 && j < n && (in[j] == 0x622 || in[j] == 0x623 || in[j] == 0x625 || in[j] == 0x627)) {
            const uint32_t lamAlef = in[j] == 0x622 ? 0xfef5 : in[j] == 0x623 ? 0xfef7 : in[j] == 0x625 ? 0xfef9 : 0xfefb;
            out.push_back(lamAlef + (before ? 1 : 0));
            for (int k = i + 1; k < j; k++) out.push_back(in[k]);
            before = false, i = j;
            continue;
        }
        const bool joinsAfter = count == 4 && j < n && forms(in[j]) >= 2;
        uint32_t glyph = c; // isolated: the plain letter (the font has no isolated forms for most)
        if (c != 0x640 && count >= 2) {
            if (joinsBefore && joinsAfter) glyph = LETTER[c - 0x621].first + 3;
            else if (joinsBefore) glyph = LETTER[c - 0x621].first + 1;
            else if (joinsAfter) glyph = LETTER[c - 0x621].first + 2;
        }
        out.push_back(glyph);
        before = joinsAfter;
    }
    return out;
}
enum Kind { L, R, NUM, NEUTRAL };
static bool digit(uint32_t c) { return (c >= '0' && c <= '9') || (c >= 0x660 && c <= 0x669); }
static Kind kind(uint32_t c) {
    if (digit(c)) return NUM;
    if ((c >= 0x620 && c <= 0x6ff) || (c >= 0xfb50 && c <= 0xfdff) || (c >= 0xfe70 && c <= 0xfefc)) return R;
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= 0xc0 && c < 0x2000) || c >= 0x3040) return L;
    return NEUTRAL;
}
static uint32_t mirrored(uint32_t c) {
    switch (c) {
        case '(': return ')'; case ')': return '(';
        case '[': return ']'; case ']': return '[';
        case '<': return '>'; case '>': return '<';
        default: return c;
    }
}
// glyphs from left to right; arabicUi: a line with any Arabic reads right to left, whatever it starts with
static std::vector<uint32_t> visual(const std::string &s, bool arabicUi) {
    std::vector<uint32_t> in;
    for (size_t p = 0; p < s.size();) in.push_back(utf8(s, p));
    std::vector<uint32_t> c = shape(in);
    const int n = c.size();
    std::vector<Kind> k(n);
    for (int i = 0; i < n; i++) k[i] = kind(c[i]);
    for (int i = 0; i < n; i++) { // "5 / 20", "12:30", "1.5", "50%" stay together
        if (k[i] != NUM) continue;
        int j = i + 1;
        while (j < n && (c[j] == ' ' || c[j] == '/' || c[j] == '.' || c[j] == ',' || c[j] == ':' || c[j] == '-')) j++;
        bool joined = j < n && k[j] == NUM && j > i + 1;
        for (int m = i + 1; joined && m < j; m++)
            if (c[m] == ' ' && !(c[m - 1] == '/' || (m + 1 < n && c[m + 1] == '/'))) joined = false;
        if (joined)
            for (int m = i + 1; m < j; m++) k[m] = NUM;
        if (i + 1 < n && c[i + 1] == '%') k[i + 1] = NUM;
    }
    for (int i = 0; i + 1 < n; i++) // the slash that starts a path
        if (c[i] == '/' && kind(c[i + 1]) == L && (!i || c[i - 1] == ' ')) k[i] = L;
    int base = 0;
    bool arabic = false;
    for (int i = 0; i < n; i++) arabic = arabic || k[i] == R;
    if (arabicUi && arabic) base = 1;
    else
        for (int i = 0; i < n; i++)
            if (k[i] == L || k[i] == R) { base = k[i] == R; break; }
    std::vector<int> level(n, base);
    bool afterR = false;
    for (int i = 0; i < n; i++) {
        if (k[i] == R) level[i] = 1, afterR = true;
        else if (k[i] == L) level[i] = base ? 2 : 0, afterR = false;
        else if (k[i] == NUM) level[i] = base || afterR ? 2 : 0;
    }
    for (int i = 0; i < n;) { // spaces and punctuation take the direction of both neighbours, else the line's
        if (k[i] != NEUTRAL) { i++; continue; }
        int j = i;
        while (j < n && k[j] == NEUTRAL) j++;
        const int a = i ? i - 1 : -1, b = j < n ? j : -1;
        int v = base;
        if (a >= 0 && b >= 0) {
            if (base && (k[a] == L || k[b] == L) && k[a] != R && k[b] != R) v = 2;
            else if (!base && level[a] && level[b]) v = 1;
        }
        for (; i < j; i++) level[i] = v;
    }
    for (int i = 1; i < n; i++)
        if (mark(c[i])) level[i] = level[i - 1];
    for (int i = 0; i < n; i++)
        if (level[i] & 1) c[i] = mirrored(c[i]);
    for (int l = 2; l > 0; l--)
        for (int i = 0; i < n;) {
            if (level[i] < l) { i++; continue; }
            int j = i;
            while (j < n && level[j] >= l) j++;
            for (int a = i, b = j - 1; a < b; a++, b--) {
                const uint32_t t = c[a];
                c[a] = c[b], c[b] = t;
            }
            i = j;
        }
    return c;
}
// only lines with Arabic bytes need the work above
static bool needed(const std::string &s) {
    for (unsigned char b : s)
        if (b >= 0xd8 && b <= 0xdb) return true;
    return false;
}
}
