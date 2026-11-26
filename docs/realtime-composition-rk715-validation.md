# RK715 四源 4K 自动发送窗口复验

目标机运行脚本使用以下内容，启动命令为 `setsid nohup bash run.sh </dev/null >runner.log 2>&1 &`。Windows 使用下列三条独立命令。

```bash
#!/usr/bin/env bash
source /opt/mt-tools/mtenv.sh
mtenv on
source /etc/profile.d/ffenv.sh
ffenv on
export PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin:$PATH
export LD_LIBRARY_PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavcodec:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/lib:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-mpp-cancel-eos-20261118/lib:/opt/mt-tools/gcc-12.4-native/lib64
set -u
cd /home/tang/MediaTranscode-composition-09093919/acceptance/rk715
cat /proc/net/snmp >udp-before.txt
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200' >source0.out 2>source0.log &
s0=$!
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200' >source1.out 2>source1.log &
s1=$!
/home/tang/MediaTranscode-composition-09093919/out/build/rk-release/media_transcode_realtime_video_cli --media-id composition-rk715 --inputs '--input-type rtp --input-latency-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61030 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 150 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61040 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 200 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp '"'"'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210'"'"'' --inputs '--input-type rtp --input-latency-ms 250 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61050 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --preparation-storage-limit-bytes 2147483648 --grid fixed --audio-source 2 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42024 --sdp /home/tang/MediaTranscode-composition-09093919/acceptance/rk715/output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 >cli.log 2>cli-error.log &
cli=$!
cat /proc/$cli/maps >cli-maps.txt 2>/dev/null
printf 'SOURCE0=%s SOURCE1=%s CLI=%s\n' "$s0" "$s1" "$cli" >pids.txt
(while kill -0 "$cli" 2>/dev/null; do date -Ins; ps -p "$cli" -o pid=,etimes=,pcpu=,rss=,vsz=; sleep 1; done) >monitor.log &
mon=$!
printf 'MONITOR=%s\n' "$mon" >>pids.txt
wait "$cli"; printf 'CLI_EXIT=%s\n' "$?" >result.txt
wait "$mon"
cat /proc/net/snmp >udp-after.txt
wait "$s0"; printf 'SOURCE0_EXIT=%s\n' "$?" >>result.txt
wait "$s1"; printf 'SOURCE1_EXIT=%s\n' "$?" >>result.txt
printf 'RUN_FINISHED=1\n' >>result.txt

```

```powershell
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -vf "drawtext=fontfile=''C\:/Windows/Fonts/consola.ttf'':text=''frame=%{frame_num} pts=%{pts}'':fontsize=48:fontcolor=white:box=1:boxcolor=black:x=16:y=16" -c:v h264_nvenc -rc cbr -b:v 8200k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk715-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk715-source2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk715-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk715-source3.log' -PassThru; Write-Output "SOURCE3_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE3_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk715-vlc.log --extraintf=rc --rc-host=127.0.0.1:42120 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk715-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk715-received.ts}}" --sout-keep --video-filter=scene --scene-format=png --scene-ratio=300 --scene-prefix=composition-rk715-frame- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:42024' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
```

## 运行结果

启动 shell 报告 3975796，目标源 3975799、3975800，CLI 3975801，监控 3975803。本机源 27372、36268，VLC 36616。CLI 自行退出 1。最先报错的是 FileMuxNode 96，原始错误为 MPEG-TS access unit has no transport service window stream=video emit_ns=15074985204 dispatch_ns=15167060646 available_ns=15201895235 last_committed_kind=maintenance service_start_ns=15201895235 actual_now_ns=15204129828 remaining_ns=-34834589 payload_bytes=8648 wire_bytes=8732。没有对应发送器 datagram_reservation_trace。维护包已提交后的可用时刻比该视频的 dispatch 晚 34.834589 ms。

cursor 17 最慢构帧 99.908835 ms，其中四个候选归还合计 95.800958 ms，最长 42.792321 ms（源 0）。该最大值和 mux 错误尚未按同一视频单元对应。上一轮前移逻辑预留后仍出现慢归还。15 秒采样 CPU 30.3%（单核口径），RSS 85268 KiB；音频 sequence 154 filtered_phase_ns=9070；VLC 接收文件观测为 0 B，无解码画面、音频或持续稳定性验收。原规格复验 FAIL。

