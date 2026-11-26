# RK723 四源启动容量复现

目标机启动命令 `setsid nohup bash run.sh </dev/null >runner.log 2>&1 &`。目标机临时选择 RK722 相同的首个可行候选。

```bash
#!/usr/bin/env bash
source /opt/mt-tools/mtenv.sh
mtenv on
source /etc/profile.d/ffenv.sh
ffenv on
export PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin:$PATH
export LD_LIBRARY_PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/mpp-lineage/build/mpp:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavutil:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavfilter:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavformat:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libswresample:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libswscale:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavcodec:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/lib:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-mpp-cancel-eos-20261118/lib:/opt/mt-tools/gcc-12.4-native/lib64
set -u
cd /home/tang/MediaTranscode-composition-09093919/acceptance/rk723
cat /proc/net/snmp >udp-before.txt
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200' >source0.out 2>source0.log &
s0=$!
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200' >source1.out 2>source1.log &
s1=$!
/home/tang/MediaTranscode-composition-09093919/out/build/rk-release/media_transcode_realtime_video_cli --media-id composition-rk723 --inputs '--input-type rtp --input-latency-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61030 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 150 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61040 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 200 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp '"'"'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210'"'"'' --inputs '--input-type rtp --input-latency-ms 250 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61050 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --preparation-storage-limit-bytes 2147483648 --grid fixed --audio-source 2 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42024 --sdp /home/tang/MediaTranscode-composition-09093919/acceptance/rk723/output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 >cli.log 2>cli-error.log &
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
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -vf "drawtext=fontfile=''C\:/Windows/Fonts/consola.ttf'':text=''frame=%{frame_num} pts=%{pts}'':fontsize=48:fontcolor=white:box=1:boxcolor=black:x=16:y=16" -c:v h264_nvenc -rc cbr -b:v 8200k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk723-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk723-source2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk723-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk723-source3.log' -PassThru; Write-Output "SOURCE3_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE3_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk723-vlc.log --extraintf=rc --rc-host=127.0.0.1:42120 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk723-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk723-received.ts}}" --sout-keep --video-filter=scene --scene-format=png --scene-ratio=300 --scene-prefix=composition-rk723-frame- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:42024' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
```

## 结果

RKMPP 源 PID 165169、165170，CLI 165171，监控 165173、165175。Windows 源 PID 35344、29652，VLC 39140。CLI 自行退出 1；两路目标源测试结束后停止并返回 255。VLC 接收文件为 0 B，无画面和有效 A/V 漂移。最后一次 ps 采样为运行 3 秒、CPU 38.0%（单核口径）、RSS 46196 KiB。

首错节点 36，MediaAvStartupCoordinatorNode，atomic_startup code=12，generation=1。stream=video identity=composition-rk723.source.1.input.video sequence=3 buffered_units=2 capacity_units=2 buffered_bytes=6220800 incoming_bytes=3110400 capacity_bytes=6220800。第二路纯视频输入收到第三个单元时，两项容量同时耗尽。encodedPacketsPushed=0、droppedBuffers=0、backpressureItems=147。该结果确定两帧结构下限不能覆盖这次真实启动，不能据此把三帧定为通用容量。目标机临时候选改动已回退，恢复后的 Release 增量构建成功。

## 启动时间跨度核对

源 1 在目标机通过 stream copy 发送。对原文件运行以下只读命令，前 16 个显示时间戳从 0.000000 秒到 0.500000 秒，第二个为 0.033333 秒；本机同名指定源的 r_frame_rate 与 avg_frame_rate 均为 30/1。

`/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffprobe -v error -select_streams v:0 -read_intervals '%+#32' -show_frames -show_entries frame=best_effort_timestamp_time -of csv=p=0 /home/tang/test-continuous-120s.mp4 | head -18`

当前 MediaAvSyncStartupPolicyPlanner::prepare 给出 500 ms preroll。纯视频的 DecodedPresentationSpan 使用最后一个显示点与第一个显示点的差，因此这段源文件需要至少 16 个点覆盖 15 个间隔。按 RK723 的单元字节数，16 个点需要 49,766,400 字节逻辑启动载荷。该计算只描述源文件前缀和该策略，无法证明 RTP 运行期间的最大密度、音视频对齐容量或物理 DMA 占用。

MediaCompositionSourceFixedRequest 已持有逐源 timing；MediaRealtimeCompositionSourceFactsPlanner 仅在它为 MediaObservedVideoCadence 时写入源帧率。规划时需要区分有观测帧率与只有显示点的来源；不能直接使用输出帧率补齐。源的启动容量与支持聚合器保留当前帧和后继帧的队列容量具有不同依据。

生产入口进一步核对：MediaRealtimeCompositionInputPreparer 对所有源选择 SourcePresentation；MediaRawRtpInputPreparer 仅在 CanonicalIntervals 下创建 frameRateObserver。因此当前合屏交给 solver 的 timing 是空标记 MediaSourcePresentationTiming，不携带显示点序列。锁内 MediaPreparedRtpStreamStorageSnapshot 也只有对象计数及高水位。底层保有待重放的报文，但这两种 planner 产品均未提供按媒体时间统计的逐源帧密度。单路转码的现有观察器由相邻非同值 marker 时间戳的最后一次差值计算有理帧率，不能给出一个启动窗口内的最大帧数。把它直接用于合屏会丢失 VFR 的密度变化；显示时间回退也会在无符号差值中表现为大正数。

现场补查命令 `D:/mabs/local64/bin-video/ffprobe.exe -v error -select_streams v:0 -read_intervals '%+#12' -show_packets -show_entries packet=pts_time,dts_time -of csv=p=0 D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4`。前 12 包 PTS/DTS 相同且递增，只能证实这个输入前缀，不覆盖发送顺序与显示顺序不同的媒体。后续规划需要独立的启动密度证据或由实际可用存储限定的启动协议，同时保留按显示时间放行的条件。

## 输入信令交叉检查

本机指定连续源的 H.264 SPS 含 frame_mbs_only_flag=1、fixed_frame_rate_flag=1、time_scale=60000、num_units_in_tick=1000。对同一源以两种 Windows 发送端的编码器和码控配置分别输出一个访问单元，H.264 NVENC 同样声明固定图像时序；HEVC NVENC 的 VUI 有 time_scale=30、num_units_in_tick=1，但 poc_proportional_to_timing_flag=0，且子层 0 的 fixed_pic_rate_general_flag 和 fixed_pic_rate_within_cvs_flag 均为 0。该组语法未声明固定显示间隔。H.264 固定标志约束 HRD 输出时间；如何映射为 RTP 显示时间还需结合发送会话事实。这些结果来自离线编码器信令检查，未采集运行中的 RTP。当前 MediaSpsVuiFacts 发布色彩范围与像素宽高比，没有输出时序证据。仅增加 SPS 固定帧率解析无法覆盖本次四源。

三次 FFmpeg 检查均使用指定源，输出到 null muxer；两次 NVENC 命令退出 0，无临时媒体。具体参数如下。

```powershell
& 'D:/mabs/local64/bin-video/ffmpeg.exe' -hide_banner -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -frames:v 1 -c:v copy -bsf:v trace_headers -f null NUL
& 'D:/mabs/local64/bin-video/ffmpeg.exe' -hide_banner -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -frames:v 1 -c:v h264_nvenc -rc cbr -b:v 8200k -g 60 -bsf:v trace_headers -f null -
& 'D:/mabs/local64/bin-video/ffmpeg.exe' -hide_banner -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -frames:v 1 -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -bsf:v trace_headers -f null -
```
