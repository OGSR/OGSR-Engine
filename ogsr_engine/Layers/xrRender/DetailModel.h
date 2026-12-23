#pragma once

#include "IRenderDetailModel.h"

class ECORE_API CDetail : public IRender_DetailModel
{
    void LoadGeom();

public:
    ref_geom DetailGeom;
    ref_shader shader_gpu; // GPU grass (DetailManager_GPU.h): details_gpu with the model's texture
    ID3DVertexBuffer* DetailVb{};
    ID3DIndexBuffer* DetailIb{};

    void Optimize() const;

    void Load(IReader* S, LPCSTR texture = nullptr);
    virtual void Unload();

    virtual void transfer(Fmatrix& mXform, fvfVertexOut* vDest, u32 C, u16* iDest, u32 iOffset);
    virtual void transfer(Fmatrix& mXform, fvfVertexOut* vDest, u32 C, u16* iDest, u32 iOffset, float du, float dv);

    virtual ~CDetail();
};
