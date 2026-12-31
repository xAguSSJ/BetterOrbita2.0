// The start animation: the PS5's own background, with its particles, from its video, while the apps load. The clip plays
// once; then its last picture stays until the launcher is ready (three seconds at least, eight at most), and the
// launcher's screen melts in from it. No logo and no shade. The clip is read before the jailbreak (video.h).
#pragma once
#include <cstdint>
#include <cstring>
#include <vector>
#include "video.h"

namespace intro {
static video::Player clip;
static std::vector<uint32_t> held; // the picture on the screen: the clip's newest frame, kept for the hold
static float age = 0;              // seconds since the start
static bool started = false, finished = false;

// True until the animation has ended.
static bool running() { return !finished; }

// One frame of the start, into fb. The clip begins at the first frame, not before it. It returns false on the last
// frame, which is the picture the launcher melts in from.
static bool step(uint32_t *fb, float dt, bool ready) {
    if (!started) {
        started = true;
        held.assign((size_t)ui::W * ui::H, 0x06080d); // dark until the first frame, as the clip's first frames are
        clip.open(&video::startPack, false);          // no pack: it stays dark, and the start is over in three seconds
    }
    age += dt;
    clip.take(held.data()); // the newest frame, if there is a new one; after the clip ends, the last one stays
    memcpy(fb, held.data(), (size_t)ui::W * ui::H * 4);
    const bool done = (ready && age >= 3.f) || age >= 8.f;
    if (!done) return true;
    clip.close(); // after the newest frame was taken: closing frees the clip's pictures
    std::vector<uint32_t>().swap(held);
    finished = true;
    return false;
}
} // namespace intro
