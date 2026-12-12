# Renderer research and R4 instrumentation: engineering history

By SubQ Savant 1.4 and GPT-6.3 Astra

The [branch map](../BRANCHES.md) separates offline analysis on `dx12-research` from live hooks on `dx12-r4-instrumentation`. At these pins R5 is a proposed native backend. No playable R5 build or measured game speedup is established.

## Renderer research: `9d07d8e4c..a96bdcd85`

Range `9d07d8e4c57587dfcabf8cb5cd09fb721c439f1c` (2026-12-12) to `a96bdcd855983379b181ab3e19d144207328020f` (2026-12-12), 63 commits, 88 files, 6,326 insertions. The base is the earlier D3D12/Vulkan assessment on `pip-dlssg`. The range continues on the separate `dx12-research` worktree described in `docs/DX12_CHECKPOINT.md`.

See `docs/DX12_CHECKPOINT.md:26-182` at `a96bdcd85` for the recorded tests and limitations.

1. **Planning and standalone baseline.** `c621d2526` planned parallel research. `7163407f3` added a D3D12 WARP clear smoke test with full RGBA8 readback. `69f703683` added a renderer validation oracle, `78e5c7410` a versioned fixture with two frames, three passes and absolute depth tolerance 1e-6, and `593a1cd3a` a typed replay decoder. `8f8c900e8` checkpointed the offline results and the DXBC probe (`tools/dx12_research/dxbc_probe.cpp`).
2. **Two backends against one oracle.** `88eace708` added the D3D11 WARP reference replay and `39269bce7` the indexed D3D12 replay. Both passed 32 repetitions with debug layers on WARP. A deliberately mutated fixture colour made both exit 1, so the test executables fail on mismatch rather than only on crashes.
3. **Fault coverage.** `ea793d2a2` and `02c8dfbf1` fixed missed target aliases and stale previous transforms. `ed0bb7bf3` fixed D3D12 targets and fence retirement. `53da5996a`, `ddcbfaa53` and `e52424b32` added fault tests for main-colour preservation after PiP and for fence retirement paths. `698bd4cc9` repeated the D3D12 replay on an RTX 3090 with the debug layer, 512 repetitions covering 1,024 frames and 3,072 passes.
4. **Offline evidence tools.** `cf1c86a43` added a run recorder, `0d653f2c3` draw-grouping export analysis, and `4c2ece41a`, `bb82827ee`, `a63804383` hardened transcript validation. `bb82827ee` found that a literal Ctrl+Z followed by invalid input returned a valid prefix with exit 0, and the rebuilt binary rejected it at line 3. `a63804383` fixed a Windows CRLF header comparison.
5. **Phase 1A measurement.** `07559bfd6` mapped the R4 critical path in `docs/renderer/PHASE_1A.md`. `4d776240e` added a Tracy containment audit that independently reproduced 212,461 Render invocations, of which 147,342 main and 64,883 PiP had all three markers. `25519aa94` added timing distributions. The slowest 405 PiP views averaged 0.807 ms more than the set, with lights contributing 0.268 ms and the gap 0.223 ms. `5167622aa` validated intervals, with an independent check of 212,225 durations. `fc425b119` added cross-view overlap analysis.
6. **Progress tracking and documentation.** `d883243ed` through `36aa4c77e` added the dashboard and Pages publication. `f9bf61f77` requires model attribution in renderer documents. `a6a52d2ab` named the native renderer R5.

The distinction that matters: the replay and fault results are measured on WARP and on hardware for a synthetic fixture. The 8,095-view interval analysis is measured from historical captures but cannot establish a cause. The `docs/DX12_PROGRESS.md` tracker marks Phase 1A at two of four milestones and the whole project at 10 of 32.

For regression tests, a test executable must exit nonzero with a located mismatch, never just crash. D3D11 needs the debug layer. D3D12 uses one retirement helper (`native12/fence_wait.h`) in smoke and replay. Pending work without confirmed device removal exits fatally.

Next checks: align the capture windows with counted replay frames, measure instrumentation overhead against a matched control, and qualify the stationary D3D11 A/A control before any performance claim.

## R4 capture instrumentation: `d023920df..7b50906f0`

Range `d023920dfb2d46fdd849715adb1f136cb0996006` (the optimization branch head) to `7b50906f0a731dc5aee72a90d91f85c291dc6811` (2026-12-12), 12 commits, 20 files, 1,179 insertions. The owner authorized provisional R4 hooks while PiP visual acceptance was still pending, and the work was kept off the optimization checkout.

Engine hooks are opt-in: `-r4_capture` with an optional `-r4_capture_pip_window`, and a separate `-r4_draw_capture`. `r4_capture.cpp` records query timestamps around GPU zones and depth copies. `r4_draw_capture.cpp` records priority-zero opaque submissions. `r__dsgraph_render.cpp` and the backend runtime gained the call-site hooks, and `r4.cpp`/`r4_R_render.cpp` gained the session and marker wiring. A standalone WARP harness (`tools/renderer_research/adapter_test/`) exercises the window without the game.

Both single-run captures occurred during warm-up (`docs/R4_CAPTURE.md:47-71` at `7b50906f0`).

- Query window: 256 paired frames, 768 main depth copies, 256 PiP copies skipped, no pending results or invalid timestamps, and all six benchmark segments completed afterwards. The window ended before the first counted segment, so the timings do not cover counted frames.
- Draw replay: 1,508 priority-zero calls across four scopes, 879 eligible static draws and 629 fallbacks. Of 215 eligible PiP draws, 214 matched main draws. The resulting 487 groups are diagnostic estimates, since the state keys omit some pipeline state.

`7b50906f0` is a documentation fix, not a measurement. The recorded replay used LF per line and CRLF after the final quit, and Git normalized the stored file to LF (SHA-256 `EDFFA3E3...82B31A`). A byte-identical rerun needs the original endings restored (`docs/R4_CAPTURE.md`).

Limits stated in the docs: the copy hook counts issued calls and cannot detect an omitted hook site, and the draw backend counts after early exits so a bypassed submission site is invisible. Timing and draw capture conflict because serializing the draw log perturbs timing.

The [local follow-ups](../BRANCHES.md#local-work-and-duplicates) added alignment and validation after these pins. Verify the counted window, measure hook overhead against a matched control and repeat on the accepted PiP revision once visual acceptance closes.
