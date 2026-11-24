# Working on MaiCord

Rules for agents and contributors. [CONTRIBUTING.md](CONTRIBUTING.md) has the detail (build, toolchain, test fakes, environment
overrides, per-system seams); each area's design notes are in the `README.md` beside its code.

## Build and test

`tools\build.ps1` (Windows PowerShell 5.1: `powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools\build.ps1`) and
`tools/build_linux.sh` (WSL: `wsl -d Ubuntu-Preview --cd <checkout> -- bash -l tools/build_linux.sh ...`) take the same options:

|Windows|Linux||
|---|---|---|
|`-Test`|`--test`|also build and run the suite|
|`-TestNames a,b`|`--test-names a,b`|only these tests; links the client only if one uses it|
|`-SkipClient`|`--skip-client`|tests use the client already built|
|`-KeepIntermediates`|`--keep-intermediates`|keep objects and `compile_commands.json`|
|`-SizeReport`|`--size-report`|the client's sections and largest code|
|`-LlvmBin DIR`|`--llvm-bin DIR`|another LLVM (default: the llvm-pe pin in `tools/llvm_toolchain.json`)|
|`-TestTimeoutScale N`|`--test-timeout-scale N`|multiply every test timeout|

- Windows builds only into the sibling `..\MaiCord-build\Release`: no other build trees, staging copies, QA directories or
  archives; delete unwanted output. If `MaiCord.exe` runs from it, add `-SkipClient` to `-Test`; never close someone's running
  client. `-TestHooks` replaces the shipping client there.
- Linux builds into `~/mc-build` on ext4, never under `/mnt` (`MAICORD_LINUX_SOURCE`/`MAICORD_LINUX_BUILD` select others; use
  your own on a shared machine). A checkout on a Windows mount is copied to `~/mc` first, only changed files when Windows
  PowerShell can list them (`tools/list_checkout_files.ps1`).
- Runs on one build directory wait for each other (Windows: mutex from `tools/build_lock_name.ps1`; Linux: `.lock` beside it);
  test runs wait machine-wide (`Local\MaiCordTestRun`, `~/.maicord-linux-test.lock`); `tools/build.ps1` starts its 20 s check
  after that wait.
- A run leaves only the client and its runtime assets (Windows: also the CMake cache in `cmake`). With `-KeepIntermediates`,
  `python tools/check_sources.py` parses changed files and every unit including a changed header without building (Windows);
  finish with a normal run.
- Every link audits the client (`tools/audit_image.py`). Linux `--test` and Windows `-TestHooks` builds define
  `MAICORD_TEST_HOOKS`: ship, package and measure size only from builds without them.
- CI builds with `MAICORD_REQUIRE_DEFLATE_CACHE=1`. After changing a shader, icon, flag or emoji table, build
  `maicord_update_deflate_cache` (Linux GLSL pack: `tools/build_gles_shader_pack.py` with `MAICORD_UPDATE_DEFLATE_CACHE=1`)
  and commit `tools/deflate_cache.txt`; check release candidates with the variable set.
- The suite finishes within 20 s. Tests assert outputs and counts (operations, allocations, bytes), never wall-clock times.
  Keep coverage when trimming.
- Linux integration runs are `tools/test_*.sh` (CI set: `tools/test_linux_integration.sh`). Validate workflow changes with
  `actionlint` and `zizmor`.
- Work on one system must not change the other's client (`python tools/compare_image.py OLD NEW`).

## Code rules

- Discord API, authentication, Gateway: consult [Userdoccers](https://docs.discord.food/) (MCP `https://docs.discord.food/mcp`:
  `search_docs`, `fetch_page`; pages via the sitemap), Discord's official docs and the local client research. Keep regression
  tests for request metadata, session lifetimes, rate limits and challenge handling.
- Freestanding C++23: no STL, CRT, exceptions or RTTI; use `include/maicord/core`. No unwind tables: no SEH, unhandled-exception
  filters or stack walks through MaiCord frames.
- `-nostdinc`: SDK, C library and compiler declarations (intrinsics too) live in `include/maicord/sys` and `core/win32_*.hpp`
  (Linux: `include/maicord/sys/linux`), declared exactly as the SDK and compiler declare them. Add what you use there; a
  generated conformance unit checks them each build.
