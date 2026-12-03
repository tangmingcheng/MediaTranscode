# WIN835 最终节目时钟门禁与视频尾部诊断

2026-12-03，T-ROG。a9415190 独立工作树、VS2026 Release 全量重建成功。两轮独立 120 秒 H.264 1280×720p30、AAC 44100 Hz 双声道 RTP 源；realtime CLI 输出 MPEG-TS/RTP H.264 3840×2160p30 VBR 8–12 Mb/s、AAC CBR 目标 192 kb/s。

## 跨代时钟与现场画面

- PID 依次为 dumpcap 15836、VLC 7404、CLI 12344、FFmpeg 34604/27024。两源和抓包均自然退出 0，CLI 末次停流自然退出 1，NotInitialized: realtime runtime made no progress before timeout，两次 AAC 关闭各有两帧在队列。CLI 整机平均 CPU 1.072989%、峰值 4.292929%，初始/末次/峰值工作集 157491200/287256576/306081792 B。
- 捕获 420355 个包、丢弃 0。输出 SSRC 847843178，两代 99237/97160 个 RTP，共 196397 个、序号无断点。58 个 RTCP SR 的包与负载字节计数全部与实际发包一致。跨代序号 30901→30902，墙钟 1.179037 秒，外层时间戳前进 102940 个 90 kHz 刻度。展开回绕后的 PCR 前进 1.181543 秒，视频 PTS/DTS 前进 1.183533 秒、音频 PTS/DTS 前进 1.202500 秒。各代内均未回退，Windows 的跨代正常重入时钟观测通过。
- 现场 VLC 每 150 帧留取一张原生场景快照，共 50 张；新代首个输出包前 1.720 秒和后 3.281、8.963 秒均写出有运动内容的画面，连续图像灰度平均绝对差中位值 13.98/255。约 5 秒的快照周期内，仅开播和停源后存在大于 6 秒的间隔，停源后的最后两张相同。本轮有一次 44 ms 迟显、四次硬解图像分配失败，没有超过 5 秒的迟到提示。现场短暂冻结与持续 A/V 播放偏差未直接实测。

## 源端与网卡尾部

依次从输入抓包解 RTP、STAP-A、FU-A。两代各 106671 个视频包、5229 个音频包，视频各 3600 个 marker，序列连续且无未闭合 FU。输入视频末包序号分别为 41670、45190。两个末 AU 的 VCL 都与原片 PTS 119.966667 秒处的 25271 字节 VCL 逐字节相同，SHA-256 为 483b561a5c26ab951ae82466db50c74e736f6da836d2cdf5218a1a2365fabdd2。

按相同输出 SSRC 的唯一长间隔分出两代 TS，独立解码，并为每代仅删除最后一个视频 PES 起点至 EOF 再作同条件严格解码。零起点位置均为对应代网卡 TS 的字节偏移。

| 代 | 最后 AU PTS/DTS 秒 | TS 偏移 | RTP 序号范围 | 收到的 PES 视频负载 | 全段 / 去末 AU 严格视频解码 |
|---|---:|---:|---|---:|---|
| 1 | 118.993000 | 120830796 | 30886–30901 | 20594 B | 失败 / 0 |
| 2 | 238.609867 | 118109496 | 62521–62525 | 6426 B | 失败 / 0 |

两个末 PES 的 packet_length 都为 0（视频可不声明长度）。最后连续 112/35 个 TS 包完全属于对应视频 PID；两轮都停在仅有负载的整 TS 包。二代单线程 -debug_ts 显示首个致命宏块解码错误紧随第 3554 个包 PTS 238.609867。末个 slice 的完整编码器原始长度未记录，不能靠 0 长度字段单独检验完整性。发送节点在第 1 次 purge 记录 last_materialized_sequence=99285、last_submitted_sequence=99266，撤销 19 个报、24636 个线字节；第 2 次分别为 97213、97189，撤销 24 个报、32168 个线字节。各代已提交全局序号还含 RTCP，与 RTP 序号是不同计数空间。已完整接收到输入尾、网络无序号缺口、下游提交前缀后撤销余项及去末 AU 对照，共同指向发送尾部可见半个视频访问单元。已撤销报的负载未捕获，不能重建被截去的精确字节数。

二代开始还存在独立的随机接入问题：前两帧均仅有 SEI 和非 IDR slice，PTS 120.176533/120.209867，TS 偏移 1316/55272，RTP 起包 30906/30949。第三帧 PTS 120.243200、偏移 79712、RTP 起包 30970 才包含 SPS、PPS 和 IDR。去末 AU 后该段严格解码退出 0，初始探测仍报 non-existing PPS 0 referenced 和 decode_slice_header error。

整条网卡 TS 的 AAC 严格解码退出 0，两份分代 AAC 也退出 0；整段 H.264 严格解码失败。VLC 录像 H.264 与 AAC 严格解码均失败，前者有宏块错误，后者报 Input buffer exhausted before END element found。完整媒体收尾仍未通过。

## 实际命令

~~~powershell
$p=Start-Process -FilePath 'D:/Wireshark/dumpcap.exe' -ArgumentList '-i "\Device\NPF_Loopback" -f "udp and (dst portrange 42872-42873 or dst portrange 61020-61023)" -a duration:275 -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win835.pcapng -q' -WindowStyle Hidden -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win835-capture.log' -PassThru
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win835-vlc.log --extraintf=rc --rc-host=127.0.0.1:42874 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-win835-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=150 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-win835-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win835-received.ts}}" --sout-keep rtp://@:42872' -WindowStyle Hidden -PassThru
$env:Path='D:/mabs/local64/bin-video;'+$env:Path; $p=Start-Process 'D:/Code/MyCode/MediaTranscode/out/win835/out/build/x64-release/media_transcode_realtime_video_cli.exe' -ArgumentList '--media-id single-win835 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://127.0.0.1:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp "profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210" --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 42872 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win835.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win835-cli.log' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win835-cli-error.log' -PassThru
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://127.0.0.1:61020?rtcpport=61021&pkt_size=1200&localaddr=127.0.0.1" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://127.0.0.1:61022?rtcpport=61023&pkt_size=1200&localaddr=127.0.0.1"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win835-source1.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win835-source1.log' -PassThru
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://127.0.0.1:61020?rtcpport=61021&pkt_size=1200&localaddr=127.0.0.1" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://127.0.0.1:61022?rtcpport=61023&pkt_size=1200&localaddr=127.0.0.1"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win835-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win835-source2.log' -PassThru
~~~

对 wire、gen1、gen2、received 分别以 v:0、a:0 严格解码；去除末 AU 的两份文件按 v:0 执行。另以单线程重跑二代视频以定位错误提交包。

~~~text
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -v error -xerror -err_detect explode -threads 6 -i FILE -map 0:STREAM -filter_threads 2 -f null -
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -v verbose -debug_ts -xerror -err_detect explode -threads 1 -i D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win835-gen2.ts -map 0:v:0 -filter_threads 2 -f null -
D:/mabs/local64/bin-video/ffprobe.exe -v quiet -select_streams v:0 -show_entries packet=pos,pts_time,dts_time,size,flags -of json FILE
~~~

核对本轮 PID 已退出，按清单清理 66 个临时产物和本轮隔离树，原片保留。