目标机两路源均自然退出 0。两端本轮进程及产物已核对清理。

### 上游实现及目标机分配器核验

FFmpeg 当前上游 av_buffer_pool_get 的空池分支仍在释放 pool->mutex 前执行 pool_alloc_buffer。此次检索未找到可直接更新以消除该临界区的已合入修复。目标机 hwcontext_rkmpp.c 的分配器在固定池模式中先检查 nb_frames，再写 frames[nb_frames] 并递增；仅将底层分配移到锁外会改变对这段共享状态的串行保护，还可能导致并行扩容。不能以修改通用 libavutil 锁范围来修复本链路。[FFmpeg 上游实现](https://github.com/FFmpeg/FFmpeg/blob/master/libavutil/buffer.c)

目标机 hwcontext.c 在初始化正数 initial_pool_size 时，同时取得指定数量的帧后才归还。RKMPP 分配器为该输出构造一个 DRM 对象，objects[0].size 来自 mpp_buffer_get_size。可从同一目标后端取得表面的实际字节，并采用 FFmpeg 已有的固定池准备语义。尚缺生产滤镜 sink 初始化之前绑定数量和跨代物理额度的项目实现。未调整目标机或本机依赖。

### 数量绑定时点与 FFmpeg 字段语义

VideoFilterGraphBuilder::build 在 parseFilterDescription 成功之后、avfilter_graph_config 之前已经持有实际滤镜实例；这里能设置已规划的输出池参数。目标机 rkrga_common.c 的配置路径调用 init_hwframes_ctx（第 1147 行），随后初始化新的输出帧上下文。运行时拿到已配置的 sink 才写 initial_pool_size 已错过分配时点。

AVFilterContext::extra_hw_frames 定义的是滤镜内部需求之外供下游持有的数量。FFmpeg 的 ff_filter_init_hw_frames 对 initial_pool_size 为零的动态池保留原状，只有固定池分支才加上额外帧数。由此，即便在 builder 的正确时点设置 extra_hw_frames，也不能仅靠调用通用 helper 把当前 RGA 动态池变为固定池。若采用固定池，目标后端必须显式提供固定池能力；planner 必须先分清内部在途和下游持有的数量，配置后从生产 sink 验证总容量。依赖能力识别也需覆盖此行为，现有 matchesRuntime 仅核对版本文本及库配置字符串。[FFmpeg 上游实现](https://github.com/FFmpeg/FFmpeg/blob/master/libavfilter/avfilter.c)

### RKMPP 同步缩放固定池能力构建

在目标机项目内的依赖构建树 out/dependency-work/ffmpeg-retry（HEAD 92aec19）应用 3rds/rkmpp-lineage/ffmpeg-scale-fixed-pool.patch。作用域为 scale_rkrga、async_depth=0 且上游显式配置非负 extra_hw_frames；总数为一个正在生成的 DST 加下游持有数。默认值 -1 保留动态池；INT_MAX 在相加前返回 EINVAL。尚未从生产 planner 下发容量。

目标机全核增量构建 libavfilter.so.11 成功，同时重链构建树内的 libavcodec、libavformat。新 libavfilter SHA256 为 99e361094dd93ca65108403fd1439fe13a7ca771fe3de1fd456f2c0ce9799817，既有 prefix 库 SHA256 为 70f0e597832307bd7225d708cf3b91ecfbcdd99d9bfbe3989f965196fa1a2995。未安装或替换 prefix 库。补丁在目标源码上正向应用、反向检查均成功；回退源码可执行 git apply -R 后重建。没有运行修改后库的四源验收。

审查发现描述符数组字节乘法在 32 位环境可能溢出，已改用 av_malloc_array；同补丁两段反向检查通过，全核增量重建成功，最终 libavutil.so.60 SHA256 为 45ca7755065f18b6d1af4d333d7c784a8eef8300437f60c747aa18f3aef6858d。验证运行需选择上述构建树内匹配的 libavutil 与 libavfilter。
