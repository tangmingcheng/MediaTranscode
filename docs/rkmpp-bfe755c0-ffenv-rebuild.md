# RKMPP 统一 FFmpeg 前缀重编与 CLI 验证

2026-12-09 在 .229 重编发布版本 bfe755c0，以解决旧构建链接库和运行库前缀不同的问题。目标 /home/tang/mt-bfe755c0-ffenv/build。先前发布归档与只读快照已逐项比对 3023 个文件；首次编译缺少 spdlog 头文件，从相同 Git 提交提取 3rds/include 后构建库和 CLI 成功，未改业务源码。编译和链接使用 /home/tang/ffmpeg-rkmpp-bfe755c0。ldd -r 核对了依赖，测试同时记录进程 maps。现场源服务没有注册流，第一次误选奇数输出端口导致 preflight 拒绝；改为偶数后正常监听，空源探测超时。以下仅为用户随后指定的本地文件源验证。本轮没有重新发布 SDK。

每项从头播放同一原片，FFmpeg 源自然结束后等待，采样 CLI 再主动 SIGINT。无音频，A/V 漂移不适用。CLI 末次采样包含停源后的等待。VLC 原生快照检查分辨率与画面变化，不覆盖逐帧播放连续性。下列 C、W、H 按对应行替换，ID 为 file-h264-输出编码-输出高度。

~~~sh
/usr/bin/ffmpeg -nostdin -hide_banner -loglevel error -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61888?pkt_size=1200'
/home/tang/mt-bfe755c0-ffenv/build/media_transcode_realtime_video_cli --media-id "$ID" --input-type rtp --video-rtp-url rtp://192.168.130.229:61888 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42990 --sdp "/tmp/mt-ffenv-camera.PfYNG9/$ID.sdp" --video-codec "$C" --width "$W" --height "$H" --fps 30 --rc cbr --bitrate 6000 --gop 60 --no-audio
D:/VideoLAN/VLC/vlc.exe --intf qt --no-one-instance --no-qt-minimal-view --embedded-video --no-fullscreen --avcodec-threads=1 --network-caching=1000 --extraintf=rc --rc-quiet --rc-host=127.0.0.1:43989 --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=mt-ffenv-bfe-recheck- rtp://@:42990
~~~

## H.264 640×360

PID（源/CLI）2677870/2677777。源和 CLI 返回 0。两张 640×360 快照哈希前缀 2210A6CBD2E1、95462F63F253。encodedPacketsPopped=14368，errors、droppedBuffers、graphPayloadPressureFailures 均为 0，最后 stalledIntervals=1。整机口径进程平均 CPU 3.34%。

## HEVC 640×360

PID（源/CLI）2689749/2689520。源与 CLI 返回 0。两张 640×360 快照哈希前缀 DBBC09407C01、EF61DB5C0631。encodedPacketsPopped=14368，errors、droppedBuffers、graphPayloadPressureFailures 均为 0，最后 stalledIntervals=1。整机口径平均进程 CPU 3.28%。

## H.264 1920×1080

PID（源/CLI）2701297/2701094。源与 CLI 返回 0。两张 1920×1080 快照哈希前缀 2EA82D9E47DE、19F533CD8E40。encodedPacketsPopped=14372，errors、droppedBuffers、graphPayloadPressureFailures 均为 0，最后 stalledIntervals=1。整机口径平均进程 CPU 3.36%。

## HEVC 1920×1080

PID（源/CLI）2713032/2712963。源与 CLI 返回 0。两张 1920×1080 快照哈希前缀 7F4A456F2242、8E355116C451。encodedPacketsPopped=14368，errors、droppedBuffers、graphPayloadPressureFailures 均为 0，最后 stalledIntervals=1。整机口径平均进程 CPU 3.15%。四组最高进程工作集依次为 30961664、30937088、31760384、31735808 字节。每组进程 maps 中抽查的 libavcodec、libavfilter、libavutil、librga、librockchip_mpp 均从指定前缀加载。结束时旧历史源码快照目录已不在，后续增量编译须先恢复相同版本源码。
