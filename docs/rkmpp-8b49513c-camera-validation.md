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

输入净缺 0，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 3064.4 300.0 3032.92 3032.92。出口 67165 包，视频跨度 119.853 秒，最大 RTP 1328 字节，最大 PES 间隔 3032.91 ms。缺号/结构异常/视频 CC 跳变 121/0/15，抓包丢弃 0。遇阻/过期/迟交/刷新 未核实/121/4/3。解码 h264,640,360,3251，错误日志 0 行。VLC 快照 5D8DE41EF3、3D67652B4F、665BEEE662。

### mt8b-1-1 CLI wlan0 RTP H264 720p25 转 MPEG-TS/RTP h264 640×360 30fps 6Mbps CBR

诊断，未计通过。供源 120.107 秒。PID 3998126、cap 3998128、log 3998136，VLC 33052，离线解码 4011198。调用方停止 true，退出 0。CPU 整机 1.806%，RSS 起末峰 2666496/29929472/29929472 字节。

输入净缺 0，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 3064.01 300.0 3037.01 3037.01。出口 67240 包，视频跨度 119.883 秒，最大 RTP 1328 字节，最大 PES 间隔 3038.35 ms。缺号/结构异常/视频 CC 跳变 173/0/16，抓包丢弃 0。遇阻/过期/迟交/刷新 未核实/173/4/12。解码 h264,640,360,3288，错误日志 19 行。VLC 快照 D2E53D1035、A32B94970B、C84745BD54。

### mt8b-1-2 CLI lo RTP H264 720p25 转 MPEG-TS/RTP h264 640×360 30fps 6Mbps CBR

诊断，未计通过。供源 120.105 秒。PID 3998237、vlc 3998239、cap 3998283、log 3998284，VLC 见前，离线解码 4012193。调用方停止 true，退出 0。CPU 整机 1.501%，RSS 起末峰 286720/29949952/29949952 字节。

输入净缺 0，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 3063.65 300.0 3038.7 3038.7。出口 9416 包，视频跨度 119.879 秒，最大 RTP 25580 字节，最大 PES 间隔 3039.56 ms。缺号/结构异常/视频 CC 跳变 0/0/0，抓包丢弃 0。遇阻/过期/迟交/刷新 未核实/0/1/0。解码 h264,640,360,3279，错误日志 0 行。VLC 快照 cfac1cc0d3、513ff403f1、2f9596e484，截断 1 次。

### mt8b-2-0 CLI eth0 RTP H264 720p25 转 MPEG-TS/RTP hevc 640×360 30fps 6Mbps CBR

诊断，未计通过。供源 120.105 秒。PID 1406007、cap 1406024、log 1406094，VLC 30476，离线解码 1413484。调用方停止 true，退出 0。CPU 整机 4.022%，RSS 起末峰 1880064/28872704/28872704 字节。

输入净缺 5，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 640.42 1066.67 1085.85 1066.67。出口 66002 包，视频跨度 119.25 秒，最大 RTP 1328 字节，最大 PES 间隔 1066.56 ms。缺号/结构异常/视频 CC 跳变 66/0/8，抓包丢弃 0。遇阻/过期/迟交/刷新 未核实/66/2/6。解码 hevc,640,360,3299，错误日志 0 行。VLC 快照 C3178AAFD0、4F947498EE、2230D7499A。

### mt8b-2-1 CLI wlan0 RTP H264 720p25 转 MPEG-TS/RTP hevc 640×360 30fps 6Mbps CBR

诊断，未计通过。供源 120.105 秒。PID 4014272、cap 4014296、log 4014333，VLC 33024，离线解码 4027033。调用方停止 true，退出 0。CPU 整机 1.886%，RSS 起末峰 4096/29372416/29372416 字节。

输入净缺 0，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 742.65 33.33 702.08 594.49。出口 68381 包，视频跨度 119.847 秒，最大 RTP 1328 字节，最大 PES 间隔 861.19 ms。缺号/结构异常/视频 CC 跳变 294/0/9，抓包丢弃 0。遇阻/过期/迟交/刷新 未核实/295/0/9。解码 hevc,640,360,3388，错误日志 1 行。VLC 快照 FA1BA86B03、3D55E589A2、AE5E27C56B。

### mt8b-2-2 CLI lo RTP H264 720p25 转 MPEG-TS/RTP hevc 640×360 30fps 6Mbps CBR

诊断，未计通过。供源 120.106 秒。PID 4014113、vlc 4014152、cap 4014363、log 4014366，VLC 见前，离线解码 4028706。调用方停止 true，退出 0。CPU 整机 1.493%，RSS 起末峰 4096/29691904/29691904 字节。

输入净缺 0，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 742.42 33.33 707.44 594.28。出口 9700 包，视频跨度 119.847 秒，最大 RTP 25580 字节，最大 PES 间隔 594.39 ms。缺号/结构异常/视频 CC 跳变 0/0/0，抓包丢弃 0。遇阻/过期/迟交/刷新 未核实/0/0/0。解码 hevc,640,360,3411，错误日志 0 行。VLC 快照 ，截断 1 次。

### mt8b-3-0 CLI eth0 RTP H264 720p25 转 MPEG-TS/RTP h264 1280×720 30fps 6Mbps CBR

诊断，未计通过。供源 120.108 秒。PID 1414037、cap 1414052、log 1414134，VLC 32452，离线解码 1421769。调用方停止 true，退出 0。CPU 整机 3.98%，RSS 起末峰 1609728/29638656/29638656 字节。

输入净缺 27，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 216.13 1333.33 1083.76 1323.61。出口 70675 包，视频跨度 119.785 秒，最大 RTP 1328 字节，最大 PES 间隔 1323.64 ms。缺号/结构异常/视频 CC 跳变 0/0/0，抓包丢弃 0。遇阻/过期/迟交/刷新 未核实/0/0/0。解码 h264,1280,720,3430，错误日志 0 行。VLC 快照 085B377499、CC640066A3、62300792EA。

### mt8b-3-1 CLI wlan0 RTP H264 720p25 转 MPEG-TS/RTP h264 1280×720 30fps 6Mbps CBR

诊断，未计通过。供源 120.108 秒。PID 4029235、cap 4029272、log 4029417，VLC 13080，离线解码 4042617。调用方停止 true，退出 0。CPU 整机 1.742%，RSS 起末峰 262144/30949376/30949376 字节。

输入净缺 0，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 231.21 366.67 117.47 336.27。出口 71982 包，视频跨度 119.87 秒，最大 RTP 1328 字节，最大 PES 间隔 315.74 ms。缺号/结构异常/视频 CC 跳变 7/0/1，抓包丢弃 0。遇阻/过期/迟交/刷新 未核实/7/0/1。解码 h264,1280,720,3460，错误日志 2 行。VLC 快照 5929F0D044、0A6E2C9ADF、5B8D3260E1。

### mt8b-3-2 CLI lo RTP H264 720p25 转 MPEG-TS/RTP h264 1280×720 30fps 6Mbps CBR

诊断，未计通过。供源 120.106 秒。PID 4028817、vlc 4028819、cap 4029248、log 4029393，VLC 见前，离线解码 4044002。调用方停止 true，退出 0。CPU 整机 1.452%，RSS 起末峰 4096/30691328/30691328 字节。

输入净缺 0，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 231.04 366.67 119.64 338.56。出口 9755 包，视频跨度 119.872 秒，最大 RTP 25580 字节，最大 PES 间隔 338.71 ms。缺号/结构异常/视频 CC 跳变 0/0/0，抓包丢弃 0。遇阻/过期/迟交/刷新 未核实/0/0/0。解码 h264,1280,720,3478，错误日志 0 行。VLC 快照 ，截断 1 次。

### mt8b-4-0 CLI eth0 RTP H264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

诊断，未计通过。供源 120.106 秒。PID 1425947、cap 1425953、log 1425962，VLC 17260，离线解码 1433367。调用方停止 true，退出 0。CPU 整机 4.143%，RSS 起末峰 1826816/29700096/29700096 字节。

输入净缺 1，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 312.75 1066.67 1153.59 1066.67。出口 74117 包，视频跨度 120.005 秒，最大 RTP 1328 字节，最大 PES 间隔 1066.68 ms。缺号/结构异常/视频 CC 跳变 0/0/0，抓包丢弃 0。遇阻/过期/迟交/刷新 未核实/0/0/0。解码 hevc,1280,720,3494，错误日志 0 行。VLC 快照 3FE9E599A9、4CB6EFBAA8、5FE8AC4DE4。

### mt8b-4-1 CLI wlan0 RTP H264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

诊断，未计通过。供源 120.105 秒。PID 4050244、cap 4050246、log 4050350，VLC 16532，离线解码 4063261。调用方停止 true，退出 0。CPU 整机 1.844%，RSS 起末峰 4096/30240768/30240768 字节。

输入净缺 0，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 313.25 433.33 3.05 303.05。出口 74497 包，视频跨度 120.031 秒，最大 RTP 1328 字节，最大 PES 间隔 303.15 ms。缺号/结构异常/视频 CC 跳变 75/0/6，抓包丢弃 0。遇阻/过期/迟交/刷新 未核实/75/0/4。解码 hevc,1280,720,3529，错误日志 0 行。VLC 快照 02978EBA8C、3AECBBC70F、C2A10DDBA6。

### mt8b-4-2 CLI lo RTP H264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

诊断，未计通过。供源 120.102 秒。PID 4050098、vlc 4050100、cap 4050526、log 4050682，VLC 见前，离线解码 4064637。调用方停止 true，退出 0。CPU 整机 1.484%，RSS 起末峰 4096/30240768/30240768 字节。

输入净缺 0，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 313.01 433.33 2.08 302.08。出口 9912 包，视频跨度 120.025 秒，最大 RTP 25580 字节，最大 PES 间隔 302.08 ms。缺号/结构异常/视频 CC 跳变 0/0/0，抓包丢弃 0。遇阻/过期/迟交/刷新 未核实/0/0/0。解码 hevc,1280,720,3526，错误日志 0 行。VLC 快照 75a1659436、d14af1d01d、8a94995d1d，截断 1 次。

### mt8b-5-0 CLI eth0 RTP H264 720p25 转 MPEG-TS/RTP h264 1920×1080 30fps 6Mbps CBR

诊断，未计通过。供源 120.106 秒。PID 1438387、cap 1438407、log 1438498，VLC 22780，离线解码 1445942。调用方停止 true，退出 0。CPU 整机 4.131%，RSS 起末峰 741376/30449664/30449664 字节。

输入净缺 3，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 199.18 500.0 44.17 500.0。出口 74549 包，视频跨度 120.046 秒，最大 RTP 1328 字节，最大 PES 间隔 499.93 ms。缺号/结构异常/视频 CC 跳变 0/0/0，抓包丢弃 0。遇阻/过期/迟交/刷新 未核实/0/0/0。解码 h264,1920,1080,3509，错误日志 0 行。VLC 快照 AB782A3310、AB1AB1984F、181B1A1243。

### mt8b-5-1 CLI wlan0 RTP H264 720p25 转 MPEG-TS/RTP h264 1920×1080 30fps 6Mbps CBR

诊断，未计通过。供源 120.106 秒。PID 4072603、cap 4072624、log 4072678，VLC 31208，离线解码 4086165。调用方停止 true，退出 0。CPU 整机 1.552%，RSS 起末峰 286720/30154752/30154752 字节。

输入净缺 0，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 202.5 500.0 45.12 500.0。出口 74079 包，视频跨度 120.056 秒，最大 RTP 1328 字节，最大 PES 间隔 500.21 ms。缺号/结构异常/视频 CC 跳变 32/0/3，抓包丢弃 0。遇阻/过期/迟交/刷新 未核实/32/0/3。解码 h264,1920,1080,3508，错误日志 2 行。VLC 快照 D176C88E8B、0A781629A5、CA1B90DF7B。

### mt8b-5-2 CLI lo RTP H264 720p25 转 MPEG-TS/RTP h264 1920×1080 30fps 6Mbps CBR

诊断，未计通过。供源 120.106 秒。PID 4072818、vlc 4072820、cap 4072841、log 4072984，VLC 见前，离线解码 4087549。调用方停止 true，退出 0。CPU 整机 1.319%，RSS 起末峰 573440/29757440/29757440 字节。

输入净缺 0，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 202.59 500.0 45.64 500.0。出口 9553 包，视频跨度 120.05 秒，最大 RTP 25580 字节，最大 PES 间隔 500.13 ms。缺号/结构异常/视频 CC 跳变 0/0/0，抓包丢弃 0。遇阻/过期/迟交/刷新 未核实/0/0/0。解码 h264,1920,1080,3511，错误日志 0 行。VLC 快照 ，截断 1 次。

### mt8b-6-0 CLI eth0 RTP H264 720p25 转 MPEG-TS/RTP hevc 1920×1080 30fps 6Mbps CBR

诊断，未计通过。供源 120.106 秒。PID 1450107、cap 1450110、log 1450114，VLC 18248，离线解码 1457982。调用方停止 true，退出 0。CPU 整机 4.071%，RSS 起末峰 737280/29618176/29618176 字节。

