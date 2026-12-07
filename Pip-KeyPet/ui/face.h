/* Procedural face renderer: pure C, no LVGL, no platform code.
   Supports modular Starboy-inspired face skins plus the classic 3D ellipsoid Pip face. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    float x, y;              /* center on screen, px */
    float w, h, depth;       /* ellipsoid / eye size, px */
    float yaw, pitch, roll;  /* orientation, rad: yaw + faces right, pitch + faces down, roll + clockwise */
    float taper;             /* egg shape: + narrower at the top, -0.6..0.6 */
    float lid;               /* upper lid closure, 0..1 of the eye height */
    float tilt;              /* lid slope (px/px in the eye frame), + lower toward +x */
    float smile;             /* 0..1, lower edge cut by an arc -> ^ ^ */
    float look_x, look_y;    /* pupil direction on the ball relative to its front, rad */
    float pw, ph;            /* pupil half size, fraction of the ball radius */
    float square;            /* pupil shape: 0 round .. 1 square */
    float slit;              /* pupil cat-eye slit morph: 0 round/oval .. 1 pointed almond */
    float star;              /* pupil 4-point sparkle star morph: 0 round/oval .. 1 star */
    float heart;             /* pupil morph into a heart, 0..1, also tints it to heart_color */
    float wobble, wob_t;     /* living outline: amplitude px, and its own clock in s */
    float glint;             /* white catchlights in the pupil, 0..1 */
    float spiral;            /* hypnotic spiral pupil, 0..1 */
    float veins;             /* red veins on the white, 0..1 */
    float wet;               /* tears welling up on the lower lid, 0..1 */
} eye_t;

typedef struct { int x1, y1, x2, y2; } face_rect_t; /* inclusive; empty when x2 < x1 */

typedef struct {
    eye_t eye[2];
    uint16_t color, pupil_color, heart_color; /* RGB565 (left / both eyes) */
    uint16_t color2, pupil_color2;            /* RGB565 (right eye when hetero != 0) */
    float shading;               /* strength of the soft shadow crescent on the lower right, 0 = flat */
    float blush;                 /* pink cheeks under the eyes, 0..1 */
    uint16_t blush_color, vein_color, water_color;
    uint8_t swapped;             /* buf holds byte-swapped RGB565 (the panel's order); colours above stay plain */
    uint8_t hetero;              /* 0 same palette for both eyes, 1 right eye uses color2/pupil_color2 */
    uint8_t mood_id;             /* PIP_* mood index */
    uint8_t speaking;            /* 0..255 voice activity for reactive mouths */
    uint8_t battery_state;       /* 0 normal, 1 charging, 2 low (<20%), 3 critical (<10%) */
    float clock_t;               /* continuous animation time (s) */
    face_rect_t drawn[5];        /* render state: boxes painted last frame (0..1 eyes, 2..3 cheeks, 4 mouth/accent) */
} face_t;

/* Clears last frame's regions and paints the eyes + cheeks into a w*h RGB565 buffer on black. */
face_rect_t face_draw(face_t *f, uint16_t *buf, int w, int h);

/* Optional (firmware): draw a frame in the background. */
extern void (*face_start)(face_t *f, uint16_t *buf, int w, int h);
extern volatile int face_busy;

/* Optional (firmware): stream pure-face frames straight to the display panel (zero LVGL copy). */
extern void (*face_present)(const uint16_t *buf, int y1, int y2);
extern bool (*face_present_busy)(void);

/* Optional: run job(ctx, y0, y1) over rows y0..y1-1 split between cores. */
extern void (*face_parallel)(void (*job)(void *ctx, int y0, int y1), void *ctx, int y0, int y1);
