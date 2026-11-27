# RK730 生产配置逐帧归还诊断

启动命令 `setsid nohup bash run.sh </dev/null >runner.log 2>&1 &`。

```bash
#!/usr/bin/env bash
source /opt/mt-tools/mtenv.sh
mtenv on
source /etc/profile.d/ffenv.sh
ffenv on
export PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin:$PATH
export LD_LIBRARY_PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/mpp-lineage/build/mpp:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavutil:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavfilter:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavformat:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libswresample:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libswscale:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavcodec:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/lib:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-mpp-cancel-eos-20261118/lib:/opt/mt-tools/gcc-12.4-native/lib64
set -u
cd /home/tang/MediaTranscode-composition-09093919/acceptance/rk730
cat /proc/net/snmp >udp-before.txt
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200' >source0.out 2>source0.log &
s0=$!
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200' >source1.out 2>source1.log &
s1=$!
/home/tang/MediaTranscode-composition-09093919/out/build/rk-release/media_transcode_realtime_video_cli --media-id composition-rk730 --inputs '--input-type rtp --input-latency-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61030 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 150 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61040 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 200 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp '"'"'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210'"'"'' --inputs '--input-type rtp --input-latency-ms 250 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61050 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --preparation-storage-limit-bytes 2147483648 --grid fixed --audio-source 2 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42024 --sdp /home/tang/MediaTranscode-composition-09093919/acceptance/rk730/output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 >cli.log 2>cli-error.log &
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
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -vf "drawtext=fontfile=''C\:/Windows/Fonts/consola.ttf'':text=''frame=%{frame_num} pts=%{pts}'':fontsize=48:fontcolor=white:box=1:boxcolor=black:x=16:y=16" -c:v h264_nvenc -rc cbr -b:v 8200k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk730-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk730-source2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk730-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk730-source3.log' -PassThru; Write-Output "SOURCE3_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE3_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk730-vlc.log --extraintf=rc --rc-host=127.0.0.1:42120 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk730-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk730-received.ts}}" --sout-keep --video-filter=scene --scene-format=png --scene-ratio=300 --scene-prefix=composition-rk730-frame- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:42024' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
```

## 结果

目标源 70558、70559，CLI 70560，监控 70562、70563；Windows 源 11528、12484，VLC 32956。CLI 自行退出 1，目标源结束后返回 255。前缀视频序号 1–2、音频序号 1，选窗 127579937 ns，与 RK729 一致。首错 MPEG-TS access unit has no transport service window stream=video emit_ns=14838372430 dispatch_ns=14965952367 available_ns=15265282463 last_committed_kind=maintenance service_start_ns=15265282463 actual_now_ns=15272287040 remaining_ns=-299330096 payload_bytes=16544 wire_bytes=16700。pending_au_failure 对应视频序号 15，codec_input_pts=14，codec_packet_bytes=16027，ready_master_ns=15272206539，晚于 dispatch 306.254172 ms。

aggregate_video_candidate_releases node=6 generation=1 video_cursor=14 build_ns=513690373 release_count=4 release_total_ns=509924597 longest_release_ns=201600406 longest_release_source=0。归还占本帧构建墙钟时间 99.27%，其余工作合计 3.765776 ms。这四次调用计量的是 owner 线程内 source.video.pop_front() 整段墙钟时间，包含析构与抢占；无法从该数拆分 CPU、锁等待及驱动时间。MediaFixedCapacityStorage 的环形出队只 destroy_at 当前 shared_ptr 并更新头索引，没有移动其余元素。最长一次来自源 0，其余三次合计 308.324191 ms。

encodedPacketsPushed=208，droppedBuffers=0，平均整机口径进程 CPU 37.68%，峰值工作集 94015488 B，末次 ps RSS 91284 KiB。一次同尺寸 DMA inode 扫描为 463。VLC 接收文件 0 B，无画面、音频恢复或持续漂移验收结果。

## 归还锁观测能力

目标 FFmpeg checkout 为 92aec19cedcfc55cd5ef0a8b2fff1ca998bcb696。目标与对照时的 FFmpeg 上游 master 均在持有同一池 mutex 时处理空池分配和归还入链。更新到所检查的上游实现仍会保留这一同步区间。最后一个旧池引用的归还还可能在解锁后触发池销毁；两种耗时不能混记。参考 https://github.com/FFmpeg/FFmpeg/blob/master/libavutil/buffer.c 。

在 RKMPP 实机通过 readelf、nm、objdump 核实本轮 libavutil.so 的 .text 虚拟地址等于文件偏移，pool_release_buffer 的 pthread_mutex_lock 调用指令位于 0x31214，返回后的首条指令位于 0x31218。sysfs 公布动态 uprobe PMU 类型 6。在临时诊断进程自身上分别创建两个 perf_event_open 事件（AArch64 syscall 241，pid=0，cpu=-1，disabled=1，config1=该库绝对路径，config2=对应文件偏移）；三次对同一 64 B AVBufferPool 执行 get/unref 后，两侧计数精确为 [3, 3]。已关闭事件描述符并释放缓冲池，未写 tracefs。该检查仅验证精确观测点在此二进制能工作；尚未测得实际四源节点的锁等待时间或其持锁者。重新构建 libavutil 后必须重新核实指令偏移。
