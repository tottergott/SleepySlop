#include "shell.h"
#include "pip.h"
#include "theme.h"
#include "voice.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define SCR 466
#define MAX_APPS 4
#define ROW 76.0f
#define LENS_X 80
#define LENS_W 320
#define LENS_H 56
#define ROW_PX_MIN 20
#define ROW_PX_MAX 36
#define ROW_SIZES (ROW_PX_MAX - ROW_PX_MIN + 1)
#define SHRINK_MAX 512

static struct {
    lv_obj_t *pip_scr, *menu_scr, *app_scr;
    lv_obj_t *rows[MAX_APPS], *lens_rows[MAX_APPS], *lens, *marker;
    lv_obj_t *bat, *bat_fill;
    bool updating;
    int tick_row;
    int open;
    float pos, drag_from, anim_from, anim_to, vy;
    lv_point_t press, last;
    uint32_t press_tick, last_tick;
} sh = {.open = -1};

static lv_draw_buf_t *row_mask[MAX_APPS][ROW_SIZES];

static struct { int pct; bool charging; } bat = {-1, false};

static void bat_show(void)
{
    if (!sh.bat) return;
    lv_obj_set_flag(sh.bat, LV_OBJ_FLAG_HIDDEN, bat.pct < 0);
    if (bat.pct < 0) return;
    uint32_t c = bat.pct < 20 ? 0xFF453A : bat.pct < 50 ? 0xFF9F0A : 0x34C759;
    lv_obj_set_width(sh.bat_fill, 2 + 26 * bat.pct / 100);
    lv_obj_set_style_bg_color(sh.bat_fill, lv_color_hex(c), 0);
}

void shell_battery(int percent, bool charging)
{
    bool changed = percent != bat.pct;
    bat.pct = percent;
    bat.charging = charging;
    pip_battery(percent, charging);
    if (changed) bat_show();
}

int shell_battery_level(bool *charging)
{
    if (charging) *charging = bat.charging;
    return bat.pct;
}

const char *shell_battery_text(void)
{
    static char t[8];
    if (bat.pct < 0) return "--";
    lv_snprintf(t, sizeof t, "%d%%%s", bat.pct, bat.charging ? "+" : "");
    return t;
}

const char *shell_where(void)
{
    lv_obj_t *a = lv_screen_active();
    return a == sh.pip_scr ? "pip" : a == sh.menu_scr ? "menu" : sh.open >= 0 ? apps[sh.open].id : "?";
}

static void open_app(int i);

/* ---------- vertical rotary list ---------- */

static int list_middle(void)
{
    int m = (int)lroundf(sh.pos);
    return m < 0 ? 0 : m >= app_count ? app_count - 1 : m;
}

static float row_scale(float ad) { return (ad < 1 ? 36 - ad * 10 : ad < 2 ? 26 - (ad - 1) * 6 : 20) / 36.0f; }

static void shrink_weights(int n_out, float f, int n_in, int16_t idx[][3], uint8_t wt[][3])
{
    for (int o = 0; o < n_out; o++) {
        float a = o / f, b = (o + 1) / f;
        int t = 0;
        for (int s = (int)a; s < (int)ceilf(b) && s < n_in && t < 3; s++, t++) {
            float cover = fminf(b, s + 1) - fmaxf(a, s);
            idx[o][t] = (int16_t)s;
            wt[o][t] = (uint8_t)lroundf(cover * f * 255);
        }
        for (; t < 3; t++) idx[o][t] = 0, wt[o][t] = 0;
    }
}

