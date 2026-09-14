#pragma once

template <class IDeviceState, class StateDecs>
class dx10StateCache
{
    //	Public interface
public:
    dx10StateCache();
    ~dx10StateCache();

    void ClearStateArray();

    IDeviceState* GetState(SimulatorStates& state_code);
    IDeviceState* GetState(StateDecs& desc);

private:
    struct StateRecord
    {
        u32 m_crc;
        IDeviceState* m_pState;
    };

private:
    void CreateState(const StateDecs& desc, IDeviceState** ppIState);
    IDeviceState* FindState(const StateDecs& desc, u32 StateCRC);

    //	Private data
private:
    //	This must be cleared on device destroy
    xr_vector<StateRecord> m_StateArray;
};

extern dx10StateCache<ID3DRasterizerState, D3D_RASTERIZER_DESC> RSManager;
extern dx10StateCache<ID3DDepthStencilState, D3D_DEPTH_STENCIL_DESC> DSSManager;
extern dx10StateCache<ID3DBlendState, D3D_BLEND_DESC> BSManager;

#include "dx10StateCacheImpl.h"
