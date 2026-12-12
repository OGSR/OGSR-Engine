# PiP and DLSS-G on `pip-dlssg`: engineering history

By SubQ Savant 1.4 and GPT-6.3 Astra

The [integration branch](../BRANCHES.md) adds 54 commits across 134 files between `034e05a79` and `9d07d8e4c`. Read `git log --first-parent 034e05a79..9d07d8e4c` for the landing order. Use the complete graph for the review rounds.

## What landed

The first six commits (`ebec46a76` through `aad0bce16`) built the feature that names the branch. `ebec46a76` added the second scene pass through 3DSS lenses, the eyecup and exit-pupil shadow, and the D3D11-to-D3D12 bridge with NGX DLSS-G and a just-in-time pacer (`ogsr_engine/Layers/xrRenderDX10/dx11_dlssg_bridge.cpp`). `bcf3a66dc` added the r3 shaders, `s3dss.script` and the `pip_scopes.ltx` template. `019001670` is the first review round: native D3D11 fallback when frame generation is unsupported and `-forcedlssgbridge` is absent, fence failure logging, a 5 s drain timeout that ends in FATAL, feature-create retry backoff, a rate-limited ReShade ordering wait, and `SetMaximumFrameLatency(1)` only while the bridge is active. It also restricted PSO routing to `3dss_pso` lenses.

`4a23c1c7d` fixed a GA-specific defect. GA keeps the live scope zoom in `s3ds_param_2.w` and leaves the engine zoom factor at 1.0, so the PiP view rendered at the base FOV and the lens shader's digital zoom and parallax flipped the image at low zoom. The fix renders dynamic-zoom scope views at `2 × atan(tan(base FOV / 2) / zoom)` (`docs/ARCHITECTURE.md:156-159`) and marks the shaders with `s3ds_pip_params.y = 2` to skip digital zoom and parallax.

CI then hit Windows path limits twice. `8bd37bd01` enabled `core.longpaths` for the FidelityFX-SDK clone after two generated shader headers were silently skipped and the dx11 backend failed with C1083. `d1a7eb4ef` moved the build to a short `subst` drive because the checkout path still reached 263 characters.

## Tests, tooling and measurement

`cdd73a8ef` (merged as PR #2) added the standalone MSVC test suite under `tests/` and the scope-test scripts. Shared logic moved into `ogsr_engine/Include/pip_dlssg_math.h` so engine and tests call the same code. The same commit added `tools/prepare_scope_test.ps1`, `tools/setup_swr_test.ps1`, `tools/check_scope_test_log.ps1` and `docs/SCOPE_TEST_PLAN.md`. At `7c2088bc5` the tree has five test translation units plus the runner and headers, including pacing, PiP config, PiP FOV, Immersion replay and springs.

The profiling work (`6620eb971`, `fc5375c28`, `0e1f3b2a3`, merged as PR #3 at `69fa076e2`) added the Tracy PiP zones and `docs/SCOPE_PROFILING_REPORT.md`. The original trace contains 2,969 PiP frames and no PiP-off interval (`2ebce1b11`, `docs/SCOPE_PROFILING_REPORT.md:5-13`). The 1.699 ms CPU and 2.108 ms GPU means overlap. Use the [paired experiment](pip-scope-optimization.md) for the frame-time penalty. `2ebce1b11` then wrote `docs/AMD_FSR_UPGRADE_PLAN.md`, marked Planned, with the interop benchmark as the first gate and a native D3D12 renderer as the last question. That plan is a proposal and no FSR work is implemented in this range.

## The bodycam regression

The bodycam PR #8 starts at `a7eec5bd5` and merges at `16a7b5485`, after seven review-fix rounds, a replay harness and a documentation pass. `80e714d30` records the root causes in `docs/PR_TESTING.md`. A review fix faded PiP weapon sway to zero at full zoom although the author's specification defines that sway. Feel feedback was answered by re-tuning instead of measuring. Round 7 introduced a same-tick early return that skipped re-applying camera state, which the first A/B replay showed as roughly 3x more hip-fire camera roll. The first automated comparison also ran on an install carrying another branch's shaders and settings.

The fix in `29865de7c` advances the springs only once per tick and applies the current state on every call. Replaying the reference then gave zero RMS difference in hip-fire motion. Use elapsed time for derivatives and clamped time for the spring step. Preserve the separation between camera motion and HUD sway (`docs/ARCHITECTURE.md:232-240`).

For the next change, follow [the PR testing policy](../PR_TESTING.md). Put the specification in the repo, ship a replay scenario, A/B against a fixed reference after measuring noise, use one clean install per branch, and check `game.log` for `Unknown command` lines naming the fork's own commands (`docs/PR_TESTING.md:49-51` at `9d07d8e4c`). A later note at `7c2088bc5` explains that the CI archive's `gamedata\` is the fork's fresh-install resource set. Only the scope shaders must match the exe commit, and an existing `pip_scopes.ltx` holds tuned values and must be left alone (`docs/TESTING_CI_BUILDS.md:54-60`).

## Renderer research

Issue #7 spans `3a5c45614`, `eddd7faef` and `9d07d8e4c`. These commits add the D3D12 and Vulkan assessments, the renderer long-term strategy and reproducible probes under `tools/dx12_research/`, `tools/vulkan_research/` and `tools/renderer_research/`. `30a1d494b` added the byline rule to `CLAUDE.md`. The strategy document's recommendation is to start with a D3D11 pass and view redesign and to keep a native backend conditional. That is a recommendation, and the measurements it cites come from the separate optimization branch. See the [subsequent renderer experiments](renderer.md).

## Next checks

1. Run the scope test plan on both installs and record which rows were executed. The plan exists, and the range contains no evidence that every row ran.
2. Measure the mid-frame texture handoff before deciding on a production backend. The FSR plan leaves that cost open.
3. Keep the PR #8 replay gate in place for every change to sway, aim-in or the pupil shadow, and re-run it on a clean install.
