#include "application/realtime/MediaRealtimeVideoRunController.h"
#include "internal/graph/utils/MediaUrlUtils.h"
#include "../common/GraphCliSupport.h"
#include "../common/VideoCliTranscodeOptions.h"
#include "RealtimeVideoOutputOptions.h"
#include "RealtimeOutputControl.h"
#include "RealtimeStopSignal.h"
#include "RealtimeInputOptions.h"

#include <algorithm>
#include <chrono>
#include <exception>
#include <iostream>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#if defined(_MSC_VER) && defined(_DEBUG)
#include <crtdbg.h>
#endif

using namespace media::ffmpeg::graph;
using namespace media::ffmpeg::graph::cli;

namespace {

struct RealtimeVideoRuntimeOptions {
    std::optional<int> maxDurationSeconds;
    int progressTimeoutMs = 5000;
    int firstOutputTimeoutMs = 30000;
    int pollIntervalMs = 250;
};

void rejectUnknownRealtimeArgs(int argc, char** argv)
{
    std::vector<std::string> valueArgs {
        "--audio-codec",
        "--audio-rc",
        "--audio-bitrate",
        "--audio-min-bitrate",
        "--audio-max-bitrate",
        "--sample-rate",
        "--channels",
        "--media-id",
        "--hdmi-out",
        "--egress-capacity-bps",
        "--maximum-wire-residence-ms",
        "--inputs",
        "--grid",
        "--audio-source",
        "--preparation-storage-limit-bytes",
        "--max-duration",
        "--progress-timeout-ms",
        "--first-output-timeout-ms",
        "--poll-interval-ms",
    };

    const auto inputArgs = realtimeInputValueArgs();
    valueArgs.insert(valueArgs.end(), inputArgs.begin(), inputArgs.end());
    const auto outputArgs = realtimeVideoOutputValueArgs();
    valueArgs.insert(valueArgs.end(), outputArgs.begin(), outputArgs.end());
    std::vector<std::string> flagArgs = commonVideoTranscodeFlagArgs();
    // A quoted input-list element deliberately contains option tokens.
    std::vector<char*> outerArguments{argv[0]};
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]) == "--inputs") {
            if (++i == argc || std::string_view(argv[i]).empty())
                throw std::invalid_argument("--inputs requires a complete input option group");
        } else {
            outerArguments.push_back(argv[i]);
        }
    }
    rejectUnknownArgs(static_cast<int>(outerArguments.size()), outerArguments.data(), valueArgs, flagArgs);
}

