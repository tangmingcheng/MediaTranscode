# Windows 单源 RTP 两次入流与主动退出

b5cc69d3 全量 Release CLI SHA-256 为 `332197d4c60c23e89d9e97474e1f8d9ed80eec5b146cf869504cb564a560de9e`。H.264 1280×720 30 fps 约 8.01 Mbps 的同一 120 秒连续原片，由两个 FFmpeg 进程依次完整播放；输出 MPEG-TS/RTP HEVC 1920×1080 30 fps CBR 6000 kbps，GOP 60，仅视频。实际采用 cuda-nvenc、scale_cuda、hevc_nvenc。CLI 54140，源 54812 和48716，VLC 54288，dumpcap 55684。

```powershell
D:/VideoLAN/VLC/vlc.exe --no-one-instance --intf qt --no-qt-minimal-view --embedded-video --no-fullscreen --network-caching=1000 --avcodec-threads=1 --extraintf=rc --rc-host=127.0.0.1:45873 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=winlife-r1- --snapshot-format=png rtp://@:42972
D:/Wireshark/dumpcap.exe -i "\Device\NPF_Loopback" -f "udp and (dst portrange 45172-45173 or dst portrange 42972-42973)" -a duration:340 -w D:/Code/MyCode/MediaTranscode/out/acceptance/winlife-r1.pcapng -q
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id winlife-r1 --input-type rtp --video-rtp-url rtp://127.0.0.1:45172 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 42972 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/winlife-r1.sdp --video-codec hevc --rc cbr --width 1920 --height 1080 --fps 30 --bitrate 6000 --gop 60 --no-audio
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -ssrc 230001 -rtpflags send_bye "rtp://127.0.0.1:45172?pkt_size=1200"
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -ssrc 230002 -rtpflags send_bye "rtp://127.0.0.1:45172?pkt_size=1200"
```

第一源自然退出后等待并向 CLI 输入 `status 1`；第二源结束后向同一终端发送 Ctrl+C。VLC 的 RC 端口在每段输入均接收三次 `snapshot`。

| 检查 | 结果 |
|---|---|
| 断流驻留 | 两源各接收 106671 个 PT96 RTP 包，各自序号连续。前段末包 14:01:34.833，后段首包 14:01:57.268，无输入 22.4353 秒。14:01:46.662 原 CLI 返回 output_id=1 running。 |
| 新源接收及编码 | 14:01:57.268 收到 SSRC 230002 的 generation=1 时钟证据；57.784 收到完整关键帧。58.011 报 media_resumed，此前最近一次编码推入/弹出已从断流期 14280/14280 增至 14294/14288。 |
| 原输出恢复 | 失败。14:01:59.081 output_id=1 failed，59.348 retired。原始报错 `output branch publication rejected edge=16 capacity=33 queued=33 outcome=WouldBlock`。编码推入/弹出最终停在 14362/14329。 |
| 线上和画面 | 输出 SSRC 397535487，全程 66957 个 PT33，零序号缺口。新源首包后仅 59 个 RTP，末包 14:01:58.906。逐个拆解 TS，共 17 个 PAT、17 个 PMT、25 个视频 PID 257 仅有 adaptation field，视频有效负载包数 0。第一源三张原生快照不同；第二源 14:02:45、50、55 三张均为 SHA-256 `dc55564a02eeed77e0111fb01a26f3c3d77426f679d6285ea6fa728316fc2e0b`。 |
| 主动退出 | 两个源分别在 14:01:34.860 和 14:03:56.763 自然退出 0。输出退役后原 CLI 保持运行。14:04:08.420 主动 Ctrl+C 后日志记录 `stop.done state=Stopped`、`end_reason=caller_stop`、`realtime video validation stopped successfully`，进程退出 0。 |

接收比对使用 tshark 对 UDP 45172、42972 显式按 RTP 解码，提取 frame.time_epoch、udp.dstport、rtp.ssrc、rtp.seq 和 rtp.timestamp。第二段输出用 rtp.payload 每 188 字节解析 PID 与 adaptation_field_control。回环采集 280380 包，内核和 dumpcap 丢包均为 0。发送器结束统计为 66988 个已提交数据报，WouldBlock、超期、压力失败均为 0。22 逻辑核平均/峰值进程占整机 CPU 0.529%/2.639%；工作集初始 73990144 B、峰值 203046912 B、最终 168665088 B；最终载荷预留和释放各 55336。仅视频，A/V 漂移不适用。

## 最早可观察的时序异常

