# RK816 单源 RTP H.264/AAC 至 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP

目标代码为 67f80dc9，在原项目增量构建。Windows 播放端使用原规格 VLC 和物理网卡接收抓包，120 秒源不循环。

```powershell
& 'D:/Wireshark/dumpcap.exe' -i '\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}' -s 0 -f 'udp and dst host 192.168.96.122 and dst port 42868' -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk816.pcapng -a duration:250
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk816-vlc.log --extraintf=rc --rc-host=127.0.0.1:42870 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk816-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk816-received.ts}}" --sout-keep rtp://@:42868' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk816-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk816-source2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
```

```bash
/home/tang/MediaTranscode-composition-09093919/out/build/rk-release/media_transcode_realtime_video_cli --media-id single-rk816 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42868 --sdp output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 <control >cli.log 2>cli-error.log & cli=$!
```

## 结果

- 增量全八核构建 151/151，退出 0。目标机源码按 58412733 原文或 67f80dc9 新文逐项核对，20 个文件均匹配后同步。使用既有目标依赖环境，未修改 FFmpeg 或发布目录。
- CLI PID 2809454，FFmpeg PID 36644，VLC PID 10340。源自然退出 0，CLI 停源后自行退出 1，原错误为 "NotInitialized: realtime runtime made no progress before timeout"，AAC 关闭时剩 2 帧。视频收到并接受 3599 个包，解码发布 3598 帧。首个有效 AAC 包前提交 3 帧并接收 1 个 priming 包。
- CLI 平均占整机 CPU 11.630103%，峰值工作集 38744064 B，发送期限超限 0，缓冲丢弃 0。最终图负载预约与释放均为 101735。末次 A/V 滤波相差 22676 ns。
- 接收网卡捕获 116527 个 PT33 数据报，网卡报告丢包 0，RTP 序号断点 0。重建 MPEG-TS 共 143580112 B。H.264 视频 3573 包、119.100 秒，AAC 音频 5129 包、119.095133 秒，分别严格解码退出 0。主动结束抓包进程产生的退出码 1 单独记录。

~~~powershell
& 'D:/mabs/local64/bin-video/ffmpeg.exe' -hide_banner -nostdin -v error -xerror -i out/acceptance/composition-rk816-wire.ts -map 0:v:0 -f null NUL
& 'D:/mabs/local64/bin-video/ffmpeg.exe' -hide_banner -nostdin -v error -xerror -i out/acceptance/composition-rk816-wire.ts -map 0:a:0 -f null NUL
~~~

VLC 录像 142798032 B，视频 3563 帧，严格解码通过。30 个持续至少 200 ms 的低运动区段均与原片对应，未发现明确的额外冻结；一次迟显 47 ms。录像未覆盖末 37 源帧。在线快照无图，已通过 VLC 离线原生快照核验第 60 秒画面。录像 AAC 共 5115 包，约 118.6 秒报输入不足，严格解码失败；未检出持续 1 秒以上的静音。完整接收网卡 TS 严格解码通过。

## 单源尾帧的排空条件

Windows 与 RKMPP 共用 AudioEncodeNode。该节点收到 frame 端口的 EOF 或 Flush 才进入 continueFlush，先处理已排队采样，再向编码器提交空帧，读取剩余包直至 AVERROR_EOF，最后按背压发布结束标记。单源音视频在 MediaRealtimeVideoRunController 中使用 fixedOutput，只有合屏请求才建立 continuousDrainPlan。单源停流触发 ProgressTimeout 后，MediaRealtimeRuntimeCompletion 保留该失败并停止工作线程。

这里需要验证的是从输入关闭到 frame 端口结束标记的传递。尚无运行证据证明最后一个合法音频包的序号、该标记是否抵达编码器，以及最后两帧对应的输出区间。复验应将这些事实与接收端最后一个可解码音频包对齐，并保留原始退出原因。仅据进程退出或编解码器关闭告警无法确定丢失的播放时长。