MediaRealtimeRtpTranscodeRequest parseRealtimeOptions(int argc, char** argv)
{
    rejectUnknownRealtimeArgs(argc, argv);

    MediaTranscodeParameterSet parsedTranscode;
    parseCommonVideoTranscodeOptions(argc, argv, parsedTranscode);
    MediaRealtimeRtpTranscodeRequest options;
    options.mediaId = requiredArg(argc, argv, "--media-id");
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]) != "--hdmi-out") continue;
        if (++i == argc || std::string_view(argv[i]).empty())
            throw std::invalid_argument("--hdmi-out requires a port_id");
        options.hdmiPortIds.emplace_back(argv[i]);
    }
    if (!options.hdmiPortIds.empty() && !hasArg(argc, argv, "--output-transport")) {
        auto allowed = realtimeInputValueArgs();
        allowed.insert(allowed.end(), {"--hdmi-out", "--media-id", "--max-duration",
            "--progress-timeout-ms", "--first-output-timeout-ms", "--poll-interval-ms"});
        rejectUnknownArgs(argc, argv, allowed, {"--no-audio", "--quiet-graph"});
        options.input = parseRealtimeInput(argc, argv);
        options.parameters.execution.streamSet = parsedTranscode.execution.streamSet;
        options.parameters.execution.diagnosticLogEnabled = parsedTranscode.execution.diagnosticLogEnabled;
        return options;
    }
    const auto output = parseRealtimeVideoOutputOptions(argc, argv, parsedTranscode);
    options.deployment.provisionedEgressCapacityBitsPerSecond =
        requiredUint64Arg(argc, argv, "--egress-capacity-bps");
    if (hasArg(argc, argv, "--maximum-wire-residence-ms")) {
        const auto maximumWireResidenceMs = requiredUint64Arg(
            argc, argv, "--maximum-wire-residence-ms");
        if (maximumWireResidenceMs == 0 ||
            maximumWireResidenceMs > static_cast<std::uint64_t>(
                (std::numeric_limits<std::int64_t>::max)() / 1'000'000)) {
            throw std::invalid_argument(
                "--maximum-wire-residence-ms is outside the positive running-time range");
        }
        options.deployment.maximumWireResidence =
            MediaRunningTime::fromNanoseconds(static_cast<std::int64_t>(
                maximumWireResidenceMs * 1'000'000));
    }
    if (hasArg(argc, argv, "--inputs")) {
        options.composition = parseRealtimeCompositionInputs(argc, argv);
    } else {
        if (hasArg(argc, argv, "--grid") || hasArg(argc, argv, "--audio-source") ||
            hasArg(argc, argv, "--preparation-storage-limit-bytes"))
            throw std::invalid_argument("composition grid, audio source and preparation storage require --inputs");
        options.input = parseRealtimeInput(argc, argv);
    }
    options.output = output.output;
    options.parameters.video = output.video;
    options.parameters.execution.streamSet = parsedTranscode.execution.streamSet;
    options.parameters.execution.diagnosticLogEnabled = parsedTranscode.execution.diagnosticLogEnabled;
    options.parameters.audio.codecName = std::move(parsedTranscode.audio.codecName);
    options.parameters.audio.rateControl = parsedTranscode.audio.rateControl;
    options.parameters.audio.bitrateKbps = parsedTranscode.audio.bitrateKbps;
    options.parameters.audio.minBitrateKbps = parsedTranscode.audio.minBitrateKbps;
    options.parameters.audio.maxBitrateKbps = parsedTranscode.audio.maxBitrateKbps;
    options.parameters.audio.sampleRate = parsedTranscode.audio.sampleRate;
    options.parameters.audio.channels = parsedTranscode.audio.channels;
    return options;
}

RealtimeVideoRuntimeOptions parseRuntimeOptions(int argc, char** argv)
{
    RealtimeVideoRuntimeOptions options;
    options.maxDurationSeconds = optionalIntArg(argc, argv, "--max-duration");
    if (auto progressTimeoutMs = optionalIntArg(argc, argv, "--progress-timeout-ms")) {
        options.progressTimeoutMs = *progressTimeoutMs;
    }
    if (auto firstOutputTimeoutMs = optionalIntArg(argc, argv, "--first-output-timeout-ms")) {
        options.firstOutputTimeoutMs = *firstOutputTimeoutMs;
    }
    if (auto pollIntervalMs = optionalIntArg(argc, argv, "--poll-interval-ms")) {
        options.pollIntervalMs = *pollIntervalMs;
    }
    if ((options.maxDurationSeconds && *options.maxDurationSeconds <= 0) ||
        options.progressTimeoutMs <= 0 ||
        options.firstOutputTimeoutMs <= 0 ||
        options.pollIntervalMs <= 0) {
        throw std::invalid_argument(
            "configured runtime duration, progress timeout, first-output timeout, and poll interval must be positive");
    }
    return options;
}

MediaRealtimeVideoRunPolicy makeRunPolicy(
    const RealtimeVideoRuntimeOptions& options)
{
    std::optional<std::chrono::milliseconds> maximumDuration;
    if (options.maxDurationSeconds) {
        maximumDuration = std::chrono::seconds(*options.maxDurationSeconds);
    }
    auto policy = MediaRealtimeVideoRunPolicy::create(
        std::chrono::milliseconds(options.progressTimeoutMs),
        std::chrono::milliseconds(options.firstOutputTimeoutMs),
        std::chrono::milliseconds(options.pollIntervalMs),
        maximumDuration);
    if (!policy) {
        throw std::invalid_argument(policy.error().message);
    }
    return std::move(policy).value();
}

