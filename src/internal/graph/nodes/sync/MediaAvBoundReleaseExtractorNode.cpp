#include "internal/graph/model/MediaStartupReservationOwners.h"
#include "internal/graph/planner/realtime/MediaOutputReservationStoragePlanner.h"
#include "internal/graph/nodes/sync/MediaAvBoundReleaseExtractorNode.h"
#include "internal/graph/runtime/buffer/MediaDecodedAudioTrimInputBuffer.h"
#include "internal/graph/sync/MediaCanonicalAudioSamplesBuffer.h"

#include "internal/graph/runtime/buffer/MediaAvReleasedAudioBuffer.h"
#include "internal/graph/runtime/buffer/MediaAvStartupEnvelopeBuffer.h"
#include "internal/graph/runtime/buffer/MediaControlBuffer.h"
#include "internal/graph/runtime/buffer/MediaStartupReleaseTransactionBuffer.h"
#include "internal/graph/runtime/channel/MediaAtomicOutputTransaction.h"
#include "internal/graph/runtime/channel/MediaRequiredInputReader.h"
#include "internal/graph/diagnostics/MediaGraphDiagnostics.h"
#include "internal/graph/sync/MediaCanonicalAccessUnitBuffer.h"
#include "internal/graph/runtime/buffer/MediaVideoDecodeBuffer.h"
#include "internal/graph/sync/MediaAvSyncGroupRuntime.h"

#include <array>
#include <span>
#include <sstream>

