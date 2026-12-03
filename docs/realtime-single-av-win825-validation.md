# WIN825 重采样器所有权改动后的实时单源回归

2026-12-03 T-ROG。复用已构建的 Release 工作树 ecfed823 与本轮 AudioResampleNode、AudioResampleSwrSession 的四个文件改动。输入为连续 120 秒 H.264 1280×720p30 和 AAC 44.1 kHz 双声道，输出为 MPEG-TS/RTP，H.264 3840×2160p30 VBR 目标 8 Mb/s、最高 12 Mb/s，AAC 双声道 CBR 目标 192 kb/s。初次起流成功，整链路停流门禁失败。

## 实际命令

~~~powershell
$p=Start-Process -FilePath 'D:/Wireshark/dumpcap.exe' -ArgumentList '-i "\Device\NPF_Loopback" -f "udp and (dst port 42872 or dst portrange 61020-61023)" -a duration:155 -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win825.pcapng -q' -WindowStyle Hidden -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win825-capture.log' -PassThru
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win825-vlc.log --extraintf=rc --rc-host=127.0.0.1:42874 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-win825-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win825-received.ts}}" --sout-keep rtp://@:42872' -WindowStyle Hidden -PassThru
$env:Path='D:/mabs/local64/bin-video;'+$env:Path; $p=Start-Process 'D:/Code/MyCode/MediaTranscode/out/win825/out/build/x64-release/media_transcode_realtime_video_cli.exe' -ArgumentList '--media-id single-win825 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://127.0.0.1:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp "profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210" --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 42872 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win825.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win825-cli.log' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win825-cli-error.log' -PassThru
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://127.0.0.1:61020?rtcpport=61021&pkt_size=1200&localaddr=127.0.0.1" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://127.0.0.1:61022?rtcpport=61023&pkt_size=1200&localaddr=127.0.0.1"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win825-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win825-source2.log' -PassThru
$p=Start-Process 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance -I dummy --ignore-config --no-media-library --vout=dummy --avcodec-hw=none --no-audio --video-filter=scene --scene-format=png --scene-ratio=1 --scene-width=480 --scene-replace --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-win825-verify-60 --start-time=60 --stop-time=62 --play-and-exit file:///D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win825-received.ts' -WindowStyle Hidden -Wait -PassThru; $p.ExitCode;Get-ChildItem out/acceptance/*win825*.png
~~~

## 首帧、首包及退出

- CLI PID 6344，源 PID 28628，VLC PID 9744，dumpcap PID 25796。09:42:07.204 第一代音视频时钟锁定，07.305 CUDA 首帧，07.335 首个解码音频帧含 1024 个采样，07.338 首个有效 AAC 包（3 个已提交帧，1 个 priming 包），07.469 输出进入 running。与 WIN823 相同。
- 源自然退出 0，CLI 自然退出 1。原错误为 `NotInitialized: realtime runtime made no progress before timeout`。未见 terminal_received、codec_drained 或 frame_channel_closed。FFmpeg AAC 编码器关闭时报告 `2 frames left in the queue on closing`。最后已提交编码包的区间为 [5287936,5288960)/44100。没有持续 A/V 漂移遥测结论。
- CLI 平均整机 CPU 1.172123%，峰值 3.361345%，峰值工作集 304590848 B，结束工作集 286789632 B。有效负载分配、释放各 97010 次。

## 网卡、录像与卡顿

- 回环驱动报告 211365 包，丢包 0。两路输入视频、音频分别收到 106671、5229 个 RTP 数据报，各有同 SSRC 的 BYE；各自序号连续。输出 99415 个 RTP 包序号也连续，重建 121067112 B TS。
- 线端 AAC 5135 包，PTS −0.002989 至 119.208256 秒，严格解码成功。VLC 录像 120470964 B，AAC 有 5127 包，最后 PTS 119.350756 秒，严格解码报 `Input buffer exhausted before END element found`。前 5126 个 ADTS 帧与线端逐字节相同，末帧是线上 607 B 的前 170 B。
- VLC 现场有一次迟显 46 ms。现场 RC 返回快照成功，但无 PNG 且统计计数均为 0。离线 60–62 秒 VLC 原生快照实际生成 PNG，画面可见战斗角色和绿色法阵。
- 线端 H.264 共 3578 包，PTS −0.005000 至 119.228333 秒，严格解码报 `error while decoding MB 100 89, bytestream -9` 和 `corrupt decoded frame`。VLC 录像 3571 帧，PTS 0.400000 至 119.323267 秒，严格解码退出 0，null 复用器另报两次 DTS 非单调。将录像与原片逐帧缩为 64×36 灰度，连续至少六帧间隔且相邻帧平均亮度差不超过 1/255 的 84 段均对应原片低运动区间，原片平均差范围 0.082–0.762/255。已覆盖区间未检出新增持续 200 ms 的冻结。录像末帧匹配到原片索引 3570，原片最后 29 帧未被录像覆盖。
本轮 11 个临时产物和独立工作树已清理，原片保留。
