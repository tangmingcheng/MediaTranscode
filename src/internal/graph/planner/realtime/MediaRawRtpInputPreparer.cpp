#include "internal/graph/planner/realtime/MediaRawRtpInputPreparer.h"
#include "internal/graph/protocol/rtp/MediaRtpReorderCursor.h"

#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include "internal/graph/protocol/rtp/MediaRtpPacketParser.h"
#include "internal/graph/protocol/rtp/MediaRtpReorderBuffer.h"
#include "internal/graph/protocol/rtp/MediaRtcpCompoundParser.h"
#include "internal/graph/protocol/rtp/MediaRtpVideoFrameRateObserver.h"
#include "internal/graph/planner/realtime/MediaRtpIngressCapabilityMaterializer.h"
#include "internal/graph/planner/realtime/MediaRtpReceiveGeometry.h"

#include <array>

#include <algorithm>
#include <chrono>
#include <deque>
#include <new>
#include <limits>
#include <memory>
#include <string>
#include <utility>

namespace media::ffmpeg::graph {
namespace {

::media::Result<std::array<MediaRtpReceiveGeometry, 2>> planReceiveGeometries(
    const MediaRtpUdpTransport& transport, std::size_t wireCapacity)
{
    using Result = ::media::Result<std::array<MediaRtpReceiveGeometry, 2>>;
    const auto planChannel = [&](MediaRtpUdpChannel channel)
        -> ::media::Result<MediaRtpReceiveGeometry> {
        const auto socketBytes = transport.effectiveReceiveBufferBytes(channel);
        if (socketBytes <= 0)
            return ::media::Result<MediaRtpReceiveGeometry>::failure(
                ::media::ErrorInfo::invalidArgument("RTP channel lacks socket receive capacity"));
        auto capability = MediaRtpIngressCapabilityMaterializer::materialize(
            static_cast<std::size_t>(socketBytes));
        if (!capability) return ::media::Result<MediaRtpReceiveGeometry>::failure(capability.error());
        return MediaRtpReceiveGeometry::create(capability.value(), wireCapacity,
            transport.maximumDatagramBytes(), channel);
    };
    auto rtp = planChannel(MediaRtpUdpChannel::Rtp);
    if (!rtp) return Result::failure(rtp.error());
    auto rtcp = planChannel(MediaRtpUdpChannel::Rtcp);
    if (!rtcp) return Result::failure(rtcp.error());
    // These are two physical receive arenas, not two reservations of the wire
    // budget. Their combined allocation is charged by preparation storage.
    return Result::success({std::move(rtp).value(), std::move(rtcp).value()});
}

::media::ErrorInfo incompletePreparationError(
    std::string reason,
    const MediaRtpVideoSignalingEvidence& evidence,
    std::size_t packetCount,
    std::size_t datagramBytes,
    bool signalingComplete,
    const MediaRtpVideoFrameRateObserver* cadence)
{
    reason += "; waiting_for=";
    reason += !evidence.ssrc ? "matching_rtp" : !signalingComplete ? "parameter_sets" : "source_cadence";
    reason += " signaling_complete=" + std::to_string(signalingComplete);
    if (cadence) {
        const auto progress = cadence->progress();
        reason += " cadence_reorder_bound=" + (progress.maximumReorderedPictures
            ? std::to_string(*progress.maximumReorderedPictures) : std::string("unbound"));
        reason += " cadence_retained_timestamps=" + std::to_string(progress.retainedTimestamps) +
            " cadence_presentation_timestamps=" + std::to_string(progress.presentationTimestamps) +
            " cadence_required_presentation_timestamps=" + std::to_string(progress.requiredPresentationTimestamps);
    }
    reason += "; matching_rtp_packets=" + std::to_string(packetCount) +
        " matching_datagram_bytes=" + std::to_string(datagramBytes) +
        " parameter_sets=";
    bool emitted = false;
    const auto append = [&reason, &emitted](const char* name, bool present) {
        if (!present) return;
        if (emitted) reason += ",";
        reason += name;
        emitted = true;
    };
    append("vps", evidence.hasVps);
    append("sps", evidence.hasSps);
    append("pps", evidence.hasPps);
    if (!emitted) reason += "none";
    return ::media::ErrorInfo::notInitialized(std::move(reason));
}

::media::ErrorInfo payloadTypeConflictError(
    std::uint8_t expectedPayloadType,
    std::uint8_t observedPayloadType)
{
    return ::media::ErrorInfo::invalidArgument(
        "raw RTP video signaling identity conflict: expected payload type " +
        std::to_string(expectedPayloadType) + " but observed " +
        std::to_string(observedPayloadType));
}

::media::Result<bool> rtcpBelongsToSsrc(
    std::span<const std::uint8_t> datagram,
    const MediaRtcpCompoundPolicy& policy,
    const std::optional<std::uint32_t>& expectedSsrc)
{
    auto parsed = MediaRtcpCompoundParser::parse(datagram, policy);
    if (!parsed) {
        return ::media::Result<bool>::failure(parsed.error());
    }
    if (!expectedSsrc) {
        return ::media::Result<bool>::success(false);
    }
    bool referencesExpected = false;
    const auto requireIdentity = [&](std::uint32_t ssrc) {
        if (ssrc != *expectedSsrc) return false;
        referencesExpected = true;
        return true;
    };
    for (const MediaRtcpPacket& packet : parsed.value()) {
        if (packet.senderReport &&
            !requireIdentity(packet.senderReport->ssrc)) {
            return ::media::Result<bool>::success(false);
        }
        if (packet.receiverReportSsrc &&
            !requireIdentity(*packet.receiverReportSsrc)) {
            return ::media::Result<bool>::success(false);
        }
        for (const MediaRtcpSdesChunk& chunk : packet.sdesChunks) {
            if (!requireIdentity(chunk.ssrc)) {
                return ::media::Result<bool>::success(false);
            }
        }
        for (const std::uint32_t ssrc : packet.byeSources) {
            if (!requireIdentity(ssrc)) {
                return ::media::Result<bool>::success(false);
            }
        }
    }
    return ::media::Result<bool>::success(referencesExpected);
}

} // namespace

::media::Result<MediaPreparedRawRtpProbe> MediaRawRtpInputPreparer::prepare(
    const MediaRawRtpProbePlan& plan, std::stop_token cancellation,
    const MediaPreparationStorageScope& scope) try
{
    const auto& video = std::visit(
        [](const auto& streams) -> const MediaRawRtpPreparedStreamPlan& {
            return streams.video;
        },
        plan.streams);
    const auto* audioVideo = std::get_if<
        MediaRawRtpProbePlan::AudioVideo>(&plan.streams);
    const MediaRawRtpPreparedStreamPlan* audio = audioVideo
        ? &audioVideo->audio
        : nullptr;
    if ((plan.timingIntent != MediaRtpVideoPreparationIntent::CanonicalIntervals &&
         plan.timingIntent != MediaRtpVideoPreparationIntent::SourcePresentation) ||
        plan.openTimeoutMs <= 0 || plan.analyzeDurationUs <= 0 ||
        plan.maximumBufferedBytes == 0 ||
        !plan.inputWait || !plan.packetizationPolicy || !plan.rtcpPolicy ||
        video.identity.streamKind != MediaStreamKind::Video ||
        video.identity.codecName.empty() ||
        video.identity.clockRate <= 0 ||
        plan.maximumBufferedBytes >
            static_cast<std::size_t>((std::numeric_limits<int>::max)())) {
        return ::media::Result<MediaPreparedRawRtpProbe>::failure(
            ::media::ErrorInfo::invalidArgument(
                "raw RTP probe requires explicit positive time and byte limits"));
    }
    if (audio &&
        (audio->identity.streamKind != MediaStreamKind::Audio ||
         audio->identity.codecName.empty() ||
         audio->identity.clockRate <= 0)) {
        return ::media::Result<MediaPreparedRawRtpProbe>::failure(
            ::media::ErrorInfo::invalidArgument(
                "raw RTP companion audio requires complete planned identity and byte capacity"));
    }
    auto observer = MediaRtpVideoSignalingObserver::create(
        video.identity.codecName, video.identity.payloadType,
        video.identity.clockRate,
        *plan.packetizationPolicy, plan.maximumBufferedBytes);
    if (!observer) {
        return ::media::Result<MediaPreparedRawRtpProbe>::failure(
            observer.error());
    }
    std::optional<MediaRtpVideoFrameRateObserver> frameRateObserver;
    if (plan.timingIntent == MediaRtpVideoPreparationIntent::CanonicalIntervals) {
        auto created = MediaRtpVideoFrameRateObserver::create(video.identity.clockRate);
        if (!created) return ::media::Result<MediaPreparedRawRtpProbe>::failure(created.error());
        frameRateObserver.emplace(std::move(created).value());
    }
    if (!plan.storage || plan.storage->maximumObservedWireBytes != plan.maximumBufferedBytes ||
        plan.storage->streamCount != (audio ? 2u : 1u))
        return ::media::Result<MediaPreparedRawRtpProbe>::failure(
            ::media::ErrorInfo::invalidArgument("raw RTP probe requires its matching storage plan"));
    auto byteBudget = MediaRawRtpPreparedByteBudget::create(*plan.storage, scope);
    if (!byteBudget) {
        return ::media::Result<MediaPreparedRawRtpProbe>::failure(
            byteBudget.error());
    }
    auto replayClock =
        std::make_shared<MediaRawRtpPreparedReplayClock>();
    auto videoIngressObservation =
        std::make_shared<MediaRtpIngressObservationCollector>();
    MediaFixedCapacityStorage<MediaPreparedRtpDatagramOwner> buffered{
        plan.storage->maximumDatagramsPerStream, byteBudget.value()->storageResource()};
    std::optional<MediaFixedCapacityStorage<MediaPreparedRtpDatagramOwner>> audioBuffered;
    if (audio) audioBuffered.emplace(plan.storage->maximumDatagramsPerStream,
        byteBudget.value()->storageResource());
    std::optional<MediaRtpUdpTransport> audioTransport;
    std::optional<MediaPreparedRealtimeInput> preparedAudio;
    if (audio) {
        auto openedAudio = MediaRtpUdpTransport::open(
            audio->transport, byteBudget.value()->storageResource());
        if (!openedAudio) {
            return ::media::Result<MediaPreparedRawRtpProbe>::failure(
                openedAudio.error());
        }
        audioTransport.emplace(std::move(openedAudio).value());
    }
    auto opened = MediaRtpUdpTransport::open(
        video.transport, byteBudget.value()->storageResource());
    if (!opened) {
        return ::media::Result<MediaPreparedRawRtpProbe>::failure(
            opened.error());
    }
    MediaRtpUdpTransport transport = std::move(opened).value();
    const auto wireCapacity = byteBudget.value()->snapshot().wireCapacity;
    auto videoGeometries = planReceiveGeometries(transport, wireCapacity);
    if (!videoGeometries)
        return ::media::Result<MediaPreparedRawRtpProbe>::failure(videoGeometries.error());
    if (audio) {
        auto audioGeometries = planReceiveGeometries(*audioTransport, wireCapacity);
        if (!audioGeometries)
            return ::media::Result<MediaPreparedRawRtpProbe>::failure(audioGeometries.error());
        auto createdAudio = MediaPreparedRealtimeInput::createRawRtp({
            byteBudget.value(), std::move(*audioTransport),
            std::move(*audioBuffered),
            audio->identity, std::nullopt, replayClock,
            std::make_shared<MediaRtpIngressObservationCollector>(),
            std::move(audioGeometries).value(), audio->transport.cancellableReadTimeoutMs});
        if (!createdAudio) {
            return ::media::Result<MediaPreparedRawRtpProbe>::failure(
                createdAudio.error());
        }
        preparedAudio.emplace(std::move(createdAudio).value());
        if (auto status = preparedAudio->startRawRtpPreflightCapture();
            !status) {
            return ::media::Result<MediaPreparedRawRtpProbe>::failure(
                status.error());
        }
    }
    // Use the opened RTP channel's descriptor bound, as in the final
    // ingress plan. The pre-open byte budget also covers retained history.
    // Only the delay still requires bootstrap timing during observation.
    const MediaRtpReorderConfig videoProbeReorder{
        videoGeometries.value().front().descriptorCapacity(),
        std::chrono::nanoseconds(plan.inputWait->bootstrapNanoseconds()),
        video.identity.payloadType};
    MediaRtpReorderBuffer reorder(videoProbeReorder);
    std::size_t bufferedBytes = 0;
    std::size_t packetCount = 0;
    std::uint64_t ingressFrontier = 0;
    bool bufferedRtcpValidated = false;

    using Clock = std::chrono::steady_clock;
    const auto startedAt = Clock::now();
    std::optional<Clock::time_point> firstMatchingPacketAt;
    bool signalingComplete =
        plan.authoritativeVideoSignaling.has_value();
    bool reportedDamage = false;
    const auto observeReordered = [&](MediaRtpReorderResult reordered)
        -> ::media::Status {
        MediaRtpReorderCursor cursor(reordered);
        while (const auto event = cursor.next()) {
            if (event->gap) {
                if (event->gap->reason == MediaRtpDiscontinuityReason::SequenceGap) {
                    observer.value().discontinuity();
                    if (frameRateObserver) frameRateObserver->discontinuity();
                }
                continue;
            }
            const auto& packet = *event->packet;
            auto observation = observer.value().observe(packet);
            if (!observation) {
                return ::media::Status::failure(observation.error());
            }
            if (observation.value().epochChanged) {
                if (frameRateObserver) frameRateObserver->discontinuity();
                buffered.clear();
                bufferedBytes = 0;
                packetCount = 0;
                bufferedRtcpValidated = false;
                firstMatchingPacketAt = Clock::now();
                signalingComplete =
                    plan.authoritativeVideoSignaling.has_value();
                videoIngressObservation->reset();
            }
            if (observation.value().sample == MediaRtpVideoSample::Ignored) continue;
            if (observation.value().sample != MediaRtpVideoSample::Continuous && frameRateObserver)
                frameRateObserver->discontinuity();
            if (observation.value().sample == MediaRtpVideoSample::Damaged) {
                if (!reportedDamage && observation.value().damage) {
                    mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State, MediaGraphDiagnosticPhase::PlannerInput,
                        "rtp_video_integrity state=probe_discard ssrc=" + std::to_string(packet.ssrc) +
                        " sequence=" + std::to_string(packet.sequenceNumber) +
                        " timestamp=" + std::to_string(packet.timestamp) +
                        " reason=\"" + std::string(observation.value().damage->reason) + "\"");
                    reportedDamage = true;
                }
                continue;
            }
            signalingComplete =
                plan.authoritativeVideoSignaling.has_value() ||
                signalingComplete || observation.value().complete;
            if (frameRateObserver) {
                if (auto status = frameRateObserver->observe(packet); !status) return status;
                if (signalingComplete && !frameRateObserver->progress().maximumReorderedPictures) {
                    auto bound = [&]() -> ::media::Status {
                        if (plan.authoritativeVideoSignaling)
                            return frameRateObserver->bind(*plan.authoritativeVideoSignaling);
                        auto detected = observer.value().detected(packetCount, bufferedBytes, 0);
                        if (!detected) return ::media::Status::failure(detected.error());
                        return frameRateObserver->bind(detected.value().facts);
                    }();
                    if (!bound) return bound;
                }
            }
        }
        return ::media::Status::success();
    };
    const auto ready = [&] {
        return firstMatchingPacketAt && signalingComplete &&
            (!frameRateObserver || frameRateObserver->frameRate().has_value());
    };
    while (true) {
        if (cancellation.stop_requested()) {
            return ::media::Result<MediaPreparedRawRtpProbe>::failure(
                ::media::ErrorInfo::cancelled("raw RTP source preparation cancelled"));
        }
        if (preparedAudio) {
            if (auto status = preparedAudio->rawRtpCaptureStatus(); !status) {
                return ::media::Result<MediaPreparedRawRtpProbe>::failure(
                    status.error());
            }
        }
        const auto now = Clock::now();
        const auto openElapsed = std::chrono::duration_cast<
            std::chrono::milliseconds>(now - startedAt);
        if (openElapsed.count() >= plan.openTimeoutMs) {
            return ::media::Result<MediaPreparedRawRtpProbe>::failure(
                incompletePreparationError(
                    "raw RTP video preparation reached open timeout",
                    observer.value().evidence(), packetCount, bufferedBytes, signalingComplete,
                    frameRateObserver ? &*frameRateObserver : nullptr));
        }
        if (firstMatchingPacketAt &&
            std::chrono::duration_cast<std::chrono::microseconds>(
                now - *firstMatchingPacketAt).count() >= plan.analyzeDurationUs) {
            // A finite probe cannot receive more evidence after this deadline.
            // Consume one continuous sequence at a time so a gap always resets
            // the observer before any timestamp from the following run.
            if (plan.inputWait->mode() == MediaRtpInputWaitMode::FiniteProbeObservation &&
                reorder.bufferedPackets() != 0) {
                if (auto status = observeReordered(reorder.releaseNextRun()); !status)
                    return ::media::Result<MediaPreparedRawRtpProbe>::failure(status.error());
                if (ready()) break;
                continue;
            }
            return ::media::Result<MediaPreparedRawRtpProbe>::failure(
                incompletePreparationError(
                    "raw RTP video preparation reached analysis limit",
                    observer.value().evidence(), packetCount, bufferedBytes, signalingComplete,
                    frameRateObserver ? &*frameRateObserver : nullptr));
        }

        int timeoutMs = std::min(
            video.transport.cancellableReadTimeoutMs,
            std::max(1, plan.openTimeoutMs -
                static_cast<int>(openElapsed.count())));
        if (firstMatchingPacketAt) {
            const auto analysisElapsedUs =
                std::chrono::duration_cast<std::chrono::microseconds>(
                    now - *firstMatchingPacketAt).count();
            const auto remainingUs =
                static_cast<std::int64_t>(plan.analyzeDurationUs) -
                analysisElapsedUs;
            timeoutMs = std::min(timeoutMs, static_cast<int>(
                std::max<std::int64_t>(1, (remainingUs + 999) / 1000)));
        }
        if (const auto reorderDeadline = reorder.nextDeadline()) {
            const auto remaining = std::chrono::duration_cast<
                std::chrono::milliseconds>(*reorderDeadline - now);
            timeoutMs = std::min(timeoutMs,
                remaining.count() > 0
                    ? static_cast<int>(remaining.count())
                    : 1);
        }
        auto received = transport.receive(timeoutMs);
        if (!received) {
            if (received.error().code == ::media::ErrorCode::WouldBlock) {
                auto expired = reorder.expire(Clock::now());
                if (!expired) {
                    return ::media::Result<MediaPreparedRawRtpProbe>::failure(
                        expired.error());
                }
                if (auto status = observeReordered(
                        std::move(expired).value()); !status) {
                    return ::media::Result<MediaPreparedRawRtpProbe>::failure(
                        status.error());
                }
                if (!signalingComplete) continue;
            } else {
                return ::media::Result<MediaPreparedRawRtpProbe>::failure(
                    received.error());
            }
        } else {
            MediaRtpUdpDatagram datagram = std::move(received).value();
            if (auto status = byteBudget.value()->observe(
                    datagram.bytes.size()); !status) {
                return ::media::Result<MediaPreparedRawRtpProbe>::failure(
                    status.error());
            }
            ++ingressFrontier;
            const auto observedAt = Clock::now();
            const std::int64_t observedAtNs =
                std::chrono::duration_cast<std::chrono::nanoseconds>(
                    observedAt.time_since_epoch()).count();
            bool retainDatagram = true;
            std::optional<std::uint16_t> observedSequenceNumber;
            if (datagram.channel == MediaRtpUdpChannel::Rtp) {
                auto packet = MediaRtpPacketParser::parse(datagram.bytes);
                if (!packet) {
                    return ::media::Result<MediaPreparedRawRtpProbe>::failure(
                        packet.error());
                }
                if (packet.value().payloadType !=
                    video.identity.payloadType) {
                    return ::media::Result<MediaPreparedRawRtpProbe>::failure(
                        payloadTypeConflictError(
                            video.identity.payloadType,
                            packet.value().payloadType));
                }
                observedSequenceNumber = packet.value().sequenceNumber;
                if (!firstMatchingPacketAt) firstMatchingPacketAt = observedAt;
                auto reordered = reorder.push(
                    std::move(packet).value(), observedAt);
                if (!reordered) {
                    return ::media::Result<MediaPreparedRawRtpProbe>::failure(
                        reordered.error());
                }
                if (auto status = observeReordered(
                        std::move(reordered).value()); !status) {
                    return ::media::Result<MediaPreparedRawRtpProbe>::failure(
                        status.error());
                }
                if (!bufferedRtcpValidated &&
                    observer.value().evidence().ssrc) {
                    std::optional<::media::ErrorInfo> filterError;
                    buffered.eraseIf([&](const auto& queued) {
                        if (queued->datagram.channel !=
                                MediaRtpUdpChannel::Rtcp || filterError) return false;
                        auto belongs = rtcpBelongsToSsrc(
                            queued->datagram.bytes, *plan.rtcpPolicy,
                            observer.value().evidence().ssrc);
                        if (!belongs) {
                            filterError = belongs.error();
                            return false;
                        }
                        if (!belongs.value()) {
                            bufferedBytes -= queued->datagram.bytes.size();
                        }
                        return !belongs.value();
                    });
                    if (filterError) return ::media::Result<MediaPreparedRawRtpProbe>::failure(*filterError);
                    bufferedRtcpValidated = true;
                }
            } else {
                if (observer.value().evidence().ssrc) {
                    auto belongs = rtcpBelongsToSsrc(
                        datagram.bytes, *plan.rtcpPolicy,
                        observer.value().evidence().ssrc);
                    if (!belongs) {
                        return ::media::Result<MediaPreparedRawRtpProbe>::failure(
                            belongs.error());
                    }
                    retainDatagram = belongs.value();
                }
            }
            if (datagram.channel == MediaRtpUdpChannel::Rtp) {
                if (auto status = videoIngressObservation->observeDatagram(
                        datagram.bytes.size(), observedSequenceNumber, observedAtNs); !status)
                    return ::media::Result<MediaPreparedRawRtpProbe>::failure(status.error());
            }
            if (retainDatagram) {
                bufferedBytes += datagram.bytes.size();
                if (datagram.channel == MediaRtpUdpChannel::Rtp) ++packetCount;
                buffered.push_back(MediaPreparedRtpDatagramStorage::create(
                    byteBudget.value()->storageResource(), plan.storage->entryAllocation,
                    std::move(datagram), observedAtNs, ingressFrontier));
            }
        }
        if (ready()) break;
    }
    const auto sourceFrameRate = frameRateObserver ? frameRateObserver->frameRate() : std::nullopt;
    MediaVideoSourceTiming timing = sourceFrameRate
        ? MediaVideoSourceTiming{MediaObservedVideoCadence{*sourceFrameRate}}
        : MediaVideoSourceTiming{MediaSourcePresentationTiming{}};

    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        Clock::now() - startedAt).count();
    ::media::Result<MediaDetectedRtpVideoSignaling> detected =
        plan.authoritativeVideoSignaling
        ? observer.value().evidence().ssrc
            ? ::media::Result<MediaDetectedRtpVideoSignaling>::success(
                  MediaDetectedRtpVideoSignaling{
                      video.identity.codecName,
                      video.identity.payloadType,
                      video.identity.clockRate,
                      *observer.value().evidence().ssrc,
                      *plan.authoritativeVideoSignaling,
                      packetCount,
                      bufferedBytes,
                      elapsed})
            : ::media::Result<MediaDetectedRtpVideoSignaling>::failure(
                  ::media::ErrorInfo::notInitialized(
                      "raw RTP authoritative signaling preparation requires observed SSRC identity"))
        : observer.value().detected(
              packetCount, bufferedBytes, elapsed);
    if (!detected) {
        return ::media::Result<MediaPreparedRawRtpProbe>::failure(
            detected.error());
    }
    MediaDetectedRtpVideoSignaling signaling = detected.value();
    auto prepared = MediaPreparedRealtimeInput::createRawRtp({
        byteBudget.value(), std::move(transport), std::move(buffered), video.identity,
        detected.value(), replayClock,
        videoIngressObservation, std::move(videoGeometries).value(),
        video.transport.cancellableReadTimeoutMs, ingressFrontier});
    if (!prepared) {
        return ::media::Result<MediaPreparedRawRtpProbe>::failure(
            prepared.error());
    }
    if (auto status = prepared.value().startRawRtpPreflightCapture();
        !status) {
        return ::media::Result<MediaPreparedRawRtpProbe>::failure(
            status.error());
    }
    const auto preparationDeadline = (std::min)(
        startedAt + std::chrono::milliseconds(plan.openTimeoutMs),
        *firstMatchingPacketAt + std::chrono::microseconds(plan.analyzeDurationUs));
    if (preparedAudio) {
        return ::media::Result<MediaPreparedRawRtpProbe>::success(
            MediaPreparedRawRtpAudioVideoProbe{
                std::move(signaling), std::move(timing),
                std::move(prepared).value(),
                std::move(*preparedAudio), byteBudget.value(), preparationDeadline, *plan.inputWait, videoProbeReorder});
    }
    return ::media::Result<MediaPreparedRawRtpProbe>::success(
        MediaPreparedRawRtpVideoOnlyProbe{
            std::move(signaling), std::move(timing),
            std::move(prepared).value(), byteBudget.value(), preparationDeadline, *plan.inputWait, videoProbeReorder});
}

catch (const std::bad_alloc&) {
    return ::media::Result<MediaPreparedRawRtpProbe>::failure(
        ::media::ErrorInfo::allocationFailed("raw RTP preparation storage allocation failed"));
}

::media::Status MediaRawRtpInputPreparer::sealPreflight(MediaPreparedRawRtpProbe& probe)
{
    return std::visit([](auto& prepared) -> ::media::Status {
        if (!prepared.byteBudget) {
            return ::media::Status::failure(::media::ErrorInfo::notInitialized(
                "raw RTP prepared probe requires its shared byte budget"));
        }
        if (auto status = prepared.video.finishRawRtpPreflightCapture(); !status)
            return status;
        if constexpr (requires { prepared.audio; }) {
            if (auto status = prepared.audio.finishRawRtpPreflightCapture(); !status)
                return status;
        }
        return prepared.byteBudget->sealPreflight(std::nullopt);
    }, probe);
}

} // namespace media::ffmpeg::graph