namespace media::ffmpeg::graph {

MediaAvBoundReleaseExtractorNode::MediaAvBoundReleaseExtractorNode(
    MediaNodeId nodeId,
    MediaAvSyncGroupKey groupKey,
    MediaBranchMode audioBranchMode)
    : FFmpegNodeRuntime(nodeId, staticKind(), "MediaAvBoundReleaseExtractorNode")
    , m_groupKey(std::move(groupKey))
    , m_audioBranchMode(audioBranchMode)
{
}

MediaAvBoundReleaseExtractorNode::MediaAvBoundReleaseExtractorNode(
    MediaNodeId nodeId,
    MediaAvSyncGroupKey groupKey,
    MediaBranchMode audioBranchMode,
    MediaAvStartupVideoPreparationCapability capability)
    : FFmpegNodeRuntime(nodeId, staticKind(), "MediaAvBoundReleaseExtractorNode")
    , m_groupKey(std::move(groupKey))
    , m_audioBranchMode(audioBranchMode)
    , m_preparationCapability(std::move(capability))
{
}

MediaNodeKind MediaAvBoundReleaseExtractorNode::staticKind() noexcept
{
    return MediaNodeKind::AvBoundReleaseExtractor;
}

::media::Status MediaAvBoundReleaseExtractorNode::start(
    MediaGraphExecutionContext& context)
{
    resetState();
    if ((m_audioBranchMode != MediaBranchMode::Drop &&
         m_audioBranchMode != MediaBranchMode::CopyPacket &&
         m_audioBranchMode != MediaBranchMode::TranscodeFrame) ||
        (context.findOutputChannel(nodeId(), "audio") != nullptr) !=
            (m_audioBranchMode != MediaBranchMode::Drop))
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Release extractor output members differ from the planned audio branch"));
    const std::array<MediaAtomicOutputBatch, 2> batches{
        MediaAtomicOutputBatch{
            context.findOutputChannel(nodeId(), "video"), {}},
        MediaAtomicOutputBatch{
            context.findOutputChannel(nodeId(), "audio"), {}}};
    auto transaction = MediaAtomicOutputTransaction::acquire(
        "A/V bound release extractor", std::span(batches).first(outputMemberCount()));
    if (!transaction) return ::media::Status::failure(transaction.error());
    if (!transaction.value()) {
        return ::media::Status::failure(::media::ErrorInfo::internalError(
            "A/V bound release extractor output validation would block"));
    }
    transaction.value().reset();
    return FFmpegNodeRuntime::start(context);
}

std::size_t MediaAvBoundReleaseExtractorNode::outputMemberCount() const noexcept
{
    return m_audioBranchMode == MediaBranchMode::Drop ? 1u : 2u;
}

::media::Status MediaAvBoundReleaseExtractorNode::stop(
    MediaGraphExecutionContext& context)
{
    if (m_preparationCapability) m_preparationCapability->cancel();
    resetState();
    return FFmpegNodeRuntime::stop(context);
}

void MediaAvBoundReleaseExtractorNode::abort(
    MediaGraphExecutionContext& context) noexcept
{
    if (m_preparationCapability) m_preparationCapability->cancel();
    resetState();
    FFmpegNodeRuntime::abort(context);
}

void MediaAvBoundReleaseExtractorNode::resetState() noexcept
{
    m_pending.reset();
    m_preparationTransaction.reset();
    m_staged.reset();
    m_prefixReservationPending = false;
    m_initialOutputReservation.reset();
    m_firstReleaseDiagnosticEmitted = false;
    m_firstCommitDiagnosticEmitted = false;
}

::media::Status MediaAvBoundReleaseExtractorNode::stageRelease(
    const MediaAvStartupReleaseBuffer& release,
    std::size_t firstVideoIndex,
    const MediaPlaybackActivation& activation)
try {
    if ((activation.members() == MediaTranscodeStreamSet::AudioVideo) !=
            (m_audioBranchMode != MediaBranchMode::Drop) ||
        activation != release.activation().reanchor(activation.epoch().masterRelease))
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "Release staging requires the same source epoch and planned members"));
    if (!m_firstReleaseDiagnosticEmitted) {
        std::ostringstream out;
        out << "av_release_trace stage=first_release generation="
            << release.epoch().generation
            << " video_count=" << release.video().size()
            << " audio_count=" << release.audio().size();
        if (!release.video().empty()) {
            const auto* first = dynamic_cast<const MediaCanonicalAccessUnitBuffer*>(
                release.video().front().media.get());
            const auto* coded = dynamic_cast<const MediaVideoDecodeBuffer*>(
                release.video().front().media.get());
            out << " first_video_sequence=";
            if (first) out << first->canonicalSequence().value();
            else if (coded && coded->lineage())
                out << coded->lineage()->identity.sourceSequence.value()
                    << " source_pts=" << coded->lineage()->packetPresentation;
            else out << "untyped";
        } else {
            out << " first_video_sequence=none";
        }
        mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State,
                                MediaGraphDiagnosticPhase::RuntimeNode,
                                out.str());
        m_firstReleaseDiagnosticEmitted = true;
    }
    const auto* diagnosticTransaction = dynamic_cast<const MediaStartupReleaseTransactionBuffer*>(m_pending.get());
    if (!diagnosticTransaction || diagnosticTransaction->release() != &release)
        diagnosticTransaction = dynamic_cast<const MediaStartupReleaseTransactionBuffer*>(m_preparationTransaction.get());
    if (diagnosticTransaction && diagnosticTransaction->release() != &release) diagnosticTransaction = nullptr;
    m_sourceVideoObservation.observeRelease(nodeId(), name().c_str(), MediaSourceVideoObservationStage::Release,
        release, diagnosticTransaction ? std::optional{diagnosticTransaction->releaseIdentity()} : std::nullopt);
    m_staged.reset();
    if (firstVideoIndex > release.video().size()) {
        return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
            "A/V bound release extractor rejects an invalid video prefix"));
    }
    const auto allocation = release.allocationScope();
    auto* resource = MediaLineageAllocator<MediaBufferRef>{allocation}.resource();
    if (!resource) return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
        "Release staging requires an owned allocation resource"));
    StagedRelease stagedRelease{allocation,
        MediaFixedCapacityStorage<MediaBufferRef>(release.video().size() - firstVideoIndex, *resource),
        MediaFixedCapacityStorage<MediaBufferRef>(release.audio().size(), *resource)};
    for (std::size_t index = firstVideoIndex;
         index < release.video().size(); ++index) {
        const auto& unit = release.video()[index];
        if (!unit.media) {
            return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
                "A/V bound release extractor rejects null video units"));
        }
        stagedRelease.video.push_back(unit.media);
    }

    for (const auto& unit : release.audio()) {
        if (!activation.audioOrigin())
            return ::media::Status::failure(::media::ErrorInfo::invalidArgument(
                "Audio release requires a planned audio origin"));
        if (m_audioBranchMode == MediaBranchMode::CopyPacket) {
            const auto* canonical =
                dynamic_cast<const MediaCanonicalAccessUnitBuffer*>(
                    unit.media.get());
            if (!canonical ||
                canonical->stream() != MediaScheduledStream::Audio ||
                unit.trimLeadingSamples != 0) {
                return ::media::Status::failure(
                    ::media::ErrorInfo::invalidArgument(
                        "A/V packet-copy release requires an untrimmed canonical audio access unit"));
            }
            stagedRelease.audio.push_back(unit.media);
        } else if (m_audioBranchMode == MediaBranchMode::TranscodeFrame) {
            auto staged = dynamic_cast<const MediaCanonicalAudioSamplesBuffer*>(unit.media.get())
                ? MediaDecodedAudioTrimInputBuffer::create(unit.media, *activation.audioOrigin(), unit.trimLeadingSamples)
                : MediaAvReleasedAudioBuffer::create(unit.media, unit.trimLeadingSamples, *activation.audioOrigin());
            if (!staged) {
                return ::media::Status::failure(staged.error());
            }
            stagedRelease.audio.push_back(std::move(staged.value()));
        } else {
            return ::media::Status::failure(
                ::media::ErrorInfo::invalidArgument(
                    "A/V release extractor rejects an unsupported audio branch"));
        }
    }
    m_staged.emplace(std::move(stagedRelease));
    return ::media::Status::success();
} catch (const std::bad_alloc&) {
    return ::media::Status::failure(::media::ErrorInfo::allocationFailed(
        "A/V release staging allocation failed"));
} catch (const std::length_error&) {
    return ::media::Status::failure(::media::ErrorInfo::allocationFailed(
        "A/V release staging size is not representable"));
}

