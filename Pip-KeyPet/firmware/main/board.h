/* What the board glue in main.c shares with debug.c. */
#pragma once
#include <stdbool.h>

void ui_lock(void);   /* LVGL is not thread-safe: every touch of the UI from another task goes inside */
void ui_unlock(void);
extern int tz_min;    /* local time zone, minutes east of UTC */

void batlog_dump(void (*out)(const char *)); /* the battery log as "@B seq uptime_s mV % flags lit%" rows, then "@B end" */
void batlog_clear(void);

void debug_start(void);
void settings_save(void);       /* power, features, brightness, eco into NVS */
void settings_bright(int pct);  /* the panel's full brightness, 10..100 */
int settings_brightness(void);

typedef struct {
    float fps, face_ms, band0_ms, band1_ms, render_ms, refr_ms, te_ms, mb_s;
    unsigned free_ram, free_psram;
} perf_stats_t;
void board_perf(perf_stats_t *out);