输入净缺 2，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 611.27 1033.33 834.99 1033.33。出口 74141 包，视频跨度 120.256 秒，最大 RTP 1328 字节，最大 PES 间隔 1033.29 ms。缺号/结构异常/视频 CC 跳变 0/0/0，抓包丢弃 0。遇阻/过期/迟交/刷新 未核实/0/0/0。解码 hevc,1920,1080,3477，错误日志 0 行。VLC 快照 9E1E1A5753、6C5CD2DDC6、9EFE967172。

### mt8b-6-1 CLI wlan0 RTP H264 720p25 转 MPEG-TS/RTP hevc 1920×1080 30fps 6Mbps CBR

诊断，未计通过。供源 120.106 秒。PID 4094284、cap 4094302、log 4094466，VLC 2772，离线解码 4108038。调用方停止 true，退出 0。CPU 整机 1.619%，RSS 起末峰 4096/30330880/30330880 字节。

输入净缺 0，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 604.76 433.33 43.83 433.33。出口 74546 包，视频跨度 120.255 秒，最大 RTP 1328 字节，最大 PES 间隔 461.69 ms。缺号/结构异常/视频 CC 跳变 84/0/4，抓包丢弃 0。遇阻/过期/迟交/刷新 未核实/84/0/4。解码 hevc,1920,1080,3512，错误日志 2 行。VLC 快照 946A49288E、58DB44B62B、34C84BE62B。

### mt8b-6-2 CLI lo RTP H264 720p25 转 MPEG-TS/RTP hevc 1920×1080 30fps 6Mbps CBR

诊断，未计通过。供源 120.106 秒。PID 4094462、vlc 4094464、cap 4094513、log 4094516，VLC 见前，离线解码 4109025。调用方停止 true，退出 0。CPU 整机 1.343%，RSS 起末峰 4096/30130176/30130176 字节。

输入净缺 0，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 604.61 433.33 39.11 433.33。出口 9761 包，视频跨度 120.303 秒，最大 RTP 25580 字节，最大 PES 间隔 433.32 ms。缺号/结构异常/视频 CC 跳变 0/0/0，抓包丢弃 0。遇阻/过期/迟交/刷新 未核实/0/0/0。解码 hevc,1920,1080,3519，错误日志 0 行。VLC 快照 b4b7b21486、8a5bf76b8f、6bfe5119ba，截断 1 次。

### mt8b-7-0 C eth0 RTP H264 720p25 转 MPEG-TS/RTP h264 640×360 30fps 6Mbps CBR

诊断，未计通过。供源 120.111 秒。PID 1465381、cap 1465383、log 1465386，VLC 3496，离线解码 1473025。调用方停止 true，退出 0。CPU 整机 4.087%，RSS 起末峰 1843200/27987968/27987968 字节。

输入净缺 5，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 244.67 700.0 711.24 700.0。出口 69679 包，视频跨度 120.003 秒，最大 RTP 1328 字节，最大 PES 间隔 699.89 ms。缺号/结构异常/视频 CC 跳变 194/0/16，抓包丢弃 0。遇阻/过期/迟交/刷新 未核实/194/10/10。解码 h264,640,360,3396，错误日志 0 行。VLC 快照 9373EDD51B、ECF51D9F64、BE1F4A5864。

### mt8b-7-1 C wlan0 RTP H264 720p25 转 MPEG-TS/RTP h264 640×360 30fps 6Mbps CBR

诊断，未计通过。供源 120.108 秒。PID 4121894、cap 4121896、log 4121897，VLC 12764，离线解码 4135703。调用方停止 true，退出 0。CPU 整机 1.904%，RSS 起末峰 536576/28315648/28315648 字节。

输入净缺 0，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 245.83 33.33 208.67 208.67。出口 69677 包，视频跨度 119.956 秒，最大 RTP 1328 字节，最大 PES 间隔 208.76 ms。缺号/结构异常/视频 CC 跳变 194/0/11，抓包丢弃 0。遇阻/过期/迟交/刷新 未核实/194/4/10。解码 h264,640,360,3430，错误日志 13 行。VLC 快照 374BF60140、384C02B821、7045927030。

### mt8b-7-2 C lo RTP H264 720p25 转 MPEG-TS/RTP h264 640×360 30fps 6Mbps CBR

诊断，未计通过。供源 120.109 秒。PID 4121377、vlc 4121407、cap 4121785、log 4121795，VLC 见前，离线解码 4136527。调用方停止 true，退出 0。CPU 整机 1.562%，RSS 起末峰 4096/28147712/28147712 字节。

输入净缺 0，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 245.91 33.33 206.72 206.72。出口 9665 包，视频跨度 120.006 秒，最大 RTP 25580 字节，最大 PES 间隔 206.89 ms。缺号/结构异常/视频 CC 跳变 0/0/0，抓包丢弃 0。遇阻/过期/迟交/刷新 未核实/0/0/0。解码 h264,640,360,3439，错误日志 0 行。VLC 快照 0ad90658ab、c071d36a38、89134ac4ab，截断 1 次。

### mt8b-8-0 C eth0 RTP H264 720p25 转 MPEG-TS/RTP hevc 640×360 30fps 6Mbps CBR

诊断，未计通过。供源 120.108 秒。PID 1476650、cap 1476652、log 1476653，VLC 9900，离线解码 1484331。调用方停止 true，退出 0。CPU 整机 4.327%，RSS 起末峰 1740800/27750400/27750400 字节。

输入净缺 6，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 230.09 900.0 839.73 859.58。出口 67491 包，视频跨度 119.267 秒，最大 RTP 1328 字节，最大 PES 间隔 859.59 ms。缺号/结构异常/视频 CC 跳变 36/0/5，抓包丢弃 0。遇阻/过期/迟交/刷新 未核实/36/1/7。解码 hevc,640,360,3318，错误日志 0 行。VLC 快照 7191292A5D、3C85FE3DE6、CAFFBB2332。

### mt8b-8-1 C wlan0 RTP H264 720p25 转 MPEG-TS/RTP hevc 640×360 30fps 6Mbps CBR

诊断，未计通过。供源 120.109 秒。PID 4142435、cap 4142437、log 4142556，VLC 3248，离线解码 4156442。调用方停止 true，退出 0。CPU 整机 1.879%，RSS 起末峰 790528/27774976/27774976 字节。

输入净缺 0，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 222.42 300.0 132.76 210.48。出口 68935 包，视频跨度 120.017 秒，最大 RTP 1328 字节，最大 PES 间隔 210.57 ms。缺号/结构异常/视频 CC 跳变 146/0/12，抓包丢弃 0。遇阻/过期/迟交/刷新 未核实/146/1/11。解码 hevc,640,360,3410，错误日志 0 行。VLC 快照 FE5DDB3573、D0A248F1B4、11BC536C63。

### mt8b-8-2 C lo RTP H264 720p25 转 MPEG-TS/RTP hevc 640×360 30fps 6Mbps CBR

诊断，未计通过。供源 120.108 秒。PID 4142553、vlc 4142555、cap 4142589、log 4142592，VLC 见前，离线解码 4157717。调用方停止 true，退出 0。CPU 整机 1.563%，RSS 起末峰 4096/27275264/27275264 字节。

输入净缺 0，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 222.45 300.0 133.14 211.01。出口 9745 包，视频跨度 120.018 秒，最大 RTP 25580 字节，最大 PES 间隔 210.96 ms。缺号/结构异常/视频 CC 跳变 0/0/0，抓包丢弃 0。遇阻/过期/迟交/刷新 未核实/0/0/0。解码 hevc,640,360,3405，错误日志 0 行。VLC 快照 7248de9ce3、5048ea00f6、903ec4f768，截断 2 次。

## 统计更正及 218e65d5 对照

新版日志内存在同名 would_block。第 8 轮无线发送器为 40，最后一行 RTCP 接收器为 66。第 8 轮发送器有线、无线、回环依次为 0、40、0。前 7 轮原始日志已清理，无法准确还原该指标，统一撤回原遇阻数。过期、迟交和出口包序号单独统计。第 2、3、5 轮回环因 VLC 控制端口占用，快照缺失。第 1 至 7 轮回环 VLC 实际 PID 为 3998240、4014160、4028820、4050101、4072821、4094465、4121408，第 8 轮为 4142557。上表回环 PID 为 runuser。

以下为 2026-12-15 同一摄像机重跑上一发布版的 CLI，保持参数与端口，id 改用 mt218-n-i，SSRC 为 8151000+10n+i。旧包 /home/tang/packages/media-transcode-beta-rkmpp-218e65d5-20261214/dist/media-transcode-beta-rkmpp-218e65d5-20261214-portable-aarch64.tar.gz，SHA-256 ce46ad8a52cb09981c5aab1dba6c25447b7c08b09040b9d9a653ead2265b623d，.232 解包目录 /tmp/mt218e-20261215。按 scheduled_datagram_sender stage=finished 取发送器指标。非同步采样，不能仅凭差异判定代码因果。

### mt218-1-0 CLI eth0 RTP H264 720p25 转 MPEG-TS/RTP h264 640×360 30fps 6Mbps CBR

诊断，未计通过。供源 120.092 秒。PID 1489525、cap 1489527、log 1489530，VLC 31452，离线解码 1498809。调用方停止 true，退出 0。CPU 整机 2.821%，RSS 起末峰 1642496/28991488/28991488 字节。

输入净缺 13，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 273.1。出口 69953 包，视频跨度 119.774 秒，最大 RTP 1328 字节，最大 PES 间隔 1100.15 ms。缺号/结构异常/视频 CC 跳变 47/0/4，抓包丢弃 0。遇阻/过期/迟交/刷新 0/47/1/旧版无此项。解码 h264,640,360,3365，错误日志 0 行。VLC 快照 F6D542BA71、7FAB504DD3、517EEA26DA。

### mt218-1-1 CLI wlan0 RTP H264 720p25 转 MPEG-TS/RTP h264 640×360 30fps 6Mbps CBR

诊断，未计通过。供源 120.092 秒。PID 4166263、cap 4166265、log 4166351，VLC 17904，离线解码 4182029。调用方停止 true，退出 0。CPU 整机 1.641%，RSS 起末峰 4096/29691904/29691904 字节。

输入净缺 0，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 274.15。出口 70167 包，视频跨度 119.887 秒，最大 RTP 1328 字节，最大 PES 间隔 164.23 ms。缺号/结构异常/视频 CC 跳变 63/0/5，抓包丢弃 0。遇阻/过期/迟交/刷新 29/63/0/旧版无此项。解码 h264,640,360,3385，错误日志 5 行。VLC 快照 47F41DBF37、850CA16E99、EAB16B788B。

### mt218-1-2 CLI lo RTP H264 720p25 转 MPEG-TS/RTP h264 640×360 30fps 6Mbps CBR

诊断，未计通过。供源 120.091 秒。PID 4166367、vlc 4166369、cap 4166956、log 4166957，VLC 见前，离线解码 4182275。调用方停止 true，退出 0。CPU 整机 1.296%，RSS 起末峰 3448832/29421568/29421568 字节。

输入净缺 0，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 273.94。出口 10592 包，视频跨度 119.901 秒，最大 RTP 25580 字节，最大 PES 间隔 166.7 ms。缺号/结构异常/视频 CC 跳变 0/0/0，抓包丢弃 0。遇阻/过期/迟交/刷新 0/0/0/旧版无此项。解码 h264,640,360,3416，错误日志 0 行。VLC 快照 db87dccca4、4fdcfb43ed、2292bdc02b，截断 5 次。

## 第三方交付版本 40c1b4b8

218e65d5 仅补测第一组，不作为交付基线。以下使用 .229 上 /home/tang/packages/media-transcode-beta-rkmpp-40c1b4b8-20261214/dist/media-transcode-beta-rkmpp-40c1b4b8-20261214-portable-aarch64.tar.gz，SHA-256 df060ea5de8e0f2dc4b705a422aa62a34062828cf3c938866ee04e8b480c7f1e。两机清单校验通过，.232 临时解包在 /tmp/mt40c1-20261215。只调用 realtime 视频 CLI。沿用相同命令模板，id=mt40-n-i，SSRC=8152000+10n+i。记录的回环 VLC 启动 PID 指 runuser。

### mt40-1-0 CLI eth0 RTP H264 720p25 转 MPEG-TS/RTP h264 640×360 30fps 6Mbps CBR

诊断，未计通过。供源 120.113 秒。PID 1503977、cap 1503979、log 1503983，VLC 13068，离线解码 1511608。调用方停止 true，退出 0。CPU 整机 3.994%，RSS 起末峰 1818624/29405184/29405184 字节。

输入净缺 0，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 272.59。出口 68459 包，视频跨度 119.895 秒，最大 RTP 1328 字节，最大 PES 间隔 163.59 ms。缺号/结构异常/视频 CC 跳变 67/0/14，抓包丢弃 0。遇阻/过期/迟交/刷新 0/67/6/旧版无此项。解码 h264,640,360,3367，错误日志 0 行。VLC 快照 8AF569FE20、9D2036BBBB、CAFB64C0B0。

### mt40-1-1 CLI wlan0 RTP H264 720p25 转 MPEG-TS/RTP h264 640×360 30fps 6Mbps CBR

诊断，未计通过。供源 120.111 秒。PID 4191862、cap 4191864、log 4191865，VLC 8068，离线解码 11603。调用方停止 true，退出 0。CPU 整机 1.837%，RSS 起末峰 4096/29593600/29593600 字节。

