# RK694 四源 4K 自动发送窗口复验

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
cd /home/tang/MediaTranscode-composition-09093919/acceptance/rk694
cat /proc/net/snmp >udp-before.txt
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200' >source0.out 2>source0.log &
s0=$!
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200' >source1.out 2>source1.log &
s1=$!
/home/tang/MediaTranscode-composition-09093919/out/build/rk-release/media_transcode_realtime_video_cli --media-id composition-rk694 --inputs '--input-type rtp --input-latency-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61030 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 150 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61040 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 200 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp '"'"'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210'"'"'' --inputs '--input-type rtp --input-latency-ms 250 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61050 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --preparation-storage-limit-bytes 2147483648 --grid fixed --audio-source 2 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42024 --sdp /home/tang/MediaTranscode-composition-09093919/acceptance/rk694/output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 >cli.log 2>cli-error.log &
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
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -vf "drawtext=fontfile=''C\:/Windows/Fonts/consola.ttf'':text=''frame=%{frame_num} pts=%{pts}'':fontsize=48:fontcolor=white:box=1:boxcolor=black:x=16:y=16" -c:v h264_nvenc -rc cbr -b:v 8200k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk694-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk694-source2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk694-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk694-source3.log' -PassThru; Write-Output "SOURCE3_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE3_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk694-vlc.log --extraintf=rc --rc-host=127.0.0.1:42120 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk694-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk694-received.ts}}" --sout-keep --video-filter=scene --scene-format=png --scene-ratio=300 --scene-prefix=composition-rk694-frame- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:42024' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
```

## 运行结果

提交 3147d1ea，RKMPP 增量构建通过。runner 3348525，两源 3348527、3348528，CLI 3348529，监控 3348531。本机两源 9612、12152，VLC 29380。CLI 自行退出 1，VLC 接收文件 0 B。第 5 秒 ps 累计 CPU 16.0%（单核口径），RSS 43052 KiB。未取得画面、音频或漂移证据。

原始错误 TS accepted-work admission check exceeds original deadline，stage=unmaterialized_PES，generation=1，stream=video，canonical_sequence=2，random_access=0。编码包 283746 B，至少 290084 TS B、221 个数据报，minimum_media_service_ns=47827840；release_ns=5973465994，deadline_ns=6013222647，transport_window_ns=39756653。即使出口按峰值服务，仍差 8.071187 ms。首批样本不能证明后续 VBR 包可按期发送。
远端源退出 255，runner 已结束，核实远端本轮目录与本机临时产物清理完成。

## 发送窗口来源核查

MediaAvProtocolOutputRuntimeAuthority::prepareEncodedOutput 在首对 A/V 头到达时调用 selectTransportLead，写入该代的 activation。MediaTsMuxSession 针对每个 PES 都使用同一 mux plan 的 transportDecodeLead。RK694 的 39.756653 ms 因而是该代已经选定的窗口；错误记录没有分解出启动计算中哪个候选项取胜。47.827840 ms 是 mux 在封装前由实际第二帧算出的最少媒体发送时间，失败条件不依赖线程调度。

MediaEncoderEmissionPreflightAdapter 将 VBV 字节数加一帧峰值流量用于 RC 突发估算，也将其换算为 super_frame_retry_bits。RK694 的 I/P 重试阈值读回均为 800000 bit，即 100000 B；第二帧实际 283746 B，不能以重试阈值保证逐帧大小。MediaEncoderPacketCapacityPreflight 在 RKMPP 用对齐表面容量、在 NVENC 用 SDK 建议的输出存储容量规划内存，这些数据也不能证明编码器会产生同等大小的流量突发。

后续规划需区分编码突发约束、内存容量与部署可接受延迟，并在承诺时间线前核对跨多个 AU 的累计服务需求。单纯替换为 RC 阈值、使用表面字节数推导日常延迟或按本次第二帧放大窗口，都不能验证持续吞吐与期限。

目标机核实 MPP 源码提交 560734e83，与 RK694 运行日志版本相符。mpp/codec/rc/rc_model_v2.c 第 1315 行先检查 reenc_cnt >= max_reencode_times 并返回 MPP_OK，随后才调用 check_super_frame。第 1788 行附近仅在 QP 尚可提高且重算比例非零时继续重编码。这条重试路径没有在耗尽后强制包大小合规。此结论只覆盖该后端版本和路径。

## 目标机 H.264 HRD 能力探测

目标机在已启用 ffenv 的环境运行以下独立命令。输出直接丢弃，头部解析写入终端。

```bash
ffmpeg -nostdin -hide_banner -loglevel info -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -vf scale=3840:2160,format=nv12 -frames:v 2 -c:v h264_rkmpp -b:v 8M -maxrate 12M -r 30 -g 60 -bsf:v trace_headers -f null -
```

两帧编码成功，ffmpeg 退出 0。SPS 位 163、164 分别报告 nal_hrd_parameters_present_flag=0 和 vcl_hrd_parameters_present_flag=0。目标 MPP 提交 560734e83 的 mpp/codec/enc/h264/h264e_sps.c 在写入两标志后直接写 pic_struct_present，没有输出 HRD 参数体的分支。这次真实码流无法提供显式 HRD 的速率、CPB 大小和移除时序。探测仅覆盖该目标编码器及命令配置，不等同于四源 CLI 的完整码流验证。

共享 planner 若要承诺持续发送期限，需要有受约束的累计输入量和可提供的发送服务。可在编码输出与协议提交之间核算有界队列和实际累计输入；若采用整形，还需把整形等待计入总延迟，并定义超出队列或时间预算时的行为。只限制发送端出口速率无法反推出编码输入的突发界。参见 [ITU-T H.264 附录 C](https://www.itu.int/dms_pubrec/itu-t/rec/h/T-REC-H.264-201610-S%21%21TOC-HTM-E.htm) 和 [RFC 2212](https://www.rfc-editor.org/rfc/rfc2212)。

## 隐式 HRD 与提前发送的边界

同一条 4K 能力探测命令再次成功，trace_headers 读出 profile_idc=100、level_idc=51、宽 240 个宏块、高 135 个宏块、frame_mbs_only_flag=1。两个 HRD 存在标志为零，只排除了显式参数。H.264 E.2.2 仍定义缺省推导规则，附录 A 表 A-1 的 Level 5.1 MaxBR 为 240000；即使只按 1000 bit/s 单位计也超过 50 Mbit/s 的整个出口。等级允许的流量范围无法证明本机这路 8–12 Mbit/s VBR 的突发能及时排空。该判断没有把等级上限当作实测流量。[ITU-T H.264 (08/2024)](https://www.itu.int/rec/dologin_pub.asp?id=T-REC-H.264-202408-I%21%21PDF-E&lang=e&type=items)

共享代码的两个时间约束需要同时考虑。MediaAvOutputSchedulerNode 按输出 activation 决定每个 AU 的 emit，MediaTsOutputClockGenerator 和 MediaTsDatagramEmissionSchedule 同时校验 dispatch − emit。RK694 的超限在 PES 服务时间下界检查即成立，因此单独提前准备 mux 无法解除这处失败。

后续实施需在网络 activation 前建立有预算的已编码 A/V 预缓冲，分别记录已取得样本覆盖的媒体时间、实际持有字节和出口未完成工作。以实际累计工作规划固定的播放起点，并验证未发布数据的服务区间；已发布期限和 PTS/DTS 保持固定。扩展可发送区间时还需核对 PCR 生成时刻、PSI 插入、跨流顺序和接收缓冲约束。预缓冲容量只说明可以持有多少数据，后续 AU 到达或服务能力不足仍需显式报告。
