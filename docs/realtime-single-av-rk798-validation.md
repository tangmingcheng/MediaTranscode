# RK798 单源 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 容量对照

目标机仅对同步原生 AAC 编码节点，将来源键容量由帧队列槽数改为 FIFO 最大片段数 + 2 × 编码帧长 + prepared initial_padding。用于检验 RK792 的首个故障，未写入发布代码。CLI 未指定发送窗口，出口 50 Mbps。诊断增量编译和恢复原文件后的增量编译均退出 0。恢复前核对了备份文件和回写文件完全一致。

第一次后台 CLI PID 1907212（监控 1907218、源 12808）遭终端作业控制暂停，恢复前台后报 RTP video source clock evidence expired。失败后清理，CLI 退出 1，不用于判断容量。

第二次将 CLI 标准输入接到独立 FIFO，CLI PID 1914169、监控 1914170、源 14476、VLC 37584。音频提交 3 帧，收到 1 个 priming 包后映射出首个音频包，日志中租约耗尽错误为 0。随后首个视频随机访问单元（序号 19）在 TS 封装前失败：编码数据 288150 B，最少 224 个媒体数据报，最短服务时间 48.568960 ms，原窗口 39.756653 ms，差 8.812307 ms。CLI 自行退出 1，结束源。监控采样峰值 RSS 31608 KiB，运行时间不足以判定趋势或漂移。VLC 录像 0 B，无法判断卡顿。[接收记录](realtime-single-av-rk798-receiver.md)

原生 AAC 容量对照使执行越过已知故障点；整段 120 秒仍未通过。下一步应核对 IDR 包络、封装字节和 planner 分配给出口的可用服务时间。

目标机基于 RK791 同一环境执行以下命令。第二次在独立 retry 目录执行，并用 `mkfifo control; exec 9<>control` 与 CLI 的 `<control` 重定向隔离终端。

~~~bash
/home/tang/MediaTranscode-composition-09093919/out/build/rk-release/media_transcode_realtime_video_cli --media-id single-rk798 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42868 --sdp output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 >cli.log 2>cli-error.log & cli=$!
~~~

Windows 源命令如下。第二次日志标识由 source2 改为 retry-source2。

~~~powershell
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk798-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk798-source2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
~~~

目标机临时修改及构建命令如下。

~~~bash
mkdir acceptance/rk798 && f=src/internal/graph/builder/segments/MediaAudioEncodeBranchBuilder.cpp && cp "$f" acceptance/rk798/builder.original && python3 - <<'PY'
from pathlib import Path
p=Path('src/internal/graph/builder/segments/MediaAudioEncodeBranchBuilder.cpp')
s=p.read_bytes()
k=b'std::to_string(*options.lineageCapacity)'
assert s.count(k)==1
p.write_bytes(s.replace(k,b'std::to_string(identity == MediaAudioEncodeLineageIdentity && options.outputPlan && options.outputPlan->encoderName() == "aac" && options.encoderFifoRetention && options.outputPlan->initialPaddingSamples() ? options.encoderFifoRetention->maximumFragments + 2ULL * options.outputPlan->codecFrameSamples() + *options.outputPlan->initialPaddingSamples() : *options.lineageCapacity)'))
PY
cmake --build out/build/rk-release --parallel "$(nproc)" >acceptance/rk798/build.log 2>&1; echo BUILD798=$?
~~~

## 发送窗口的代码核对

MediaTsMuxSession::prepareAccessUnit 路径记录的 transport_window_ns 直接读取 muxPlan.transportDecodeLead()，判定式比较 minimumServiceForPes 的 mediaDuration 与该完整计划值。此处没有读取当前墙钟，也没有扣除已经消耗的封装或线程等待时间。因此 RK798 的 8.812307 ms 缺口在开始封包前已经成立；即使发送线程准时醒来，这个 IDR 仍不能满足原契约。

MediaRealtimeDeploymentPlanner::planBase 仅对 request.composition 且自动估算的 MPEG-TS 出口，根据 maximumAtomicWireBytes 与出口字节率计算 encodedReservationLead。单源的 MediaRealtimeOutputPolicyPlanner 以 senderTransportLead 设置 muxedOutput.transportDecodeLead。另一个差异是只有 MediaRealtimeCompositionResourceBinder 构造 MediaTsEncodedStartupPlan，prepareEncodedOutput 的激活路径还要求 ContinuousOutput 时钟域。修复需要把同一 TS 服务成本贯穿单源的资源准入、时钟映射和封装契约；单改 composition 条件或延长运行时截止均不能证明这三个值一致。此结论来自共享源码和 RK798 实测；Windows 的同规格单源 IDR 仍待实流验证。