::media::Result<MediaAvStartupReleaseDisposition>
MediaAvBoundReleaseExtractorNode::classifyRelease(
    MediaGraphExecutionContext& context,
    const MediaAvStartupReleaseBuffer& release) const
{
    if (release.groupKey() != m_groupKey) {
        return ::media::Result<
            MediaAvStartupReleaseDisposition>::failure(
            ::media::ErrorInfo::invalidArgument(
                "A/V bound release extractor rejects a mismatched sync group"));
    }
    auto group = context.findAvSyncGroup(m_groupKey);
    if (!group || group->key() != m_groupKey) {
        return ::media::Result<
            MediaAvStartupReleaseDisposition>::failure(
            ::media::ErrorInfo::notInitialized(
                "A/V bound release extractor requires its planned sync group"));
    }
    return group->classifyStartupRelease(
        release.releaseKind(),
        release.epoch().generation,
        release.completedTransitionSequence());
}

::media::Result<MediaAvStartupReleaseDisposition>
MediaAvBoundReleaseExtractorNode::commit(
    MediaGraphExecutionContext& context,
    const MediaAvStartupReleaseBuffer& release)
{
    const std::array<MediaAtomicOutputBatch, 2> batches{
        MediaAtomicOutputBatch{
            context.findOutputChannel(nodeId(), "video"), m_staged->video.view()},
        MediaAtomicOutputBatch{
            context.findOutputChannel(nodeId(), "audio"), m_staged->audio.view()}};
    using Admission = MediaAtomicOutputTransaction::Admission;
    const auto admission = release.releaseKind() == MediaAvStartupReleaseKind::ActiveEpochPassThrough
        ? Admission::ActiveRelease : Admission::AtomicBatch;
    auto transaction = MediaAtomicOutputTransaction::acquire(
        "A/V bound release extractor", std::span(batches).first(outputMemberCount()), admission);
    if (!transaction) {
        return ::media::Result<
            MediaAvStartupReleaseDisposition>::failure(
            transaction.error());
    }
    if (!transaction.value()) {
        return ::media::Result<
            MediaAvStartupReleaseDisposition>::failure(
            ::media::ErrorInfo::wouldBlock(
                "A/V bound release extractor outputs are full"));
    }
    auto group = context.findAvSyncGroup(m_groupKey);
    if (!group || group->key() != m_groupKey) {
        return ::media::Result<
            MediaAvStartupReleaseDisposition>::failure(
            ::media::ErrorInfo::notInitialized(
                "A/V bound release extractor requires its planned sync group"));
    }
    auto publication = group->reserveStartupReleasePublication(
        release.releaseKind(),
        release.epoch().generation,
        release.completedTransitionSequence());
    if (!publication) {
        return ::media::Result<
            MediaAvStartupReleaseDisposition>::failure(
            publication.error());
    }
    const auto disposition = publication.value().disposition();
    if (disposition == MediaAvStartupReleaseDisposition::Publish) {
        transaction.value()->commitReserved();
        publication.value().completePublished();
        const auto* sourceTransaction = dynamic_cast<const MediaStartupReleaseTransactionBuffer*>(m_pending.get());
        m_sourceVideoObservation.observeRelease(nodeId(), name().c_str(), MediaSourceVideoObservationStage::ReleaseCommitted,
            release, sourceTransaction ? std::optional{sourceTransaction->releaseIdentity()} : std::nullopt);
    }
    return ::media::Result<MediaAvStartupReleaseDisposition>::success(
        disposition);
}

