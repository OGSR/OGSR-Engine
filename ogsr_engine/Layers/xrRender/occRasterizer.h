// occRasterizer.h: interface for the occRasterizer class.
//////////////////////////////////////////////////////////////////////
#pragma once

constexpr int occ_dim_0 = 64;
constexpr int occ_dim = occ_dim_0 + 4; // 2 pixel border around frame

class occTri
{
public:
    occTri* adjacent[3];
    Fvector raster[3];
    Fplane plane;
    float area;
    u32 flags;
    u32 skip;
    Fvector center;
};

constexpr float occQ_s32 = static_cast<float>(0x40000000); // [-2..2]
using occD = s32;

// Finished occlusion depth (one per frame): sample [y][x] is the occluders' depth at viewport point (x, y) of the 64x64 grid
using occDepthLevel = occD[occ_dim_0][occ_dim_0];

// Builds the occlusion depth on one thread (CHOM::DispatchRender). Testing only reads a finished occDepthLevel, so it is safe from any thread
class occRasterizer
{
    occTri* bufFrame[occ_dim][occ_dim]{};
    float bufDepth[occ_dim][occ_dim]{};

public:
    static int df_2_s32(const float d) { return iFloor(d * occQ_s32); }
    static int df_2_s32up(const float d) { return iCeil(d * occQ_s32); }

    void clear();
    // Fills cracks between adjacent occluders and writes the finished depth to out
    void propagade(occDepthLevel& out);
    u32 rasterize(occTri* T);

    // true if a box with screen rect [x0, x1] x [y0, y1] (0..1) and nearest depth z can be seen past the occluders in depth.
    // conservative: test every sample around the rect, not just the ones nearest to its edges (r__hom_conservative)
    static bool test(const occDepthLevel& depth, float x0, float y0, float x1, float y1, float z, bool conservative);

    occTri** get_frame() { return &(bufFrame[0][0]); }
    float* get_depth() { return &(bufDepth[0][0]); }

    occRasterizer() = default;
    ~occRasterizer() = default;
};

extern occRasterizer Raster;
