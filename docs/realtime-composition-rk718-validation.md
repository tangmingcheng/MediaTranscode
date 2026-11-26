# RK718 四源 4K 自动发送窗口复验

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
cd /home/tang/MediaTranscode-composition-09093919/acceptance/rk718
cat /proc/net/snmp >udp-before.txt
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200' >source0.out 2>source0.log &
s0=$!
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200' >source1.out 2>source1.log &
s1=$!
/home/tang/MediaTranscode-composition-09093919/out/build/rk-release/media_transcode_realtime_video_cli --media-id composition-rk718 --inputs '--input-type rtp --input-latency-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61030 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 150 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61040 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 200 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp '"'"'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210'"'"'' --inputs '--input-type rtp --input-latency-ms 250 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61050 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --preparation-storage-limit-bytes 2147483648 --grid fixed --audio-source 2 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42024 --sdp /home/tang/MediaTranscode-composition-09093919/acceptance/rk718/output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 >cli.log 2>cli-error.log &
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
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -vf "drawtext=fontfile=''C\:/Windows/Fonts/consola.ttf'':text=''frame=%{frame_num} pts=%{pts}'':fontsize=48:fontcolor=white:box=1:boxcolor=black:x=16:y=16" -c:v h264_nvenc -rc cbr -b:v 8200k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk718-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk718-source2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk718-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk718-source3.log' -PassThru; Write-Output "SOURCE3_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE3_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk718-vlc.log --extraintf=rc --rc-host=127.0.0.1:42120 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk718-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk718-received.ts}}" --sout-keep --video-filter=scene --scene-format=png --scene-ratio=300 --scene-prefix=composition-rk718-frame- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:42024' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
```

## 运行结果

目标构建树内已修正 av_log 的 AVHWFramesContext 参数；libavutil 增量构建成功，双独立静态审核通过。RK717 两路远端源自然结束且两端临时产物已清理。RK718 启动 shell 4153025，源 4153028、4153029，CLI 4153030，监控 4153032；本机源 36716、6140，VLC 7472。

本轮先触发 TS accepted-work admission check exceeds original deadline stage=unmaterialized_PES generation=1 stream=video canonical_sequence=2 random_access=0 encoded_bytes=283746 framed_bytes=283746 carries_dts=0 release_ns=13931294432 deadline_ns=13971051085 minimum_ts_bytes=290084 minimum_media_datagrams=221 minimum_media_service_ns=47827840 transport_window_ns=39756653。CLI 自行退出 1，VLC 0 B；无 MPP 分配失败，不能据此判定修正后的 ENOMEM 真实传播通过。第 14 秒 CPU 16.5%（单核口径），RSS 73032 KiB，最后音频 filtered_phase_ns=11338，cursor 1 四次候选归还合计 52500 ns。原规格 FAIL。

失败后已按 PID 停源，目标源退出 255，已核对并清理两端临时产物。

### 启动窗口冻结依据核对

MediaAvProtocolOutputRuntimeAuthority 在两路首个编码头可用时创建 QueuedTsStartupPrefix；该次只枚举队列快照当时已有的 AU。MediaTsEncodedStartupPlan 按该前缀的实际 TS 字节和规划需求速率计算积压峰值，与 preparedTransportLead、启动 preroll 取最大，再受 encodedReservationLead 限制。这解释了第二个 AU 在快照后抵达时为何未被计入。继续提高计算精度或只等待固定两个 AU 均无法约束后续未观测的突发。

目标机 MPP 的 h264e_sps.c 在 VUI 写出 NAL/VCL HRD 存在标志；检查该编码目录未找到 CPB 尺寸与码率值的序列化实现。当前没有可直接采用的输出 HRD/CPB 契约。super_frame_retry_bits 是重编码触发阈值，RK718 非关键帧已实际输出 283746 B，超过 800000 bit 对应的 100000 B。单凭重试阈值不能为每帧作上界承诺。另一方面，MediaRealtimeDeploymentPlanner 已把 maximumAtomicWireBytes 按出口容量折为预留，RK708 同规格记录为 2112.808320 ms；该数源于容纳最大单次分配，并未证明是稳定直播所需或业务可接受的延迟。不能据此把每包自动发送窗口设成 2.11 秒。

### 已提交时间轴上的准入边界

MediaTsMuxSession 在 beginPes 和首个 TS 包预留之前即可取得实际视频封装长度和最短发送时间。此时上游 scheduler 已经确定该 AU 的 emitOnMaster 与 dispatchOnMaster。MediaTsOutputClockGenerator::preparePacket 校验两者之差等于激活时的 transportDecodeLead，随后才准备本次 PTS/DTS 事务。仅在 FileMuxNode 内延后 dispatch 会破坏该契约；仅放宽比较会使守时承诺与线上时间戳不一致。当前能够整体重锚的现成入口是 MediaAvProtocolOutputRuntimeAuthority::prepareEncodedOutput 的首次激活，已发出的同代 PCR 与包截止时间不能通过这个入口追回。

可复用的准入思路是根据到达流量的突发约束和已承诺的服务分别求界，并在接纳前验证；RFC 2212 的保证以流量符合其声明为前提。本项目出口实际为应用层 UDP pacing，不能把链路容量当作网络已预留服务。若要按每个已编码 AU 的真实长度调整窗口，决策点至少要前移至 scheduler 发出时间戳之前，并验证同代 A/V、PCR、前序已承诺服务以及上游是否已备好该 AU。单次时间戳平移不能改善持续的输入超载。[RFC 2212](https://www.rfc-editor.org/rfc/rfc2212)
