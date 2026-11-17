#pragma once

// Tracy GPU zones that also work on deferred contexts (TRACY_ENABLE builds only; elsewhere GPU_ZONE is just a PIX marker).
// GPU_PASS (dxPixEventWrapper.h) times only the immediate context. A gpu_zones::scope writes two timestamp queries into its own command list;
// on a deferred context they run when the list is submitted, so the zones of a context are kept until CBackend::submit (reported to Tracy then,
// in GPU execution order) or CBackend::discard (dropped). Tracy shows them as a separate GPU context, "D3D11 command lists".
// Keep them coarse (a few dozen per frame): each zone is two timestamps and two Tracy events.

class CBackend;

namespace gpu_zones
{
#ifdef TRACY_ENABLE
extern int enabled; // console r_tracy_gpu_zones

void create();
void destroy();
// Once per frame on the main thread, after Present: reads the timestamps of finished frames
void collect();
// Main thread, right after the context's command list was executed / dropped
void on_submit(u32 context_id);
void on_discard(u32 context_id);

class scope
{
public:
    // name, file, function: string literals (kept until the zone is reported)
    scope(const CBackend& cmd_list, const char* name, const char* file, const char* function, u32 line);
    ~scope();

    scope(const scope&) = delete;
    scope& operator=(const scope&) = delete;

private:
    const CBackend* cmd_list{};
    u16 end_query{};
};
#else
inline void create() {}
inline void destroy() {}
inline void collect() {}
inline void on_submit(u32) {}
inline void on_discard(u32) {}
#endif
} // namespace gpu_zones

#ifdef TRACY_ENABLE
// Name: identifier, also used for the PIX marker. GPU_ZONE_STR: a string literal chosen at run time (no PIX marker)
#define GPU_ZONE(C, Name) gpu_zones::scope gpuZone##Name(C, #Name, __FILE__, __FUNCTION__, __LINE__)
#define GPU_ZONE_STR(C, VarName, NameStr) gpu_zones::scope VarName(C, NameStr, __FILE__, __FUNCTION__, __LINE__)
#else
#define GPU_ZONE(C, Name) __noop(C, NameStr)
#define GPU_ZONE_STR(C, VarName, NameStr) __noop(C, #VarName, NameStr)
#endif