const char* runFailureAction(MediaRealtimeVideoRunStage stage) noexcept
{
    switch (stage) {
    case MediaRealtimeVideoRunStage::Preflight:
        return "realtime video graph preflight";
    case MediaRealtimeVideoRunStage::ExecutableGraphBuild:
        return "realtime video executable graph build";
    case MediaRealtimeVideoRunStage::PreparedNotification:
        return "print realtime video plan summary";
    case MediaRealtimeVideoRunStage::RuntimeCompile:
        return "compile realtime video graph";
    case MediaRealtimeVideoRunStage::RuntimeNodeRegistration:
        return "register realtime video runtime nodes";
    case MediaRealtimeVideoRunStage::RuntimeStart:
        return "start realtime video runtime";
    case MediaRealtimeVideoRunStage::PolicyValidation:
    case MediaRealtimeVideoRunStage::StopRequested:
    case MediaRealtimeVideoRunStage::RuntimeProgress:
    case MediaRealtimeVideoRunStage::RuntimeCompletion:
    case MediaRealtimeVideoRunStage::Completed:
        return "realtime video runtime";
    }
    return "realtime video runtime";
}

void printPreparedReport(const MediaRealtimeVideoPreparedReport& report)
{
    if (report.audio) {
        std::cout << "[CLI] audio_plan branch="
                  << mediaBranchModeName(report.audio->branchMode)
                  << " reason=" << report.audio->reason;
        if (report.audio->resolvedOutput) {
            const auto& output = *report.audio->resolvedOutput;
            std::cout << " codec=" << output.codecName
                      << " sample_rate=" << output.sampleRate
                      << " channels=" << output.channels
                      << " access_unit_samples=" << output.accessUnitSamples;
            if (!output.encoderName.empty()) {
                std::cout << " encoder=" << output.encoderName;
            }
            if (output.bitrateKbps) {
                std::cout << " bitrate_kbps=" << *output.bitrateKbps;
            }
        }
        std::cout << '\n';
    }
    std::cout << "[CLI] prepared_output_id=" << report.outputId << '\n';
    std::cout << "[CLI] selected_chain=" << report.selectedChain
              << " score=" << report.selectedScore
              << " decoder=" << report.decoderName
              << " filter="
              << (report.filterActive ? report.filterName : "not_required")
              << " encoder=" << report.encoderName
              << '\n';
}

void printStalledEdges(const MediaGraphRuntimeReport& report)
{
    for (const auto& decision : report.backpressure.decisions) {
        if (decision.kind == MediaBackpressureDecisionKind::QueueFull ||
            decision.kind ==
                MediaBackpressureDecisionKind::AboveCriticalWatermark) {
            std::cerr << "[CLI] stalled edge=" << decision.edgeId.value
                      << " queued=" << decision.queueSize
                      << " capacity=" << decision.capacity
                      << " producer_node=" << decision.producer.value
                      << " consumer_node=" << decision.consumer.value
                      << " reason=" << decision.message << '\n';
        }
    }
}

