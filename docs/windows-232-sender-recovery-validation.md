# Windows 单路发送恢复复验

## r1 输入绑定失败

Windows Release e6cb39f0，H.264 1280×720 30 fps 120 秒连续源，目标 MPEG-TS/RTP HEVC 1920×1080 30 fps CBR 6000 kbps、GOP 60、仅视频。实际命令如下。

```powershell
D:/VideoLAN/VLC/vlc.exe --no-one-instance --intf qt --no-qt-minimal-view --embedded-video --no-fullscreen --network-caching=1000 --video-filter=scene --scene-ratio=150 --scene-format=png --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=win232-r1- rtp://@:42972
D:/Wireshark/dumpcap.exe -i "\Device\NPF_Loopback" -f "udp dst port 42972" -a duration:180 -w D:/Code/MyCode/MediaTranscode/out/acceptance/win232-r1.pcapng -q
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win232-r1 --input-type rtp --video-rtp-url rtp://127.0.0.1:61172 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 42972 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/win232-r1.sdp --video-codec hevc --rc cbr --width 1920 --height 1080 --fps 30 --bitrate 6000 --gop 60 --no-audio
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://127.0.0.1:61172?pkt_size=1200"
```

CLI 预检报 `IoFailure: UDP socket bind failed (native=10013)` 并退出 1。Windows 保留了 UDP 61089–61188。本轮无编码、发送或 A/V 漂移数据。普通 Qt VLC 47328、dumpcap 18048 和源 43888 在失败后按精确 PID 停止。抓包文件 344 字节。

## r2 定向发送线程超期

```powershell
D:/VideoLAN/VLC/vlc.exe --no-one-instance --intf qt --no-qt-minimal-view --embedded-video --no-fullscreen --network-caching=1000 --video-filter=scene --scene-ratio=150 --scene-format=png --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=win232-r2- rtp://@:42972
D:/Wireshark/dumpcap.exe -i "\Device\NPF_Loopback" -f "udp dst port 42972" -a duration:160 -w D:/Code/MyCode/MediaTranscode/out/acceptance/win232-r2.pcapng -q
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win232-r2 --input-type rtp --video-rtp-url rtp://127.0.0.1:45172 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 42972 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/win232-r2.sdp --video-codec hevc --rc cbr --width 1920 --height 1080 --fps 30 --bitrate 6000 --gop 60 --no-audio
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://127.0.0.1:45172?pkt_size=1200"
& 'C:/Program Files (x86)/Windows Kits/10/Debuggers/x64/cdb.exe' -p 29348 -y 'D:/Code/MyCode/MediaTranscode/out/build/x64-release' -logo 'D:/Code/MyCode/MediaTranscode/out/acceptance/win232-r2-delay.log' -c 'bp /1 media_transcode_realtime_video_cli!media::ffmpeg::graph::MediaScheduledDatagramSenderNode::beginSubmitGroup ".echo WIN232_SENDER_FREEZE;.time;~.;kb 4;~.f;bp /1 media_transcode_realtime_video_cli!media::ffmpeg::graph::VideoEncodeNode::onProcess 0n24 \".echo WIN232_SENDER_THAW;.time;~.;~*u;qd\";g";bl;g'
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/win232-r2.pcapng -d udp.port==42972,rtp -q -z rtp,streams
```

CLI 29348，源 43712，VLC 44588，dumpcap 47836。11:36:15.081–15.301，CDB 只冻结发送线程 0xb924，编码线程 0xa9e0 经过 24 次 onProcess 后解冻。11:35:17、11:35:46、11:36:27 均观测到 output_id=1 running。源自然退出 0。sender generation=1、提交 65540（RTP 65510、RTCP 30）、超期未交 35、迟交 0、WouldBlock 0、pressure/partial/ambiguous 均 0；最后提交全局序号 65575。回环收到同一 SSRC 0x33374E0F 的 65510 包，序号缺失 35、持续 123.932 秒。编码推入/弹出均 14248，整机平均/峰值 CPU 0.794%/2.865%，工作集 75251712→205279232 B，仅视频。停源后 CLI 报 NotInitialized: realtime runtime made no progress before timeout，退出 1。

Qt VLC 默认 D3D11VA 解码，在人为干预前已经出现 hardware acceleration picture allocation failed、get_buffer() failed。首张画面不同，随后 00151–01801 的 scene PNG 为重复画面，未通过可视化恢复。发送器恢复与播放器播放分别判定。CLI 和源自然退出后收尾 VLC，dumpcap 到时退出。

## r3 原生快照与接收端诊断

