# WIN822 动态多输出自动驻留预算对照

隔离工作树基点 907bf269，叠加发送节点和共享仲裁器的失败诊断改动。输入为连续 120 秒 H.264 1280×720p30 RTP，输出依次 HEVC、HEVC、H.264、HEVC，全部 1920×1080p25 CBR 6 Mbps MPEG-TS/RTP。共享出口 50 Mbps，无音频，无显式部署驻留上限。Release 全量构建退出 0。

## 控制及首次失败

|动作|实际状态确认时间（本机）|
|---|---|
|初始 HEVC 运行|16:49:45.100|
|增加 HEVC，ID 2 运行|16:50:42.922|
|增加 H.264，ID 3 运行|16:50:53.186|
|移除 ID 1 并确认 retired|16:51:02.762|
|移除 ID 2 并确认 retired|16:51:12.241|
|移除 ID 3 并确认 retired|16:51:16.727|
|重新增加 HEVC，ID 4 运行|16:51:24.186|

完整控制序列成功，三个退役后再增加第四路也确实产生媒体。初始输出到第二路运行间隔 57.822 秒，包含启动、控制和工具调度时间。WIN821 的 shared datagram service cannot meet immutable deadline 本轮未触发；四路发送摘要 deadline_misses 均为 0。单次通过不证明该间歇缺陷已消除。

FFmpeg PID 27312 自然发完 3600 帧，退出 0。首次失败为 16:51:48.987 第四路 state=failed，error=2 native=0 stage=3，原始错误 realtime runtime made no progress before timeout。1 ms 后 RawRtpInputNode 记录 Cancelled: RTP runtime receive was stopped。CLI PID 32976 自行退出 1。尾部停源自动结束的完整验收仍未通过。

## 线端与播放

抓包 PID 22696，回环抓到 79321 个包，抓包丢弃 0。四个端口分别收到 41649、15217、11438、10978 个 RTP PT33 包，四路序号跨回绕连续。按抓包纳秒时间戳，以 IP 总长度计字节，对 50 Mbps 服务曲线逐包计入流量，最大超额 1356 B，等于最大 IP 包。此为本机回环捕获的时间边界。

|输出 / VLC PID|接收字节|解码帧 / 秒|相邻帧 PTS 最小 / 中位 / 最大（90 kHz）|VLC 实时迟显|
|---|---:|---|---|---|
|0 HEVC / 28276|50513156|1930 / 77.148833|−1800 / 3600 / 4780|1 次，21 ms|
|1 HEVC / 7392|18421368|705 / 28.144944|−2250 / 3600 / 5888|1 次，25 ms|
|2 H.264 / 33844|13767240|565 / 22.515911|−1530 / 3600 / 5124|无记录|
|3 HEVC / 26192|12984220|491 / 19.593056|−900 / 3600 / 4708|无记录|

原生快照均为 480×272，灰度范围分别为 1–236、4–248、0–241、2–240。各路分别有 9、3、4、3 个持续至少 5 个帧间隔的低运动区段。按 30→25 fps 采样对齐原片并用邻近内容细化，所有区段对应原片低运动，原片区间平均相邻亮度差各路最高为 0.045、0.041、0.046、0.047/255。未确认有效录制区间约 200 ms 以上的额外冻结。原片有重复画面，不能用单帧匹配确定绝对播放起点。本规格无音轨，A/V 漂移不适用。

CLI 内部 470 次 CPU 采样，整机口径平均 0.609631%、峰值 3.030303%（22 个逻辑处理器），初始/末次工作集 72724480/207392768 B，内部峰值 244838400 B。外部 54 个进程样本覆盖 54.51 秒，读到 OS 的进程生存期峰值 246665216 B，采样区间平均占整机 0.641%。终态 droppedBuffers=0、workerErrors=1，图负载预留/释放各 41315。此轮运行时间不足以证明长稳内存。

## 实际命令

