# RKMPP 8b49513c 发布及摄像机验证

2026-12-15，.229 SDK 为 /home/tang/packages/media-transcode-beta-rkmpp-8b49513c-20261215，便携归档 dist/media-transcode-beta-rkmpp-8b49513c-20261215-portable-aarch64.tar.gz，SHA-256 746c2c0f5ec2dcb2d9a2e991ac35fab84434220e2e8395607e80e028e0596805。SDK 和两台设备的便携清单验证通过。4 个程序、75 个运行库。首次打包缺 CMAKE_C_COMPILER，经 mtenv on 指定 GCC 12.4 后重新配置，Ninja 无需重新编译核心。MPP 提示 client 12 driver is not ready。使用 /home/tang/mt-camera-309132b9/build，归档源码 309132b9 与 master 8b49513c 仅验证文档不同，源码及工具文件集合 SHA-256 ac3ca038a5545260c31906fd13afd25b68fe01adeb92952af7a60003710bc087。FFmpeg /home/tang/ffmpeg-rkmpp-bfe755c0。使用仓库 package_media_transcode_beta.sh 和 SDK package_portable.sh。

摄像机 34020000001320000071_34020000001320000071，H.264 720p25，PT 96，90 kHz。按 .232 startSendRtp / stopSendRtp，UDP 裸 RTP，供源 120 秒，停源后调用方 SIGINT。纯视频无 A/V 漂移。轮次 n，接口 i=0/1/2 对应 .229 eth0、.232 wlan0、.232 lo，id=mt8b-n-i，SSRC=8150000+10n+i。p=61982+2i，q=42992+2i，RC=63382+2i。目的 192.168.96.122，回环 127.0.0.1。.229 使用 SDK dist 下便携目录，.232 使用同归档独立解包。命令模板如下。

~~~bash
/home/tang/packages/media-transcode-beta-rkmpp-8b49513c-20261215/dist/media-transcode-beta-rkmpp-8b49513c-20261215-portable-aarch64/bin/media_transcode_realtime_video_cli --media-id $id --input-type rtp --video-rtp-url rtp://$ip:$p --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 60000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-codec $codec --width $w --height $h --fps 30 --rc cbr --bitrate 6000 --gop 60 --no-audio --output-layout mpegts --output-transport rtp --rtp-host $host --rtp-port $q --egress-capacity-bps 50000000 --sdp /tmp/mt8b49513c-20261215/$id/out.sdp
bin/realtime_beta_c $id $ip $p h264 96 90000 $host $q $codec $w $h 30 1 60 cbr 6000000 50000000
D:/VideoLAN/VLC/vlc.exe --intf=qt --no-one-instance --extraintf=rc --rc-quiet --rc-host=127.0.0.1:63382 --snapshot-format=png --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=mt8b-1-0- rtp://@192.168.96.122:42992
runuser -u user -- env DISPLAY=:0 XAUTHORITY=/run/user/1002/gdm/Xauthority XDG_RUNTIME_DIR=/run/user/1002 DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1002/bus /usr/bin/vlc --intf=qt --no-one-instance --extraintf=oldrc --rc-fake-tty --no-qt-privacy-ask --rc-host=127.0.0.1:63386 --snapshot-format=png --snapshot-path=/tmp/mt8b49513c-20261215/mt8b-1-2/snap --snapshot-prefix=mt8b-1-2- rtp://@127.0.0.1:42996
tcpdump -ni any -s 0 -B 12288 -w wire udp dst port $q or udp dst port $p
/usr/bin/ffprobe -v error -threads 2 -select_streams v:0 -count_frames -show_entries stream=codec_name,width,height,nb_read_frames -of csv=p=0 video.ts
~~~

VLC 示例按 id、RC、目的端口替换。离线对发端抓包检查 RTP 序号、188 字节边界、PID 257 连续计数和 PES 起点间隔，再提取 TS 解码。快照哈希用于检查画面变化，不能证明全程流畅。
