# RKMPP 实时数据报资源规划复核

2026-12-18，PR #64。摄像机 H.264 1920×1080 25fps，纯视频 RTP，PT 96，90 kHz，SSRC 3，输入 192.168.130.168:61884。输出 MPEG-TS/RTP，15fps，CBR 2000 kbps，GOP 30，出口容量 50 Mbps，最大驻留 100ms。故障调用方没有提供全部编码参数，使用这组参数复现了原错误的全部字段。

## 预算差异

启动阶段先用准备期估算做准入，TS 维护包按访问单元频率估算。协议确定后，实际流量使用 PSI 和 PCR 周期、RTP 与 RTCP 分包计算。原实现用初算总额校验最终协议的分项，两个阶段的包数和字节数可以不同。新版 Linux 套接字还按原子提交量预留，因此基线已能启动，仍有账目差异。

| 版本 | 总预算 B | 用户态 B | 套接字 B | 预算减需求 B |
|---|---:|---:|---:|---:|
| 8b49513c 发布版，启动拒绝 | 766696 | 513232 | 258048 | -4584 |
| ed34bf74 合并基线 | 5798632 | 513232 | 5285376 | +24 |
| 90795316 修复版 | 5798608 | 513232 | 5285376 | 0 |

在 eth0 目的 192.168.130.229、载荷 1328 B 时，Linux MSG_MORE 和 SIOCOUTQ 实测每包 2304 B，两个端点每多一包合计 4608 B。旧版差额与 4608 减 24 一致。旧版额外两轮 GDB（2317567/2317574、2318580/2318587）在 MediaRealtimeNetworkResourceLedgerPlanner::plan 和 validate 的入口交替读取 $x2 指向的流量及 $x0 指向的账目，原校验拒绝，CLI 退出 1。峰值包率 246 → 254 包/秒，在 100ms 内向上取整得 25 → 26 包，加 30 包突发即每端点 55 → 56 包。套接字 253440 → 258048 B，批次 37184 → 37160 B，用户态 513256 → 513232 B。这给出了旧版两次计算的实测分项。修复在协议确定后使用最终流量重新生成观测容量和内存预算，TS 存储定型时复用该入口。激活独立核算，硬上限和失败校验保持不变。参考 [RFC 2212](https://www.rfc-editor.org/rfc/rfc2212) 的流量描述和 [socket(7)](https://man7.org/linux/man-pages/man7/socket.7.html) 的缓冲计费。

## 构建与对照

.229 的 GCC 12.4 Release Ninja，FFmpeg 前缀 /home/tang/ffmpeg-rkmpp-bfe755c0。初次增量构建在 /home/tang/MediaTranscode/out/build/rk-release，用于同机对照。随后还原工程四个文件和日常 CLI，SHA-256 与基线同为 a26f0a6c2db4f480ac3e7d9504ba87645aca3421422f092396740bc4737f5ca9。修复版从 git archive 907953162179fdf8df6f410d588167f26e892e49 单独提取到 /home/tang/mt-release-90795316/tree，独立构建目录 /home/tang/mt-release-90795316/build，避免占用日常工程。交叉验证使用隔离前已复制到 .168 的修复版 CLI，修改 RUNPATH 前 SHA-256 为 0759abd09b1d01d486430469c8497372ba4f934292c6247089602c950051f3f4。

在 .168 的 /home/tang/packages/mt-版本号-cli 下运行。使用已验证 portable 的运行库，副本 RUNPATH 为 $ORIGIN/../lib。基线有线 PID 2105028、回环 2107628 分别提交 2323、863 个数据报，过期为零。供源约 10 秒，停源等 10 秒仍在运行后 SIGTERM 清理。GDB 诊断在首次激活读取三项后结束，基线 GDB/CLI 2130508/2130540，修复版 2131076/2131083。偏移按该 AArch64 二进制反汇编核实，仅用于本次诊断。

~~~bash
gdb -nx -q -batch -ex 'set confirm off' -ex 'tbreak *_ZN5media6ffmpeg5graph24MediaDatagramShapingPlan6decodeENS1_32MediaDatagramShapingPlanEncodingE' -ex run -ex 'info inferiors' -ex 'x/3gu $x0+280' -ex kill --args ./bin/media_transcode_realtime_video_cli --media-id diag168 --input-type rtp --video-rtp-url rtp://192.168.130.168:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-codec h264 --width 1280 --height 720 --fps 15 --rc cbr --bitrate 2000 --gop 30 --no-audio --output-layout mpegts --output-transport rtp --rtp-host 192.168.130.229 --rtp-port 42982 --egress-capacity-bps 50000000 --sdp diag168.sdp --maximum-wire-residence-ms 100
~~~

独立构建首次因未探测到 ALSA 导致二进制不同。复制并比对原有 ALSA 头文件至独立目录的 alsa-dev/include 后重建，使用 /usr/lib/aarch64-linux-gnu/libasound.so.2。CLI SHA-256 与上列修复版一致，构建清单无日常工程路径。CLI --help 退出 0，仍有 MPP client 12 driver is not ready 提示。构建目录的 libmedia_transcode_beta.a 是合并 SDK 前的接口静态库。

## 交叉验证方法

.168 上由 ZLM startSendRtp/stopSendRtp 控制同一摄像机 34020000001320000101_34020000001320000104。每组单独供源 120 秒，停源等待 5 秒，仍运行时才向本轮 PID 发送 SIGINT。退出 0 仍按调用方停止记录。纯视频无音频漂移项。只对实际发送的媒体包离线解码。未安装 VLC，不作视觉验收结论。首轮分析进程 2136786，CLI 2136789，tcpdump 2136788，捕获 26661 包，解析脚本以转义文本比较 EtherType 导致识别为零，修复后重跑。正式复测调度进程 2153774。

~~~bash
./bin/media_transcode_realtime_video_cli --media-id diag168 --input-type rtp --video-rtp-url rtp://192.168.130.168:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-codec $codec --width $w --height $h --fps 15 --rc cbr --bitrate 2000 --gop 30 --no-audio --output-layout mpegts --output-transport rtp --rtp-host $host --rtp-port 42982 --egress-capacity-bps 50000000 --sdp diag168.sdp --maximum-wire-residence-ms 100
tcpdump -ni "$iface" -s 0 -B 8192 -w "$name.pcap" udp dst port 42982 and dst host "$host"
/usr/local/bin/ffprobe -v error -threads 2 -select_streams v:0 -count_frames -show_entries stream=codec_name,width,height,nb_read_frames,avg_frame_rate -of csv=p=0 "$name.ts"
~~~

eth0 目的 192.168.130.229，lo 目的 127.0.0.1。name 为 r64- 加接口、编码和高度。检查 RTP 序号、PT 33、188 字节边界与同步字节，提取 TS 后解码。统计限于发送端捕获，不能证明远端收包或播放器流畅。

## 结果

每组启停源接口返回 0。所有组停源后由调用方 SIGINT 清理，CLI 退出 0。每组发送过期、would_block、RTP 序号缺口、格式异常、抓包内核丢包及离线解码报错均为 0。CPU 为 ps 采样的进程累计 CPU 百分比最高值，RSS 为采样峰值 KiB。最大间隔指 RTP 包间隔，包含停源后的 TS 维护流量，不能等同于帧间隔。

| 出口 | 编码 | 高度 | CLI / 抓包 PID | 媒体 RTP 包 | 解码帧 | 最大间隔 ms | CPU % | RSS KiB |
|---|---|---:|---|---:|---:|---:|---:|---:|
| eth0 | H264 | 720 | 2153898 / 2153790 | 26638 | 1788 | 67.0 | 12.3 | 30024 |
| lo | H264 | 720 | 2167203 / 2167105 | 7030 | 1789 | 67.5 | 11.5 | 29908 |
| eth0 | HEVC | 720 | 2181073 / 2180964 | 26822 | 1785 | 67.1 | 12.6 | 29524 |
| lo | HEVC | 720 | 2194592 / 2194591 | 7003 | 1782 | 68.0 | 10.7 | 29748 |
| eth0 | H264 | 360 | 2208343 / 2208342 | 27565 | 1788 | 67.2 | 12.0 | 28884 |
| lo | H264 | 360 | 2221600 / 2221599 | 6726 | 1785 | 67.1 | 10.7 | 29028 |
| eth0 | HEVC | 360 | 2234856 / 2234855 | 27516 | 1793 | 67.0 | 12.6 | 28792 |
| lo | HEVC | 360 | 2248557 / 2248555 | 6729 | 1785 | 67.1 | 10.7 | 29160 |
| eth0 | H264 | 1080 | 2261731 / 2261730 | 26549 | 1786 | 68.1 | 11.9 | 29904 |
| lo | H264 | 1080 | 2275537 / 2275426 | 7072 | 1790 | 67.0 | 10.8 | 30256 |
| eth0 | HEVC | 1080 | 2289512 / 2289394 | 26752 | 1788 | 67.8 | 13.0 | 29980 |
| lo | HEVC | 1080 | 2302855 / 2302854 | 6984 | 1723 | 67.2 | 10.7 | 29944 |

1080p HEVC 回环首轮 1723 帧偏低，未记录首帧时间，原因未定。同命令复测（调度 2322433、CLI 2322438、抓包 2322435，文件名前缀 recheck64-），120 秒供源，启停均返回 0，SIGINT 后退出 0。7137 个媒体包，序号缺口、格式异常和离线解码错误均为 0。解码 1787 帧，测得 PID 257 首个视频 PES 起点在发流请求后 1.082 秒，最大 PES 起点间隔 73ms。该次结果不能反推首次少帧原因。

本轮仅覆盖 RKMPP 实时 CLI 的发送端与离线解码。Windows 复用规划逻辑，尚未在修复版上验证。没有重打包发布 SDK。