void MediaAvBoundReleaseExtractorNode::discardPendingRelease() noexcept
{
    m_pending.reset();
    m_preparationTransaction.reset();
    m_staged.reset();
}

::media::Result<MediaNodeProcessResult>
MediaAvBoundReleaseExtractorNode::onProcess(MediaGraphExecutionContext& context)
{
    if (m_preparationCapability) {
        const auto preparation = m_preparationCapability->snapshot();
        const auto phase = preparation.phase;
        if (phase == MediaAvStartupVideoPreparationPhase::Awaiting ||
            phase == MediaAvStartupVideoPreparationPhase::Feeding ||
            m_prefixReservationPending ||
        (phase == MediaAvStartupVideoPreparationPhase::OutputReady &&
             !preparation.extractorOutputsReserved)) {
            return processPreparation(context);
        }
        if (phase == MediaAvStartupVideoPreparationPhase::Cancelled) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                ::media::ErrorInfo::cancelled(
                    "A/V bound release extractor preparation was cancelled"));
        }
        if (phase == MediaAvStartupVideoPreparationPhase::ReleaseCommitted &&
            m_initialOutputReservation) {
            const auto* transaction = dynamic_cast<
                const MediaStartupReleaseTransactionBuffer*>(
                    m_preparationTransaction.get());
            const auto* release =
                transaction ? transaction->release() : nullptr;
            if (!release) {
                return ::media::Result<MediaNodeProcessResult>::failure(
                    ::media::ErrorInfo::invalidArgument(
                        "A/V bound release extractor lost its initial release authorization"));
            }
            std::optional<MediaAvStartupReleasePublicationReservation>
                publication;
            if (auto committed = m_initialOutputReservation->commit([&] {
                    auto group = context.findAvSyncGroup(m_groupKey);
                    if (!group || group->key() != m_groupKey) {
                        return ::media::Status::failure(
                            ::media::ErrorInfo::notInitialized(
                                "A/V bound release extractor requires its planned sync group"));
                    }
                    auto reserved =
                        group->reserveStartupReleasePublication(
                            release->releaseKind(),
                            release->epoch().generation,
                            release->completedTransitionSequence());
                    if (!reserved) {
                        return ::media::Status::failure(
                            reserved.error());
                    }
                    publication.emplace(std::move(reserved).value());
                    return publication->disposition() ==
                            MediaAvStartupReleaseDisposition::Publish
                        ? ::media::Status::success()
                        : ::media::Status::failure(
                              ::media::ErrorInfo::cancelled(
                                  "A/V bound release extractor initial release lost live playback authorization"));
                });
                !committed)
                return ::media::Result<MediaNodeProcessResult>::failure(
                    committed.error());
            publication->completePublished();
            m_sourceVideoObservation.observeRelease(nodeId(), name().c_str(), MediaSourceVideoObservationStage::ReleaseCommitted,
                *release, transaction->releaseIdentity());
            logFirstCommit();
            m_initialOutputReservation.reset();
            m_staged.reset();
            return processProgress();
        }
    if (phase == MediaAvStartupVideoPreparationPhase::OutputReady &&
            preparation.anchoredActivation &&
            !preparation.extractorOutputsReanchored &&
            m_initialOutputReservation && m_preparationTransaction) {
            const auto* transaction = dynamic_cast<
                const MediaStartupReleaseTransactionBuffer*>(
                    m_preparationTransaction.get());
            const auto* release = transaction ? transaction->release() : nullptr;
            if (!release) return ::media::Result<MediaNodeProcessResult>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "A/V bound release extractor lost its anchored transaction"));
            if (auto staged = stageRelease(
                    *release, preparation.committedVideoUnits,
                    *preparation.anchoredActivation); !staged) {
                return ::media::Result<MediaNodeProcessResult>::failure(
                    staged.error());
            }
            const std::array<MediaAtomicOutputBatch, 2> outputBatches{
                MediaAtomicOutputBatch{
                    context.findOutputChannel(nodeId(), "video"), m_staged->video.view()},
                MediaAtomicOutputBatch{
                    context.findOutputChannel(nodeId(), "audio"), m_staged->audio.view()}};
            if (auto replaced = m_initialOutputReservation->replacePendingBatches(
                    std::span(outputBatches).first(outputMemberCount())); !replaced) {
                return ::media::Result<MediaNodeProcessResult>::failure(
                    replaced.error());
            }
            if (auto acknowledged =
                    m_preparationCapability->acknowledgeExtractorReanchor(
                        release->epoch().generation,
                        transaction->releaseIdentity()); !acknowledged) {
                return ::media::Result<MediaNodeProcessResult>::failure(
                    acknowledged.error());
            }
            return processWaiting();
        }
        // The preparation reservation owns its staged output until the initial commit.
        if (m_initialOutputReservation) return processWaiting();
        return processBoundRelease(context);
    }

    if (!m_pending) {
        auto input = tryReadRequiredInput(
            context.findInputChannel(nodeId(), "in"),
            "A/V bound release extractor", "in");
        if (!input) return ::media::Result<MediaNodeProcessResult>::failure(input.error());
        if (!input.value()) return processWaiting();
        m_pending = std::move(*input.value());
    }
    if (const auto* control = dynamic_cast<const MediaControlBuffer*>(
            m_pending.get())) {
        if (control->controlKind() == MediaControlBufferKind::Unknown) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "A/V bound release extractor rejects unknown control"));
        }
        const std::array<MediaAtomicOutputBatch, 2> batches{
            MediaAtomicOutputBatch{
                context.findOutputChannel(nodeId(), "video"),
                std::span(&m_pending, 1)},
            MediaAtomicOutputBatch{
                context.findOutputChannel(nodeId(), "audio"),
                std::span(&m_pending, 1)}};
        auto transaction = MediaAtomicOutputTransaction::acquire(
            "A/V bound release extractor", std::span(batches).first(outputMemberCount()));
        if (!transaction) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                transaction.error());
        }
        if (!transaction.value()) return processWaiting();
        if (auto committed = transaction.value()->commit(); !committed) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                committed.error());
        }
        const bool finished = control->controlKind() == MediaControlBufferKind::Eof ||
                              control->controlKind() == MediaControlBufferKind::Abort;
        m_pending.reset();
        return finished ? processFinished() : processProgress();
    }
    const auto* release = dynamic_cast<const MediaAvStartupReleaseBuffer*>(m_pending.get());
    if (!release) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            ::media::ErrorInfo::invalidArgument(
                "A/V bound release extractor requires a startup release"));
    }
    auto classified = classifyRelease(context, *release);
    if (!classified) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            classified.error());
    }
    if (classified.value() == MediaAvStartupReleaseDisposition::DropOld) {
        discardPendingRelease();
        return processProgress();
    }
    if (classified.value() == MediaAvStartupReleaseDisposition::Withhold) {
        return processWaiting();
    }
    if (classified.value() == MediaAvStartupReleaseDisposition::Reject) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            ::media::ErrorInfo::invalidArgument(
                "A/V bound release extractor rejects a release outside the live playback epoch"));
    }
    if (!m_staged) {
        if (auto status = stageRelease(*release, 0, release->activation()); !status) {
            return ::media::Result<MediaNodeProcessResult>::failure(status.error());
        }
    }
    auto committed = commit(context, *release);
    if (!committed) {
        if (committed.error().code == ::media::ErrorCode::WouldBlock) {
            return processWaiting();
        }
        return ::media::Result<MediaNodeProcessResult>::failure(committed.error());
    }
    if (committed.value() == MediaAvStartupReleaseDisposition::DropOld) {
        discardPendingRelease();
        return processProgress();
    }
    if (committed.value() == MediaAvStartupReleaseDisposition::Withhold) {
        return processWaiting();
    }
    if (committed.value() == MediaAvStartupReleaseDisposition::Reject) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            ::media::ErrorInfo::invalidArgument(
                "A/V bound release extractor lost live playback authorization"));
    }
    logFirstCommit();
    discardPendingRelease();
    return processProgress();
}

