# WIN821 动态多输出自动驻留预算对照

使用同一源码和 RK820 控制序列。单源 H.264 720p30 输入，HEVC/H.264 1080p25 CBR 6 Mbps、50 Mbps 共享出口，省略可选的部署驻留上限。

~~~powershell
& 'D:/Wireshark/dumpcap.exe' -i '\Device\NPF_Loopback' -q -f 'udp portrange 62120-62127' -a duration:240 -w 'D:/Code/MyCode/MediaTranscode/out/acceptance/dynamic-win821.pcapng'
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win821-0-vlc.log --extraintf=rc --rc-host=127.0.0.1:63120 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-win821-0-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win821-0-received.ts}}" --sout-keep rtp://@127.0.0.1:62120' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win821-1-vlc.log --extraintf=rc --rc-host=127.0.0.1:63122 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-win821-1-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win821-1-received.ts}}" --sout-keep rtp://@127.0.0.1:62122' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win821-2-vlc.log --extraintf=rc --rc-host=127.0.0.1:63124 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-win821-2-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win821-2-received.ts}}" --sout-keep rtp://@127.0.0.1:62124' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win821-3-vlc.log --extraintf=rc --rc-host=127.0.0.1:63126 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-win821-3-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win821-3-received.ts}}" --sout-keep rtp://@127.0.0.1:62126' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
$env:Path='D:/mabs/local64/bin-video;'+$env:Path; & 'D:/Code/MyCode/MediaTranscode/out/win821/out/build/x64-release/media_transcode_realtime_video_cli.exe' --media-id dynamic-win821 --egress-capacity-bps 50000000 --input-type rtp --output-layout mpegts --output-transport rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:60620 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --rtp-host 127.0.0.1 --rtp-port 62120 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/dynamic-win821.sdp --video-codec hevc --rc cbr --width 1920 --height 1080 --fps 25 --bitrate 6000 --gop 50 --no-audio > 'D:/Code/MyCode/MediaTranscode/out/acceptance/dynamic-win821-cli.log' 2>&1; exit $LASTEXITCODE
& 'D:/mabs/local64/bin-video/ffmpeg.exe' -hide_banner -nostdin -re -i 'D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4' -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 'rtp://127.0.0.1:60620?rtcpport=60621&pkt_size=1200' > 'D:/Code/MyCode/MediaTranscode/out/acceptance/dynamic-win821-source.log' 2>&1; exit $LASTEXITCODE
add --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 62122 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/dynamic-win821-add.sdp --video-codec hevc --rc cbr --width 1920 --height 1080 --fps 25 --bitrate 6000 --gop 50
add --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 62124 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/dynamic-win821-third.sdp --video-codec h264 --rc cbr --width 1920 --height 1080 --fps 25 --bitrate 6000 --gop 50
remove 1
remove 2
remove 3
add --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 62126 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/dynamic-win821-readd.sdp --video-codec hevc --rc cbr --width 1920 --height 1080 --fps 25 --bitrate 6000 --gop 50
~~~

## 实测结果

前三路进入运行态。第三路启动约 1.4 秒后，第一路收到 shared datagram service cannot meet immutable deadline。共享仲裁器的下一次可服务时刻已越过该包的截止时间。控制端随后发出 remove 1，未获得正常退役结果，其余控制步骤未执行。第四路接收 0 字节。已发送样本中观察到 80 ms 和 1047.99872 ms 的预算，失败包的原始预算尚未确定。拒绝发生时该发送器 deadline_misses 为 0。

VLC 前三路分别录到 1594、1720、1407 帧，覆盖 63.72、68.75、56.20 秒，均为 1080p25。三张 VLC 原生快照均有画面。33 个至少约 200 ms 的低运动区间均与原片对应，未确认额外冻结。三路均有局部 PTS 回退，未见 VLC 迟显日志。第四路无画面证据。

抓包 100106 包，捕获丢包 0，三路 RTP 序号连续。50 Mbps 软件抓包服务曲线的最大超额为 1356 B，等于最大 IP 包。CLI 整机平均 CPU 0.956%，峰值内存 245952512 B。FFmpeg 退出 0，CLI 在源结束后无进展超时退出 1。动态全序列未通过。
