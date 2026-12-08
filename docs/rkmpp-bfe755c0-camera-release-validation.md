# RKMPP bfe755c0 正式包摄像机输出验证

目标机 192.168.130.229，发布目录 /home/tang/packages/media-transcode-beta-rkmpp-bfe755c0-20261208。可移植归档位于 dist/media-transcode-beta-rkmpp-bfe755c0-20261208-portable-aarch64.tar.gz，SHA-256 为 464149c3f04de9d189665482fb157083fdeba274abb61669c086ceec80fc828a。

从压缩包解至新目录，核验 SDK、归档、解包文件清单和 ELF 依赖闭包。同包三个 C 示例均以同包头文件与静态库重新编译链接。功能测试只运行实时 CLI。加载的 FFmpeg、MPP、RGA 均来自解包目录，包内动态库与上一版哈希一致。已中止的文件源启动只作诊断，不计入摄像机矩阵。

输入由摄像机服务的 startSendRtp 与 stopSendRtp 控制，流 ID 34020000001320019001_34020000001310006301、SSRC 3、H.264 RTP PT96/90000、1280×720，服务报告 25 fps。纯视频，不适用 A/V 漂移。输出均为 MPEG-TS/RTP、30 fps、CBR 6000 kbps、GOP 60。使用解包 CLI，下列参数中 P 为输出端口，C/W/H 为该行编码和尺寸，ID 与 SDP 路径按组唯一。现场摄像机直接发送，无 FFmpeg 文件发送进程。

~~~sh
"$u/bin/media_transcode_realtime_video_cli" --media-id "$ID" --input-type rtp --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms "$OPEN" --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port "$P" --sdp "$SDP" --video-codec "$C" --width "$W" --height "$H" --fps 30 --rc cbr --bitrate 6000 --gop 60 --no-audio
~~~

接收端 VLC 参数为 --intf qt --no-one-instance --no-qt-minimal-view --embedded-video --no-fullscreen --avcodec-threads=1 --network-caching=1000 --extraintf=rc --rc-host=127.0.0.1:43982 --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=bfe755c0-pkg- rtp://@:42982。其余行使用接收端口 42988、RC 43988、前缀 bfe-matrix-。原生快照用于验证输出尺寸与抽样画面变化。

## H.264 640×360

ID live229-61884，PID 343957，P=42982，OPEN=600000。运行超过 120 秒，硬件链路 h264_rkmpp → scale_rkrga → h264_rkmpp。快照 16:14:07、16:14:57 均为 640×360，SHA-256 前缀 E989F0A2、EE06D74D。采样 encodedPacketsPopped=11928，errors、droppedBuffers、stalledIntervals、graphPayloadPressureFailures 均为 0。整机口径平均 CPU 2.17%，工作集峰值 28,655,616 字节。停止现场源后主动发 SIGINT，CLI 退出 0。

## HEVC 640×360

ID h264-hevc-360，PID 400148，P=42988，OPEN=30000。摄像机送入已监听的 CLI，观察窗口 148 秒。VLC 两张 640×360 快照前缀 1C9758659E45、F42BE46EAE3B。encodedPacketsPopped=13752，errors、droppedBuffers、stalledIntervals、graphPayloadPressureFailures 均为 0；整机口径平均 CPU 2.37%，峰值工作集 28,786,688 字节。主动 SIGINT 后 CLI 退出 0；同一摄像机服务继续向下一组发送。

## H.264 1920×1080

ID h264-h264-1080，PID 418526，P=42988，OPEN=30000。VLC 两张 1920×1080 快照前缀 6138A6A3B6B7、88DF505243AA。encodedPacketsPopped=10628，errors、droppedBuffers、stalledIntervals、graphPayloadPressureFailures 均为 0。整机口径平均 CPU 2.15%，峰值工作集 29,376,512 字节。监测满 125 秒，主动 SIGINT 后 CLI 退出 0。

## HEVC 1920×1080

ID h264-hevc-1080，PID 433820，P=42988，OPEN=30000。VLC 两张 1920×1080 快照前缀 63BC01E7CC53、7E2F7DC7A3DC。encodedPacketsPopped=11284，errors、droppedBuffers、stalledIntervals、graphPayloadPressureFailures 均为 0。整机口径平均 CPU 2.22%，峰值工作集 29,741,056 字节。监测 125.2 秒，主动 SIGINT 后 CLI 退出 0。矩阵结束后 stopSendRtp 返回 0。所有行仅验证实际出画与抽样变化，未测逐帧播放连续性。