输入净缺 0，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 273.64。出口 70507 包，视频跨度 119.955 秒，最大 RTP 1328 字节，最大 PES 间隔 151.09 ms。缺号/结构异常/视频 CC 跳变 202/0/12，抓包丢弃 0。遇阻/过期/迟交/刷新 44/202/2/旧版无此项。解码 h264,640,360,3416，错误日志 14 行。VLC 快照 1C75B52DB8、EF1F395CD2、FA928767D9。

### mt40-1-2 CLI lo RTP H264 720p25 转 MPEG-TS/RTP h264 640×360 30fps 6Mbps CBR

诊断，未计通过。供源 120.106 秒。PID 4191738、vlc 4191740、cap 4191867、log 4191887，VLC 见前，离线解码 11703。调用方停止 true，退出 0。CPU 整机 1.496%，RSS 起末峰 4096/29851648/29851648 字节。

输入净缺 0，输入最大包间隔及最长调度间隔对应的取包前媒体 PTS 差、取包时间差、映射后 PTS 差（ms，未报项省略） 273.67。出口 9720 包，视频跨度 119.892 秒，最大 RTP 25580 字节，最大 PES 间隔 200.02 ms。缺号/结构异常/视频 CC 跳变 0/0/0，抓包丢弃 0。遇阻/过期/迟交/刷新 0/0/0/旧版无此项。解码 h264,640,360,3417，错误日志 0 行。VLC 快照 a99cd30afa、d0464ac9ff、2a9baecccc，截断 1 次。

## 同机同期配对

轮次 n=1 至 6 对比 40c1b4b8，7 至 12 对比 218e65d5，每组第二个进程为 8b49513c。输出顺序为 H264、HEVC 依次覆盖 360p、720p、1080p。沿用 CLI 及 VLC 模板，id=ab8-n-i-j，j=0 旧、1 新，j=1 时输入、输出及 RC 端口均增加 10。SSRC=8153000+10n+2i+j。每对在同一设备同时运行并共享出口，.232 另有同时运行的回环对。对照测试使用已核验各自版本的 portable/bin，分别请求摄像机原始 RTP。载荷 SHA-256 前 20 位按多重集合求交（shared/total）。输入和输出视频共同时间窗 window 内统计 RTP 缺号 holes、视频 PES 数 frames、间隔 worst 与 p99 毫秒、RTP kbps。其他计数为整轮，gap 是整轮最大 PES 间隔，probe 是离线解码，decode 为错误日志行数。pid 依次为监测、可选 VLC 启动器和子进程、tcpdump、CLI。独立线程、网络竞争与输入差异仍可能影响结果。

### ab8-1-0-0 40c1b4b8 eth0 RTP H264 720p25 转 MPEG-TS/RTP h264 640×360 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":3.303,"rss":[1720320,29220864,29220864],"would_block":0,"expired_unsubmitted_datagrams":82,"submitted_after_deadline":10,"errors":0,"stalledIntervals":3,"drops":["0"],"inputGap":39,"packets":65585,"maxRtp":1328,"miss":82,"bad":0,"cc":18,"span":119.714,"gap":947.63,"probePid":1532328,"probe":["h264,640,360,3257"],"probeExit":0,"decode":0,"pid":"1517316 cap 1517318 log 1517323","window":119.62,"shared":24133,"total":24133,"holes":82,"frames":3254,"worst":947.6,"p99":100.2,"kbps":5329,"vlc":"24876","pics":["6FD5B116AF","0612AA7632","516BFAF158"],"duration":"120.109"}
~~~

### ab8-1-0-1 8b49513c eth0 RTP H264 720p25 转 MPEG-TS/RTP h264 640×360 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":3.274,"rss":[1921024,28835840,28835840],"would_block":0,"expired_unsubmitted_datagrams":79,"submitted_after_deadline":3,"video_loss_recovery_requests":10,"errors":0,"stalledIntervals":3,"drops":["0"],"inputGap":31,"packets":67413,"maxRtp":1328,"miss":79,"bad":0,"cc":18,"span":119.714,"gap":907.04,"probePid":1532348,"probe":["h264,640,360,3316"],"probeExit":0,"decode":0,"pid":"1517282 cap 1517284 log 1517285","window":119.62,"shared":24133,"total":24141,"holes":79,"frames":3312,"worst":907,"p99":100,"kbps":5478,"vlc":"29608","pics":["33CB009559","78EEF26E4E","72C10F728E"],"duration":"120.108"}
~~~

### ab8-1-1-0 40c1b4b8 wlan0 RTP H264 720p25 转 MPEG-TS/RTP h264 640×360 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":1.685,"rss":[1253376,29188096,29188096],"would_block":49,"expired_unsubmitted_datagrams":356,"submitted_after_deadline":4,"errors":0,"stalledIntervals":3,"drops":["0"],"inputGap":0,"packets":70110,"maxRtp":1328,"miss":356,"bad":0,"cc":21,"span":119.712,"gap":325.44,"probePid":35830,"probe":["h264,640,360,3408"],"probeExit":0,"decode":26,"pid":"21598 cap 21600 log 21601","window":119.62,"shared":24172,"total":24172,"holes":356,"frames":3405,"worst":325.4,"p99":99.8,"kbps":5723,"vlc":"18068","pics":["5F173B476E","71FC9DE200","8603DAA516"],"duration":"120.108"}
~~~

### ab8-1-1-1 8b49513c wlan0 RTP H264 720p25 转 MPEG-TS/RTP h264 640×360 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":1.756,"rss":[4096,30068736,30068736],"would_block":41,"expired_unsubmitted_datagrams":393,"submitted_after_deadline":2,"video_loss_recovery_requests":16,"errors":0,"stalledIntervals":3,"drops":["0"],"inputGap":0,"packets":69686,"maxRtp":1328,"miss":393,"bad":0,"cc":18,"span":119.715,"gap":324.56,"probePid":35859,"probe":["h264,640,360,3411"],"probeExit":0,"decode":25,"pid":"21917 cap 21919 log 22084","window":119.62,"shared":24172,"total":24172,"holes":393,"frames":3407,"worst":324.6,"p99":100,"kbps":5681,"vlc":"33572","pics":["0E47D3ADED","B2B4D3A5F0","6769CFE6B7"],"duration":"120.109"}
~~~

### ab8-1-2-0 40c1b4b8 lo RTP H264 720p25 转 MPEG-TS/RTP h264 640×360 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"pics":["bf6d1969f6","5575e743c9","95e1840462"],"trunc":1,"cpu":1.397,"rss":[1703936,29347840,29347840],"would_block":0,"expired_unsubmitted_datagrams":0,"submitted_after_deadline":0,"errors":0,"stalledIntervals":3,"drops":["0"],"inputGap":0,"packets":9669,"maxRtp":25580,"miss":0,"bad":0,"cc":0,"span":119.715,"gap":322.42,"probePid":35898,"probe":["h264,640,360,3402"],"probeExit":0,"decode":0,"pid":"21708 vlc 21710 child 21711 cap 22521 log 22522","window":119.62,"shared":24172,"total":24172,"holes":0,"frames":3399,"worst":322.4,"p99":100,"kbps":5719,"duration":"120.111"}
~~~

### ab8-1-2-1 8b49513c lo RTP H264 720p25 转 MPEG-TS/RTP h264 640×360 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"pics":["de49bec769","e988b9cd67","3cc4154d7a"],"trunc":1,"cpu":1.404,"rss":[3473408,29503488,29503488],"would_block":0,"expired_unsubmitted_datagrams":0,"submitted_after_deadline":0,"video_loss_recovery_requests":0,"errors":0,"stalledIntervals":3,"drops":["0"],"inputGap":0,"packets":9578,"maxRtp":25580,"miss":0,"bad":0,"cc":0,"span":119.717,"gap":332.66,"probePid":35888,"probe":["h264,640,360,3395"],"probeExit":0,"decode":0,"pid":"21929 vlc 21951 child 21952 cap 22541 log 22550","window":119.62,"shared":24172,"total":24172,"holes":0,"frames":3391,"worst":332.7,"p99":100,"kbps":5647,"duration":"120.113"}
~~~

### ab8-2-0-0 40c1b4b8 eth0 RTP H264 720p25 转 MPEG-TS/RTP hevc 640×360 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":3.511,"rss":[1921024,29356032,29356032],"would_block":0,"expired_unsubmitted_datagrams":10,"submitted_after_deadline":0,"errors":0,"stalledIntervals":3,"drops":["0"],"inputGap":7,"packets":69616,"maxRtp":1328,"miss":10,"bad":0,"cc":2,"span":119.904,"gap":1015.54,"probePid":1546258,"probe":["hevc,640,360,3364"],"probeExit":0,"decode":0,"pid":"1538027 cap 1538029 log 1538032","window":119.21,"shared":24256,"total":24256,"holes":10,"frames":3344,"worst":1015.5,"p99":100,"kbps":5691,"vlc":"18828","pics":["BFBF887AA0","FEF3205E89","960B091B05"],"duration":"120.12"}
~~~

### ab8-2-0-1 8b49513c eth0 RTP H264 720p25 转 MPEG-TS/RTP hevc 640×360 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":3.651,"rss":[1757184,29147136,29147136],"would_block":0,"expired_unsubmitted_datagrams":0,"submitted_after_deadline":0,"video_loss_recovery_requests":0,"errors":0,"stalledIntervals":2,"drops":["0"],"inputGap":0,"packets":69463,"maxRtp":1328,"miss":0,"bad":0,"cc":0,"span":119.406,"gap":158.01,"probePid":1545801,"probe":["hevc,640,360,3382"],"probeExit":0,"decode":0,"pid":"1537997 cap 1537999 log 1538000","window":119.21,"shared":24256,"total":24263,"holes":0,"frames":3376,"worst":158,"p99":100,"kbps":5696,"vlc":"24660","pics":["6D85D154E4","13EE8CB6F7","510D1CB20F"],"duration":"120.119"}
~~~

### ab8-2-1-0 40c1b4b8 wlan0 RTP H264 720p25 转 MPEG-TS/RTP hevc 640×360 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":1.743,"rss":[5365760,29564928,29564928],"would_block":37,"expired_unsubmitted_datagrams":217,"submitted_after_deadline":0,"errors":0,"stalledIntervals":2,"drops":["0"],"inputGap":0,"packets":70250,"maxRtp":1328,"miss":217,"bad":0,"cc":10,"span":119.892,"gap":178.53,"probePid":59848,"probe":["hevc,640,360,3413"],"probeExit":0,"decode":1,"pid":"46692 cap 46704 log 46732","window":119.71,"shared":24263,"total":24263,"holes":217,"frames":3407,"worst":178.5,"p99":99.9,"kbps":5744,"vlc":"30300","pics":["B84EDCD926","C28DCA3781","30DF310150"],"duration":"120.117"}
~~~

### ab8-2-1-1 8b49513c wlan0 RTP H264 720p25 转 MPEG-TS/RTP hevc 640×360 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":1.733,"rss":[282624,29437952,29437952],"would_block":36,"expired_unsubmitted_datagrams":200,"submitted_after_deadline":0,"video_loss_recovery_requests":9,"errors":0,"stalledIntervals":2,"drops":["0"],"inputGap":0,"packets":69401,"maxRtp":1328,"miss":200,"bad":0,"cc":8,"span":119.893,"gap":165.94,"probePid":59889,"probe":["hevc,640,360,3407"],"probeExit":0,"decode":2,"pid":"45825 cap 45829 log 46202","window":119.71,"shared":24263,"total":24263,"holes":200,"frames":3400,"worst":165.9,"p99":99.9,"kbps":5659,"vlc":"7380","pics":["A7F64D9BC2","15B0631425","DA02A4A047"],"duration":"120.115"}
~~~

### ab8-2-2-0 40c1b4b8 lo RTP H264 720p25 转 MPEG-TS/RTP hevc 640×360 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"pics":["b333ed9e7b","564e67a6cf","f3ee1d03f0"],"trunc":3,"cpu":1.502,"rss":[679936,29569024,29569024],"would_block":0,"expired_unsubmitted_datagrams":0,"submitted_after_deadline":0,"errors":0,"stalledIntervals":1,"drops":["0"],"inputGap":0,"packets":9519,"maxRtp":25580,"miss":0,"bad":0,"cc":0,"span":119.827,"gap":158.52,"probePid":59862,"probe":["hevc,640,360,3402"],"probeExit":0,"decode":0,"pid":"46149 vlc 46170 child 46171 cap 46744 log 46749","window":119.67,"shared":24263,"total":24263,"holes":0,"frames":3397,"worst":158.5,"p99":100,"kbps":5658,"duration":"120.112"}
~~~

### ab8-2-2-1 8b49513c lo RTP H264 720p25 转 MPEG-TS/RTP hevc 640×360 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"pics":["198273c58c","bd4e32c1f3","e353015bef"],"trunc":3,"cpu":1.439,"rss":[4096,29380608,29380608],"would_block":0,"expired_unsubmitted_datagrams":0,"submitted_after_deadline":0,"video_loss_recovery_requests":0,"errors":0,"stalledIntervals":2,"drops":["0"],"inputGap":0,"packets":9569,"maxRtp":25580,"miss":0,"bad":0,"cc":0,"span":119.85,"gap":157.29,"probePid":59899,"probe":["hevc,640,360,3393"],"probeExit":0,"decode":0,"pid":"46120 vlc 46141 child 46151 cap 46743 log 46747","window":119.67,"shared":24263,"total":24263,"holes":0,"frames":3386,"worst":157.3,"p99":100,"kbps":5603,"duration":"120.11"}
~~~

