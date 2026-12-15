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

### mt8b-1-0 CLI eth0 RTP H264 720p25 转 MPEG-TS/RTP h264 640×360 30fps 6Mbps CBR

诊断，未计通过。供源 120.108 秒。PID 1392380、cap 1392440、log 1392517，VLC 33276，离线解码 1404579。调用方停止 true，退出 0。CPU 整机 3.767%，RSS 起末峰 1875968/29708288/29708288 字节。

输入净缺 0，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 3064.4 300.0 3032.92 3032.92。出口 67165 包，视频跨度 119.853 秒，最大 RTP 1328 字节，最大 PES 间隔 3032.91 ms。缺号/结构异常/视频 CC 跳变 121/0/15，抓包丢弃 0。遇阻/过期/迟交/刷新 66/121/4/3。解码 h264,640,360,3251，错误日志 0 行。VLC 快照 5D8DE41EF3、3D67652B4F、665BEEE662。

### mt8b-1-1 CLI wlan0 RTP H264 720p25 转 MPEG-TS/RTP h264 640×360 30fps 6Mbps CBR

诊断，未计通过。供源 120.107 秒。PID 3998126、cap 3998128、log 3998136，VLC 33052，离线解码 4011198。调用方停止 true，退出 0。CPU 整机 1.806%，RSS 起末峰 2666496/29929472/29929472 字节。

输入净缺 0，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 3064.01 300.0 3037.01 3037.01。出口 67240 包，视频跨度 119.883 秒，最大 RTP 1328 字节，最大 PES 间隔 3038.35 ms。缺号/结构异常/视频 CC 跳变 173/0/16，抓包丢弃 0。遇阻/过期/迟交/刷新 67/173/4/12。解码 h264,640,360,3288，错误日志 19 行。VLC 快照 D2E53D1035、A32B94970B、C84745BD54。

### mt8b-1-2 CLI lo RTP H264 720p25 转 MPEG-TS/RTP h264 640×360 30fps 6Mbps CBR

诊断，未计通过。供源 120.105 秒。PID 3998237、vlc 3998239、cap 3998283、log 3998284，VLC 见前，离线解码 4012193。调用方停止 true，退出 0。CPU 整机 1.501%，RSS 起末峰 286720/29949952/29949952 字节。

输入净缺 0，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 3063.65 300.0 3038.7 3038.7。出口 9416 包，视频跨度 119.879 秒，最大 RTP 25580 字节，最大 PES 间隔 3039.56 ms。缺号/结构异常/视频 CC 跳变 0/0/0，抓包丢弃 0。遇阻/过期/迟交/刷新 68/0/1/0。解码 h264,640,360,3279，错误日志 0 行。VLC 快照 cfac1cc0d3、513ff403f1、2f9596e484，截断 1 次。

### mt8b-2-0 CLI eth0 RTP H264 720p25 转 MPEG-TS/RTP hevc 640×360 30fps 6Mbps CBR

诊断，未计通过。供源 120.105 秒。PID 1406007、cap 1406024、log 1406094，VLC 30476，离线解码 1413484。调用方停止 true，退出 0。CPU 整机 4.022%，RSS 起末峰 1880064/28872704/28872704 字节。

输入净缺 5，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 640.42 1066.67 1085.85 1066.67。出口 66002 包，视频跨度 119.25 秒，最大 RTP 1328 字节，最大 PES 间隔 1066.56 ms。缺号/结构异常/视频 CC 跳变 66/0/8，抓包丢弃 0。遇阻/过期/迟交/刷新 66/66/2/6。解码 hevc,640,360,3299，错误日志 0 行。VLC 快照 C3178AAFD0、4F947498EE、2230D7499A。

### mt8b-2-1 CLI wlan0 RTP H264 720p25 转 MPEG-TS/RTP hevc 640×360 30fps 6Mbps CBR

诊断，未计通过。供源 120.105 秒。PID 4014272、cap 4014296、log 4014333，VLC 33024，离线解码 4027033。调用方停止 true，退出 0。CPU 整机 1.886%，RSS 起末峰 4096/29372416/29372416 字节。

输入净缺 0，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 742.65 33.33 702.08 594.49。出口 68381 包，视频跨度 119.847 秒，最大 RTP 1328 字节，最大 PES 间隔 861.19 ms。缺号/结构异常/视频 CC 跳变 294/0/9，抓包丢弃 0。遇阻/过期/迟交/刷新 66/295/0/9。解码 hevc,640,360,3388，错误日志 1 行。VLC 快照 FA1BA86B03、3D55E589A2、AE5E27C56B。

