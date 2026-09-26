#ifndef WMARK_H
#define WMARK_H
#include "common.h"

#define NORMAL_SHIFT 0.007f
#define MIN_SHIFT 0.003f
#define SHIFT_PER_METER 0.008f
#define RANGE 100.f

// Pulls a level decal vertex toward the camera along its own view ray, so it stays in front of the surface it lies on
// at any camera pitch and does not slide on screen. The old pull along (eye_direction + ray) pushed decals into the
// ground when the camera looked up. The pull grows with distance (same magnitude as before, now capped at RANGE).
float4 wmark_shift(float3 pos, float3 norm)
{
    float3 P = pos;
    float3 V = P - eye_position;
    float d = length(V);
    float s = MIN_SHIFT + SHIFT_PER_METER * min(d, RANGE);
    P += norm * NORMAL_SHIFT;
    P -= V / max(d, 1e-4f) * s;
    return float4(P, 1.f);
}
#endif