抓包启动时通过 Start-Process 将 stderr 写至 dynamic-win822-capture.log；源和 CLI 均沿用以下参数。控制命令在 CLI 标准输入执行，每一步核对运行或退役状态后才推进。源完成后，逐一核对 VLC 的 PID/端口并通过 RC quit 落盘，向本轮 dumpcap 控制台发送 Ctrl+C。

~~~powershell
& 'D:/Wireshark/dumpcap.exe' -i '\Device\NPF_Loopback' -q -f 'udp portrange 62120-62127' -a duration:240 -w 'D:/Code/MyCode/MediaTranscode/out/acceptance/dynamic-win822.pcapng'
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win822-0-vlc.log --extraintf=rc --rc-host=127.0.0.1:63120 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-win822-0-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win822-0-received.ts}}" --sout-keep rtp://@127.0.0.1:62120' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win822-1-vlc.log --extraintf=rc --rc-host=127.0.0.1:63122 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-win822-1-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win822-1-received.ts}}" --sout-keep rtp://@127.0.0.1:62122' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win822-2-vlc.log --extraintf=rc --rc-host=127.0.0.1:63124 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-win822-2-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win822-2-received.ts}}" --sout-keep rtp://@127.0.0.1:62124' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win822-3-vlc.log --extraintf=rc --rc-host=127.0.0.1:63126 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-win822-3-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win822-3-received.ts}}" --sout-keep rtp://@127.0.0.1:62126' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
$env:Path='D:/mabs/local64/bin-video;'+$env:Path; & 'D:/Code/MyCode/MediaTranscode/out/win822/out/build/x64-release/media_transcode_realtime_video_cli.exe' --media-id dynamic-win822 --egress-capacity-bps 50000000 --input-type rtp --output-layout mpegts --output-transport rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:60620 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --rtp-host 127.0.0.1 --rtp-port 62120 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/dynamic-win822.sdp --video-codec hevc --rc cbr --width 1920 --height 1080 --fps 25 --bitrate 6000 --gop 50 --no-audio > 'D:/Code/MyCode/MediaTranscode/out/acceptance/dynamic-win822-cli.log' 2>&1; exit $LASTEXITCODE
& 'D:/mabs/local64/bin-video/ffmpeg.exe' -hide_banner -nostdin -re -i 'D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4' -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 'rtp://127.0.0.1:60620?rtcpport=60621&pkt_size=1200' > 'D:/Code/MyCode/MediaTranscode/out/acceptance/dynamic-win822-source.log' 2>&1; exit $LASTEXITCODE
add --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 62122 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/dynamic-win822-add.sdp --video-codec hevc --rc cbr --width 1920 --height 1080 --fps 25 --bitrate 6000 --gop 50
add --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 62124 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/dynamic-win822-third.sdp --video-codec h264 --rc cbr --width 1920 --height 1080 --fps 25 --bitrate 6000 --gop 50
remove 1
remove 2
remove 3
add --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 62126 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/dynamic-win822-readd.sdp --video-codec hevc --rc cbr --width 1920 --height 1080 --fps 25 --bitrate 6000 --gop 50
~~~

每路录像使用以下离线 VLC 命令，I 依次为 0、1、2、3。帧对照用 FFmpeg 解码原片与录像到 48×27 灰度，ffprobe 读取解码帧的 best_effort_timestamp。诊断抓包、SDP、录像、快照和日志仅在本轮临时保留。

~~~text
D:/VideoLAN/VLC/vlc.exe --no-one-instance -I dummy --ignore-config --no-media-library --vout=dummy --avcodec-hw=none --no-audio --video-filter=scene --scene-format=png --scene-ratio=1 --scene-width=480 --scene-replace --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-win822-verify-I --start-time=2 --stop-time=5 --play-and-exit file:///D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win822-I-received.ts
D:/mabs/local64/bin-video/ffmpeg.exe -v error -threads 4 -i FILE -an -vf scale=48:27:flags=area,format=gray -fps_mode passthrough -f rawvideo -
D:/mabs/local64/bin-video/ffprobe.exe -v error -select_streams v:0 -show_entries frame=best_effort_timestamp -of csv=p=0 FILE
~~~
