#include "imu.h"
#include <math.h>

#define HAND_POSE_S 4.0f   /* how fast the "usual" holding angle adapts */
#define TILT_GAIN 2.4f
#define SHAKE_G 0.5f       /* smoothed linear acceleration that counts as shaking */
#define SHAKE_S 0.35f
#define FACE_DOWN_Z -0.8f
#define FACE_DOWN_S 1.0f
#define STEP_G 0.12f
#define STEP_MIN_S 0.28f
#define UPSIDE_Y -0.6f     /* the top of the screen points down */
#define UPSIDE_S 1.0f
#define FALL_G 0.35f       /* in free fall |a| drops toward 0 */
#define FALL_S 0.12f

#define DEADZONE 0.015f

static float lp(float v, float to, float dt, float tau) { return v + (to - v) * (1.0f - expf(-dt / tau)); }
static float clamp1(float v) { return v < -1 ? -1 : v > 1 ? 1 : v; }
static float deadzone(float v, float dz) { return fabsf(v) <= dz ? 0.0f : v - (v > 0 ? dz : -dz); }

static int imu_feed_core(imu_t *m, float ax, float ay, float az, float gx, float gy, float gz, bool use_gyro, float dt)
{
    int ev = 0;
    float mag = sqrtf(ax * ax + ay * ay + az * az);
    if (!m->init) {
        m->fx = m->bx = ax, m->fy = m->by = ay, m->fz = az, m->mag_lp = m->mag_base = mag;
        m->init = true;
    }
    m->t += dt;

    /* Complementary 6-axis fusion (fast gyro rotation + slow accel gravity anchor, zero shake) */
    if (use_gyro) {
        if (fabsf(mag - 1.0f) < 0.05f && gx * gx + gy * gy + gz * gz < 0.015f) {
            m->gbx = lp(m->gbx, gx, dt, 3.0f);
            m->gby = lp(m->gby, gy, dt, 3.0f);
            m->gbz = lp(m->gbz, gz, dt, 3.0f);
        }
        float wx = gx - m->gbx, wy = gy - m->gby, wz = gz - m->gbz;
        float px = m->fx + (m->fy * wz - m->fz * wy) * dt;
        float py = m->fy + (m->fz * wx - m->fx * wz) * dt;
        float pz = m->fz + (m->fx * wy - m->fy * wx) * dt;
        float dyn = fabsf(mag - 1.0f);
        float tau_a = 0.14f + 0.6f * fminf(1.0f, dyn * 3.0f);
        m->fx = lp(px, ax, dt, tau_a);
        m->fy = lp(py, ay, dt, tau_a);
        m->fz = lp(pz, az, dt, tau_a);
        m->gx = wx, m->gy = wy, m->gz = wz;
        m->has_gyro = true;
    } else {
        m->fx = lp(m->fx, ax, dt, 0.045f);
        m->fy = lp(m->fy, ay, dt, 0.045f);
        m->fz = lp(m->fz, az, dt, 0.045f);
    }
    m->bx = lp(m->bx, m->fx, dt, HAND_POSE_S);
    m->by = lp(m->by, m->fy, dt, HAND_POSE_S);
    m->tilt_x = clamp1(-deadzone(m->fx - m->bx, DEADZONE) * TILT_GAIN);
    m->tilt_y = clamp1(deadzone(m->fy - m->by, DEADZONE) * TILT_GAIN); /* device y is up, screen y is down */

    m->energy = lp(m->energy, fabsf(mag - 1.0f), dt, 0.25f);
    if (m->energy > SHAKE_G) {
        if ((m->shake_t += dt) > SHAKE_S && !m->shaking) {
            m->shaking = true;
            ev |= IMU_SHAKE;
        }
    } else if (m->energy < SHAKE_G * 0.4f) {
        m->shake_t = 0;
        m->shaking = false;
    }

    if (az < FACE_DOWN_Z) {
        if (!m->face_down && (m->down_t += dt) > FACE_DOWN_S) {
            m->face_down = true;
            ev |= IMU_FACE_DOWN;
        }
    } else {
        m->down_t = 0;
        if (m->face_down && az > FACE_DOWN_Z + 0.3f) {
            m->face_down = false;
            ev |= IMU_FACE_UP;
        }
    }

    if (ay < UPSIDE_Y && !m->face_down) {
        if (!m->upside && (m->flip_t += dt) > UPSIDE_S) m->upside = true, ev |= IMU_UPSIDE;
    } else {
        m->flip_t = 0;
        if (m->upside && ay > UPSIDE_Y + 0.3f) m->upside = false, ev |= IMU_UPRIGHT;
    }

    if (mag < FALL_G && !m->shaking) { /* dropped: once per fall (a shake tosses it about too) */
        if (!m->falling && (m->fall_t += dt) > FALL_S) m->falling = true, ev |= IMU_FALL;
    } else if (mag > 0.7f) {
        m->fall_t = 0, m->falling = false;
    }

    /* ponytail: a step is any bump in |a| above the running mean; real pedometers also demand a regular rhythm */
    m->mag_lp = lp(m->mag_lp, mag, dt, 0.05f);
    m->mag_base = lp(m->mag_base, mag, dt, 1.0f);
    float bump = m->mag_lp - m->mag_base;
    if (!m->above && bump > STEP_G && m->t - m->last_step > STEP_MIN_S && !m->shaking) /* a keychain bounces hard on a walk: only a real shake stops the count */ {
        m->above = true;
        m->last_step = m->t;
        m->steps++;
        ev |= IMU_STEP;
    } else if (bump < STEP_G * 0.25f) {
        m->above = false;
    }
    return ev;
}

int imu_feed(imu_t *m, float ax, float ay, float az, float dt)
{
    return imu_feed_core(m, ax, ay, az, 0, 0, 0, false, dt);
}

int imu_feed_gyro(imu_t *m, float ax, float ay, float az, float gx, float gy, float gz, float dt)
{
    return imu_feed_core(m, ax, ay, az, gx, gy, gz, true, dt);
}