14:01:57.790，VideoFrameRateNode 报 `skip_missing_interval current_pts=3111849714 previous_pts=1603132159`，两值以 90 kHz 计，相差约 16763.53 秒；第二个 SSRC 的线上起始 RTP timestamp 为 3111759714。编码器跨断流的实际调用间隔为 22.950 秒，前后 encoder_pts 为 534377 和 1037283，以 1/30 计同样相差约 16763.53 秒。节点 12 是视频输出调度器，保留首段 source_start_ns=17693600000000。其源码按原始源起点计算 DTS 偏移并加回 master release，等待将来 deadline 时优先处理 pending AU，期间不再读取输入。节点 11→12 的已编码视频 edge 16 到达 33/33，fanout 失败并退役该输出。故障当时未导出节点 12 的 pending deadline，等待远期截止是结合 PTS、队列和代码得出的解释。未修改生产代码，整轮持续恢复未通过。

## ebe7b7c8 双段各 120 秒，换 SSRC 时输出退役

新 CLI 51752，两个 FFmpeg PID 51096、54824，普通 Qt VLC PID 48240。两段使用同一个 120 秒 H.264 RTP 720p30 约 8.01 Mbps 源，转 HEVC MPEG-TS/RTP 1080p30 CBR 6000 kbps GOP 60。源间隔 12 秒，每段源自然退出后对同一 CLI 输入 status 1。末段结束等待 12 秒，向 CLI 独立进程组发送 CTRL_BREAK_EVENT，使用进程句柄获取真实退出码。

```powershell
D:/VideoLAN/VLC/vlc.exe --no-one-instance --intf qt --no-qt-minimal-view --embedded-video --no-fullscreen --network-caching=1000 --avcodec-threads=1 --extraintf=rc --rc-host=127.0.0.1:45873 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=winlife-r2- --snapshot-format=png rtp://@:42972
D:/Wireshark/dumpcap.exe -i "\Device\NPF_Loopback" -f "udp and (dst portrange 45172-45173 or dst portrange 42972-42973)" -a duration:340 -w D:/Code/MyCode/MediaTranscode/out/acceptance/winlife-r2.pcapng -q
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id winlife-r2 --input-type rtp --video-rtp-url rtp://127.0.0.1:45172 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 42972 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/winlife-r2.sdp --video-codec hevc --rc cbr --width 1920 --height 1080 --fps 30 --bitrate 6000 --gop 60 --no-audio
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -ssrc 230001 -rtpflags send_bye "rtp://127.0.0.1:45172?pkt_size=1200"
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -ssrc 230002 -rtpflags send_bye "rtp://127.0.0.1:45172?pkt_size=1200"
```

首段输入 SSRC 230001 在 14:54:24.166–14:56:23.640 发送 106671 个 RTP，raw RTP 时间戳 2616139170→2626936170。次段 SSRC 230002 在 14:56:35.696–14:58:35.169 发送 106671 个，raw 319117338→329914338。两段各自零缺序。首末包相隔 12.056 秒。新源首个 raw 比上一源末包小 2307818832 ticks。日志未出现 rtp_video_timeline，因此运行时 receiver_gap_ns 和投影 PTS 没有观测值。

14:56:23.872 输出 1 仍在运行。14:56:35.696 首次收到新源 generation=1 的时钟证据。14:56:36.213 首个 worker.failed 来自 node=7 VideoFrameRateNode，报 input pts moved backwards current=319207338 last=2626936170。实际节点依次为 RawRtpInput、CodecResolver、PacketStartGate、VideoDecode、HardwareTransfer、VideoTimestamp、VideoFrameRate；注册列表没有 RTP packet clock binder。14:56:36.328 输出 1 failed，36.859 retired。36.874 上报 media_resumed 后输出仍已退役。

回环捕获 279985 包，dumpcap 丢包 0。全程唯一输出 SSRC 0x1cb956fa，共 66558 个数据 RTP，零缺序。新源首包后抓取到 4512 字节 TS，7 个 PAT、7 个 PMT、10 个仅 adaptation 的 PID 257 包，无视频 PES、IDR 和 HEVC 负载。第二段 11 张原生截图与断流期间末帧 SHA-256 均为 dc55564a02eeed77e0111fb01a26f3c3d77426f679d6285ea6fa728316fc2e0b。对所捕第二段 TS 执行严格解码，退出 1，报 Cannot determine format of input 0:0 after EOF，输出零帧。

```powershell
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -v error -xerror -err_detect explode -f mpegts -i D:/Code/MyCode/MediaTranscode/out/acceptance/winlife-r2-segment2.ts -map 0:v:0 -f null NUL
```

两个源自然退出 0。14:58:47.252 CLI 主动停止，end_reason=caller_stop，真实退出 0。最终 encodedPacketsPushed/Popped 均 14280，workerErrors=1，载荷预留/释放均 55137；平均/峰值进程 CPU 为整机的 0.613%/2.809%，初始、峰值和结束工作集分别为 73875456、203235328、167211008 B。仅视频，A/V 漂移不适用。换源后继续输出的门禁失败。

