#include "internal/graph/planner/realtime/MediaRealtimeInputPlanner.h"
#include "MediaRealtimeTsInputPlanner.h"
#include "internal/graph/nodes/input/MediaRawRtpStreamDescriptorFactory.h"
#include "internal/graph/planner/avsync/MediaAvSyncStartupPolicyPlanner.h"

#include "internal/graph/planner/MediaRtpClockLivenessPolicy.h"
#include "internal/graph/planner/avsync/MediaAvSyncPlan.h"
#include "internal/graph/planner/realtime/MediaRealtimeRequestClassifier.h"
#include "internal/graph/planner/realtime/MediaRealtimeRtpCodecDescriptor.h"
#include "internal/graph/planner/realtime/MediaRawRtpBootstrapPlan.h"
#include "internal/graph/planner/realtime/MediaRawRtpPreparationStoragePlanner.h"
#include "internal/graph/planner/realtime/MediaTsProgramSelector.h"
#include "internal/graph/planner/audio/capability/MediaAudioDecoderCapabilityProvider.h"
#include "internal/graph/protocol/rtp/MediaRtpFmtp.h"
#include "internal/graph/utils/MediaCheckedArithmetic.h"
#include "internal/graph/utils/MediaCodecNameUtils.h"
#include "internal/graph/utils/MediaUrlUtils.h"

#include "internal/graph/runtime/ffmpeg/FFmpegDescriptorMapper.h"
#include <algorithm>
#include <limits>
#include <sstream>
#include <string_view>
#include <type_traits>
#include <utility>

extern "C" {
#include <libavutil/dict.h>
}

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#endif

