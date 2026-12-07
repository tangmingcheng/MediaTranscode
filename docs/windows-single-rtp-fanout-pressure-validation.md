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