void MediaAvBoundReleaseExtractorNode::logFirstCommit()
{
    if (m_firstCommitDiagnosticEmitted) return;
    std::ostringstream out;
    out << "av_release_trace stage=first_commit video_count="
        << m_staged->video.size()
        << " audio_count=" << m_staged->audio.size();
    mediaGraphDiagnosticLog(MediaGraphDiagnosticLevel::State,
                            MediaGraphDiagnosticPhase::RuntimeNode,
                            out.str());
    m_firstCommitDiagnosticEmitted = true;
}

::media::Result<MediaNodeProcessResult>
MediaAvBoundReleaseExtractorNode::processPreparation(
    MediaGraphExecutionContext& context)
{
    if (!m_preparationTransaction) {
        auto input = tryReadRequiredInput(
            context.findInputChannel(nodeId(), "preparation"),
            "A/V bound release extractor", "preparation");
        if (!input) return ::media::Result<MediaNodeProcessResult>::failure(
            input.error());
        if (!input.value()) return processWaiting();
        m_preparationTransaction = std::move(*input.value());
        const auto* transaction = dynamic_cast<
            const MediaStartupReleaseTransactionBuffer*>(
                m_preparationTransaction.get());
        const auto* release = transaction ? transaction->release() : nullptr;
        if (!release || release->releaseKind() !=
                MediaAvStartupReleaseKind::InitialAtomicRelease) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "A/V bound release extractor preparation requires an initial transaction"));
        }
        if (auto begun = m_preparationCapability->begin(
                release->epoch().generation, transaction->releaseIdentity(),
                release->video().size()); !begun) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                begun.error());
        }
    }

    const auto* transaction = dynamic_cast<
        const MediaStartupReleaseTransactionBuffer*>(
            m_preparationTransaction.get());
    const auto* release = transaction ? transaction->release() : nullptr;
    if (!release) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            ::media::ErrorInfo::invalidArgument(
                "A/V bound release extractor lost its preparation transaction"));
    }
    if (auto valid = MediaOutputReservationStoragePlanner::validate(
            m_preparationCapability->reservationStorage(), release->allocationScope()); !valid)
        return ::media::Result<MediaNodeProcessResult>::failure(valid.error());
    auto reservation = m_preparationCapability->reserveNextVideoUnit(
        release->epoch().generation, transaction->releaseIdentity());
    if (!reservation) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            reservation.error());
    }
    if (reservation.value().kind ==
            MediaAvStartupVideoReservationKind::NoReservation) {
        const auto snapshot = m_preparationCapability->snapshot();
        if (snapshot.phase != MediaAvStartupVideoPreparationPhase::OutputReady)
            return processWaiting();
        if (!m_staged) {
            if (auto staged = stageRelease(
                    *release, snapshot.committedVideoUnits, release->activation()); !staged) {
                return ::media::Result<MediaNodeProcessResult>::failure(
                    staged.error());
            }
        }
        const std::array<MediaAtomicOutputBatch, 2> outputBatches{
            MediaAtomicOutputBatch{
                context.findOutputChannel(nodeId(), "video"), m_staged->video.view()},
            MediaAtomicOutputBatch{
                context.findOutputChannel(nodeId(), "audio"), m_staged->audio.view()}};
        auto outputs = MediaReservedOutputTransaction::reserve(
            MediaExtractorReservationOwner.data(), std::span(outputBatches).first(outputMemberCount()),
            m_preparationCapability->reservationStorage());
        if (!outputs) return ::media::Result<MediaNodeProcessResult>::failure(
            outputs.error());
        if (!outputs.value()) return processWaiting();
        m_initialOutputReservation.emplace(std::move(*outputs.value()));
        if (auto registered = m_preparationCapability->registerExtractorOutputs(
                release->epoch().generation, transaction->releaseIdentity(),
                m_initialOutputReservation->handle()); !registered) {
            m_initialOutputReservation.reset();
            return ::media::Result<MediaNodeProcessResult>::failure(
                registered.error());
        }
        return processWaiting();
    }
    const std::size_t index = *reservation.value().index;
    m_prefixReservationPending = true;
    if (index >= release->video().size() || !release->video()[index].media) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            ::media::ErrorInfo::invalidArgument(
                "A/V bound release extractor preparation index is invalid"));
    }
    const MediaBufferRef reserved = release->video()[index].media;
    const std::array<MediaAtomicOutputBatch, 1> batches{
        MediaAtomicOutputBatch{
            context.findOutputChannel(nodeId(), "video"),
            std::span(&reserved, 1)}};
    auto output = MediaAtomicOutputTransaction::acquire(
        "A/V bound release extractor preparation", batches);
    if (!output) return ::media::Result<MediaNodeProcessResult>::failure(
        output.error());
    if (!output.value()) return processWaiting();
    if (auto ownership = m_preparationCapability->commitVideoUnit(
            release->epoch().generation, transaction->releaseIdentity(),
            index); !ownership) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            ownership.error());
    }
    m_sourceVideoObservation.observeRelease(nodeId(), name().c_str(), MediaSourceVideoObservationStage::Release,
        *release, transaction->releaseIdentity());
    m_prefixReservationPending = false;
    if (auto committed = output.value()->commit(); !committed) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            committed.error());
    }
    MediaSourceVideoObservationContext observation;
    observation.group = release->groupKey().value();
    observation.releaseIdentity = transaction->releaseIdentity();
    m_sourceVideoObservation.observe(nodeId(), name().c_str(), MediaSourceVideoObservationStage::Published, reserved, observation);
    return processProgress();
}