namespace media::ffmpeg::graph {
namespace {

constexpr bool RealtimeInputLowLatencyProduct = true;

constexpr std::int64_t Millisecond = 1'000'000;

struct MediaRtpInputClockTransportPolicy final {
    bool requireSenderReports;
    bool requireCname;
    int senderReportTimeoutMs;
    int maximumExtrapolationMs;
    int identityEvidenceTimeoutMs;
    MediaRtpClockLossPolicy lossPolicy;
    MediaRtpClockLossPolicy secondaryLossPolicy;
    MediaRtcpCompositionMode rtcpCompositionMode;
};

struct MediaTsSessionOpenSettings final {
    std::string protocolUrl;
    int openTimeoutMs = 0;
    int readTimeoutMs = 0;
    int analyzeDurationUs = 0;
    int probeSizeBytes = 0;
    bool lowLatency = false;
    std::size_t avioBufferBytes = 0;
    std::size_t packetStride = 0;
    std::size_t evidenceCapacity = 0;
    std::size_t pesProvenanceCapacity = 0;
    std::uint64_t maximumPositionRegressionBytes = 0;
};

::media::Result<std::unique_ptr<MediaTsInputSession>> openMpegTsPreflightSession(
    const MediaTsSessionOpenSettings& settings,
    const MediaTsInputSessionOpener& opener)
{
    MediaTsInputSessionOptions options;
    options.protocolUrl = settings.protocolUrl;
    AVDictionary* demuxOptions = nullptr;
    // UDP protocol timeouts become terminal EIO in FFmpeg. Bound only probing;
    // a running graph observes silence through its media activity window.
    options.probeTimeout = std::chrono::milliseconds(settings.openTimeoutMs);
    options.probeReadTimeout = std::chrono::milliseconds(settings.readTimeoutMs);
    av_dict_set(&demuxOptions, "analyzeduration",
                std::to_string(settings.analyzeDurationUs).c_str(), 0);
    av_dict_set(&demuxOptions, "probesize",
                std::to_string(settings.probeSizeBytes).c_str(), 0);
    if (settings.lowLatency) {
        av_dict_set(&demuxOptions, "fflags", "nobuffer", 0);
        av_dict_set(&demuxOptions, "flags", "low_delay", 0);
    }
    options.demuxOptions = demuxOptions;
    options.avioBufferBytes = settings.avioBufferBytes;
    options.packetStride = settings.packetStride;
    options.evidenceCapacity = settings.evidenceCapacity;
    options.pesProvenanceCapacity = settings.pesProvenanceCapacity;
    options.maximumPositionRegressionBytes =
        settings.maximumPositionRegressionBytes;
    auto opened = opener
        ? opener(options)
        : MediaTsInputSession::open(options);
    av_dict_free(&demuxOptions);
    return opened;
}

::media::Result<std::unique_ptr<MediaTsDemuxSession>>
openMpegTsRuntimeSession(
    const MediaTsSessionOpenSettings& settings,
    const MediaTsRuntimeBinding& plannedBinding,
    const MediaTsInputSessionOpener& opener)
{
    auto opened = openMpegTsPreflightSession(settings, opener);
    if (!opened) {
        return ::media::Result<std::unique_ptr<MediaTsDemuxSession>>::failure(
            opened.error());
    }
    auto session = std::move(opened).value();
    std::vector<MediaTsRuntimeStreamFacts> runtimeStreamFacts;
    runtimeStreamFacts.reserve(session->streamSnapshots().size());
    for (const auto& stream : session->streamSnapshots()) {
        runtimeStreamFacts.push_back(MediaTsRuntimeStreamFacts{
            stream.index, stream.streamKind, stream.time.timeBase});
    }
    auto runtimeBinding = MediaTsRuntimeBindingCodec::rebindStreamIndexes(
        plannedBinding, session->programSnapshots(),
        session->programInventory(), runtimeStreamFacts);
    if (!runtimeBinding) {
        return ::media::Result<std::unique_ptr<MediaTsDemuxSession>>::failure(
            runtimeBinding.error());
    }
    if (auto configured = session->configureRuntimeBinding(
            runtimeBinding.value());
        !configured) {
        return ::media::Result<std::unique_ptr<MediaTsDemuxSession>>::failure(
            configured.error());
    }
    return ::media::Result<std::unique_ptr<MediaTsDemuxSession>>::success(
        std::move(session));
}

::media::Result<int> wholeMilliseconds(
    const std::optional<MediaRunningTime>& duration,
    const char* field)
{
    if (!duration || duration->nanoseconds() <= 0 ||
        (duration->nanoseconds() % Millisecond) != 0 ||
        duration->nanoseconds() / Millisecond >
            (std::numeric_limits<int>::max)()) {
        return ::media::Result<int>::failure(
            ::media::ErrorInfo::invalidArgument(
                std::string("Raw RTP A/V sync requires millisecond-aligned ") +
                field));
    }
    return ::media::Result<int>::success(
        static_cast<int>(duration->nanoseconds() / Millisecond));
}

::media::Result<MediaRtpInputClockTransportPolicy> clockTransportPolicy(
    const MediaAvSyncPlan* avSync)
{
    if (!avSync) {
        return ::media::Result<MediaRtpInputClockTransportPolicy>::success({
            true,
            false,
            MediaRtpClockLivenessPolicy::SenderReportTimeoutMs,
            MediaRtpClockLivenessPolicy::MaximumExtrapolationMs,
            MediaRtpClockLivenessPolicy::CnameTimeoutMs,
            MediaRtpClockLossPolicy::WaitForEvidence,
            MediaRtpClockLossPolicy::WaitForEvidence,
            MediaRtcpCompositionMode::ReducedSizeRfc5506});
    }
    if (!avSync->rtpInput || !avSync->rtpInput->input.requireSenderReports ||
        !avSync->rtpInput->input.rtcpCompositionMode ||
        !avSync->rtpInput->input.maximumExtrapolationNs ||
        !avSync->rtpInput->input.clockLossPolicy ||
        !avSync->rtpInput->input.secondaryClockLossPolicy) {
        return ::media::Result<MediaRtpInputClockTransportPolicy>::failure(
            ::media::ErrorInfo::notInitialized(
                "Raw RTP A/V sync requires a complete planner-owned RTCP policy"));
    }
    const auto senderReportTimeout = wholeMilliseconds(
        avSync->rtpInput->input.senderReportTimeoutNs,
        "sender report timeout");
    if (!senderReportTimeout) {
        return ::media::Result<MediaRtpInputClockTransportPolicy>::failure(
            senderReportTimeout.error());
    }
    const auto maximumExtrapolation = wholeMilliseconds(
        avSync->rtpInput->input.maximumExtrapolationNs,
        "maximum extrapolation");
    if (!maximumExtrapolation) {
        return ::media::Result<MediaRtpInputClockTransportPolicy>::failure(
            maximumExtrapolation.error());
    }
    const auto identityEvidenceTimeout = wholeMilliseconds(
        avSync->rtpInput->input.identityEvidenceTimeoutNs,
        "identity evidence timeout");
    if (!identityEvidenceTimeout) {
        return ::media::Result<MediaRtpInputClockTransportPolicy>::failure(
            identityEvidenceTimeout.error());
    }
    const bool paired = avSync->members == MediaTranscodeStreamSet::AudioVideo &&
        avSync->rtpInput->input.streamAssociationMode == MediaAvSyncRtpStreamAssociationMode::PlannedStreamPair;
    const bool single = avSync->members == MediaTranscodeStreamSet::VideoOnly &&
        avSync->rtpInput->input.streamAssociationMode == MediaAvSyncRtpStreamAssociationMode::PlannedSingleStream;
    if (!paired && !single) {
        return ::media::Result<MediaRtpInputClockTransportPolicy>::failure(
            ::media::ErrorInfo::notInitialized(
                "Raw RTP A/V sync stream association mode is missing"));
    }
    return ::media::Result<MediaRtpInputClockTransportPolicy>::success({
        *avSync->rtpInput->input.requireSenderReports,
        false,
        senderReportTimeout.value(),
        maximumExtrapolation.value(),
        identityEvidenceTimeout.value(),
        *avSync->rtpInput->input.clockLossPolicy,
        *avSync->rtpInput->input.secondaryClockLossPolicy,
        *avSync->rtpInput->input.rtcpCompositionMode});
}

} // namespace

::media::Result<MediaPreparedRealtimeInputScan> MediaRealtimeInputPlanner::prepareMpegTs(
    const MediaRealtimeRtpTranscodeRequest& request,
    const MediaTsInputSessionOpener* opener, MediaTsVideoPacketProbe* videoProbe)
{
    if (!MediaRealtimeRequestClassifier::mpegTsUdpInput(request) ||
        (videoProbe && request.parameters.execution.streamSet != MediaTranscodeStreamSet::VideoOnly))
        return ::media::Result<MediaPreparedRealtimeInputScan>::failure(
            ::media::ErrorInfo::invalidArgument("Invalid MPEG-TS preflight input or video probe stream set"));
    if (auto status = MediaRtpInputWaitPlan::validateInput(request.input); !status)
        return ::media::Result<MediaPreparedRealtimeInputScan>::failure(status.error());
    const auto policy = MediaRealtimeTsInputPlanner::policy(request);
    if (!policy) return ::media::Result<MediaPreparedRealtimeInputScan>::failure(policy.error());
    const auto probeBytes = static_cast<std::uint64_t>(*request.input.probeSizeBytes);

    const MediaTsSessionOpenSettings openSettings{
        request.input.url,
        *request.input.openTimeoutMs,
        *request.input.readTimeoutMs,
        *request.input.analyzeDurationUs,
        *request.input.probeSizeBytes,
        RealtimeInputLowLatencyProduct,
        policy.value().avioBufferBytes,
        policy.value().packetSize,
        policy.value().evidenceTimelineCapacity,
        policy.value().pesProvenanceCapacity,
        policy.value().maximumPacketPositionRegressionBytes};
    const MediaTsInputSessionOpener sessionOpener =
        opener ? *opener : MediaTsInputSessionOpener{};
    auto opened = openMpegTsPreflightSession(openSettings, sessionOpener);
    if (!opened) return ::media::Result<MediaPreparedRealtimeInputScan>::failure(opened.error());
    auto session = std::move(opened).value();

    const FFmpegInputStreamSnapshot* video = nullptr;
    const FFmpegInputStreamSnapshot* audio = nullptr;
    for (const auto& stream : session->streamSnapshots()) {
        if (!video && stream.streamKind == MediaStreamKind::Video) video = &stream;
        if (request.parameters.execution.streamSet ==
                MediaTranscodeStreamSet::AudioVideo &&
            !audio && stream.streamKind == MediaStreamKind::Audio) {
            audio = &stream;
        }
    }
    if (!video ||
        (request.parameters.execution.streamSet == MediaTranscodeStreamSet::AudioVideo &&
         !audio)) {
        return ::media::Result<MediaPreparedRealtimeInputScan>::failure(
            ::media::ErrorInfo::notInitialized("MPEG-TS selected A/V streams are incomplete"));
    }
    ::media::Result<MediaTsProgramSelection> selected =
        request.parameters.execution.streamSet ==
            MediaTranscodeStreamSet::AudioVideo
        ? [&]() -> ::media::Result<MediaTsProgramSelection> {
              auto av = MediaTsProgramSelector::selectAudioVideo(
                  session->programSnapshots(), session->programInventory(),
                  video->index, video->time.timeBase,
                  audio->index, audio->time.timeBase);
              if (!av) {
                  return ::media::Result<MediaTsProgramSelection>::failure(
                      av.error());
              }
              return ::media::Result<MediaTsProgramSelection>::success(
                  MediaTsProgramSelection{std::move(av).value()});
          }()
        : [&]() -> ::media::Result<MediaTsProgramSelection> {
              auto videoOnly = MediaTsProgramSelector::selectVideoOnly(
                  session->programSnapshots(), session->programInventory(),
                  video->index, video->time.timeBase);
              if (!videoOnly) {
                  return ::media::Result<MediaTsProgramSelection>::failure(
                      videoOnly.error());
              }
              return ::media::Result<MediaTsProgramSelection>::success(
                  MediaTsProgramSelection{std::move(videoOnly).value()});
          }();
    if (!selected) {
        return ::media::Result<MediaPreparedRealtimeInputScan>::failure(
            selected.error());
    }
    auto runtimeBinding = MediaTsRuntimeBindingCodec::create(
        selected.value(), policy.value().packetOriginPolicy,
        request.parameters.execution.streamSet ==
                MediaTranscodeStreamSet::VideoOnly
            ? MediaTsUnexpectedElementaryPidPolicy::Ignore
            : MediaTsUnexpectedElementaryPidPolicy::Reject,
        policy.value().pesProvenanceCapacity);
    if (!runtimeBinding) {
        return ::media::Result<MediaPreparedRealtimeInputScan>::failure(
            runtimeBinding.error());
    }
    if (auto configured = session->configureRuntimeBinding(
            runtimeBinding.value());
        !configured) {
        return ::media::Result<MediaPreparedRealtimeInputScan>::failure(configured.error());
    }
    const std::size_t durationProbeSelectedPacketLimit =
        static_cast<std::size_t>(
        probeBytes / policy.value().packetSize);
    const std::size_t durationProbeSourcePacketLimit =
        policy.value().pesProvenanceCapacity;
    auto durationProbeBudget = MediaTsDurationProbeBudget::create(
        durationProbeSelectedPacketLimit,
        durationProbeSourcePacketLimit);
    if (!durationProbeBudget) {
        return ::media::Result<MediaPreparedRealtimeInputScan>::failure(
            durationProbeBudget.error());
    }
    if (videoProbe) {
        if (auto started = videoProbe->begin(*video); !started)
            return ::media::Result<MediaPreparedRealtimeInputScan>::failure(started.error());
    }
    auto durationEvidence = session->probeSelectedPacketDurations(
        durationProbeBudget.value(), videoProbe, probeBytes);
    if (!durationEvidence) {
        return ::media::Result<MediaPreparedRealtimeInputScan>::failure(
            durationEvidence.error());
    }
    auto selectedProgram = std::visit(
        [](const auto& selection, const auto& evidence)
            -> ::media::Result<MediaTsSelectedProgramPlan> {
            using Selection = std::decay_t<decltype(selection)>;
            using Evidence = std::decay_t<decltype(evidence)>;
            if constexpr (
                std::is_same_v<Selection, MediaTsVideoOnlyProgramSelection> &&
                std::is_same_v<Evidence, MediaTsVideoOnlyPacketDurationEvidence>) {
                return ::media::Result<MediaTsSelectedProgramPlan>::success(
                    MediaTsVideoOnlySelectedProgramPlan{
                        selection, evidence.video});
            } else if constexpr (
                std::is_same_v<Selection, MediaTsAudioVideoProgramSelection> &&
                std::is_same_v<Evidence, MediaTsAudioVideoPacketDurationEvidence>) {
                return ::media::Result<MediaTsSelectedProgramPlan>::success(
                    MediaTsAudioVideoSelectedProgramPlan{
                        selection, evidence.video, evidence.audio});
            } else {
                return ::media::Result<MediaTsSelectedProgramPlan>::failure(
                    ::media::ErrorInfo::invalidArgument(
                        "MPEG-TS duration evidence stream set conflicts with selection"));
            }
        },
        selected.value(), durationEvidence.value());
    if (!selectedProgram) {
        return ::media::Result<MediaPreparedRealtimeInputScan>::failure(
            selectedProgram.error());
    }
    MediaPreparedRealtimeInputScan result;
    const auto& evidence = std::visit(
        [](const auto& program) -> const MediaTsPacketDurationEvidence& {
            return program.videoPacketDuration;
        },
        selectedProgram.value());
    auto stream = MediaRealtimeTsInputPlanner::videoStream(*video, evidence);
    if (!stream) return ::media::Result<MediaPreparedRealtimeInputScan>::failure(stream.error());
    result.streams.video = std::move(stream).value();
    if (audio) {
        result.streams.hasAudio = true;
        result.streams.audio.streamIndex = audio->index;
        result.streams.audio.codecName = audio->format.codec.codecName;
        result.streams.audio.sampleRate = audio->format.audio.sampleRate;
        result.streams.audio.channels = audio->format.audio.channels;
        result.streams.audio.channelLayout = audio->format.audio.channelLayout;
        result.streams.audio.sampleFormat = audio->format.audio.sampleFormat;
        auto profile = MediaAudioProfile::fromCodecProfile(
            audio->format.codec.codecName, audio->format.codec.profile);
        if (!profile) return ::media::Result<MediaPreparedRealtimeInputScan>::failure(profile.error());
        result.streams.audio.profile = profile.value();
        result.streams.audio.bitrateBitsPerSecond = audio->format.codec.bitrate;
        auto codecParameters = audio->cloneCodecParameters();
        if (!codecParameters) {
            return ::media::Result<MediaPreparedRealtimeInputScan>::failure(
                codecParameters.error());
        }
        auto decoder = MediaAudioDecoderCapabilityProvider::verifyAacAdts(
            *codecParameters.value());
        if (!decoder) {
            return ::media::Result<MediaPreparedRealtimeInputScan>::failure(
                decoder.error());
        }
        result.streams.audio.maximumAccessUnitSamples = static_cast<int>(
            decoder.value().maximumOutputBlockInputSamples);
        result.streams.audio.selectedDecoder = std::move(decoder).value();
    }
    const auto plannedBinding = runtimeBinding.value();
    MediaTsSessionHandoff handoff = MediaTsReusePreflight{};
    if (!videoProbe) {
        handoff = [openSettings, plannedBinding, sessionOpener]() mutable {
            return openMpegTsRuntimeSession(
                openSettings, plannedBinding, sessionOpener);
        };
    }
    auto prepared = MediaPreparedRealtimeInput::createMpegTs(std::move(session), std::move(handoff));
    if (!prepared) return ::media::Result<MediaPreparedRealtimeInputScan>::failure(prepared.error());
    result.prepared = std::move(prepared).value();
    result.selectedTsProgram = std::move(selectedProgram).value();
    return ::media::Result<MediaPreparedRealtimeInputScan>::success(std::move(result));
}

namespace {

struct NumericUnicastAddress final {
    MediaIpAddressFamily family;
    std::string text;
};

::media::Result<NumericUnicastAddress> numericUnicastAddress(
    const std::string& host, const std::string& owner)
{
    const bool bracketed = host.size() >= 2 && host.front() == '[' && host.back() == ']';
    const std::string text = bracketed ? host.substr(1, host.size() - 2) : host;
    in_addr ipv4{};
    if (!bracketed && inet_pton(AF_INET, text.c_str(), &ipv4) == 1) {
        const uint32_t value = ntohl(ipv4.s_addr);
        const uint8_t first = static_cast<uint8_t>(value >> 24);
        if (first == 0 || first >= 224) {
            return ::media::Result<NumericUnicastAddress>::failure(
                ::media::ErrorInfo::invalidArgument(owner + " requires numeric unicast address"));
        }
        return ::media::Result<NumericUnicastAddress>::success(
            NumericUnicastAddress{MediaIpAddressFamily::Ipv4, text});
    }
    in6_addr ipv6{};
    if (bracketed && inet_pton(AF_INET6, text.c_str(), &ipv6) == 1) {
        if (IN6_IS_ADDR_MULTICAST(&ipv6) || IN6_IS_ADDR_UNSPECIFIED(&ipv6)) {
            return ::media::Result<NumericUnicastAddress>::failure(
                ::media::ErrorInfo::invalidArgument(owner + " requires numeric unicast address"));
        }
        return ::media::Result<NumericUnicastAddress>::success(
            NumericUnicastAddress{MediaIpAddressFamily::Ipv6, text});
    }
    return ::media::Result<NumericUnicastAddress>::failure(
        ::media::ErrorInfo::invalidArgument(owner + " requires numeric IPv4 or bracketed IPv6 unicast address"));
}

::media::Result<MediaRtpUrlEndpoint> endpoint(
    const MediaRealtimeRtpInputMetadata& metadata,
    const std::string& owner)
{
    auto parsed = parseRtpUdpUrlEndpoint(metadata.url);
    if (!parsed) return ::media::Result<MediaRtpUrlEndpoint>::failure(parsed.error());
    const std::size_t port = parsed.value().port;
    if (port == 0 || port > 65534 || (port % 2) != 0) {
        return ::media::Result<MediaRtpUrlEndpoint>::failure(
            ::media::ErrorInfo::invalidArgument(owner + " port must be an even port in range 1..65534"));
    }
    auto address = numericUnicastAddress(parsed.value().host, owner);
    if (!address) return ::media::Result<MediaRtpUrlEndpoint>::failure(address.error());
    parsed.value().host = std::move(address.value().text);
    return parsed;
}

MediaRealtimeRtpTransportPlan transportPlan(
    const MediaRtpUrlEndpoint& endpoint,
    const MediaRealtimeRtpInputMetadata& metadata,
    const MediaRealtimeRtpCodecDescriptor& descriptor,
    const MediaRawRtpBootstrapPlan& bootstrap,
    int cancellableReadTimeoutMs,
    const MediaRtpInputClockTransportPolicy& clockPolicy,
    MediaRtpClockLossPolicy lossPolicy)
{
    const bool ipv6 = endpoint.host.find(':') != std::string::npos;
    return MediaRealtimeRtpTransportPlan{
        ipv6 ? MediaIpAddressFamily::Ipv6 : MediaIpAddressFamily::Ipv4,
        endpoint.host,
        endpoint.port,
        static_cast<uint16_t>(endpoint.port + 1),
        static_cast<uint8_t>(*metadata.payloadType),
        descriptor.clockRate,
        bootstrap.socketReceiveBufferBytes(),
        static_cast<int>(bootstrap.maximumDatagramBytes()),
        bootstrap.reorderWindowPackets(),
        bootstrap.maximumReorderDelayMilliseconds(),
        cancellableReadTimeoutMs,
        clockPolicy.requireSenderReports,
        clockPolicy.requireCname,
        clockPolicy.senderReportTimeoutMs,
        clockPolicy.maximumExtrapolationMs,
        clockPolicy.identityEvidenceTimeoutMs,
        lossPolicy,
        clockPolicy.rtcpCompositionMode, std::nullopt, bootstrap.inputWait()
    };
}

void fillNodePlan(
    const MediaRealtimeRtpTranscodeRequest& request,
    std::string_view url,
    std::string_view sdpText,
    const MediaRealtimeRtpTransportPlan* transport,
    const MediaRtpDepacketizerConfig* depacketizer,
    const MediaPreparedRtpAccessUnitEnvelope* accessUnitEnvelope,
    MediaRealtimeRtpInputNodePlan& node)
{
    node.url.assign(url);
    node.sdpText.assign(sdpText);
    node.rtspTransport = request.input.rtspTransport;
    node.openTimeoutMs = *request.input.openTimeoutMs;
    node.readTimeoutMs = *request.input.readTimeoutMs;
    node.analyzeDurationUs = *request.input.analyzeDurationUs;
    node.probeSizeBytes = *request.input.probeSizeBytes;
    node.lowLatency = RealtimeInputLowLatencyProduct;
    node.mediaId = request.mediaId;
    if (transport) node.rtpTransport.emplace(*transport); else node.rtpTransport.reset();
    if (depacketizer) node.rtpDepacketizer.emplace(*depacketizer); else node.rtpDepacketizer.reset();
    if (accessUnitEnvelope) node.rtpAccessUnitEnvelope.emplace(*accessUnitEnvelope); else node.rtpAccessUnitEnvelope.reset();
}

} // namespace

::media::Result<MediaRealtimeRawInputPlan> MediaRealtimeInputPlanner::planRawRtp(
    const MediaRealtimeRtpTranscodeRequest& request,
    const MediaAvSyncPlan* avSync)
{
    if (auto status = MediaRtpInputWaitPlan::validateInput(request.input); !status)
        return ::media::Result<MediaRealtimeRawInputPlan>::failure(status.error());
    if (!request.input.readTimeoutMs || *request.input.readTimeoutMs <= 0 ||
        !request.input.probeSizeBytes || *request.input.probeSizeBytes <= 0 ||
        !request.input.analyzeDurationUs ||
        *request.input.analyzeDurationUs <= 0) {
        return ::media::Result<MediaRealtimeRawInputPlan>::failure(
            ::media::ErrorInfo::invalidArgument(
                "Raw RTP input requires explicit positive read, probe-byte, and analysis-duration facts"));
    }
    if (request.parameters.execution.streamSet == MediaTranscodeStreamSet::AudioVideo &&
        !avSync) {
        return ::media::Result<MediaRealtimeRawInputPlan>::failure(
            ::media::ErrorInfo::invalidArgument(
                "Raw RTP A/V input requires an explicit synchronization plan"));
    }
    auto selectedClockPolicy = clockTransportPolicy(avSync);
    if (!selectedClockPolicy) {
        return ::media::Result<MediaRealtimeRawInputPlan>::failure(
            selectedClockPolicy.error());
    }
    auto videoDescriptor = MediaRealtimeRtpCodecRegistry::describe(MediaStreamKind::Video, request.input.videoRtp);
    if (!videoDescriptor) return ::media::Result<MediaRealtimeRawInputPlan>::failure(videoDescriptor.error());
    auto videoEndpoint = endpoint(request.input.videoRtp, "Raw RTP video");
    if (!videoEndpoint) return ::media::Result<MediaRealtimeRawInputPlan>::failure(videoEndpoint.error());
    const MediaIpAddressFamily videoAddressFamily =
        videoEndpoint.value().host.find(':') != std::string::npos
        ? MediaIpAddressFamily::Ipv6 : MediaIpAddressFamily::Ipv4;
    auto inputWait = MediaRtpInputWaitPlan::plan(
        request.input.inputLatencyMs, *request.input.analyzeDurationUs);
    if (!inputWait) return ::media::Result<MediaRealtimeRawInputPlan>::failure(inputWait.error());
    auto videoBootstrap = MediaRawRtpBootstrapPlan::create(
        videoAddressFamily,
        static_cast<std::size_t>(*request.input.probeSizeBytes),
        inputWait.value());
    if (!videoBootstrap) {
        return ::media::Result<MediaRealtimeRawInputPlan>::failure(
            videoBootstrap.error());
    }

    MediaRealtimeRawInputPlan result;
    result.videoUrl = request.input.videoRtp.url;
    result.videoSdp.clear();
    result.video.streamIndex = MediaRealtimeRawInputPlan::VideoStreamIndex;
    result.video.codecName = videoDescriptor.value().codecName;
    result.videoTransport = transportPlan(
        videoEndpoint.value(), request.input.videoRtp, videoDescriptor.value(),
        videoBootstrap.value(),
        *request.input.readTimeoutMs, selectedClockPolicy.value(),
        selectedClockPolicy.value().lossPolicy);
    auto videoDepacketizer = MediaRealtimeRtpCodecRegistry::planDepacketizerConfig(
        MediaStreamKind::Video, request.input.videoRtp, videoDescriptor.value());
    if (!videoDepacketizer) {
        return ::media::Result<MediaRealtimeRawInputPlan>::failure(
            videoDepacketizer.error());
    }
    result.videoDepacketizer = std::move(videoDepacketizer).value();
    auto sourceDescriptor = MediaRawRtpStreamDescriptorFactory::create(result.videoDepacketizer);
    if (!sourceDescriptor) return ::media::Result<MediaRealtimeRawInputPlan>::failure(sourceDescriptor.error());
    const auto* sourceStream = sourceDescriptor.value()->inputStreamSnapshot(0);
    if (!sourceStream) return ::media::Result<MediaRealtimeRawInputPlan>::failure(
        ::media::ErrorInfo::notInitialized("raw RTP video descriptor has no stream snapshot"));
    auto sourceParameters = sourceStream->cloneCodecParameters();
    if (!sourceParameters) return ::media::Result<MediaRealtimeRawInputPlan>::failure(sourceParameters.error());
    result.video.sourceColorRange = sourceParameters.value()->color_range;
    auto videoAccessUnitEnvelope =
        MediaPreparedRtpAccessUnitEnvelopePlanner::plan(
            result.videoDepacketizer,
            static_cast<std::uint64_t>(result.videoTransport.maximumDatagramBytes));
    if (!videoAccessUnitEnvelope) {
        return ::media::Result<MediaRealtimeRawInputPlan>::failure(
            videoAccessUnitEnvelope.error());
    }
    result.videoAccessUnitEnvelope =
        std::move(videoAccessUnitEnvelope).value();

    if (request.parameters.execution.streamSet == MediaTranscodeStreamSet::AudioVideo) {
        auto audioDescriptor = MediaRealtimeRtpCodecRegistry::describe(MediaStreamKind::Audio, request.input.audioRtp);
        if (!audioDescriptor) return ::media::Result<MediaRealtimeRawInputPlan>::failure(audioDescriptor.error());
        auto audioEndpoint = endpoint(request.input.audioRtp, "Raw RTP audio");
        if (!audioEndpoint) return ::media::Result<MediaRealtimeRawInputPlan>::failure(audioEndpoint.error());
        const MediaIpAddressFamily audioAddressFamily =
            audioEndpoint.value().host.find(':') != std::string::npos
            ? MediaIpAddressFamily::Ipv6 : MediaIpAddressFamily::Ipv4;
        auto audioBootstrap = MediaRawRtpBootstrapPlan::create(
            audioAddressFamily,
            static_cast<std::size_t>(*request.input.probeSizeBytes),
            inputWait.value());
        if (!audioBootstrap) {
            return ::media::Result<MediaRealtimeRawInputPlan>::failure(
                audioBootstrap.error());
        }
        result.audioUrl = request.input.audioRtp.url;
        result.audioSdp.clear();
        MediaInputAudioStreamInfo audio;
        audio.streamIndex = MediaRealtimeRawInputPlan::AudioStreamIndex;
        audio.codecName = audioDescriptor.value().codecName;
        audio.sampleRate = audioDescriptor.value().clockRate;
        audio.channels = audioDescriptor.value().channels;
        audio.channelLayout = audio.channels == 1 ? "mono" : "stereo";
        audio.sampleFormat = "unknown";
        audio.profile = audioDescriptor.value().audioProfile;
        ::media::Result<MediaSelectedAudioDecoder> decoder =
            ::media::Result<MediaSelectedAudioDecoder>::failure(
                ::media::ErrorInfo::unsupported(
                    "Raw RTP audio decoder capability is not supported"));
        if (audioDescriptor.value().codecName == "aac") {
            auto fmtp = parseRtpFmtp(*request.input.audioRtp.fmtp);
            if (!fmtp) {
                return ::media::Result<MediaRealtimeRawInputPlan>::failure(
                    fmtp.error());
            }
            const auto config = fmtp.value().find("config");
            if (config == fmtp.value().end()) {
                return ::media::Result<MediaRealtimeRawInputPlan>::failure(
                    ::media::ErrorInfo::notInitialized(
                        "Raw RTP AAC decoder configuration is missing"));
            }
            auto configBytes = decodeRtpFmtpHex(config->second);
            if (!configBytes) {
                return ::media::Result<MediaRealtimeRawInputPlan>::failure(
                    configBytes.error());
            }
            decoder = MediaAudioDecoderCapabilityProvider::
                verifyAacAudioSpecificConfig(
                    audio.sampleRate, audio.channels, configBytes.value());
        } else if (audioDescriptor.value().codecName == "opus") {
            decoder = MediaAudioDecoderCapabilityProvider::verifyOpusRtp(
                audio.sampleRate, audio.channels,
                audioDescriptor.value().maximumAccessUnitDurationRtpTicks);
        }
        if (!decoder) {
            return ::media::Result<MediaRealtimeRawInputPlan>::failure(
                decoder.error());
        }
        if (decoder.value().maximumOutputBlockInputSamples !=
            audioDescriptor.value().maximumAccessUnitDurationRtpTicks) {
            return ::media::Result<MediaRealtimeRawInputPlan>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "selected audio decoder block conflicts with RTP packetization"));
        }
        audio.maximumAccessUnitSamples = static_cast<int>(
            decoder.value().maximumOutputBlockInputSamples);
        audio.selectedDecoder = std::move(decoder).value();
        result.audio = std::move(audio);
        result.audioTransport = transportPlan(
            audioEndpoint.value(), request.input.audioRtp, audioDescriptor.value(),
            audioBootstrap.value(),
            *request.input.readTimeoutMs, selectedClockPolicy.value(),
            selectedClockPolicy.value().secondaryLossPolicy);
        auto audioDepacketizer = MediaRealtimeRtpCodecRegistry::planDepacketizerConfig(
            MediaStreamKind::Audio, request.input.audioRtp, audioDescriptor.value());
        if (!audioDepacketizer) {
            return ::media::Result<MediaRealtimeRawInputPlan>::failure(
                audioDepacketizer.error());
        }
        result.audioDepacketizer = std::move(audioDepacketizer).value();
        auto audioAccessUnitEnvelope =
            MediaPreparedRtpAccessUnitEnvelopePlanner::plan(
                *result.audioDepacketizer,
                static_cast<std::uint64_t>(
                    result.audioTransport->maximumDatagramBytes));
        if (!audioAccessUnitEnvelope) {
            return ::media::Result<MediaRealtimeRawInputPlan>::failure(
                audioAccessUnitEnvelope.error());
        }
        result.audioAccessUnitEnvelope =
            std::move(audioAccessUnitEnvelope).value();
    }
    return ::media::Result<MediaRealtimeRawInputPlan>::success(std::move(result));
}

