# OGSR lineage and the separate main branch

By GPT-6.3 Astra · 12 December 2026

The common ancestor of `origin/main` and `origin/pip-dlssg` in this [snapshot](../BRANCHES.md) is **`034e05a79`** (14 November 2026). Use that tree to identify fork changes. A direct diff against the later `main` also shows upstream changes in reverse. The histories below follow ancestry because author dates can precede the commit they landed on.

## Inherited behavior

The inherited line contains 3,962 commits back to `e966054bf` in June 2017. These milestones explain dependencies visible in later fork patches. For a full searchable list run `python tools/history.py --range upstream`.

| Period | Evidence and consequence |
|---|---|
| 2017–18 | The initial VS 2017 package work (`04ec48daa`, `86ba03e40`) and later compiler repairs (`1b191093b`) predate the current solution. For a historical build inspect that revision's project properties before selecting a toolset. |
| 2019–20 | OGSR already had 3D scope shaders (`e3ddfe399`), a depth-of-field exclusion (`4964930a5`) and camera effector exclusions (`df62d73ba`). Old references to 3D scopes alone do not establish that the fork's second scene pass ran. CI moved to GitHub Actions at `867ccd678`. |
| 2021–22 | The 64-bit compiler toolset switch (`5a7b01acb`) was reverted (`ed6208b76`) and retried (`a0a64f340`). Distinguish the compiler host from the executable's architecture. Multiple shader and particle databases (`e3359c48e`) and Screen Space Shaders work (`6f908a1c1`) make the loaded resources relevant to visual comparisons. |
| 2023–24 | DX10/DX11 preprocessor cleanup (`03c7d2aa9`, `17e691efe`) and the Tracy integration (`390642f90`) precede the fork. The later profiling branch adds scope-specific zones to that infrastructure. |
| 2025–26 | Static LuaJIT (`18cd8da3a`), DLSS SDK changes (`40d59fc2b`, `fd5bdbb6c`), FSR3 (`2f2598d2d`), quality presets (`758d63aa1`) and a loading-screen fix (`615918e32`) all predate the fork. At `034e05a79`, see `ogsr_engine/Layers/xrRender/xrRender_console.cpp:58,68,78` for the inherited quality and scope-scale state. Trace frame generation separately from upscaling. |

## Main after the split

The 48 commits through `9dd9337da` include 45 through `fork/main` at `68fbac8a9`, then three concerning issue #7. The following file references use `9dd9337da`.

- **Rendering.** `506c2d81e` gates the pre-HUD depth copy on queued scope geometry and the post-HUD copy on depth-of-field parameters (`ogsr_engine/Layers/xrRenderPC_R4/r4_R_render.cpp:412-426`). Their inputs differ. Before porting either guard to PiP, track which view populated the queue and which later pass reads the texture. A skip count alone cannot show visual correctness.
- **Profiling.** `6d7f4c4d9`, `d86f1a181` and `9b8c153b3` replace Tracy and add GPU zones. When comparing with the [fork profile](pip-dlssg.md), pin the exporter and confirm that the zone boundaries still match. Changes to presentation (`4a377cbde`) and frame limits (`e7d094e1e`) can affect frame times independently.
- **Game and UI.** `42c6c25b7` adds multiple quicksaves. The filename depends on the configured count (`ogsr_engine/xrGame/Level_input.cpp:201-204`), so match replay input by hash. `7163b045d` tries an item's other slots when the preferred one is unavailable (`ogsr_engine/xrGame/Inventory.cpp:200-211`). `143f84a81` and `680de60a1` distinguish first-open PDA centering from recentering on every open (`ogsr_engine/xrGame/ui/UIMapWnd.cpp:266`).
- **Research moved.** `2b69f4d66` and `eece0d352` added the D3D12 and Vulkan studies. `9dd9337da` removed them. Both endpoints of `git diff 68fbac8a9 9dd9337da` have tree `cf35dc332`. Continue from `3a5c45614` and `eddd7faef` on the integration line, then the [renderer history](renderer.md). Counting the studies twice would overstate what landed.