::media::Result<MediaNodeProcessResult>
MediaAvBoundReleaseExtractorNode::processBoundRelease(
    MediaGraphExecutionContext& context)
{
    if (!m_pending) {
        auto input = tryReadRequiredInput(
            context.findInputChannel(nodeId(), "bound_release"),
            "A/V bound release extractor", "bound_release");
        if (!input) return ::media::Result<MediaNodeProcessResult>::failure(
            input.error());
        if (!input.value()) return processWaiting();
        m_pending = std::move(*input.value());
    }
    if (const auto* control = dynamic_cast<const MediaControlBuffer*>(
            m_pending.get())) {
        if (control->controlKind() == MediaControlBufferKind::Unknown) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "A/V bound release extractor rejects unknown bound control"));
        }
        const std::array<MediaAtomicOutputBatch, 2> batches{
            MediaAtomicOutputBatch{
                context.findOutputChannel(nodeId(), "video"),
                std::span(&m_pending, 1)},
            MediaAtomicOutputBatch{
                context.findOutputChannel(nodeId(), "audio"),
                std::span(&m_pending, 1)}};
        auto atomic = MediaAtomicOutputTransaction::acquire(
            "A/V bound release extractor bound control", std::span(batches).first(outputMemberCount()));
        if (!atomic) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                atomic.error());
        }
        if (!atomic.value()) return processWaiting();
        if (auto committed = atomic.value()->commit(); !committed) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                committed.error());
        }
        const bool finished =
            control->controlKind() == MediaControlBufferKind::Eof ||
            control->controlKind() == MediaControlBufferKind::Abort;
        m_pending.reset();
        return finished ? processFinished() : processProgress();
    }
    const auto* transaction = dynamic_cast<
        const MediaStartupReleaseTransactionBuffer*>(m_pending.get());
    const auto* release = transaction ? transaction->release() : nullptr;
    if (!release) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            ::media::ErrorInfo::invalidArgument(
                "A/V bound release extractor bound input requires a release transaction"));
    }
    std::size_t firstVideoIndex = 0;
    if (release->releaseKind() ==
        MediaAvStartupReleaseKind::InitialAtomicRelease) {
        const auto snapshot = m_preparationCapability->snapshot();
        if (snapshot.phase !=
                MediaAvStartupVideoPreparationPhase::ReleaseCommitted ||
            snapshot.generation != release->epoch().generation ||
            snapshot.releaseIdentity != transaction->releaseIdentity()) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                ::media::ErrorInfo::invalidArgument(
                    "A/V bound release extractor rejects mismatched initial release identity"));
        }
        m_pending.reset();
        m_preparationTransaction.reset();
        return processProgress();
    }
    auto classified = classifyRelease(context, *release);
    if (!classified) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            classified.error());
    }
    if (classified.value() == MediaAvStartupReleaseDisposition::DropOld) {
        discardPendingRelease();
        return processProgress();
    }
    if (classified.value() == MediaAvStartupReleaseDisposition::Withhold) {
        return processWaiting();
    }
    if (classified.value() == MediaAvStartupReleaseDisposition::Reject) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            ::media::ErrorInfo::invalidArgument(
                "A/V bound release extractor rejects an unbound playback generation"));
    }
    if (!m_staged) {
        if (auto status = stageRelease(
                *release, firstVideoIndex, release->activation()); !status) {
            return ::media::Result<MediaNodeProcessResult>::failure(
                status.error());
        }
    }
    auto committed = commit(context, *release);
    if (!committed) {
        return committed.error().code == ::media::ErrorCode::WouldBlock
            ? processWaiting()
            : ::media::Result<MediaNodeProcessResult>::failure(
                  committed.error());
    }
    if (committed.value() == MediaAvStartupReleaseDisposition::DropOld) {
        discardPendingRelease();
        return processProgress();
    }
    if (committed.value() == MediaAvStartupReleaseDisposition::Withhold) {
        return processWaiting();
    }
    if (committed.value() == MediaAvStartupReleaseDisposition::Reject) {
        return ::media::Result<MediaNodeProcessResult>::failure(
            ::media::ErrorInfo::invalidArgument(
                "A/V bound release extractor lost live playback authorization"));
    }
    discardPendingRelease();
    return processProgress();
}

} // namespace media::ffmpeg::graph
