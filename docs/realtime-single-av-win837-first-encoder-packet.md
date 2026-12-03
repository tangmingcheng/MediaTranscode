# WIN837 单源 H.264/AAC RTP 至 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps，NVENC 双代首包诊断

T-ROG，2026-12-03。隔离 e71cd115 与仅有的 VideoEncodeNode.cpp/.h 两项诊断改动，全目标 Release clean-first 成功；实流仅运行 realtime CLI。原片为 720p30 H.264 与 44.1 kHz 双声道 AAC。两个独立 FFmpeg 各发送原生 120 秒源。

## 编码器与线端逐项对应

| 代 | 接受首帧 token、PTS、pict_type | 首编码包 selected/packet token、PTS/DTS、key、字节 | 线端前三个视频 AU 的 NAL 类型 |
|---|---|---|---|
| 1 | 1，455170，I | 1/1，455170/455170，1，1566 | 7/8/6/6/5；6/1；6/1 |
| 2 | 3600，520657，I | 3600/3600，520657/520657，0，51994 | 6/1；7/8/6/6/5；6/1 |

编码器时间基为 1/30。两代首包均以 copy_opaque 关联同一代首个已接受输入，输出序号 1，身份完整。第一代首个 PES 为 1614 字节，包含 SPS、PPS、两个 SEI 及 IDR。第二代首个 PES 为 51994 字节，与编码器包完全等长，只有 SEI 和非 IDR slice。其后的第二、第三个 PES 分别为 40411、15849 字节；对应前三个 PTS（90 kHz）为 10813599、10816599、10819599。第二代第一个 AU 单独以 Annex B 解码报 non-existing PPS 0 referenced / decode_slice_header error，第二个 AU 独立严格解码退出 0。首帧被标记为 I 后 NVENC 返回了非关键包，跨代包没有在发送或接收端错配。WIN835 的首个独立可解码 AU 位于新代第三个，本轮为第二个。

## 传输和接收

- dumpcap 2752、VLC 33392、realtime CLI 28556，两次 FFmpeg 5296/936 均自然退出 0。CLI 最后停源后自行结束，记录原错 `NotInitialized: realtime runtime made no progress before timeout`，两次 AAC 关闭各有 2 帧残留；未保留该 CLI 的进程退出码。
- 回环捕获 421134 帧，输出 197179 个 PT33 RTP、240037084 字节 TS，SSRC 1991161852。全部序号、TS 对齐与同步字正确，55 个 RTCP SR 全部与包/字节水位相符。两代间 RTP 序号 39307→39308，实时间隔 1.179408 秒，PCR 前进 1.155093 秒，视频与音频 PTS/DTS 分别前进 1.191433、1.176044 秒。
- CLI 整机平均 CPU 0.962986%，峰值 3.551913%，峰值工作集 305811456 字节，丢弃缓冲 0，末次滤波 A/V 相位 15873 ns。VLC 留取 59 张原生场景快照，采样周期约五秒，其间的短卡顿没有逐帧验证。

第一代完整视频和去末 AU 视频均严格解码退出 0。第二代完整视频与整份网卡视频均报 MB 166 64，bytestream -11；去除第二代末 AU 后该代视频严格解码退出 0，仍有开头缺 PPS 的探测告警。两代独立 AAC 与整份网卡 AAC 均成功。VLC 录像视频解码退出 0 并报告 null 封装 DTS 非单调，录像 AAC 严格解码失败。

## 实际命令

~~~powershell
$p=Start-Process -FilePath 'D:/Wireshark/dumpcap.exe' -ArgumentList '-i "\Device\NPF_Loopback" -f "udp and (dst portrange 42892-42893 or dst portrange 61020-61023)" -a duration:310 -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win837.pcapng -q' -WindowStyle Hidden -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win837-capture.log' -PassThru; Write-Output "PID=$($p.Id)"
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win837-vlc.log --extraintf=rc --rc-host=127.0.0.1:42894 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-win837-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=150 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-win837-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win837-received.ts}}" --sout-keep rtp://@:42892' -WindowStyle Hidden -PassThru; Write-Output "PID=$($p.Id)"
$env:Path='D:/mabs/local64/bin-video;'+$env:Path; $p=Start-Process 'D:/Code/MyCode/MediaTranscode/out/win837/out/build/x64-release/media_transcode_realtime_video_cli.exe' -ArgumentList '--media-id single-win837 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://127.0.0.1:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp "profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210" --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 42892 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win837.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win837-cli.log' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win837-cli-error.log' -PassThru; Write-Output "PID=$($p.Id)"
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://127.0.0.1:61020?rtcpport=61021&pkt_size=1200&localaddr=127.0.0.1" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://127.0.0.1:61022?rtcpport=61023&pkt_size=1200&localaddr=127.0.0.1"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win837-source1.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win837-source1.log' -PassThru; Write-Output "PID=$($p.Id)"; $p.WaitForExit(); Write-Output "EXIT=$($p.ExitCode)"
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://127.0.0.1:61020?rtcpport=61021&pkt_size=1200&localaddr=127.0.0.1" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://127.0.0.1:61022?rtcpport=61023&pkt_size=1200&localaddr=127.0.0.1"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win837-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win837-source2.log' -PassThru; Write-Output "PID=$($p.Id)"; $p.WaitForExit(); Write-Output "EXIT=$($p.ExitCode)"
~~~

~~~powershell
& 'D:/mabs/local64/bin-video/ffmpeg.exe' -nostdin -v error -xerror -err_detect explode -threads 6 -i $segment -map "0:${kind}:0" -filter_threads 2 -f null NUL
& 'D:/mabs/local64/bin-video/ffmpeg.exe' -nostdin -v error -xerror -err_detect explode -f h264 -i $singleAU -f null NUL
~~~


本轮已删除 94 项抓包、音视频、原生快照及日志等临时产物，并删除隔离构建树。复查本轮文件残留 0。