::media::Status MediaRealtimeInputPlanner::planRtpDecoderDelivery(
    MediaRealtimeRtpInputNodePlan& input, MediaRational sourceFrameRate)
{
    if (input.requiresPreparedInput != true || !input.rtpTransport || input.rtpTransport->clockRate <= 0 ||
        !input.rtpDepacketizer || input.rtpDepacketizer->streamKind != MediaStreamKind::Video ||
        sourceFrameRate.num <= 0 || sourceFrameRate.den <= 0)
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Ordered RTP handoff requires prepared video, RTP clock and observed source cadence"));
    // The exclusive presentation end of the last picture must be expressed
    // in the source RTP time base, independently of the output frame rate.
    auto ticks = MediaCheckedArithmetic::ceilScale(input.rtpTransport->clockRate,
        sourceFrameRate.den, sourceFrameRate.num, "RTP source picture duration");
    if (!ticks) return ::media::Status::failure(ticks.error());
    if (ticks.value() > static_cast<std::uint64_t>((std::numeric_limits<std::int64_t>::max)()))
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument("RTP source picture duration overflow"));
    input.rtpPacketDelivery = MediaRtpPacketDelivery::ReceiverTimedDecoderDrain;
    input.rtpDecoderFrameTicks = static_cast<std::int64_t>(ticks.value());
    return ::media::Status::success();
}

