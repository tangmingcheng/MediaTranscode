# 82baf00c 候选 C 示例四源 RTP → MPEG-TS/RTP 720p30 H.264 VBR 8–12 Mbps、AAC 192 kbps

[bf96024c 同包示例](rkmpp-bf96024c-portable-validation.md) 在主动停止时遇到音频编码队列先关闭。沿用同包公共头和 C 源码，链接候选修复库，ELF SHA-256 为 `0c5cf1990e0b51b2a0b13c521ff9a0eab8d1095a56f990af634be56b15b82854`。本轮在 192.168.130.229 的候选构建完成双轮实流和主动停止；最终合并后的便携归档需单独解包验收。

~~~text
/home/tang/mt229-fix-b0254752/candidate-82baf00c-verified/rkmpp_composition 192.168.130.229 192.168.96.122 42874
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61030?rtcpport=61031&pkt_size=1200'
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61040?rtcpport=61041&pkt_size=1200'
D:/Wireshark/dumpcap.exe -i "\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}" -s 0 -f "udp and (dst portrange 42874-42875)" -w D:/Code/MyCode/MediaTranscode/out/acceptance/pkgfix82-c.pcapng -a duration:385 -q
D:/VideoLAN/VLC/vlc.exe --no-one-instance --intf qt --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/pkgfix82-c-vlc.log --extraintf=rc --rc-host=127.0.0.1:42876 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=pkgfix82-c-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=150 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=pkgfix82-c-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/pkgfix82-c-received.ts}}" --sout-keep rtp://@:42874
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"
~~~

输入为四路完整 120 秒 720p30 RTP，Windows 端选定 H.264/AAC 源 2 与 HEVC CBR 8 Mbps 源 3，板端提供源 0/1。运行目录为 /home/tang/mt229-fix-b0254752/c-live-82。北京时间 10:56:20、10:58:50 开始两轮，每轮依次为板端和 Windows 的源 PID 2538242/2538243/6672/30432、2553191/2553192/18252/21236，八次退出均为 0。控制器 2534561、示例 2538244、监控 2538246；载入 26 个包内动态库。VLC 27940，dumpcap 10856。

| 实测 | 线端 TS | 普通 Qt VLC 录像 |
|---|---|---|
| 严格音视频解码 | 8517 帧，退出 0 | 8509 帧，退出 0 |
| 两次全黑，秒 | 119.867–145.433、265.933–283.867 | 119.792–145.358、265.858–283.525 |
| 音频低于 −60 dB，秒 | 118.997–145.496、264.492–283.910 | 118.922–145.421、264.417–283.580 |

VLC 共 61 张 scene 原生帧，首轮四格活动、全黑、次轮四格重入直至再次全黑均有记录；一次迟显 45 ms。抓包 244791 个报文，抓包丢弃 0。SSRC 0x28ce8c0e 的 244717 个 RTP 零缺序，296957844 字节 TS 的边界和同步字均正确，74 个 RTCP SR 的已发送包数与字节数逐项匹配。与发送器已提交的 244791 个数据报一致。音视频滤后相位两代末为 1/15873 ns。

板时 11:00:55.243 收到 SIGINT，.244 请求排空，.246 记录 codec_drained node=4/eof，.345 完成排空，.405 stop.done。最终 state=4、completion=2、worker_errors=0、deadline_misses=0，encoded=95209，elapsed=289345 ms，RSS 83763200 B，平均 CPU 占整机 17.711%，示例退出 0。

对网卡提取 TS 和 VLC 录像分别离线执行以下验证：

~~~text
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -v info -nostats -xerror -err_detect explode -threads 4 -i D:/Code/MyCode/MediaTranscode/out/acceptance/pkgfix82-c-wire.ts -map 0:v -vf scale=96:54,blackdetect=d=1:pix_th=0.03 -map 0:a -af silencedetect=n=-60dB:d=1 -f null NUL 2> out/acceptance/pkgfix82-c-wire-analysis.log
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -v info -nostats -xerror -err_detect explode -threads 4 -i D:/Code/MyCode/MediaTranscode/out/acceptance/pkgfix82-c-received.ts -map 0:v -vf scale=96:54,blackdetect=d=1:pix_th=0.03 -map 0:a -af silencedetect=n=-60dB:d=1 -f null NUL 2> out/acceptance/pkgfix82-c-received-analysis.log
~~~
