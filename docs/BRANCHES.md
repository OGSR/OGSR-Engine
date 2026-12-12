# Branch map for maintainers and agents

By GPT-6.3 Astra · 12 December 2026

Start with the [changelog](../CHANGELOG.md). Check `git rev-parse HEAD` before applying a conclusion to your checkout. Paths and line numbers in each history refer to its pinned revision. For example, read `git show 7b50906f0:docs/R4_CAPTURE.md` from any branch with that object. The working tree may contain later experiments.

## Published history

The snapshot covers all 11 branches on `origin` and four on `fork` at inventory time. Both remotes defaulted to `pip-dlssg` at different revisions. Each range means commits reachable from the tip excluding everything reachable from the base. Shared history appears in several ranges. Use `git diff BASE TIP` for the net change and `git log --reverse --topo-order BASE..TIP` for the sequence.

| Branch on origin | Base | Tip | Relationship and reading order |
|---|---|---|---|
| main | `034e05a79` | `9dd9337da` | [Upstream continuation](history/upstream.md), diverged from the fork |
| pip-dlssg | `034e05a79` | `9d07d8e4c` | [Integration history](history/pip-dlssg.md), includes #1, #2, #3 and #8 |
| pip-scope-profiling | `514d14498` | `2ebce1b11` | Merged at `69fa076e2`. [Original profile](history/pip-dlssg.md) |
| bodycam | `69fa076e2` | `7c2088bc5` | Merged at `16a7b5485`. [Motion and replay](history/pip-dlssg.md) |
| pip-scope-optimization | `16a7b5485` | `d023920df` | [Optimization](history/pip-scope-optimization.md) began at `2ebce1b11`, then merged #8 via `4c97caca8`. The comparison excludes imported work. |
| scope-axis | `7c2088bc5` | `55627a7f7` | [Motion experiment](history/experiments.md) on bodycam before the merge commit |
| quick-wpn-menu | `69fa076e2` | `0c3ccfb9b` | [UI experiment](history/experiments.md) on the profiling merge |
| docs/ci-coverage-report | `eddd7faef` | `7613f9352` | [CI proposal](history/experiments.md) |
| docs/hip-scope-reflections | `eddd7faef` | `d2af0c895` | [Glass study](history/experiments.md) |
| dx12-research | `9d07d8e4c` | `a96bdcd85` | [Standalone replay and analysis](history/renderer.md) |
| dx12-r4-instrumentation | `d023920df` | `7b50906f0` | [Live capture](history/renderer.md) on optimization. Imported selected research sources by copy at `83571ac8b`. |

On `fork`, `main` ends at `68fbac8a9` and `pip-dlssg` at `dfa1c7a90`. Both are ancestors of their namesakes on origin. `pip-dlssg-review-fixes` (`e013f225d..d1a7eb4ef`) and `scope-tests-swr` (`a70658e55..cdd73a8ef`) entered integration at `a70658e55` and `a54a96562` respectively. The two tags are `scopes` at `a70658e55` and `quick-weapon-menu` at `0c3ccfb9b`.

## Local work and duplicates

- `backup/scope-tests-swr-presquash` has two commits after `a70658e55`. Its tip `5e9309408` and the published squash `cdd73a8ef` have identical trees. Use the former to inspect review changes and the latter for builds.
- `harness-orig` adds three replay commits to the original bodycam implementation at `a7eec5bd5`. Its tip `7ab973b53` is useful for A/B work. The replay files match `0bbd7653f`, while the surrounding motion implementation differs. Compare the same scenario, save and frame clock before changing tuning.
- The local DX12 branches had advanced during inventory. `28604ea0b` and `093fa3200` align captures to a stationary marker and gate the hooks. `7299e2733` adds the corresponding offline validator. At that pin, `tools/renderer_research/timing/README.md` requires 400 counted stationary rows and a query window of 256 frames starting 64 frames after the marker. These commits alone establish no new measurement.
- Local `pip-dlssg` was at `eddd7faef`. `lunety-gamedata` and `pip-dlssg-review-fixes` both pointed to `d1a7eb4ef`. All five local `t3/*` review refs pointed to the same optimization checkpoint `b45daea8c`. Other local branches matched the published pins.

## Reproduce or extend the inventory

[tools/history.py](../tools/history.py) uses Python 3 and Git. Run from the repository root with full history. The default export contains **4,184 unique commits**, including 3,962 inherited from OGSR and 222 later commits. The optional local ranges add eight. Each JSON line contains the full SHA, parents, author date, subject and every selected range containing that commit. Subjects are historical metadata. Check the patch and final tree before treating one as current behavior.

```powershell
python tools/history.py --range pip-scope-optimization
python tools/history.py | Measure-Object
python tools/history.py --local | Measure-Object
```

For a new snapshot, compare `git ls-remote --heads origin` and `git ls-remote --heads fork` to the table. Fetch missing objects. Check each old tip with `git merge-base --is-ancestor OLD NEW`. If it fails, inspect the divergence with `git log --left-right --cherry-mark OLD...NEW` before carrying findings forward. Update the ranges, table, affected history and changelog together. Check the exported SHA set against `git rev-list` of the selected tips. Exclude stashes, unrelated refs, build outputs and uncommitted edits.