### ab8-3-0-0 40c1b4b8 eth0 RTP H264 720p25 转 MPEG-TS/RTP h264 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":4.129,"rss":[1916928,30158848,30158848],"would_block":0,"expired_unsubmitted_datagrams":0,"submitted_after_deadline":0,"errors":0,"stalledIntervals":2,"drops":["0"],"inputGap":4,"packets":73596,"maxRtp":1328,"miss":0,"bad":0,"cc":0,"span":119.34,"gap":286.5,"probePid":1558943,"probe":["h264,1280,720,3498"],"probeExit":0,"decode":0,"pid":"1551307 cap 1551331 log 1551395","window":0,"failure":[],"vlc":"30620","pics":["AFE80EB7CA","5F3E655312","2509562B9D"],"duration":"120.117"}
~~~

### ab8-3-0-1 8b49513c eth0 RTP H264 720p25 转 MPEG-TS/RTP h264 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":false,"exit":1,"capture":0,"cpu":0.016,"rss":[1785856,14315520,14315520],"drops":["0"],"inputGap":0,"packets":0,"maxRtp":0,"miss":0,"bad":0,"cc":0,"span":0,"gap":0,"probePid":1552203,"probe":[],"probeExit":1,"decode":1,"pid":"1550922 cap 1550926 log 1550983","window":0,"failure":["[CLI] realtime video graph preflight failed: InvalidArgument: RTP ingress reorder observation exceeds the receive descriptor budget"],"vlc":"33380","pics":[],"duration":"120.117"}
~~~

### ab8-3-1-0 40c1b4b8 wlan0 RTP H264 720p25 转 MPEG-TS/RTP h264 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":1.876,"rss":[4096,30863360,30863360],"would_block":44,"expired_unsubmitted_datagrams":30,"submitted_after_deadline":0,"errors":0,"stalledIntervals":2,"drops":["0"],"inputGap":0,"packets":73331,"maxRtp":1328,"miss":30,"bad":0,"cc":3,"span":119.993,"gap":298.4,"probePid":82810,"probe":["h264,1280,720,3499"],"probeExit":0,"decode":5,"pid":"69527 cap 69529 log 69648","window":119.73,"shared":24269,"total":24269,"holes":30,"frames":3491,"worst":298.4,"p99":107.8,"kbps":5997,"vlc":"8020","pics":["B56382106D","4658F420E3","FFDAAAB50D"],"duration":"120.116"}
~~~

### ab8-3-1-1 8b49513c wlan0 RTP H264 720p25 转 MPEG-TS/RTP h264 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":1.936,"rss":[1024000,30674944,30674944],"would_block":44,"expired_unsubmitted_datagrams":67,"submitted_after_deadline":0,"video_loss_recovery_requests":3,"errors":0,"stalledIntervals":2,"drops":["0"],"inputGap":0,"packets":72475,"maxRtp":1328,"miss":67,"bad":0,"cc":4,"span":119.991,"gap":267.41,"probePid":82530,"probe":["h264,1280,720,3499"],"probeExit":0,"decode":3,"pid":"69627 cap 69629 log 69707","window":119.73,"shared":24269,"total":24269,"holes":67,"frames":3490,"worst":267.4,"p99":108,"kbps":5927,"vlc":"29768","pics":["337BBE76A1","DFD258EBD3","0C37EB279E"],"duration":"120.114"}
~~~

### ab8-3-2-0 40c1b4b8 lo RTP H264 720p25 转 MPEG-TS/RTP h264 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"pics":["8313928dd0","1b8b2bd1e9","c0d8f724d8"],"trunc":1,"cpu":1.606,"rss":[2478080,30605312,30605312],"would_block":0,"expired_unsubmitted_datagrams":0,"submitted_after_deadline":0,"errors":0,"stalledIntervals":2,"drops":["0"],"inputGap":0,"packets":9750,"maxRtp":25580,"miss":0,"bad":0,"cc":0,"span":119.888,"gap":261.7,"probePid":83423,"probe":["h264,1280,720,3498"],"probeExit":0,"decode":0,"pid":"69364 vlc 69368 child 69369 cap 69874 log 70036","window":119.62,"shared":24269,"total":24269,"holes":0,"frames":3490,"worst":261.7,"p99":90.8,"kbps":5941,"duration":"120.112"}
~~~

### ab8-3-2-1 8b49513c lo RTP H264 720p25 转 MPEG-TS/RTP h264 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"pics":["6641014300","7dcb40d124","bac2d4dc52"],"trunc":1,"cpu":1.552,"rss":[2179072,30244864,30244864],"would_block":0,"expired_unsubmitted_datagrams":0,"submitted_after_deadline":0,"video_loss_recovery_requests":0,"errors":0,"stalledIntervals":2,"drops":["0"],"inputGap":0,"packets":9799,"maxRtp":25580,"miss":0,"bad":0,"cc":0,"span":119.989,"gap":300.11,"probePid":83467,"probe":["h264,1280,720,3497"],"probeExit":0,"decode":0,"pid":"69365 vlc 69370 child 69371 cap 69872 log 70027","window":119.62,"shared":24269,"total":24269,"holes":0,"frames":3488,"worst":300.1,"p99":88.7,"kbps":5942,"duration":"120.11"}
~~~

### ab8-4-0-0 40c1b4b8 eth0 RTP H264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":4.069,"rss":[1925120,30666752,30666752],"would_block":0,"expired_unsubmitted_datagrams":0,"submitted_after_deadline":0,"errors":0,"stalledIntervals":3,"drops":["0"],"inputGap":2,"packets":73742,"maxRtp":1328,"miss":0,"bad":0,"cc":0,"span":119.391,"gap":1033.19,"probePid":1581485,"probe":["hevc,1280,720,3488"],"probeExit":0,"decode":0,"pid":"1573711 cap 1573715 log 1573717","window":0,"failure":[],"vlc":"29008","pics":["7E59F8DB6D","D8EB1C9BAD","8C6DAE46C7"],"duration":"120.127"}
~~~

### ab8-4-0-1 8b49513c eth0 RTP H264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":false,"exit":1,"capture":0,"cpu":0.029,"rss":[737280,14184448,14184448],"drops":["0"],"inputGap":0,"packets":0,"maxRtp":0,"miss":0,"bad":0,"cc":0,"span":0,"gap":0,"probePid":1574824,"probe":[],"probeExit":1,"decode":1,"pid":"1573741 cap 1573744 log 1573779","window":0,"failure":["[CLI] realtime video graph preflight failed: InvalidArgument: RTP ingress reorder observation exceeds the receive descriptor budget"],"vlc":"15876","pics":[],"duration":"120.126"}
~~~

### ab8-4-1-0 40c1b4b8 wlan0 RTP H264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":1.969,"rss":[1331200,30638080,30638080],"would_block":16,"expired_unsubmitted_datagrams":41,"submitted_after_deadline":0,"errors":0,"stalledIntervals":2,"drops":["0"],"inputGap":0,"packets":74386,"maxRtp":1328,"miss":41,"bad":0,"cc":2,"span":119.953,"gap":268.91,"probePid":123423,"probe":["hevc,1280,720,3524"],"probeExit":0,"decode":1,"pid":"110902 cap 110914 log 110934","window":119.72,"shared":24249,"total":24249,"holes":41,"frames":3516,"worst":268.9,"p99":99.9,"kbps":6101,"vlc":"2736","pics":["008240D093","733E3AEA64","BB039E2E94"],"duration":"120.126"}
~~~

### ab8-4-1-1 8b49513c wlan0 RTP H264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":1.911,"rss":[4096,30511104,30511104],"would_block":15,"expired_unsubmitted_datagrams":28,"submitted_after_deadline":0,"video_loss_recovery_requests":2,"errors":0,"stalledIntervals":2,"drops":["0"],"inputGap":0,"packets":72502,"maxRtp":1328,"miss":28,"bad":0,"cc":2,"span":119.906,"gap":266.68,"probePid":123452,"probe":["hevc,1280,720,3492"],"probeExit":0,"decode":1,"pid":"110333 cap 110357 log 110515","window":119.72,"shared":24249,"total":24249,"holes":28,"frames":3486,"worst":266.7,"p99":100,"kbps":5932,"vlc":"2560","pics":["4596D3A8C9","8D470A4C29","92EDEF3059"],"duration":"120.126"}
~~~

### ab8-4-2-0 40c1b4b8 lo RTP H264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"pics":["6042ba946a","1f6a6bb846","c67f8d56ef"],"trunc":1,"cpu":1.66,"rss":[1335296,30380032,30380032],"would_block":0,"expired_unsubmitted_datagrams":0,"submitted_after_deadline":0,"errors":0,"stalledIntervals":2,"drops":["0"],"inputGap":0,"packets":9915,"maxRtp":25580,"miss":0,"bad":0,"cc":0,"span":119.905,"gap":266.67,"probePid":124122,"probe":["hevc,1280,720,3515"],"probeExit":0,"decode":0,"pid":"110023 vlc 110026 child 110027 cap 110936 log 110965","window":119.72,"shared":24249,"total":24249,"holes":0,"frames":3509,"worst":266.7,"p99":73.6,"kbps":6033,"duration":"120.116"}
~~~

### ab8-4-2-1 8b49513c lo RTP H264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"pics":["d8b6efd09b","a7d40b8e9a","a274e10eb2"],"trunc":1,"cpu":1.652,"rss":[4096,30441472,30441472],"would_block":0,"expired_unsubmitted_datagrams":0,"submitted_after_deadline":0,"video_loss_recovery_requests":0,"errors":0,"stalledIntervals":2,"drops":["0"],"inputGap":0,"packets":9898,"maxRtp":25580,"miss":0,"bad":0,"cc":0,"span":119.908,"gap":280.32,"probePid":124103,"probe":["hevc,1280,720,3519"],"probeExit":0,"decode":0,"pid":"110137 vlc 110164 child 110174 cap 110944 log 110967","window":119.72,"shared":24249,"total":24249,"holes":0,"frames":3512,"worst":280.3,"p99":76,"kbps":6029,"duration":"120.115"}
~~~

### ab8-5-0-0 40c1b4b8 eth0 RTP H264 720p25 转 MPEG-TS/RTP h264 1920×1080 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":3.855,"rss":[684032,30167040,30167040],"would_block":0,"expired_unsubmitted_datagrams":0,"submitted_after_deadline":0,"errors":0,"stalledIntervals":2,"drops":["0"],"inputGap":0,"packets":74042,"maxRtp":1328,"miss":0,"bad":0,"cc":0,"span":120.018,"gap":399.8,"probePid":1602090,"probe":["h264,1920,1080,3516"],"probeExit":0,"decode":0,"pid":"1587251 cap 1587274 log 1587346","window":0,"failure":[],"vlc":"33252","pics":["23575F9D4B","2380A636C3","2196B14545"],"duration":"120.127"}
~~~

### ab8-5-0-1 8b49513c eth0 RTP H264 720p25 转 MPEG-TS/RTP h264 1920×1080 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":false,"exit":1,"capture":0,"cpu":0.016,"rss":[1806336,14471168,14471168],"drops":["0"],"inputGap":0,"packets":0,"maxRtp":0,"miss":0,"bad":0,"cc":0,"span":0,"gap":0,"probePid":1588272,"probe":[],"probeExit":1,"decode":1,"pid":"1587135 cap 1587137 log 1587140","window":0,"failure":["[CLI] realtime video graph preflight failed: InvalidArgument: RTP ingress reorder observation exceeds the receive descriptor budget"],"vlc":"23144","pics":[],"duration":"120.128"}
~~~

### ab8-5-1-0 40c1b4b8 wlan0 RTP H264 720p25 转 MPEG-TS/RTP h264 1920×1080 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":2.088,"rss":[684032,31264768,31264768],"would_block":41,"expired_unsubmitted_datagrams":13,"submitted_after_deadline":0,"errors":0,"stalledIntervals":2,"drops":["0"],"inputGap":0,"packets":73406,"maxRtp":1328,"miss":13,"bad":0,"cc":1,"span":120.065,"gap":400.09,"probePid":146533,"probe":["h264,1920,1080,3513"],"probeExit":0,"decode":2,"pid":"134316 cap 134323 log 134371","window":119.69,"shared":24342,"total":24342,"holes":13,"frames":3501,"worst":400.1,"p99":94.7,"kbps":6005,"vlc":"5844","pics":["B80EA897BD","19FE1F581C","0AE0363AF8"],"duration":"120.129"}
~~~

