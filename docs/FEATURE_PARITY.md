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
| Sending webcam video | No camera capture implementation was found in the current capture source tree. Go Live source selection handles screen/window sources; the upstream README explicitly lists camera sending as missing. | P0 | Implement camera device discovery, capture, format conversion, encoder input, voice signaling and DAVE-protected transmission. Validate device hot-plug and camera permission failures. |
| Middle-click autoscroll | No autoscroll mode or pointer-velocity scroll controller was found in the chat scrolling path. Existing wheel and scrollbar scrolling are present. | P1 | Add a middle-button anchor mode to the message viewport, with direction/speed based on pointer distance from the anchor; cancel on click, Escape, focus loss or capture loss. |
| Friends page on startup | Client preferences contain `start_minimized` but no obvious persisted startup-destination preference. Upstream parity issue #33 reports that the client restores the last DM instead of opening Friends. | P2 | Trace startup navigation restoration and add an explicit, backward-compatible preference if the behavior is still present. |
| Mouse 4 / Mouse 5 keybinds | Platform pointer translation recognizes back/forward buttons, and key labels include Mouse 4/5. The keybind recorder path is keyboard-event oriented, so end-to-end binding is not established. | P1 | Trace pointer events into the shortcut recorder and add tests for capture, persistence, conflict detection and dispatch. |
| Profile decoration visibility control | Profile data and rendering include decoration fields. The upstream parity issue #34 describes a missing decoration display/toggle, but the precise expected behavior is ambiguous. | P2 | Compare the profile popout and editor against Discord; distinguish missing rendering from a missing user preference before changing code. |
| Plugin API coverage | Upstream documents missing plugin APIs for on-demand Discord fetches and the voice panel. | P2 | Review the public SDK and permission model; design narrowly scoped, user-approved APIs rather than exposing credentials or unrestricted REST access. |

### Camera transmission: implementation direction

Discord's current desktop video-call documentation describes camera selection and test preview, enabling/disabling video in DMs and server voice channels, and simultaneous camera video plus screen sharing ([official Video Calls guide](https://support.discord.com/hc/en-us/articles/360041721052-Video-Calls)). The first parity milestone should cover camera selection, local preview, camera on/off, DM/server calls and concurrent Go Live. Video backgrounds can follow as a separate milestone.

The existing fork already has reusable parts of the outbound video stack: voice video codec negotiation in `include/maicord/protocol/voice/video_signaling.hpp`, Go Live capture/encode/send code in `src/app/voice/go_live*.cpp`, RTP packetization and feedback in `src/app/voice/go_live_send.cpp`, and the DAVE-protected voice media path. Do not build a second codec/RTP stack until the existing path is proven unsuitable.

The capture abstraction is the missing seam:

- **Windows:** evaluate Media Foundation device enumeration and Source Reader capture. Microsoft documents `MFEnumDeviceSources` / `IMFActivate` and `IMFSourceReader` for camera capture ([capture overview](https://learn.microsoft.com/en-us/windows/win32/medfound/audio-video-capture-in-media-foundation), [Source Reader](https://learn.microsoft.com/en-us/windows/win32/medfound/processing-media-data-with-the-source-reader)). Keep frames in GPU textures where possible to avoid a CPU readback before the existing encoder.
- **Linux:** reuse the existing PipeWire loading/ABI infrastructure, but add camera-node discovery and a video `pw_stream` capture path. PipeWire documents `PW_DIRECTION_INPUT` streams for consuming/capturing from a source and video stream examples ([Streams](https://docs.pipewire.org/page_streams.html), [stream API](https://pipewire.pages.freedesktop.org/pipewire/group__pw__stream.html)). Confirm portal/privacy requirements and device permissions before finalizing the UX.

The capture abstraction should expose camera devices and frames independently of screen/window capture. Avoid forcing camera devices into `CaptureSourceKind`, whose current semantics and picker are specifically for Go Live screen/window selection.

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

1. **Camera transmission** — largest user-visible functional gap; first perform a focused architecture/compatibility study of capture APIs, video codecs, voice signaling and DAVE.
2. **Middle-click autoscroll** — small, self-contained desktop interaction improvement.
3. **Mouse 4 / Mouse 5 bindings** — complete the already partially present input plumbing.
4. **Friends-on-startup preference** — low-risk navigation preference, after confirming current startup behavior.
5. **Plugin API expansion** — design and threat-model first; implement only the smallest useful capability set.
6. **Profile decoration behavior** — resolve the ambiguous requirement through UI comparison before coding.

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
