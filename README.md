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

- **Stereo microphone input** for Discord voice calls.
- **More resilient image and media preview loading**, especially when CDN connections are interrupted or become unreliable.

This is a focused fork, not a rewrite of the original client. The original project, its author, and its license are credited below.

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

**Important:** stereo mode requests a two-channel input stream. It cannot guarantee that the physical microphone or its driver provides two independent signals. Some audio devices and virtual sources can duplicate a mono signal across both channels.

### 🎧 Processed microphone monitoring

The **Hear my microphone** control in **Voice & Video** plays back the processed outgoing audio rather than opening a second, raw microphone loopback.

- Uses the same capture, input gain, voice-processing settings, voice-activity / Push-to-Talk gate and Opus encoder as voice transmission.
- During a call, monitoring decodes the exact Opus payload after the local voice transport accepts it.
- Outside a call, it runs the same processing and Opus encode/decode path as a local microphone test, without sending anything to a channel.
- Mono is played in both ears; stereo preserves separate left and right channels.
- Playback uses the selected voice output device and a bounded non-blocking audio queue.
- The control is temporary and turns off when Voice & Video settings close.

The monitor represents the locally accepted outgoing Opus stream. It does not simulate remote network packet loss or the receiving user's playback hardware. Headphones are recommended to prevent acoustic feedback.

### 🎧 Processed microphone monitoring

The **Hear my microphone** control in **Voice & Video** plays back the processed outgoing audio rather than opening a second, raw microphone loopback.

- Uses the same capture, input gain, voice-processing settings, voice-activity / Push-to-Talk gate and Opus encoder as voice transmission.
- During a call, monitoring decodes the exact Opus payload after the local voice transport accepts it.
- Outside a call, it runs the same processing and Opus encode/decode path as a local microphone test, without sending anything to a channel.
- Mono is played in both ears; stereo preserves separate left and right channels.
- Playback uses the selected voice output device and a bounded non-blocking audio queue.
- The control is temporary and turns off when Voice & Video settings close.

The monitor represents the locally accepted outgoing Opus stream. It does not simulate remote network packet loss or the receiving user's playback hardware. Headphones are recommended to prevent acoustic feedback.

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

- [Source repository](https://github.com/vanya890/MaiCord)
- [Issues and bug reports](https://github.com/vanya890/MaiCord/issues)
- [Pull requests](https://github.com/vanya890/MaiCord/pulls)
- [Original upstream repository](https://github.com/maj113/MaiCord)

When reporting a bug, include the operating system, build or commit, relevant logs, and steps to reproduce it. Do not attach passwords, authentication tokens or other secrets.

## Credits and attribution

This project is a fork of **[MaiCord](https://github.com/maj113/MaiCord)**.

- **Original project and upstream author:** [maj113](https://github.com/maj113).
- **Original source repository:** https://github.com/maj113/MaiCord
- **Fork maintainer and additional modifications:** [vanya890](https://github.com/vanya890).
- **This fork:** https://github.com/vanya890/MaiCord

The original MaiCord code, design, assets and contributions remain credited to their respective authors. The stereo microphone and CDN media reliability changes described above are additional work maintained in this fork.

Please consult the repository's [LICENSE](LICENSE) and the license notices included with the source before redistributing modified builds.

## License

MaiCord and this fork use the **Mozilla Public License 2.0 (MPL-2.0)**. The original license text is preserved in [LICENSE](LICENSE). Third-party components and assets may have their own licenses; see the notices distributed in the repository.

## Disclaimer

This is an unofficial third-party Discord client and is **not affiliated with, endorsed by or supported by Discord Inc.** Discord and related marks are trademarks of Discord Inc.

Use of third-party clients may be subject to Discord's [Terms of Service](https://discord.com/terms). The software is provided as-is, without warranty. You are responsible for deciding whether and how to use it.
