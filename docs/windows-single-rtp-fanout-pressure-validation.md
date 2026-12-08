# Windows 恒定 SSRC 的输出队列背压复验

## bd04353a 未通过

Windows Release CLI 的 SHA-256 为 `caca87b1aa98a48f79063e7b58087619cc7aae0f3bc89e38995415ddcb3e8b71`。单个 SSRC 230001，120 秒 H.264 1280×720 30 fps 约 8.01 Mbps，生产链 cuda-nvenc / scale_cuda / hevc_nvenc，输出 HEVC 1920×1080 30 fps CBR 6000 kbps、GOP 60、仅视频、MPEG-TS/RTP。CLI 36656，源 48828，普通 Qt VLC 31780，dumpcap 34436。

```powershell
D:/VideoLAN/VLC/vlc.exe --no-one-instance --intf qt --no-qt-minimal-view --embedded-video --no-fullscreen --network-caching=1000 --avcodec-threads=1 --extraintf=rc --rc-host=127.0.0.1:45873 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=winedge-r1- --snapshot-format=png rtp://@:42972
D:/Wireshark/dumpcap.exe -i "\Device\NPF_Loopback" -f "udp and (dst port 45172 or dst port 42972)" -a duration:165 -w D:/Code/MyCode/MediaTranscode/out/acceptance/winedge-r1.pcapng -q
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id winedge-r1 --input-type rtp --video-rtp-url rtp://127.0.0.1:45172 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 42972 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/winedge-r1.sdp --video-codec hevc --rc cbr --width 1920 --height 1080 --fps 30 --bitrate 6000 --gop 60 --no-audio
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -ssrc 230001 -rtpflags send_bye "rtp://127.0.0.1:45172?pkt_size=1200"
& 'C:/Program Files (x86)/Windows Kits/10/Debuggers/x64/cdb.exe' -p 36656 -y 'D:/Code/MyCode/MediaTranscode/out/build/x64-release' -logo 'D:/Code/MyCode/MediaTranscode/out/acceptance/winedge-r1-delay.log' -c 'bp /1 media_transcode_realtime_video_cli!media::ffmpeg::graph::MediaVideoOutputSchedulerNode::onProcess ".echo EDGE_CONSUMER_FREEZE;.time;~.;kb 4;~.f;bp /1 media_transcode_realtime_video_cli!media::ffmpeg::graph::MediaGraphRuntimeReport::summary 0n8 \".echo EDGE_CONSUMER_THAW;.time;~.;~*u;qd\";g";bl;g'
```

VLC 通过 RC 的 snapshot 每五秒采样，并核对 RTX 4060 D3D11VA 解码。14:28:10.330–12.302，CDB 仅冻结输出调度消费线程 0xdebc；控制器线程 0xb2ac 在八次 runtime report 调用后的断点解冻。输入 SSRC 和源保持运行。

| 时间 | 证据 |
|---|---|
| 14:27:33.027 | CLI 对外 output_id=1 running。 |
| 14:28:11.255 | `fanout.pressure output_id=2 edge=16 capacity=33 queued=33 media=unaccepted`。此处 2 来自内部运行分支的 id。最近编码推入/弹出为 4550/4519。 |
| 14:28:12.311 | 解冻后 9 ms，node=13 FileMux 首次失败。AU 1122 已完成；1123 published=0、completed=0。报 `MPEG-TS access unit has no transport service window stream=video emit_ns=37739616891 dispatch_ns=38787615611 available_ns=39813228900 last_committed_kind=maintenance service_start_ns=39813228900 actual_now_ns=39834157500 remaining_ns=-1025613289 payload_bytes=22184 wire_bytes=22388`。 |
| 14:28:12.566 / 12.844 | CLI 输出 1 failed，随后 retired。未观测到 fanout.recovered。 |
| 14:29:31.740 / 14:29:52.423 | 源自然退出 0。原 CLI 响应 Ctrl+C，记录 end_reason=caller_stop，退出 0。 |

回环共捕获 127617 包，dumpcap 丢包 0。输入 106671 个 RTP（14:27:32.243–14:29:31.714），SSRC 230001，零序号缺口；输出 SSRC 0x642FA7B6 的 20946 个 RTP（14:27:32.797–14:28:12.291），缺 20 个序号。解冻前视频 PID 257 的 HEVC 片段 24438717 字节，19 个 IDR 类型 19 NAL，最后视频负载时间 14:28:10.352；解冻后没有输出 RTP、视频负载或 IDR。压力前四张 VLC 原生截图不同，14:28:12.310 至 14:28:42.319 的七张连续截图 SHA-256 均为 `c074996465841154b306caa230c4f8805ff73180fdc58426df75aafdeb2839e9`。