- Compiler baseline: Haswell without AVX2 and FMA (`/arch:AVX2` or `-march=haswell`, `-mno-avx2 -mno-fma`); do not change it.
  AVX2 only in hand-written `MAICORD_HASWELL` functions (`include/maicord/sys/simd_haswell.hpp`), FMA only in
  `MAICORD_HASWELL_FMA` ones, with no other path: the minimum processor is Haswell. Each client's entry checks the processor
  first (`maicord/app/shell/processor_check.hpp`); code running before the check returns is `MAICORD_ANY_PROCESSOR`. FMA only
  where no output must keep exact rounding (never layout, hit tests or bit-pinned output), via the fmadd intrinsics, in a
  function starting with `#pragma clang fp contract(off)` so both systems fuse the same operations.
- Lossy decoders (Opus, JPEG, WebP/VP8, video) are held to high PSNR against their reference and the same look, not bit for
  bit; Opus float paths to libopus (RFC 8251 `opus_compare` plus a PSNR floor), not to their own PCM. A change that moves their
  output replaces the bit-exact pin with a PSNR floor against a reference decoder and says so. SILK and lossless formats (PNG,
  GIF, lossless WebP) stay bit-exact.
- UI colours, radii and spacing come from theme tokens (`include/maicord/ui/theme/tokens.inc`).
- An HLSL shader in `src/render/shaders` and its hand-written GLSL ES 3.10 twin in `src/render/shaders/gles` change in one
  commit; `tools/check_shader_twins.py --stamp <twin>` records the reviewed pair.
- Each client is at most 6,500,000 bytes (Linux stripped); report a change in either. `cmake/size_policy.cmake` is the one list
  of size-compiled sources.
- Performance and size work needs before/after numbers (`tools/perf/run_perf.ps1`: CPU, wakeups, allocations, memory; the
  client sizes). A change making a measured hot path more than 2% slower does not go in; keep only changes that pay.
- No test-only code in `src`: tests link fakes; a test-only switch goes through `test_hook()` (`core/test_hook.hpp`). User and
  operator environment overrides are documented in CONTRIBUTING.md.
- Handlers take `WindowEvent`s, never window messages; shared code calls `gpu_*` only and releases with `gpu_release`.
- Never ship Discord-owned assets (icons, sounds, illustrations, fonts) or copied client code; research stays in the
  git-ignored `Analysis/` and `docs/`. Name things by what they do, not after Discord or reverse-engineering artifacts.
- Never log tokens, passwords, signed URLs or message content.

## Linux rules

- One freestanding PIE with its own `_start`, raw syscalls, no CRT. `DT_NEEDED` is `libc.so.6` alone, symbol versions at most
  GLIBC_2.34, and the same bytes run on musl (`tools/retarget_libc.py`); `tools/audit_image.py [--libc musl]` enforces it. A new
  libc import must be defined by musl (else weak) and appear in the stubs, `ALLOWED_IMPORTS` and `tools/check_libc_abi.py`'s
  pins.
- Every other library is `dlopen`ed through `core/shared_library.hpp`: absent means unavailable, never a crash. A new `dlopen`ed
  function needs its table entry (no unused ones) and passes `tools/check_<library>_abi.py`.
- Kernel floor 6.1: use its interface unconditionally, no version probes or older-kernel alternatives; newer interfaces only
  for a real win, naming the kernel. File-system gaps (RENAME_NOREPLACE) are not kernel versions. The network loop is io_uring
  only: without it the client exits at startup naming the cause (containers need `--security-opt seccomp=unconfined`).
- Shared code reaches the system only through the seams (`include/maicord/os`, `platform`, `gpu/api.hpp`,
  `core/{virtual_memory,heap,data_path,module,resource,time,shared_library}.hpp`). Where systems differ, the Windows branch stays
  under `#if defined(_WIN32)` with the Linux one beside it. The Win32 value vocabulary (`Interlocked*`, SRW locks,
  `LONG`/`DWORD`/`HANDLE`, `WAIT_*`, `ERROR_*`) stays in shared code; behaviour has neutral names.
- Shown text naming the system goes through `MAICORD_OS_TEXT("Windows ...", "your desktop ...")`;
  `tools/check_linux_ui_text.py` fails when shown text names Windows on Linux.