### ab8-5-1-1 8b49513c wlan0 RTP H264 720p25 转 MPEG-TS/RTP h264 1920×1080 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":2.183,"rss":[4096,30650368,30650368],"would_block":40,"expired_unsubmitted_datagrams":5,"submitted_after_deadline":0,"video_loss_recovery_requests":1,"errors":0,"stalledIntervals":2,"drops":["0"],"inputGap":0,"packets":74427,"maxRtp":1328,"miss":5,"bad":0,"cc":1,"span":120.04,"gap":400.03,"probePid":146562,"probe":["h264,1920,1080,3527"],"probeExit":0,"decode":2,"pid":"134451 cap 134454 log 134457","window":119.69,"shared":24342,"total":24342,"holes":5,"frames":3515,"worst":400,"p99":91,"kbps":6103,"vlc":"12980","pics":["00EEB41CE1","5015DD0EA4","5B133CADD3"],"duration":"120.125"}
~~~

### ab8-5-2-0 40c1b4b8 lo RTP H264 720p25 转 MPEG-TS/RTP h264 1920×1080 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"pics":["427360a197","1ca74d40c8","3742b38eb4"],"trunc":1,"cpu":1.826,"rss":[573440,31027200,31027200],"would_block":0,"expired_unsubmitted_datagrams":0,"submitted_after_deadline":0,"errors":0,"stalledIntervals":2,"drops":["0"],"inputGap":0,"packets":9364,"maxRtp":25580,"miss":0,"bad":0,"cc":0,"span":120.065,"gap":400.08,"probePid":147189,"probe":["h264,1920,1080,3513"],"probeExit":0,"decode":0,"pid":"134065 vlc 134077 child 134081 cap 134461 log 134477","window":119.69,"shared":24342,"total":24342,"holes":0,"frames":3500,"worst":400.1,"p99":72.9,"kbps":5965,"duration":"120.125"}
~~~

### ab8-5-2-1 8b49513c lo RTP H264 720p25 转 MPEG-TS/RTP h264 1920×1080 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"pics":["022378f2a1","8ae13e8981","1e4c2815b3"],"trunc":1,"cpu":1.732,"rss":[774144,30711808,30711808],"would_block":0,"expired_unsubmitted_datagrams":0,"submitted_after_deadline":0,"video_loss_recovery_requests":0,"errors":0,"stalledIntervals":2,"drops":["0"],"inputGap":0,"packets":9380,"maxRtp":25580,"miss":0,"bad":0,"cc":0,"span":120.074,"gap":399.98,"probePid":147206,"probe":["h264,1920,1080,3513"],"probeExit":0,"decode":0,"pid":"134327 vlc 134329 child 134330 cap 134479 log 134482","window":119.69,"shared":24342,"total":24342,"holes":0,"frames":3501,"worst":400,"p99":73.1,"kbps":5967,"duration":"120.122"}
~~~

### ab8-6-0-0 40c1b4b8 eth0 RTP H264 720p25 转 MPEG-TS/RTP hevc 1920×1080 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":3.669,"rss":[1777664,29298688,29298688],"would_block":0,"expired_unsubmitted_datagrams":0,"submitted_after_deadline":0,"errors":0,"stalledIntervals":2,"drops":["0"],"inputGap":0,"packets":75437,"maxRtp":1328,"miss":0,"bad":0,"cc":0,"span":120.216,"gap":433.42,"probePid":1616575,"probe":["hevc,1920,1080,3543"],"probeExit":0,"decode":0,"pid":"1608358 cap 1608360 log 1608371","window":119.72,"shared":24273,"total":24275,"holes":0,"frames":3527,"worst":433.4,"p99":65.5,"kbps":6167,"vlc":"12832","pics":["E191E06DE9","556CD12BF3","7F9AADB466"],"duration":"120.119"}
~~~

### ab8-6-0-1 8b49513c eth0 RTP H264 720p25 转 MPEG-TS/RTP hevc 1920×1080 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":3.714,"rss":[1011712,29507584,29507584],"would_block":0,"expired_unsubmitted_datagrams":0,"submitted_after_deadline":0,"video_loss_recovery_requests":0,"errors":0,"stalledIntervals":2,"drops":["0"],"inputGap":2,"packets":75071,"maxRtp":1328,"miss":0,"bad":0,"cc":0,"span":120.197,"gap":433.39,"probePid":1616617,"probe":["hevc,1920,1080,3534"],"probeExit":0,"decode":0,"pid":"1608397 cap 1608399 log 1608400","window":119.72,"shared":24273,"total":24273,"holes":0,"frames":3519,"worst":433.4,"p99":66.6,"kbps":6142,"vlc":"528","pics":["9727884585","0F84469CA5","88B350F1C5"],"duration":"120.119"}
~~~

### ab8-6-1-0 40c1b4b8 wlan0 RTP H264 720p25 转 MPEG-TS/RTP hevc 1920×1080 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":1.919,"rss":[4096,29425664,29986816],"would_block":42,"expired_unsubmitted_datagrams":40,"submitted_after_deadline":0,"errors":0,"stalledIntervals":2,"drops":["0"],"inputGap":0,"packets":75136,"maxRtp":1328,"miss":40,"bad":0,"cc":5,"span":120.206,"gap":434.18,"probePid":171454,"probe":["hevc,1920,1080,3540"],"probeExit":0,"decode":0,"pid":"158267 cap 158283 log 158568","window":119.73,"shared":24275,"total":24275,"holes":40,"frames":3524,"worst":434.2,"p99":66.7,"kbps":6151,"vlc":"24544","pics":["626E0712FF","92472D307F","7C93CF6F75"],"duration":"120.118"}
~~~

### ab8-6-1-1 8b49513c wlan0 RTP H264 720p25 转 MPEG-TS/RTP hevc 1920×1080 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":1.878,"rss":[4096,30162944,30162944],"would_block":44,"expired_unsubmitted_datagrams":22,"submitted_after_deadline":0,"video_loss_recovery_requests":3,"errors":0,"stalledIntervals":2,"drops":["0"],"inputGap":0,"packets":75121,"maxRtp":1328,"miss":22,"bad":0,"cc":3,"span":120.208,"gap":433.29,"probePid":171487,"probe":["hevc,1920,1080,3543"],"probeExit":0,"decode":0,"pid":"158028 cap 158032 log 158049","window":119.73,"shared":24275,"total":24275,"holes":22,"frames":3528,"worst":433.3,"p99":62.2,"kbps":6144,"vlc":"33352","pics":["E0FDE36F14","A38C189374","E09E3B5587"],"duration":"120.117"}
~~~

### ab8-6-2-0 40c1b4b8 lo RTP H264 720p25 转 MPEG-TS/RTP hevc 1920×1080 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"pics":["c464419ac2","16358ba221","fbc6c81751"],"trunc":1,"cpu":1.593,"rss":[413696,29724672,30285824],"would_block":0,"expired_unsubmitted_datagrams":0,"submitted_after_deadline":0,"errors":0,"stalledIntervals":2,"drops":["0"],"inputGap":0,"packets":9793,"maxRtp":25580,"miss":0,"bad":0,"cc":0,"span":120.209,"gap":433.33,"probePid":171818,"probe":["hevc,1920,1080,3541"],"probeExit":0,"decode":0,"pid":"158520 vlc 158538 child 158544 cap 158841 log 158863","window":119.73,"shared":24275,"total":24275,"holes":0,"frames":3525,"worst":433.3,"p99":48.3,"kbps":6134,"duration":"120.114"}
~~~

### ab8-6-2-1 8b49513c lo RTP H264 720p25 转 MPEG-TS/RTP hevc 1920×1080 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"pics":["6a0c25f9a6","37025e00a7","c4a9c93a60"],"trunc":1,"cpu":1.609,"rss":[851968,30105600,30105600],"would_block":0,"expired_unsubmitted_datagrams":0,"submitted_after_deadline":0,"video_loss_recovery_requests":0,"errors":0,"stalledIntervals":1,"drops":["0"],"inputGap":0,"packets":9613,"maxRtp":25580,"miss":0,"bad":0,"cc":0,"span":120.209,"gap":433.29,"probePid":171543,"probe":["hevc,1920,1080,3540"],"probeExit":0,"decode":0,"pid":"157994 vlc 158018 child 158019 cap 158761 log 158830","window":119.73,"shared":24275,"total":24275,"holes":0,"frames":3525,"worst":433.3,"p99":51.6,"kbps":6104,"duration":"120.113"}
~~~

### 交换端口复测

第 15 至 17 轮依次对应第 3 至 5 轮，保留原 j 与版本关联，但 j=1 使用基础端口并先调用摄像机，j=0 端口增加 10 后调用。原第 3 至 5 轮 .229 新版预检均报 RTP ingress reorder observation exceeds the receive descriptor budget，无法计算共同窗口。旧版对应的单路数据保留。

### ab8-15-0-0 40c1b4b8 eth0 RTP H264 720p25 转 MPEG-TS/RTP h264 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":false,"exit":1,"capture":0,"cpu":0.021,"rss":[655360,14307328,14307328],"drops":["0"],"first200":[0,1,2,3,4,5,6,7,8,9,10,11,118,119,120,12,13,121,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47,48,49,50,51,52,53,54,55,56,57,58,59,60,61,62,63,64,65,66,67,68,69,70,71,72,73,74,75,76,77,78,79,80,81,82,83,84,85,86,87,88,89,90,91,92,93,94,95,96,97,98,99,100,101,102,103,104,105,106,107,108,109,110,111,112,113,114,115,116,117,122,123,124,125,126,127,128,129,130,131,132,133,134,135,136,137,138,139,140,141,142,143,144,145,146,147,148,149,150,151,152,153,154,155,156,157,158,159,160,161,162,163,164,165,166,167,168,169,170,171,172,173,174,175,176,177,178,179,180,181,182,183,184,185,186,187,188,189,190,191,192,193,194,195,196,197,198,199],"firstDisorder":[[11,118],[120,12],[13,121],[121,14],[117,122]],"inputGap":0,"packets":0,"maxRtp":0,"miss":0,"bad":0,"cc":0,"span":0,"gap":0,"probePid":1627592,"probe":[],"probeExit":1,"decode":1,"pid":"1626454 cap 1626456 log 1626469","window":0,"failure":["[CLI] realtime video graph preflight failed: InvalidArgument: RTP ingress reorder observation exceeds the receive descriptor budget"],"vlc":"8864","pics":[],"duration":"120.119"}
~~~

### ab8-15-0-1 8b49513c eth0 RTP H264 720p25 转 MPEG-TS/RTP h264 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":4,"rss":[4096,30035968,30035968],"would_block":0,"expired_unsubmitted_datagrams":0,"submitted_after_deadline":0,"video_loss_recovery_requests":0,"errors":0,"stalledIntervals":3,"drops":["0"],"first200":[],"firstDisorder":[[19,31],[32,20],[21,33],[34,22],[23,35],[36,24],[25,37],[38,26],[27,39],[40,28],[29,41],[42,30],[30,43]],"inputGap":0,"packets":70910,"maxRtp":1328,"miss":0,"bad":0,"cc":0,"span":119.61,"gap":322.8,"probePid":1634576,"probe":["h264,1280,720,3396"],"probeExit":0,"decode":0,"pid":"1626519 cap 1626541 log 1626604","window":0,"failure":[],"vlc":"31288","pics":["4BCD89DFEC","5503EEF0C6","AF2A3615E2"],"duration":"120.121"}
~~~

### ab8-15-1-0 40c1b4b8 wlan0 RTP H264 720p25 转 MPEG-TS/RTP h264 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":1.846,"rss":[757760,30244864,30244864],"would_block":61,"expired_unsubmitted_datagrams":112,"submitted_after_deadline":1,"errors":0,"stalledIntervals":2,"drops":["0"],"first200":[],"firstDisorder":[],"inputGap":0,"packets":70815,"maxRtp":1328,"miss":112,"bad":0,"cc":8,"span":120.04,"gap":373.34,"probePid":202824,"probe":["h264,1280,720,3408"],"probeExit":0,"decode":11,"pid":"189663 cap 189682 log 189700","window":119.7,"shared":24270,"total":24270,"holes":112,"frames":3397,"worst":373.3,"p99":122,"kbps":5775,"vlc":"16768","pics":["1FAAD88B24","DDC10DA718","DF935F98E3"],"duration":"120.114"}
~~~

### ab8-15-1-1 8b49513c wlan0 RTP H264 720p25 转 MPEG-TS/RTP h264 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":1.77,"rss":[4096,30703616,30703616],"would_block":58,"expired_unsubmitted_datagrams":67,"submitted_after_deadline":1,"video_loss_recovery_requests":6,"errors":0,"stalledIntervals":3,"drops":["0"],"first200":[],"firstDisorder":[],"inputGap":0,"packets":72078,"maxRtp":1328,"miss":67,"bad":0,"cc":5,"span":120.081,"gap":382.43,"probePid":203134,"probe":["h264,1280,720,3425"],"probeExit":0,"decode":5,"pid":"189221 cap 189249 log 189433","window":119.7,"shared":24270,"total":24270,"holes":67,"frames":3413,"worst":382.4,"p99":125.8,"kbps":5874,"vlc":"18444","pics":["AE3F272E5E","0BD69117AC","B121490CD9"],"duration":"120.117"}
~~~

