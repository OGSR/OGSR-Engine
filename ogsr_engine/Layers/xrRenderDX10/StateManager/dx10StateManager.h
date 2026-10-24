#pragma once

class dx10StateManager
{
public:
    explicit dx10StateManager(CBackend& cmd_list_in);
    ~dx10StateManager() = default;

    //	Set all states to default
    void Reset();
    //	Sends states to DX10 runtime, creates new state objects if nesessary
    void Apply();

    //	Set appropriate state. The fastest method. Prefer this code.
    void SetRasterizerState(ID3DRasterizerState* pRState);
    void SetDepthStencilState(ID3DDepthStencilState* pDSState);
    void SetBlendState(ID3DBlendState* pBlendState);
    void SetStencilRef(UINT uiStencilRef);

    //	The slowest (but finer) method
    //	Can create state objects in runtime
    //	These functions accept only DX9 style constants
    //	Don't use these directly. Only via cmd_list to allow it
    //	to route calls to DX9
    //	TODO: replace u32 with appropriate DX9 enums to avoid confusion
    void SetStencil(u32 Enable, u32 Func, u32 Ref, u32 Mask, u32 WriteMask, u32 Fail, u32 Pass, u32 ZFail);
    void SetDepthFunc(u32 Func);
    void SetDepthEnable(u32 Enable);
    void SetColorWriteEnable(u32 WriteMask);
    void SetCullMode(u32 Mode);
    void SetFillMode(u32 Mode);
    void SetMultisample(u32 Enable);
    void SetSampleMask(u32 Mask);

    void EnableScissoring(BOOL bEnable = TRUE);

    //	Functions which override value even if new state was set up.
    //	Reset value to current state's value if override is disabled.
    void OverrideScissoring(bool bOverride = true, BOOL bValue = TRUE);
    bool IsScissorOverridden() const { return m_bOverrideScissoring; }
    BOOL GetScissorOverrideValue() const { return m_bOverrideScissoringValue; }

    // Depth bias for every rasterizer state set while the override is on (material passes have none: the recorder rejects RS_DEPTHBIAS).
    // Off restores no bias. Used by the local light shadow map pass only
    void OverrideDepthBias(bool bOverride, float SlopeScaled = 0.f, float Clamp = 0.f);
    bool IsDepthBiasOverridden() const { return m_bOverrideDepthBias; }

private:
    void SetDepthBias(float SlopeScaled, float Clamp);

    void ValidateRDesc();
    void ValidateDSDesc();
    void ValidateBDesc();

private:
    //	All states are supposed to live along all application lifetime
    ID3DRasterizerState* m_pRState; //	Weak link
    ID3DDepthStencilState* m_pDepthStencilState; //	Weak link
    ID3DBlendState* m_pBlendState; //	Weak link

    UINT m_uiStencilRef;

    //	Appropriate state should be applied
    bool m_bRSNeedApply;
    bool m_bDSSNeedApply;
    bool m_bBSNeedApply;

    //	Appropriate state is invalid.
    //	Get a new state from cache by description before apply.
    bool m_bRSChanged;
    bool m_bDSSChanged;
    bool m_bBSChanged;

    //	Appropriate description is invalid.
    //	Init description before changing.
    bool m_bRDInvalid;
    bool m_bDSDInvalid;
    bool m_bBDInvalid;

    //	Cached state descriptions
    //	Valid only if *Valid flag is set
    D3D_RASTERIZER_DESC m_RDesc;
    D3D_DEPTH_STENCIL_DESC m_DSDesc;
    D3D_BLEND_DESC m_BDesc;

    bool m_bOverrideScissoring;
    BOOL m_bOverrideScissoringValue;
    bool m_bOverrideDepthBias;
    float m_fOverrideSlopeScaledDepthBias;
    float m_fOverrideDepthBiasClamp;
    UINT m_uiSampleMask;

    CBackend& cmd_list;
};
