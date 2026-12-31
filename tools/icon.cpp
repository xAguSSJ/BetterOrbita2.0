// The word on the icon: "ORBITA" gives way to "Prospery Launcher"; the picture above it stays kiabi-design's.
// c++ -std=c++17 -O2 -Iinclude -Itools/preview tools/icon.cpp -o icon && ./icon <in.png> <bold font.ttf> <out.png>
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_image.h"
#include "stb_image_write.h"
#include "stb_truetype.h"
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>
int main(int, char **argv) {
    int w, h, n;
    unsigned char *p = stbi_load(argv[1], &w, &h, &n, 3);
    if (!p || w != 512 || h != 512) return 1;
    const int left = 36, right = 476; // where the word stands
    for (int y = 368; y < 452; y++) // the old word goes: the sky from its left to its right, and no edge above it
        for (int x = left; x < right; x++)
            for (int c = 0; c < 3; c++) {
                auto side = [&](int from) { int s = 0; for (int k = 0; k < 9; k++) s += p[(y * w + from + k) * 3 + c]; return s / 9.f; };
                const float a = side(left - 12), b = side(right + 1), t = (x - left) / float(right - left), in = y < 388 ? (y - 368) / 20.f : 1;
                unsigned char &q = p[(y * w + x) * 3 + c];
                q = (unsigned char)(q + (a + (b - a) * t - q) * in + .5f);
            }
    std::ifstream in(argv[2], std::ios::binary);
    std::vector<unsigned char> file((std::istreambuf_iterator<char>(in)), {});
    stbtt_fontinfo f;
    if (!stbtt_InitFont(&f, file.data(), stbtt_GetFontOffsetForIndex(file.data(), 0))) return 1;
    const char *word = "Prospery Launcher";
    auto wide = [&](float sc) { float x = 0; for (const char *c = word; *c; c++) { int a, l; stbtt_GetCodepointHMetrics(&f, *c, &a, &l), x += (a + stbtt_GetCodepointKernAdvance(&f, *c, c[1])) * sc; } return x; };
    float px = 86; // the height of the word; smaller when the word would not fit the band
    if (wide(stbtt_ScaleForPixelHeight(&f, px)) > right - left - 16) px *= (right - left - 16) / wide(stbtt_ScaleForPixelHeight(&f, px));
    const float s = stbtt_ScaleForPixelHeight(&f, px);
    float x = (w - wide(s)) / 2;
    for (const char *c = word; *c; c++) {
        int a, l, gw, gh, ox, oy;
        const float at = x - (int)x;
        unsigned char *g = stbtt_GetCodepointBitmapSubpixel(&f, s, s, at, 0, *c, &gw, &gh, &ox, &oy);
        for (int j = 0; j < gh; j++)
            for (int i = 0; i < gw; i++) {
                const int u = (int)x + ox + i, v = 440 + oy + j;
                if (u < 0 || u >= w || v < 0 || v >= h) continue;
                for (int k = 0; k < 3; k++) { unsigned char &q = p[(v * w + u) * 3 + k]; q = (unsigned char)(q + (255 - q) * g[j * gw + i] / 255); }
            }
        stbtt_FreeBitmap(g, 0);
        stbtt_GetCodepointHMetrics(&f, *c, &a, &l), x += (a + stbtt_GetCodepointKernAdvance(&f, *c, c[1])) * s;
    }
    return !stbi_write_png(argv[3], w, h, 3, p, w * 3);
}
