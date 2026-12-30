// The user's picture in the top bar, round, as the PS5 shows it. The path of the PS4's own avatar is not known to this
// launcher, so a picture put at /data/orbita/avatar.png (or .jpg) is used when there is one; without one, a silhouette.
#pragma once
#include "games.h"
#define PROFILE_PAGE "pssettings:play?mode=settings&function=profile" // the user's profile page: not checked on a console yet

// 44x44 ARGB inside a circle, which is what the top bar draws; never freed, the bar keeps it for the whole run
static uint32_t *avatarIcon() {
    const int n = 44, r = n / 2;
    uint32_t *p = image("/data/orbita/avatar.png", n, n);
    if (!p) p = image("/data/orbita/avatar.jpg", n, n);
    if (!p) { // a plain silhouette: a head and shoulders on slate
        p = (uint32_t *)malloc((size_t)n * n * 4);
        for (int y = 0; p && y < n; y++)
            for (int x = 0; x < n; x++) {
                const float fx = x + 0.5f - r, head = y + 0.5f - 17, shoulders = (y + 0.5f - 38) / 11.f;
                const bool body = fx * fx + head * head <= 49.f || (fx / 14.f) * (fx / 14.f) + shoulders * shoulders <= 1.f;
                p[y * n + x] = body ? 0xc8d0e0 : 0x2a3350;
            }
    }
    if (p) // outside the circle the picture is transparent; inside, it is opaque
        for (int y = 0; y < n; y++)
            for (int x = 0; x < n; x++) {
                const float fx = x + 0.5f - r, fy = y + 0.5f - r;
                const bool in = fx * fx + fy * fy <= (float)(r * r);
                p[y * n + x] = in ? 0xff000000 | (p[y * n + x] & 0xffffff) : 0;
            }
    return p;
}