```powershell
D:/VideoLAN/VLC/vlc.exe --no-one-instance --intf qt --no-qt-minimal-view --embedded-video --no-fullscreen --network-caching=1000 --extraintf=rc --rc-host=127.0.0.1:45872 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=win232-r3- --snapshot-format=png rtp://@:42972
D:/Wireshark/dumpcap.exe -i "\Device\NPF_Loopback" -f "udp dst port 42972" -a duration:160 -w D:/Code/MyCode/MediaTranscode/out/acceptance/win232-r3.pcapng -q
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win232-r3 --input-type rtp --video-rtp-url rtp://127.0.0.1:45172 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 42972 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/win232-r3.sdp --video-codec hevc --rc cbr --width 1920 --height 1080 --fps 30 --bitrate 6000 --gop 60 --no-audio
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://127.0.0.1:45172?pkt_size=1200"
& 'C:/Program Files (x86)/Windows Kits/10/Debuggers/x64/cdb.exe' -p 41868 -y 'D:/Code/MyCode/MediaTranscode/out/build/x64-release' -logo 'D:/Code/MyCode/MediaTranscode/out/acceptance/win232-r3-delay.log' -c 'bp /1 media_transcode_realtime_video_cli!media::ffmpeg::graph::MediaScheduledDatagramSenderNode::beginSubmitGroup ".echo WIN232_SENDER_FREEZE;.time;~.;kb 4;~.f;bp /1 media_transcode_realtime_video_cli!media::ffmpeg::graph::VideoEncodeNode::onProcess 0n24 \".echo WIN232_SENDER_THAW;.time;~.;~*u;qd\";g";bl;g'
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/win232-r3.pcapng -d udp.port==42972,rtp -q -z rtp,streams
D:/VideoLAN/VLC/vlc.exe --no-one-instance --intf qt --no-qt-minimal-view --embedded-video --no-fullscreen --network-caching=1000 --avcodec-threads=1 --extraintf=rc --rc-host=127.0.0.1:45873 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=win232-r3-single- --snapshot-format=png rtp://@:42972
& 'C:/Program Files (x86)/Windows Kits/10/Debuggers/x64/cdb.exe' -p 41868 -y 'D:/Code/MyCode/MediaTranscode/out/build/x64-release' -logo 'D:/Code/MyCode/MediaTranscode/out/acceptance/win232-r3-single-delay.log' -c 'bp /1 media_transcode_realtime_video_cli!media::ffmpeg::graph::MediaScheduledDatagramSenderNode::beginSubmitGroup ".echo WIN232_SENDER_FREEZE;.time;~.;kb 4;~.f;bp /1 media_transcode_realtime_video_cli!media::ffmpeg::graph::VideoEncodeNode::onProcess 0n24 \".echo WIN232_SENDER_THAW;.time;~.;~*u;qd\";g";bl;g'
```

CLI 41868、FFmpeg 34548、dumpcap 43700、初始普通 Qt VLC 43948。源自然退出 0。sender TID 0xa588，编码 TID 0xbadc。第一次冻结 11:39:50.576–50.784，编码线程到达 24 次 onProcess 后解冻；11:40:03.624 仍为 output_id=1 running。默认 D3D11VA 自启动即发生画面分配失败；通过 VLC RC 的 snapshot 自 11:39:23 至 11:40:20 取得五张相同原生画面，SHA-256 均为 5854b56d3d2b052a7452531715e2d8ba2c3c7b687bfb71ea83d7282926f0433a。

同一输入、进程、输出及抓包保持运行，仅重启 Qt VLC（PID 43624），设置 avcodec-threads=1，仍由 RTX 4060 D3D11VA 解码。11:40:33/39/44/49/54/59 和 11:41:04 七张原生画面均不同。第二次冻结同一发送线程 11:40:58.221–58.437，编码线程仍执行 24 次后解冻。解除后 +0.604 s 和 +5.649 s 的原生快照 SHA-256 分别为 3cde20018e2e67f054230ec1f0b1d055a6e219525db2f622e3712dbcd145fd37 和 2e94258252f3e8c3f682f6f811b06fd74325903cbc045ac82e769a1dba9be03f。目视可见人物位置和场景改变。后段 VLC 记录 HEVC 缺少参考帧以及 snapshot 转换器错误，截图文件已生成。该窗口验证同一输出在发生丢包后仍能继续播放；默认接收器整轮播放未通过。

回环捕获 11:39:06.209–11:41:10.475，单一 SSRC 0x180F6FDC、PT33 共 66307 包。仅两处相邻序号缺口：11:39:50.370→50.792 缺 38、11:40:58.124→58.443 缺 29，分别对应两次暂停。sender 提交 66336（RTP 66307、RTCP 29）、未交超期 67、已交超期 1、WouldBlock 0、pressure/partial/ambiguous 均 0。global sequence 最终 66403，shared scope 未失败。编码推入/弹出均 14272，整机平均/峰值 CPU 为 0.785%/2.785%，工作集由 74330112 增至 203313152 B。仅视频，A/V 漂移不适用。停源后 CLI 报 NotInitialized: realtime runtime made no progress before timeout，退出 1。进程清理按各轮独立 PID 执行。