### mt8b-2-2 CLI lo RTP H264 720p25 转 MPEG-TS/RTP hevc 640×360 30fps 6Mbps CBR

诊断，未计通过。供源 120.106 秒。PID 4014113、vlc 4014152、cap 4014363、log 4014366，VLC 见前，离线解码 4028706。调用方停止 true，退出 0。CPU 整机 1.493%，RSS 起末峰 4096/29691904/29691904 字节。

输入净缺 0，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 742.42 33.33 707.44 594.28。出口 9700 包，视频跨度 119.847 秒，最大 RTP 25580 字节，最大 PES 间隔 594.39 ms。缺号/结构异常/视频 CC 跳变 0/0/0，抓包丢弃 0。遇阻/过期/迟交/刷新 68/0/0/0。解码 hevc,640,360,3411，错误日志 0 行。VLC 快照 ，截断 1 次。

### mt8b-3-0 CLI eth0 RTP H264 720p25 转 MPEG-TS/RTP h264 1280×720 30fps 6Mbps CBR

诊断，未计通过。供源 120.108 秒。PID 1414037、cap 1414052、log 1414134，VLC 32452，离线解码 1421769。调用方停止 true，退出 0。CPU 整机 3.98%，RSS 起末峰 1609728/29638656/29638656 字节。

输入净缺 27，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 216.13 1333.33 1083.76 1323.61。出口 70675 包，视频跨度 119.785 秒，最大 RTP 1328 字节，最大 PES 间隔 1323.64 ms。缺号/结构异常/视频 CC 跳变 0/0/0，抓包丢弃 0。遇阻/过期/迟交/刷新 66/0/0/0。解码 h264,1280,720,3430，错误日志 0 行。VLC 快照 085B377499、CC640066A3、62300792EA。

### mt8b-3-1 CLI wlan0 RTP H264 720p25 转 MPEG-TS/RTP h264 1280×720 30fps 6Mbps CBR

诊断，未计通过。供源 120.108 秒。PID 4029235、cap 4029272、log 4029417，VLC 13080，离线解码 4042617。调用方停止 true，退出 0。CPU 整机 1.742%，RSS 起末峰 262144/30949376/30949376 字节。

输入净缺 0，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 231.21 366.67 117.47 336.27。出口 71982 包，视频跨度 119.87 秒，最大 RTP 1328 字节，最大 PES 间隔 315.74 ms。缺号/结构异常/视频 CC 跳变 7/0/1，抓包丢弃 0。遇阻/过期/迟交/刷新 67/7/0/1。解码 h264,1280,720,3460，错误日志 2 行。VLC 快照 5929F0D044、0A6E2C9ADF、5B8D3260E1。

### mt8b-3-2 CLI lo RTP H264 720p25 转 MPEG-TS/RTP h264 1280×720 30fps 6Mbps CBR

诊断，未计通过。供源 120.106 秒。PID 4028817、vlc 4028819、cap 4029248、log 4029393，VLC 见前，离线解码 4044002。调用方停止 true，退出 0。CPU 整机 1.452%，RSS 起末峰 4096/30691328/30691328 字节。

输入净缺 0，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 231.04 366.67 119.64 338.56。出口 9755 包，视频跨度 119.872 秒，最大 RTP 25580 字节，最大 PES 间隔 338.71 ms。缺号/结构异常/视频 CC 跳变 0/0/0，抓包丢弃 0。遇阻/过期/迟交/刷新 67/0/0/0。解码 h264,1280,720,3478，错误日志 0 行。VLC 快照 ，截断 1 次。

### mt8b-4-0 CLI eth0 RTP H264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

诊断，未计通过。供源 120.106 秒。PID 1425947、cap 1425953、log 1425962，VLC 17260，离线解码 1433367。调用方停止 true，退出 0。CPU 整机 4.143%，RSS 起末峰 1826816/29700096/29700096 字节。

输入净缺 1，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 312.75 1066.67 1153.59 1066.67。出口 74117 包，视频跨度 120.005 秒，最大 RTP 1328 字节，最大 PES 间隔 1066.68 ms。缺号/结构异常/视频 CC 跳变 0/0/0，抓包丢弃 0。遇阻/过期/迟交/刷新 67/0/0/0。解码 hevc,1280,720,3494，错误日志 0 行。VLC 快照 3FE9E599A9、4CB6EFBAA8、5FE8AC4DE4。

