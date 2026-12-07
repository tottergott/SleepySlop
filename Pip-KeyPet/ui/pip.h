/* Pip: the character screen. Portable LVGL code, shared by the simulator and the firmware. */
#pragma once
#include "lvgl.h"
#include <stdbool.h>

#include "moods.h"

enum { PIP_BTN_PWR, PIP_BTN_BOOT };
enum { PIP_ACT_FEED, PIP_ACT_PLAY };

typedef struct {
    const char *mood;     /* what the face shows now */
    const char *reaction; /* "" when none */
    int steps;
    float tilt_x, tilt_y, shake;
    bool face_down;
    float frame_ms; /* face update + render, smoothed */
    /* the pet */
    float food, energy, fun, love, walk, day_mood;
    bool asleep, auto_mood;
    int hour;
} pip_info_t;

void pip_create(lv_obj_t *parent);
void pip_set_mood(int mood);                      /* pin a mood by hand (turns the automatic one off) */
void pip_auto(bool on);                           /* mood follows the pet's needs and day */
void pip_time(int64_t unix_s, int tz_min);        /* wall clock, call often; the pet catches up any gap */
void pip_action(int act);                         /* PIP_ACT_*: feed, play */
/* The pet state to persist, and restoring it (false if it is from another version). */
const void *pip_pet_state(size_t *size);
bool pip_pet_restore(const void *data, size_t size);
/* Things he reacts to, each can be switched off (the debug page, filming) */
enum { PIP_F_SHAKE, PIP_F_BLOW, PIP_F_FACEDOWN, PIP_F_VOICE, PIP_F_BATTERY, PIP_F_TIME, PIP_F_NOISE, PIP_F_COUNT };
void pip_feature(int f, bool on);
bool pip_feature_on(int f);
void *pip_pet(void); /* the live pet_t (pet.h), for the debug page */
void pip_dev(bool on);                    /* developer mode: a wireframe of the eyes and a HUD over the face (for filming) */
bool pip_dev_on(void);
void pip_dev_note(const char *line);      /* the host's line for the HUD: memory, the panel */
void pip_power(int seconds);             /* fall asleep (screen off, no drawing) after this long left alone; 0 = never */
int pip_power_after(void);
void pip_hold_awake(bool on);              /* an app that is there to be looked at keeps him awake */
int pip_display_level(void);               /* the panel: 0 off, 25 dimmed (about to sleep), 100 */
void pip_eco(bool on);                     /* energy saving: fewer frames, the eyes ignore the tilt, no listening for breath or bangs */
bool pip_eco_on(void);
bool pip_mic_wanted(void);                 /* Pip listens: the host may switch the microphone off when he does not */
void pip_wake(void);                       /* something to look at: wake up */
void pip_wake_up(void);                   /* power-on: eyes open out of black, sleepy, a shake, playful */
void pip_battery(int pct, bool charging); /* plugged in he eats and cheers up; under 10% he is tired */
void pip_pet_rebase(int64_t now); /* the clock jumped (a made-up time replaced by the real one): do not age him for it */
void pip_imu(float ax, float ay, float az, float dt); /* accelerometer in g, device axes, see imu.h */
void pip_imu_gyro(float ax, float ay, float az, float gx, float gy, float gz, float dt); /* 6-axis fusion */
void pip_button(int id);                          /* short press of a side button */
void pip_meet(void);                              /* hand him to someone: he decides if he likes them */
bool pip_display_on(void);                        /* false: lying face down, the screen may go dark (nothing is drawn) */
void pip_seen(void);                              /* someone touched him or pressed a button: after hours alone he greets or sulks */
void pip_get_info(pip_info_t *out);
const char *pip_mood_name(int mood);
void pip_react(int mood, float secs, const char *name); /* show a mood for a while */
void pip_on_menu(void (*cb)(void));                    /* an upward flick on the face: open the menu */
/* Starboy custom eye colors (0xRRGGBB), heterochromia, pupil shapes and persistent persona */
#define PIP_DEFAULT_SCLERA  0x8B3DFFU
#define PIP_DEFAULT_IRIS    0xFFE135U
#define PIP_DEFAULT_SCLERA2 0x8B3DFFU
#define PIP_DEFAULT_IRIS2   0x00F0FFU

enum {
    PIP_PUPIL_NORMAL = 0,
    PIP_PUPIL_CAT,
    PIP_PUPIL_SMALL,
    PIP_PUPIL_BIG,
    PIP_PUPIL_STAR,
    PIP_PUPIL_COUNT
};

enum {
    PIP_IDLE_NONE = 0,
    PIP_IDLE_CURIOUS = 1,
    PIP_IDLE_SCAN,
    PIP_IDLE_HOP,
    PIP_IDLE_STRETCH,
    PIP_IDLE_SIDE_EYE,
    PIP_IDLE_SHIMMY,
    PIP_IDLE_COUNT
};

enum {
    PIP_PERSONA_ANGRY = 0,
    PIP_PERSONA_AUTO,
    PIP_PERSONA_HAPPY,
    PIP_PERSONA_CHILL,
    PIP_PERSONA_SUSPICIOUS,
    PIP_PERSONA_CURIOUS,
    PIP_PERSONA_LOVE,
    PIP_PERSONA_RAGE,
    PIP_PERSONA_COUNT
};

void pip_set_colors(uint32_t sclera_rgb, uint32_t iris_rgb);
uint32_t pip_sclera_color(void);
uint32_t pip_iris_color(void);
void pip_on_color_change(void (*cb)(uint32_t sclera_rgb, uint32_t iris_rgb));

void pip_set_colors2(uint32_t sclera2_rgb, uint32_t iris2_rgb);
uint32_t pip_sclera2_color(void);
uint32_t pip_iris2_color(void);
void pip_set_hetero(bool on);
bool pip_hetero_on(void);
void pip_on_hetero_change(void (*cb)(bool on, uint32_t sclera2_rgb, uint32_t iris2_rgb));

int pip_pupil_count(void);
int pip_pupil_index(void);
const char *pip_pupil_id(int idx);
const char *pip_pupil_name(int idx);
uint32_t pip_pupil_accent(int idx);
int pip_find_pupil(const char *id); /* -1 if unknown */
void pip_set_pupil(int idx);
void pip_on_pupil_change(void (*cb)(int idx));

int pip_persona_count(void);
int pip_persona_index(void);
const char *pip_persona_id(int idx);
const char *pip_persona_name(int idx);
uint32_t pip_persona_accent(int idx);
int pip_find_persona(const char *id); /* -1 if unknown */
void pip_set_persona(int idx);
void pip_on_persona_change(void (*cb)(int idx));
int pip_find_mood(const char *name); /* -1 if unknown */
void pip_idle_play(int kind);          /* trigger idle skit 1..6 (0 = random) */
void pip_wink(void);                   /* quick wink of the right eye */
/* the slowest frame of the last secs seconds (ms, 0: none drawn), and what he showed then (mood, reaction or "") */
float pip_frame_worst(int secs, const char **mood, const char **reaction);
/* Debug keys: '1'..'9','0','-','=' moods, ' ' next mood, 'b' blink, 'm' meet */
void pip_key(char k);
