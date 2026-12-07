/* Renderer checks across both the analytical fast path (wobble=0, square=0) and the full 3D fallback
   (wobble>0, square>0, heart, veins, wet): nothing clips outside drawn[], and byte-swapped matches bit-for-bit. */
#include "face.h"
#include "face_math.h"
#include "imu.h"
#include <math.h>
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

    static const struct { const char *name; uint32_t sc, ir; float wobble, square, slit, star; bool hetero; } cases[] = {
        {"fast_starboy",  0x8B3DFF, 0xFFE135, 0.0f, 0.0f, 0.0f, 0.0f, false},
        {"fast_cat",      0x8B3DFF, 0xFFE135, 0.0f, 0.0f, 1.0f, 0.0f, false},
        {"fast_star",     0x8B3DFF, 0xFFE135, 0.0f, 0.0f, 0.0f, 1.0f, true},
        {"fast_hetero",   0x8B3DFF, 0xFFE135, 0.0f, 0.0f, 0.0f, 0.0f, true},
        {"fast_cyan",     0x11153A, 0x00F0FF, 0.0f, 0.0f, 0.5f, 0.0f, false},
        {"full_wobble",   0xFFFFFF, 0x101014, 1.5f, 0.2f, 0.0f, 0.0f, false},
    };
    const int ncases = (int)(sizeof cases / sizeof cases[0]);

    for (int s = 0; s < ncases; s++) {
        /* 1. Bounding-box check: drawn pixels stay strictly inside drawn[0..4] (no clipping) */
        for (float t = 0; t < 6.0f; t += 1.0f) {
            face_t f = make_face(cases[s].sc, cases[s].ir, cases[s].wobble, cases[s].square, 0.25f, 0.10f, t);
            f.eye[0].slit = cases[s].slit;
            f.eye[0].star = cases[s].star;
            if (cases[s].slit > 0.5f) { f.eye[0].pw = 0.16f; f.eye[0].ph = 0.62f; }
            if (cases[s].star > 0.5f) { f.eye[0].pw = 0.50f; f.eye[0].ph = 0.54f; }
            f.hetero = cases[s].hetero ? 1 : 0;
            f.color2 = rgb565_from_888(0x2A001E);
            f.pupil_color2 = rgb565_from_888(0x00F0FF);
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

        /* 1b. 360-degree horizon roll check (0, +90, -90, 180 deg): no bounding clipping & byte-swap invariant */
        if (cases[s].slit == 0.0f && cases[s].wobble == 0.0f) {
            static const float rolls[] = {0.0f, 1.5707963f, -1.5707963f, 3.1415926f};
            for (int r_i = 0; r_i < 4; r_i++) {
                face_t fr = make_face(cases[s].sc, cases[s].ir, 0.0f, 0.0f, 0.25f, 0.20f, 0.5f);
                fr.eye[0].roll = rolls[r_i];
                fr.eye[0].star = cases[s].star;
                if (cases[s].star > 0.5f) { fr.eye[0].pw = 0.50f; fr.eye[0].ph = 0.54f; }
                face_t fq = fr;
                fq.swapped = 1;
                for (int i = 0; i < S * S; i++) {
                    a[i] = 0;
                    b[i] = 0;
                }
                face_draw(&fr, a, S, S);
                face_draw(&fq, b, S, S);
                face_rect_t r = fr.drawn[0];
                CHECK(r.x2 >= r.x1 && r.y2 >= r.y1, "rolled rect empty (%s r=%d)", cases[s].name, r_i);
                for (int x = r.x1; x <= r.x2; x++) CHECK(!a[r.y1 * S + x] && !a[r.y2 * S + x], "rolled horiz clip (%s r=%d x=%d)", cases[s].name, r_i, x);
                for (int y = r.y1; y <= r.y2; y++) CHECK(!a[y * S + r.x1] && !a[y * S + r.x2], "rolled vert clip (%s r=%d y=%d)", cases[s].name, r_i, y);
                fr.blush = 0.6f;
                fq = fr;
                fq.swapped = 1;
                for (int i = 0; i < S * S; i++) { a[i] = (uint16_t)(i * 2654435761u >> 16); b[i] = (uint16_t)(a[i] << 8 | a[i] >> 8); }
                face_draw(&fr, a, S, S);
                face_draw(&fq, b, S, S);
                for (int i = 0; i < S * S; i++) CHECK(b[i] == (uint16_t)(a[i] << 8 | a[i] >> 8), "rolled byte-swap differs (%s r=%d)", cases[s].name, r_i);
            }
        }

        /* 2. Two-eye + blush + shading + fallback overlay check: byte-swap matches bit-for-bit */
        for (int k = 0; k < 2; k++) {
            face_t p = make_face(cases[s].sc, cases[s].ir, cases[s].wobble, cases[s].square, 0.2f, 0.1f, 1.3f), q;
            p.eye[0].x = 120;
            p.eye[1].x = 346;
            p.eye[0].slit = p.eye[1].slit = cases[s].slit;
            p.eye[0].star = p.eye[1].star = cases[s].star;
            p.hetero = cases[s].hetero ? 1 : 0;
            p.color2 = rgb565_from_888(0x2A001E);
            p.pupil_color2 = rgb565_from_888(0x00F0FF);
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
    /* 3. Vertical left/right gyro yaw + 360-deg horizon roll */
    imu_t m = {0};
    for (int i = 0; i < 60; i++) imu_feed_gyro(&m, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.01f);
    CHECK(fabsf(m.tilt_x) < 0.02f && fabsf(m.tilt_roll) < 0.05f, "vertical rest should stay centered (roll=%.3f)", m.tilt_roll);
    for (int i = 0; i < 30; i++) imu_feed_gyro(&m, 0.0f, 1.0f, 0.0f, 0.0f, 1.2f, 0.0f, 0.01f);
    CHECK(m.tilt_x > 0.45f, "vertical turn right must look right (tilt_x=%.3f)", m.tilt_x);
    imu_t ml = {0};
    for (int i = 0; i < 60; i++) imu_feed_gyro(&ml, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.01f);
    for (int i = 0; i < 30; i++) imu_feed_gyro(&ml, 0.0f, 1.0f, 0.0f, 0.0f, -1.2f, 0.0f, 0.01f);
    CHECK(ml.tilt_x < -0.45f, "vertical turn left must look left (tilt_x=%.3f)", ml.tilt_x);

    imu_t r90 = {0};
    for (int i = 0; i < 80; i++) imu_feed_gyro(&r90, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.01f);
    CHECK(fabsf(r90.tilt_roll + 1.5707963f) < 0.1f, "90 deg CW roll=%.3f", r90.tilt_roll);
    imu_t l90 = {0};
    for (int i = 0; i < 80; i++) imu_feed_gyro(&l90, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.01f);
    CHECK(fabsf(l90.tilt_roll - 1.5707963f) < 0.1f, "90 deg CCW roll=%.3f", l90.tilt_roll);
    imu_t inv = {0};
    for (int i = 0; i < 120; i++) imu_feed_gyro(&inv, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.01f);
    CHECK(fabsf(fabsf(inv.tilt_roll) - 3.1415926f) < 0.12f, "180 deg upside down |roll|=%.3f", fabsf(inv.tilt_roll));

    imu_t flat = {0};
    for (int i = 0; i < 80; i++) imu_feed_gyro(&flat, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.01f);
    for (int i = 0; i < 100; i++) imu_feed_gyro(&flat, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.01f);
    CHECK(fabsf(flat.tilt_roll + 1.5707963f) < 0.25f, "flat <2s should preserve angle (roll=%.3f)", flat.tilt_roll);
    for (int i = 0; i < 250; i++) imu_feed_gyro(&flat, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.01f);
    CHECK(fabsf(flat.tilt_roll) < 0.08f, "flat >=2s must straighten to upright (roll=%.3f)", flat.tilt_roll);

    printf("face_test ok (%d paths verified + 360 horizon)\n", ncases);
    return 0;
}
