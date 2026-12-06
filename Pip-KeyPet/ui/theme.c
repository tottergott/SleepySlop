#include "theme.h"
#include <limits.h>
#include <string.h>

LV_FONT_DECLARE(font_instr_20)
LV_FONT_DECLARE(font_instr_28)
LV_FONT_DECLARE(font_instr_40)

static const theme_t amoled_theme = {
    .bg = 0x000000,
    .text = 0xEFECE6,
    .dim = 0x8E8C86,
    .faint = 0x26262A,
    .panel = 0x161619,
    .accent = 0xFF5A1F,
    .good = 0x34C759,
    .small = &font_instr_20,
    .body = &font_instr_28,
    .title = &font_instr_40,
    .radius = 8,
    .caps = true,
};

const theme_t *const th = &amoled_theme;

/* UTF-8 upper case for Latin and Russian, which is all the UI writes */
static void caps(char *out, const char *text, int max)
{
    const unsigned char *s = (const unsigned char *)text;
    int n = 0;
    while (*s && n < max) {
        if (*s >= 'a' && *s <= 'z') { out[n++] = (char)(*s++ - 32); continue; }
        if (s[0] == 0xD0 && s[1] >= 0xB0 && s[1] <= 0xBF) { out[n++] = (char)0xD0, out[n++] = (char)(s[1] - 0x20), s += 2; continue; }
        if (s[0] == 0xD1 && s[1] >= 0x80 && s[1] <= 0x8F) { out[n++] = (char)0xD0, out[n++] = (char)(s[1] + 0x20), s += 2; continue; }
        if (s[0] == 0xD1 && s[1] == 0x91) { out[n++] = (char)0xD0, out[n++] = (char)0x81, s += 2; continue; }
        out[n++] = (char)*s++;
    }
    out[n] = 0;
}

const char *th_label(const char *text)
{
    if (!th->caps) return text;
    static char ring[4][96];
    static int slot;
    char *out = ring[slot = (slot + 1) % 4];
    caps(out, text, 92);
    return out;
}

lv_obj_t *th_text(lv_obj_t *parent, const lv_font_t *font, uint32_t color, const char *text)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    if (th->caps) lv_obj_set_style_text_letter_space(l, 1, 0);
    if (th->caps && strlen(text) > 92) {
        lv_label_set_text(l, text);
        caps(lv_label_get_text(l), lv_label_get_text(l), INT_MAX);
        lv_label_set_text(l, NULL);
    } else {
        lv_label_set_text(l, th_label(text));
    }
    return l;
}

lv_obj_t *th_text_at(lv_obj_t *scr, const lv_font_t *font, uint32_t color, const char *text, int x, int y)
{
    lv_obj_t *l = th_text(scr, font, color, text);
    if (x < 0) lv_obj_align(l, LV_ALIGN_TOP_MID, 0, y);
    else lv_obj_set_pos(l, x, y), lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_LEFT, 0);
    return l;
}

lv_obj_t *th_button(lv_obj_t *parent, const char *text, bool primary, lv_event_cb_t cb)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_style_radius(b, th->radius, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_pad_hor(b, 20, 0);
    lv_obj_set_style_pad_ver(b, 12, 0);
    lv_obj_set_style_min_height(b, 52, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(primary ? th->accent : th->bg), 0);
    lv_obj_set_style_bg_opa(b, primary ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    if (!primary) {
        lv_obj_set_style_border_width(b, 2, 0);
        lv_obj_set_style_border_color(b, lv_color_hex(th->faint), 0);
    }
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *l = th_text(b, th->small, primary ? th->bg : th->text, text);
    lv_obj_center(l);
    return b;
}

lv_obj_t *th_button_at(lv_obj_t *scr, int x, int y, int w, const char *text, bool primary, lv_event_cb_t cb)
{
    lv_obj_t *b = th_button(scr, text, primary, cb);
    lv_obj_set_style_min_height(b, 0, 0);
    lv_obj_set_style_pad_all(b, 0, 0);
    lv_obj_set_size(b, w, 44);
    lv_obj_set_pos(b, x, y);
    if (!primary) lv_obj_set_style_border_color(b, lv_color_hex(th->text), 0);
    return b;
}

lv_obj_t *th_box(lv_obj_t *parent, int x, int y, int w, int h, int radius, uint32_t color)
{
    lv_obj_t *d = lv_obj_create(parent);
    lv_obj_remove_style_all(d);
    lv_obj_set_size(d, w, h);
    lv_obj_set_style_radius(d, radius, 0);
    lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(d, lv_color_hex(color), 0);
    lv_obj_set_pos(d, x, y);
    lv_obj_remove_flag(d, LV_OBJ_FLAG_CLICKABLE);
    return d;
}

void th_screen(lv_obj_t *scr)
{
    lv_obj_set_style_bg_color(scr, lv_color_hex(th->bg), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
}
