# RK848 单源 H.264/AAC RTP 长间隔重入至 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps TS/RTP

2026-12-04，复用 bad30068 的 RK844 产物，SHA-256 为 012fdc28d6894c46c35ca37aecdf806ded248f458c5911656a64a204d8cfda38，沿用 5 秒无进展策略。两代都恢复音视频并排空，未复现 RK843 的维护前缀逾期。实测出站 RTP 间隔为 3.3892691 秒，低于 RK843 的 4.3674355 秒；VLC 在重入时观测到最长 1898 ms 迟显。

## 同一网卡上的时间边界

Windows 首源结束时间 01:21:31.0719518 UTC，二代启动调用 01:21:35.3415533 UTC，间隔 4.2696015 秒。Stopwatch 测得主动等待 4260.4279 ms。两次源都自然退出 0，每代视频 106671 包、音频 5229 包。下表按同一接收网卡计时。

| 边界 | 秒 |
|---|---:|
| 首代末视频 RTP → 二代首视频 RTP | 4.4145327 |
| 首代末音频 RTP → 二代首音频 RTP | 4.3996367 |
| 视频 RTCP BYE → 二代首视频 RTP | 4.3990900 |
| 音频 RTCP BYE → 二代首音频 RTP | 4.3982335 |
| 两代出站 RTP，序号 13931→13932 | 3.3892691 |
| 两代节目视频 / 音频 PTS | 4.746711 / 4.733867 |
| 两代节目 PCR | 3.378035 |

抓包 PID 33368，VLC 8788，FFmpeg 31424/33120，RK CLI 2192677、监控 2192678。抓包 458052 包、丢包 0。出站共 234096 个 RTP，载荷 288389932 B，序号中断 0；56 个 RTCP SR 计数吻合。按边界分为 117404/116692 个出站 RTP。各代内视频/音频最大 PTS 步长为 33.334/23.223 ms。各代首、尾音频减视频 PTS 为 +2.011/+12.844 ms 和 0/+35.600 ms。

## 节点与排空

节点 21 第一次代变更的完整摘要如下。此事件只统计此追踪阶段，未提供独立的逐帧丢弃及重复计数。

```text
source_video_trace_summary node_id=21 node=VideoFrameRateNode generation=1 reason=generation_change steady_ns=1547840453532407 input_count=0 accepted_count=0 would_block_count=0 resolved_count=0 output_attempt_count=0 published_count=3600 release_count=0 release_committed_count=0 activation_count=0 release_published_count=0 unknown_lineage_node_total=0 stale_node_total=0 incomplete=0
```

二代首个 AAC 包 submitted_frames=3、priming_packets=1，first_submit_return_ns=1547840422185455、first_receive_ns=1547840474290942、packet_ready_ns=1547840489974189。二代首音频队头 target_master_ns=126972664919、now_ns=124935659751。二代 mux 最终 pending_bytes=0，produced_datagrams=116692，worst_protocol_batch_release_ns=125022396281、produced_ns=125069283647、deadline_ns=127135204601，日志没有过期的维护前缀事件。该最差协议批次未标记为维护前缀，不能推为同一个批次。

两代视频 received_eof=1、reset=reopen。发送器两代 deadline_misses=0，workerErrors=0、droppedBuffers=0，进程整机 CPU 平均 11.974292%、峰值 21.989529%，初始/最终/峰值工作集 29184000/39399424/39915520 B。最后停源后 CLI 以既有 ProgressTimeout 自然退出 1。

## 接收画面

线端两代 H.264 和 AAC 四次严格解码均退出 0。视频 3600/3570 帧、音频 5168/5126 包。VLC 录像视频、音频也均严格解码退出 0，rawvideo/null 输出有非单调 DTS 提示；录像第二代比网卡末尾少 9 帧。现场取得 50 张 VLC 原生快照。原片与输出缩至 64×36，每代在五处比对连续 13 帧，偏移分别全部为 0、+30。网卡和录像两代均有 28/26 个持续至少 200 ms 的低运动段，均能由原片内容解释，未出现 RK844 首代启动时的额外低运动。

播放器报告节目表 discontinuity，随后有五次 1887/1898/1865/1858/1829 ms 迟显。活动画面的逐帧内容完整性与代际现场播放迟显分别记录。录像的跨代视频 PTS 间隔为 4.746712 秒。

## 实际命令

```bash
cd /home/tang/MediaTranscode-composition-09093919
source /opt/mt-tools/mtenv.sh && mtenv on && ffenv on
export LD_LIBRARY_PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/rk748-pool:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/mpp-lineage/build/mpp:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavutil:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavfilter:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavformat:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libswresample:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libswscale:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavcodec:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/lib:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-mpp-cancel-eos-20261118/lib:/opt/mt-tools/gcc-12.4-native/lib64
mkdir out/acceptance/rk848 && cd out/acceptance/rk848; mkfifo control; exec 9<>control; /home/tang/MediaTranscode-composition-09093919/out/build/rk-release/media_transcode_realtime_video_cli --media-id single-rk848 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42906 --sdp output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 <control >cli.log 2>cli-error.log & cli=$!; echo CLI_PID=$cli; (while test -d /proc/$cli; do ps -p $cli -o pid=,pcpu=,rss=; sleep 2; done) >resources.log & mon=$!; echo MON_PID=$mon; wait $cli; echo CLI_EXIT=$?; tail -c 1000 cli-error.log
```

```powershell
$p=Start-Process 'D:/Wireshark/dumpcap.exe' -ArgumentList '-i "\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}" -s 0 -f "udp and (dst portrange 42906-42907 or dst portrange 61020-61023)" -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk848.pcapng -a duration:300 -q' -WindowStyle Hidden -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk848-capture.log' -PassThru; "CAP=$($p.Id)";$cap=$p
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk848-vlc.log --extraintf=rc --rc-host=127.0.0.1:42908 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk848-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=150 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-rk848-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk848-received.ts}}" --sout-keep rtp://@:42906' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
foreach ($generation in 1,2) {if ($generation -eq 2){$gap=[Diagnostics.Stopwatch]::StartNew();Start-Sleep -Milliseconds 4250;"wait_ms=$($gap.Elapsed.TotalMilliseconds)"};"start=$([DateTime]::UtcNow.ToString('o'))";$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput ('D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk848-source{0}.out' -f $generation) -RedirectStandardError ('D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk848-source{0}.log' -f $generation) -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); "ended=$([DateTime]::UtcNow.ToString('o'))"; Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; if ($p.ExitCode -ne 0) {break}}
```

离线逐代 TS 和 VLC 录像分别执行下列检查。灰度对照使用同一 120 秒原片。

```text
D:/mabs/local64/bin-video/ffmpeg.exe -v error -xerror -err_detect explode -threads 6 -i FILE -map 0:v:0 -filter_threads 2 -vf scale=64:36:flags=area,format=gray -fps_mode passthrough -f rawvideo -
D:/mabs/local64/bin-video/ffmpeg.exe -v error -xerror -err_detect explode -threads 6 -i FILE -map 0:a:0 -f null -
D:/mabs/local64/bin-video/ffprobe.exe -v quiet -show_streams -show_packets -show_entries stream=index,codec_type:packet=stream_index,pts_time,dts_time -of json FILE
```

清理本轮 60 个本机文件，实流产物残留 0 个。目标机确认 CLI 和监控退出，清理五个临时文件及空目录。原片、回退包、r4 保留。
