# Discord Feature Parity Audit

**Repository:** `vanya890/MaiCord`  
**Baseline branch:** `master`  
**Audit date:** 2026-11-24  
**Status:** preliminary static audit; runtime/UI validation is still required.

## Scope and method

This audit compares the current fork with the upstream MaiCord feature inventory and documented Discord desktop behavior. It uses the current repository tree and source files, the upstream MaiCord README and open `parity` issues, and Discord's current official Help Center / Developer documentation.

A source symbol or UI model is evidence that a capability exists in code, not proof that every user-visible path works. Items marked *partial* or *verify* must be exercised in the Windows client before being treated as resolved.

## Existing functional baseline

The inherited client is already broad. The upstream README documents:

- Text chat, Markdown, embeds, replies, forwards, pins, reactions, threads, forum posts, polls, stickers, emoji, GIFs, voice messages, search, inbox and slash-command interactions.
- Friends, DMs, message requests, profiles, account switching, MFA/QR sign-in, account settings and activity.
- Server administration, roles, permissions, moderation, onboarding, scheduled events, community features and server discovery.
- DAVE-encrypted voice, push-to-talk, soundboard, stages, Go Live screen/window sharing, and watching streams/cameras.
- Themes, GPU effects, native plugins, notifications, tray integration, spellcheck, accessibility, screen readers, streamer mode and keybinds.

The fork README additionally documents stereo microphone input, processed microphone monitoring, and more resilient media/CDN retries. Stereo microphone PR #1 is merged into this fork's `master`.

## Confirmed or strongly indicated gaps