发送器确认提交 20955 个 RTP/RTCP 数据报，超期未交 20、已交超期 1、WouldBlock 0、pressure/partial/ambiguous 均为 0。最先出现的终止错误是调度消费恢复时，积压 AU 的原始 dispatch 已早于 maintenance 的发送位置。最终编码推入/弹出 4656/4624，整机平均/峰值进程 CPU 0.476%/3.005%，工作集初始 74579968 B、峰值 202772480 B、退出前 167526400 B，载荷预留/释放均 22052。仅视频，A/V 漂移不适用。

## 72f26082 满队列后恢复，主动停止失败

Windows Release SHA-256 为 BD481E0E6E7BAE452B4260C94392BFEA2413AEE790210AADA67A4C87E4EA83EB。CLI 30244、FFmpeg 25560、Qt VLC 53376、dumpcap 54204。沿用 120 秒 H.264 RTP 720p30 约 8.01 Mbps 输入和 CUDA/NVENC HEVC MPEG-TS/RTP 1080p30 CBR 6000 kbps、GOP 60 输出。

```powershell
D:/VideoLAN/VLC/vlc.exe --no-one-instance --intf qt --no-qt-minimal-view --embedded-video --no-fullscreen --network-caching=1000 --avcodec-threads=1 --extraintf=rc --rc-host=127.0.0.1:45873 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=winedge-r2- --snapshot-format=png rtp://@:42972
D:/Wireshark/dumpcap.exe -i "\Device\NPF_Loopback" -f "udp and (dst port 45172 or dst port 42972)" -a duration:165 -w D:/Code/MyCode/MediaTranscode/out/acceptance/winedge-r2.pcapng -q
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id winedge-r2 --input-type rtp --video-rtp-url rtp://127.0.0.1:45172 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 42972 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/winedge-r2.sdp --video-codec hevc --rc cbr --width 1920 --height 1080 --fps 30 --bitrate 6000 --gop 60 --no-audio
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -ssrc 230001 -rtpflags send_bye "rtp://127.0.0.1:45172?pkt_size=1200"
& 'C:/Program Files (x86)/Windows Kits/10/Debuggers/x64/cdb.exe' -p 30244 -y 'D:/Code/MyCode/MediaTranscode/out/build/x64-release' -logo 'D:/Code/MyCode/MediaTranscode/out/acceptance/winedge-r2-delay.log' -c 'bp /1 media_transcode_realtime_video_cli!media::ffmpeg::graph::MediaVideoOutputSchedulerNode::onProcess ".echo EDGE_CONSUMER_FREEZE;.time;~.;kb 4;~.f;bp /1 media_transcode_realtime_video_cli!media::ffmpeg::graph::MediaGraphRuntimeReport::summary 0n8 \".echo EDGE_CONSUMER_THAW;.time;~.;~*u;qd\";g";bl;g'
```

14:36:24.918 至 14:36:26.947 仅冻结输出调度消费线程。14:36:25.813 报 fanout.pressure，内部 output_id=2、edge=16、capacity=33、queued=33、media=unaccepted。14:36:27.852 同订阅报 fanout.recovered，queued=1。外部 output_id=1 在 14:35:44.109、14:36:33.548、14:37:11.478 均为 running。压力和恢复附近的编码推入/弹出由 4954/4929 增至 5095/5095，随后达 10335/10335。

回环捕获 171552 包，dumpcap 丢包 0。输入 RTP 106671 包，唯一 SSRC 230001，零序号缺口。输出 RTP 64881 包，唯一 SSRC 0x5d12058b，缺 21 个序号。恢复后 14:36:27.894 出现 HEVC IDR，至 14:37:42.904 的视频 PID 257 负载为 48706793 字节，含 38 个类型 19 IDR。Qt VLC 在 14:36:06.676 至 14:37:41.839 的 20 张原生截图哈希各不相同，恢复后画面持续变化。VLC 日志亦有参考帧和 PSI 连续性错误。

源于 14:37:42.875 自然退出 0。约 11 秒后发送 Ctrl+C。14:37:53.881 输入接收取消，14:37:53.882 发送器结束，已提交 64915 个 RTP/RTCP 数据报，超期未交 21，已交超期、WouldBlock、pressure、partial、ambiguous 均为 0。14:37:54.412 首个 worker.failed 为 node=8 VideoFilterNode 在 edge=13 等待载荷信用时收到 Cancelled: graph payload credit waiters were cancelled。14:37:54.951 图进入 Stopped，CLI 退出 1，未记录 end_reason=caller_stop。主动停止门禁失败。

