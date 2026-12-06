/* Navigation: Pip's face <-> app list <-> apps. Hosts call these instead of the pip_* ones. */
#pragma once
#include "lvgl.h"
#include <stdbool.h>
#include <stdint.h>

void shell_create(void);
void shell_time(int64_t unix_s, int tz_min);            /* wall clock for Pip */
void shell_imu(float ax, float ay, float az, float dt); /* accelerometer in g, device axes */
void shell_imu_gyro(float ax, float ay, float az, float gx, float gy, float gz, float dt); /* accel (g) + gyro (rad/s) */
void shell_button(int id);                              /* top PIP_BTN_PWR = menu / open, bottom PIP_BTN_BOOT = back / meet */
void shell_button_up(int id);
const char *shell_where(void);                          /* "pip", "menu" or the open app's id */
bool shell_open(const char *id);                        /* jump straight into an app */

/* ---------- for the apps ---------- */
typedef struct {
    const char *id, *name;
    void (*open)(lv_obj_t *scr);
    void (*close)(void);         /* may be NULL */
    bool (*button)(int id);      /* may be NULL; true = the app used the side button */
    bool vertical;               /* the app uses vertical drags itself: no swipe-down back */
    bool awake;                  /* no falling asleep while open */
} app_t;

extern const app_t apps[];
extern const int app_count;
void shell_home(void);                 /* back to Pip */
void shell_updating(void);             /* "Обновление" over everything, held lit: the panel is about to flash */
void shell_battery(int percent, bool charging); /* from the power chip; -1 = unknown */
int shell_battery_level(bool *charging);        /* -1 = unknown */
const char *shell_battery_text(void);           /* "82%", "82%+" while charging, "--" */
