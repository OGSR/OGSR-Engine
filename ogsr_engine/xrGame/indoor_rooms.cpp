// indoor_points.cpp
////////////////////////////////////////////////////////////////////////////
//	Module 		: indoor_points.cpp
//	Description : Points inside closed areas (rooms, buildings, tunnels) of a level
////////////////////////////////////////////////////////////////////////////
//
// NOTES
//
// Algorithm, limits, cost and use: indoor_points.h. Constants are the ones tuned offline (tools/level/indoor_points.py) against in-game
// screenshots on Bar, Pripyat and Jupiter (26 of 27 shots real interiors), agent/engine_REVIEW_indoor_points.md sections 3-4.
//
// Threading: the node rays run in xr_parallel_for with one CDB::COLLIDER per thread (results live in the collider); the CDB model and
// the level graph are only read there. Rooms (BFS over AI links) run on the calling thread.
//
// Memory: the level graph is loaded uncached (get_level_graph_for_level(id, false)) and deleted at the end; the cform tree lives in a
// local CDB::MODEL. Per node two floats and two bytes / u32s of scratch: 14 M nodes over all levels, one level at a time.

#include "stdafx.h"
#include "indoor_rooms.hpp"

#include "ai_space.h"
#include "game_graph.h"
#include "level_graph.h"
#include "../xr_3da/GameMtlLib.h"
#include "../xr_3da/xrLevel.h"
#include "../xrCDB/xrCDB.h"

#include <ppl.h>

namespace
{
constexpr float floor_probe = 0.5f; // the floor ray starts this far above the node
constexpr float floor_tolerance = 0.7f; // max |floor distance - floor_probe| (caves: nodes up to 0.7 m off the bumpy floor)
constexpr float ceiling_start = 0.3f;
constexpr float ceiling_range = 15.f;
constexpr float enclosure_range = 60.f;
constexpr float closed_min = 0.9f; // min share of enclosure rays that hit something
constexpr float open_perimeter_max = 0.25f; // rooms measured 0.00-0.16, outdoor corners under an overhang 0.30-0.58
constexpr u32 min_nodes = 10; // smaller ones were outdoor nooks (a wall and a fence)
constexpr u32 azimuths = 16;
constexpr u32 no_room = static_cast<u32>(-1);

struct ray_dir
{
    Fvector dir;
    float height; // origin above the node
};

// 16 azimuths x (horizontal from 0.4 m and 1.2 m, 15, 30, 60 deg up from 1.2 m) + straight up = 81 rays
xr_vector<ray_dir> make_dirs()
{
    constexpr std::pair<float, float> rings[] = {{0.f, 0.4f}, {0.f, 1.2f}, {15.f, 1.2f}, {30.f, 1.2f}, {60.f, 1.2f}};
    xr_vector<ray_dir> out;
    out.reserve(std::size(rings) * azimuths + 1);
    for (const auto& [elevation, height] : rings)
    {
        const bool half_step = elevation == 15.f || elevation == 60.f; // rising rings between the horizontal azimuths
        for (u32 k = 0; k < azimuths; ++k)
        {
            const float a = deg2rad((k + (half_step ? .5f : 0.f)) * 360.f / azimuths);
            const float e = deg2rad(elevation);
            out.push_back({Fvector().set(_cos(e) * _cos(a), _sin(e), _cos(e) * _sin(a)), height});
        }
    }
    out.push_back({Fvector().set(0.f, 1.f, 0.f), 1.2f});
    return out;
}

// the level's cform without passable materials (bushes), raw gamemtl ids; two-sided rays need no culling data
bool load_solid_cform(const char* level_name, CDB::MODEL& model)
{
    string_path rel;
    xr_strconcat(rel, level_name, "\\", fsgame::level_files::level_cform);
    IReader* F = FS.r_open(fsgame::game_levels, rel);
    if (!F)
    {
        Msg("! [%s]: no [%s]", __FUNCTION__, rel);
        return false;
    }

    hdrCFORM H;
    F->r(&H, sizeof(H));
    R_ASSERT(H.version == CFORM_CURRENT_VERSION);

    xr_vector<Fvector> verts(H.vertcount);
    F->r(verts.data(), H.vertcount * sizeof(Fvector));
    xr_vector<CDB::TRI> tris(H.facecount);
    F->r(tris.data(), H.facecount * sizeof(CDB::TRI));
    FS.r_close(F);

    std::erase_if(tris, [](const CDB::TRI& t) {
        const auto it = GMLib.GetMaterialItByID(t.material);
        return it == GMLib.LastMaterial() || (*it)->Flags.test(SGameMtl::flPassable);
    });

    model.build(verts.data(), verts.size(), tris.data(), tris.size());
    return true;
}

// no OPT_CULL: two-sided, as the offline tool (ceilings seen from inside may be one-sided)
float nearest_hit(CDB::COLLIDER& xrc, const CDB::MODEL& model, const Fvector& from, const Fvector& dir, const float range)
{
    xrc.ray_query(CDB::OPT_ONLYNEAREST, &model, from, dir, range);
    return xrc.r_count() ? xrc.r_begin()->range : -1.f;
}

bool any_hit(CDB::COLLIDER& xrc, const CDB::MODEL& model, const Fvector& from, const Fvector& dir, const float range)
{
    xrc.ray_query(CDB::OPT_ONLYFIRST, &model, from, dir, range);
    return xrc.r_count() != 0;
}

float distance_xz(const Fvector& a, const Fvector& b) { return _sqrt(_sqr(a.x - b.x) + _sqr(a.z - b.z)); }
} // namespace

