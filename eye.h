#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { EyeWidth = 128, EyeHeight = 64, EyeBytes = 1024 };

typedef struct {
    uint32_t tick, seed;
    int x, y, tx, ty; // sixteenths of a pixel
    int dwell, blink, rest, ripple, glitch;
    int noise, wave, speed, invert;
} Eye;

static inline Eye eye_init(void) {
    return (Eye){.seed = 713, .dwell = 45, .rest = 90, .noise = 1, .wave = 2, .speed = 2};
}

static inline uint32_t eye_rand(Eye* e) {
    e->seed = e->seed * 1664525u + 1013904223u;
    return e->seed >> 8;
}

static inline void eye_aim(Eye* e, int dx, int dy) {
    e->tx = dx * 24 * 16;
    e->ty = dy * 10 * 16;
    e->dwell = 50;
}

static inline void eye_blink(Eye* e) {
    e->blink = 10;
    e->rest = 75 + eye_rand(e) % 95;
    e->ripple = 1;
}

static inline int eye_ease(int delta, int speed) {
    return delta * speed / 8 + (delta > 0) - (delta < 0);
}

static inline void eye_step(Eye* e) {
    ++e->tick;
    if(--e->dwell <= 0) {
        e->tx = ((int)(eye_rand(e) % 41) - 20) * 16;
        e->ty = ((int)(eye_rand(e) % 15) - 7) * 16;
        e->dwell = (45 + eye_rand(e) % 100) / e->speed;
    }
    e->x += eye_ease(e->tx - e->x, e->speed);
    e->y += eye_ease(e->ty - e->y, e->speed);
    if(e->ripple && ++e->ripple > 34) e->ripple = 0;
    if(e->blink) --e->blink;
    else if(--e->rest <= 0) eye_blink(e);
    if(e->glitch) --e->glitch;
    else if(eye_rand(e) % 260 < (unsigned)e->noise) e->glitch = 3;
}

static inline int eye_abs(int a) { return a < 0 ? -a : a; }

static inline bool eye_iris(int x, int y, int pupil, int grain) {
    int r = x*x + y*y;
    if(r > 441) return r > 490 || grain > 4;
    int a = eye_abs(x + 7), b = eye_abs(y + 8);
    if(a*a + b*b <= 10 || (a == 0 && b <= 6) || (b == 0 && a <= 5) ||
       (x-8)*(x-8) + (y-7)*(y-7) <= 3 || (x+2)*(x+2) + (y+12)*(y+12) <= 2)
        return true;
    if(r > 348 || r <= pupil*pupil) return false;
    if(r <= (pupil+1)*(pupil+1)) return grain > 2;
    // Octant slope indexes a strand; adjacent strands vary in length and brightness.
    a = eye_abs(x);
    b = eye_abs(y);
    int ray = a > b ? 28*b/a : 56 - 28*a/b;
    unsigned strand = (ray + 61*(x < 0) + 127*(y < 0)) * 2654435761u >> 24;
    if(r > 307) return (strand & 3) == 0 && grain > 4;
    return (strand & 7) >= (unsigned)(2 + (y < -4) + (r > 200) + (grain < 3)) &&
           r < 164 + (int)(strand & 248);
}

static inline bool eye_pixel(const Eye* e, int x, int y, int upper, int lower, int pupil) {
    int d = eye_abs(x - 64), v = y - 32;
    int grain = (x*37 + y*13 + x*y*7) & 15;
    int arch = 3600 - d*d;
    int seam = 35 - d*d/600;
    int top = seam - arch*upper/3600, bottom = seam + arch*lower/3600;
    if(d <= 60 && y >= top && y <= bottom) {
        if(y == top || y == bottom) return true;
        int u = x - 64 - e->x/16, w = v - e->y/16;
        if(u*u + w*w <= 490) return eye_iris(u, w, pupil, grain);
        int edge = y - top;
        if(edge <= 3 || d > 47) return grain >= (edge == 1 ? 10 : 4);
        return y != bottom-1 || grain > 2;
    }
    // Engraved lid contours, spires and mirrored corner flourishes.
    int gap = y < top ? top-y : y-bottom;
    if(d <= 60 && gap <= 2) return false;
    if(d < 57 && (gap == 4 || (gap == 5 && d > 28 && y < top))) return true;
    if(d < 54 && gap > 5 && gap < 14) {
        int barb = eye_abs((d - gap/2 + 7) % 12 - 6);
        if(barb*3 + gap < (y < top ? 13 : 10)) return true;
    }
    if(d >= 48 && eye_abs(eye_abs(y-29) - (d-48)) <= (d < 57)) return true;
    if(d + eye_abs(eye_abs(v)-28) == 3) return true;
    if(!e->ripple || !e->wave) return false;
    int radius = 3*e->ripple - 12*((x+2*y)&1);
    int dist = d*d + 2*v*v;
    return radius > 0 && eye_abs(dist-radius*radius) < radius*3 && grain < e->wave*3;
}

// XBM: row-major, least significant bit first, 1 = lit.
static inline void eye_render(const Eye* e, uint8_t out[EyeBytes]) {
    static const int up[] = {25,24,22,18,12,5,0,0,7,18,25};
    static const int down[] = {19,19,18,17,13,7,0,3,11,17,19};
    int pupil = 7 + eye_abs((int)(e->tick % 64)-32)/10 + (e->blink > 0);
    for(int y = 0; y < 64; ++y) {
        int band = (y + (int)(e->tick % 31)*7) % 29;
        int shift = e->noise && e->glitch && band < 3 ? (y < 32 ? 3 : -3)*e->noise : 0;
        for(int i = 0; i < 16; ++i) {
            uint8_t bits = 0;
            for(int j = 0; j < 8; ++j) {
                int x = (8*i + j + shift + 128) & 127;
                bool lit = eye_pixel(e, x, y, up[e->blink], down[e->blink], pupil);
                if(shift && band == 0 && ((x + y*3) % 17 < 5)) lit = !lit;
                if(lit != e->invert) bits |= 1u << j;
            }
            out[y*16+i] = bits;
        }
    }
}
