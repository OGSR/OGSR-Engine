#pragma once

class CUICursor;
class CUIGameCustom;

#include "ui_defs.h"
#include "ingame_editors/embedded_editor_ui.h"

struct CFontManager : public CUIResetNotifier
{
    CFontManager();
    ~CFontManager();

    xr_vector<CGameFont*> m_all_fonts;
    void Render();

    // hud font
    CGameFont* pFontMedium{};
    CGameFont* pFontDI{};

    CGameFont* pFontArial14{};
    CGameFont* pFontGraffiti19Russian{};
    CGameFont* pFontGraffiti22Russian{};
    CGameFont* pFontLetterica16Russian{};
    CGameFont* pFontLetterica18Russian{};
    CGameFont* pFontGraffiti32Russian{};
    CGameFont* pFontGraffiti50Russian{};
    CGameFont* pFontLetterica25{};
    CGameFont* pFontStat{};

    void InitializeFonts();
    void InitializeFont(CGameFont*& F, LPCSTR section, u32 flags = 0);
    CGameFont* InitializeCustomFont(const char* section, const u32 flags = 0);
    LPCSTR GetFontTexName(LPCSTR section);

    void OnUIReset() override;
};

class ui_core : public CDeviceResetNotifier, public CUIResetNotifier
{
    C2DFrustum m_2DFrustum;
    C2DFrustum m_2DFrustumPP;
    C2DFrustum m_FrustumLIT;

    bool m_bPostprocess;

    CFontManager* m_pFontManager;
    CUICursor* m_pUICursor;
    CUIDebugger m_pUIDebugger;

    Fvector2 m_pp_scale_;
    Fvector2 m_scale_;
    Fvector2* m_current_scale;

public:
    xr_stack<Frect> m_Scissors;

    ui_core();
    ~ui_core();
    void ReadTextureInfo();
    CFontManager& Font() { return *m_pFontManager; }
    CUICursor& GetUICursor() { return *m_pUICursor; }
    CUIDebugger& Debugger() { return m_pUIDebugger; }

    IC float ClientToScreenScaledX(float left) const { return left * m_current_scale->x; };
    IC float ClientToScreenScaledY(float top) const { return top * m_current_scale->y; };
    void ClientToScreenScaled(Fvector2& dest, float left, float top) const;
    void ClientToScreenScaled(Fvector2& src_and_dest) const;
    void ClientToScreenScaledWidth(float& src_and_dest) const;
    void ClientToScreenScaledHeight(float& src_and_dest) const;
    void AlignPixel(float& src_and_dest) const;

    const C2DFrustum& ScreenFrustum() const { return (m_bPostprocess) ? m_2DFrustumPP : m_2DFrustum; }
    C2DFrustum& ScreenFrustumLIT() { return m_FrustumLIT; }
    void PushScissor(const Frect& r, bool overlapped = false);
    void PopScissor();

    void pp_start();
    void pp_stop();
    void RenderFont();

    virtual void OnDeviceReset();
    void OnUIReset() override;
    static bool is_widescreen();
    static float get_current_kx();
    static float inv_grid_kx();
    static constexpr float inv_grid_40_kx() { return 40.0f; }
    static constexpr float inv_grid_50_kx() { return 50.0f; }
    shared_str get_xml_name(LPCSTR fn);

    IUIRender::ePointType m_currentPointType;
};

extern CUICursor& GetUICursor();
extern ui_core& UI();
extern CUIGameCustom* CurrentGameUI();