### ab8-15-2-0 40c1b4b8 lo RTP H264 720p25 转 MPEG-TS/RTP h264 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"pics":["f05d513f10","8336efbf3a","ab3a199b1a"],"trunc":1,"cpu":1.534,"rss":[589824,30031872,30031872],"would_block":0,"expired_unsubmitted_datagrams":0,"submitted_after_deadline":0,"errors":0,"stalledIntervals":3,"drops":["0"],"first200":[],"firstDisorder":[],"inputGap":0,"packets":9759,"maxRtp":25580,"miss":0,"bad":0,"cc":0,"span":120.09,"gap":376.3,"probePid":203428,"probe":["h264,1280,720,3415"],"probeExit":0,"decode":0,"pid":"188904 vlc 188906 child 188907 cap 189702 log 189703","window":119.7,"shared":24270,"total":24270,"holes":0,"frames":3402,"worst":376.3,"p99":100,"kbps":5768,"duration":"120.112"}
~~~

### ab8-15-2-1 8b49513c lo RTP H264 720p25 转 MPEG-TS/RTP h264 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"pics":["54c1b14967","0f11b47d33","392fc1a53b"],"trunc":1,"cpu":1.501,"rss":[495616,30429184,30429184],"would_block":0,"expired_unsubmitted_datagrams":0,"submitted_after_deadline":0,"video_loss_recovery_requests":0,"errors":0,"stalledIntervals":3,"drops":["0"],"first200":[],"firstDisorder":[],"inputGap":0,"packets":9694,"maxRtp":25580,"miss":0,"bad":0,"cc":0,"span":120.079,"gap":386.12,"probePid":202981,"probe":["h264,1280,720,3416"],"probeExit":0,"decode":0,"pid":"188766 vlc 188768 child 188769 cap 189398 log 189675","window":119.7,"shared":24270,"total":24270,"holes":0,"frames":3404,"worst":386.1,"p99":99.9,"kbps":5781,"duration":"120.114"}
~~~

### ab8-16-0-0 40c1b4b8 eth0 RTP H264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":false,"exit":1,"capture":0,"cpu":0.017,"rss":[1773568,14204928,14204928],"drops":["0"],"first200":[0,1,2,3,4,5,6,7,8,9,10,11,12,13,170,171,172,14,15,173,174,16,17,175,176,18,19,177,178,20,21,179,180,22,23,181,182,24,25,183,184,26,27,185,186,28,29,187,188,30,31,189,190,32,33,191,192,193,34,35,194,195,36,37,196,197,38,39,198,199,40,41,200,201,42,43,202,203,44,45,46,47,48,49,50,51,52,53,54,55,204,205,56,57,206,207,58,59,60,208,209,61,62,210,211,63,64,212,213,65,66,214,215,67,68,69,216,217,70,71,218,219,72,73,220,221,74,75,222,223,76,77,224,225,78,79,226,227,80,81,228,229,82,83,230,231,84,85,232,233,86,87,234,235,88,89,236,237,90,91,238,239,92,93,240,241,94,95,242,243,96,97,244,245,98,99,246,247,100,101,248,249,102,103,250,251,104,105,252,253,106,107,108,254,255,109,110,256,257,111],"firstDisorder":[[13,170],[172,14],[15,173],[174,16],[17,175],[176,18],[19,177],[178,20],[21,179],[180,22],[23,181],[182,24],[25,183],[184,26],[27,185],[186,28]],"inputGap":0,"packets":0,"maxRtp":0,"miss":0,"bad":0,"cc":0,"span":0,"gap":0,"probePid":1640426,"probe":[],"probeExit":1,"decode":1,"pid":"1639310 cap 1639312 log 1639314","window":0,"failure":["[CLI] realtime video graph preflight failed: InvalidArgument: RTP ingress reorder observation exceeds the receive descriptor budget"],"vlc":"35912","pics":[],"duration":"120.124"}
~~~

### ab8-16-0-1 8b49513c eth0 RTP H264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":4.06,"rss":[983040,29995008,29995008],"would_block":0,"expired_unsubmitted_datagrams":0,"submitted_after_deadline":0,"video_loss_recovery_requests":0,"errors":0,"stalledIntervals":2,"drops":["0"],"first200":[],"firstDisorder":[[17,31],[33,18],[19,34],[34,20],[21,35],[36,22],[23,37],[38,24],[25,39],[40,26],[27,41],[42,28],[29,43],[44,30],[30,45]],"inputGap":10,"packets":72857,"maxRtp":1328,"miss":0,"bad":0,"cc":0,"span":119.938,"gap":427.2,"probePid":1647113,"probe":["hevc,1280,720,3491"],"probeExit":0,"decode":0,"pid":"1639336 cap 1639338 log 1639347","window":0,"failure":[],"vlc":"6968","pics":["622D7B32DB","A90D3B4C3E","DF52968FF7"],"duration":"120.122"}
~~~

### ab8-16-1-0 40c1b4b8 wlan0 RTP H264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":1.882,"rss":[286720,30670848,30670848],"would_block":76,"expired_unsubmitted_datagrams":120,"submitted_after_deadline":0,"errors":0,"stalledIntervals":3,"drops":["0"],"first200":[],"firstDisorder":[],"inputGap":0,"packets":73749,"maxRtp":1328,"miss":120,"bad":0,"cc":9,"span":119.961,"gap":274.63,"probePid":225191,"probe":["hevc,1280,720,3507"],"probeExit":0,"decode":2,"pid":"211663 cap 211692 log 211828","window":119.63,"shared":24368,"total":24368,"holes":120,"frames":3497,"worst":274.6,"p99":103.6,"kbps":6032,"vlc":"8504","pics":["E25D26FB0B","8B52423F74","4E92C5BAE2"],"duration":"120.13"}
~~~

### ab8-16-1-1 8b49513c wlan0 RTP H264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":1.968,"rss":[774144,31100928,31100928],"would_block":61,"expired_unsubmitted_datagrams":115,"submitted_after_deadline":0,"video_loss_recovery_requests":6,"errors":0,"stalledIntervals":2,"drops":["0"],"first200":[],"firstDisorder":[],"inputGap":0,"packets":70662,"maxRtp":1328,"miss":115,"bad":0,"cc":5,"span":119.994,"gap":310.22,"probePid":225156,"probe":["hevc,1280,720,3472"],"probeExit":0,"decode":0,"pid":"212215 cap 212221 log 212340","window":119.63,"shared":24368,"total":24368,"holes":115,"frames":3461,"worst":310.2,"p99":111.1,"kbps":5756,"vlc":"34220","pics":["C5AF7BA6EB","15AE41C34A","EA1907DD60"],"duration":"120.127"}
~~~

### ab8-16-2-0 40c1b4b8 lo RTP H264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"pics":["ae7b30ea21","81908e7d1d","c2484a82ae"],"trunc":1,"cpu":1.744,"rss":[282624,30150656,30150656],"would_block":0,"expired_unsubmitted_datagrams":0,"submitted_after_deadline":0,"errors":0,"stalledIntervals":2,"drops":["0"],"first200":[],"firstDisorder":[],"inputGap":0,"packets":9792,"maxRtp":25580,"miss":0,"bad":0,"cc":0,"span":120.025,"gap":313.82,"probePid":225203,"probe":["hevc,1280,720,3494"],"probeExit":0,"decode":0,"pid":"212082 vlc 212089 child 212090 cap 212496 log 212546","window":119.67,"shared":24368,"total":24373,"holes":0,"frames":3483,"worst":313.8,"p99":84.8,"kbps":5900,"duration":"120.128"}
~~~

### ab8-16-2-1 8b49513c lo RTP H264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"pics":["91a66e6aef","df3fc66558","403106e8b6"],"trunc":1,"cpu":1.67,"rss":[851968,30568448,30568448],"would_block":0,"expired_unsubmitted_datagrams":0,"submitted_after_deadline":0,"video_loss_recovery_requests":0,"errors":0,"stalledIntervals":2,"drops":["0"],"first200":[],"firstDisorder":[],"inputGap":0,"packets":9819,"maxRtp":25580,"miss":0,"bad":0,"cc":0,"span":119.978,"gap":304.02,"probePid":225303,"probe":["hevc,1280,720,3488"],"probeExit":0,"decode":0,"pid":"212051 vlc 212075 child 212076 cap 212495 log 212516","window":119.67,"shared":24368,"total":24368,"holes":0,"frames":3477,"worst":304,"p99":91.9,"kbps":5855,"duration":"120.129"}
~~~

### ab8-17-0-0 40c1b4b8 eth0 RTP H264 720p25 转 MPEG-TS/RTP h264 1920×1080 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":3.77,"rss":[1826816,30154752,30154752],"would_block":0,"expired_unsubmitted_datagrams":0,"submitted_after_deadline":0,"errors":0,"stalledIntervals":3,"drops":["0"],"first200":[],"firstDisorder":[[12,56],[57,13],[14,58],[59,15],[16,60],[60,17],[18,61],[62,19],[20,63],[64,21],[22,65],[66,23],[24,67],[68,25],[26,69],[70,27]],"inputGap":14,"packets":73646,"maxRtp":1328,"miss":0,"bad":0,"cc":0,"span":120.049,"gap":566.68,"probePid":1662024,"probe":["h264,1920,1080,3457"],"probeExit":0,"decode":0,"pid":"1654315 cap 1654319 log 1654320","window":119.59,"shared":24183,"total":24185,"holes":0,"frames":3442,"worst":566.7,"p99":109.6,"kbps":6023,"vlc":"31620","pics":["A02044F690","57040EF632","B5653332B6"],"duration":"120.124"}
~~~

### ab8-17-0-1 8b49513c eth0 RTP H264 720p25 转 MPEG-TS/RTP h264 1920×1080 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":3.589,"rss":[1900544,29704192,29704192],"would_block":0,"expired_unsubmitted_datagrams":0,"submitted_after_deadline":0,"video_loss_recovery_requests":0,"errors":0,"stalledIntervals":3,"drops":["0"],"first200":[],"firstDisorder":[[24,40],[40,25],[26,41],[42,27],[28,43],[43,29],[30,44],[44,31],[32,45],[46,33],[34,47],[48,35],[36,49],[50,37],[38,51],[52,39]],"inputGap":16,"packets":73451,"maxRtp":1328,"miss":0,"bad":0,"cc":0,"span":120.048,"gap":566.5,"probePid":1662101,"probe":["h264,1920,1080,3441"],"probeExit":0,"decode":0,"pid":"1654177 cap 1654195 log 1654256","window":119.59,"shared":24183,"total":24183,"holes":0,"frames":3427,"worst":566.5,"p99":111.9,"kbps":5998,"vlc":"15164","pics":["E727669D92","5B753047F6","2EC0B1E658"],"duration":"120.124"}
~~~

### ab8-17-1-0 40c1b4b8 wlan0 RTP H264 720p25 转 MPEG-TS/RTP h264 1920×1080 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":1.868,"rss":[684032,30576640,30576640],"would_block":74,"expired_unsubmitted_datagrams":121,"submitted_after_deadline":0,"errors":0,"stalledIntervals":2,"drops":["0"],"first200":[],"firstDisorder":[],"inputGap":0,"packets":73837,"maxRtp":1328,"miss":121,"bad":0,"cc":7,"span":120.096,"gap":555.12,"probePid":250607,"probe":["h264,1920,1080,3460"],"probeExit":0,"decode":17,"pid":"237292 cap 237294 log 237487","window":119.65,"shared":24199,"total":24199,"holes":121,"frames":3446,"worst":555.1,"p99":112.4,"kbps":6037,"vlc":"3020","pics":["6CFAAA4784","D9A51C438C","4C95109279"],"duration":"120.123"}
~~~

### ab8-17-1-1 8b49513c wlan0 RTP H264 720p25 转 MPEG-TS/RTP h264 1920×1080 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":1.844,"rss":[4096,30961664,30961664],"would_block":69,"expired_unsubmitted_datagrams":77,"submitted_after_deadline":0,"video_loss_recovery_requests":5,"errors":0,"stalledIntervals":3,"drops":["0"],"first200":[],"firstDisorder":[],"inputGap":0,"packets":73596,"maxRtp":1328,"miss":77,"bad":0,"cc":6,"span":120.104,"gap":559.63,"probePid":250636,"probe":["h264,1920,1080,3464"],"probeExit":0,"decode":9,"pid":"237647 cap 237650 log 237672","window":119.65,"shared":24199,"total":24199,"holes":77,"frames":3449,"worst":559.6,"p99":118.1,"kbps":6016,"vlc":"33696","pics":["C29423CB2D","F7E17849AB","0A6C637E48"],"duration":"120.123"}
~~~

### ab8-17-2-0 40c1b4b8 lo RTP H264 720p25 转 MPEG-TS/RTP h264 1920×1080 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"pics":["2078434a2f","064fd32812","dcd0cbd9c1"],"trunc":1,"cpu":1.605,"rss":[1994752,30052352,30052352],"would_block":0,"expired_unsubmitted_datagrams":0,"submitted_after_deadline":0,"errors":0,"stalledIntervals":2,"drops":["0"],"first200":[],"firstDisorder":[],"inputGap":0,"packets":9398,"maxRtp":25580,"miss":0,"bad":0,"cc":0,"span":120.061,"gap":566.22,"probePid":250646,"probe":["h264,1920,1080,3463"],"probeExit":0,"decode":0,"pid":"237497 vlc 237500 child 237501 cap 237678 log 237680","window":119.6,"shared":24199,"total":24199,"holes":0,"frames":3449,"worst":566.2,"p99":77,"kbps":5999,"duration":"120.119"}
~~~