static void shrink(const uint8_t *src, int sstride, int w, int h, uint8_t *dst, int dstride, int mw, int mh, float f)
{
    static int16_t xi[SHRINK_MAX][3], yi[SHRINK_MAX][3];
    static uint8_t xw[SHRINK_MAX][3], yw[SHRINK_MAX][3];
    if (mw > SHRINK_MAX || mh > SHRINK_MAX) return;
    shrink_weights(mw, f, w, xi, xw);
    shrink_weights(mh, f, h, yi, yw);
    for (int y = 0; y < mh; y++)
        for (int x = 0; x < mw; x++) {
            uint32_t v = 0;
            for (int j = 0; j < 3; j++) {
                const uint8_t *row = src + yi[y][j] * sstride;
                v += yw[y][j] * (uint32_t)(row[xi[x][0]] * xw[x][0] + row[xi[x][1]] * xw[x][1] + row[xi[x][2]] * xw[x][2]);
            }
            v = (v + 32512) / 65025;
            dst[y * dstride + x] = (uint8_t)(v > 255 ? 255 : v);
        }
}

/* Pre-render each menu row into A8 masks once at boot, then free the scratch canvas/buffer immediately. */
static void rows_build(void)
{
    const lv_font_t *font = th->title;
    int h = lv_font_get_line_height(font), big = 40;
    lv_draw_buf_t *base = lv_draw_buf_create(SCR, h, LV_COLOR_FORMAT_A8, 0);
    LV_ASSERT_MALLOC(base);
    lv_obj_t *pen = lv_canvas_create(sh.menu_scr);
    lv_obj_add_flag(pen, LV_OBJ_FLAG_HIDDEN);
    lv_canvas_set_draw_buf(pen, base);

    for (int i = 0; i < app_count && i < MAX_APPS; i++) {
        char text[48];
        lv_snprintf(text, sizeof text, "%02d  %s", i + 1, apps[i].name);
        const char *t = th_label(text);
        lv_point_t sz;
        lv_text_get_size(&sz, t, font, th->caps, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        int w = sz.x + 2 < SCR ? sz.x + 2 : SCR;
        lv_draw_buf_clear(base, NULL);
        lv_layer_t layer;
        lv_canvas_init_layer(pen, &layer);
        lv_draw_label_dsc_t dsc;
        lv_draw_label_dsc_init(&dsc);
        dsc.font = font;
        dsc.text = t;
        dsc.letter_space = th->caps;
        dsc.color = lv_color_white();
        lv_area_t a = {0, 0, w - 1, h - 1};
        lv_draw_label(&layer, &dsc, &a);
        lv_canvas_finish_layer(pen, &layer);
        for (int k = 0; k < ROW_SIZES; k++) {
            float f = (float)(ROW_PX_MIN + k) / big;
            int mw = (int)lroundf(w * f), mh = (int)lroundf(h * f);
            mw = mw < 1 ? 1 : mw;
            mh = mh < 1 ? 1 : mh;
            lv_draw_buf_t *m = row_mask[i][k] = lv_draw_buf_create(mw, mh, LV_COLOR_FORMAT_A8, 0);
            LV_ASSERT_MALLOC(m);
            shrink(base->data, base->header.stride, w, h, m->data, m->header.stride, mw, mh, f);
        }
    }

    lv_obj_delete(pen);
    lv_draw_buf_destroy(base);
}

static lv_draw_buf_t *row_at(int i, float ad)
{
    int k = (int)lroundf(row_scale(ad) * ROW_PX_MAX) - ROW_PX_MIN;
    return row_mask[i][k < 0 ? 0 : k >= ROW_SIZES ? ROW_SIZES - 1 : k];
}

static void list_layout(void)
{
    for (int i = 0; i < app_count && i < MAX_APPS; i++) {
        float d = i - sh.pos, ad = fabsf(d);
        lv_obj_t *r = sh.rows[i], *l = sh.lens_rows[i];
        bool far = ad > 2.3f;
        lv_obj_set_flag(r, LV_OBJ_FLAG_HIDDEN, far);
        lv_obj_set_flag(l, LV_OBJ_FLAG_HIDDEN, ad > 1.2f);
        if (far) continue;
        lv_draw_buf_t *m = row_at(i, ad);
        if (lv_image_get_src(r) != m) lv_image_set_src(r, m), lv_image_set_src(l, m);
        lv_color_t ink = lv_color_mix(lv_color_hex(th->faint), lv_color_hex(th->dim), (uint8_t)(255 * fminf(fmaxf(ad - 1, 0), 1)));
        lv_obj_set_style_image_recolor(r, ink, 0);
        lv_obj_set_style_opa(r, (lv_opa_t)(255 * fminf(1, ad)), 0);
        lv_obj_align(r, LV_ALIGN_LEFT_MID, LENS_X + 16, (int32_t)roundf(d * ROW));
        lv_obj_align(l, LV_ALIGN_LEFT_MID, 16, (int32_t)roundf(d * ROW));
    }
    int mid = list_middle();
    if (mid != sh.tick_row) {
        sh.tick_row = mid;
        if (lv_screen_active() == sh.menu_scr) voice_say(VOICE_TICK);
    }
}

static void snap_exec(void *var, int32_t v)
{
    (void)var;
    sh.pos = sh.anim_from + (sh.anim_to - sh.anim_from) * v / 1000.0f;
    list_layout();
}

static void snap_ms(float target, uint32_t ms)
{
    sh.anim_from = sh.pos;
    sh.anim_to = target;
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, &sh);
    lv_anim_set_exec_cb(&a, snap_exec);
    lv_anim_set_values(&a, 0, 1000);
    lv_anim_set_duration(&a, ms);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_start(&a);
}

