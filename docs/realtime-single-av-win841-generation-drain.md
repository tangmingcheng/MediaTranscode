# WIN841 单源 RTP H.264/AAC 至 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps TS/RTP

Release 全量重建成功。CLI 于 13:12:27 生成，7,853,056 B，SHA-256 `5D7C05D2E9D86A097B36DE298D23C6CC9C61235E46E0A0B4567B7252C9098307`。路由源码 blob 4ff01df，修改于 13:07:17；RawRtpInputNode 对象生成于 13:09:10，早于 13:12:44 的 PT 修正。该产物覆盖路由修复，最终输入修正须用后续冻结产物验证。

## 两代输出

- 回环抓包 17244、VLC 35012、CLI 32656、FFmpeg 34936/16052。两个 FFmpeg 自然退出 0，各发送视频 106671、音频 5229 个 RTP。dumpcap 退出 0，捕获 424310，丢弃 0。编码首帧 token 分别为 1 和 3601，首包 key_flag 均为 1。
- 两代输出 RTP 100529/99823 个，合计载荷 244013096 B，序号中断 0，58 个 RTCP SR 计数均吻合。跨代序号 60392→60393，间隔 175.2152 ms。内层视频 PTS 增加 17123/90000 秒，音频 PTS 增加 15877/90000 秒，PCR 增加 4155566/27000000 秒。两代线端 TS 分别严格解码视频、音频，四次均退出 0。VLC 录像视频、音频严格解码均退出 0，null 输出有非单调 DTS 提示。
- VLC 49 张原生快照，相邻灰度平均绝对差中位数 17.22/255，全轮最小 6.40，代际附近的四个差值为 18.34、18.23、6.40、8.49。VLC 一次迟显 44 ms，另一次提示可能迟显 10 ms。采样间隔约五秒，不能据此排除帧级短暂停顿。
- 末代编码器报告 received_eof=1。最终 workerErrors=0、队列为空、graph payload 释放/预留均为 192918。整机进程 CPU 平均 1.048889%，峰值 5.390836%，初始/最终/峰值工作集 156491776/281071616/306749440 B。第一代离线解码有约九秒与第二代播放重叠，CPU 本轮仅作观测。
- 两代媒体排空后，约五秒无新输入；CLI 自然退出 1，原错 `NotInitialized: realtime runtime made no progress before timeout`。该结果对应 ProgressTimeout，未发生 caller_stop，未报告整个会话 source completed。第二代重入、输出和严格解码得到了验证。

## 实际执行命令

```powershell
$p=Start-Process -FilePath 'D:/Wireshark/dumpcap.exe' -ArgumentList '-i "\Device\NPF_Loopback" -f "udp and (dst portrange 42872-42873 or dst portrange 61020-61023)" -a duration:275 -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win841.pcapng -q' -WindowStyle Hidden -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win841-capture.log' -PassThru

$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win841-vlc.log --extraintf=rc --rc-host=127.0.0.1:42874 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-win841-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=150 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-win841-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win841-received.ts}}" --sout-keep rtp://@:42872' -WindowStyle Hidden -PassThru

$env:Path='D:/mabs/local64/bin-video;'+$env:Path; $p=Start-Process 'D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe' -ArgumentList '--media-id single-win841 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://127.0.0.1:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp "profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210" --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 42872 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win841.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win841-cli.log' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win841-cli-error.log' -PassThru

$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://127.0.0.1:61020?rtcpport=61021&pkt_size=1200&localaddr=127.0.0.1" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://127.0.0.1:61022?rtcpport=61023&pkt_size=1200&localaddr=127.0.0.1"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win841-source1.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win841-source1.log' -PassThru

$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://127.0.0.1:61020?rtcpport=61021&pkt_size=1200&localaddr=127.0.0.1" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://127.0.0.1:61022?rtcpport=61023&pkt_size=1200&localaddr=127.0.0.1"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win841-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win841-source2.log' -PassThru
```

以下命令对 wire1.ts、wire2.ts 和 received.ts 分别选择视频、音频。

```text
D:/mabs/local64/bin-video/ffmpeg.exe -v error -nostdin -xerror -err_detect explode -threads 6 -i FILE -map 0:STREAM -filter_threads 2 -f null -
```

按清单删除 68 个 WIN841 实流临时文件，复查剩余 0 个，原片保留。
