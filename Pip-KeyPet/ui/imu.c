#include "imu.h"
#include <math.h>

#define HAND_POSE_S 6.0f   /* how fast the "usual" holding angle adapts */
#define TILT_GAIN 2.8f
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

#define DEADZONE 0.012f

static float lp(float v, float to, float dt, float tau) { return v + (to - v) * (1.0f - expf(-dt / tau)); }
static float clampf_r(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float clamp1(float v) { return clampf_r(v, -1.0f, 1.0f); }
static float wrap_pi(float a)
{
    const float two_pi = 6.28318530718f;
    a = fmodf(a + 3.14159265359f, two_pi);
    if (a < 0.0f) a += two_pi;
    return a - 3.14159265359f;
}
static float lp_ang(float cur, float to, float dt, float tau) { return wrap_pi(cur + wrap_pi(to - cur) * (1.0f - expf(-dt / tau))); }

static void norm3(float *x, float *y, float *z)
{
    float n2 = (*x) * (*x) + (*y) * (*y) + (*z) * (*z);
    if (n2 > 1e-6f) {
        float inv = 1.0f / sqrtf(n2);
        *x *= inv, *y *= inv, *z *= inv;
    } else {
        *x = 0.0f, *y = 1.0f, *z = 0.0f;
    }
}

static int imu_feed_core(imu_t *m, float ax, float ay, float az, float gx, float gy, float gz, bool use_gyro, float dt)
{
    int ev = 0;
    float mag = sqrtf(ax * ax + ay * ay + az * az);
    float ux = ax, uy = ay, uz = az;
    norm3(&ux, &uy, &uz);
    if (!m->init) {
        if (mag > 0.1f) m->fx = ux, m->fy = uy, m->fz = uz;
        else m->fx = 0.0f, m->fy = 1.0f, m->fz = 0.0f;
        m->bx = m->fx, m->by = m->fy, m->mag_lp = m->mag_base = mag;
        m->tilt_roll = (mag > 0.1f && hypotf(m->fx, m->fy) > 0.35f) ? atan2f(m->fx, m->fy) : 0.0f;
        m->init = true;
    }
    m->t += dt;

    /* Complementary 6-axis unit-gravity fusion + gyro angular lead + 360-deg horizon roll */
    float lead_x = 0.0f, lead_y = 0.0f, yaw_lead = 0.0f, dfx = 0.0f;
    if (use_gyro) {
        if (fabsf(mag - 1.0f) < 0.06f && gx * gx + gy * gy + gz * gz < 0.025f) {
            m->cal_t += dt;
            float tau_bias = m->cal_t < 0.6f ? 0.35f : 4.0f;
            m->gbx = lp(m->gbx, gx, dt, tau_bias);
            m->gby = lp(m->gby, gy, dt, tau_bias);
            m->gbz = lp(m->gbz, gz, dt, tau_bias);
        }
        float wx = gx - m->gbx, wy = gy - m->gby, wz = gz - m->gbz;
        dfx = m->fy * wz - m->fz * wy;
        float dfy = m->fz * wx - m->fx * wz;
        float dfz = m->fx * wy - m->fy * wx;
        float px = m->fx + dfx * dt, py = m->fy + dfy * dt, pz = m->fz + dfz * dt;
        norm3(&px, &py, &pz);
        if (mag > 0.75f && mag < 1.25f) {
            float dyn = fabsf(mag - 1.0f);
            float tau_a = 0.18f + 0.8f * fminf(1.0f, dyn * 4.0f);
            px = lp(px, ux, dt, tau_a);
            py = lp(py, uy, dt, tau_a);
            pz = lp(pz, uz, dt, tau_a);
            norm3(&px, &py, &pz);
        }
        m->fx = px, m->fy = py, m->fz = pz;
        m->gx = wx, m->gy = wy, m->gz = wz;
        m->has_gyro = true;
        lead_x = clampf_r(-dfx * 0.045f, -0.25f, 0.25f);
        lead_y = clampf_r(dfy * 0.045f, -0.25f, 0.25f);
        float g_xy = hypotf(m->fx, m->fy);
        /* Vertical left/right yaw looking: gyro spin around gravity axis in any 360-deg orientation */
        float w_vert = wx * m->fx + wy * m->fy + wz * m->fz;
        float vert_w = clampf_r((g_xy - 0.25f) / 0.45f, 0.0f, 1.0f);
        float wz_eff = (fabsf(w_vert) <= 0.035f ? 0.0f : w_vert - (w_vert > 0 ? 0.035f : -0.035f)) * vert_w;
        m->yaw_off = m->yaw_off * expf(-dt / 3.0f) + wz_eff * dt * 1.65f;
        m->yaw_off = clampf_r(m->yaw_off, -1.1f, 1.1f);
        if (vert_w < 0.05f) m->yaw_off *= expf(-dt / 0.4f);
        yaw_lead = clampf_r(wz_eff * 0.10f, -0.35f, 0.35f);
    } else {
        m->yaw_off = 0.0f;
        if (mag > 0.1f) {
            m->fx = lp(m->fx, ux, dt, 0.045f);
            m->fy = lp(m->fy, uy, dt, 0.045f);
            m->fz = lp(m->fz, uz, dt, 0.045f);
            norm3(&m->fx, &m->fy, &m->fz);
        }
    }
    float g_xy = hypotf(m->fx, m->fy);
    float xy_w = clampf_r((g_xy - 0.18f) / 0.28f, 0.0f, 1.0f);
    /* Lying flat horizontally for 2 s smoothly straightens the eyes back to default upright */
    if (m->fz > 0.85f && g_xy < 0.35f) m->flat_t += dt;
    else if (m->fz < 0.82f || g_xy > 0.38f) m->flat_t = 0.0f;

    if (m->flat_t >= 2.0f) {
        m->tilt_roll = lp_ang(m->tilt_roll, 0.0f, dt, 0.25f);
    } else if (xy_w > 0.01f) {
        m->tilt_roll = lp_ang(m->tilt_roll, atan2f(m->fx, m->fy), dt, (use_gyro ? 0.055f : 0.085f) / xy_w);
    }
    float pose_d = hypotf(m->fx - m->bx, m->fy - m->by);
    float pose_tau = pose_d > 0.65f ? 0.55f : 3.5f;
    m->bx = lp(m->bx, m->fx, dt, pose_tau);
    m->by = lp(m->by, m->fy, dt, pose_tau);
    float dfx_dz = fabsf(m->fx - m->bx) <= DEADZONE ? 0.0f : (m->fx - m->bx) - ((m->fx - m->bx) > 0 ? DEADZONE : -DEADZONE);
    float dfy_dz = fabsf(m->fy - m->by) <= DEADZONE ? 0.0f : (m->fy - m->by) - ((m->fy - m->by) > 0 ? DEADZONE : -DEADZONE);
    float dx_scr = -dfx_dz * TILT_GAIN + lead_x;
    float dy_scr = dfy_dz * TILT_GAIN + lead_y;
    float cr = cosf(m->tilt_roll), sr = sinf(m->tilt_roll);
    m->tilt_x = clamp1(dx_scr * cr + dy_scr * sr + m->yaw_off + yaw_lead);
    m->tilt_y = clamp1(-dx_scr * sr + dy_scr * cr); /* device y is up, rotated into horizon-leveled eye frame */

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
