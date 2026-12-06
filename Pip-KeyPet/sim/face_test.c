/* Renderer checks across both the analytical fast path (wobble=0, square=0) and the full 3D fallback
   (wobble>0, square>0, heart, veins, wet): nothing clips outside drawn[], and byte-swapped matches bit-for-bit. */
#include "face.h"
#include "face_math.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c, msg, ...) do { if (!(c)) { fprintf(stderr, "FAIL: " msg "\n", ##__VA_ARGS__); exit(1); } } while (0)

#define S 466
static uint16_t a[S * S], b[S * S];

static face_t make_face(uint32_t sclera_rgb, uint32_t iris_rgb, float wobble, float square, float lid, float smile, float wob_t)
{
    eye_t e = {.x = 233, .y = 233, .w = 171, .h = 200, .depth = 85, .lid = lid, .tilt = 0.45f,
               .smile = smile, .taper = 0.25f, .pw = 0.32f, .ph = 0.40f, .square = square,
               .wobble = wobble, .wob_t = wob_t};
    face_t f = {.eye = {e, e},
                .color = rgb565_from_888(sclera_rgb),
                .pupil_color = rgb565_from_888(iris_rgb),
                .heart_color = 0xF8AF,
                .blush_color = 0xFA6D,
                .shading = 0.5f};
    f.eye[1].x = 1000; /* off screen */
    for (int i = 0; i < 5; i++) f.drawn[i] = (face_rect_t){0, 0, -1, -1};
    return f;
}

int main(void)
{
    /* tiny lid/smile spring settling around zero must not cut anything */
    face_t f0 = make_face(0x8B3DFF, 0xFFE135, 0, 0, 0, 0, 0);
    face_t f1 = make_face(0x8B3DFF, 0xFFE135, 0, 0, 0.03f, 0.03f, 0);
    memset(a, 0, sizeof a);
    memset(b, 0, sizeof b);
    face_draw(&f0, a, S, S);
    face_draw(&f1, b, S, S);
    CHECK(!memcmp(a, b, sizeof a), "tiny lid/smile changed the eye");

    static const struct { const char *name; uint32_t sc, ir; float wobble, square; } cases[] = {
        {"fast_starboy",  0x8B3DFF, 0xFFE135, 0.0f, 0.0f},
        {"fast_crimson",  0x2A001E, 0xFF9000, 0.0f, 0.0f},
        {"fast_cyan",     0x11153A, 0x00F0FF, 0.0f, 0.0f},
        {"full_wobble",   0xFFFFFF, 0x101014, 1.5f, 0.2f},
    };
    const int ncases = (int)(sizeof cases / sizeof cases[0]);

    for (int s = 0; s < ncases; s++) {
        /* 1. Bounding-box check: drawn pixels stay strictly inside drawn[0..4] (no clipping) */
        for (float t = 0; t < 6.0f; t += 1.0f) {
            face_t f = make_face(cases[s].sc, cases[s].ir, cases[s].wobble, cases[s].square, 0.25f, 0.10f, t);
            f.eye[0].look_x = (t - 3.0f) * 0.25f;
            f.eye[0].look_y = (t - 2.0f) * 0.15f;
            f.clock_t = t;
            memset(a, 0, sizeof a);
            face_draw(&f, a, S, S);
            face_rect_t r = f.drawn[0];
            CHECK(r.x2 >= r.x1 && r.y2 >= r.y1, "eye rect empty (%s)", cases[s].name);
            CHECK(f.drawn[4].x2 < f.drawn[4].x1, "mouth rect must be empty (%s)", cases[s].name);
            for (int x = r.x1; x <= r.x2; x++) CHECK(!a[r.y1 * S + x] && !a[r.y2 * S + x], "eye touches horizontal border (%s t=%.1f x=%d)", cases[s].name, t, x);
            for (int y = r.y1; y <= r.y2; y++) CHECK(!a[y * S + r.x1] && !a[y * S + r.x2], "eye touches vertical border (%s t=%.1f y=%d)", cases[s].name, t, y);
        }

        /* 2. Two-eye + blush + shading + fallback overlay check: byte-swap matches bit-for-bit */
        for (int k = 0; k < 2; k++) {
            face_t p = make_face(cases[s].sc, cases[s].ir, cases[s].wobble, cases[s].square, 0.2f, 0.1f, 1.3f), q;
            p.eye[0].x = 120;
            p.eye[1].x = 346;
            p.shading = (float)k;
            p.blush = 0.6f;
            p.vein_color = 0xD9A7;
            p.water_color = 0xAEDF;
            p.clock_t = 1.3f;
            if (s == ncases - 1) {
                p.eye[0].wet = (float)k;
                p.eye[0].veins = (float)k;
                p.eye[0].heart = (float)(1 - k);
            }
            q = p;
            q.swapped = 1;
            for (int i = 0; i < S * S; i++) {
                a[i] = (uint16_t)(i * 2654435761u >> 16);
                b[i] = (uint16_t)(a[i] << 8 | a[i] >> 8);
            }
            face_draw(&p, a, S, S);
            face_draw(&q, b, S, S);
            for (int i = 0; i < S * S; i++) CHECK(b[i] == (uint16_t)(a[i] << 8 | a[i] >> 8), "byte-swapped drawing differs (%s)", cases[s].name);
        }
    }
    printf("face_test ok (%d paths verified)\n", ncases);
    return 0;
}
