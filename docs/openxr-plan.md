# OpenXR / VR output: plan (draft for approval, 2026-12-15)

Status: **proposal only, no code written.** Origin: issue #23 (request for OpenXR on top of stereo 3D 1.23.0).
Test rig: the maintainer's early Quest 2 over Air Link (works, see memory `openxr-issue-23`). Known caveat: NVIDIA driver 621.47
triggers Meta's "Link may freeze" warning (fix would be a rollback to 591.86 or older; not done, needs the maintainer's OK).

## Where we start (measured by reading the code)

- The renderer already draws the game twice a frame, one off-axis camera per eye, into per-eye colour/depth/effect targets
  (`sdk/runtime/gpu/d3d12.cpp`: `kKeyRightEye`, `DrawStereoFrame`, `ApplyStereo`; shader shift `StereoX` in
  `sdk/runtime/gpu/shaders.cpp`; modes in `sdk/runtime/gpu/stereo.h`). `docs/STEREO_3D.md` describes it.
- `leiasr` is a precedent for an output that hands the two eye images to an outside runtime (`gpu/leiasr.h`), so an XR
  output fits the same slot in `DrawStereoFrame`.
- The game renders with a fixed sheared frustum and the game's own camera. Nothing reads a head pose.

## Levels (Architectural challenge, SOP §4)

1. **Local:** reuse the existing per-eye targets; copy each into an OpenXR swapchain image (GPU copy, no readback).
2. **Subsystem:** show the pair in a headset as a **floating screen** (OpenXR quad layer, one image per eye). Cheap and
   comfortable, because the runtime does the head-relative placement and reprojection.
3. **Architecture:** true VR: head pose drives the in-game camera, projection layer with per-eye FOV, HUD placed in the
   cockpit, controller aiming. Needs the game's view matrix to be steerable, which is the unknown.

## Phases (each ends in something the maintainer can look at; each needs approval to start)

| Phase | What you would see | Scope | Main risk |
|---|---|---|---|
| 0. Survey (no code) | a table in `docs/research.md` | Known-blockers survey: open-source flat-to-VR injectors and other D3D12 OpenXR integrations (licences read from the licence file), Quest Link / Virtual Desktop OpenXR behaviour | none |
| 1. Cinema mode | the game on a big floating screen in the Quest, with real depth per eye, no head control | new setting `stereo_mode = "openxr"`, OpenXR loader loaded at run time (no hard dependency), D3D12 graphics binding (`XR_KHR_D3D12_enable`), one swapchain per eye, copy from the eye targets, frame loop paced by `xrWaitFrame` | frame pacing vs the game's own present; Link freeze bug; per-eye resolution and sharpness |
| 2. Head look | turning your head turns the cockpit camera | read the head pose each frame and feed yaw/pitch into the game's camera/view matrix; reproject if the game's FPS < headset rate | the camera matrix is built by the console game code; may need hand-found hooks and a patch-table entry (never hand-edit generated code) |
| 3. Comfort + controls | HUD at a readable depth, menus on a panel, controller as a pad or aim | reuse HUD depth and anchor work from stereo 3D; map controller buttons to the existing pad path | motion comfort; the maintainer's own tolerance is the test |

Recommended stop points: after phase 1 (already worth releasing as "experimental VR cinema mode"), and again after a
feasibility check of phase 2 before committing to it.

## Constraints and rules that apply

- OpenXR SDK is Apache-2.0: fine to link or load; credit it in `THIRD_PARTY_NOTICES.md`. Load `openxr_loader.dll` at run time
  so the exe still starts without a headset.
- Windows only at first (Quest Link runtime); say so in the READMEs. Settings key + CLI flag + `recomplauncher.json` row in
  the same commit as the code (SOP §6).
- Review: Codex review is mandatory (renderer, timing, over ~150 lines). Fable only if a phase-2 design decision is
  disputed.
- Measurements before claims: log fps (median and 5th percentile), per-eye time and `xrWaitFrame` slack per run, and the
  build identity; test under strain (3D already costs about 2x GPU).
- Content rule: no game data or captures of generated code leave the machine; screenshots of the headset view are fine.
- Launch rules: every test run is announced (how many, how long, hands on or off the controller) and needs the
  maintainer's yes first. Recorded counts below are the caps.

## Proposed first test batch (phase 1, after code review)

