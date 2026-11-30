#ifndef SOFT_PARTICLES_H
#define SOFT_PARTICLES_H

// Soft particles: the fade of a particle pixel near the geometry behind it (particle.ps, particles_laser.ps; needs common.h). In the world
// against the scene's position buffer; in a 3D model tile of the UI (r4_ui_models.cpp) against the tile's ground plane (the position
// buffer is the scene's there, not the tile's).

// tile of the UI (else zero)
uniform float4 ui3d_mode; // x: 1 in a tile, y: 1 orthographic
uniform float4 ui3d_proj; // view x / y per NDC unit, near z, far - near (orthographic)
uniform float4 ui3d_ground; // ground plane in view space (normal, d); zero normal: none

//	Must be less than view near
#define SOFT_PARTICLES_DEPTH_EPSILON 0.1h

// tctexgen: the particle vertex shader's (xy / w: screen tc, z: clip z, w: clip w); hpos: SV_Position
float soft_particles_fade(float4 tctexgen, float4 hpos)
{
    float2 tcProj = tctexgen.xy / tctexgen.w;
    float spaceDepth = 100000.f;

    [branch] if (ui3d_mode.x > 0.5f)
    {
        // the particle pixel in view space and the plane of its sprite (derivatives: outside the branch below, the condition is uniform)
        float2 xy = float2(tcProj.x * 2.f - 1.f, 1.f - tcProj.y * 2.f) * ui3d_proj.xy;
        bool ortho = ui3d_mode.y > 0.5f;
        float particle_z = ortho ? ui3d_proj.z + hpos.z * ui3d_proj.w : tctexgen.w; // perspective: clip w is the view z
        float3 P = ortho ? float3(xy, particle_z) : float3(xy * particle_z, particle_z);
        float3 sprite_n = cross(ddx(P), ddy(P));

        // only sprites lying parallel to the ground (flat decals of zone effects: studen, spray rings): in the world they lie on the terrain
        // and this fade blends them into it; with no terrain in the tile they would show as quads. Camera facing billboards stay as they are
        // (a plane under them would cut an effect that spreads below its origin, a teleport sphere)
        [branch] if (dot(ui3d_ground.xyz, ui3d_ground.xyz) > 0.f && abs(dot(normalize(sprite_n), ui3d_ground.xyz)) > 0.9f)
        {
            // the depth of the ground plane along this pixel's view ray, against the particle's view depth: the same fade as on the terrain
            float ground_z;
            if (ortho)
            {
                // the ray is (xy, z)
                ground_z = abs(ui3d_ground.z) > 1e-4f ? -(ui3d_ground.w + dot(ui3d_ground.xy, xy)) / ui3d_ground.z : 100000.f;
            }
            else
            {
                // the ray is (xy, 1) * z
                float nd = dot(ui3d_ground.xyz, float3(xy, 1.f));
                ground_z = abs(nd) > 1e-6f ? -ui3d_ground.w / nd : 100000.f;
                if (ground_z < 0.f)
                    ground_z = 100000.f; // the ray does not hit the ground
            }
            spaceDepth = ground_z - particle_z - SOFT_PARTICLES_DEPTH_EPSILON;
        }
    }
    else
    {
        spaceDepth = gbuffer_load_depth(tcProj) - tctexgen.z - SOFT_PARTICLES_DEPTH_EPSILON;
        if (spaceDepth < -2 * SOFT_PARTICLES_DEPTH_EPSILON)
            spaceDepth = 100000.0h; //  Skybox doesn't draw into position buffer
    }

    return Contrast(saturate(spaceDepth * 1.3h), 2);
}

#endif // SOFT_PARTICLES_H
