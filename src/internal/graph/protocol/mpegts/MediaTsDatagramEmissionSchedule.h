#pragma once

#include "internal/graph/planner/realtime/MediaTsPesAdmission.h"

#include "internal/graph/planner/realtime/MediaTsDatagramEmissionPlan.h"
#include "internal/graph/protocol/mpegts/MediaTsOutputClockGenerator.h"
#include "internal/graph/time/MediaRunningTime.h"
#include "media_transcode/Result.h"

#include <cstddef>
#include <cstdint>
#include <memory>

namespace media::ffmpeg::graph {

class MediaTsDatagramEmissionScheduleState;

enum class MediaTsAccessUnitDisposition { Scheduled, ExpiredBeforePublication, MissingVideoReference, OversizedVideo };

enum class MediaTsAccessUnitCompletion { Published, InsufficientVideoWindow };

struct MediaTsAccessUnitEmissionDecision final {
    MediaTsAccessUnitDisposition disposition;
    MediaRunningTime schedulingDebt;
    MediaRunningTime completionDeadline;
};

class MediaTsPreparedDatagramEmission final {
public:
    ~MediaTsPreparedDatagramEmission();
    MediaTsPreparedDatagramEmission(
        MediaTsPreparedDatagramEmission&& other) noexcept;
    MediaTsPreparedDatagramEmission& operator=(
        MediaTsPreparedDatagramEmission&& other) noexcept;
    MediaTsPreparedDatagramEmission(
        const MediaTsPreparedDatagramEmission&) = delete;
    MediaTsPreparedDatagramEmission& operator=(
        const MediaTsPreparedDatagramEmission&) = delete;

    MediaRunningTime deadline() const noexcept;
    MediaRunningTime plannedWait() const noexcept;
    MediaRunningTime latestEmissionTime() const noexcept;
    std::size_t wireBytes() const noexcept;

private:
    friend class MediaTsDatagramEmissionSchedule;

    MediaTsPreparedDatagramEmission(
        std::shared_ptr<MediaTsDatagramEmissionScheduleState> state,
        std::uint64_t revision,
        MediaRunningTime deadline,
        MediaRunningTime latestEmissionTime,
        MediaRunningTime plannedWait,
        std::size_t wireBytes,
        std::uint64_t nextCommittedWireBytes,
        MediaRunningTime reservationCompletion,
        bool maintenanceReservation) noexcept;

    void cancel() noexcept;

    std::shared_ptr<MediaTsDatagramEmissionScheduleState> m_state;
    std::uint64_t m_revision = 0;
    MediaRunningTime m_deadline = MediaRunningTime::fromNanoseconds(0);
    MediaRunningTime m_latestEmissionTime = MediaRunningTime::fromNanoseconds(0);
    MediaRunningTime m_plannedWait = MediaRunningTime::fromNanoseconds(0);
    std::size_t m_wireBytes = 0;
    std::uint64_t m_nextCommittedWireBytes = 0;
    MediaRunningTime m_reservationCompletion =
        MediaRunningTime::fromNanoseconds(0);
    bool m_maintenanceReservation = false;
    bool m_active = false;
};

struct MediaTsDatagramReservationPreview final {
    MediaRunningTime notBefore;
    MediaRunningTime completion;
    MediaRunningTime accessUnitDeadline;
    MediaRunningTime pacingTarget;
};

class MediaTsDatagramEmissionSchedule final {
public:
    static ::media::Result<MediaTsDatagramEmissionSchedule> create(
        MediaTsDatagramEmissionPlan plan,
        MediaRunningTime origin);

    MediaTsDatagramEmissionSchedule(
        MediaTsDatagramEmissionSchedule&&) noexcept = default;
    MediaTsDatagramEmissionSchedule& operator=(
        MediaTsDatagramEmissionSchedule&&) noexcept = default;
    MediaTsDatagramEmissionSchedule(
        const MediaTsDatagramEmissionSchedule&) = delete;
    MediaTsDatagramEmissionSchedule& operator=(
        const MediaTsDatagramEmissionSchedule&) = delete;

    ::media::Result<MediaTsAccessUnitEmissionDecision> beginAccessUnit(
        MediaScheduledStream stream,
        std::size_t totalPayloadBytes,
        MediaTsPesAdmission admission,
        MediaRunningTime emitOnMaster,
        MediaRunningTime dispatchOnMaster,
        MediaRunningTime actualMasterNow, bool independentIdr);
    ::media::Result<MediaTsPreparedDatagramEmission> prepareAccessUnit(
        std::size_t payloadBytes);
    ::media::Result<MediaTsDatagramReservationPreview> previewAccessUnit(
        std::size_t payloadBytes) const;
    ::media::Status beginMaintenanceGroup(
        std::size_t totalPayloadBytes,
        std::size_t datagramCount,
        MediaRunningTime notBefore,
        MediaRunningTime completionDeadline);
    ::media::Result<MediaTsPreparedDatagramEmission> prepareMaintenance(
        std::size_t payloadBytes);
    ::media::Status completeMaintenanceGroup();
    ::media::Status commit(
        MediaTsPreparedDatagramEmission&& prepared,
        MediaRunningTime actualEmissionTime);
    ::media::Status completeAccessUnit(MediaTsAccessUnitCompletion completion);
    const MediaTsDatagramEmissionPlan& plan() const noexcept;

private:
    explicit MediaTsDatagramEmissionSchedule(
        std::shared_ptr<MediaTsDatagramEmissionScheduleState> state) noexcept;

    std::shared_ptr<MediaTsDatagramEmissionScheduleState> m_state;
};

} // namespace media::ffmpeg::graph