### ab8-17-2-1 8b49513c lo RTP H264 720p25 转 MPEG-TS/RTP h264 1920×1080 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"pics":["895c61ad16","9318801d8f","f0ce447666"],"trunc":1,"cpu":1.619,"rss":[1982464,30851072,30851072],"would_block":0,"expired_unsubmitted_datagrams":0,"submitted_after_deadline":0,"video_loss_recovery_requests":0,"errors":0,"stalledIntervals":3,"drops":["0"],"first200":[],"firstDisorder":[],"inputGap":0,"packets":9538,"maxRtp":25580,"miss":0,"bad":0,"cc":0,"span":120.103,"gap":565.81,"probePid":250732,"probe":["h264,1920,1080,3464"],"probeExit":0,"decode":0,"pid":"237504 vlc 237506 child 237507 cap 237679 log 237682","window":119.6,"shared":24199,"total":24199,"holes":0,"frames":3449,"worst":565.8,"p99":77.5,"kbps":5996,"duration":"120.122"}
~~~

### ab8-7-0-0 218e65d5 eth0 RTP H264 720p25 转 MPEG-TS/RTP h264 640×360 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":3.814,"rss":[1871872,30236672,30236672],"would_block":0,"expired_unsubmitted_datagrams":5,"submitted_after_deadline":2,"errors":0,"stalledIntervals":1,"drops":["0"],"first200":[],"firstDisorder":[[23,32],[34,24],[25,35],[35,26],[27,36],[37,28],[29,38],[39,30],[31,40]],"inputGap":15,"packets":70062,"maxRtp":1328,"miss":5,"bad":0,"cc":3,"span":119.814,"gap":914.14,"probePid":1675948,"probe":["h264,640,360,3359"],"probeExit":0,"decode":0,"pid":"1668113 cap 1668129 log 1668187","window":119.2,"shared":43313,"total":43320,"holes":5,"frames":3341,"worst":914.1,"p99":98,"kbps":5752,"vlc":"6776","pics":["064B916095","782E90262F","996AF9E58C"],"duration":"120.118"}
~~~

### ab8-7-0-1 8b49513c eth0 RTP H264 720p25 转 MPEG-TS/RTP h264 640×360 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":3.989,"rss":[1011712,29003776,29003776],"would_block":0,"expired_unsubmitted_datagrams":9,"submitted_after_deadline":0,"video_loss_recovery_requests":1,"errors":0,"stalledIntervals":2,"drops":["0"],"first200":[],"firstDisorder":[[11,40],[40,12],[13,41],[42,14],[15,43],[43,16],[17,44],[45,18],[19,46],[47,20],[21,48],[49,22],[23,50],[51,24],[25,52],[53,26]],"inputGap":7,"packets":70578,"maxRtp":1328,"miss":9,"bad":0,"cc":2,"span":119.314,"gap":901.18,"probePid":1675979,"probe":["h264,640,360,3378"],"probeExit":0,"decode":0,"pid":"1668224 cap 1668226 log 1668227","window":119.2,"shared":43313,"total":43328,"holes":9,"frames":3374,"worst":901.2,"p99":93.3,"kbps":5803,"vlc":"6312","pics":["35AF3EA3D6","55FFE1559A","36F026142E"],"duration":"120.116"}
~~~

### ab8-7-1-0 218e65d5 wlan0 RTP H264 720p25 转 MPEG-TS/RTP h264 640×360 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":1.971,"rss":[4096,29454336,29454336],"would_block":20,"expired_unsubmitted_datagrams":50,"submitted_after_deadline":1,"errors":0,"stalledIntervals":2,"drops":["0"],"first200":[],"firstDisorder":[],"inputGap":0,"packets":72045,"maxRtp":1328,"miss":50,"bad":0,"cc":3,"span":119.82,"gap":908.58,"probePid":274951,"probe":["h264,640,360,3434"],"probeExit":0,"decode":3,"pid":"261726 cap 261729 log 261737","window":119.71,"shared":43335,"total":43335,"holes":50,"frames":3430,"worst":908.6,"p99":86.2,"kbps":5909,"vlc":"33652","pics":["4A192E36E3","0A3AC07C53","ED5EEECD8E"],"duration":"120.115"}
~~~

### ab8-7-1-1 8b49513c wlan0 RTP H264 720p25 转 MPEG-TS/RTP h264 640×360 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":1.965,"rss":[4096,29978624,29978624],"would_block":12,"expired_unsubmitted_datagrams":21,"submitted_after_deadline":0,"video_loss_recovery_requests":1,"errors":0,"stalledIntervals":2,"drops":["0"],"first200":[],"firstDisorder":[],"inputGap":0,"packets":71289,"maxRtp":1328,"miss":21,"bad":0,"cc":1,"span":119.864,"gap":913.01,"probePid":274952,"probe":["h264,640,360,3417"],"probeExit":0,"decode":1,"pid":"261506 cap 261508 log 261637","window":119.71,"shared":43335,"total":43335,"holes":21,"frames":3411,"worst":913,"p99":99.9,"kbps":5840,"vlc":"28348","pics":["556EB60DE3","0ABD3FFD1F","17B14A203A"],"duration":"120.111"}
~~~

### ab8-7-2-0 218e65d5 lo RTP H264 720p25 转 MPEG-TS/RTP h264 640×360 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"pics":["78ffb51780","005c0eda05","68e3c43ef6"],"trunc":12,"cpu":1.745,"rss":[585728,29929472,29929472],"would_block":0,"expired_unsubmitted_datagrams":0,"submitted_after_deadline":0,"errors":0,"stalledIntervals":2,"drops":["0"],"first200":[],"firstDisorder":[],"inputGap":0,"packets":9492,"maxRtp":25580,"miss":0,"bad":0,"cc":0,"span":119.816,"gap":906.46,"probePid":275631,"probe":["h264,640,360,3427"],"probeExit":0,"decode":0,"pid":"261858 vlc 261868 child 261870 cap 262463 log 262464","window":119.7,"shared":43335,"total":43335,"holes":0,"frames":3423,"worst":906.5,"p99":91.2,"kbps":5817,"duration":"120.111"}
~~~

### ab8-7-2-1 8b49513c lo RTP H264 720p25 转 MPEG-TS/RTP h264 640×360 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"pics":["f7c91c365e","e044ea7750","ba85303065"],"trunc":8,"cpu":1.694,"rss":[835584,29962240,29962240],"would_block":0,"expired_unsubmitted_datagrams":0,"submitted_after_deadline":0,"video_loss_recovery_requests":0,"errors":0,"stalledIntervals":2,"drops":["0"],"first200":[],"firstDisorder":[],"inputGap":0,"packets":9369,"maxRtp":25580,"miss":0,"bad":0,"cc":0,"span":119.865,"gap":916.01,"probePid":275621,"probe":["h264,640,360,3400"],"probeExit":0,"decode":0,"pid":"261608 vlc 261612 child 261613 cap 262213 log 262374","window":119.7,"shared":43335,"total":43335,"holes":0,"frames":3394,"worst":916,"p99":99.9,"kbps":5746,"duration":"120.113"}
~~~

### ab8-9-0-0 218e65d5 eth0 RTP H264 720p25 转 MPEG-TS/RTP h264 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":3.925,"rss":[663552,29872128,29872128],"would_block":0,"expired_unsubmitted_datagrams":159,"submitted_after_deadline":0,"errors":0,"stalledIntervals":2,"drops":["0"],"first200":[],"firstDisorder":[[19,32],[33,20],[21,34],[35,22],[23,36],[37,24],[25,38],[39,26],[27,40],[41,28],[29,42],[43,30],[31,44]],"inputGap":13,"packets":71414,"maxRtp":1328,"miss":159,"bad":0,"cc":8,"span":119.613,"gap":833.38,"probePid":1690952,"probe":["h264,1280,720,3374"],"probeExit":0,"decode":0,"pid":"1683156 cap 1683158 log 1683164","window":119.21,"shared":43512,"total":43518,"holes":159,"frames":3362,"worst":833.4,"p99":94.2,"kbps":5850,"vlc":"29772","pics":["927DAF9FAD","53C8721245","22D2FF2151"],"duration":"120.104"}
~~~

### ab8-9-0-1 8b49513c eth0 RTP H264 720p25 转 MPEG-TS/RTP h264 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":4.043,"rss":[737280,30126080,30126080],"would_block":0,"expired_unsubmitted_datagrams":115,"submitted_after_deadline":0,"video_loss_recovery_requests":7,"errors":0,"stalledIntervals":3,"drops":["0"],"first200":[],"firstDisorder":[[19,31],[33,20],[21,34],[34,22],[23,35],[36,24],[25,37],[38,26],[27,39],[40,28],[30,41]],"inputGap":10,"packets":72317,"maxRtp":1328,"miss":114,"bad":0,"cc":7,"span":120.113,"gap":699.73,"probePid":1690988,"probe":["h264,1280,720,3430"],"probeExit":0,"decode":0,"pid":"1683185 cap 1683187 log 1683188","window":119.21,"shared":43512,"total":43521,"holes":114,"frames":3403,"worst":699.7,"p99":95,"kbps":5899,"vlc":"31428","pics":["70D7F40A25","3976E24BDE","DB608F69F6"],"duration":"120.101"}
~~~

## 定向验证发送端刷新

按用户要求第 9 和 10 轮改为仅 .229 eth0 上 218e65d5 与 8b49513c 同时启动 CLI。第 8、11、12 轮未运行。使用既有参数及截止时间，停顿针对整个测试进程，不能等同于仅发送线程遇阻。每次核对进程名和 media-id 后向本轮两个 PID 发 SIGSTOP，155 ms 后 finally 发 SIGCONT。相对定时起点 11、21.65、32.3、43、53.65、64.3、75、85.65、96.3 秒。第 9 轮控制 PID 1684329，供源控制 289170。

按抓包重组 PID 257 视频 PES，从视频 CC 跳变后的首个有效载荷算起，到后续 CC 连续 IDR PES 最后一个 TS 包为止。用下一 PES 起点确认边界。每个事件行给出序号、相对恢复的 CC 跳变时刻、后继 IDR 首末时刻、编码器刷新日志时刻、fanout 压力时刻，单位 ms。IDR 行为累计 CC 跳变数、是否仍待恢复、各段耗时。两段依次为旧版及新版。只比较同次暂停后 200 ms 内双方都有 CC 跳变的事件。此法可能遗漏恰好丢失 16 的倍数个 TS 包，不等价于接收端解码耗时。

~~~text
1 [6.9] 572.4 623.0 [] []
2 [10.5] 815.9 846.7 [] []
3 [9.7] 1070.8 1112.5 [] []
4 [7.8] 1597.7 1644.6 [] []
5 [7.6] 1367.5 1437.2 [] []
6 [] 1138.0 1216.6 [] []
7 [7.1] 89.9 168.8 [] [129.6]
8 [6.0] 396.4 453.2 [] []
9 [2.8] 213.4 265.3 [] []
IDR 8 False [616.1, 836.2, 1102.9, 1636.8, 1429.6, 161.7, 447.2, 262.5]
1 [] 170.0 222.3 [13.7] []
2 [8.9] 84.9 128.1 [10.5] []
3 [14.5] 62.0 118.7 [45.8] []
4 [8.4] 195.0 240.2 [14.1] []
5 [14.5] 14.5 114.3 [] []
6 [5.4] 205.4 275.5 [9.0] []
7 [6.3] 307.7 368.0 [41.6] [128.6]
8 [5.2] 66.9 130.3 [6.3] []
9 [] 236.0 282.9 [8.9] [-196.1]
IDR 7 False [119.2, 104.2, 231.8, 99.8, 270.1, 361.7, 125.1]
~~~

第 9 轮可配对 2、3、4、5、7、8，旧版中位数 969.55 ms，新版 122.15 ms，新版 5 次更快。第 7 次有 fanout 压力且旧版更快。第 5 次新版未看到同时的刷新日志，不能逐个归因。入口不完全相同。

### ab8-10-0-0 218e65d5 eth0 RTP H264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":4.095,"rss":[1196032,30064640,30064640],"would_block":0,"expired_unsubmitted_datagrams":0,"submitted_after_deadline":0,"errors":0,"stalledIntervals":2,"drops":["0"],"first200":[],"firstDisorder":[[19,31],[32,20],[21,33],[34,22],[23,35],[36,24],[25,37],[38,26],[27,39],[40,28],[29,41],[42,30],[30,43]],"inputGap":0,"packets":74134,"maxRtp":1328,"miss":0,"bad":0,"cc":0,"span":119.764,"gap":233.47,"probePid":1701501,"probe":["hevc,1280,720,3522"],"probeExit":0,"decode":0,"pid":"1693608 cap 1693610 log 1693627","window":119.62,"shared":43456,"total":43456,"holes":0,"frames":3516,"worst":233.5,"p99":68.7,"kbps":6088,"vlc":"27932","pics":["9349070C2D","EFA8FBEEA4","00DED21F31"],"duration":"120.105"}
~~~

