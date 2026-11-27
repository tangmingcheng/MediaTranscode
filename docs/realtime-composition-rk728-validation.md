# RK728 发送预留边界诊断

只在目标测试构建将自动选窗结果设置到已有 encodedReservationLead，判断现有容量能否容纳这个边界。该值不是建议部署延迟。运行脚本命令为 `setsid nohup bash run.sh </dev/null >runner.log 2>&1 &`。

```bash
#!/usr/bin/env bash
source /opt/mt-tools/mtenv.sh
mtenv on
source /etc/profile.d/ffenv.sh
ffenv on
export PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin:$PATH
export LD_LIBRARY_PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/mpp-lineage/build/mpp:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavutil:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavfilter:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavformat:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libswresample:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libswscale:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavcodec:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/lib:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-mpp-cancel-eos-20261118/lib:/opt/mt-tools/gcc-12.4-native/lib64
set -u
cd /home/tang/MediaTranscode-composition-09093919/acceptance/rk728
cat /proc/net/snmp >udp-before.txt
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200' >source0.out 2>source0.log &
s0=$!
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200' >source1.out 2>source1.log &
s1=$!
/home/tang/MediaTranscode-composition-09093919/out/build/rk-release/media_transcode_realtime_video_cli --media-id composition-rk728 --inputs '--input-type rtp --input-latency-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61030 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 150 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61040 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 200 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp '"'"'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210'"'"'' --inputs '--input-type rtp --input-latency-ms 250 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61050 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --preparation-storage-limit-bytes 2147483648 --grid fixed --audio-source 2 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42024 --sdp /home/tang/MediaTranscode-composition-09093919/acceptance/rk728/output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 >cli.log 2>cli-error.log &
cli=$!
cat /proc/$cli/maps >cli-maps.txt 2>/dev/null
printf 'SOURCE0=%s SOURCE1=%s CLI=%s\n' "$s0" "$s1" "$cli" >pids.txt
(while kill -0 "$cli" 2>/dev/null; do date -Ins; ps -p "$cli" -o pid=,etimes=,pcpu=,rss=,vsz=; sleep 1; done) >monitor.log &
mon=$!
printf 'MONITOR=%s\n' "$mon" >>pids.txt
(while kill -0 "$cli" 2>/dev/null; do
    awk 'FNR==1 {size=0; exporter=""; inode=""} /^size:/ {size=$2} /^ino:/ {inode=$2} /^exp_name:/ {exporter=$2} size==5136384 && exporter!="" && inode!="" {seen[exporter "/" inode]=exporter} END {for(i in seen) n[seen[i]]++; for(e in n) print e,n[e]}' /proc/"$cli"/fdinfo/* 2>/dev/null
    sleep 1
done) >tile-exporters.log &
tilemon=$!
printf 'TILE_MONITOR=%s\n' "$tilemon" >>pids.txt
wait "$cli"; printf 'CLI_EXIT=%s\n' "$?" >result.txt
wait "$mon"
wait "$tilemon"
cat /proc/net/snmp >udp-after.txt
wait "$s0"; printf 'SOURCE0_EXIT=%s\n' "$?" >>result.txt
wait "$s1"; printf 'SOURCE1_EXIT=%s\n' "$?" >>result.txt
printf 'RUN_FINISHED=1\n' >>result.txt
```

```powershell
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -vf "drawtext=fontfile=''C\:/Windows/Fonts/consola.ttf'':text=''frame=%{frame_num} pts=%{pts}'':fontsize=48:fontcolor=white:box=1:boxcolor=black:x=16:y=16" -c:v h264_nvenc -rc cbr -b:v 8200k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk728-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk728-source2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk728-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk728-source3.log' -PassThru; Write-Output "SOURCE3_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE3_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk728-vlc.log --extraintf=rc --rc-host=127.0.0.1:42120 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk728-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk728-received.ts}}" --sout-keep --video-filter=scene --scene-format=png --scene-ratio=300 --scene-prefix=composition-rk728-frame- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:42024' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
```

## 结果

目标源 25795、25796，CLI 25797，监控 25799、25801；Windows 源 29224、2952，VLC 13236。停止已核验身份的源 29224 后，使用上列相同的 Windows 源 2 命令恢复，输出日志前缀改为 rk728-return2，重入 PID 33932。完整四源和所选音频规格沿用 RK727。首发时已看到 2 个视频 AU、1 个音频 AU；minimum_ns=58959360、paced_ns=127645028、prepared_ns=39756653、selected_ns=admitted_ns=2112808320。实际前缀与 RK727 不同，不能据此推导最小可行窗口。