void MediaRealtimeInputPlanner::applyNodePlans(
    const MediaRealtimeRtpTranscodeRequest& request,
    const MediaRealtimeRawInputPlan* raw,
    MediaRealtimeRtpTranscodePlanningDraft& plan)
{
    if (request.input.type == RealtimeInputType::Hdmi) {
        plan.input.mediaId = request.mediaId;
        return;
    }
    fillNodePlan(request,
                 raw ? std::string_view{raw->videoUrl} : std::string_view{request.input.url},
                 raw ? std::string_view{raw->videoSdp} : std::string_view{},
                 raw ? &raw->videoTransport : nullptr,
                 raw ? &raw->videoDepacketizer : nullptr,
                 raw ? &raw->videoAccessUnitEnvelope : nullptr,
                 plan.input);
    if (raw && raw->audio) {
        auto& audioInput = plan.isolatedAudioInput.emplace();
        fillNodePlan(request, raw->audioUrl, raw->audioSdp,
                     raw->audioTransport ? &*raw->audioTransport : nullptr,
                     raw->audioDepacketizer ? &*raw->audioDepacketizer : nullptr,
                     raw->audioAccessUnitEnvelope ? &*raw->audioAccessUnitEnvelope : nullptr,
                     audioInput);
    }
}

::media::Status MediaRealtimeInputPlanner::applyNetworkOptions(
    const MediaRealtimeRtpTranscodeRequest& request, MediaPipelinePlannerOptions& plannerOptions)
{
    if (!request.input.openTimeoutMs || !request.input.readTimeoutMs ||
        !request.input.analyzeDurationUs || !request.input.probeSizeBytes)
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument("Incomplete network input options"));
    plannerOptions.rtspTransport = request.input.rtspTransport;
    plannerOptions.openTimeoutMs = *request.input.openTimeoutMs;
    plannerOptions.readTimeoutMs = *request.input.readTimeoutMs;
    plannerOptions.analyzeDurationUs = *request.input.analyzeDurationUs;
    plannerOptions.probeSizeBytes = *request.input.probeSizeBytes;
    return ::media::Status::success();
}