| Area | Current finding | Priority | Evidence / next check |
|---|---|---:|---|
| Sending webcam video | Confirmed missing end-to-end: capture API exposes screens/windows only, and the main voice connection is explicitly documented as video-receive-only. Go Live sends a screen stream on a separate connection. | P0 | Architecture and acceptance criteria are recorded in [Issue #31](https://github.com/vanya890/MaiCord/issues/31). No source changes yet; coordinator review of DAVE ordering and capture integration remains required. |
| Middle-click autoscroll | Reapplied to the latest `master` in [PR #41](https://github.com/vanya890/MaiCord/pull/41); automated CI is running. Physical Windows interaction check and screenshot remain pending. | P1 | [PR #41](https://github.com/vanya890/MaiCord/pull/41) is Draft. Core tests passed; Windows Release, app tests and performance checks are still running. Manual Windows interaction check and screenshot remain pending. |
| Friends page on startup | Implemented as a default-on local preference with v10→v11 and v9 migration coverage; opting out retains saved-location restoration. | P2 | Current-master integration is [PR #40](https://github.com/vanya890/MaiCord/pull/40), Draft. The earlier PR #40 attempt passed Windows Release and core tests but failed two app-suite tests (`maicord_native_extensions_shard_1` and `maicord_core`). PR #40 reapplies the same feature on the latest `master`; its Windows build and performance checks are running. Manual restart verification remains pending. |
| Mouse 4 / Mouse 5 keybinds | Implemented and merged into `master`; Mouse 4/5 are valid standalone custom chords and foreground presses enter the existing custom/plugin dispatcher. | P1 | [PR #30](https://github.com/vanya890/MaiCord/pull/30) merged at `5ff9dd4a33556199ec4ea83963c36008f1db6b26`; Windows Release, core and app CI passed in [run 45410427198](https://github.com/vanya890/MaiCord/actions/runs/45410427198). Physical mouse verification remains a manual follow-up. |
| Profile decoration visibility control | Profile data and rendering include decoration fields. The upstream parity issue #34 describes a missing decoration display/toggle, but the precise expected behavior is ambiguous. | P2 | Compare the profile popout and editor against Discord; distinguish missing rendering from a missing user preference before changing code. |
| Plugin API coverage | Upstream documents missing plugin APIs for on-demand Discord fetches and the voice panel. | P2 | Review the public SDK and permission model; design narrowly scoped, user-approved APIs rather than exposing credentials or unrestricted REST access. |

### Camera transmission: implementation direction

Discord's desktop client supports camera selection and preview, video on/off in DMs and server voice channels, and camera video alongside screen sharing ([official Video Calls guide](https://support.discord.com/hc/en-us/articles/360041721052-Video-Calls)).

The current fork has a clear separation between receive and send:

- `src/app/voice/connection.cpp::prepare` documents the main voice connection as video-receive-only. Its Identify request asks for the camera/video stream type so it can receive remote cameras.
- Go Live opens a separate stream connection with the screen stream type. Its capture producer in `src/app/gateway/go_live_devices.cpp` and `src/app/gateway/go_live_stream.cpp` is screen/window-only.
- `include/maicord/platform/capture/screen_capture.hpp` and `src/platform/capture/README.md` define only screen/window capture.
- The main `VoiceConnection` already has video codec negotiation, `voice_connection_video` (op 12), and `voice_connection_dave_encrypt_video` APIs.
- `GoLiveSender` already implements RTP/RTCP packetization, pacing, retransmission and feedback for encoded video.
- `GpuStreamEncoder` explicitly states that any producer of `CaptureFrame` pictures, including a camera, can feed the same encoder. A second codec stack is unnecessary.

**Critical DAVE constraint:** Go Live's sender documents that audio and video frames share one DAVE sender nonce counter. The main-call camera sender must serialize video and microphone-audio encryption on the same voice worker; separate parallel DAVE encryption is unsafe.

Proposed Windows-first approach (tracked in [Issue #31](https://github.com/vanya890/MaiCord/issues/31)):

1. Add a camera-specific capture interface separate from `CaptureSourceKind`, which remains the screen/window picker contract.
2. Evaluate Media Foundation device enumeration (`MFEnumDeviceSources` / `IMFActivate`) and Source Reader capture. Follow the existing dynamic-load ABI pattern used by the Windows GPU encoder so the client keeps its no-static-Media-Foundation-import policy.
3. Prefer a D3D-compatible frame path through the Source Reader's D3D device manager. If a device only provides CPU buffers, measure a single CPU-to-GPU upload; never add a GPU-to-CPU readback.
4. Feed the existing `GpuStreamEncoder`, reuse `GoLiveSender`, and announce/send the camera stream on the main voice connection with the existing codec, RTP and DAVE APIs.
5. Add camera device selection, local preview, a camera toggle and a local video tile. Keep camera state independent from microphone mute and allow camera plus Go Live simultaneously.
6. Keep the capture seam portable for a later PipeWire camera-node backend. The current phase uses Windows builds/tests only.

Official API references: [Media Foundation capture](https://learn.microsoft.com/en-us/windows/win32/medfound/audio-video-capture-in-media-foundation), [Source Reader](https://learn.microsoft.com/en-us/windows/win32/medfound/processing-media-data-with-the-source-reader), [D3D device manager for Source Reader](https://learn.microsoft.com/en-us/windows/win32/medfound/mf-source-reader-d3d-manager).

## Existing feature that should not be duplicated

### System audio processing

The current fork already has a `voice_processing` preference:

- `include/maicord/app/voice/audio_settings.hpp`
- `src/app/voice/settings_binding.cpp`
- `src/platform/audio/voice_audio_capture.cpp`

On Windows, WASAPI selects communications processing when enabled and attempts a raw capture path when disabled, with a fallback when a driver does not support raw mode. On Linux, the PulseAudio capture implementation documents that communications processing is provided by the audio server/filter chain and the corresponding parameter is ignored.

Therefore upstream issue [#36](https://github.com/maj113/MaiCord/issues/36) must not be copied as a new Windows feature request for this fork. Linux behavior and cross-platform UI wording still deserve a separate review.

## Upstream parity backlog to monitor

These are upstream MaiCord issues, not automatically confirmed defects in this fork:

- [#35 Middle-click autoscroll](https://github.com/maj113/MaiCord/issues/35)
- [#25 Mouse 4 / Mouse 5 keybinds](https://github.com/maj113/MaiCord/issues/25)
- [#33 Open Friends on startup](https://github.com/maj113/MaiCord/issues/33)
- [#34 Profile decorations](https://github.com/maj113/MaiCord/issues/34)
- [#36 System audio processing](https://github.com/maj113/MaiCord/issues/36)

The fork must independently verify each item against its own current `master` before implementation. Upstream issue status and release versions can lag the code already merged into a fork.

## Platform scope

The inherited upstream client targets Windows and Linux/Wayland. macOS, mobile clients and Linux/X11 are not supported by the current platform architecture. These are large platform-porting projects, not ordinary feature-parity fixes, and should not displace Windows desktop feature work unless the product scope changes.

## Recommended implementation order

1. **Camera transmission** — largest user-visible functional gap; review the Issue #31 architecture, then implement capture, DAVE-serialized video send and UI in Windows-first stages.
2. **Middle-click autoscroll** — implementation is in current-master PR #41; finish automated CI and obtain the physical Windows interaction check before merge.
3. **Friends-on-startup preference** — implementation and migration tests are in PR #40; complete Windows CI and restart verification before merge.
4. **Plugin API expansion** — design and threat-model first; implement only the smallest useful capability set.
5. **Profile decoration behavior** — resolve the ambiguous requirement through UI comparison before coding. Mouse 4/5 is already merged and removed from the active backlog.

## Validation policy

- Treat the current repository source as the implementation truth; README and upstream issue text are discovery aids, not proof.
- Add regression tests for every behavior change.
- Preserve the native C++23 architecture, freestanding build constraints, Windows/Linux platform seams and existing size/performance policies in `AGENTS.md`.
- Do not copy Discord-owned client code or assets.
- Do not claim feature parity from static inspection alone; record the tested build, platform and result.
- For the current development phase, use Windows builds/tests as the fast feedback path and avoid unnecessary Linux client builds. Keep shared code and Linux seams intact.

## Sources

- [Fork README](https://github.com/vanya890/MaiCord/blob/master/README.md)
- [Upstream MaiCord README](https://github.com/maj113/MaiCord/blob/master/README.md)
- [Upstream parity issues](https://github.com/maj113/MaiCord/issues?q=is%3Aopen+label%3Aparity)
- [Discord Beginner's Guide](https://support.discord.com/hc/en-us/articles/360045138571-Beginner-s-Guide-to-Discord)
- [Discord Go Live and Screen Share](https://support.discord.com/hc/en-us/articles/360040816151-Go-Live-and-Screen-Share)
- [Discord Gateway documentation](https://github.com/discord/discord-api-docs/blob/main/developers/events/gateway.mdx)
- [Discord Voice connections and DAVE](https://github.com/discord/discord-api-docs/blob/main/developers/topics/voice-connections.mdx)