最终编码推入/弹出 14104/14104，载荷预留/释放 44493/44493，整机口径进程平均/峰值 CPU 0.723%/2.730%，工作集初始 73981952 B、结束 204148736 B、峰值 204152832 B。仅视频，A/V 漂移不适用。

## ebe7b7c8 固定 SSRC 满队列恢复及主动停止通过

Windows Release SHA-256 为 20A132E7386BFA0C8172DFCA4DFC3C59660CA3D8E035CF3825B3646EDBF42995。首次复验 r3（将下列命令的 r4 换为 r3、调试 PID 换为 54040）出现 33/33 后同输出恢复，恢复首 AU 为 IDR，随后 2667 AU、45 IDR。停止时 Ctrl+C 同时中断 Tee 管道，CLI 最终报告缺失，该轮停止结果未验证。

独立复验 r4 使用同一生产链 H.264 RTP 720p30 约 8.01 Mbps → CUDA/NVENC HEVC MPEG-TS/RTP 1080p30 CBR 6000 kbps、GOP 60。CLI 52688，FFmpeg 31868，普通 Qt VLC 6976。CLI 以 CREATE_NEW_PROCESS_GROUP 启动，stdout/stderr 直接记录；从 FFmpeg 进程句柄确认退出后等待 4 秒，向 CLI 组发送 CTRL_BREAK_EVENT 并等待真实退出码。

```powershell
D:/VideoLAN/VLC/vlc.exe --no-one-instance --intf qt --no-qt-minimal-view --embedded-video --no-fullscreen --network-caching=1000 --avcodec-threads=1 --extraintf=rc --rc-host=127.0.0.1:45873 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=winedge-r4- --snapshot-format=png rtp://@:42972 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/winedge-r4-vlc.log
D:/Wireshark/dumpcap.exe -i "\Device\NPF_Loopback" -f "udp and (dst port 45172 or dst port 42972)" -a duration:165 -w D:/Code/MyCode/MediaTranscode/out/acceptance/winedge-r4.pcapng -q
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id winedge-r4 --input-type rtp --video-rtp-url rtp://127.0.0.1:45172 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 42972 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/winedge-r4.sdp --video-codec hevc --rc cbr --width 1920 --height 1080 --fps 30 --bitrate 6000 --gop 60 --no-audio
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -ssrc 230001 -rtpflags send_bye "rtp://127.0.0.1:45172?pkt_size=1200"
& 'C:/Program Files (x86)/Windows Kits/10/Debuggers/x64/cdb.exe' -p 52688 -y 'D:/Code/MyCode/MediaTranscode/out/build/x64-release' -logo 'D:/Code/MyCode/MediaTranscode/out/acceptance/winedge-r4-delay.log' -c 'bp /1 media_transcode_realtime_video_cli!media::ffmpeg::graph::MediaVideoOutputSchedulerNode::onProcess ".echo EDGE_CONSUMER_FREEZE;.time;~.;kb 4;~.f;bp /1 media_transcode_realtime_video_cli!media::ffmpeg::graph::MediaGraphRuntimeReport::summary 0n8 \".echo EDGE_CONSUMER_THAW;.time;~.;~*u;qd\";g";bl;g'
```

14:50:42.920–44.910 冻结输出调度消费线程。14:50:43.843 edge=16 达 33/33，fanout.pressure media=unaccepted；14:50:45.910 同一内部订阅 2 报 fanout.recovered，queued=1。外部 output_id=1，单个输出 SSRC 0x127da765。171281 包捕获、零抓包丢失，输入 SSRC 230001 共 106671 包、零缺序；输出 RTP 64610 包、缺 25 个序号。14:50:45.962 解冻后第一个视频 AU 是 HEVC type 19 IDR，前一视频 AU 至此间隔 3.032 秒，随后为约 33 ms 间隔的 type 1 帧。至 14:52:16.962 共 2731 个恢复视频 AU、46 个 IDR、59264667 字节。21 张 Qt VLC 原生截图哈希各异，确认人物位置及动作发生变化。

源自然退出 0。发送器提交 64638 个 RTP/RTCP 报文，超期未交 25、已交超期 0，partial/ambiguous/pressure failures 均为 0。14:52:22.060 stop.done，end_reason=caller_stop，CLI 子进程退出 0。编码 14102/14102，错误 0，载荷预留/释放 44266/44266，平均/峰值进程 CPU 为整机的 0.856%/3.155%，工作集初始 74113024 B、结束及峰值 204623872 B。仅视频，A/V 漂移不适用。VLC 已关闭。
