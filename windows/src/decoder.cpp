#include "decoder.hpp"

#include "renderer/renderer.hpp"
#include "application/application.hpp"

#include "lib/lib.hpp"

#include <common/utility/utility.hpp>

using Microsoft::WRL::ComPtr;

namespace Decoding {

namespace {

bool is_parameter_sets(std::span<const std::byte> buffer) {
    Bitstream_Reader reader(buffer);
    if (!reader.can_read_bytes(6)) {
        throw std::runtime_error("Invalid frame");
    }

    if (reader.read_bytes(4) != 0x00'00'00'01) {
        return false;
    }

    if (reader.read_bits(1) != 0) {
        throw std::runtime_error("Invalid frame");
    }

    uint8_t nal_unit_type = (uint8_t)reader.read_bits(6);

    bool is_header_type = (nal_unit_type == 32) || (nal_unit_type == 33) || (nal_unit_type == 34);
    return is_header_type;
}

ComPtr<IMFSample> create_sample(size_t size, int64_t sample_time, int64_t sample_duration) {
    ComPtr<IMFMediaBuffer> input_buffer;
    w32::hresult(MFCreateMemoryBuffer((DWORD)size, &input_buffer));

    ComPtr<IMFSample> sample;
    w32::hresult(MFCreateSample(&sample));
    w32::hresult(sample->AddBuffer(input_buffer.Get()));

    w32::hresult(sample->SetSampleTime(sample_time));
    w32::hresult(sample->SetSampleDuration(sample_duration));

    return sample;
}

void copy_payload_to_first_buffer(ComPtr<IMFSample> sample, std::span<const std::byte> payload) {
    ComPtr<IMFMediaBuffer> media_buffer;
    w32::hresult(sample->GetBufferByIndex(0, &media_buffer));
    BYTE *buffer = nullptr;
    DWORD size = 0;
    w32::hresult(media_buffer->Lock(&buffer, &size, nullptr));
    assert(size >= (DWORD)payload.size());
    std::memcpy(buffer, payload.data(), payload.size());
    w32::hresult(media_buffer->Unlock());

    w32::hresult(media_buffer->SetCurrentLength((DWORD)payload.size()));
}

// Timestamps are in nanoseconds, but the result is in hundreds of nanoseconds since the start timestamp.
int64_t get_sample_time(int64_t start_timestamp, int64_t end_timestamp) {
    int64_t sample_time = (end_timestamp - start_timestamp) / 100;
    return sample_time;
}

ComPtr<IMFTransform> create_decoder() {
    std::println("Creating decoder");

    MFT_REGISTER_TYPE_INFO input = {};
    input.guidMajorType = MFMediaType_Video;
    input.guidSubtype = MFVideoFormat_HEVC;
    MFT_REGISTER_TYPE_INFO output = {};
    output.guidMajorType = MFMediaType_Video;
    output.guidSubtype = MFVideoFormat_NV12;
    IMFActivate **activates = nullptr;
    UINT32 activate_count = 0;
    w32::hresult(MFTEnumEx(MFT_CATEGORY_VIDEO_DECODER, MFT_ENUM_FLAG_SYNCMFT | MFT_ENUM_FLAG_SORTANDFILTER, &input, &output, &activates, &activate_count));

    if (activate_count == 0) {
        throw std::runtime_error("Could not find any video decoders");
    }

    ComPtr<IMFTransform> decoder;
    w32::hresult(activates[0]->ActivateObject(IID_PPV_ARGS(&decoder)));

    // Clean up.

    for (UINT32 i = 0; i < activate_count; i++) {
        activates[i]->Release();
    }

    CoTaskMemFree(activates);
    return decoder;
}

static void update_buffer(ComPtr<ID3D12Resource> resource, std::span<const std::byte> buffer) {
    D3D12_RANGE read_range = {};
    void *buffer_data = nullptr;
    w32::hresult(resource->Map(0, &read_range, &buffer_data));
    std::memcpy(buffer_data, buffer.data(), buffer.size());
    D3D12_RANGE written_range = {};
    written_range.Begin = 0;
    written_range.End = buffer.size();
    resource->Unmap(0, &written_range);
}

}

Decoder::Decoder(Wrapper *wrapper) : wrapper(wrapper), decoder(create_decoder()) {}

void Decoder::post_message(std::span<const std::byte> buffer) {
    Reader reader(buffer);
    Message message;
    reader.read(&message.header);
    message.buffer.assign_range(reader.remaining_span());

    std::scoped_lock lock(queue_mutex);
    queue.push_back(std::move(message));
}

std::vector<Message> Decoder::get_messages() {
    std::vector<Message> messages;

    {
        std::scoped_lock lock(queue_mutex);
        messages = std::move(queue);
    }

    return messages;
}

void Decoder::process_messages() {
    auto cache_message = [this](Message &message) {
        auto insert_it = std::ranges::lower_bound(cached_messages, message.header.frame_index, std::less<>(), [](Message &m) { return m.header.frame_index; });
        cached_messages.insert(insert_it, std::move(message));
    };

    std::vector<Message> messages = get_messages();

    if (messages.empty()) {
        return;
    }

    // TODO: This could be one loop.

    if (!started()) {
        for (auto it = messages.begin(); it != messages.end(); ++it) {
            Message &message = *it;
            if (message.header.frame_index == -1) {
                Reader reader(message.buffer);
                uint32_t video_width = reader.get<uint32_t>();
                uint32_t video_height = reader.get<uint32_t>();
                uint32_t video_dpi = reader.get<uint32_t>();
                std::println("{{ video_width: {}, video_height: {}, video_dpi: {} }}", video_width, video_height, video_dpi);
                init(video_width, video_height, video_dpi);

                messages.erase(it);
                next_frame_index = 0;
                break;
            }
        }
    }

    if (!started()) {
        std::println("Caching frames (no init frame received)");
        std::ranges::for_each(messages, cache_message);
        return;
    }

    for (Message &message : messages) {
        if ((message.header.frame_index == next_frame_index) && (has_parameter_sets || is_parameter_sets(message.buffer))) {
            std::println("Decoding frame {}", message.header.frame_index);
            decode_frame(message.buffer, message.header.timestamp);
        } else if (message.header.frame_index >= next_frame_index) {
            std::println("Caching frame {}", message.header.frame_index);
            cache_message(message);
        } else if (message.header.frame_index == -1) {
            std::println("Ignoring duplicate init frame");
        } else {
            std::println("Ignoring duplicate frame {}", message.header.frame_index);
        }
    }

    process_cached_messages();
}

void Decoder::create_texture() {
    if (output_sample != nullptr) {
        w32::hresult(output_sample->RemoveBufferByIndex(0));
    }

    media_buffer = nullptr;
    w32::hresult(MFCreateMemoryBuffer(output_stream_info.cbSize, &media_buffer));

    if (render_state) {
        wrapper->destroy_nv12_render_state(std::move(*render_state));
    }

    render_state = wrapper->create_nv12_render_state({ width, height }, "Decoder render state");

    if (!output_sample) {
        w32::hresult(MFCreateSample(&output_sample));
        data_buffer.pSample = output_sample.Get();
    }

    w32::hresult(output_sample->AddBuffer(media_buffer.Get()));
}

void Decoder::init(unsigned video_width, unsigned video_height, unsigned video_dpi) {
    width = video_width;
    height = video_height;
    dpi = video_dpi;

    std::println("Setting decoder input type");

    for (DWORD i = 0;; i++) {
        ComPtr<IMFMediaType> input;
        w32::hresult(decoder->GetInputAvailableType(0, i, &input));

        GUID major_type = {};
        w32::hresult(input->GetMajorType(&major_type));
        GUID subtype = {};
        w32::hresult(input->GetGUID(MF_MT_SUBTYPE, &subtype));
        if ((major_type == MFMediaType_Video) && (subtype == MFVideoFormat_HEVC)) {
            w32::hresult(MFSetAttributeSize(input.Get(), MF_MT_FRAME_SIZE, width, height));
            w32::hresult(decoder->SetInputType(0, input.Get(), 0));
            std::println("Input type set");
            break;
        }
    }

    std::println("Setting decoder output type");

    for (DWORD i = 0;; i++) {
        ComPtr<IMFMediaType> output;
        w32::hresult(decoder->GetOutputAvailableType(0, i, &output));

        GUID major_type = {};
        w32::hresult(output->GetMajorType(&major_type));
        GUID subtype = {};
        output->GetGUID(MF_MT_SUBTYPE, &subtype);
        if ((major_type == MFMediaType_Video) && (subtype == MFVideoFormat_NV12)) {
            w32::hresult(decoder->SetOutputType(0, output.Get(), 0));
            break;
        }
    }

    std::println("Initialising decoder resources");

    w32::hresult(decoder->GetInputStreamInfo(0, &input_stream_info));
    w32::hresult(decoder->GetOutputStreamInfo(0, &output_stream_info));

    {
        ComPtr<IMFAttributes> attributes;
        w32::hresult(decoder->GetAttributes(&attributes));
        w32::hresult(attributes->SetUINT32(MF_LOW_LATENCY, TRUE));
    }

    w32::hresult(decoder->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0));