static void snap_to(float target) { snap_ms(target, 260); }

static void menu_input(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(), &p);
    if (code == LV_EVENT_PRESSED) {
        sh.press = p;
        sh.press_tick = lv_tick_get();
        lv_anim_delete(&sh, snap_exec);
        sh.drag_from = sh.pos;
        sh.vy = 0;
    } else if (code == LV_EVENT_PRESSING) {
        int dx = p.x - sh.press.x, dy = p.y - sh.press.y;
        uint32_t el = lv_tick_elaps(sh.last_tick);
        if (el > 0) sh.vy = 0.6f * sh.vy + 0.4f * (p.y - sh.last.y) / el;
        if (abs(dy) > abs(dx)) {
            float pos = sh.drag_from - dy / ROW, lo = 0, hi = (float)(app_count - 1);
            if (pos < lo) pos = lo - (lo - pos) / (1 + (lo - pos) * 2);
            if (pos > hi) pos = hi + (pos - hi) / (1 + (pos - hi) * 2);
            sh.pos = pos;
            list_layout();
        }
    } else if (code == LV_EVENT_RELEASED) {
        int dx = p.x - sh.press.x, dy = p.y - sh.press.y;
        if ((dx > 90 && abs(dy) < dx) || (dy > 90 && abs(dx) < dy)) {
            snap_to((float)list_middle());
            shell_home();
            return;
        }
        if (abs(dx) < 12 && abs(dy) < 12) {
            int row = (int)roundf(sh.pos + (p.y - SCR / 2) / ROW);
            if (row == list_middle() && fabsf(sh.pos - row) < 0.1f) open_app(row);
            else if (row >= 0 && row < app_count) snap_to((float)row);
            return;
        }
        if (lv_tick_elaps(sh.last_tick) > 60) sh.vy = 0;
        float target = roundf(sh.pos - sh.vy * 330 / ROW);
        target = fmaxf(0, fminf((float)(app_count - 1), target));
        float rows = fabsf(target - sh.pos);
        snap_ms(target, (uint32_t)fminf(1200, 260 + 110 * rows));
    }
    sh.last = p;
    sh.last_tick = lv_tick_get();
}

static void show_menu(lv_screen_load_anim_t anim)
{
    list_layout();
    lv_screen_load_anim(sh.menu_scr, anim, 220, 0, false);
}

/* ---------- apps ---------- */

static void back_to_menu(void);