- Each Linux test gets private `XDG_DATA_HOME`, `XDG_STATE_HOME`, `XDG_CACHE_HOME` and `MAICORD_SECRET_SERVICE=off`; opt-in
  integration tests need their script.
- The client identity is the host platform's official desktop client (`client_user_agent.hpp`); bump the Linux constants and
  `tests/app/account/client_identity.cpp` together.
- Packaging: application id `io.github.maj113.MaiCord`. `packaging/nfpm/nfpm.yaml` is the source of the dependency lists the
  other recipes repeat (`packaging/check_recipes.py`); `packaging/check.sh` and `check_artifacts.sh` are the gates. Only the
  tarball install (it carries `.maicord-portable`) and the glibc AppImage self-update; musl installs never do. Never write or
  submit a Flathub manifest (its policy refuses AI-generated manifests and AI-opened submissions).

## Build files and commits

- `CMakeLists.txt` includes `cmake/*.cmake`: libraries both systems build are in `libraries.cmake` (`windows:`/`linux:`
  prefixes mark one-system entries), the others in `windows_libraries.cmake` and `linux_libraries.cmake`; `src/app` and
  `src/ui` build for both.
- Update tests with every behaviour change and register them in `cmake/test_registry.cmake` (`ONLY WINDOWS`/`ONLY LINUX` for
  code one system builds). A test on the headless window lists `maicord_window_null` before `maicord_platform`.
- Imperative subject lines, one topic per commit.


## Multi-agent development and coordination

These rules apply to every human contributor and AI agent working in this repository. They supplement the technical rules above; they do not override them. If instructions conflict, follow the more restrictive safety/build rule and ask the project coordinator to resolve the conflict before editing.

### 1. Required startup checks

Before starting a non-trivial task:

1. Read this file completely, then read the relevant directory-level README/design notes and `CONTRIBUTING.md`.
2. Inspect the current default branch, relevant Issues, open PRs, recent commits, and active branches. Do not assume a task or branch is unused because another chat did not mention it.
3. Search for existing implementations, dependencies, tests, and upstream solutions before creating new infrastructure.
4. Record the task's goal, acceptance criteria, likely files, dependencies, risks, and validation plan.
5. Check whether another agent already owns the same files or behavior. If ownership overlaps, coordinate first; do not race-edit.

### 2. Task ownership and parallel work

- Every independently deliverable task must have a GitHub Issue, or be explicitly tracked as a subtask of an existing Issue. Include links to related Issues and PRs.
- Every task has exactly one **lead owner** responsible for implementation, tests, status reporting, and handoff. Other agents may review or perform explicitly scoped subtasks.
- Every concurrent implementation uses its own uniquely named branch, based on a recorded current base commit. Never have two agents commit to the same working branch concurrently.
- Before coding, the lead posts a task claim in the Issue: owner/agent, branch, base SHA, files or modules in scope, exclusions, dependencies, expected deliverables, and validation commands.
- Maintain a file/module ownership boundary. Two agents must not modify the same file concurrently unless the coordinator explicitly splits the work into non-overlapping sections and agrees on integration order.
- Prefer parallel tasks with disjoint files and clear interfaces. Shared headers, build configuration, generated files, registries, public interfaces, and central documentation are coordination-sensitive resources.
- One task owns each shared integration point. Dependent tasks wait for its interface/commit or use a documented contract; do not invent parallel incompatible APIs.
- Do not create duplicate fixes for an existing Issue/PR. If new evidence changes the scope, update the owning Issue and notify the coordinator.
- An agent that becomes blocked must stop conflicting work, report the exact blocker and evidence, and leave the branch in a reviewable state.

### 3. Branch and change isolation

- Use a branch name that identifies the task, for example `fix/issue-23-short-description`, `feature/stereo-monitor`, or `docs/agent-workflow`.
- Do not commit directly to `master` for task implementation. Use a PR for review and integration.
- Do not force-push, reset, rebase shared branches, overwrite another agent's commits, or discard unrecognized working-tree changes.
- Before every commit, inspect the diff and status. Stage only files owned by the task; never use broad staging when unrelated changes may exist.
- Keep commits small and single-purpose. Do not include generated artifacts or local build outputs unless the task explicitly requires them.
- If the base branch advances, inspect the incoming changes and coordinate a merge/rebase strategy. Never silently resolve semantic conflicts by choosing one side.
- Do not edit generated files manually when a generator is the source of truth. Regenerate them using the documented command.

