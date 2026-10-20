// occRasterizer.cpp: implementation of the occRasterizer class.
//
//////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "occRasterizer.h"

occRasterizer Raster;

template <typename T>
static inline void MemFill(void* dst, const T value, const size_t dstSize)
{
    T* ptr = static_cast<T*>(dst);
    T* end = ptr + dstSize;
    while (ptr != end)
        *ptr++ = value;
}

void occRasterizer::clear()
{
    MemFill<ptrdiff_t>(bufFrame, 0, sizeof bufFrame / sizeof(occTri*));
    MemFill<float>(bufDepth, 1.f, sizeof bufDepth / sizeof(float));
}

static inline bool shared(const occTri* T1, const occTri* T2)
{
    if (T1 == T2)
        return true;
    if (T1->adjacent[0] == T2)
        return true;
    if (T1->adjacent[1] == T2)
        return true;
    if (T1->adjacent[2] == T2)
        return true;
    return false;
}

void occRasterizer::propagade(occDepthLevel& out)
{
    ZoneScoped;

    // Clip-and-propagade zero level
    occTri** pFrame = get_frame();
    float* pDepth = get_depth();
    for (int y = 0; y < occ_dim_0; y++)
    {
        for (int x = 0; x < occ_dim_0; x++)
        {
            int ox = x + 2, oy = y + 2;

            // Y2-connect
            const int pos = oy * occ_dim + ox;
            const int pos_up = pos - occ_dim;
            const int pos_down = pos + occ_dim;
            const int pos_down2 = pos_down + occ_dim;

            occTri* Tu1 = pFrame[pos_up];
            if (Tu1)
            {
                // We has pixel 1scan up
                if (shared(Tu1, pFrame[pos_down]))
                {
                    // We has pixel 1scan down
                    const float ZR = (pDepth[pos_up] + pDepth[pos_down]) / 2;
                    if (ZR < pDepth[pos])
                    {
                        pFrame[pos] = Tu1;
                        pDepth[pos] = ZR;
                    }
                }
                else if (shared(Tu1, pFrame[pos_down2]))
                {
                    // We has pixel 2scan down
                    const float ZR = (pDepth[pos_up] + pDepth[pos_down2]) / 2;
                    if (ZR < pDepth[pos])
                    {
                        pFrame[pos] = Tu1;
                        pDepth[pos] = ZR;
                    }
                }
            }

            //
            float d = pDepth[pos];
            clamp(d, -1.99f, 1.99f);
            out[y][x] = df_2_s32(d);
        }
    }
}

bool occRasterizer::test(const occDepthLevel& depth, const float _x0, const float _y0, const float _x1, const float _y1, const float _z, const bool conservative)
{
    constexpr int dim = occ_dim_0;
    const occD z = df_2_s32up(_z) + 1;

    // Samples sit on whole viewport coordinates (the rasterizer covers sample x when the triangle spans x).
    // Default: the samples nearest to the rect's edges. A sample only says the occluder covers that point, so a box narrower than the gap
    // between samples, or just past an occluder's silhouette, can be culled while it is visible.
    // Conservative: the samples bracketing the rect on each side, so the rect is hidden only if occluders cover samples all around it.
    const float fx0 = _x0 * dim, fx1 = _x1 * dim, fy0 = _y0 * dim, fy1 = _y1 * dim;
    int x0, x1, y0, y1;
    if (conservative)
    {
        x0 = iFloor(fx0);
        x1 = iCeil(fx1);
        y0 = iFloor(fy0);
        y1 = iCeil(fy1);
    }
    else
    {
        x0 = iFloor(fx0 + .5f);
        x1 = iFloor(fx1 + .5f);
        y0 = iFloor(fy0 + .5f);
        y1 = iFloor(fy1 + .5f);
    }
    clamp(x0, 0, dim - 1);
    clamp(x1, x0, dim - 1);
    clamp(y0, 0, dim - 1);
    clamp(y1, y0, dim - 1);

    for (int y = y0; y <= y1; y++)
    {
        const occD* row = depth[y];
        for (int x = x0; x <= x1; x++)
            if (z < row[x])
                return true;
    }
    return false;
}
