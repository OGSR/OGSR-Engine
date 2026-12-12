# OGSR fork changelog

By GPT-6.3 Astra, with branch research by SubQ Savant 1.4 · 12 December 2026

Choose the branch your executable came from. The default branch is **`pip-dlssg`**. The optimization build, experimental controls and renderer prototypes have separate histories. These entries describe committed changes at the listed revisions. They do not establish which binaries were published.

[Branch map and exact comparison ranges](docs/BRANCHES.md) · [Player and mod settings](.github/PIP_DLSSG.md)

## Integrated in `pip-dlssg` through `9d07d8e4c`

| Milestone | What changed |
|---|---|
| PiP and frame generation · [#1](https://github.com/MaartenVaanThomm/OGSR-Engine-Dlssg-Pip-scopes/pull/1) · `a70658e55` · tag `scopes` | Compatible 3D scopes render a second view through the lens. Scripted dynamic zoom changes optical magnification. Added NVIDIA DLSS Frame Generation with frame pacing and a native D3D11 fallback on unsupported systems. |
| Scope testing · #2 · `a54a96562` | Added unit tests, installation and log checks, and a separate SWR test setup. |
| Profiling · #3 · `69fa076e2` | Added Tracy scope measurements and a visual report. The AMD FSR upgrade is a proposal. |
| Camera and HUD motion · #8 · `16a7b5485` | Added spring-based first-person motion. Reduced weapon sway remains visible in aimed PiP. Fixed excess camera roll, restored the intended tuning and added replay comparisons. |
| Renderer assessment · `9d07d8e4c` | Added D3D12 and Vulkan feasibility studies and probes. The scene renderer still uses D3D11. |

[Engineering history and regression notes](docs/history/pip-dlssg.md)

## Changes available on separate branches

### `pip-scope-optimization` · `d023920df`

Seven individually switchable optimizations reduce work in the second view. On one stationary GA save, the extra frame time for PiP fell from **3.39 to 1.493 ms**. The measured optimized build was `6c1fbddec`. Human visual acceptance remains open. The later replay tools compare motion, zoom and lens images across two installs.

[Optimization history](docs/history/pip-scope-optimization.md) · [Measurements and screenshots](https://github.com/MaartenVaanThomm/OGSR-Engine-Dlssg-Pip-scopes/blob/d023920dfb2d46fdd849715adb1f136cb0996006/docs/SCOPE_OPTIMIZATION_RESULTS.md)

### Gameplay experiments

- **`scope-axis` · `55627a7f7`** changes how the lens image, pupil shadow and HUD motion respond to aiming. The visible-axis behavior is optional. This branch builds on the bodycam work.
- **`quick-wpn-menu` · `0c3ccfb9b`** adds an attachment menu with a gamedata package and separate engine support for the HUD pose and movement. The tag `quick-weapon-menu` points here. Its base predates bodycam.

[Experiment history and compatibility](docs/history/experiments.md)

### Research and tooling

- **`dx12-research` · `a96bdcd85`** adds standalone D3D11 and D3D12 replays, validation and capture analysis. **`dx12-r4-instrumentation` · `7b50906f0`** adds opt-in capture to the optimization build. Initial captures cover warm-up. [Renderer evidence](docs/history/renderer.md)
- **`docs/ci-coverage-report` · `7613f9352`** proposes CI, replay and GPU checks. **`docs/hip-scope-reflections` · `d2af0c895`** investigates low-cost glass highlights. Both are studies. [Proposals](docs/history/experiments.md)

### `main` · `9dd9337da`

This line continued from upstream OGSR. It includes multiple quicksaves, PDA centering, inventory placement changes and renderer updates. Its tip has the same files as `68fbac8a9` after removal of the temporary renderer studies. [Upstream history and backport notes](docs/history/upstream.md)
