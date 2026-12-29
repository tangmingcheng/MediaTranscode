#pragma once

#include "internal/graph/model/MediaFormatDescriptor.h"
#include "internal/graph/model/MediaHardwareDescriptor.h"
#include "internal/graph/model/MediaPayloadKind.h"
#include "internal/graph/model/MediaStreamKind.h"
#include "internal/graph/model/MediaTimeDescriptor.h"
#include "internal/graph/runtime/resource/MediaPreparationStorageBudget.h"
#include "media_transcode/Result.h"

#include "internal/graph/runtime/buffer/MediaDiagnosticName.h"

#include <cstdint>
#include <optional>
#include <string>
#include <memory>

namespace media::ffmpeg::graph {

class MediaGraphPayloadCreditLease;


enum class MediaBufferType {
    Unknown,
    FormatContext,
    CodecContext,
    CodecParameters,
    Packet,
    Frame,
    HardwareFrame,
    Control,
    Event,
    OutputByteSink,
    ProjectMpegTsRuntimePlan,
    TsAccessUnit,
    RawRtpPreparedInput,
    ScheduledDatagramBatch,
    WireDatagramBatch,
    ScheduledWireDatagramBatch,
    DatagramShapingPlan,
    DatagramTransportPlan,
    MpegTsProtocolDatagramBatch,
    CaptureInput
};

enum class MediaBufferFlag : uint32_t {
    None = 0,
    Eof = 1u << 0,
    Flush = 1u << 1,
    KeyFrame = 1u << 2,
    Discontinuity = 1u << 3,
    Corrupt = 1u << 4,
    Dropped = 1u << 5,
    HardwareBacked = 1u << 6,
    // An independently decodable picture following a broken reference chain.
    // It preserves the clock group and does not end a source generation.
    RandomAccessRecovery = 1u << 7
};

MediaBufferFlag operator|(MediaBufferFlag lhs, MediaBufferFlag rhs) noexcept;
MediaBufferFlag operator&(MediaBufferFlag lhs, MediaBufferFlag rhs) noexcept;
MediaBufferFlag& operator|=(MediaBufferFlag& lhs, MediaBufferFlag rhs) noexcept;
bool hasFlag(MediaBufferFlag flags, MediaBufferFlag flag) noexcept;

class MediaBuffer {
public:
    virtual ~MediaBuffer() = default;

    MediaBuffer(const MediaBuffer&) = delete;
    MediaBuffer& operator=(const MediaBuffer&) = delete;

    virtual MediaBufferType type() const noexcept = 0;
    virtual std::optional<std::uint64_t> payloadFootprintBytes() const noexcept;

    MediaStreamKind streamKind() const noexcept;
    MediaPayloadKind payloadKind() const noexcept;
    const MediaFormatDescriptor& formatDescriptor() const noexcept;
    const MediaTimeDescriptor& timeDescriptor() const noexcept;
    const MediaHardwareDescriptor& hardwareDescriptor() const noexcept;

    MediaTimeValue pts() const noexcept;
    MediaTimeValue dts() const noexcept;
    MediaDuration duration() const noexcept;

    MediaBufferFlag flags() const noexcept;
    bool isEof() const noexcept;
    bool isFlush() const noexcept;
    bool isKeyFrame() const noexcept;
    bool isHardwareBacked() const noexcept;

    const MediaDiagnosticName& diagnosticName() const noexcept;

    void setStreamKind(MediaStreamKind streamKind) noexcept;
    void setPayloadKind(MediaPayloadKind payloadKind) noexcept;
    void setFormatDescriptor(MediaFormatDescriptor descriptor);
    void setTimeDescriptor(MediaTimeDescriptor descriptor) noexcept;
    void setHardwareDescriptor(MediaHardwareDescriptor descriptor);
    void setTimestamps(MediaTimeValue pts, MediaTimeValue dts, MediaDuration duration) noexcept;
    void setFlags(MediaBufferFlag flags) noexcept;
    void addFlags(MediaBufferFlag flags) noexcept;
    void setDiagnosticName(MediaDiagnosticName name);

    ::media::Status attachPreparationPayloadStorage(
        std::shared_ptr<MediaPreparationStorageLease> storage) noexcept;
    ::media::Status transferPayloadOwnershipTo(MediaBuffer& target) noexcept;
    // A successful graph reservation replaces preparation ownership atomically.
    ::media::Status attachPayloadCredit(
        std::shared_ptr<MediaGraphPayloadCreditLease> credit) noexcept;
    const std::shared_ptr<MediaGraphPayloadCreditLease>& payloadCredit()
        const noexcept;
    std::shared_ptr<MediaGraphPayloadCreditLease> takePayloadCredit() noexcept;
    ::media::Status sharePayloadCreditFrom(const MediaBuffer& source) noexcept;

protected:
    MediaBuffer() = default;

private:
    MediaStreamKind m_streamKind = MediaStreamKind::Unknown;
    MediaPayloadKind m_payloadKind = MediaPayloadKind::Unknown;
    MediaFormatDescriptor m_format;
    MediaTimeDescriptor m_time;
    MediaHardwareDescriptor m_hardware;

    MediaTimeValue m_pts = invalidMediaTimeValue;
    MediaTimeValue m_dts = invalidMediaTimeValue;
    MediaDuration m_duration = 0;
    MediaBufferFlag m_flags = MediaBufferFlag::None;
    MediaDiagnosticName m_diagnosticName;
    std::shared_ptr<MediaGraphPayloadCreditLease> m_payloadCredit;
    std::shared_ptr<MediaPreparationStorageLease> m_preparationPayloadStorage;
};

} // namespace media::ffmpeg::graph