### 4. Dependencies and integration order

- Mark tasks as `blocked-by`, `blocks`, or `independent` in the Issue and in handoff notes.
- Define interfaces and data contracts before parallel implementation of dependent components.
- The coordinator maintains the cross-task dependency map and decides integration order. A lead owner may not unilaterally change another task's scope or shared interface.
- Integrate the smallest coherent PR first. Rebase dependent branches only after the prerequisite change is available, then rerun affected tests.
- If two PRs overlap, pause one integration path and perform a joint conflict review. Do not merge merely because GitHub reports `mergeable: true`.
- After each merge, re-check dependent PRs, CI, and the default branch before proceeding.

### 5. Required status and handoff format

Every agent reports meaningful progress in the task Issue and to the coordinator using this structure:

```text
TASK: #<issue> — <short title>
STATUS: planned | in_progress | blocked | review | done
OWNER: <agent/chat>
BRANCH: <branch> @ <base SHA>
SCOPE: <files/modules owned>
DEPENDENCIES: <issues/PRs or none>
CHANGES: <commits and concrete behavior changed>
TESTS: <commands and pass/fail results>
CI: <run URL and actual conclusion, or pending>
RISKS/BLOCKERS: <specific evidence or none>
NEXT: <single next action>
HANDOFF: <what the next agent/reviewer needs>
```

- Distinguish implemented, locally tested, CI-tested, manually verified, and released. They are not interchangeable.
- Report exact commit SHAs, PR/Issue links, workflow run URLs, test commands, and artifact links where applicable.
- Do not report "done" while tests or required CI are pending, a known blocker remains, or the acceptance criteria are unmet.
- A receiving agent acknowledges ownership and scope before modifying the handed-off files.

### 6. Review and merge gates

A PR is ready for review only when it has:
- A clear problem statement, scope, rationale, and linked Issue.
- A concise list of changed behavior and files, including compatibility implications.
- Regression tests for behavior changes and relevant test registration.
- Actual build/test results, CI run links, and known limitations.
- No unrelated changes, unresolved review threads, or unexplained generated-file changes.

Reviewers independently inspect the diff and test coverage; the author’s summary is not a substitute for review. Security findings must be traced to their actual source/sink and fixed or documented with evidence; do not suppress findings merely to obtain a green dashboard.

A successful CI run is necessary but not sufficient for merge. Verify the PR head SHA matches the tested commit, all required checks pass, review threads are resolved, the base is current, and the merge result will not invalidate dependent work. Merge only when the project owner/coordinator has authorized it under the current task instructions.

### 7. Platform and build policy

- **Current development priority: Windows.** Run the documented Windows build and relevant tests for implementation work.
- Do not spend CI capacity on Linux client builds during the current Windows-focused development phase unless the coordinator or user explicitly requests Linux validation, or a change specifically requires Linux-only validation.
- Linux-specific workflow/configuration changes still require appropriate static validation and targeted checks when requested; do not claim Linux runtime validation if it was not run.
- Use only the documented build directories, locks, scripts, and safety rules in the original Build and test section above. Never run competing builds in the same build tree or terminate a user's running client.
- Performance changes require before/after measurements under the existing performance policy. Do not claim an optimization based only on code inspection.

### 8. Coordinator responsibilities and authority

The project coordinator maintains the single source of truth for roadmap, task ownership, dependencies, blockers, integration order, and release readiness. The coordinator:
- Checks repository state rather than trusting status summaries.
- Prevents duplicate work and overlapping file ownership.
- Assigns independent tasks to separate agents/branches and sequences dependent work.
- Requests reviews, verifies CI and artifacts, and returns incomplete work for correction.
- Updates Issues and project memory when decisions or statuses materially change.
- Does not silently broaden task scope or override the repository's technical constraints.

Specialist agents own their implementation and evidence. They must promptly report material changes, blockers, and scope changes to the coordinator. If no coordinator is available, agents may continue only clearly independent work and must not make shared-interface or integration decisions.

### 9. Definition of done

A task is complete only when its acceptance criteria are met, its changes are committed on the task branch, the PR is reviewed and integrated when authorized, required Windows checks pass, dependent work is revalidated, and the Issue is updated with final commit/PR/CI evidence. Release completion additionally requires a verified release artifact and a working download link.