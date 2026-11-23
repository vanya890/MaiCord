// Exercise the shipping private response owner without a network or test-only API.
#include "../../../src/app/net/cdn_client.cpp"
#include "../../../src/app/media/account_media_internal.hpp"

#include "maicord/core/win32_kernel.hpp"

namespace maicord {
void test_cdn_response_storage(void (*check)(bool, const char*) noexcept) noexcept {
    const bool retry_classes =
        retryable_transport_error(CdnClientError::resolve) &&
        retryable_transport_error(CdnClientError::connect) &&
        retryable_transport_error(CdnClientError::send) &&
        retryable_transport_error(CdnClientError::receive) &&
        retryable_transport_error(CdnClientError::tls) &&
        !retryable_transport_error(CdnClientError::response) &&
        !retryable_transport_error(CdnClientError::timeout) &&
        !retryable_transport_error(CdnClientError::cancelled);
    const u32 retry_one = transport_retry_delay_ms(1, 0x123456789ABCDEF0ull);
    const u32 retry_two = transport_retry_delay_ms(2, 0x123456789ABCDEF0ull);
    check(retry_classes && retry_one >= 250 && retry_one < 400 &&
              retry_two >= 500 && retry_two < 650 &&
              transport_retry_delay_ms(0, 1) == 0 &&
              transport_retry_delay_ms(3, 1) == 0,
          "cdn_transport_retry_policy_is_bounded_exponential_and_excludes_permanent_failures");

    AccountMediaRequestResult media_failure{};
    media_failure.error = AccountMediaError::client;
    media_failure.client_error = CdnClientError::receive;
    const u64 receive_retry_ms = account_media_detail::account_media_failure_retry_delay_ms(media_failure);
    media_failure.client_error = CdnClientError::tls;
    const u64 tls_retry_ms = account_media_detail::account_media_failure_retry_delay_ms(media_failure);
    media_failure.client_error = CdnClientError::timeout;
    const u64 timeout_retry_ms = account_media_detail::account_media_failure_retry_delay_ms(media_failure);
    media_failure.client_error = CdnClientError::response;
    const u64 response_retry_ms = account_media_detail::account_media_failure_retry_delay_ms(media_failure);
    media_failure.error = AccountMediaError::decode;
    const u64 decode_retry_ms = account_media_detail::account_media_failure_retry_delay_ms(media_failure);
    media_failure.error = AccountMediaError::client;
    media_failure.client_error = CdnClientError::none;
    const u64 unclassified_retry_ms = account_media_detail::account_media_failure_retry_delay_ms(media_failure);
    check(receive_retry_ms == account_media_detail::kAccountMediaTransportFailureRetryMs &&
              tls_retry_ms == account_media_detail::kAccountMediaProtocolFailureRetryMs &&
              timeout_retry_ms == account_media_detail::kAccountMediaTransportFailureRetryMs &&
              response_retry_ms == account_media_detail::kAccountMediaProtocolFailureRetryMs &&
              decode_retry_ms == kAccountMediaFailureRetryMs &&
              unclassified_retry_ms == kAccountMediaFailureRetryMs,
          "media_negative_cache_uses_short_network_backoff_and_preserves_decode_cooldown");

    // Drive the production drain/retry state machine without opening a socket.
    CdnClient retry_client{};
    CdnClientRuntime retry_runtime{};
    retry_client.request_state = request_state_active;
    retry_runtime.command.request_id = 0x123456789ABCDEF0ull;
    retry_runtime.deadline_ms = 10'000;
    retry_runtime.pending_error = CdnClientError::receive;
    retry_runtime.pending_native_error = 121; // ERROR_SEM_TIMEOUT
    retry_runtime.response.body_bytes = 64; // A partially received response must not survive a retry.
    retry_runtime.draining = true;
    const auto first_retry = finish_drain(&retry_client, &retry_runtime, 1'000);
    const u64 first_retry_at = retry_runtime.retry_at_ms;
    const bool first_retry_valid =
        first_retry.wait_milliseconds == first_retry_at - 1'000 &&
        retry_runtime.retry_attempts == 1 && first_retry_at > 1'000 &&
        first_retry_at < retry_runtime.deadline_ms && retry_runtime.deadline_ms == 10'000 &&
        retry_runtime.pending_error == CdnClientError::none &&
        retry_runtime.pending_native_error == 0 && !retry_runtime.draining &&
        retry_runtime.response.body_bytes == 0 &&
        retry_client.request_state == request_state_active;
    retry_runtime.pending_error = CdnClientError::receive;
    retry_runtime.pending_native_error = 121;
    retry_runtime.draining = true;
    const auto second_retry = finish_drain(&retry_client, &retry_runtime, first_retry_at);
    const bool second_retry_valid =
        second_retry.wait_milliseconds == retry_runtime.retry_at_ms - first_retry_at &&
        retry_runtime.retry_attempts == 2 &&
        retry_runtime.retry_at_ms > first_retry_at &&
        retry_runtime.retry_at_ms < retry_runtime.deadline_ms &&
        retry_runtime.deadline_ms == 10'000 &&
        retry_client.request_state == request_state_active;
    check(first_retry_valid && second_retry_valid,
          "cdn_transport_failure_retries_twice_without_extending_request_deadline");
    retry_runtime.pending_error = CdnClientError::receive;
    const bool retry_cap_enforced = !transport_retry_allowed(&retry_client, &retry_runtime);
    retry_runtime.retry_attempts = 0;
    retry_runtime.response_callback_failed = true;
    const bool callback_failure_not_retried = !transport_retry_allowed(&retry_client, &retry_runtime);
    retry_runtime.response_callback_failed = false;
    retry_client.request_state = request_state_cancel_active;
    const bool cancellation_not_retried = !transport_retry_allowed(&retry_client, &retry_runtime);
    retry_client.request_state = request_state_active;
    check(retry_cap_enforced && callback_failure_not_retried && cancellation_not_retried,
          "cdn_transport_retry_policy_rejects_exhaustion_callback_failure_and_cancellation");

    CdnClientRuntime idle_runtime{};
    idle_runtime.deadline_ms = 20'000;
    idle_runtime.idle_deadline_ms = 4'000;
    const u32 idle_wait = next_wait(&idle_runtime, 1'000);
    idle_runtime.retry_at_ms = 2'500;
    const u32 retry_wait = next_wait(&idle_runtime, 1'000);
    idle_runtime.transport.state = TlsStreamState::reading;
    const bool idle_phase_error = transport_idle_error(&idle_runtime) == CdnClientError::receive;
    idle_runtime.transport.state = TlsStreamState::handshake;
    idle_runtime.transport.connection.send_pending = false;
    const bool handshake_receive_error = transport_idle_error(&idle_runtime) == CdnClientError::receive;
    idle_runtime.transport.connection.send_pending = true;
    const bool handshake_send_error = transport_idle_error(&idle_runtime) == CdnClientError::send;
    NetworkCompletion progress{};
    progress.kind = NetworkOperationKind::receive;
    progress.connection = &idle_runtime.transport.connection;
    progress.transferred = 4096;
    progress.succeeded = true;
    note_transport_progress(&idle_runtime, progress, 4'000);
    const bool progress_resets_idle = idle_runtime.idle_deadline_ms ==
                                      4'000 + kCdnTransportIdleTimeoutMs;
    progress.transferred = 0;
    const u64 after_progress = idle_runtime.idle_deadline_ms;
    note_transport_progress(&idle_runtime, progress, 5'000);
    check(idle_wait == 3'000 && retry_wait == 1'500 && idle_phase_error &&
              handshake_receive_error && handshake_send_error && progress_resets_idle && idle_runtime.idle_deadline_ms == after_progress,
          "cdn_transport_idle_deadline_tracks_only_real_progress_and_respects_request_deadline");

    for (auto& until : g_keep_alive_suppressed_until)
        InterlockedExchange64(&until, 0);
    CdnClientRuntime cooldown_runtime{};
    CdnClientRuntime other_lane_runtime{};
    cooldown_runtime.command.host = CdnHost::cdn;
    cooldown_runtime.attempt_reused_connection = true;
    other_lane_runtime.command.host = CdnHost::cdn;
    other_lane_runtime.attempt_reused_connection = true;
    note_reused_transport_failure(&cooldown_runtime, CdnClientError::receive, 1'000);
    // A later concurrent lane failure must extend, never shorten, the global deadline.
    note_reused_transport_failure(&other_lane_runtime, CdnClientError::tls, 2'000);
    note_reused_transport_failure(&other_lane_runtime, CdnClientError::tls, 500);
    // The cooldown is shared by all lane-owned clients, not stored in one runtime.
    const bool cooldown_active = host_keep_alive_suppressed(CdnHost::cdn, 2'000) &&
                                 host_keep_alive_suppressed(CdnHost::cdn, 61'999);
    const bool cooldown_is_host_scoped =
        !host_keep_alive_suppressed(CdnHost::media, 2'000);
    const bool cooldown_expires =
        !host_keep_alive_suppressed(CdnHost::cdn, 62'000);
    const bool dynamic_hosts_excluded =
        !host_keep_alive_suppressed(CdnHost::google_video, 1'000);
    InterlockedExchange64(&g_keep_alive_suppressed_until[static_cast<u32>(CdnHost::cdn)], 0);
    CdnClientRuntime fresh_runtime{};
    fresh_runtime.command.host = CdnHost::cdn;
    note_reused_transport_failure(&fresh_runtime, CdnClientError::receive, 1'000);
    const bool fresh_connection_not_suppressed =
        !host_keep_alive_suppressed(CdnHost::cdn, 1'000);
    check(cooldown_active && cooldown_is_host_scoped && cooldown_expires && dynamic_hosts_excluded &&
              fresh_connection_not_suppressed,
          "cdn_keep_alive_suppression_is_host_scoped_bounded_and_limited_to_static_hosts");

    constexpr char target[] = "/attachments/1/2/test.png";
    constexpr char keep_alive_header[] = "Connection: keep-alive\r\n";
    constexpr char close_header[] = "Connection: close\r\n";
    u8 request_head[kCdnMaximumRequestHeadBytes]{};
    const auto keep_alive = write_static_cdn_get_request(
        CdnImageType::png, CdnHost::cdn, {reinterpret_cast<const u8*>(target), sizeof(target) - 1},
        {}, {request_head, sizeof(request_head)});
    bool keep_alive_seen = false;
    for (u32 i = 0; keep_alive.ok() && i + sizeof(keep_alive_header) - 1 <= keep_alive.bytes; ++i)
        keep_alive_seen |= bytes_equal(request_head + i, keep_alive_header, sizeof(keep_alive_header) - 1);
    const auto close = write_static_cdn_get_request(
        CdnImageType::png, CdnHost::cdn, {reinterpret_cast<const u8*>(target), sizeof(target) - 1},
        {}, {request_head, sizeof(request_head)}, {}, true);
    bool close_seen = false;
    for (u32 i = 0; close.ok() && i + sizeof(close_header) - 1 <= close.bytes; ++i)
        close_seen |= bytes_equal(request_head + i, close_header, sizeof(close_header) - 1);
    check(keep_alive.ok() && close.ok() && keep_alive_seen && close_seen,
          "cdn_retry_request_uses_connection_close_without_changing_default_keep_alive");
    constexpr char audio_head[] = "HTTP/1.1 200 OK\r\nContent-Length: 120\r\nContent-Type: audio/ogg\r\n\r\n";
    constexpr char codec_head[] = "HTTP/1.1 200 OK\r\nContent-Length: 120\r\nContent-Type: audio/ogg; codecs=opus\r\n\r\n";
    const auto audio_policy = validate_static_image_response(CdnImageType::ogg_opus,
        {reinterpret_cast<const u8*>(audio_head), sizeof(audio_head)-1}, 120, 1);
    check(audio_policy.ok() &&
              validate_static_image_response(CdnImageType::ogg_opus,
                  {reinterpret_cast<const u8*>(codec_head), sizeof(codec_head)-1}, 120, 1).ok() &&
              validate_static_image_response(CdnImageType::mp4,
                  {reinterpret_cast<const u8*>(audio_head), sizeof(audio_head)-1}, 120, 1).error ==
                  CdnHttpError::invalid_content_type &&
              validate_static_image_response(CdnImageType::ogg_opus,
                  {reinterpret_cast<const u8*>(audio_head), sizeof(audio_head)-1},
                  kCdnMaximumEncodedBodyBytes+1, 1).error == CdnHttpError::body_too_large,
          "cdn_audio_typed_ogg_mime_and_body_bounds_leave_video_policy_distinct");
    // The image body only needs to exceed the 64 KiB reusable tail; the video body must exceed the 16 MiB
    // image limit to prove the larger reservation streams.
    constexpr u32 body_sizes[]{256u * 1024u, 18'632'225u};
    constexpr char small_head[] = "HTTP/1.1 200 OK\r\nContent-Length: 262144\r\n\r\n";
    constexpr char video_head[] =
        "HTTP/1.1 200 OK\r\nContent-Length: 18632225\r\nContent-Type: video/mp4\r\n\r\n";
    constexpr char oversized_head[] =
        "HTTP/1.1 200 OK\r\nContent-Length: 67108865\r\nContent-Type: video/mp4\r\n\r\n";
    const ConstSlice<u8> actual_video_head{reinterpret_cast<const u8*>(video_head), sizeof(video_head) - 1};
    check(validate_static_image_response(CdnImageType::mp4, actual_video_head, body_sizes[1],
                                         0)
                  .ok() &&
              validate_static_image_response(
                  CdnImageType::mp4,
                  {reinterpret_cast<const u8*>(oversized_head), sizeof(oversized_head) - 1}, 0, 0)
                      .error == CdnHttpError::body_too_large,
          "cdn_video_body_policy_accepts_actual_18mb_header_and_rejects_image_and_over64mb_before_body");
    constexpr CdnImageType image_types[]{CdnImageType::png, CdnImageType::webp,
                                         CdnImageType::gif, CdnImageType::jpeg};
    bool image_caps = true;
    for (const auto type : image_types)
        image_caps =
            image_caps && validate_static_image_response(type, actual_video_head, 0, 0).error ==
                              CdnHttpError::body_too_large;
    check(image_caps, "cdn_video_larger_reservation_does_not_expand_ordinary_image_header_admission");
    CdnClient client{};
    const u32 reserved = static_cast<u32>(
        (sizeof(CdnClientRuntime) + fixed_storage_bytes() + kMediaMaximumEncodedVideoBytes + 4095u) & ~4095ull);
    auto* runtime =
        static_cast<CdnClientRuntime*>(VirtualAlloc(nullptr, reserved, MEM_RESERVE, PAGE_READWRITE));
    if (!runtime) {
        check(false, "cdn_response_storage_reserve");
        return;
    }
    const u32 initial = (sizeof(CdnClientRuntime) + fixed_storage_bytes() + 4095u) & ~4095u;
    if (!VirtualAlloc(runtime, initial, MEM_COMMIT, PAGE_READWRITE)) {
        VirtualFree(runtime, 0, MEM_RELEASE);
        check(false, "cdn_response_storage_initial_commit");
        return;
    }
    runtime->allocation_bytes = reserved;
    runtime->storage_committed_bytes = initial;
    runtime->response_capacity = kMediaMaximumEncodedVideoBytes;
    assign_storage(runtime);
    client.runtime = runtime;
    client.response_event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    bool valid = client.response_event != nullptr;

    constexpr char truncated_head[] = "HTTP/1.1 200 OK\r\nContent-Length: 10\r\n\r\n";
    constexpr u8 partial_body[]{0x11, 0x22, 0x33, 0x44};
    bool truncated_response_retryable = valid && http_response_decoder_initialize(
        &runtime->response, {runtime->response_input, kResponseInputBytes},
        {runtime->response_head, kCdnMaximumResponseHeaderBytes},
        {runtime->response_body, 1024}, kCdnMaximumResponseHeaderBytes, kCdnMaximumResponseFields);
    runtime->response_callback_failed = false;
    if (truncated_response_retryable) {
        const auto head_action = response_plaintext(
            runtime, {reinterpret_cast<const u8*>(truncated_head), sizeof(truncated_head) - 1}, false);
        const auto body_action = response_plaintext(runtime, {partial_body, sizeof(partial_body)}, false);
        const auto eof_action = response_plaintext(runtime, {nullptr, 0}, true);
        truncated_response_retryable =
            head_action == TlsStreamReadAction::continue_read &&
            body_action == TlsStreamReadAction::continue_read &&
            eof_action == TlsStreamReadAction::continue_read &&
            !runtime->response_callback_failed &&
            runtime->response_step.error == HttpResponseDecoderError::unexpected_close &&
            runtime->response_step.state == HttpResponseDecoderState::failed &&
            runtime->response.body_bytes == sizeof(partial_body);
    }
    check(truncated_response_retryable,
          "cdn_truncated_http_body_eof_remains_a_retryable_transport_failure");

    u8 chunk[16 * 1024];
    for (auto& byte : chunk)
        byte = 0xA5;
    u64 retained = 0;
    for (u32 round = 0; valid && round < 2; ++round) {
        u32 body_bytes = body_sizes[round];
        valid = http_response_decoder_initialize(
            &runtime->response, {runtime->response_input, kResponseInputBytes},
            {runtime->response_head, kCdnMaximumResponseHeaderBytes},
            {runtime->response_body,
             minimum(runtime->response_capacity,
                     cdn_encoded_body_limit(round ? CdnImageType::mp4
                                                          : CdnImageType::png))},
            kCdnMaximumResponseHeaderBytes, kCdnMaximumResponseFields);
        valid = valid && response_plaintext(runtime,
                                            round ? actual_video_head
                                                  : ConstSlice<u8>{reinterpret_cast<const u8*>(small_head),
                                                                   sizeof(small_head) - 1},
                                            false) == TlsStreamReadAction::continue_read;
        for (u32 offset = 0; valid && offset < body_bytes; offset += sizeof(chunk)) {
            const u32 part = minimum(static_cast<u32>(sizeof(chunk)), body_bytes - offset);
            const auto action = response_plaintext(runtime, {chunk, part}, false);
            valid = action == (offset + part == body_bytes ? TlsStreamReadAction::complete
                                                           : TlsStreamReadAction::continue_read);
        }
        runtime->completed.body_bytes = body_bytes;
        client.request_state = request_state_ready;
        const auto rejected = cdn_client_consume_response(
            &client, [](void*, const CdnClientResponse&, ConstSlice<u8>) noexcept { return false; },
            nullptr);
        MEMORY_BASIC_INFORMATION before{};
        VirtualQuery(runtime->response_body + body_bytes - 1, &before, sizeof(before));
        valid = valid && rejected.error == CdnClientTakeError::consumer_rejected &&
                before.State == MEM_COMMIT;
        const auto consumed = cdn_client_consume_response(
            &client,
            [](void* context, const CdnClientResponse&, ConstSlice<u8> body) noexcept {
                return body.count == *static_cast<const u32*>(context) && body[0] == 0xA5 &&
                       body[body.count - 1] == 0xA5;
            },
            &body_bytes);
        MEMORY_BASIC_INFORMATION after{};
        VirtualQuery(runtime->response_body + body_bytes - 1, &after, sizeof(after));
        retained = runtime->storage_committed_bytes;
        valid = valid && consumed.ok() && after.State == MEM_RESERVE && retained < initial + 128u * 1024u &&
                client.request_state == request_state_empty;
    }
    check(valid, "cdn_response_owner_releases_large_body_and_recommits_next_response_exactly");
    runtime->transport_ready = true;
    runtime->connection_request_count = 1;
    runtime->transport_idle_since_ms = 500;
    retire_idle_transport(runtime, 500 + kTlsStreamIdleReuseMs - 1);
    const bool kept = runtime->transport_ready && runtime->connection_request_count == 1;
    retire_idle_transport(runtime, 500 + kTlsStreamIdleReuseMs);
    check(kept && !runtime->transport_ready && !runtime->connection_request_count,
          "cdn_idle_connection_is_retired_before_the_edge_closes_it");
    if (client.response_event)
        CloseHandle(client.response_event);
    VirtualFree(runtime, 0, MEM_RELEASE);
}
} // namespace maicord