int runRealtimeVideoCli(int argc, char** argv)
{
    std::cout << std::unitbuf;

    const bool helpRequested = hasArg(argc, argv, "--help") || hasArg(argc, argv, "-h");
    if (argc < 5 || helpRequested) {
        std::cout << "Usage: media_transcode_realtime_video_cli --media-id ID --input-type url|rtp|mpegts-udp|hdmi --output-layout separate|mpegts --output-transport udp|rtp|rtsp --egress-capacity-bps BPS [--maximum-wire-residence-ms MS] [--max-duration SECONDS] [options]\n";
        std::cout << "Parallel display: add --hdmi-out PORT_ID for each distinct display to a single-source hardware transcode with shared source isolation. HDMI displays video only. Audio options apply to network output.\n";
        std::cout << "Direct display: --media-id ID (--input-type hdmi --input DEVICE_ID | --input-type rtp [RTP input options] | --input-type mpegts-udp [TS/UDP input options] | --input-type url --input rtsp://HOST:PORT/PATH --rtsp-transport TRANSPORT [network input options]) --no-audio --hdmi-out PORT_ID [--hdmi-out PORT_ID ...] (copy each port_id from media_transcode_hdmi_devices). Linux requires dedicated DRM access.\n";
        std::cout << "HDMI input: --input-type hdmi --input DEVICE_ID. The capture adapter probes video timing and audio presence. Omit network input options.\n";
        std::cout << "RTSP publication: --output-layout separate --output-transport rtsp --output rtsp://HOST:PORT/PATH. The server must accept publishing.\n";
        std::cout << "Realtime video encoding: --rc cbr requires positive --bitrate; --rc vbr requires positive --min-bitrate, --bitrate, and --max-bitrate; --gop is always a required positive frame count.\n";
        std::cout << "RTP input: --input-latency-ms MS declares the per-source reorder wait budget (positive, no default). Single RTP without it retains finite-probe mode; URL/MPEG-TS inputs reject it.\n";
        std::cout << "Composition: repeat --inputs \"<existing input options>\" for each of 2-4 sources, --grid fixed --audio-source INDEX (zero-based), --preparation-storage-limit-bytes BYTES (positive shared preparation reservation limit, no default). Input options belong inside each --inputs value; each source requires positive --input-latency-ms (shared by its audio and video).\n";
        std::cout << "Raw RTP video: omit --video-rtp-fmtp only for H264/HEVC in-band parameter-set probing; codec, payload type, clock rate, URL, and all probe limits remain required.\n";
        std::cout << "Raw RTP audio: AAC requires explicit --audio-rtp-fmtp; Opus keeps its no-fmtp contract.\n";
        std::cout << "Control on stdin: add [the same video encoding and output endpoint options], remove ID, list, status ID. Each command ends with a newline; EOF closes only control.\n";
        std::cout << "Ctrl+C requests controller stop; Windows also supports Ctrl+Break.\n";
        std::cout << "The add command does not accept input, deployment, audio, or runtime options. Quote arguments containing spaces; no shell expansion is performed.\n";
        return helpRequested ? 0 : 2;
    }

    MediaRealtimeRtpTranscodeRequest options = parseRealtimeOptions(argc, argv);
    RealtimeVideoRuntimeOptions runtimeOptions = parseRuntimeOptions(argc, argv);
    const MediaRealtimeVideoRunPolicy runPolicy = makeRunPolicy(runtimeOptions);
    if (options.composition) {
        std::cout << "[CLI] composition_inputs=" << options.composition->inputs.size()
                  << " grid=fixed audio_source=" << options.composition->audioSource;
    } else {
        std::cout << "[CLI] input_type=" << static_cast<int>(*options.input.type)
                  << " input=";
        if (!options.input.captureDeviceId.empty()) {
            std::cout << options.input.captureDeviceId;
        } else {
            std::cout << redactUrlUserInfo(options.input.url.empty() ? options.input.videoRtp.url : options.input.url);
        }
    }
    std::cout << " audio="
              << (options.parameters.execution.streamSet == MediaTranscodeStreamSet::AudioVideo
                      ? "on"
                      : "off")
              << " max_duration=";
    if (runtimeOptions.maxDurationSeconds) {
        std::cout << *runtimeOptions.maxDurationSeconds;
    } else {
        std::cout << "source_driven";
    }
    std::cout
              << " hw=planner-highest-score"
              << '\n';

    MediaRealtimeVideoRunControl control;
    RealtimeStopSignal stopSignal(control, runPolicy.pollInterval());
    RealtimeOutputControl outputControl(control);
    MediaRealtimeVideoRunObserver observer;
    observer.prepared = printPreparedReport;
    observer.progress = [&](const MediaGraphRuntimeReport& report) {
        std::cout << "[CLI] " << report.summary() << '\n';
        outputControl.poll();
    };
    observer.outputChanged = printRealtimeOutput;
    const MediaRealtimeVideoRunOutcome outcome =
        MediaRealtimeVideoRunController::run(
            options, runPolicy, control, observer);
    if (outcome.endReason == MediaRealtimeVideoRunEndReason::CallerStop)
        std::cout << "[CLI] end_reason=caller_stop\n";
    if (outcome.endReason == MediaRealtimeVideoRunEndReason::ProgressTimeout &&
        outcome.failureReport) {
        printStalledEdges(*outcome.failureReport);
    }
    if (outcome.finalReport) {
        std::cout << "[CLI] final " << outcome.finalReport->summary() << '\n';
    }
    if (!outcome.status) {
        return failStatus(runFailureAction(outcome.stage), outcome.status);
    }

    std::cout << "[CLI] realtime video validation stopped successfully\n";
    return 0;
}

} // namespace

int main(int argc, char** argv)
{
#if defined(_MSC_VER) && defined(_DEBUG)
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
#endif

    try {
        return runRealtimeVideoCli(argc, argv);
    } catch (const std::exception& e) {
        std::cerr << "[CLI] fatal exception: " << e.what() << '\n';
        return 2;
    } catch (...) {
        std::cerr << "[CLI] fatal unknown exception\n";
        return 2;
    }
}
