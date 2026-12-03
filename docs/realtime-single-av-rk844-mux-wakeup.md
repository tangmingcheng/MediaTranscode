# RK844 单源 RTP H.264/AAC 至 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps TS/RTP

2026-12-03，RK843 的首 AU 等待修复已双审并提交 bad30068。目标机基线适配器按归一化 Git blob 核对为 0c82dee2，原 CLI SHA-256 为 cd7d216e1ecda41c29f83c61eb93a8301f0b9dc1fc9ba559f917836dd5775ff5。备份 `out/source-backups/rk844-before-13566891.tar.gz` 同时包含原适配器和原 CLI，SHA-256 为 4d954ef44c480ae294846300baff97cc24432122a3b049c33c3ee5bd9f697af9。只更新 ProjectMpegTsMuxSessionAdapter.cpp，核对目标 blob 634e3e8c 与提交一致。复用 RK843 环境，八核增量 4/4 退出 0，新 CLI SHA-256 为 012fdc28d6894c46c35ca37aecdf806ded248f458c5911656a64a204d8cfda38。

**两代均可严格解码，维护前缀超期未复现。** 首代活动画面出现一段额外低运动，VLC 录像的最后一个音频 PES 截短，完整画面和接收录像验收仍有缺项。此次次代网卡间隔 118.9407 ms，RK843 为 4.3674355 秒。该次实测未覆盖 RK843 的相同长度重获间隔，长间隔下的复现率仍未知。

现场补核：帧率转换节点 21（VideoFrameRateNode）在首代结束时的日志片段含 published_count=3600。该数字只计发布次数；现存记录没有第 23–30 帧逐帧选用的源身份，无法据此判定重复选帧。

## 发送、封口与接收

- RK CLI/监控 2037969/2037970；Windows dumpcap/VLC 7704/34544；FFmpeg 38712/1680，两次均自然退出 0。每代输入分别为视频 106671、音频 5229 个 RTP。dumpcap 捕获 457819，丢弃 0。线端 233859 RTP、288199864 B，序号中断 0，60 个 SR 发送计数吻合。
- 各代输出 117171/116688 个 RTP，跨代序号 56622→56623。内层视频 PTS 前进 126.122 ms，音频 PTS 前进 112.278 ms，PCR 前进 89.777 ms。逐代视频最大 PTS 步长 33.334 ms，音频 23.223 ms。按 30 秒窗口，交织中音频相对视频 PTS 的差值中位数分别为 55.00/54.93/54.96/54.89 ms，54.92/54.94/54.97/54.97 ms。各代首/末音减视 PTS 为 +3.011/+13.844 ms，0/+35.600 ms。
- 两代首包均为 key_flag=1，token=1/3601，输入与编码包 PTS 对应 1072152/1079346。两代均排空 received_eof=1、reset=reopen，发送器两次 deadline_misses=0。workerErrors=0、droppedBuffers=0；整机进程 CPU 平均 12.031577%，峰值 23.684211%，初始/最终/峰值工作集 28844032/40759296/41263104 B。末次停源后 CLI 自然退出 1，原因 ProgressTimeout；会话没有 caller_stop 或 source completed。
- 两代线端视频严格解码分别 3600/3570 帧，AAC 5168/5126 包严格解码退出均为 0，包未标损坏。VLC 录像视频严格解码退出 0，共 7163 帧（3600/3563），尾部比网卡少 7 帧，rawvideo 输出提示 DTS 非单调。录像 AAC 第 10283 个、最后一个 PES 严格解码报 -1094995529，起始字节 287085964，PID 200，DTS 21524921（239.165789 秒），PES 声明长度 592 B，实有 546 B，缺 46 B。截至该 PES 前再次严格 AAC 解码退出 0。
- VLC 产生 54 张原生快照，四次报告画面迟显 45/17/23/21 ms。代际有运动恢复。末次停流后静止快照与活动期逐帧比较分别统计。

## 首代画面异常