static void app_gesture(lv_event_t *e)
{
    (void)e;
    if (sh.open >= 0 && apps[sh.open].vertical) return;
    if (lv_indev_get_gesture_dir(lv_indev_active()) == LV_DIR_BOTTOM) back_to_menu();
}

static void close_app(void)
{
    if (sh.open < 0) return;
    if (apps[sh.open].close) apps[sh.open].close();
    sh.open = -1;
}

static void open_app(int i)
{
    lv_obj_t *old = sh.open >= 0 ? sh.app_scr : NULL;
    close_app();
    sh.open = i;
    sh.app_scr = lv_obj_create(NULL);
    th_screen(sh.app_scr);
    lv_obj_remove_flag(sh.app_scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_text_font(sh.app_scr, th->body, 0);
    lv_obj_set_style_text_color(sh.app_scr, lv_color_hex(th->text), 0);
    lv_obj_add_event_cb(sh.app_scr, app_gesture, LV_EVENT_GESTURE, NULL);
    apps[i].open(sh.app_scr);
    if (!apps[i].vertical) {
        lv_obj_t *pill = lv_obj_create(sh.app_scr);
        lv_obj_remove_style_all(pill);
        lv_obj_set_size(pill, 44, 5);
        lv_obj_set_style_radius(pill, 3, 0);
        lv_obj_set_style_bg_opa(pill, LV_OPA_50, 0);
        lv_obj_set_style_bg_color(pill, lv_color_hex(th->dim), 0);
        lv_obj_align(pill, LV_ALIGN_TOP_MID, 0, 14);
    }
    lv_screen_load_anim(sh.app_scr, LV_SCREEN_LOAD_ANIM_FADE_IN, 200, 0, old != NULL);
}

static void back_to_menu(void)
{
    if (sh.open < 0) return;
    close_app();
    list_layout();
    lv_screen_load_anim(sh.menu_scr, LV_SCREEN_LOAD_ANIM_MOVE_BOTTOM, 220, 0, true);
}

/* ---------- navigation ---------- */

bool shell_open(const char *id)
{
    for (int i = 0; i < app_count; i++)
        if (!strcmp(apps[i].id, id)) {
            sh.pos = (float)i;
            list_layout();
            open_app(i);
            return true;
        }
    return false;
}

void shell_updating(void)
{
    if (sh.updating) return;
    sh.updating = true;
    pip_wake();
    lv_obj_t *o = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, SCR, SCR);
    th_screen(o);
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
    th_text_at(o, th->title, th->text, th_label("Обновление"), -1, 176);
    th_text_at(o, th->small, th->accent, th_label("Не отключай кабель"), -1, 252);
}

void shell_home(void)
{
    if (lv_screen_active() == sh.pip_scr) return;
    bool app = sh.open >= 0;
    close_app();
    lv_screen_load_anim(sh.pip_scr, LV_SCREEN_LOAD_ANIM_MOVE_BOTTOM, 220, 0, app);
}

void shell_button(int id)
{
    bool dark = !pip_display_on();
    pip_seen();
    if (dark) return;
    lv_obj_t *now = lv_screen_active();
    if (now == sh.pip_scr) {
        if (id == PIP_BTN_PWR) show_menu(LV_SCREEN_LOAD_ANIM_FADE_IN);
        else pip_meet();
    } else if (now == sh.menu_scr) {
        if (id == PIP_BTN_PWR) open_app(list_middle());
        else shell_home();
    } else if (sh.open >= 0) {
        if (!(apps[sh.open].button && apps[sh.open].button(id))) back_to_menu();
    }
}

void shell_button_up(int id) { (void)id; }

static void open_menu_from_pip(void) { show_menu(LV_SCREEN_LOAD_ANIM_MOVE_TOP); }

void shell_time(int64_t unix_s, int tz_min) { pip_time(unix_s, tz_min); }

