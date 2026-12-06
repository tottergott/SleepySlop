/* Single clean AMOLED dark theme for the menu and apps. */
#pragma once
#include "lvgl.h"
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t bg, text, dim, faint, panel, accent, good;
    const lv_font_t *small, *body, *title;
    int radius;
    bool caps;
} theme_t;

extern const theme_t *const th;

const char *th_label(const char *text);
lv_obj_t *th_text(lv_obj_t *parent, const lv_font_t *font, uint32_t color, const char *text);
lv_obj_t *th_text_at(lv_obj_t *scr, const lv_font_t *font, uint32_t color, const char *text, int x, int y);
lv_obj_t *th_button(lv_obj_t *parent, const char *text, bool primary, lv_event_cb_t cb);
lv_obj_t *th_button_at(lv_obj_t *scr, int x, int y, int w, const char *text, bool primary, lv_event_cb_t cb);
lv_obj_t *th_box(lv_obj_t *parent, int x, int y, int w, int h, int radius, uint32_t color);
void th_screen(lv_obj_t *scr);