    sample_duration = 10'000'000 /* Hundred-nanoseconds in a second. */ / 60; // Framerate is hardcoded to 60 fps.

    create_texture();

    std::println("Decoder resources initialised");
}

void Decoder::process_sample(ComPtr<IMFSample> sample) {
    w32::hresult(decoder->ProcessInput(0, sample.Get(), 0));

    while (true) {
        DWORD status = 0;
        HRESULT result = decoder->ProcessOutput(0, 1, &data_buffer, &status);

        switch (result) {
        case MF_E_TRANSFORM_NEED_MORE_INPUT:
            if (PRINT_DEBUG_STRINGS) {
                std::println("Transformer needs more input");
            }

            goto FINISHED;
        case MF_E_TRANSFORM_STREAM_CHANGE: {
            if (PRINT_DEBUG_STRINGS) {
                std::println("Handling stream change");
            }

            assert(status & MFT_PROCESS_OUTPUT_STATUS_NEW_STREAMS);
            status &= ~MFT_PROCESS_OUTPUT_STATUS_NEW_STREAMS;

            assert(data_buffer.dwStatus & MFT_OUTPUT_DATA_BUFFER_FORMAT_CHANGE);
            data_buffer.dwStatus &= ~MFT_OUTPUT_DATA_BUFFER_FORMAT_CHANGE;

            assert(status == 0);
            assert(data_buffer.dwStatus == 0);
            assert(data_buffer.pEvents == nullptr);

            ComPtr<IMFMediaType> output_type;
            w32::hresult(decoder->GetOutputAvailableType(0, 0, &output_type));
            w32::hresult(decoder->SetOutputType(0, output_type.Get(), 0));

            w32::hresult(decoder->GetOutputStreamInfo(0, &output_stream_info));

            w32::hresult(MFGetAttributeSize(output_type.Get(), MF_MT_FRAME_SIZE, &width, &height));

            create_texture();

            if (PRINT_DEBUG_STRINGS) {
                std::println("Stream change handled");
            }

            continue;
        }
        case S_OK: {
            if (PRINT_DEBUG_STRINGS) {
                std::println("Sample processed; updating packed texture");
            }

            std::byte *media_data = nullptr;
            DWORD current_length = 0;
            DWORD max_length = 0;
            w32::hresult(media_buffer->Lock(reinterpret_cast<BYTE **>(&media_data), &max_length, &current_length));
            std::span<std::byte> buffer_span = { media_data, max_length };

            if (render_state == std::nullopt) {
                throw std::runtime_error("Render state not initialised");
            }

            update_buffer((*render_state).buffer, buffer_span);

            w32::hresult(media_buffer->Unlock());

            if (PRINT_DEBUG_STRINGS) {
                std::println("Packed texture updated");
            }

            break;
        }
        default:
            w32::hresult(result);
        }

        assert(status == 0);
        assert(data_buffer.dwStatus == 0);
        assert(data_buffer.pEvents == nullptr);
    }

FINISHED:;
}