void shell_imu(float ax, float ay, float az, float dt)
{
    bool awake = sh.open >= 0 && apps[sh.open].awake;
    pip_hold_awake(awake || sh.updating);
    if (!pip_display_on() && lv_screen_active() != sh.pip_scr && !awake) shell_home();
    pip_imu(ax, ay, az, dt);
}

void shell_imu_gyro(float ax, float ay, float az, float gx, float gy, float gz, float dt)
{
    bool awake = sh.open >= 0 && apps[sh.open].awake;
    pip_hold_awake(awake || sh.updating);
    if (!pip_display_on() && lv_screen_active() != sh.pip_scr && !awake) shell_home();
    pip_imu_gyro(ax, ay, az, gx, gy, gz, dt);
}

void shell_create(void)
{
    sh.pip_scr = lv_screen_active();
    pip_create(sh.pip_scr);
    pip_on_menu(open_menu_from_pip);

    sh.menu_scr = lv_obj_create(NULL);
    lv_obj_remove_flag(sh.menu_scr, LV_OBJ_FLAG_SCROLLABLE);
    th_screen(sh.menu_scr);

    for (int i = 0; i < app_count && i < MAX_APPS; i++) {
        sh.rows[i] = lv_image_create(sh.menu_scr);
        lv_obj_set_style_image_recolor_opa(sh.rows[i], LV_OPA_COVER, 0);
    }

    sh.lens = lv_obj_create(sh.menu_scr);
    lv_obj_remove_style_all(sh.lens);
    lv_obj_set_size(sh.lens, LENS_W, LENS_H);
    lv_obj_set_pos(sh.lens, LENS_X, (SCR - LENS_H) / 2);
    lv_obj_remove_flag(sh.lens, LV_OBJ_FLAG_CLICKABLE);
    for (int i = 0; i < app_count && i < MAX_APPS; i++) {
        sh.lens_rows[i] = lv_image_create(sh.lens);
        lv_obj_set_style_image_recolor_opa(sh.lens_rows[i], LV_OPA_COVER, 0);
        lv_obj_set_style_image_recolor(sh.lens_rows[i], lv_color_hex(th->text), 0);
    }

    sh.marker = lv_obj_create(sh.menu_scr);
    lv_obj_remove_style_all(sh.marker);
    lv_obj_set_size(sh.marker, 14, 14);
    lv_obj_set_style_radius(sh.marker, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(sh.marker, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(sh.marker, lv_color_hex(th->accent), 0);
    lv_obj_align(sh.marker, LV_ALIGN_LEFT_MID, 62, 0);

    sh.bat = lv_obj_create(sh.menu_scr);
    lv_obj_remove_style_all(sh.bat);
    lv_obj_set_size(sh.bat, 38, 16);
    lv_obj_remove_flag(sh.bat, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_align(sh.bat, LV_ALIGN_TOP_MID, 0, 14);
    lv_obj_t *body = lv_obj_create(sh.bat);
    lv_obj_remove_style_all(body);
    lv_obj_set_size(body, 34, 16);
    lv_obj_set_style_radius(body, 4, 0);
    lv_obj_set_style_border_width(body, 2, 0);
    lv_obj_set_style_border_color(body, lv_color_hex(0x8E8E93), 0);
    lv_obj_set_style_pad_all(body, 2, 0);
    sh.bat_fill = lv_obj_create(body);
    lv_obj_remove_style_all(sh.bat_fill);
    lv_obj_set_size(sh.bat_fill, 2, 8);
    lv_obj_set_style_radius(sh.bat_fill, 2, 0);
    lv_obj_set_style_bg_opa(sh.bat_fill, LV_OPA_COVER, 0);
    th_box(sh.bat, 35, 5, 3, 6, 1, 0x8E8E93);
    bat_show();

    rows_build();
    lv_obj_add_flag(sh.menu_scr, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(sh.menu_scr, menu_input, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(sh.menu_scr, menu_input, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(sh.menu_scr, menu_input, LV_EVENT_RELEASED, NULL);
    list_layout();
}