::media::Result<MediaPreparedRealtimeInputScan> MediaRealtimeInputPlanner::prepare(
    const MediaRealtimeRtpTranscodeRequest& request,
    const MediaPipelinePlannerOptions& options,
    const MediaRealtimePreflightIo* io)
{
    if (MediaRealtimeRequestClassifier::mpegTsUdpInput(request)) {
        if (io && !io->openMpegTs) {
            return ::media::Result<MediaPreparedRealtimeInputScan>::failure(
                ::media::ErrorInfo::invalidArgument("MPEG-TS preflight opener is required"));
        }
        return prepareMpegTs(
            request, io ? &io->openMpegTs : nullptr, nullptr);
    }
    if (auto status = MediaRtpInputWaitPlan::validateInput(request.input); !status)
        return ::media::Result<MediaPreparedRealtimeInputScan>::failure(status.error());
    if (request.input.type == RealtimeInputType::Hdmi) {
        using Scan = ::media::Result<MediaPreparedRealtimeInputScan>;
        auto device = MediaPreparedRealtimeInput::openCapture(request.input.captureDeviceId);
        if (!device) return Scan::failure(device.error());
        const auto& facts = *device.value().captureFacts();
        MediaPreparedRealtimeInputScan scan;
        scan.streams.video.streamIndex = 0;
        scan.streams.video.codecName = "rawvideo";
        scan.streams.video.suppliedFrameFormat = facts.pixelFormat;
        scan.streams.video.suppliedSurfaceFormat = facts.hardwareSurfaceFormat;
        scan.streams.video.suppliedFrameBytes = facts.videoImageBytes;
        scan.streams.video.width = facts.width;
        scan.streams.video.height = facts.height;
        scan.streams.video.frameRate = {facts.frameRate.num, facts.frameRate.den};
        scan.streams.hasAudio = facts.audio.has_value();
        if (facts.audio) {
            AVCodecParameters parameters{};
            facts.audio->describe(parameters);
            const auto descriptor = FFmpegDescriptorMapper::fromCodecParameters(&parameters);
            av_channel_layout_uninit(&parameters.ch_layout);
            const auto codec = parameters.codec_id;
            if (codec == AV_CODEC_ID_NONE)
                return Scan::failure(::media::ErrorInfo::unsupported("capture sample format has no PCM codec descriptor"));
            scan.streams.audio.streamIndex = scan.streams.video.streamIndex + 1;
            scan.streams.audio.codecName = avcodec_get_name(codec);
            scan.streams.audio.profile = MediaAudioProfile::notApplicable();
            scan.streams.audio.channelLayout = descriptor.audio.channelLayout;
            scan.streams.audio.sampleRate = facts.audio->sampleRate;
            scan.streams.audio.channels = facts.audio->channels;
            scan.streams.audio.suppliedFrames = MediaAudioFrameGeometry{descriptor.audio.sampleFormat,
                descriptor.audio.channelLayout, facts.audio->sampleRate, facts.audio->channels, facts.audio->periodSamples};
            scan.streams.audio.sampleFormat = av_get_sample_fmt_name(facts.audio->format);
        }
        scan.prepared = std::move(device.value());
        return Scan::success(std::move(scan));
    }
    auto startup =
        MediaAvSyncStartupPolicyPlanner::planInputPreflight(request);
    if (!startup) {
        return ::media::Result<MediaPreparedRealtimeInputScan>::failure(
            startup.error());
    }
    return io
        ? MediaPipelineCapabilityScanner::prepareRealtimeInput(
              request.input.url, options, *request.parameters.execution.streamSet,
              io->openGeneric, request, startup.value())
        : MediaPipelineCapabilityScanner::prepareRealtimeInput(
              request.input.url, options, *request.parameters.execution.streamSet,
              request, startup.value());
}