## 4afbe767 双段各 120 秒，同一已订阅输出恢复通过

Release SHA-256 为 5C89E4AB1FF6834DF421A1C91C0196BBBB6D7B0A98E8760371D739D7E467D4F1。CLI 52716，FFmpeg 44140、52160，Qt VLC 41364。全程 H.264 RTP 1280×720 30 fps 约 8.01 Mbps → CUDA/NVENC HEVC MPEG-TS/RTP 1920×1080 30 fps CBR 6000 kbps GOP 60，无音频。源间隔 12 秒，无注入背压。两个源自然退出后均查询 status 1，末段结束等待 12 秒后向 CLI 独立进程组发送 CTRL_BREAK_EVENT。

```powershell
D:/VideoLAN/VLC/vlc.exe --no-one-instance --intf qt --no-qt-minimal-view --embedded-video --no-fullscreen --network-caching=1000 --avcodec-threads=1 --extraintf=rc --rc-host=127.0.0.1:45873 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=winlife-r3- --snapshot-format=png rtp://@:42972
D:/Wireshark/dumpcap.exe -i "\Device\NPF_Loopback" -f "udp and (dst portrange 45172-45173 or dst portrange 42972-42973)" -a duration:340 -w D:/Code/MyCode/MediaTranscode/out/acceptance/winlife-r3.pcapng -q
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id winlife-r3 --input-type rtp --video-rtp-url rtp://127.0.0.1:45172 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 42972 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/winlife-r3.sdp --video-codec hevc --rc cbr --width 1920 --height 1080 --fps 30 --bitrate 6000 --gop 60 --no-audio
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -ssrc 230001 -rtpflags send_bye "rtp://127.0.0.1:45172?pkt_size=1200"
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -ssrc 230002 -rtpflags send_bye "rtp://127.0.0.1:45172?pkt_size=1200"
```

输入 SSRC 230001 与 230002 的 RTP 各 106671 包，各自零缺序。前段 15:08:30.866–15:10:30.339，raw 162058473→172855473；后段 15:10:42.395–15:12:41.885，raw 150569917→161366917。物理入流间隔 12.056 秒；可解码视频 AU 的实测 receiver_gap_ns=12564650100。15:10:42.904 runtime 记录 previous_pts=172855473、raw_rtp_ticks=150659917、pts=173986292，增加 1130819 ticks，等于接收间隔按 90 kHz 向上取整。15:10:43.040 media_resumed。

**持续订阅。** 首段、断流和第二源结束时 output_id=1 均 running，输出 SSRC 始终 0x4c94e73d，线上共 133048 个 RTP，零缺序。回环捕获 346503 包，dumpcap 丢包 0。末个旧视频 AU PTS 172854000，首个新视频 AU PTS 173985000。第二段 15:10:42.970–15:12:41.937 有 3570 个视频 AU、59 个 IDR、77402461 字节真实 HEVC。连续捕获的全流严格解码 7140 帧，退出 0，无重复或丢帧，验证接续帧引用仍可用。第二段 12 张正常 Qt VLC 原生截图哈希各异，观察到人物动作及位置变化。

**独立加入。** 从新源首包起单独提取 TS，首个 AU 为 type 1；严格解码退出 1、零帧，报 PPS id out of range、Could not find ref with POC 29。第 31 个 AU 于 15:10:43.970 出现 VPS/SPS/PPS/SEI/IDR（类型 19），距首恢复视频 1.000 秒。从该 AU 开始独立严格解码 3540 帧，退出 0。以下为对抓包提取媒体的离线命令。

```powershell
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -nostats -v error -xerror -err_detect explode -progress pipe:1 -threads 4 -f mpegts -i D:/Code/MyCode/MediaTranscode/out/acceptance/winlife-r3-full.ts -map 0:v:0 -fps_mode passthrough -f null NUL
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -nostats -v error -xerror -err_detect explode -progress pipe:1 -threads 4 -f mpegts -i D:/Code/MyCode/MediaTranscode/out/acceptance/winlife-r3-segment2.ts -map 0:v:0 -fps_mode passthrough -f null NUL
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -nostats -v error -xerror -err_detect explode -progress pipe:1 -threads 4 -f hevc -i D:/Code/MyCode/MediaTranscode/out/acceptance/winlife-r3-idr.hevc -map 0:v:0 -fps_mode passthrough -f null NUL
```

两源和主动停止 CLI 的真实退出码均为 0，CLI 记录 end_reason=caller_stop。最终 workerErrors=0，encodedPacketsPushed/Popped 均 28564，载荷预留/释放均 89241，CPU 平均/峰值占整机 0.731%/2.500%，工作集初始 73932800 B、结束和峰值 204464128 B。仅视频，A/V 漂移不适用。
