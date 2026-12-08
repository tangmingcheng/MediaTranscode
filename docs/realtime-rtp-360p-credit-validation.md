# 单源 RTP 360p 接收区计费验证

## Windows Release

2026-12-08 在 cf549a1b 上使用连续 120 秒原片。输入为 H.264 720p30 RTP PT96，输出为 H.264 640×360、30 fps、CBR 6000 kbps、GOP 60、MPEG-TS/RTP，纯视频。VLC 正常 Qt 窗口启动后运行 CLI，再启动源。

~~~powershell
D:/VideoLAN/VLC/vlc.exe --intf qt --no-one-instance --no-qt-minimal-view --embedded-video --no-fullscreen --avcodec-threads=1 --network-caching=1000 --extraintf=rc --rc-host=127.0.0.1:43986 --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=credit360win- rtp://@:42986
C:/Users/ROG/.codex/worktrees/realtime-input-credit/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id credit360win --input-type rtp --video-rtp-url rtp://127.0.0.1:61886 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 180000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 42986 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/credit360win.sdp --video-codec h264 --rc cbr --width 640 --height 360 --fps 30 --bitrate 6000 --gop 60 --no-audio
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -ssrc 230086 -rtpflags send_bye "rtp://127.0.0.1:61886?pkt_size=1200"
~~~

FFmpeg 自然退出 0。CLI 选择 CUDA 解码及 scale_cuda，编码器 h264_nvenc。VLC 原生快照于 15:33:22、15:33:24、15:34:19 取得，三张均为 640×360，SHA-256 前缀依次为 B6B92FCA、4A9C40B0、214E96E8。RC 显示帧计数读作 0，实际快照持续变化。停源后采样的 encodedPacketsPopped=14280，errors、droppedBuffers、graphPayloadPressureFailures 均为 0，整机口径进程平均 CPU 约 0.53%，工作集约 184 MB。停源后 CLI 等待输入，quit 控制命令被拒绝，随后主动中断终端，终端返回 1。此次验证覆盖建图和实际出画，纯视频无 A/V 漂移指标。
