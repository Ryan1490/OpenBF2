#pragma once
// [CHOSEN, not recovered] https://github.com/Ryan1490/OpenBF2/issues/10
#include "../Math/Mat4.h"
#include <cmath>
#include <cstdint>

namespace dice { namespace hfe { namespace geom { namespace visual {
enum Change { None, Stance, Gait };

inline float dot(const float* a, const float* b)
{
    return a[0]*b[0] + a[1]*b[1] + a[2]*b[2];
}
inline bool unit(float* v)
{
    const float n = dot(v, v);
    if (!(n > 0.0001f)) return false;
    const float s = 1.0f / std::sqrt(n);
    for (int i = 0; i < 3; ++i) v[i] *= s;
    return true;
}

// Project the mixed axes back onto a rigid frame. Leave singular, reflected
// or opposing frames untouched instead of shrinking or flipping the mesh.
inline void orient(Mat4& dst, const Mat4& from, float weight)
{
    float x[3], y[3];
    for (int k = 0; k < 3; ++k)
    {
        x[k] = dst.m[k] + (from.m[k] - dst.m[k]) * weight;
        y[k] = dst.m[4+k] + (from.m[4+k] - dst.m[4+k]) * weight;
    }
    if (!unit(x)) return;
    const float projection = dot(x, y);
    for (int k = 0; k < 3; ++k) y[k] -= projection * x[k];
    if (!unit(y)) return;
    const float z[3] = {x[1]*y[2]-x[2]*y[1], x[2]*y[0]-x[0]*y[2], x[0]*y[1]-x[1]*y[0]};
    if (dot(z, dst.m+8) <= 0 || dot(z, from.m+8) <= 0) return;
    for (int k = 0; k < 3; ++k)
    {
        dst.m[k] = x[k]; dst.m[4+k] = y[k]; dst.m[8+k] = z[k];
    }
}

// [CHOSEN, not recovered] #11. Best horizontal rotation across all three
// axes. No dependency on a particular rig's forward axis or yaw wrapping.
struct Turn
{
    float c = 0, s = 0;
    bool measure(const Mat4& oldRoot, const Mat4& root)
    {
        for (int i = 0; i < 12; i += 4) {
            c += oldRoot.m[i]*root.m[i] + oldRoot.m[i+2]*root.m[i+2];
            s += oldRoot.m[i]*root.m[i+2] - oldRoot.m[i+2]*root.m[i];
        }
        const float n = c*c+s*s;
        if (!(n > 1e-6f) || !std::isfinite(n)) return false;
        const float inv = 1.f/std::sqrt(n);
        c *= inv; s *= inv;
        return true;
    }
    void rotate(float* v) const
    {
        const float x = v[0];
        v[0] = c*x - s*v[2];
        v[2] = s*x + c*v[2];
    }
};

// AIX 3P only: pelvis, both legs and two lower spine joints. Keep the
// upper torso, aim, arms, head, weapon and every simulation matrix native.
struct History
{
    Mat4 shown[13], start[13];
    Mat4 lastRoot;
    float previous[3], stride[3], height;
    double stamp, end, duration;
    unsigned frame;
    bool ready;
    Change active;

    Change step(const Mat4* src, unsigned current, double now,
                Change request = None, int milliseconds = -1)
    {
        if (ready && frame == current) return active;
        const float* root = src[0].m+12;
        const float* left = src[4].m+12;
        const float* right = src[9].m+12;
        const float h = src[47].m[13] - 0.5f*(left[1]+right[1]);
        const double dt = now - stamp;
        float shift[3], travel = 0, change = 0;
        for (int k = 0; k < 3; ++k)
        {
            shift[k] = root[k] - previous[k];
            travel += shift[k]*shift[k];
            previous[k] = root[k];
            const float span = left[k] - right[k];
            change += (span-stride[k])*(span-stride[k]);
            stride[k] = span;
        }
        const bool continuous = ready && current-frame == 1 && dt >= 0 && dt < 0.125 &&
                                travel < 1.44f && std::isfinite(h) && std::isfinite(change);
        const float dh = std::fabs(height-h);
        height = h; stamp = now; frame = current; ready = true;
        if (!continuous || now >= end) active = None;
        // Detect discontinuities in body height and foot separation rather
        // than absolute speed: translating the whole soldier is not a switch.
        Change trigger = None;
        if (milliseconds >= 0) {
            if (continuous && milliseconds && (active != Stance || request == Stance))
                trigger = request;
        }
        else if (continuous && dh > 0.095f + 2.0f*dt) trigger = Stance;
        else if (continuous && active == None)
        {
            const float threshold = 0.12f + 5.0f * float(dt);
            if (change > threshold*threshold) trigger = Gait;
        }
        // Transport the outgoing pose into this frame's heading, including
        // interruptions. During a fade start holds offsets, not positions.
        if (milliseconds >= 0 && (trigger != None || active != None)) {
            Turn turn;
            if (!turn.measure(lastRoot, src[0])) active = trigger = None;
            else for (int i = 0; i < 13; ++i) {
                Mat4& m = trigger != None ? shown[i] : start[i];
                for (int axis = 0; axis < 12; axis += 4) turn.rotate(m.m+axis);
                float* p = m.m+12;
                if (trigger != None) {
                    p[0] -= lastRoot.m[12]; p[2] -= lastRoot.m[14];
                    turn.rotate(p);
                    p[0] += lastRoot.m[12]; p[2] += lastRoot.m[14];
                } else turn.rotate(p);
            }
        }
        lastRoot = src[0];
        if (trigger != None)
        {
            active = trigger;
            duration = milliseconds > 0 ? milliseconds * .001 : (active == Stance ? 0.095 : 0.065);
            end = now + duration;
            for (int i = 0; i < 13; ++i)
            {
                start[i] = shown[i];
                // Retain a bounded residual, not a frozen world position.
                for (int k = 0; k < 3; ++k)
                {
                    float difference = shown[i].m[12+k] - src[i].m[12+k];
                    if (k != 1) difference += shift[k];
                    start[i].m[12+k] = difference < -0.10f ? -0.10f :
                                         difference > 0.10f ? 0.10f : difference;
                }
            }
        }
        const float remaining = active == None ? 0 : float((end-now)/duration);
        const float weight = remaining*remaining*(3-2*remaining);
        for (int i = 0; i < 13; ++i)
        {
            shown[i] = src[i];
            if (!active || (active == Gait && (i == 0 || i > 10))) continue;
            const float w = weight * (i == 12 ? 0.25f : i == 11 ? 0.5f : 0.8f);
            orient(shown[i], start[i], w);
            for (int k = 0; k < 3; ++k) shown[i].m[12+k] += start[i].m[12+k]*w;
        }
        return active;
    }
};

}}}}
