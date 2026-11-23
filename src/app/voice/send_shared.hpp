#pragma once
// The capture pipeline's shared block, which send.cpp allocates behind VoiceSend::shared; the send test
// reads its packet queue indices.
#include "maicord/app/voice/send.hpp"
#include "maicord/media/audio/opus_decoder.hpp"
#include "maicord/core/win32_records.hpp"

namespace maicord {
struct VoiceSendShared {
    volatile LONG64 control; // The bytes of a VoiceSendControl.
    volatile LONG write, read, end_lost;
    VoiceSendPacket packets[kVoiceSendQueue];
    OpusEncoder encoder;
    OpusDecoder monitor_decoder;
    i16 monitor_frame[kVoiceFrameSamples * 2];
    i16 monitor_samples[16 * 1024]; // SPSC worker -> audio thread, interleaved stereo samples.
    volatile LONG monitor_write, monitor_read, monitor_enabled;
    bool monitor_decoder_active, monitor_decoder_test_mode, monitor_started;
    VoiceFramer framer;
    VoiceActivity activity;
    VoicePushToTalk push_to_talk;
    VoiceTransmitter transmitter;
    u64 wake_us;
    i16 frame[kVoiceFrameSamples * 2];
};
} // namespace maicord
