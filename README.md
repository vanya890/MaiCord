# MaiCord — Enhanced Fork

<div align="center">

<img src=".github/assets/banner.svg" alt="MaiCord" width="100%">

**A community-maintained fork of [MaiCord](https://github.com/maj113/MaiCord), focused on stereo microphone input and more resilient media loading.**

[![Windows](https://img.shields.io/badge/platform-Windows-blue)](#platform-support)
[![Linux](https://img.shields.io/badge/platform-Linux-blue)](#platform-support)
[![License: MPL-2.0](https://img.shields.io/badge/license-MPL--2.0-brightgreen)](LICENSE)
[![CI](https://github.com/vanya890/MaiCord/actions/workflows/ci.yml/badge.svg?branch=master)](https://github.com/vanya890/MaiCord/actions/workflows/ci.yml)

</div>

> **Project identity:** The fork is currently published under the name **MaiCord — Enhanced Fork**. A distinct product name and visual identity have not been selected yet. The repository name and application branding may change later.

## About

This repository contains an independently maintained fork of **MaiCord**, the lightweight native Discord client originally created by **[maj113](https://github.com/maj113)**.

The project retains MaiCord's native client architecture and upstream functionality while adding a small set of targeted improvements:

| | Windows | Linux |
| --- | --- | --- |
| Download | 5.4 MB zip, portable | 5.4 MB tarball or 6.0 MB AppImage |
| Executable | one 6.18 MB EXE | one 6.24 MB program |
| On disk | the EXE plus its profile fonts and license notices, ~9 MB together | the same, ~9 MB together |
| Dependencies | only DLLs that ship with Windows | the C library, and what a desktop has: OpenSSL, Wayland, EGL and GLES |
| First frame | ~0.1 s | ~0.6 s (Mesa d3d12) to ~0.9 s (llvmpipe, software) |
| Idle | no CPU time measured over 20 s | the same: 0.00% CPU, under one wakeup a second |
| Memory at the login screen | 54 MB working set | ~165 MB resident, mostly the GPU driver's libraries; the program's own image and heap are ~13 MB |

Measured on one machine (Ryzen 7 5800X, Radeon RX 9070 XT): a Release build on Windows, and the Linux build in WSL2
under headless sway, each on a fresh profile at the signed-out screen, with the idle figures over 20 seconds. The
executable sizes are 0.9.0's, the downloads 0.8.0's, the Linux figures 0.7.0's, and the Windows startup, idle and memory
figures 0.6.6's. Other machines and drivers differ, Linux memory most of all.

## What this fork adds

### 🎙️ Stereo microphone input

The voice capture pipeline can capture and transmit two-channel audio instead of limiting microphone input to mono.

- A **Stereo Microphone** switch is available in **Voice & Video** settings.
- Supports 48 kHz PCM16 capture and two-channel Opus encoding.
- Windows capture uses WASAPI.
- Linux capture uses PulseAudio, including PipeWire's PulseAudio compatibility server.
- The selected audio endpoint is checked for a reported two-channel layout before stereo capture starts.
- Mono remains the default, and existing voice preference records remain compatible.
- The configured total Opus bitrate remains 64 kbit/s in either mode.

**Chat**
- Discord markdown, syntax-highlighted code blocks and
  [ANSI colored text](https://gist.github.com/kkrypt0nn/a02506f3712ff2d1c8ca7c9e0aed7c06)
- Rich embeds with image galleries, link previews, stickers and custom emoji
- Replies (with timestamps on the preview), forwards, pins, reactions, threads, forum posts and polls (create and vote)
- Role colors on mentions and in voice participant lists; display name styles (name fonts, effects and role gradients)
  where Discord shows them, with a switch in Settings > Accessibility
- Game mentions: type `@game` to search Discord's game catalogue; mentions show as chips with the game's icon and open
  its game profile (details, links and the friends playing it)
- Slash commands, including Discord's built-in ones, and app buttons, select menus, modals and Components V2 layouts
- Record and send voice messages
- Emoji, GIF and sticker picker that syncs your Discord favorites
- Paste screenshots straight from the clipboard; drag and drop files
- Image zoom: hold <kbd>Ctrl</kbd> over an image in chat, or hold the mouse button on an image in the viewer; scroll for
  the zoom, <kbd>Shift</kbd>+scroll for the lens size
- Search with `from:`, `in:`, `has:`, `mentions:` and `pinned:` filters, an inbox for mentions, and a Quick Switcher on
  <kbd>Ctrl</kbd>+<kbd>K</kbd>
- Tabs in the title bar (Settings > Appearance > Layout, off by default): pin channels and DMs, or choose *Open in new
  tab* on a picture, video, audio file or voice message (its context menu, an embed's, or the image viewer's toolbar) to
  give it a page of its own with a player. A video or track keeps playing, with sound, while you work in another tab;
  unread channels show a dot. <kbd>Ctrl</kbd>+<kbd>T</kbd> pins, <kbd>Ctrl</kbd>+<kbd>W</kbd> closes,
  <kbd>Ctrl</kbd>+<kbd>Tab</kbd> and <kbd>Ctrl</kbd>+<kbd>1</kbd> to <kbd>9</kbd> switch. Channel tabs come back after a
  restart; a version without tabs cannot read that file and starts with its last-channel memory empty
- Pinned DMs: right-click a DM or group DM and choose *Pin to top* to keep it at the top of the list, above a divider.
  Drag the pinned DMs, or use *Move up* and *Move down*, to change their order. The list stays on this computer and
  comes back after a restart. A version without pinned DMs cannot read that file and starts with its last-channel
  memory and tabs empty
- Connection status in the title bar: *Connecting…* with a spinner while MaiCord connects or reconnects, *Connected*
  for a moment when the connection comes back, and *Disconnected* with the countdown to the next try, or *Connection
  failed* once the retries stop. A short drop shows nothing, and screen readers hear each change

### 🎧 Processed microphone monitoring

**Servers**
- Server settings: profile with banner upload, Server Tag, roles and permissions, members, bans, audit log, emoji,
  stickers, soundboard and invites; join access (rules screening, join applications, Server Discovery), Community setup
  and overview, server templates, and integrations (command permissions, AutoMod, webhooks)
- Scheduled events, per-server profiles and privacy, and community onboarding: Channels & Roles with its questions and
  Browse Channels to follow channels and categories
- The Server Hub as a page: the server's banner, Most Game Time and Popular Games
- Server folders: opening one closes the others
- Hidden channels are listed with a lock and a summary of who can see them; nothing is fetched from them
- Announcement channels you cannot post in offer *Follow*: pick a channel of a server where you can manage webhooks,
  and the announcements post there too

- Uses the same capture, input gain, voice-processing settings, voice-activity / Push-to-Talk gate and Opus encoder as voice transmission.
- During a call, monitoring decodes the exact Opus payload after the local voice transport accepts it.
- Outside a call, it runs the same processing and Opus encode/decode path as a local microphone test, without sending anything to a channel.
- Mono is played in both ears; stereo preserves separate left and right channels.
- Playback uses the selected voice output device and a bounded non-blocking audio queue.
- The control is temporary and turns off when Voice & Video settings close.

**System integration**
- Native notifications, a tray icon and an unread badge: Windows toasts, the taskbar and the Win32 tray; on Linux the
  desktop portal or D-Bus, a StatusNotifier tray icon and the launcher badge
- Spellcheck and IME input through the Windows text services; Enchant and the Wayland text-input protocol
  on Linux
- Screen reader support through UI Automation on Windows and AT-SPI (Orca) on Linux
- Accessibility settings as in Discord: a live preview, UI density, text size in chat (messages, replies, embeds and the
  draft; the interface keeps its size), zoom level
  (<kbd>Ctrl</kbd>+<kbd>+</kbd>/<kbd>-</kbd>/<kbd>0</kbd>), saturation, role colour styles, always-underlined links,
  reduced motion that can follow the system, image descriptions (ALT) and the text-to-speech rate; `/tts` messages
  and "Speak all messages out loud" read through the system voice
- Streamer Mode: hides invite links and personal information, silences sounds and notifications, has its own keybind,
  can turn itself on while OBS or XSplit runs (opt-in), and on Windows keeps the window out of screen captures
- Custom keybinds in Settings > Keybinds, on keys or the middle and side mouse buttons
- The window opens where you closed it: size, place and maximized state (on Linux the size and maximized state)
- Signed automatic updates from GitHub releases (see [Install](#install) for what updates itself on Linux)

### 🖼️ More resilient image previews

The CDN media-loading path has been improved to recover from several transient transport failures instead of immediately giving up on an image preview.

The changes include:

- Bounded retries for transient DNS, connection, send and receive failures.
- Retry handling for prematurely truncated HTTP response bodies.
- A progress-based idle timeout to detect stalled transfers.
- A host-specific keep-alive cooldown after failures on reused CDN connections.
- Fresh TLS connections for retry attempts where connection reuse may be unreliable.
- Retry telemetry that records transport diagnostics without logging media URLs, credentials or content.

The retry policy is deliberately bounded: it allows at most two additional attempts, preserves the original request deadline and respects cancellation. Permanent HTTP, parsing and TLS validation errors are not blindly retried.

The changes were merged in [PR #3](https://github.com/vanya890/MaiCord/pull/3), [PR #4](https://github.com/vanya890/MaiCord/pull/4), [PR #5](https://github.com/vanya890/MaiCord/pull/5) and [PR #6](https://github.com/vanya890/MaiCord/pull/6).

**Real-world validation:** a Windows x64 build containing these changes was tested by the maintainer. Image previews rendered successfully in that test environment. This does not constitute a guarantee against every network failure, VPN configuration, packet-loss condition or DPI implementation.

## Upstream MaiCord

The foundation of this project is the original **[MaiCord repository](https://github.com/maj113/MaiCord)**.

MaiCord is a native Discord client written in C++ for Windows and Linux. It uses native graphics backends rather than Electron or an embedded browser engine.

The upstream project provides the underlying client functionality, including:

- Discord text chat, embeds, reactions, threads and media.
- Voice channels, end-to-end encryption (DAVE), screen sharing and video.
- Accounts, profiles, servers and accessibility features.
- Themes, background effects and native plugins.
- Windows and Linux desktop integration.

For the full description of inherited functionality, screenshots, system requirements and upstream design, see the [original MaiCord README](https://github.com/maj113/MaiCord#readme).

## Platform support

This fork follows the upstream platform architecture:

| Platform | Graphics and audio |
| --- | --- |
| Windows | Direct3D 11, WASAPI |
| Linux | Wayland / OpenGL ES, PulseAudio or PipeWire through PulseAudio compatibility |

The availability of particular features depends on the operating system, graphics drivers and audio endpoint.

## Build status and downloads

- **Source code:** this repository.
- **GitHub Actions:** [workflow runs](https://github.com/vanya890/MaiCord/actions).
- **Releases:** [releases page](https://github.com/vanya890/MaiCord/releases).

When no release is published, check the Actions page for available successful build artifacts. An Actions artifact is a CI build output, not necessarily a versioned release.

Build instructions and toolchain requirements are inherited from the [upstream project documentation](https://github.com/maj113/MaiCord#build).

## Development

The fork is maintained independently. Changes specific to this repository are developed and reviewed here, while upstream functionality and licensing notices are retained.

Useful project links:

- An x86-64 processor as on Windows (Intel Haswell, AMD Excavator or Zen, or newer), and Linux 6.1 or
  newer: the network loop runs on io_uring, so a system that disables it (`kernel.io_uring_disabled`, Docker's and
  Podman's default seccomp profile) is refused at startup with the cause named. Stock Ubuntu 22.04 and RHEL 9 kernels
  are older than 6.1
- glibc 2.34 or newer, or musl (Alpine, Void, Chimera). The release is checked in containers of Ubuntu 22.04, Debian 12,
  AlmaLinux 9, Fedora, Arch, NixOS, Alpine, Void and Chimera
- A Wayland compositor: there is no X11 backend. MaiCord draws its own title bar, so it needs no server-side
  decorations. It has been run on sway, Weston and KDE Plasma (KWin)
- A GPU driver with OpenGL ES 3.1 over EGL and image copies (Mesa, or NVIDIA)
- OpenSSL 3 or 4, libwayland, libxkbcommon and EGL/GLES; used when present: PulseAudio or PipeWire's Pulse server
  (sound), fontconfig, Enchant (spellcheck), libfido2 (security keys), VA-API, OpenH264 and dav1d (video),
  PipeWire (screen sharing), speech-dispatcher, and the desktop portals and a Secret Service (notifications, file
  dialogs, saved sign-ins)

When reporting a bug, include the operating system, build or commit, relevant logs, and steps to reproduce it. Do not attach passwords, authentication tokens or other secrets.

## Credits and attribution

**Windows** needs two Visual Studio 2026 Build Tools components, the MSVC x64 toolset and the Windows SDK (import
`.vsconfig` in the Visual Studio Installer; no IDE or developer shell) and Python 3.10+; the first build fetches its
pinned LLVM toolchain and compiles the build tool.

```bat
git clone https://github.com/maj113/MaiCord.git
cd MaiCord
tools\build.cmd
```

**Linux** needs Ubuntu 24.04+, Debian 13+ or similar (glibc 2.38; WSL2 works) with Python 3, git, curl and rsync; the
first build fetches its pinned LLVM toolchain, and `sh tools/build.sh --install` installs everything on Debian and
Ubuntu. Older systems build with a stock LLVM ([CONTRIBUTING.md](CONTRIBUTING.md#linux)).

```sh
git clone https://github.com/maj113/MaiCord.git
cd MaiCord
sh tools/build.sh
```

Add `-Test` (or `--test`) to build and run the test suite. Toolchain details, build outputs, tests and the project
layout are in [CONTRIBUTING.md](CONTRIBUTING.md#building-and-testing).

## FAQ

<details>
<summary><b>Is this allowed by Discord?</b></summary>

MaiCord is not made, endorsed or supported by Discord. Discord's [Terms of Service](https://discord.com/terms) (section 9,
*Restrictions on your use of Discord's services*) forbid "using any unauthorized software designed to modify the
services", and Discord has not authorized MaiCord. Using it may violate those terms and could put your account at risk.
It is your choice to make; if your account matters to you, weigh that first.

</details>

<details>
<summary><b>Is my token safe?</b></summary>

Your sign-ins stay on your computer. On Windows they are in `%LOCALAPPDATA%\MaiCord`, encrypted with Windows Data
Protection for your Windows account. On Linux they are in `~/.local/share/maicord`, encrypted with a key held by your
desktop's Secret Service keyring (or a private `0600` key file when there is none). MaiCord sends the token only to
Discord. Plugins get no function that exposes tokens, credentials or cookies, but they are native code, so only install
ones you trust. The code is all here to read, and updates are checked against a signature before they install.

</details>

<details>
<summary><b>Why not Electron?</b></summary>

The official desktop app is a web page running in a bundled browser. MaiCord draws its own interface on the GPU and
only redraws what changes, so it is one small program that starts fast and sits idle without using the CPU. See the
[measured numbers](#why-maicord).

</details>

<details>
<summary><b>Which features are missing?</b></summary>

- Sending camera video (you can share your screen, join voice and watch streams and cameras)
- macOS, phones, and X11 on Linux (it needs a Wayland session)
- A Windows installer (the zip is portable)
- More plugin APIs: on-demand Discord fetches and the voice panel
- Other Discord features, tracked in [issues](https://github.com/maj113/MaiCord/issues?q=is%3Aopen+label%3Aparity)

</details>

## Contributing

Bug reports, ideas and pull requests are welcome; please read [CONTRIBUTING.md](CONTRIBUTING.md) first. Report
security problems privately through
[GitHub security advisories](https://github.com/maj113/MaiCord/security/advisories/new).

## License

MaiCord and this fork use the **Mozilla Public License 2.0 (MPL-2.0)**. The original license text is preserved in [LICENSE](LICENSE). Third-party components and assets may have their own licenses; see the notices distributed in the repository.

## Disclaimer

This is an unofficial third-party Discord client and is **not affiliated with, endorsed by or supported by Discord Inc.** Discord and related marks are trademarks of Discord Inc.

Use of third-party clients may be subject to Discord's [Terms of Service](https://discord.com/terms). The software is provided as-is, without warranty. You are responsible for deciding whether and how to use it.