VLC 接收录制 116052588 B，ffprobe 检出 H.264 3840×2160 和 AAC 44100 Hz 双声道。VLC 原生快照 01201 的左下格灰度均值为 0.2，另三格为 50.3、50.5、50.4；01501 左下恢复至 49.5。离线 FFmpeg silencedetect（-60 dB，至少 2 秒）确认静音 31.991497–46.322086 秒。将接收文件 -ss 54 -t 4 与指定源开头 25 秒均解码为 4 kHz 单声道浮点 PCM，对 15999 个样点做滑动归一化互相关，峰值 0.9982669，对应源片段偏移 1.65625 秒。重入后接收音频可与真实素材对应。generation=2 sequence=683 filtered_phase_ns=11338。

CLI 在约 102 秒退出 1。首错 Datagram GBRA reservation misses its immutable completion deadline，sequence=94970，release_ns=101963406684，deadline_ns=102003163337，not_before_ns=102003061322，not_after_ns=102002946377，duration_ns=216960，queue_wire_bytes=8136，previous_submitted_sequence=94969。数据报的实际截止距 release 39.756653 ms，最早发送时刻超过最晚开始时刻 114945 ns。上层 AU 采用 2112.808320 ms 并未消除这项逐数据报约束。droppedBuffers=0，encodedPacketsPushed=32225，整机口径进程 CPU 平均 21.03%、峰值 43.48%，peakWorkingSetBytes=65916928；一次同尺寸 DMA inode 扫描为 449。目标源最终退出码均为 0。本轮定位失源后的音视频恢复与两层期限，诊断构建不构成发布验收。选窗源码已回退并完成 Release 重建。

## 序号 94970 的服务时间核算

MediaDatagramWireDeadlinePlan::canonicalDeadline 在物化时计算 max(release, materializedAt) + maximumResidence；协议有截止时取两者较早者。发送器不重新开启这个窗口。MediaDatagramPacingController::markSubmitted 用前一包提交完成时间加该包的服务时长更新 theoreticalArrivalTime；reserve 取它和当前包 release 的较晚者，再与 deadline 减当前包服务时长比较。

此包检查时 now_ns=102002858362，距最晚开始 88015 ns。前一包的服务约束要求再等 202960 ns，故仍缺 114945 ns。当前包服务时长为 216960 ns，出口已按 6250000 B/s（50 Mbps）计费。这次 reserve 被前一包的服务约束挡住；仅把当前包的调用提前无法恢复窗口。更早的物化、提交或线程迟醒是否共同消耗了余量尚未确定。

失败现场保留了最终截止，未摘录同序号 reservation_failed 的 protocolDeadlineObservation。仅用最终截止与 release 之差，无法区分是协议截止、端点驻留截止还是两者同时取到该值。下次失败需按 sequence 同时摘录发送预留诊断及上一包提交完成时间，保留物化时刻、协议截止和 completionLimit 后再确定哪一层先限制发送。

### 按序号核对限制来源

本链路为 MPEG-TS over RTP。MediaRtpWireDatagramMaterializer 向端点截止计算传入 TS 的 completionLimit；它可能已经被后续 PCR/PSI 的最晚服务起点收紧。原始 AU 截止、前缀完成上限和端点驻留上限因此是三个不同的值。利用现有 datagram_reservation_trace 即可对齐，无需修改热路径。先按失败 datagram 的 generation、endpoint、sequence 提取完整 reservation_failed 行，检查 publication_role。媒体包比较 original_protocol_deadline_master_ns、prefix_completion_limit_master_ns 和 deadline_master_ns；前置 RTCP 使用 protected_media_original_deadline_master_ns。最终值低于前缀上限即可定位到端点驻留限制；两者相等时还需用同一端点的 maximumResidence 与 max(release_master_ns, materialized_master_ns) 重建驻留上限，识别相等的情况。前缀上限低于原始 AU 截止时应检查该批次的维护义务。

以已归档的 RK540 序号 120676 回查：原始协议截止、前缀完成上限和最终截止均为 132638265905 ns，而物化时刻为 132612169278 ns，物化到截止仅 26.096627 ms。该样本显示 TS 维护未额外收紧这次前缀。RK728 序号 94970 缺少同序号上述字段，不能将 RK540 的结论移用于 RK728。