按 RK833 的 64×36 灰度、连续至少六个帧间隔平均差 ≤0.25/255 对照原片。网卡和 VLC 录像首代各 30 个低运动区段，其中第 23–30 帧（从零计，七个间隔 233 ms）与原片不符。原片对应区间平均差 0.826/255，输出每个间隔均 ≤0.073/255。网卡和录像次代各 26 个低运动区段均可由原片解释（对齐偏移 +30 帧）。

从输入网卡还原首代前 45 个 H.264 AU，RTP 序号无间断，44 个 RTP 时间戳间隔均为 3000。解码前 44 张图缩至 320×180，全部与原片逐像素一致。用相同尺寸将每张输出与前 44 张原片取平均绝对差，核对画面匹配。

| 输出序号 | 最相似原片序号（逐帧依次） |
|---|---|
| 19–22 | 12、12、12、12 |
| 23–30 | 30、30、30、30、30、30、30、30 |
| 31–33 | 31、32、33 |

该区间帧 23 相对 22 已跳变 7.422/255。帧 24–30 相邻输出差依次为 0.079、0.008、0.061、0.009、0.075、0.010、0.010/255，均有像素变化。原片从 26 到 30 的四个间隔差为 1.826、2.689、4.791、5.888/255。输出提前近似第 30 帧；这一观测区分了画面低运动与精确像素重复。日志中 droppedBuffers=0、evidence_duplicate=0，没有逐帧硬件输入到编码包的像素身份记录，尚不能据此在缩放、帧调度、硬编量化等环节间归因。

## 实际命令

目标机使用 RK843 记录的依赖目录，进入同一项目，执行 `source /opt/mt-tools/mtenv.sh && mtenv on && ffenv on` 后运行：

```bash
cd out/acceptance/rk844; mkfifo control; exec 9<>control; /home/tang/MediaTranscode-composition-09093919/out/build/rk-release/media_transcode_realtime_video_cli --media-id single-rk844 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42906 --sdp output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 <control >cli.log 2>cli-error.log & cli=$!; echo CLI_PID=$cli; (while test -d /proc/$cli; do ps -p $cli -o pid=,pcpu=,rss=; sleep 2; done) >resources.log & mon=$!; echo MON_PID=$mon; wait $cli; echo CLI_EXIT=$?; tail -c 1000 cli-error.log
```

```powershell
$p=Start-Process 'D:/Wireshark/dumpcap.exe' -ArgumentList '-i "\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}" -s 0 -f "udp and (dst portrange 42906-42907 or dst portrange 61020-61023)" -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk844.pcapng -a duration:300 -q' -WindowStyle Hidden -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk844-capture.log' -PassThru; "CAP=$($p.Id)";$cap=$p
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk844-vlc.log --extraintf=rc --rc-host=127.0.0.1:42908 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk844-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=150 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-rk844-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk844-received.ts}}" --sout-keep rtp://@:42906' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
foreach ($generation in 1,2) {$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput ('D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk844-source{0}.out' -f $generation) -RedirectStandardError ('D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk844-source{0}.log' -f $generation) -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; if ($p.ExitCode -ne 0) {break}}
```

离线分别检查 wire1.ts、wire2.ts、received.ts，最后用 VLC 录像末 PES 前缀重复音频命令。灰度比对使用首代输入 RTP、相同原片与线端 TS。

```text
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -v error -xerror -err_detect explode -threads 6 -i FILE -map 0:v:0 -filter_threads 2 -vf scale=64:36:flags=area,format=gray -fps_mode passthrough -f rawvideo -
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -v error -xerror -err_detect explode -threads 6 -i FILE -map 0:a:0 -f null -
D:/mabs/local64/bin-video/ffprobe.exe -v quiet -show_streams -show_packets -show_entries stream=index,codec_type:packet=stream_index,pts_time,dts_time -of json FILE
D:/mabs/local64/bin-video/ffmpeg.exe -v error -threads 4 -i FILE -map 0:v:0 -frames:v 44 -filter_threads 2 -vf scale=320:180:flags=area,format=gray -fps_mode passthrough -f rawvideo -
```

清理本轮 66 个本机实流和离线分析文件，复查残留 0 个。清理目标机验收目录五个文件与本轮构建日志，保留原片和回退包。
