#pragma once

class smapvis : public R_feedback
{
public:
    enum
    {
        state_sleeping = 0,
        state_working = 1,
        state_using = 3,
        state_waiting = 4,
    } state{state_sleeping};
    xr_vector<dxRender_Visual*> invisible;

    u32 frame_sleep{};

    u32 test_total{};
    u32 test_current{};

    dxRender_Visual* testQ_V{};
    u32 testQ_id{R_occlusion::iInvalidHandle};
    u32 testQ_size{}; // shadow map size the pending query was rendered at

    // Smallest shadow map size a caster was found invisible at. A caster tested at a low resolution may cover no texel at all and give 0 fragments
    // without being occluded: when the light gets a larger shadow map the results are dropped and the casters tested again
    u32 cull_size{std::numeric_limits<u32>::max()};

    u32 smap_size{}; // shadow map size of the current begin()/end()
    bool active{}; // testing and culling for the current begin()/end(), off with r2_disable_smapvis

    u32 context_id{CHW::INVALID_CONTEXT_ID};

private:
    IC bool ready_to_work() const { return Device.dwFrame > frame_sleep; }

    void mark_invisible() const;

    void handle_occ_result(const R_occlusion::occq_result fragments);

public:
    smapvis();
    ~smapvis();

    void invalidate();

    void begin(u32 size); // should be called before 'marker++' and before graph-build; size = the light's shadow map size (X.S.size)
    void end(); // should be called after the static casters are rendered and before dynamic ones and grass: only static casters may occlude in the test

    bool waiting() const { return state == state_waiting; }

    void flush(); // should be called when no rendering of light is supposed
    void finish(); // вызывается в дектрукторе smapvis, соотв при удалении лампочки и в CRender::reset_begin

    void feedback_callback(dxRender_Visual* V) override;
};