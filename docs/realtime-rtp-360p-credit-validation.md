# 单源 RTP 360p 接收区计费验证

## Windows Release

2026-12-08 在 cf549a1b 上使用连续 120 秒原片。输入为 H.264 720p30 RTP PT96，输出为 H.264 640×360、30 fps、CBR 6000 kbps、GOP 60、MPEG-TS/RTP，纯视频。VLC 正常 Qt 窗口启动后运行 CLI，再启动源。

~~~powershell
D:/VideoLAN/VLC/vlc.exe --intf qt --no-one-instance --no-qt-minimal-view --embedded-video --no-fullscreen --avcodec-threads=1 --network-caching=1000 --extraintf=rc --rc-host=127.0.0.1:43986 --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=credit360win- rtp://@:42986
C:/Users/ROG/.codex/worktrees/realtime-input-credit/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id credit360win --input-type rtp --video-rtp-url rtp://127.0.0.1:61886 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 180000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 42986 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/credit360win.sdp --video-codec h264 --rc cbr --width 640 --height 360 --fps 30 --bitrate 6000 --gop 60 --no-audio
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -ssrc 230086 -rtpflags send_bye "rtp://127.0.0.1:61886?pkt_size=1200"
~~~

FFmpeg 自然退出 0。CLI 选择 CUDA 解码及 scale_cuda，编码器 h264_nvenc。VLC 原生快照于 15:33:22、15:33:24、15:34:19 取得，三张均为 640×360，SHA-256 前缀依次为 B6B92FCA、4A9C40B0、214E96E8。RC 显示帧计数读作 0，实际快照持续变化。停源后采样的 encodedPacketsPopped=14280，errors、droppedBuffers、graphPayloadPressureFailures 均为 0，整机口径进程平均 CPU 约 0.53%，工作集约 184 MB。停源后 CLI 等待输入，quit 控制命令被拒绝，随后主动中断终端，终端返回 1。此次验证覆盖建图和实际出画，纯视频无 A/V 漂移指标。

## RKMPP 现场复验

同一发布源码基线应用 cf549a1b 后，在有线 192.168.130.229 构建。首次链接误用了与发布包不同的 MPP 搜索路径，报 mpp_user_data_unref 未定义；恢复原发布流程的依赖路径后，增量链接成功。候选 CLI SHA-256 为 7c6a97531071d1539a2a87c8b8328d33330716da3cc128837fd952ba6f214946。

输入由现场服务直接发送 H.264 720p 裸 RTP，SSRC 3、PT96、90 kHz，视频输出 H.264 640×360、30 fps、CBR 6000 kbps、GOP 60。未用 FFmpeg 代替现场源。命令在原发布依赖环境中执行。

~~~bash
/home/tang/mt360fix.mv3Cph/build/media_transcode_realtime_video_cli --media-id live229-61884 --input-type rtp --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 600000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-codec h264 --width 640 --height 360 --fps 30 --rc cbr --bitrate 6000 --gop 60 --no-audio --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42982 --egress-capacity-bps 50000000 --sdp /home/tang/mt360fix.mv3Cph/live.sdp
~~~

~~~powershell
D:/VideoLAN/VLC/vlc.exe --intf qt --no-one-instance --no-qt-minimal-view --embedded-video --no-fullscreen --avcodec-threads=1 --network-caching=1000 --extraintf=rc --rc-host=127.0.0.1:43982 --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=credit360rk- rtp://@:42982
~~~

PID 158799 选择 h264_rkmpp → scale_rkrga → h264_rkmpp。VLC 在 15:47:50、15:48:08、15:49:02 取得三张不同的 640×360 原生快照，SHA-256 前缀依次为 B7CD5D39、370B5ECC、F01BBFAB。现场源持续出流超过 120 秒。停源使用指定 SSRC 的 stopSendRtp，返回 code=0，随后三秒未观测到目的端口包。CLI 在停源后仍存活。运行 156 秒时累计 encodedPacketsPopped=9891、errors=0、droppedBuffers=0、graphPayloadPressureFailures=0；整机口径进程平均 CPU 为 1.81%，工作集峰值 28,094,464 字节。停源后 stalledIntervals=2。主动发 SIGINT 后退出 0。日志也记录了输入时间戳间隔跳过，本次验证未测量逐帧播放连续性。
