#include "stdafx.h"

#ifdef TRACY_ENABLE

#include "dxGpuZones.h"
#include "../QueryHelper.h"

namespace gpu_zones
{
int enabled = 1;

namespace
{
constexpr u32 max_queries = 4096;

struct zone_event
{
    const char* name; // nullptr: zone end
    const char* file;
    const char* function;
    u32 line;
    u16 query;
};

struct submitted_query
{
    u16 query;
    u64 connection;
};

struct gpu_zones_state
{
    bool created{};
    u8 context{};

    ID3D11Query* queries[max_queries]{};
    ID3D11Query* disjoint{};

    std::recursive_mutex pool_lock;
    xr_vector<u16> free_queries;

    // Recorded, not submitted yet. One thread records a context at a time; submit / discard run on the main thread after recording
    xr_vector<zone_event> pending[R__NUM_CONTEXTS];

    // Submitted since the last checkpoint
    xr_vector<submitted_query> in_flight;
    // Waiting for the disjoint query
    xr_vector<submitted_query> checkpoint;
    bool waiting{};
};

gpu_zones_state state;

u64 connection_id()
{
#ifdef TRACY_ON_DEMAND
    return tracy::GetProfiler().ConnectionId();
#else
    return 0;
#endif
}

bool alloc_queries(u16& q0, u16& q1)
{
    std::scoped_lock guard{state.pool_lock};

    if (state.free_queries.size() < 2)
        return false;
    q0 = state.free_queries.back();
    state.free_queries.pop_back();
    q1 = state.free_queries.back();
    state.free_queries.pop_back();
    return true;
}

void free_query(const u16 q)
{
    std::scoped_lock guard{state.pool_lock};

    state.free_queries.push_back(q);
}

void emit(const zone_event& e)
{
    using namespace tracy;

    if (e.name)
    {
        const auto srcloc = Profiler::AllocSourceLocation(e.line, e.file, strlen(e.file), e.function, strlen(e.function), e.name, strlen(e.name));

        auto* item = Profiler::QueueSerial();
        MemWrite(&item->hdr.type, QueueType::GpuZoneBeginAllocSrcLocSerial);
        MemWrite(&item->gpuZoneBegin.cpuTime, Profiler::GetTime());
        MemWrite(&item->gpuZoneBegin.srcloc, srcloc);
        MemWrite(&item->gpuZoneBegin.thread, GetThreadHandle());
        MemWrite(&item->gpuZoneBegin.queryId, e.query);
        MemWrite(&item->gpuZoneBegin.context, state.context);
        Profiler::QueueSerialFinish();
    }
    else
    {
        auto* item = Profiler::QueueSerial();
        MemWrite(&item->hdr.type, QueueType::GpuZoneEndSerial);
        MemWrite(&item->gpuZoneEnd.cpuTime, Profiler::GetTime());
        MemWrite(&item->gpuZoneEnd.thread, GetThreadHandle());
        MemWrite(&item->gpuZoneEnd.queryId, e.query);
        MemWrite(&item->gpuZoneEnd.context, state.context);
        Profiler::QueueSerialFinish();
    }

    state.in_flight.push_back({e.query, connection_id()});
}

// Immediate context: report at once. Deferred: keep until the list is submitted
void record(const u32 context_id, const zone_event& e)
{
    if (context_id == CHW::IMM_CTX_ID)
    {
        if (tracy::GetProfiler().IsConnected())
            emit(e);
        else
            free_query(e.query);
    }
    else
        state.pending[context_id].push_back(e);
}

void wait_for(ID3D11Query* query)
{
    while (HW.get_context(CHW::IMM_CTX_ID)->GetData(query, nullptr, 0, true) != S_OK)
        tracy::YieldThread();
}
} // namespace

void create()
{
    R_ASSERT(!state.created);

    D3D11_QUERY_DESC desc{D3D11_QUERY_TIMESTAMP_DISJOINT, 0};
    R_CHK(HW.pDevice->CreateQuery(&desc, &state.disjoint));

    desc.Query = D3D11_QUERY_TIMESTAMP;
    for (auto& q : state.queries)
        R_CHK(HW.pDevice->CreateQuery(&desc, &q));

    state.free_queries.resize(max_queries);
    for (u32 i = 0; i < max_queries; ++i)
        state.free_queries[i] = static_cast<u16>(max_queries - 1 - i);

    // Calibrate CPU and GPU timestamps (same as tracy::D3D11Ctx)
    auto* imm = HW.get_context(CHW::IMM_CTX_ID);
    s64 tcpu{}, tgpu{};
    for (int attempt = 0; attempt < 50; ++attempt)
    {
        imm->Begin(state.disjoint);
        imm->End(state.queries[0]);
        imm->End(state.disjoint);

        const s64 tcpu0 = tracy::Profiler::GetTime();
        wait_for(state.disjoint);
        wait_for(state.queries[0]);
        const s64 tcpu1 = tracy::Profiler::GetTime();

        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT disjoint{};
        u64 timestamp{};
        if (HW.get_context(CHW::IMM_CTX_ID)->GetData(state.disjoint, &disjoint, sizeof disjoint, true) != S_OK || disjoint.Disjoint || disjoint.Frequency == 0)
            continue;
        if (HW.get_context(CHW::IMM_CTX_ID)->GetData(state.queries[0], &timestamp, sizeof timestamp, true) != S_OK)
            continue;

        tcpu = tcpu0 + (tcpu1 - tcpu0) / 2;
        tgpu = static_cast<s64>(timestamp * (1000000000ull / disjoint.Frequency));
        break;
    }

    state.context = static_cast<u8>(tracy::NextGpuContextId());
    imm->Begin(state.disjoint);

    {
        using namespace tracy;

        auto* item = Profiler::QueueSerial();
        MemWrite(&item->hdr.type, QueueType::GpuNewContext);
        MemWrite(&item->gpuNewContext.cpuTime, tcpu);
        MemWrite(&item->gpuNewContext.gpuTime, tgpu);
        MemWrite(&item->gpuNewContext.thread, uint32_t(0)); // zones come from the main thread only, but keep per-thread stacks like D3D11Ctx
        MemWrite(&item->gpuNewContext.period, 1.0f);
        MemWrite(&item->gpuNewContext.context, state.context);
        MemWrite(&item->gpuNewContext.flags, GpuContextFlags(0));
        MemWrite(&item->gpuNewContext.type, GpuContextType::Direct3D11);
#ifdef TRACY_ON_DEMAND
        GetProfiler().DeferItem(*item);
#endif
        Profiler::QueueSerialFinish();

        static constexpr char name[] = "D3D11 command lists";
        auto ptr = (char*)tracy_malloc(sizeof(name) - 1);
        memcpy(ptr, name, sizeof(name) - 1);

        item = Profiler::QueueSerial();
        MemWrite(&item->hdr.type, QueueType::GpuContextName);
        MemWrite(&item->gpuContextNameFat.context, state.context);
        MemWrite(&item->gpuContextNameFat.ptr, (uint64_t)ptr);
        MemWrite(&item->gpuContextNameFat.size, uint16_t(sizeof(name) - 1));
#ifdef TRACY_ON_DEMAND
        GetProfiler().DeferItem(*item);
#endif
        Profiler::QueueSerialFinish();
    }

    state.created = true;
}

void destroy()
{
    if (!state.created)
        return;

    HW.get_context(CHW::IMM_CTX_ID)->End(state.disjoint);

    _RELEASE(state.disjoint);
    for (auto& q : state.queries)
        _RELEASE(q);

    for (auto& p : state.pending)
        p.clear();
    state.free_queries.clear();
    state.in_flight.clear();
    state.checkpoint.clear();
    state.waiting = false;
    state.created = false;
}

void collect()
{
    if (!state.created)
        return;

    ZoneScoped;

    auto* imm = HW.get_context(CHW::IMM_CTX_ID);

    if (state.waiting)
    {
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT disjoint{};
        if (HW.get_context(CHW::IMM_CTX_ID)->GetData(state.disjoint, &disjoint, sizeof disjoint, 0) != S_OK)
            return;

        // Timestamps may lag the disjoint query (tracy issue 947): try again next frame
        for (const auto& sq : state.checkpoint)
            if (HW.get_context(CHW::IMM_CTX_ID)->GetData(state.queries[sq.query], nullptr, 0, 0) != S_OK)
                return;

        const u64 connection = connection_id();
        const bool connected = tracy::GetProfiler().IsConnected();

        for (const auto& sq : state.checkpoint)
        {
            u64 timestamp{};
            HW.get_context(CHW::IMM_CTX_ID)->GetData(state.queries[sq.query], &timestamp, sizeof timestamp, 0);

            if (connected && sq.connection == connection && disjoint.Frequency != 0)
            {
                using namespace tracy;

                auto* item = Profiler::QueueSerial();
                MemWrite(&item->hdr.type, QueueType::GpuTime);
                MemWrite(&item->gpuTime.gpuTime, static_cast<int64_t>(timestamp * (1000000000ull / disjoint.Frequency)));
                MemWrite(&item->gpuTime.queryId, sq.query);
                MemWrite(&item->gpuTime.context, state.context);
                Profiler::QueueSerialFinish();
            }

            free_query(sq.query);
        }

        state.checkpoint.clear();
        state.waiting = false;
        imm->Begin(state.disjoint);
    }

    if (!state.in_flight.empty())
    {
        imm->End(state.disjoint);
        std::swap(state.checkpoint, state.in_flight);
        state.waiting = true;
    }
}

void on_submit(const u32 context_id)
{
    if (!state.created)
        return;

    auto& events = state.pending[context_id];
    if (events.empty())
        return;

    const bool connected = tracy::GetProfiler().IsConnected();
    for (const auto& e : events)
    {
        if (connected)
            emit(e);
        else
            free_query(e.query);
    }
    events.clear();
}

void on_discard(const u32 context_id)
{
    if (!state.created)
        return;

    auto& events = state.pending[context_id];
    for (const auto& e : events)
        free_query(e.query);
    events.clear();
}

scope::scope(const CBackend& cmd_list_in, const char* name, const char* file, const char* function, const u32 line)
{
    if (cmd_list_in.context_id == CHW::IMM_CTX_ID)
        return;

    if (!state.created || !enabled || !tracy::GetProfiler().IsConnected())
        return;

    u16 begin_query;
    if (!alloc_queries(begin_query, end_query))
        return;

    cmd_list = &cmd_list_in;
    HW.get_context(cmd_list->context_id)->End(state.queries[begin_query]);
    record(cmd_list->context_id, {name, file, function, line, begin_query});
}

scope::~scope()
{
    if (!cmd_list)
        return;

    HW.get_context(cmd_list->context_id)->End(state.queries[end_query]);
    record(cmd_list->context_id, {nullptr, nullptr, nullptr, 0, end_query});
}
} // namespace gpu_zones

#endif
