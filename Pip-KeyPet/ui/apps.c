/* Kept apps: Persistent Character Picker ("Характер") and Care ("Пип"). */
#include "pip.h"
#include "shell.h"
#include "theme.h"
#include "voice.h"
#include <math.h>
#include <stdio.h>

static void recolor(lv_obj_t *o, uint32_t color) { lv_obj_set_style_bg_color(o, lv_color_hex(color), 0); }

/* ================= Характер: permanent character / mood selector ================= */

#define MAX_PERSONAS 8
static struct {
    lv_obj_t *cards[MAX_PERSONAS];
    int cur;
} pr;

static void persona_refresh(void)
{
    int n = pip_persona_count();
    for (int i = 0; i < n && i < MAX_PERSONAS; i++) {
        bool on = i == pr.cur;
        uint32_t acc = pip_persona_accent(i);
        lv_obj_set_style_border_color(pr.cards[i], lv_color_hex(on ? acc : th->faint), 0);
        lv_obj_set_style_border_width(pr.cards[i], on ? 2 : 1, 0);
        lv_obj_set_style_bg_color(pr.cards[i], lv_color_hex(on ? 0x1E1F26 : th->panel), 0);
    }
}

static void persona_pick(lv_event_t *e)
{
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    pr.cur = idx;
    persona_refresh();
    pip_set_persona(idx);
    shell_home();
}

static bool persona_button(int id)
{
    if (id != PIP_BTN_PWR) return false;
    pr.cur = (pr.cur + 1) % pip_persona_count();
    persona_refresh();
    pip_set_persona(pr.cur);
    return true;
}

static void persona_open(lv_obj_t *scr)
{
    pr.cur = pip_persona_index();
    lv_obj_t *title = th_text(scr, th->body, th->text, "Характер");
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 32);

    int n = pip_persona_count();
    if (n > MAX_PERSONAS) n = MAX_PERSONAS;
    const int cw = 168, ch = 58, gx = 10, gy = 10;
    const int x0 = (466 - (2 * cw + gx)) / 2, y0 = 84;
    for (int i = 0; i < n; i++) {
        uint32_t acc = pip_persona_accent(i);
        int col = i & 1, row = i >> 1;
        int x = x0 + col * (cw + gx), y = y0 + row * (ch + gy);
        lv_obj_t *card = pr.cards[i] = lv_button_create(scr);
        lv_obj_remove_style_all(card);
        lv_obj_set_size(card, cw, ch);
        lv_obj_set_pos(card, x, y);
        lv_obj_set_style_radius(card, 14, 0);
        lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(card, lv_color_hex(th->panel), 0);
        lv_obj_set_style_border_width(card, 1, 0);
        lv_obj_set_style_border_color(card, lv_color_hex(th->faint), 0);
        lv_obj_add_event_cb(card, persona_pick, LV_EVENT_CLICKED, (void *)(intptr_t)i);

        th_box(card, 10, (ch - 12) / 2, 12, 12, LV_RADIUS_CIRCLE, acc);

        lv_obj_t *nm = th_text(card, th->small, th->text, pip_persona_name(i));
        lv_obj_set_style_text_align(nm, LV_TEXT_ALIGN_LEFT, 0);
        lv_obj_align(nm, LV_ALIGN_LEFT_MID, 28, 0);
    }
    persona_refresh();
}

/* ================= Пип: needs, feed and play ================= */

typedef struct {
    lv_obj_t *cells[16], *val;
    int n;
    uint32_t color;
} meter_t;

static struct {
    meter_t m[5];
    lv_obj_t *state;
    lv_timer_t *timer;
} care;

static void meter_make(meter_t *m, lv_obj_t *scr, int x, int y, uint32_t color)
{
    m->color = color;
    m->n = 16;
    for (int i = 0; i < m->n; i++)
        m->cells[i] = th_box(scr, x + i * 10, y, 7, 18, 1, th->faint);
    m->val = th_text(scr, th->small, th->text, "");
    lv_obj_set_pos(m->val, x + 164, y - 2);
}

static void meter_set(meter_t *m, float v)
{
    uint32_t c = v < 0.25f ? th->accent : m->color;
    int lit = (int)roundf(v * m->n);
    for (int i = 0; i < m->n; i++) recolor(m->cells[i], i < lit ? c : th->faint);
    lv_label_set_text_fmt(m->val, "%d", (int)(v * 100));
}

static void care_tick(lv_timer_t *t)
{
    (void)t;
    pip_info_t in;
    pip_get_info(&in);
    float v[5] = {in.food, in.energy, in.fun, in.love, in.walk};
    for (int i = 0; i < 5; i++) meter_set(&care.m[i], v[i]);
    char s[64];
    snprintf(s, sizeof s, "%s, шагов: %d", in.asleep ? "спит" : "не спит", in.steps);
    lv_label_set_text(care.state, th_label(s));
}

static void care_sound(lv_event_t *e)
{
    lv_obj_t *b = lv_event_get_target(e);
    voice_set_volume(voice_volume() > 0 ? 0 : 0.8f);
    lv_label_set_text(lv_obj_get_child(b, 0), voice_volume() > 0 ? LV_SYMBOL_AUDIO : LV_SYMBOL_CLOSE);
    if (voice_volume() > 0) voice_say(VOICE_HAPPY);
}

static void care_feed(lv_event_t *e) { (void)e; pip_action(PIP_ACT_FEED); shell_home(); }
static void care_play(lv_event_t *e) { (void)e; pip_action(PIP_ACT_PLAY); shell_home(); }

static void care_open(lv_obj_t *scr)
{
    static const char *const names[5] = {"Еда", "Энергия", "Веселье", "Внимание", "Прогулки"};
    lv_obj_t *title = th_text(scr, th->body, th->text, "Пип");
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 40);
    for (int i = 0; i < 5; i++) {
        int y = 96 + i * 40;
        lv_obj_t *l = th_text(scr, th->small, th->dim, names[i]);
        lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_LEFT, 0);
        lv_obj_set_pos(l, 62, y);
        meter_make(&care.m[i], scr, 196, y + 2, th->good);
    }
    care.state = th_text(scr, th->small, th->dim, "");
    lv_obj_align(care.state, LV_ALIGN_TOP_MID, 0, 302);
    lv_obj_t *row = lv_obj_create(scr);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, 8, 0);
    lv_obj_align(row, LV_ALIGN_TOP_MID, 0, 340);
    th_button(row, "Кормить", true, care_feed);
    th_button(row, "Играть", false, care_play);
    th_button(row, voice_volume() > 0 ? LV_SYMBOL_AUDIO : LV_SYMBOL_CLOSE, false, care_sound);
    care_tick(NULL);
    care.timer = lv_timer_create(care_tick, 500, NULL);
}

static void care_close(void)
{
    if (care.timer) lv_timer_delete(care.timer), care.timer = NULL;
}

const app_t apps[] = {
    {.id = "persona", .name = "Характер", .open = persona_open, .button = persona_button},
    {.id = "care", .name = "Пип", .open = care_open, .close = care_close},
};
const int app_count = (int)(sizeof apps / sizeof apps[0]);
