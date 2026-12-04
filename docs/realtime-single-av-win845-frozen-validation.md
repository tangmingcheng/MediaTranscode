# WIN845 单源双代 Windows Release 复验

冻结提交 `bad30068b0dfc4df91025a4ab1ff418428b6afd2`。独立工作树的 Release realtime CLI SHA-256 为 `5040DF9B9028A7B304AC2CB067BB47E0AD13F9AA073A4A8381E74D5FB527FE1A`。首次沙箱配置的 MSVC 自检报 C1902；切换本机编译环境后，全量配置和编译均退出 0。WIN842 产物另存原位置。

两代均输入 120 秒 1280×720p30 H.264 与 44.1 kHz 双声道 AAC RTP，输出 3840×2160p30 H.264 VBR 8–12 Mbps 和 AAC 192 kbps，经 MPEG-TS/RTP 至 VLC。现场 PID 为 dumpcap 14560、VLC 4104、CLI 13972、第一代 FFmpeg 22248。

## 实际命令

```powershell
$p=Start-Process -FilePath 'D:/Wireshark/dumpcap.exe' -ArgumentList '-i "\Device\NPF_Loopback" -f "udp and (dst portrange 42872-42873 or dst portrange 61020-61023)" -a duration:275 -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win845.pcapng -q' -WindowStyle Hidden -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win845-capture.log' -PassThru; $p.Id

$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win845-vlc.log --extraintf=rc --rc-host=127.0.0.1:42874 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-win845-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=150 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-win845-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win845-received.ts}}" --sout-keep rtp://@:42872' -WindowStyle Hidden -PassThru; $p.Id

$env:Path='D:/mabs/local64/bin-video;'+$env:Path; $p=Start-Process 'D:/Code/MyCode/MediaTranscode/out/win845/out/build/x64-release/media_transcode_realtime_video_cli.exe' -ArgumentList '--media-id single-win845 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://127.0.0.1:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp "profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210" --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 42872 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win845.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win845-cli.log' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win845-cli-error.log' -PassThru; $p.Id

foreach ($generation in 1,2) {$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://127.0.0.1:61020?rtcpport=61021&pkt_size=1200&localaddr=127.0.0.1" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://127.0.0.1:61022?rtcpport=61023&pkt_size=1200&localaddr=127.0.0.1"' -WindowStyle Hidden -RedirectStandardOutput ('D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win845-source'+$generation+'.out') -RedirectStandardError ('D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win845-source'+$generation+'.log') -PassThru; $p.Id; $p.WaitForExit(); $p.ExitCode; if ($p.ExitCode -ne 0){break}}
```

## 结果

两代 FFmpeg 均自然退出 0。第二代 PID 33580。发送器两代 deadline_misses=0，CLI 停源后以 ProgressTimeout 自行结束，workerErrors=0，最终队列 0，193303 次 payload 预留与释放相等。CLI 平均与峰值整机 CPU 为 0.898%／3.979%，工作集初始／最终／峰值为 156872704／280494080／305704960 B。

抓包 424307、丢弃 0；输出 RTP 200351 个，序号无中断。以两代边界拆分，跨代 RTP 58700→58701，间隔 198.7362 ms。线端视频分别严格解码 3600、3570 帧，音频均严格解码成功。每代视频最大 PTS 间隔 33.334 ms、音频 23.223 ms；代间视频 212.144 ms、音频 199.300 ms。按 30 秒分窗，音频相对视频交织 PTS 差中位值分别为 55.04/55.07/55.04/55.00 与 55.06/55.06/55.03/55.06 ms。

VLC 录像含 7164 个视频包，第二代较线端少 6 个；严格视频解码时 rawvideo 输出报告重复 DTS，录像 AAC 严格解码报 Invalid data found，错误码 -1094995529。现场共 51 张 VLC 周期快照。VLC 报迟显 45 ms 一次、可能迟显 11 ms 一次。对线端及录像画面各代五个位置作灰度帧对齐，源偏移分别为 0 和 +30 帧。各代线端与录像分别有 22 段至少六个间隔的低运动；第二代约第 787–794 帧出现一段与对齐原片不完全一致的低运动。完整播放器验收未通过。

离线命令中的 FILE 分别取各代线端 TS、VLC 接收 TS；原片参与灰度对齐。

~~~
D:/mabs/local64/bin-video/ffmpeg.exe -v error -nostdin -xerror -err_detect explode -threads 6 -i FILE -map 0:v:0 -fps_mode passthrough -filter_threads 2 -vf scale=64:36:flags=area,format=gray -f rawvideo -
D:/mabs/local64/bin-video/ffmpeg.exe -v error -nostdin -xerror -err_detect explode -threads 6 -i FILE -map 0:a:0 -f null -
D:/mabs/local64/bin-video/ffprobe.exe -v quiet -show_streams -show_packets -show_entries stream=index,codec_type:packet=stream_index,pts_time,dts_time -of json FILE
~~~
