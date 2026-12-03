# RK831 修订可移植归档四源实流复验

## 目标机包身份

2026-12-03 10:24:25 +08:00，在目标机 192.168.130.229 对首版现存文件执行以下只读检查。

~~~bash
cd /home/tang/packages/media-transcode-beta-rkmpp-58412733-20261203/dist
sha256sum -c *.sha256
stat -c '%s %y %n' *.tar.gz
~~~

清单验证退出 0。该目录的 media-transcode-beta-rkmpp-58412733-20261203-portable-aarch64.tar.gz 实际为 34456478 B，修改时间为 2026-12-03 10:12:11 +08:00，SHA-256 为 a5a1c0287a4df20a44dc3f79ae6cbe593d699ca88d42102030c0eeaa6576d10b。历史部署记录在相同目录名下记录了 68995966 B、3fa92d17260e46d9f6ab45e1f1a9adf7957e7459d19388f6cf9fda6e48e54e51。两份归档的身份不同，历史实流结论随各自已核验的产物保留。

本轮将从单独修订目录 -r3 的归档解包实测。启动实流前须核实归档身份与包内文件清单。

## r3 解包与实流命令

归档位于 /home/tang/packages/media-transcode-beta-rkmpp-58412733-20261203-r3/dist/media-transcode-beta-rkmpp-58412733-20261203-r3-portable-aarch64.tar.gz，SHA-256 为 fce4305a40873d02a412caea855d24cacca9a8ff56c01103fe068f3a850c5076。解包测试目录为项目 out/acceptance/rk831。沿用 RK808 四源原规格。

~~~text
D:/Wireshark/dumpcap.exe -i '\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}' -s 0 -f "udp and dst host 192.168.96.122 and dst port 42878" -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk831-recv.pcapng -a duration:900
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk831-vlc.log --extraintf=rc --rc-host=127.0.0.1:42880 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk831-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk831-received.ts}}" --sout-keep rtp://@:42878' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200' >s0.out 2>s0.log & s0=$!
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200' >s1.out 2>s1.log & s1=$!
env -u LD_LIBRARY_PATH -u LD_PRELOAD -u LD_AUDIT "$PWD/$bundle/bin/media_transcode_realtime_video_cli" --media-id composition-rk831 --inputs '--input-type rtp --input-latency-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61030 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 150 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61040 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 200 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp '"'"'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210'"'"'' --inputs '--input-type rtp --input-latency-ms 250 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61050 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --preparation-storage-limit-bytes 2147483648 --grid fixed --audio-source 2 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42878 --sdp output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 <control >cli.log 2>cli-error.log & cli=$!
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk831-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk831-source2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk831-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk831-source3.log' -PassThru; Write-Output "SOURCE3_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE3_EXIT=$($p.ExitCode)"; exit $p.ExitCode
~~~

## r3 单轮结果

四个 FFmpeg 源 PID 为 3597025、3597026、6028、30348，均自然退出 0。CLI PID 3597034 在停源后继续输出，核对 /proc/3597034/exe 后发送 SIGINT，记录 caller_stop，退出 0。21 个映射库位于本次解包的 lib/ 内。整机 8 核平均进程 CPU 18.421758%，峰值 33.668342%，峰值 RSS 86847488 B；workerErrors、stalledIntervals、droppedBuffers、deadline_misses 均为 0，编码包推入及弹出各 48314。

VLC PID 13832。接收抓包 120888 包、捕获丢弃 0，Ctrl+C 收尾。VLC 录像 145911688 B，H.264 3840×2160p30 时长 143.840967 秒，AAC 44100 Hz 双声道 143.864778 秒。严格解码退出 0，null 封装器打印非单调 DTS。VLC 日志一次迟显 45 ms。VLC scene 原生快照在 20 秒处逐格亮度标准差 14.15/14.13/14.06/14.05，126 秒处四格均为全黑。−60 dB 持续 1 秒静音检测结果为 119.145737–143.864785 秒。本轮保留首轮及全失源结果，双轮重入在最终 r4 包单独进行。

~~~text
env -u LD_LIBRARY_PATH -u LD_PRELOAD -u LD_AUDIT python3 "$bundle/tools/packaging/package_portable.py" --check "$bundle"
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -v error -xerror -err_detect explode -threads 8 -filter_threads 2 -i composition-rk831-received.ts -map 0:v:0 -map 0:a:0 -f null -
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -i composition-rk831-received.ts -vn -af silencedetect=noise=-60dB:d=1 -f null -
D:/VideoLAN/VLC/vlc.exe --no-one-instance -I dummy --ignore-config --no-media-library --vout=dummy --avcodec-hw=none --no-audio --video-filter=scene --scene-format=png --scene-ratio=1 --scene-width=480 --scene-replace --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-rk831-verify-S --start-time=S --stop-time=E --play-and-exit file:///D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk831-received.ts
~~~

VLC 离线 S/E 分别为 20/23、126/129，仅禁用离线解码的硬件加速。

网卡 RTP SSRC 1043547841。120888 个数据包的先后序号连续，TS 同步字全部有效，共 146437900 B，线端严格音视频解码退出 0。VLC 录像共 4318 帧，第 3577 帧至结尾持续全黑。活动段按原片 64×36 灰度图逐格对齐，四格偏移 +37/+30/+23/+23 帧。在帧间平均变化 ≤0.25/255 且连续至少 6 帧间隔的区段内，逐格匹配 29/32/30/31 段，原片最大平均帧差 0.234/255，未发现额外冻结。第一、二格各有一段落在原片尾端以外。

本机本轮抓包、录像、线端提取媒体、快照和日志均已逐项清理；目标机本轮项目内测试目录已核实绝对路径并清除。正式归档保留。