### ab8-10-0-1 8b49513c eth0 RTP H264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":4.065,"rss":[1880064,29642752,29642752],"would_block":0,"expired_unsubmitted_datagrams":0,"submitted_after_deadline":0,"video_loss_recovery_requests":0,"errors":0,"stalledIntervals":2,"drops":["0"],"first200":[],"firstDisorder":[[9,67],[69,10],[66,70]],"inputGap":0,"packets":74472,"maxRtp":1328,"miss":0,"bad":0,"cc":0,"span":119.721,"gap":233.39,"probePid":1701772,"probe":["hevc,1280,720,3521"],"probeExit":0,"decode":0,"pid":"1693580 cap 1693582 log 1693584","window":119.62,"shared":43456,"total":43456,"holes":0,"frames":3518,"worst":233.4,"p99":66.7,"kbps":6109,"vlc":"18296","pics":["23318FC414","FF33D7947C","7527E41735"],"duration":"120.104"}
~~~

更正：第 10 轮暂停控制 PID 1694870 提前退出，未记录暂停，供源控制 306012。本轮不得用于受控恢复统计。第 22 轮使用与第 10 轮相同参数、端口和版本重新执行，SSRC 8153220/8153221。

### ab8-22-0-0 218e65d5 eth0 RTP H264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":4.322,"rss":[1949696,29745152,29745152],"would_block":0,"expired_unsubmitted_datagrams":0,"submitted_after_deadline":0,"errors":0,"stalledIntervals":2,"drops":["0"],"first200":[],"firstDisorder":[[17,31],[31,18],[25,32],[33,26],[27,34],[36,28],[29,37],[37,30],[30,38]],"inputGap":41,"packets":72239,"maxRtp":1328,"miss":0,"bad":0,"cc":0,"span":119.925,"gap":866.64,"probePid":1710929,"probe":["hevc,1280,720,3411"],"probeExit":0,"decode":0,"pid":"1703074 cap 1703076 log 1703081","window":0,"failure":[],"vlc":"20548","pics":["9E8AA95CF1","26A686658F","FB4D955087"],"duration":"120.091"}
~~~

### ab8-22-0-1 8b49513c eth0 RTP H264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":false,"exit":1,"capture":0,"cpu":0.027,"rss":[1900544,14430208,14430208],"drops":["0"],"first200":[0,1,2,3,4,5,6,7,8,9,135,136,137,138,10,11,12,139,13,14,140,141,15,16,142,143,17,18,144,145,19,20,146,147,21,22,148,149,23,24,150,151,25,26,152,153,27,28,154,155,29,30,156,157,31,32,158,159,33,34,160,161,35,36,162,163,37,38,164,165,39,40,166,167,41,42,168,169,43,44,170,171,45,46,172,173,47,48,174,175,49,50,176,177,51,52,178,179,53,54,180,181,55,56,182,183,57,58,184,185,59,60,186,187,61,62,188,63,64,65,66,67,68,69,70,71,72,73,74,75,76,77,78,79,80,81,82,83,84,85,86,87,88,89,90,91,92,93,94,95,96,97,98,99,100,101,102,103,104,105,106,107,108,109,110,111,112,113,114,115,116,117,118,119,120,121,122,123,124,125,126,127,128,129,130,131,132,133,134,189,190,191,192,193,194,195,196,197,198,199],"firstDisorder":[[9,135],[138,10],[12,139],[139,13],[14,140],[141,15],[16,142],[143,17],[18,144],[145,19],[20,146],[147,21],[22,148],[149,23],[24,150],[151,25]],"inputGap":0,"packets":0,"maxRtp":0,"miss":0,"bad":0,"cc":0,"span":0,"gap":0,"probePid":1704196,"probe":[],"probeExit":1,"decode":1,"pid":"1703109 cap 1703113 log 1703116","window":0,"failure":["[CLI] realtime video graph preflight failed: InvalidArgument: RTP ingress reorder observation exceeds the receive descriptor budget"],"vlc":"33016","pics":[],"duration":"120.091"}
~~~

第 22 轮新版预检失败，暂停控制 1705247 校验到进程已退出而停止，供源控制 321856，不能用于恢复比较。第 28 轮 HEVC、第 27 轮 H.264 为补充诊断：摄像机向 .229:61888 单路发送，SSRC=8153000+10n。板上 UDP 接收器每包交替先后顺序向 61982、61992 复制原始数据，不解码、不修复输入。两路共用第一路供源时间。仅为验证视频过期恢复，不替代真实网络预检失败。

### ab8-28-0-0 218e65d5 eth0 RTP H264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":3.792,"rss":[1871872,30339072,30339072],"would_block":0,"expired_unsubmitted_datagrams":161,"submitted_after_deadline":0,"errors":0,"stalledIntervals":2,"drops":["0"],"first200":[],"firstDisorder":[[20,46],[47,21],[22,48],[50,23],[24,51],[52,25],[26,53],[54,27],[28,55],[56,29],[30,57],[58,31],[33,59],[60,34],[35,61],[62,36]],"inputGap":2,"packets":71704,"maxRtp":1328,"miss":161,"bad":0,"cc":8,"span":119.792,"gap":749.54,"probePid":1720347,"probe":["hevc,1280,720,3410"],"probeExit":0,"decode":0,"pid":"1711628 cap 1711645 log 1711716","window":119.67,"shared":43598,"total":43598,"holes":161,"frames":3405,"worst":749.5,"p99":94.8,"kbps":5872,"vlc":"19656","pics":["B981A7280C","5233F7B096","7FFBE34FA2"],"duration":"120.094"}
~~~

### ab8-28-0-1 8b49513c eth0 RTP H264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":3.934,"rss":[958464,29736960,29736960],"would_block":0,"expired_unsubmitted_datagrams":176,"submitted_after_deadline":0,"video_loss_recovery_requests":9,"errors":0,"stalledIntervals":2,"drops":["0"],"first200":[],"firstDisorder":[[20,46],[47,21],[22,48],[50,23],[24,51],[52,25],[26,53],[54,27],[28,55],[56,29],[30,57],[58,31],[33,59],[60,34],[35,61],[62,36]],"inputGap":2,"packets":71354,"maxRtp":1328,"miss":176,"bad":0,"cc":8,"span":119.789,"gap":773.79,"probePid":1719910,"probe":["hevc,1280,720,3412"],"probeExit":0,"decode":0,"pid":"1711973 cap 1711977 log 1711978","window":119.67,"shared":43598,"total":43598,"holes":176,"frames":3408,"worst":773.8,"p99":90,"kbps":5849,"vlc":"28620","pics":["FC5E61EC0F","621592FC84","BC341D22A5"],"duration":"120.094"}
~~~

### 第 28 轮同源证据

控制 PID 1713678，供源 PID 336982。首行复制进程，以下按到达顺序对 UDP 长度及完整 RTP 报文串联做 SHA-256。其后同第 9 轮格式，先旧后新。

~~~text
1712540 ready
forwarded 43598
43598 bd28130b051be50de9de98f8bf7ae896b454a658af54b345d6d2fb894bb28ab7
43598 bd28130b051be50de9de98f8bf7ae896b454a658af54b345d6d2fb894bb28ab7

1 [9.4] 1470.8 1520.5 [] []
2 [35.5] 1505.5 1544.7 [] []
3 [] 1439.0 1498.4 [] []
4 [7.9] 1016.4 1091.3 [] []
5 [6.3] 633.7 715.2 [] []
6 [15.8] 1167.1 1242.1 [] []
7 [7.5] 869.4 950.8 [] []
8 [4.8] 34.3 105.2 [] []
9 [5.2] 234.3 317.4 [] []
IDR 8 False [1511.1, 1509.2, 1083.4, 708.9, 1226.3, 943.3, 100.4, 312.2]
1 [9.3] 80.1 126.0 [46.8] []
2 [34.8] 76.3 123.8 [45.4] []
3 [13.8] 21.5 89.7 [15.6] []
4 [12.6] 183.3 256.1 [14.6] []
5 [6.1] 167.3 236.5 [44.3] []
6 [36.4] 303.1 390.4 [90.4] []
7 [5.6] 33.2 121.9 [5.9] []
8 [] 33.7 105.3 [28.3] []
9 [9.4] 101.7 178.4 [10.7] []
IDR 8 False [116.6, 89.0, 75.9, 243.5, 230.4, 354.1, 116.3, 169.0]
~~~

配对事件 1、2、4、5、6、7、9。分别以已显示的端点时间相减，旧版、新版中位数 1083.4、169 ms，新版较快 7 次。

### ab8-27-0-0 218e65d5 eth0 RTP H264 720p25 转 MPEG-TS/RTP h264 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":3.623,"rss":[1773568,31137792,31137792],"would_block":0,"expired_unsubmitted_datagrams":157,"submitted_after_deadline":1,"errors":0,"stalledIntervals":3,"drops":["0"],"first200":[],"firstDisorder":[[25,35],[36,26],[27,37],[38,28],[29,39],[40,30],[31,41],[42,32],[33,43],[44,34],[34,45]],"inputGap":9,"packets":73734,"maxRtp":1328,"miss":156,"bad":0,"cc":8,"span":119.969,"gap":326.35,"probePid":1736584,"probe":["h264,1280,720,3501"],"probeExit":0,"decode":0,"pid":"1720932 cap 1720934 log 1720997","window":119.69,"shared":43411,"total":43411,"holes":156,"frames":3492,"worst":326.4,"p99":108.7,"kbps":6032,"vlc":"28624","pics":["13260F7AA1","43585D4EA1","F187255062"],"duration":"120.105"}
~~~

### ab8-27-0-1 8b49513c eth0 RTP H264 720p25 转 MPEG-TS/RTP h264 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":3.68,"rss":[1949696,30744576,30744576],"would_block":0,"expired_unsubmitted_datagrams":213,"submitted_after_deadline":1,"video_loss_recovery_requests":9,"errors":0,"stalledIntervals":2,"drops":["0"],"first200":[],"firstDisorder":[[25,35],[36,26],[27,37],[38,28],[29,39],[40,30],[31,41],[42,32],[33,43],[44,34],[34,45]],"inputGap":9,"packets":71791,"maxRtp":1328,"miss":213,"bad":0,"cc":9,"span":119.983,"gap":325.04,"probePid":1736181,"probe":["h264,1280,720,3496"],"probeExit":0,"decode":0,"pid":"1721045 cap 1721064 log 1721118","window":119.69,"shared":43411,"total":43411,"holes":213,"frames":3486,"worst":325,"p99":107.2,"kbps":5867,"vlc":"33824","pics":["E3CF584EFF","0C82AB0A42","0B76187B46"],"duration":"120.105"}
~~~

### 第 27 轮同源证据

控制 PID 1722663，供源 PID 352320。首行复制进程，以下按到达顺序对 UDP 长度及完整 RTP 报文串联做 SHA-256。其后同第 9 轮格式，先旧后新。

~~~text
1721988 ready
forwarded 43411
43411 9bab5fb11749ac4376bf2735b806eb5fb921058029d0c51757beb382703d66d6
43411 9bab5fb11749ac4376bf2735b806eb5fb921058029d0c51757beb382703d66d6

1 [13.4] 1110.8 1220.0 [] []
2 [] 540.5 643.7 [] [56.4]
3 [8.7] 906.8 991.9 [] []
4 [6.6] 374.2 469.5 [] []
5 [5.4] 1827.5 1930.6 [] []
6 [5.7] 1444.3 1556.8 [] []
7 [11.2] 1073.1 1176.6 [] []
8 [8.4] 13.3 96.6 [] []
9 [8.0] 1011.6 1083.2 [] []
IDR 8 False [1206.6, 983.2, 462.9, 1925.2, 1551.1, 1165.4, 88.2, 1075.2]
1 [12.4] 210.0 319.1 [13.7] []
2 [9.7, 21.0] 237.2 343.2 [2.4, 44.4] []
3 [6.0] 76.3 167.3 [43.6] []
4 [4.9] 103.5 209.0 [8.4] []
5 [3.9] 73.0 180.4 [4.7] []
6 [] 178.3 280.4 [12.9] []
7 [12.7] 273.0 389.8 [14.9] []
8 [10.7] 155.0 241.5 [10.6] [88.6]
9 [7.8] 66.3 170.2 [12.1] []
IDR 9 False [306.7, 333.6, 161.3, 204.1, 176.5, 377.1, 230.8, 162.3]
~~~

配对事件 1、3、4、5、7、8、9。分别以已显示的端点时间相减，旧版、新版中位数 1075.2、204.1 ms，新版较快 6 次。

## 结论

第 27、28 轮同一台 .229 上，218e65d5 和 8b49513c 各自每轮接收的数据报在抓包点字节和顺序一致。H.264 7 对有 6 对新版更快，中位数缩短 81%。第 8 次旧版已有紧邻 IDR，88.2 ms 快于新版 230.8 ms。HEVC 7 对全部新版更快，中位数缩短 84%。18 次暂停有 14 次满足双侧视频 CC 跳变条件。该证据支持发送侧丢失后更早发完可识别 IDR，不能证明播放端冻结时间等比例缩短。整轮过期未提交包数 H.264 为 157→213，HEVC 为 161→176，未见过期数下降。两版本还包含调度观测与编码分支 IDR 标识变化，未单独开关单行逻辑。第 3 至 5 轮预检以及回环 VLC 截断问题仍保留，未判整体验收通过。