bool Decoder::started() const {
    return next_frame_index != -1;
}

void Decoder::process_cached_messages() {
    while (!cached_messages.empty() && (cached_messages.front().header.frame_index == next_frame_index)) {
        Message message = std::move(cached_messages.front());
        cached_messages.erase(cached_messages.begin());
        decode_frame(message.buffer, message.header.timestamp);
    }
}

void Decoder::decode_frame(std::span<const std::byte> buffer, int64_t timestamp) {
    if (is_parameter_sets(buffer)) {
        ComPtr<IMFSample> parameter_sets_sample;

        if (start_timestamp == INT64_MIN) {
            start_timestamp = timestamp;
        }

        int64_t sample_time = get_sample_time(start_timestamp, timestamp);
        std::println("Adding parameter sets with timestamp {}", sample_time);
        parameter_sets_sample = create_sample(buffer.size(), sample_time, 0);
        copy_payload_to_first_buffer(parameter_sets_sample, buffer);

        process_sample(parameter_sets_sample);

        has_parameter_sets = true;
    } else {
        assert(has_parameter_sets);

        int64_t sample_time = get_sample_time(start_timestamp, timestamp);
        ComPtr<IMFSample> sample = create_sample(buffer.size(), sample_time, sample_duration);
        copy_payload_to_first_buffer(sample, buffer);

        process_sample(sample);

        sample = nullptr;
    }

    next_frame_index++;
}

}