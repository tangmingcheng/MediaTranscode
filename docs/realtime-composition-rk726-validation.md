# RK726 四路帧队列容量对照

仅在目标机将 frame 队列设为结构下限 2，保留生产启动容量求解，所选增量可随成本重新计算。该设定仅用于诊断。启动命令 `setsid nohup bash run.sh </dev/null >runner.log 2>&1 &`。

```bash
#!/usr/bin/env bash
source /opt/mt-tools/mtenv.sh
mtenv on
source /etc/profile.d/ffenv.sh
ffenv on
export PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin:$PATH
export LD_LIBRARY_PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/mpp-lineage/build/mpp:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavutil:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavfilter:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavformat:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libswresample:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libswscale:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavcodec:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/lib:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-mpp-cancel-eos-20261118/lib:/opt/mt-tools/gcc-12.4-native/lib64
set -u
cd /home/tang/MediaTranscode-composition-09093919/acceptance/rk726
cat /proc/net/snmp >udp-before.txt
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200' >source0.out 2>source0.log &
s0=$!
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200' >source1.out 2>source1.log &
s1=$!
/home/tang/MediaTranscode-composition-09093919/out/build/rk-release/media_transcode_realtime_video_cli --media-id composition-rk726 --inputs '--input-type rtp --input-latency-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61030 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 150 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61040 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 200 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp '"'"'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210'"'"'' --inputs '--input-type rtp --input-latency-ms 250 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61050 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --preparation-storage-limit-bytes 2147483648 --grid fixed --audio-source 2 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42024 --sdp /home/tang/MediaTranscode-composition-09093919/acceptance/rk726/output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 >cli.log 2>cli-error.log &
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
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -vf "drawtext=fontfile=''C\:/Windows/Fonts/consola.ttf'':text=''frame=%{frame_num} pts=%{pts}'':fontsize=48:fontcolor=white:box=1:boxcolor=black:x=16:y=16" -c:v h264_nvenc -rc cbr -b:v 8200k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk726-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk726-source2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk726-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk726-source3.log' -PassThru; Write-Output "SOURCE3_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE3_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk726-vlc.log --extraintf=rc --rc-host=127.0.0.1:42120 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk726-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk726-received.ts}}" --sout-keep --video-filter=scene --scene-format=png --scene-ratio=300 --scene-prefix=composition-rk726-frame- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:42024' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
```

## 失源及重入

RKMPP 源 4169607、4169608，CLI 4169609，监控 4169611、4169612；Windows 两源 5508、31128，VLC 20124。08:54:38 确认进程身份后 kill -TERM 4169608。08:55:01 按上列 source1 命令启动 4174790，日志改为 source1-reentry.out/log。两个 Windows 源自然退出 0，目标源 0 退出 0，08:56:09 停止 4174790，形成全失源。随后按同一 Windows 源 2 命令重启携音频源 PID 24088，日志前缀改为 rk726-return2。

四路均记录 first_commit，其中一路 audio_count=59。VLC 原生快照 00301/00601 可见四格，01201/01501 右上格为黑，01801 四格再次可见。全失源后 03901、04201、04501 四格灰度均值均为 0。接收 TS 155323156 B；ffprobe 检出 3840×2160 H.264 和 44100 Hz 双声道 AAC。对接收文件运行 ffmpeg -map 0:a:0 -af silencedetect=n=-60dB:d=2 -f null -，末尾静音区间 119.697732 至 149.647324 秒。未证实携音频源重入后接收端恢复正常声音。

CLI 在约 153 秒自行退出 1。首错 TS accepted-work admission check exceeds original deadline，stage=unpublished_AU_conservative_possible_report_allowance，admission_path=pending_media，release_ns=154177497384，deadline_ns=154305337685，duration_ns=80851200，earliest_start_ns=154231266799，latest_start_ns=154224486485，service_shortfall_ns=6780314。末次漂移记录 generation=2、filtered_phase_ns=11338。encodedPacketsPushed=50280、droppedBuffers=0、peakWorkingSetBytes=62939136，84 秒 ps 的累计单核口径 CPU 154%。同尺寸 system-dma32 一次扫描仍观察到 354 个独立 inode。小稳态队列修正后首批交付成功，但仍有大量设备缓冲，以及音频源重入阶段的发送期限失败。两位置仅为诊断条件。临时规划改动已回退，目标机恢复后的 Release 增量构建成功。

## 期限分解

首错现场另有 observed_now_ns=154231124215、projected_available_ns=154231266799、remaining_ts_bytes=490304、remaining_media_datagrams=373、media_service_ns=80835840、rtcp_allowance_ns=15360。原窗口为 127.840301 ms。到本次检查时，距尾部 release 已过 53.626831 ms；已发布工作预测在观察后 0.142584 ms 可让出出口，此时距截止只剩 74.070886 ms。尾部媒体发送本身仍需 80.835840 ms。即使反事实地同时移除全部 RTCP 预留和这 0.142584 ms 的剩余排队，仍缺 6.622370 ms。放宽 RTCP 记账无法解释或消除本次失败。

MediaTsAcceptedWorkPlanner::plan 从观察时间和最近已提交水位开始，推进已发布记录的服务时间；validateTail 检查剩余 unpublished tail。release 到观察之间的 53.626831 ms 是媒体时钟差，可能包含已发送前缀，不能直接归因于线程迟醒或编码。需用同一失败 AU 的 pending_au_failure、current_au_failure、ts_pes_preparation 和 previous_completed_au_trace 对齐编码、PES 准备、首轮 poll 和最后一次发送回执，区分媒体晚到、队列等待和已消耗的发送服务。RK726 留存记录缺少这些按 AU 关联的明细。
