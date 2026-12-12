# Immersion feel, tooling and CI documents: engineering history

By SubQ Savant 1.4 and GPT-6.3 Astra

These four [branches](../BRANCHES.md) diverge at different points. Use their individual bases when reviewing patches.

## Scope axis and the PiP pupil: `7c2088bc5..55627a7f7`

The base `7c2088bc5` reached `pip-dlssg` in merge `16a7b5485`. The eight subsequent scope-axis commits are absent from integration at `9d07d8e4c`.

The first commit, `b4de0948f`, added `g_immersion_shot_axis` (default 0, unchanged behaviour). With 1, hip fire leaves along the visible barrel, aiming turns the screen centre by the current sway, and PiP lenses shift their image by the exported `s3ds_pip_axis`. The pure maths (`RotateByArc`, `PipHalfTan`, `ScopeAxisOffsets`) sits in `ogsr_engine/Include/pip_dlssg_math.h` at `:145`, `:167` and `:182`, with seven tests in `tests/test_shot_axis.cpp`. The export is written from `ogsr_engine/xrGame/Actor.cpp:793` (`PipScope_UpdateAxis`) and called at `:946` after the HUD update, so the sway it reads is the drawn one.

Subsequent commits rebuilt the exit-pupil shadow three times. `b13e051b6` replaced the tube rings with an exit-pupil eyebox and removed the always-off S3DSS glass reflection. `781842fe6` found the eyebox gave a large crescent over a fixed image and changed to a tube model where the image and reticle slide inside the glass. `bda42e64e` removed the camera-turn and head-speed shift so only eye-to-glass geometry moves the image, and introduced `kTubeDefaultRestRadii = 13.8` for the first aim. `d4862920f` then made rest a learnt value (1.2 s at full aim) and added a springy per-shot kick.

`55627a7f7` reversed the learning. `CHudItem::UpdateHudAdditional` now builds the HUD transform with the last aim's offsets at their target and exports the eye as `s3ds_pip_rest` (`ogsr_engine/xrGame/HudItem.cpp:1246,1291-1296`). `SkeletonX.cpp:1316-1317` reads it and treats `w > 0.5` as valid. The commit message states the gain: every aim, including the first after a game start, is the same for every scope, and VAL/PSO no longer stays dark on its first aim. That is the author's claim about behaviour. The tests check the pure Tube functions in `tests/test_pupil_tube.cpp`, not the in-game result.

The same range introduced separate ADS springs, `g_immersion_ads_stiffness` (default 1.14, PR #8's value) and `g_immersion_ads_damping` (default 0.40, where PR #8 used 0.69), declared at `ogsr_engine/xrGame/ImmersionMotion.cpp:36-37`. Hip turn returned to the PR #8 amount with a soft share on slow turns (`:34-35`). `8f445234e` is a one-line test fix that turned a runtime `CHECK` on `kTubeDefaultRestRadii` into a `static_assert` to silence MSVC C4127.

The final design derives rest from geometry on each aim. Check the first and repeated aim separately with both axis settings (`ogsr_engine/xrGame/console_commands.cpp:1842,1848-1849`). Run `ads_transition` on a clean install and compare the first aim after startup for several scope models against a repeated aim.

## Attachment quick menu: `69fa076e2..0c3ccfb9b`

`69fa076e2d58957c8d66a66cac7e0e6c3b20a289` is the merge of PR #3 and the parent of the single commit `0c3ccfb9b24190c51b30f96f315593b43ecdfd1c` ("added weapon attachement quick menu"). The commit touches 56 files with 26,726 insertions and 29 deletions, but most of that is authoring material: backups, release packages, install and update PowerShell scripts, and duplicated `wpn_attach_menu.script` versions. The engine change itself is 6 files and 268 insertions.

Implemented engine side:

- `CUIDialogWnd` gained `m_bAllowMovement` and `m_bWeaponInspectPose`, `StopAnyMove()` now returns `!m_bAllowMovement`, and the fields are exposed to Lua (`ogsr_engine/xrGame/ui/UIDialogWnd.h:24,43-45`, `UIWindow_script.cpp`). While a menu allows movement, only movement actions reach the player, and the dialog consumes mouse button events (`UIDialogWnd.cpp`, `is_dialog_movement_action`).
- `player_hud.cpp` added `GetHudAttachAnchorScreen`, which projects a weapon point (muzzle, mid-barrel, receiver) through the HUD projection and returns a screen position for the menu (`:28`, projection at `:111`). It also added an inspect pose driven by `g_attach_pose_*` console variables (`console_commands.cpp:1696-1705`) that rotates the weapon around a receiver pivot and optionally moves the left hand out of frame (`player_hud.cpp:1166`).
- `HudItem.cpp:759-761` suppresses the near-wall offset and rotation while the pose is active, and suppresses sprint animation during the pose.

The anchor converts normalized device coordinates to the same 1024 × 768 logical units as the UI (`ogsr_engine/xrGame/player_hud.cpp:111-112`, `ogsr_engine/xrGame/ui_base.h:3-4`, `ogsr_engine/xrGame/UICursor.cpp:85-86`). Check alignment at several aspect ratios before diagnosing scaling. Separate the packaged gamedata under `Releases/` from the engine patch and historical copies in `Backups/` when porting.

## CI coverage and the reflection study: `7613f9352` and `d2af0c895`

Each tip is two commits beyond `eddd7faef`. `eddd7faef..7613f9352` is `0e40d91ff` then `7613f9352`. `eddd7faef..d2af0c895` is `04c05d1d4` then `d2af0c895`.

`0e40d91ff` added `docs/CI_TEST_COVERAGE.md`, a proposal with baseline `eddd7faef`. It reports source-declared test counts, 35 on the default branch and 113 in the optimization snapshot, and inspects the last 30 workflow runs without running anything. `7613f9352` (2026-12-12, `[skip ci]`) replaced the optional hardware phase with a running-game and GPU test procedure: session setup, a runtime matrix (startup, motion, PiP image, temporal rendering, presentation paths, recovery, sustained load), evaluation of replay correctness, image quality, frame generation and performance, and reporting. Two points matter for regression work. Run the reference twice to estimate a noise floor per channel, and verify `check_scope_test_log.ps1` evidence rather than trusting an empty log. In run #53 a warning in `test_pupil_tube.cpp` failed the tests job while both engine jobs passed, which shows the jobs are independent.

`04c05d1d4` wrote `docs/HIP_SCOPE_REFLECTIONS.md`, a source-only feasibility study of hip glass reflections. Its decision: feasible for a broad moving highlight, with the main uncertainty being where the existing hip lens draw writes. It reasons from `r__dsgraph_build.cpp:223-275` that the hip lens takes the non-zoom branch and queues element 3, and warns that a shader-only change could blend into packed G-buffer data. It proposes a first gate: a GPU capture to identify the bound target and pixel history. No runtime appearance or timing was measured. `d2af0c895` added the byline of the actual author, GPT-6.3 Astra, and the `CLAUDE.md` rule that every AI-generated document carries a visible byline naming the exact model. `04c05d1d4` had no byline. Next check for the CI document: implement a stable aggregate required status before marking any check required.
