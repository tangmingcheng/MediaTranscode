# RK720 四源 4K 自动发送窗口复验

目标机运行脚本使用以下内容，启动命令为 `setsid nohup bash run.sh </dev/null >runner.log 2>&1 &`。Windows 使用下列三条独立命令。

```bash
#!/usr/bin/env bash
source /opt/mt-tools/mtenv.sh
mtenv on
source /etc/profile.d/ffenv.sh
ffenv on
export PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin:$PATH
export LD_LIBRARY_PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/mpp-lineage/build/mpp:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavutil:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavfilter:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavformat:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libswresample:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libswscale:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavcodec:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/lib:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-mpp-cancel-eos-20261118/lib:/opt/mt-tools/gcc-12.4-native/lib64
set -u
cd /home/tang/MediaTranscode-composition-09093919/acceptance/rk720
cat /proc/net/snmp >udp-before.txt
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200' >source0.out 2>source0.log &
s0=$!
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200' >source1.out 2>source1.log &
s1=$!
/home/tang/MediaTranscode-composition-09093919/out/build/rk-release/media_transcode_realtime_video_cli --media-id composition-rk720 --inputs '--input-type rtp --input-latency-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61030 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 150 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61040 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 200 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp '"'"'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210'"'"'' --inputs '--input-type rtp --input-latency-ms 250 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61050 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --preparation-storage-limit-bytes 2147483648 --grid fixed --audio-source 2 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42024 --sdp /home/tang/MediaTranscode-composition-09093919/acceptance/rk720/output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 >cli.log 2>cli-error.log &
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
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -vf "drawtext=fontfile=''C\:/Windows/Fonts/consola.ttf'':text=''frame=%{frame_num} pts=%{pts}'':fontsize=48:fontcolor=white:box=1:boxcolor=black:x=16:y=16" -c:v h264_nvenc -rc cbr -b:v 8200k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk720-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk720-source2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk720-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk720-source3.log' -PassThru; Write-Output "SOURCE3_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE3_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk720-vlc.log --extraintf=rc --rc-host=127.0.0.1:42120 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk720-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk720-received.ts}}" --sout-keep --video-filter=scene --scene-format=png --scene-ratio=300 --scene-prefix=composition-rk720-frame- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:42024' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
```

## 运行结果

目标机增量构建的 realtime CLI 已运行新增诊断。逐源逻辑引用上限与同源准备帧分配样本关联，双独立审查通过。shell 42674，远端源 42687、42688，CLI 42689，监控 42691，本机源 32268、36720，VLC 36084。

源 0、1、2、3 对应节点 26、45、69、93，四路均为 maximum_references=9810、prepared_surface_bytes=5136384。若误将每个引用当作独立物理表面，四路乘积为 201551708160 字节。此算例仅用于识别错误的预分配方案；逻辑引用可能共享表面，需约束同时存在的独立底层分配及其持有者。

CLI 自行退出 1。原始错误 TS accepted-work admission check exceeds original deadline stage=unpublished_AU_conservative_possible_report_allowance publication=0 available_ns=8082601414 release_ns=8070768354 deadline_ns=8080733558 duration_ns=2154880 earliest_start_ns=8082601414 latest_start_ns=8078578678 service_shortfall_ns=4022736 admission_path=pending_media observed_now_ns=8082601414 projected_available_ns=8082601414 watermark_sequence=362 watermark_pacing_not_before_ns=8070768354 watermark_submitted_ns=8071249551 watermark_publication=88 watermark_leading_report=0 remaining_ts_bytes=12972 remaining_media_datagrams=10 media_service_ns=2139520 rtcp_allowance_ns=15360。cursor 23 构帧 195.504342 ms，四次归还 195.384757 ms，最长源 0 单次 171.153545 ms。未按 AU 关联这两个事件。第 9 秒 CPU 58.1%（单核口径），RSS 69952 KiB，音频 filtered_phase_ns=13606，VLC 0 B。原规格 FAIL。

失败后按 PID 停源，目标两源退出 255，两端本轮临时产物及进程已核对清理。

### 逐源滤镜物理数量的账本边界

已核对 9810 的计算。MediaCompositionPayloadResidenceCompiler 把视频和音频合屏节点登记为同一个 shared owner；MediaGraphPayloadResidencePlanner::evaluate 对任一可达的持有节点计入整个 owner 的 maximumReferences 一次。其数值来自 aggregate.storage.maximumRetainedObjects，包含所有源的视频候选槽、所选音频候选槽以及两个额外对象。因此每个可达该视频合屏节点的滤镜都会计入整份共享额度。这是逻辑引用账本的保守归属，不能按源相加得出设备需求。9810 还包括可达边和其他持有者；本轮没有测出其中各项的具体数值。

可直接复用的逐源候选槽上界是 aggregate.sources[i].maximumVideoCandidates。MediaAvContinuousAggregateNode 用该数量建立该路固定容量容器，并在消费其视频端口时检查容器空间；来源为显示时点的源使用 runtime.queues.frame。规划独立表面时应先限定本源视频候选槽，再分析滤镜到该槽之间的可达边、在途输出、引用别名及旧代生命周期，不能直接把该槽数当作整个池的数量。现有 shared owner 仍用于原逻辑资源准入。

### 候选槽数的上游来源

沿四源 decoded presentation 路径核对，MediaCompositionSourceCapacityPlanner 在同一个候选增量 k 上生成 acquiring/output、packet/metadata 和 display 容量，其中 frame 队列为 2+k。2 是启动和合屏保留当前及后继显示点的结构下限；MediaAvContinuousAggregatePlanner 的显示点分支原样使用该 frame 队列数。MediaCompositionBatchAdmissionSolver 先找到可行下界，再在表示范围和共享准备存储预算内搜索最大的可行增量并 seal。同一路帧数不能仅由 RTP 输入等待毫秒和输出帧率相乘推得；源的显示点路径允许未声明固定输入帧率。

因此要约束设备分配，应在候选容量选择和最终图复核两个位置一致处理。只在最终 bind 按已选 frame 队列数配置硬件池，会把按准备存储选出的增长量转换为 DMA 承诺。应分别核算启动持有、运行时下游独立表面、当前生成中的表面以及实际可用的设备预算；硬件预算不足时，候选选择需要反馈背压或判定不可行，不能只扩大准备存储限额。此项为源码核查，尚未取得本轮 k 的数值，未改变运行策略。