xr_vector<SIndoorRoom> indoor_rooms(GameGraph::_LEVEL_ID level_id)
{
    xr_vector<SIndoorRoom> rooms;
    const GameGraph::SLevel& level = ai().game_graph().header().level(level_id);

    CDB::MODEL model;
    if (!load_solid_cform(level.name().c_str(), model))
        return rooms;

#pragma todo("SIMP: переделал чтоб работало на текущей локации, надо бы добавить get_level_graph_for_level чтоб работало на любой")
    //CLevelGraph* graph = ai().game_graph().get_level_graph_for_level(level_id, false); // not cached: ours to delete
    CLevelGraph* graph = &ai().level_graph();

    const u32 count = graph->header().vertex_count();
    const xr_vector<ray_dir> dirs = make_dirs();

    // 1. per node: ceiling height (-1: open sky or no floor) and the share of enclosure rays that hit
    xr_vector<float> ceiling(count, -1.f), closed(count, 0.f);
    concurrency::parallel_for(0u, count, [&](size_t index) { //xr_parallel_for
        thread_local CDB::COLLIDER xrc;
        const u32 id = static_cast<u32>(index);
        const Fvector p = graph->vertex_position(id);

        const float floor_d = nearest_hit(xrc, model, Fvector().set(p.x, p.y + floor_probe, p.z), Fvector().set(0.f, -1.f, 0.f), floor_probe + 1.f);
        if (floor_d < 0.f || _abs(floor_d - floor_probe) > floor_tolerance)
            return; // no cform floor under the node

        const float ceil_d = nearest_hit(xrc, model, Fvector().set(p.x, p.y + ceiling_start, p.z), Fvector().set(0.f, 1.f, 0.f), ceiling_range);
        if (ceil_d < 0.f)
            return; // open sky
        ceiling[id] = ceil_d + ceiling_start;

        u32 hits = 0;
        for (const ray_dir& r : dirs)
            hits += any_hit(xrc, model, Fvector().set(p.x, p.y + r.height, p.z), r.dir, enclosure_range);
        closed[id] = static_cast<float>(hits) / dirs.size();
    });

    // 2. rooms: enclosed nodes connected by AI links
    xr_vector<u8> enclosed(count, 0);
    for (u32 id = 0; id < count; ++id)
        enclosed[id] = ceiling[id] >= 0.f && closed[id] >= closed_min;

    xr_vector<u32> room_of(count, no_room), queue, members, border;
    xr_vector<float> ceilings;
    for (u32 seed = 0; seed < count; ++seed)
    {
        if (!enclosed[seed] || room_of[seed] != no_room)
            continue;

        // BFS; the seed's id names the room
        const u32 room_id = seed;
        members.clear();
        queue.assign(1, seed);
        room_of[seed] = room_id;
        while (!queue.empty())
        {
            const u32 id = queue.back();
            queue.pop_back();
            members.push_back(id);

            CLevelGraph::const_iterator i, e;
            graph->begin(id, i, e);
            for (; i != e; ++i)
            {
                const u32 next = graph->value(id, i);
                if (graph->valid_vertex_id(next) && enclosed[next] && room_of[next] == no_room)
                {
                    room_of[next] = room_id;
                    queue.push_back(next);
                }
            }
        }

        if (members.size() < min_nodes)
            continue;

        // 3. open perimeter: links leaving the room into walls (no node) against links to walkable nodes outside it; border nodes for the radius
        u32 walls = 0, exits = 0;
        Fvector centre{};
        border.clear();
        for (const u32 id : members)
        {
            centre.add(graph->vertex_position(id));
            bool on_border = false;
            CLevelGraph::const_iterator i, e;
            graph->begin(id, i, e);
            for (; i != e; ++i)
            {
                const u32 next = graph->value(id, i);
                if (!graph->valid_vertex_id(next))
                {
                    ++walls;
                    on_border = true;
                }
                else if (room_of[next] != room_id)
                {
                    ++exits;
                    on_border = true;
                }
            }
            if (on_border)
                border.push_back(id);
        }
        const float open_perimeter = static_cast<float>(exits) / std::max(exits + walls, 1u);
        if (open_perimeter > open_perimeter_max)
            continue;

        // 4. room point: the most enclosed node nearest the centre; median ceiling
        centre.div(static_cast<float>(members.size()));
        u32 best = members.front();
        float best_score = flt_max;
        ceilings.clear();
        for (const u32 id : members)
        {
            const float score = (1.f - closed[id]) * 100.f + graph->vertex_position(id).distance_to(centre);
            if (score < best_score)
            {
                best_score = score;
                best = id;
            }
            ceilings.push_back(ceiling[id]);
        }
        std::nth_element(ceilings.begin(), ceilings.begin() + ceilings.size() / 2, ceilings.end());

        // 5. radius from the point: xz distance to the border nodes (walls, doors); height differences inside the room (stairs) don't count
        const Fvector point = graph->vertex_position(best);
        float radius_sum = 0.f, radius_max = 0.f;
        for (const u32 id : border)
        {
            const float d = distance_xz(graph->vertex_position(id), point);
            radius_sum += d;
            radius_max = std::max(radius_max, d);
        }
        const float radius_avg = border.empty() ? 0.f : radius_sum / border.size();

        rooms.push_back({best, point, static_cast<u32>(members.size()), ceilings[ceilings.size() / 2], open_perimeter, radius_avg, radius_max});
    }

    std::ranges::sort(rooms, std::greater{}, &SIndoorRoom::nodes);
    Msg("* [%s]: %s: [%u] rooms from [%u] AI nodes", __FUNCTION__, level.name().c_str(), rooms.size(), count);

    xr_delete(graph);
    return rooms;
}

xr_vector<SIndoorRoom> indoor_rooms(const char* level_name)
{
    const GameGraph::SLevel* level = ai().game_graph().header().level(level_name, true);
    if (!level)
    {
        Msg("! [%s]: unknown level [%s]", __FUNCTION__, level_name);
        return {};
    }
    return indoor_rooms(level->id());
}