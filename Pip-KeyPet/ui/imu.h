/* Motion detection from the accelerometer: tilt, shake, face-down, steps. Pure C, no platform code. */
#pragma once
#include <stdbool.h>

enum { IMU_SHAKE = 1, IMU_FACE_DOWN = 2, IMU_FACE_UP = 4, IMU_STEP = 8, IMU_UPSIDE = 16, IMU_UPRIGHT = 32, IMU_FALL = 64 };

typedef struct {
    float tilt_x, tilt_y; /* where "downhill" moved on the screen vs. the usual hand pose, -1..1, x right, y down */
    float tilt_roll;      /* 360-deg horizon-stabilized head roll from 6-axis tilt/gyro, [-pi, pi] rad */
    float energy;         /* smoothed linear acceleration, g */
    bool shaking, face_down, upside;
    int steps;
    /* internal */
    bool init, above, falling, has_gyro;
    float fx, fy, fz, bx, by, gbx, gby, gbz, gx, gy, gz, cal_t, yaw_off, flat_t;
    float shake_t, down_t, flip_t, fall_t, mag_lp, mag_base, t, last_step;
} imu_t;

/* a: acceleration in g, device axes: x right, y toward the top of the screen, z out of the screen.
   Returns IMU_* event bits. */
int imu_feed(imu_t *m, float ax, float ay, float az, float dt);

/* 6-axis fusion: accel in g + gyro in rad/s (same device axes). */
int imu_feed_gyro(imu_t *m, float ax, float ay, float az, float gx, float gy, float gz, float dt);