::media::Result<MediaPreparedRawRtpProbe>
MediaRealtimeInputPlanner::prepareRawRtpVideo(
    const MediaRealtimeInputConfig& input,
    MediaTranscodeStreamSet streamSet, std::stop_token cancellation,
    const MediaPreparationStorageScope& scope, MediaRtpVideoPreparationIntent timingIntent)
{
    if (auto status = MediaRtpInputWaitPlan::validateInput(input); !status)
        return ::media::Result<MediaPreparedRawRtpProbe>::failure(status.error());
    const auto& metadata = input.videoRtp;
    if (!metadata.payloadType || !metadata.clockRate ||
        !input.openTimeoutMs || !input.readTimeoutMs ||
        !input.analyzeDurationUs || !input.probeSizeBytes) {
        return ::media::Result<MediaPreparedRawRtpProbe>::failure(
            ::media::ErrorInfo::invalidArgument(
                "raw RTP video preparation requires explicit RTP identity and probe limits"));
    }
    auto parsedEndpoint = endpoint(metadata, "Raw RTP video probe");
    if (!parsedEndpoint) {
        return ::media::Result<MediaPreparedRawRtpProbe>::failure(
            parsedEndpoint.error());
    }
    const bool ipv6 = parsedEndpoint.value().host.find(':') !=
        std::string::npos;
    const MediaIpAddressFamily videoAddressFamily =
        ipv6 ? MediaIpAddressFamily::Ipv6 : MediaIpAddressFamily::Ipv4;
    auto inputWait = MediaRtpInputWaitPlan::plan(input.inputLatencyMs, *input.analyzeDurationUs);
    if (!inputWait) return ::media::Result<MediaPreparedRawRtpProbe>::failure(inputWait.error());
    auto videoBootstrap = MediaRawRtpBootstrapPlan::create(
        videoAddressFamily,
        static_cast<std::size_t>(*input.probeSizeBytes),
        inputWait.value());
    if (!videoBootstrap) {
        return ::media::Result<MediaPreparedRawRtpProbe>::failure(
            videoBootstrap.error());
    }
    MediaRawRtpProbePlan plan(timingIntent);
    MediaRawRtpPreparedStreamPlan videoProbeStream{
        MediaRtpUdpTransportConfig{
            videoAddressFamily,
            parsedEndpoint.value().host,
            parsedEndpoint.value().port,
            static_cast<std::uint16_t>(parsedEndpoint.value().port + 1),
            videoBootstrap.value().socketReceiveBufferBytes(),
            videoBootstrap.value().maximumDatagramBytes(),
            *input.readTimeoutMs,
            nullptr},
        MediaPreparedRawRtpIdentity{
            MediaStreamKind::Video,
            canonicalCodecName(metadata.codecName),
            static_cast<std::uint8_t>(*metadata.payloadType),
            *metadata.clockRate}};
    if (streamSet == MediaTranscodeStreamSet::AudioVideo) {
        const auto& audio = input.audioRtp;
        if (!audio.payloadType || !audio.clockRate) {
            return ::media::Result<MediaPreparedRawRtpProbe>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "raw RTP automatic signaling requires explicit companion audio identity"));
        }
        auto audioEndpoint = endpoint(audio, "Raw RTP companion audio");
        if (!audioEndpoint) {
            return ::media::Result<MediaPreparedRawRtpProbe>::failure(
                audioEndpoint.error());
        }
        const bool audioIpv6 = audioEndpoint.value().host.find(':') !=
            std::string::npos;
        const MediaIpAddressFamily audioAddressFamily =
            audioIpv6 ? MediaIpAddressFamily::Ipv6
                      : MediaIpAddressFamily::Ipv4;
        auto audioBootstrap = MediaRawRtpBootstrapPlan::create(
            audioAddressFamily,
            static_cast<std::size_t>(*input.probeSizeBytes),
            inputWait.value());
        if (!audioBootstrap) {
            return ::media::Result<MediaPreparedRawRtpProbe>::failure(
                audioBootstrap.error());
        }
        MediaRawRtpPreparedStreamPlan audioProbeStream{
            MediaRtpUdpTransportConfig{
                audioAddressFamily,
                audioEndpoint.value().host,
                audioEndpoint.value().port,
                static_cast<std::uint16_t>(audioEndpoint.value().port + 1),
                audioBootstrap.value().socketReceiveBufferBytes(),
                audioBootstrap.value().maximumDatagramBytes(),
                *input.readTimeoutMs,
                nullptr},
            MediaPreparedRawRtpIdentity{
                MediaStreamKind::Audio,
                canonicalCodecName(audio.codecName),
                static_cast<std::uint8_t>(*audio.payloadType),
                *audio.clockRate}};
        plan.streams = MediaRawRtpProbePlan::AudioVideo{
            std::move(videoProbeStream), std::move(audioProbeStream)};
    } else {
        plan.streams = MediaRawRtpProbePlan::VideoOnly{
            std::move(videoProbeStream)};
    }
    plan.openTimeoutMs = *input.openTimeoutMs;
    plan.analyzeDurationUs = *input.analyzeDurationUs;
    plan.maximumBufferedBytes =
        static_cast<std::size_t>(*input.probeSizeBytes);
    plan.inputWait = videoBootstrap.value().inputWait();
    const std::string codec = canonicalCodecName(metadata.codecName);
    if (metadata.fmtp) {
        auto signaling = parseRtpVideoSignalingFacts(
            codec, *metadata.fmtp);
        if (!signaling) {
            return ::media::Result<MediaPreparedRawRtpProbe>::failure(
                signaling.error());
        }
        plan.authoritativeVideoSignaling =
            std::move(signaling).value();
    }
    if (codec == "h264") {
        plan.packetizationPolicy =
            MediaRtpVideoPacketizationPolicy::H264NonInterleaved;
    } else if (codec == "hevc") {
        plan.packetizationPolicy =
            MediaRtpVideoPacketizationPolicy::HevcNonInterleavedNoDonl;
    } else {
        return ::media::Result<MediaPreparedRawRtpProbe>::failure(
            ::media::ErrorInfo::unsupported(
                "raw RTP video auto-detection supports only H264 and HEVC"));
    }
    plan.rtcpPolicy = MediaRtcpCompoundPolicy{
        MediaRtcpCompositionMode::ReducedSizeRfc5506, false};
    auto storage = std::visit([&](const auto& streams) {
        std::vector<std::size_t> bounds{streams.video.transport.maximumDatagramBytes};
        if constexpr (requires { streams.audio; }) bounds.push_back(streams.audio.transport.maximumDatagramBytes);
        return MediaRawRtpPreparationStoragePlanner::plan(plan.maximumBufferedBytes, bounds);
    }, plan.streams);
    if (!storage) return ::media::Result<MediaPreparedRawRtpProbe>::failure(storage.error());
    plan.storage = std::move(storage).value();
    return MediaRawRtpInputPreparer::prepare(plan, cancellation, scope);
}

} // namespace media::ffmpeg::graph