### mt8b-4-1 CLI wlan0 RTP H264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

诊断，未计通过。供源 120.105 秒。PID 4050244、cap 4050246、log 4050350，VLC 16532，离线解码 4063261。调用方停止 true，退出 0。CPU 整机 1.844%，RSS 起末峰 4096/30240768/30240768 字节。

输入净缺 0，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 313.25 433.33 3.05 303.05。出口 74497 包，视频跨度 120.031 秒，最大 RTP 1328 字节，最大 PES 间隔 303.15 ms。缺号/结构异常/视频 CC 跳变 75/0/6，抓包丢弃 0。遇阻/过期/迟交/刷新 67/75/0/4。解码 hevc,1280,720,3529，错误日志 0 行。VLC 快照 02978EBA8C、3AECBBC70F、C2A10DDBA6。

### mt8b-4-2 CLI lo RTP H264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

诊断，未计通过。供源 120.102 秒。PID 4050098、vlc 4050100、cap 4050526、log 4050682，VLC 见前，离线解码 4064637。调用方停止 true，退出 0。CPU 整机 1.484%，RSS 起末峰 4096/30240768/30240768 字节。

输入净缺 0，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 313.01 433.33 2.08 302.08。出口 9912 包，视频跨度 120.025 秒，最大 RTP 25580 字节，最大 PES 间隔 302.08 ms。缺号/结构异常/视频 CC 跳变 0/0/0，抓包丢弃 0。遇阻/过期/迟交/刷新 67/0/0/0。解码 hevc,1280,720,3526，错误日志 0 行。VLC 快照 75a1659436、d14af1d01d、8a94995d1d，截断 1 次。

### mt8b-5-0 CLI eth0 RTP H264 720p25 转 MPEG-TS/RTP h264 1920×1080 30fps 6Mbps CBR

诊断，未计通过。供源 120.106 秒。PID 1438387、cap 1438407、log 1438498，VLC 22780，离线解码 1445942。调用方停止 true，退出 0。CPU 整机 4.131%，RSS 起末峰 741376/30449664/30449664 字节。

输入净缺 3，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 199.18 500.0 44.17 500.0。出口 74549 包，视频跨度 120.046 秒，最大 RTP 1328 字节，最大 PES 间隔 499.93 ms。缺号/结构异常/视频 CC 跳变 0/0/0，抓包丢弃 0。遇阻/过期/迟交/刷新 67/0/0/0。解码 h264,1920,1080,3509，错误日志 0 行。VLC 快照 AB782A3310、AB1AB1984F、181B1A1243。

### mt8b-5-1 CLI wlan0 RTP H264 720p25 转 MPEG-TS/RTP h264 1920×1080 30fps 6Mbps CBR

诊断，未计通过。供源 120.106 秒。PID 4072603、cap 4072624、log 4072678，VLC 31208，离线解码 4086165。调用方停止 true，退出 0。CPU 整机 1.552%，RSS 起末峰 286720/30154752/30154752 字节。

输入净缺 0，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 202.5 500.0 45.12 500.0。出口 74079 包，视频跨度 120.056 秒，最大 RTP 1328 字节，最大 PES 间隔 500.21 ms。缺号/结构异常/视频 CC 跳变 32/0/3，抓包丢弃 0。遇阻/过期/迟交/刷新 68/32/0/3。解码 h264,1920,1080,3508，错误日志 2 行。VLC 快照 D176C88E8B、0A781629A5、CA1B90DF7B。

### mt8b-5-2 CLI lo RTP H264 720p25 转 MPEG-TS/RTP h264 1920×1080 30fps 6Mbps CBR

诊断，未计通过。供源 120.106 秒。PID 4072818、vlc 4072820、cap 4072841、log 4072984，VLC 见前，离线解码 4087549。调用方停止 true，退出 0。CPU 整机 1.319%，RSS 起末峰 573440/29757440/29757440 字节。

输入净缺 0，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 202.59 500.0 45.64 500.0。出口 9553 包，视频跨度 120.05 秒，最大 RTP 25580 字节，最大 PES 间隔 500.13 ms。缺号/结构异常/视频 CC 跳变 0/0/0，抓包丢弃 0。遇阻/过期/迟交/刷新 68/0/0/0。解码 h264,1920,1080,3511，错误日志 0 行。VLC 快照 ，截断 1 次。
