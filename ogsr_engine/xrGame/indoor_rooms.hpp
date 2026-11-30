// indoor_points.h
////////////////////////////////////////////////////////////////////////////
//	Module 		: indoor_points.h
//	Description : Points inside closed areas (rooms, buildings, tunnels) of a level
////////////////////////////////////////////////////////////////////////////
//
// NOTES
//
// What: one point per closed area of a level, plus its size, from the level's collision mesh (level.cform) and AI map (level.ai). C++ port
// of tools/level/indoor_points.py, same rays and constants; results match its table (tools/autotest/cdb/indoor_points_rooms.lua) up to
// float precision. Research, tuning and in-game checks: agent/engine_REVIEW_indoor_points.md.
//
// How:
//   1. Candidates are the AI nodes, so every point stands on a walkable node by construction (the level.ai cross check).
//   2. Per node, two-sided rays against the cform without passable materials (bushes):
//      - floor: down from 0.5 m above the node; the cform floor must be within 0.7 m of the node, else the node is skipped;
//      - ceiling: up from 0.3 m, 12 m long; no hit = open sky, no more rays;
//      - enclosure (under a ceiling only): 81 rays of 60 m, 16 azimuths x (horizontal from 0.4 m and 1.2 m, 15 / 30 / 60 deg up from
//        1.2 m) + straight up; the share that hits something.
//   3. Enclosed node = ceiling hit + enclosure >= 0.9. Enclosed nodes connected by AI links form a candidate room.
//   4. A room is kept when it has >= 10 nodes (4.9 m2) and its open perimeter is <= 0.25. Open perimeter: of the links leaving the room,
//      the share that goes to a walkable node outside it rather than into a wall (no node). It drops outdoor corners under an overhang
//      or a porch roof: they are enclosed by rays but open along a whole side (rooms measured 0.00-0.16, such corners 0.30-0.58).
//   5. Room point: the most enclosed node nearest the room's centre. Radius: xz distance from that point to the room's border nodes
//      (nodes with a link into a wall or out of the room); average and max.
//
// Limits:
//   - Rooms connected by AI links (doors) are one component: a building floor with open doors is one "room"; its radius is to the outer
//     walls. Border nodes are the outermost walkable cells: the radius ends about 0.35 m short of the wall.
//   - Borderline cases kept: covered passages open at one end, the space under grating roofs (solid in the cform).
//   - Caves and labs are one or a few large rooms (95-100 % of their nodes are enclosed).
//
// Cost (slow, meant for a one-off pass, e.g. at new game start):
//   - per level: cform read + tree build (Bar 1.28 M triangles about 0.9 s, generators 7 M about 5 s), then the rays over the worker
//     threads (2 per node + 81 per covered node; 0.1-2 s);
//   - all 38 levels in a row: about 1-1.5 min; one level's tree at a time keeps the memory peak to the biggest level.
//
// Use:
//   indoor_rooms(level_id) or indoor_rooms("l05_bar"); any level of the game graph, loaded or not (it reads levels\<name>\level.cform
//   and level.ai itself). All levels: for (const auto& [id, level] : ai().game_graph().header().levels()) indoor_rooms(id);
//   A new-game hook: CALifeSimulator::CALifeSimulator after load(..., new_game = true). Store the result in the save or a cache file;
//   it only changes when the level files change.
//
// Before it compiles in the tree, check: the CDB::TRI field name (material), GMLib.LastMaterial() as the "not found" end of
// GetMaterialItByID, CLevelGraph::begin / value being public (else read vertex(id)->link(0..3)).

#pragma once

#include "game_graph_space.h"

struct SIndoorRoom
{
    u32 level_vertex_id; // room point: the most enclosed node nearest the room's centre
    Fvector position; // that node's position
    u32 nodes; // room size in AI nodes (0.49 m2 each)
    float ceiling; // median ceiling height over the room, m
    float open_perimeter; // share of the room's outgoing AI links that lead to walkable nodes outside it
    float radius_avg; // average xz distance from position to the room's border nodes, m
    float radius_max; // the farthest border node, m
};

// rooms of a level, biggest first
//xr_vector<SIndoorRoom> indoor_rooms(GameGraph::_LEVEL_ID level_id);
xr_vector<SIndoorRoom> indoor_rooms(const char* level_name);