1. Boot with `stereo_mode = openxr`, headset linked: counters show frames submitted equals frames drawn (1 run, 2 min, attract
   demo; hands off).
2. Same scene, 2D vs openxr vs `sbs`: fps median and 5th percentile (ABBA, 2 runs each, 2 min).
3. The maintainer's eye test in the headset: mission 1 and the menus (about 10 min, controller theirs).
Stop early if Link freezes twice (then the driver rollback becomes the first question).

## Questions for the maintainer

1. Approve phase 0 (the survey) now? It is reading only.
2. Approve phase 1 as the first build target (floating screen)? Phase 2 stays a separate decision after a feasibility check.
3. Allow rolling the NVIDIA driver back, only if the freeze bug blocks testing? (Not needed to start.)
4. Reply from the requester (headset model and link method) still pending on issue #23.

## Progress log

- 2026-12-15: phase 0 survey done (`docs/openxr-survey.md`), phase 1 design approved (`docs/openxr-phase1-design.md`).
  Phase 1 first cut written and **builds** (not committed, not reviewed, not run): `sdk/runtime/gpu/xr.h`, `xr.cpp`,
  headers in `sdk/runtime/third_party/openxr` (release-1.1.65), mode `openxr` in `stereo.h`/`settings.cpp`, hook in
  `gpu/d3d12.cpp` (`PublishToHeadset`, `ApplyStereo`), keys (Ctrl+F9 recentre), launcher row. `openxr_loader.dll` built from
  the same tag into scratch (`...\scratchpad\openxr-dl\build\src\loader`), copied beside `out\build\release\CrimsonSkies.exe`.
  Requester (toiletduk): Quest 2, Virtual Desktop + SteamVR, wants the plain flat viewpoint, no cockpit view.
- Next, in order: (1) first headset run: 1 run, about 2 min, dev build, settings.toml backed up and `stereo_mode = "openxr"`,
  user wears the headset in Link, check the log (`xr:` lines: runtime, frames, published, submitted) and the doubled-image
  risk on Link; (2) fixes; (3) Codex review loop; (4) test on SteamVR runtime; (5) manifest row, README, THIRD_PARTY_NOTICES,
  loader fetch pinned with SHA-256, VirusTotal on the loader; (6) reply on issue #23.
- Untested guesses to check first: swapchain format B8G8R8A8_UNORM_SRGB copy from UNORM; image state RENDER_TARGET at
  acquire; fence value `fence_value_ + 1`; quad facing/position maths; 16:9 eye views stretched onto the window.

## Progress log, 2026-12-16 (second session)

First headset tests on Quest 2 / Air Link / Meta runtime (8 runs). Phase 1 works: floating screen steady through
intro, menu, mission load and flight; depth 3 looks right.

Found and fixed (all in sdk, uncommitted):
1. Headset stayed black after the game's self-relaunch (every mission / menu change relaunches the exe).
   Cause: old and new process both held an OpenXR session; when the old process exited, Meta gave focus to Dash and the
   new session went FOCUSED -> VISIBLE -> SYNCHRONIZED (state 5->4->3), shouldRender false, zero layers.
   Fix: kernel::Relaunch passes XBE_RELAUNCH_PARENT; app::PreviousInstanceGone() (handover.cpp) gates xr::Create in
   ApplyStereo (xr_pending_); the old process calls xr::StopForExit() (clean RequestExitSession/EndSession/Destroy)
   before _Exit, which cut its exit from ~14 s to <1 s.
2. Empty frames from "newest picture finished?" check chasing a moving fence: now mailbox of 4 sets with seq numbers,
   the headset shows the newest FINISHED set, else re-submits the released swapchain images (never empty, never waits).
3. VR depth: new setting xr_separation (default 3; monitor default 25 is far too strong); Ctrl+F1/F2/F8, launcher row,
   manifest row and README row use the output in use.
Reviews: Fable and Codex consulted twice (agreed with the diagnoses); the final code has NOT had the Codex diff review yet.

Open: Codex review of the final diff; test on SteamVR runtime; second relaunch test (quit to menu) not seen in logs;
head-driven camera (Phase 2) is a separate decision; docs/STEREO_3D.md, THIRD_PARTY_NOTICES, loader fetch with SHA-256 and
bundling in the release, VirusTotal check; xr.cpp stats line is LOGR (fine); nothing committed.
