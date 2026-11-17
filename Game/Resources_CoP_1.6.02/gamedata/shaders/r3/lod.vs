#include "common.h"

struct vv
{
    float3 pos0 : POSITION0;
    float3 pos1 : POSITION1;
    float3 n0 : NORMAL0;
    float3 n1 : NORMAL1;
    float4 sun_af : COLOR0; // x=sun_0, y=sun_1, z=alpha, w=factor
    float2 tc0 : TEXCOORD0;
    float2 tc1 : TEXCOORD1;
    float4 rgbh0 : TEXCOORD2; // rgb.h
    float4 rgbh1 : TEXCOORD3; // rgb.h
};

struct vf
{
    float3 position : TEXCOORD0;
    float2 tc0 : TEXCOORD1; // base0
    float2 tc1 : TEXCOORD2; // base1
    float4 hpos_curr : TEXCOORD3;
    float4 hpos_old : TEXCOORD4;
    float4 af : COLOR1; // alpha&factor
    float3 b0_i : TEXCOORD5; // facet 0 bake basis in view space: right
    float3 b0_j : TEXCOORD6; // up
    float3 b0_k : TEXCOORD7; // forward (into the object)
    float3 b1_i : TEXCOORD8; // facet 1 bake basis
    float3 b1_j : TEXCOORD9;
    float3 b1_k : TEXCOORD10;
    float4 hpos : SV_Position;
};

#define L_SCALE (2.0h * 1.55h)

// The SDK bakes the _nm normals of a facet in the space of its bake camera (ImageManagerLOD.cpp, CreateLODTexture: Mi.transform_dir):
// x right, y up, z along the view ray into the object. The facet normal (FLOD::Load) is that ray direction, so the basis is k = n, j = world up
// made perpendicular to k, i = j x k. Returned in view space.
void facet_basis(float3 n, out float3 i, out float3 j, out float3 k)
{
    k = normalize(n);
    j = normalize(float3(0, 1, 0) - k * k.y);
    i = cross(j, k);

    i = mul((float3x3)m_V, i);
    j = mul((float3x3)m_V, j);
    k = mul((float3x3)m_V, k);
}

vf main(vv I)
{
    vf o;

    I.sun_af.xyz = I.sun_af.zyx;
    I.rgbh0.xyz = I.rgbh0.zyx;
    I.rgbh1.xyz = I.rgbh1.zyx;

    // lerp pos
    float factor = I.sun_af.w;
    float4 pos = float4(lerp(I.pos0, I.pos1, factor), 1);

    float h = lerp(I.rgbh0.w, I.rgbh1.w, factor) * L_SCALE;

    o.hpos = mul(m_VP, pos); // xform, input in world coords
    o.hpos_curr = o.hpos;
    o.hpos_old = mul(m_VP_old, pos);
    o.position = mul(m_V, pos);
    o.hpos.xy = get_taa_jitter(o.hpos);

    // replicate TCs
    o.tc0 = I.tc0;
    o.tc1 = I.tc1;

    // calc normal & lighting
    o.af = float4(h, h, I.sun_af.z, factor);

    facet_basis(I.n0, o.b0_i, o.b0_j, o.b0_k);
    facet_basis(I.n1, o.b1_i, o.b1_j, o.b1_k);
    return o;
}
