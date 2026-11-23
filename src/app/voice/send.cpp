#include "maicord/app/voice/send.hpp"
#include "maicord/core/memory.hpp"
#include "maicord/core/time.hpp"
#include "maicord/core/scratch_pages.hpp"
#include "maicord/platform/crypto/random.hpp"

#include "maicord/core/interlocked.hpp"
#include "maicord/core/win32_kernel.hpp"
#include "maicord/core/win32_records.hpp"
#include "maicord/platform/window/global_keys.hpp"
#include "send_shared.hpp"

namespace maicord {
namespace {
bool key_down(u8 key) noexcept {
    return key && global_key_down(key);
}
void wake_worker(const VoiceSend& send) noexcept {
    // The queue publication before this check is a full barrier (s.write is interlocked), so a
    // worker that has cleared `pending` is guaranteed to see the new packet.
    if (send.loop && send.signal && !read_acquire(&send.signal->pending))
        network_signal_post(send.loop, send.signal, 1);
}
// Capture thread: every frame pacing releases goes through meter, gate,
// state machine and (for voice) the encoder, then into the queue.
void process(VoiceSend& send, u64 now_us) noexcept {
    auto& s = *send.shared;
    if (s.framer.count < kVoiceFrameSamples) {
        s.wake_us = 0;
        return;
    }
    const LONG64 word = read_acquire(&s.control);
    VoiceSendControl c;
    copy_bytes(&c, &word, sizeof(c));
    const bool down = c.mode == VoiceInputMode::push_to_talk && key_down(c.key);
    bool queued = false;
    u64 index = 0;
    const u32 frame_samples = kVoiceFrameSamples * (s.framer.channels ? s.framer.channels : 1);
    while (voice_framer_pop(&s.framer, now_us, {s.frame, frame_samples}, &index, &s.wake_us)) {
        voice_apply_gain({s.frame, frame_samples}, c.gain_percent);
        const u32 level = voice_level({s.frame, frame_samples});
        const bool active = voice_activity_update(&s.activity, level, c.sensitivity, c.automatic);
        const bool held = voice_push_to_talk_update(&s.push_to_talk, down, now_us, c.release_ms);
        const bool gate = c.mode == VoiceInputMode::push_to_talk ? held : active;
        const bool want = (c.send || (c.monitor && c.test_monitor)) && gate;
        const auto action = voice_transmit_next(&s.transmitter, want);
        write_release(&send.cells.level, static_cast<LONG>(level));
        write_release(&send.cells.threshold, s.activity.threshold);
        write_release(&send.cells.transmitting, s.transmitter.talking);
        write_release(&send.cells.announced, s.transmitter.announced);
        if (action == VoiceTransmitAction::idle)
            continue;
        const u32 write = static_cast<u32>(read_acquire(&s.write));
        if (write - static_cast<u32>(read_acquire(&s.read)) >= kVoiceSendQueue) {
            if (action == VoiceTransmitAction::start)
                voice_transmit_reset(&s.transmitter);
            else if (action == VoiceTransmitAction::tail_end)
                InterlockedExchange(&s.end_lost, 1);
            continue;
        }
        auto& packet = s.packets[write % kVoiceSendQueue];
        packet.frame = index;
        packet.action = action;
        packet.bytes = 0;
        packet.monitor_test = c.monitor && c.test_monitor;
        if (action == VoiceTransmitAction::start || action == VoiceTransmitAction::voice)
            packet.bytes = static_cast<u16>(opus_encode(&s.encoder, s.frame, packet.opus));
        else if (s.framer.channels == 2) {
            // Stereo silence must retain an Opus stereo TOC; the fixed three-byte mono silence frame is not enough.
            clear_bytes(s.frame, frame_samples * static_cast<u32>(sizeof(i16)));
            packet.bytes = static_cast<u16>(opus_encode(&s.encoder, s.frame, packet.opus));
        }
        if (!packet.bytes) {
            copy_bytes(packet.opus, kVoiceSilenceFrame, sizeof(kVoiceSilenceFrame));
            packet.bytes = sizeof(kVoiceSilenceFrame);
        }
        InterlockedExchange(&s.write, static_cast<LONG>(write + 1));
        queued = true;
    }
    if (queued)
        wake_worker(send);
}
constexpr u32 kVoiceMonitorSampleCapacity = 16 * 1024;
constexpr u32 kVoiceMonitorMaximumQueuedSamples = kVoiceFrameSamples * 2 * 5; // Bound latency to about 100 ms.
constexpr u32 kVoiceMonitorPrebufferSamples = kVoiceFrameSamples * 2 * 3; // 60 ms absorbs device/worker scheduling.
void monitor_render(void* context, Slice<i16> pcm, u64) noexcept {
    clear_bytes(pcm.data, pcm.count * sizeof(i16));
    auto& send = *static_cast<VoiceSend*>(context);
    auto* shared = send.shared;
    if (!shared || !pcm.data || !pcm.count)
        return;
    if (!read_acquire(&shared->monitor_enabled)) {
        write_release(&shared->monitor_read, read_acquire(&shared->monitor_write));
        return;
    }
    const u32 read = static_cast<u32>(read_acquire(&shared->monitor_read));
    const u32 write = static_cast<u32>(read_acquire(&shared->monitor_write));
    const u32 available = write - read;
    if (!shared->monitor_started) {
        if (available < kVoiceMonitorPrebufferSamples)
            return;
        shared->monitor_started = true;
    }
    const u32 count = minimum(pcm.count, available);
    for (u32 i = 0; i < count; ++i)
        pcm[i] = shared->monitor_samples[(read + i) & (kVoiceMonitorSampleCapacity - 1)];
    write_release(&shared->monitor_read, static_cast<LONG>(read + count));
    if (count < pcm.count)
        shared->monitor_started = false; // Rebuffer after an underrun instead of accumulating latency.
}
void monitor_enqueue(VoiceSendShared& shared, ConstSlice<i16> pcm, u32 frames, u8 channels) noexcept {
    const u32 count = frames * 2;
    if (!frames || !pcm.data || (channels != 1 && channels != 2))
        return;
    const u32 read = static_cast<u32>(read_acquire(&shared.monitor_read));
    const u32 write = static_cast<u32>(read_acquire(&shared.monitor_write));
    if (count > kVoiceMonitorMaximumQueuedSamples - minimum(write - read, kVoiceMonitorMaximumQueuedSamples))
        return; // Drop a whole frame rather than block or build unbounded monitoring latency.
    for (u32 i = 0; i < frames; ++i) {
        const i16 left = pcm[i * channels];
        const i16 right = channels == 2 ? pcm[i * 2 + 1] : left;
        shared.monitor_samples[(write + i * 2) & (kVoiceMonitorSampleCapacity - 1)] = left;
        shared.monitor_samples[(write + i * 2 + 1) & (kVoiceMonitorSampleCapacity - 1)] = right;
    }
    write_release(&shared.monitor_write, static_cast<LONG>(write + count));
}
void monitor_decode_enqueue(VoiceSendShared& shared, const VoiceSendPacket& packet, bool test_mode) noexcept {
    if (!shared.monitor_decoder_active || shared.monitor_decoder_test_mode != test_mode) {
        opus_decoder_start(&shared.monitor_decoder, shared.framer.channels);
        shared.monitor_decoder_active = true;
        shared.monitor_decoder_test_mode = test_mode;
    }
    const u32 samples = kVoiceFrameSamples * shared.framer.channels;
    const u32 frames = opus_decode(&shared.monitor_decoder, {packet.opus, packet.bytes},
                                   {shared.monitor_frame, samples});
    if (frames != kVoiceFrameSamples)
        clear_bytes(shared.monitor_frame, samples * sizeof(i16));
    monitor_enqueue(shared, {shared.monitor_frame, samples}, kVoiceFrameSamples, shared.framer.channels);
}
void monitor_decode_lost(VoiceSendShared& shared) noexcept {
    if (!shared.monitor_decoder_active || shared.monitor_decoder_test_mode)
        return;
    const u32 samples = kVoiceFrameSamples * shared.framer.channels;
    const u32 frames = opus_decode_lost(&shared.monitor_decoder, {}, kVoiceFrameSamples,
                                         {shared.monitor_frame, samples});
    if (frames == kVoiceFrameSamples)
        monitor_enqueue(shared, {shared.monitor_frame, samples}, frames, shared.framer.channels);
}
void monitor_test_flush(VoiceSend& send) noexcept {
    auto* shared = send.shared;
    while (shared) {
        const u32 read = static_cast<u32>(read_acquire(&shared->read));
        if (read == static_cast<u32>(read_acquire(&shared->write)))
            break;
        const auto& packet = shared->packets[read % kVoiceSendQueue];
        if (packet.monitor_test && send.applied.self_monitor && read_acquire(&shared->monitor_enabled) &&
            voice_audio_output_running(send.monitor_output))
            monitor_decode_enqueue(*shared, packet, true);
        write_release(&shared->read, static_cast<LONG>(read + 1));
    }
}
void monitor_output_configure(VoiceSend& send, const VoiceAudioSettings& settings) noexcept {
    const bool running = voice_audio_output_running(send.monitor_output);
    const bool changed = running && !voice_device_id_equal(send.monitor_output_device, settings.output_device);
    const bool restart = running && settings.self_monitor && send.shared &&
                         !read_acquire(&send.shared->monitor_enabled);
    if (running && (!settings.self_monitor || changed || restart)) {
        if (send.shared)
            write_release(&send.shared->monitor_enabled, 0);
        voice_audio_output_stop(&send.monitor_output);
        if (voice_audio_output_running(send.monitor_output))
            return; // A wedged output driver still owns the shared queue.
        clear_bytes(send.monitor_output_device, sizeof(send.monitor_output_device));
        if (send.shared) {
            write_release(&send.shared->monitor_read, 0);
            write_release(&send.shared->monitor_write, 0);
            send.shared->monitor_decoder_active = false;
            send.shared->monitor_started = false;
        }
    }
    if (settings.self_monitor && send.shared && !voice_audio_output_running(send.monitor_output)) {
        write_release(&send.shared->monitor_read, 0);
        write_release(&send.shared->monitor_write, 0);
        send.shared->monitor_decoder_active = false;
        send.shared->monitor_started = false;
        write_release(&send.shared->monitor_enabled, 1);
        if (voice_audio_output_start_device(&send.monitor_output, settings.output_device, monitor_render, &send))
            copy_bytes(send.monitor_output_device, settings.output_device, sizeof(send.monitor_output_device));
        else
            write_release(&send.shared->monitor_enabled, 0);
    }
}

inline void discard(VoiceSendShared& s) noexcept {
    write_release(&s.read, read_acquire(&s.write));
}
void stop_capture(VoiceSend& send) noexcept {
    if (send.shared)
        write_release(&send.shared->monitor_enabled, 0);
    voice_audio_output_stop(&send.monitor_output);
    AcquireSRWLockExclusive(send.lock.native());
    send.capture_visible = false;
    ReleaseSRWLockExclusive(send.lock.native());
    voice_audio_capture_stop(&send.capture);
    // A wedged driver keeps the thread (and its view of the block) alive.
    if (voice_audio_capture_running(send.capture))
        return;
    send.capture_channels = 0;
    voice_send_close(&send);
}
u64 tick(void* context, u64 now_us) noexcept {
    auto& send = *static_cast<VoiceSend*>(context);
    process(send, now_us);
    return send.shared->wake_us;
}
inline bool start_capture(VoiceSend& send) noexcept {
    if (!send.shared && !voice_send_open(&send))
        return false;
    copy_bytes(send.capture_device, send.applied.input_device, sizeof(send.capture_device));
    send.capture_processing = send.applied.voice_processing;
    send.capture_channels = send.applied.stereo ? 2 : 1;
    if (!voice_audio_capture_start(&send.capture, send.capture_device, send.capture_processing,
                                   send.capture_channels, voice_send_push, tick, &send)) {
        send.capture_channels = 0;
        voice_send_close(&send);
        return false;
    }
    AcquireSRWLockExclusive(send.lock.native());
    send.capture_visible = true;
    ReleaseSRWLockExclusive(send.lock.native());
    return true;
}
bool connection_ready(void* context) noexcept {
    const auto& connection = *static_cast<VoiceConnection*>(context);
    return voice_connection_dave_ready(connection) && !connection.dave_recovering;
}
DaveSealResult connection_seal(void* context, ConstSlice<u8> opus, Slice<u8> output) noexcept {
    return voice_connection_dave_encrypt(static_cast<VoiceConnection*>(context), opus, output);
}
VoiceUdpMediaSend connection_send(void* context, ConstSlice<u8> packet) noexcept {
    auto* connection = static_cast<VoiceConnection*>(context);
    return voice_connection_media_send(connection, connection->ready_revision, packet);
}
VoiceSocketSend connection_speaking(void* context, u32 flags) noexcept {
    return voice_connection_speaking(static_cast<VoiceConnection*>(context), flags, clock_monotonic_milliseconds());
}
} // namespace

bool voice_send_open(VoiceSend* send) noexcept {
    if (send->shared)
        return false;
    auto* shared = static_cast<VoiceSendShared*>(commit_pages(sizeof(VoiceSendShared)));
    if (!shared)
        return false;
    OpusEncoderProfile profile{};
    profile.channels = send->applied.stereo ? 2 : 1;
    profile.bitrate = 64'000; // Keep the total uplink rate unchanged in stereo mode.
    opus_encoder_start(&shared->encoder, profile);
    shared->framer.channels = profile.channels;
    send->shared = shared;
    return true;
}

void voice_send_close(VoiceSend* send) noexcept {
    if (send->shared)
        write_release(&send->shared->monitor_enabled, 0);
    voice_audio_output_stop(&send->monitor_output);
    if (voice_audio_output_running(send->monitor_output) || !send->shared)
        return;
    clear_bytes(send->monitor_output_device, sizeof(send->monitor_output_device));
    pages_release(send->shared);
    send->shared = nullptr;
    InterlockedExchange(&send->cells.level, 0);
    InterlockedExchange(&send->cells.transmitting, 0);
    InterlockedExchange(&send->cells.announced, 0);
}

void voice_send_set_control(VoiceSend* send, const VoiceSendControl& control) noexcept {
    if (!send->shared)
        return;
    LONG64 word = 0;
    copy_bytes(&word, &control, sizeof(word));
    write_release(&send->shared->control, word);
}

void voice_send_push(void* context, ConstSlice<i16> interleaved, u8 channels, u64 now_us) noexcept {
    auto& send = *static_cast<VoiceSend*>(context);
    if (!send.shared || channels != send.shared->framer.channels)
        return;
    voice_framer_push(&send.shared->framer, interleaved, channels);
    process(send, now_us);
}

void voice_send_configure(VoiceSend* send, const VoiceAudioSettings& settings) noexcept {
    AcquireSRWLockExclusive(send->lock.native());
    copy_value(&send->settings, settings);
    send->settings.input_device[kVoiceDeviceIdCharacters - 1] = 0;
    send->settings.output_device[kVoiceDeviceIdCharacters - 1] = 0;
    write_release(&send->revision, send->revision + 1);
    ReleaseSRWLockExclusive(send->lock.native());
}

VoiceAudioStatus voice_send_status(VoiceSend* send) noexcept {
    VoiceAudioStatus status{};
    AcquireSRWLockShared(send->lock.native());
    if (send->capture_visible) {
        const auto capture = voice_audio_capture_status(send->capture);
        status.capture = capture.state;
        status.native_error = capture.native_error;
    }
    ReleaseSRWLockShared(send->lock.native());
    if (status.capture == VoiceCaptureState::capturing) {
        status.level = static_cast<u8>(read_acquire(&send->cells.level));
        status.transmitting = read_acquire(&send->cells.transmitting) != 0;
    }
    status.threshold = static_cast<u8>(read_acquire(&send->cells.threshold));
    status.sent_packets = static_cast<u64>(read_acquire(&send->sent_packets));
    status.round_trip_ms = static_cast<u16>(minimum<LONG>(read_acquire(&send->cells.round_trip), 65535));
    return status;
}

void voice_send_flush(VoiceSend* send, const VoiceSendTransport& t) noexcept {
    if (!t.ready || !t.seal || !t.send || !t.speaking)
        return;
    if (t.session != send->session) {
        u8 random[6]{};
        secure_random_fill({random, sizeof(random)});
        send->session = t.session;
        send->sequence = static_cast<u16>(random[0] | random[1] << 8);
        send->timestamp_base = static_cast<u32>(random[2] | random[3] << 8 | random[4] << 16) | u32{random[5]} << 24;
        send->speaking_on = send->speaking_off_pending = false;
    }
    auto* s = send->shared;
    if (s && read_acquire(&s->end_lost) && InterlockedExchange(&s->end_lost, 0))
        send->speaking_off_pending = send->speaking_on;
    while (s) {
        const u32 read = static_cast<u32>(read_acquire(&s->read));
        if (read == static_cast<u32>(read_acquire(&s->write)))
            break;
        const auto& packet = s->packets[read % kVoiceSendQueue];
        if (packet.monitor_test) {
            // A settings-only test frame is never transmitted if a call joins before it is drained.
            write_release(&s->read, static_cast<LONG>(read + 1));
            continue;
        }
        if (t.ready(t.context)) {
            bool announce_ok = true;
            if (packet.action == VoiceTransmitAction::start || packet.action == VoiceTransmitAction::voice) {
                send->speaking_off_pending = false;
                if (!send->speaking_on) {
                    const auto announced = t.speaking(t.context, kVoiceSpeakingMicrophone);
                    if (announced == VoiceSocketSend::busy)
                        return;
                    send->speaking_on = announce_ok = announced == VoiceSocketSend::accepted;
                }
            }
            if (announce_ok) {
                const u32 header = voice_rtp_header({send->datagram, sizeof(send->datagram)}, send->sequence,
                                                    send->timestamp_base + static_cast<u32>(packet.frame) *
                                                                               kVoiceFrameSamples,
                                                    t.ssrc);
                const auto sealed = t.seal(t.context, {packet.opus, packet.bytes},
                                           {send->datagram + header, static_cast<u32>(sizeof(send->datagram) - header)});
                const auto sent = sealed.ok() ? t.send(t.context, {send->datagram, header + sealed.bytes})
                                              : VoiceUdpMediaSend::invalid;
                if (sent == VoiceUdpMediaSend::busy)
                    return;
                if (sent == VoiceUdpMediaSend::accepted) {
                    ++send->sequence;
                    increment_single_writer(&send->sent_packets); // worker only; the UI status read is lock-free
                    if (send->applied.self_monitor && read_acquire(&s->monitor_enabled) &&
                        voice_audio_output_running(send->monitor_output))
                        monitor_decode_enqueue(*s, packet, false); // Decode only after transport accepts this exact Opus payload.
                } else if (sent == VoiceUdpMediaSend::invalid && send->applied.self_monitor &&
                           read_acquire(&s->monitor_enabled) && voice_audio_output_running(send->monitor_output))
                    monitor_decode_lost(*s);
            } else if (send->applied.self_monitor && read_acquire(&s->monitor_enabled) &&
                       voice_audio_output_running(send->monitor_output))
                monitor_decode_lost(*s);
        }
        if (packet.action == VoiceTransmitAction::tail_end)
            send->speaking_off_pending = send->speaking_on;
        write_release(&s->read, static_cast<LONG>(read + 1));
    }
    if (send->speaking_off_pending) {
        const auto ended = t.speaking(t.context, 0);
        if (ended != VoiceSocketSend::busy)
            send->speaking_on = send->speaking_off_pending = false;
    }
}

void voice_send_drive(VoiceSend* send, VoiceConnection* connection, const GatewayVoiceControl& voice,
                      bool media_ready, NetworkLoop* loop, NetworkSignal* signal) noexcept {
    send->loop = loop;
    send->signal = signal;
    // Settings change a few times in a session: only a new revision takes the lock. A configure whose revision is not
    // visible yet wakes the worker after it releases the lock, and that drive applies it.
    if (read_acquire(&send->revision) != send->applied_revision || !send->configured) {
        AcquireSRWLockExclusive(send->lock.native());
        if (send->configured || send->revision)
            copy_value(&send->applied, send->settings);
        else
            send->applied = voice_audio_settings_defaults();
        send->applied_revision = send->revision;
        send->configured = true;
        ReleaseSRWLockExclusive(send->lock.native());
    }
    const auto& a = send->applied;
    const u32 flags = voice.setup.flags;
    // Stage: audience is suppressed; an invited speaker (unsuppressed with a
    // request_to_speak timestamp) stays silent until accepting the invite.
    const bool muted = voice.desired.self_mute || voice.desired.self_deaf ||
                       (flags & (gateway_voice_mute | gateway_voice_deaf | gateway_voice_suppress |
                                 gateway_voice_request_to_speak));
    media_ready = media_ready && connection && voice.setup.channel_id;
    const auto* heartbeat = connection ? &connection->socket.session.heartbeat : nullptr;
    const u64 round_trip = media_ready && heartbeat->has_round_trip ? minimum<u64>(heartbeat->round_trip_ms, 65535) : 0;
    write_release(&send->cells.round_trip, static_cast<LONG>(round_trip));
    const bool sending = media_ready && !muted;
    const bool test_monitor = a.self_monitor && !voice.setup.channel_id;
    // A mute mid-sentence still finishes the silence tail before closing.
    const bool tail = media_ready && send->shared && read_acquire(&send->cells.announced);
    const bool want = sending || a.monitor || test_monitor || tail;
    const bool running = voice_audio_capture_running(send->capture);
    if (running && (!want || send->capture_processing != a.voice_processing ||
                    send->capture_channels != (a.stereo ? 2 : 1) ||
                    !voice_device_id_equal(send->capture_device, a.input_device)))
        stop_capture(*send);
    if (want && !voice_audio_capture_running(send->capture))
        start_capture(*send);
    monitor_output_configure(*send, a);
    voice_send_set_control(send, {a.input_gain_percent, a.push_to_talk_release_ms, a.mode, a.sensitivity,
                                  a.push_to_talk_key, a.auto_sensitivity, sending, a.self_monitor, test_monitor});
    if (media_ready) {
        voice_send_flush(send, {connection, connection->ready_revision, connection->media.ssrc, connection_ready,
                                connection_seal, connection_send, connection_speaking});
    } else {
        if (send->shared) {
            if (test_monitor)
                monitor_test_flush(*send);
            else
                discard(*send->shared);
        }
        send->speaking_on = send->speaking_off_pending = false;
    }
}

void voice_send_stop(VoiceSend* send) noexcept {
    if (voice_audio_capture_running(send->capture))
        stop_capture(*send);
    else
        voice_send_close(send);
    send->speaking_on = send->speaking_off_pending = false;
    send->session = 0;
}

bool voice_send_active(const VoiceSend& send) noexcept {
    return send.capture.runtime || send.monitor_output.runtime || send.shared ||
           send.revision != send.applied_revision ||
           (send.configured && (send.applied.monitor || send.applied.self_monitor));
}

bool voice_send_speaking(const VoiceSend& send) noexcept {
    return send.shared && send.speaking_on && read_acquire(&send.cells.transmitting);
}

bool voice_send_transmitting(const VoiceSend& send) noexcept {
    // As voice_send_status, without the lock: only the worker writes capture_visible and starts or stops the capture.
    return send.capture_visible && read_acquire(&send.cells.transmitting) &&
           voice_audio_capture_status(send.capture).state == VoiceCaptureState::capturing;
}
} // namespace maicord
