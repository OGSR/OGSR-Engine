# CLAUDE.md — OGSR-Engine-Dlssg-Pip-scopes

Fork of the OGSR engine (S.T.A.L.K.E.R. Shadow of Chernobyl, C++/DX11), based on upstream OGSR main at commit `034e05a`, branch `pip-dlssg`. It adds:

1. true picture-in-picture 3D weapon scopes (second scene render through the scope lens, 3D eyecup, exit-pupil shadow);
2. NVIDIA DLSS Frame Generation via a D3D11 -> D3D12 bridge with a frame pacer.

## Project facts

- Solutions/projects: `Engine.sln`, engine code under `ogsr_engine/`, game resources under `Game/Resources_SoC_1.0006/gamedata/` (shaders `shaders/r3/3dss*`, `pip_*.h`, `scripts/s3dss.script`, `config/pip_scopes.ltx`).
- Build: VS 2022 (Community OK) with Desktop C++ workload, x64 + Release. Run `Update_Components.cmd` first (fetches pinned deps incl. the NVIDIA DLSS SDK into `3rd_party/Src/NVIDIA_DLSS`). Command line: `msbuild Engine.sln -m -nologo -v:m -p:Configuration=Release -p:Platform=x64 -nr:false` (see `build.bat`). When building from Git Bash, clear `NoDefaultCurrentDirectoryInExePath` first (as `build.bat` does) or shader compilation fails with error 9009. Never build in a cloud-synced folder (file locks break the build). `nvngx_dlss.dll` + `nvngx_dlssg.dll` must sit next to `bin_x64\xrEngine.exe` (copy from `3rd_party/Src/NVIDIA_DLSS/DLSS/lib/Windows_x86_64/rel/`).
- Do not modify `build.bat`, `build.log`, `mod/`, `bin_x64/`.
- Unit tests (no engine build, MSVC only): `tests\run_tests.cmd [filter]`; details in `docs/BUILDING_AND_TESTING.md` section 5. Pure logic shared with the engine lives in `ogsr_engine/Include/pip_dlssg_math.h` (std only); new testable logic goes there, with a test in `tests/`.

## Documentation

- [Branch changelog](CHANGELOG.md) and [engineering history](docs/BRANCHES.md) — start here for prior decisions, failed experiments and measured revisions. Check the pinned branch and commit before applying a finding to the current checkout.
- `.github/README.md` — fork box at the top (keep it accurate), then the untouched upstream OGSR README below it.
- `.github/PIP_DLSSG.md` — user-facing console commands, config keys, modding notes.
- `docs/ARCHITECTURE.md` — developer guide to the fork internals (DLSS-G bridge, PiP render path, eyecup/pupil, ImmersionMotion rules, file map), with `path:line` citations.
- `docs/MODDING.md` — step-by-step: adding PiP to a weapon.
- `docs/BUILDING_AND_TESTING.md` — build, test install, autostart flags, log lines.
- `docs/SCOPE_TEST_PLAN.md` — human in-game test scenarios; prepared with `tools\prepare_scope_test.ps1` (OGSR GA install) or `tools\setup_swr_test.ps1` (SWR install), checked with `tools\check_scope_test_log.ps1`.
- `docs/PR_TESTING.md` — what a pull request that changes in-game behaviour must test and report (spec, in-game replay A/B, clean install, human check).
- `tools/immersion_test/` — in-game replay autotests (`README.md`, `CONTRACT.md`); one install per branch with that branch's gamedata.

## Conventions

- Docs in English, plain and concise; tables for commands/config keys; no marketing language.
- Every AI-generated document must include a visible author byline naming the exact model that wrote it. Credit each contributing model on jointly authored documents and preserve existing author credits when revising them. A commit trailer alone does not count as a signature.
- Code comments are partly Polish/Russian — translate, don't quote.
- Verify console command names, defaults and ranges in `ogsr_engine/Layers/xrRender/xrRender_console.cpp` before documenting them; cite sources as `path:line`. If a fact cannot be verified from code or existing docs, write "unverified".
- Don't duplicate what `.github/PIP_DLSSG.md` already covers; link to it.
