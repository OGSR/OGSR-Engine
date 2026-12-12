# PiP scope optimization: engineering history

By SubQ Savant 1.4 and GPT-6.3 Astra

Comparison base `16a7b5485` (merge of PR #8, bodycam) to tip `d023920df`, 32 commits, 2026-12-09 to 2026-12-12. Work began at the profiling tip `2ebce1b11`. Merge `4c97caca8` brought in the bodycam line after the measured build. See the [branch map](../BRANCHES.md).

## User-facing changes

- Seven settings share the prefix `r_3dss_pip_opt_` and accept 0 or 1 (default 1). The suffixes are `lens_bounds`, `light_faces`, `combine_direct`, `skip_dead`, `mrt_trim`, `details_cull` and `sun_frustum`. Defaults are in `ogsr_engine/Layers/xrRender/xrRender_console.cpp:99-105`. Registration is at `:1023-1029`. They are documented in `.github/PIP_DLSSG.md`.
- The intended player-visible result is the same scope image at lower PiP cost. Human visual acceptance remains open.
- Developer-facing additions: the `pip_bench` console command with static and replay modes, the Tracy PiP sub-zones, `run_scope_bench.ps1`, `compare_scope_bench.ps1`, and the ImmersionReplay-based paired harness (`run_replay.ps1`, `run_scope_pair.ps1`, `analyze.py`, `lens_bench.py`).

## Evidence: measured phases

The [report](https://github.com/MaartenVaanThomm/OGSR-Engine-Dlssg-Pip-scopes/blob/d023920dfb2d46fdd849715adb1f136cb0996006/docs/SCOPE_OPTIMIZATION_RESULTS.md) compares executables built at `766fd44fe` and `6c1fbddec` ([build hashes](https://github.com/MaartenVaanThomm/OGSR-Engine-Dlssg-Pip-scopes/blob/d023920dfb2d46fdd849715adb1f136cb0996006/docs/optimization/CHECKPOINT.md)). The baseline and final rows identify the report commits. The target was a 30% PiP frame-time reduction, from a 3.39 ms baseline to at most 2.37 ms, with unchanged visuals.

| Point | Commit | PiP cost (noise) | Notes |
|---|---|---:|---|
| Phase 1 baseline | `ff630c492` | 3.39 ms (0.151) | 155.2 FPS off, 101.7 on. Tracy 2.99 ms CPU / 3.76 ms GPU |
| Phase 4 bench 1 | `42f2faab5` | 3.09 ms (0.11) | `lens_bounds` never activated: 100% fallback on 6,866 PiP frames |
| Fix round 4 | `99a546fc0` | 1.36 ms (0.10) | First tight-path activation. Shadowed PiP lights 60 -> 13 |
| Fix round 5 | `ba378ed61` | 1.83 ms (0.26) | Chroma pad widened the rectangle |
| Fix round 6 | `721c1c8bf` | 1.36 ms (0.07) | Shader clamp. Rectangle 0.272 x 0.416 |
| Rounds 7-9 | `be5936cd4`..`5cb8930a5` | 1.81 ms (0.06) | Sphere envelope inflated the flat lens |
| Fix round 10 | `6c1fbddec` | 1.54 ms (0.22) | Slab envelope. Rectangle 0.300 x 0.467 |
| Final all-on | `66c353152` | 1.493 ms (0.322) | 56% below baseline. Threshold 0.473 ms |

The final run (`docs/SCOPE_OPTIMIZATION_RESULTS.md`) measured 120.3 aimed FPS and 84.9 1% lows, versus 101.7 / 75.5 at baseline. Tracy measured 1.951 ms CPU and 1.655 ms GPU. The stationary timing met the target. The PiP-off control also drifted from 155.2 to 146.6 FPS, which is why the paired on/off cost, not absolute FPS, is the primary metric.

Only the lens-bounds ablation exceeded its noise band. Disabling `lens_bounds` raised cost by 1.607 ms against a 0.461 ms threshold, including dependent work. Every other option was within its noise band. That does not prove those options have zero effect. `combine_direct` was the next largest (+0.176 ms cost, +0.273 ms scope GPU) and is worth repeating if finer attribution matters.

## Critical invariants

- **Check consumers before removing work.** Direct combine needs compatible targets and a tight frame without PiP SMAA or heat vision. Puddles can require the depth copy, and thermal modes can require heat output. Keep grass displacement margins and check sun-frustum plane capacity. See the [per-switch conditions](https://github.com/MaartenVaanThomm/OGSR-Engine-Dlssg-Pip-scopes/blob/d023920dfb2d46fdd849715adb1f136cb0996006/docs/optimization/SUMMARY.md#configuration) introduced with `fe1801e2f`.
- **Reset all seven switches between runs.** The game saved a disabled option on exit. Each ablation explicitly enabled the other six. Otherwise the next run could measure several changes together.
- **One lens registration source.** Every 3DSS lens is registered, eyecup or not, up to four PiP-sampling meshes (`ogsr_engine/Layers/xrRender/SkeletonX.cpp:2060-2062`). Missing registration was the root cause of the 100% fallback.
- **The tight path never widens the formula path.** It only runs on a settled frame with a valid, stable lens set, and every failure reason falls back conservatively: overflow, invalid fit, eyecup mismatch, no registration, behind camera, near plane, set change, unsteady, not allowed or rejected (`r2_R_calculate.cpp:462-469,561-571`). The cull tangents may only narrow the formula ones (`:710`).
- **Publish after write.** The clamp rectangle and readiness are published only after the scope target is written (`ogsr_engine/Layers/xrRenderPC_R4/r2_R_calculate.cpp:645-653,856-866`). A sentinel rectangle means clamp off (`Game/Resources_SoC_1.0006/gamedata/shaders/r3/pip_lens_clamp.h:18-20`).
- **Clamp the reticle's PiP samples on tight frames.** The three reticle pixel shaders include the helper (`3dss_reticle.ps:53`, `_pso.ps:54`, `_susat.ps:56`). Where clamp is active it samples linearly at level zero inside the rectangle (`pip_lens_clamp.h:32-41`). The earlier sampler could read outside the valid area. Round 6 is unsafe as a performance target.
- **Conservative geometric bounds.** The fit-time GS expansion is bounded on the CPU, the mesh-to-world stretch uses the Gershgorin bound of `A'A` (exact for rotations and uniform scale), and the final envelope is an in-plane disc plus measured half-thickness with a sphere fallback (`ogsr_engine/Include/pip_dlssg_math.h:245,671`, `SkeletonX.cpp:1260-1266,1285-1294`, `r2_R_calculate.cpp:516`).
- **Replay timing is repeatable.** The first non-flash frame consumes no script time regardless of flash length (`ogsr_engine/xrGame/ImmersionReplay.cpp:317-318`), and replay bench rows are counted only inside a segment, outside flash, with a matching render snapshot and a valid delta (`pip_dlssg_math.h:1404-1406`).
- **Paired runs share one save.** Both installs must hold the same save with identical SHA-256 before any launch (`tools/immersion_test/run_scope_pair.ps1:85-86`).

## Failed attempts and lessons

- **A gate that never opened.** The first `lens_bounds` implementation passed tests but fell back on every frame. Phase 4 bench 1 exposed it only by plotting the fallback reason. The cause was a missing generic-lens registration (`99a546fc0`). Plot every fallback reason before tuning the projection.
- **Over-wide margin.** Round 5's chroma pad was about 20 times too wide and cost 1.36 -> 1.83 ms (`ba378ed61`). Round 6 moved the proof to a shader clamp with the exact offset instead of trying to enumerate every shader read on the CPU (`721c1c8bf`).
- **Wrong shape for a flat lens.** The round 8 sphere envelope inflated a flat, face-on lens in depth (round 9: 1.81 ms). Round 10 replaced it with a slab (`6c1fbddec`).
- **Wrong matrix norm.** The first stretch bound used the Frobenius norm, which is 1.73 at identity and would have inflated every radius by 73%. It was replaced with the Gershgorin bound, which is 1 for a rotation (`5cb8930a5`).
- **Harness self-errors.** Counting the screenshot frame added about 0.13 ms and distorted 1% lows (`766fd44fe`). `-load` crashed at startup, so the bench uses `-start` (`2892d9b38`). Tracy CSV zone names can contain unquoted commas (`9f760a2b9`). An unfiltered `tracy-csvexport` produced 168 GB of events.
- **Lens detector false negatives.** The original whole-region variance check missed every broken frame in the archived PR #8 control. Median Laplacian plus persistence (`ddf8e1f68`) flagged 160 of 163 zoomed frames (`tools/immersion_test/README.md:115`). Later fixes preserved continuity across replay gaps (`bbe354806`) and linked flagged strips correctly (`d023920df`).
- **Replay edge cases.** Only aimed, counted PiP frames require `pip_ran` (`e13227123`), and the first non-flash frame's script-time handling was fixed so `fixed_dt` input is repeatable across frame rates (`16d2a8ded`).

## Measurement limits

- All performance numbers come from one stationary GA `test` save (AK-74 + PSO, village view, 2560x1440 DLAA), one machine and one graphics profile. Motion, other scopes, other locations, rain and reduced resolution are unmeasured for cost.
- Noise bands are large relative to individual ablations. Do not sum per-option deltas or infer zero effect from "within noise". A single batch cannot establish small effects or isolate interactions.
- CPU and GPU zone times overlap. Neither alone equals the frame-time penalty. Compare paired on/off cost, not absolute FPS, which drifts with scene and background load.
- Round 10's first run had slower PiP-off frames too, consistent with background GPU load. The final ablation re-measured it.
- Screenshot pairs differ in shrubs, haze, NPC positions and HUD text. Check within one session before attributing a difference to a switch.
- The [live validation](../../tools/immersion_test/README.md) used one recorded run per side for flick, walk and zoom. Background analysis overlapped some captures, and a walk repeat flagged 431 of 600 pairs because movement timing changes the scene even with identical input. It validates the harness, not a performance claim.
- The integration merge `4c97caca8` is outside the measured executable. The measured binaries were local builds. Their source revisions are reachable from the published optimization tip.

## Evidence versus plans

- **Evidence:** the bench table, the ablation, 103 passing unit tests at round 10 and 113 at the merged checkout, the replay harness checks, and the committed screenshots.
- **Plans, not results:** the expanded validation plan (`docs/optimization/EXPANDED_TEST_PLAN.md`, no expanded cases run), the research round (`RESEARCH_ROUND_PLAN.md`, not run), human visual acceptance, and the remaining issue #10 work. Paired launches (`d67b5956e`), save verification (`330540930`), image checks (`9f8050c6c`) and replay timing (`16d2a8ded`) are already present. See the [implementation summary](https://github.com/MaartenVaanThomm/OGSR-Engine-Dlssg-Pip-scopes/blob/d023920dfb2d46fdd849715adb1f136cb0996006/docs/optimization/SUMMARY.md) for the visual checklist.

## Next steps

1. Human visual A/B with `cfg_load pip_opt_off` / `pip_opt_on`, covering the watch list in `SUMMARY.md`: lens rim and edges on recoil, flicks, firing and reload, PSO/SUSAT/Specter lenses, thermal, tracers, puddles, grass at the edge, point-light and sun shadows.
2. Check the remaining issue #10 requirements against the committed tools and qualify the harness on the stationary control before expanding coverage.
3. Run the expanded matrix per `EXPANDED_TEST_PLAN.md`: all scopes, locations, movement routes, rain, interiors and aspect ratios, with paired video for correctness and timing measured separately.
4. Revisit the research round after visual acceptance, and only then consider the optional experiments (point-shadow removal, LOD bias, HOM reuse) that were deliberately left out.
