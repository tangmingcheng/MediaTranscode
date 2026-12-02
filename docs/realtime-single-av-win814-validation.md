# WIN814 单源实时 A/V 原生 AAC 驻留复验

使用生产候选代码，复用 WIN813 的完整 120 秒源和输出规格，同时捕获输出 RTP 和两路输入 RTCP。抓包用于区分线上输出与 VLC 重封装的末段表现。

## 实流命令

```powershell
$p=Start-Process -FilePath 'D:/Wireshark/dumpcap.exe' -ArgumentList '-i "\Device\NPF_Loopback" -f "udp and (dst port 42872 or dst port 61021 or dst port 61023)" -a duration:155 -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win814.pcapng -q' -WindowStyle Hidden -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win814-capture.log' -PassThru; $p.Id; $p.WaitForExit(); exit $p.ExitCode
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win814-vlc.log --extraintf=rc --rc-host=127.0.0.1:42874 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-win814-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win814-received.ts}}" --sout-keep rtp://@:42872' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
$env:Path='D:/mabs/local64/bin-video;'+$env:Path; $p=Start-Process 'D:/Code/MyCode/MediaTranscode/out/win814/out/build/x64-release/media_transcode_realtime_video_cli.exe' -ArgumentList '--media-id single-win814 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://127.0.0.1:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp "profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210" --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 42872 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win814.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win814-cli.log' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win814-cli-error.log' -PassThru; $p.Id; $p.WaitForExit(); exit $p.ExitCode
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://127.0.0.1:61020?rtcpport=61021&pkt_size=1200&localaddr=127.0.0.1" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://127.0.0.1:61022?rtcpport=61023&pkt_size=1200&localaddr=127.0.0.1"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win814-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win814-source2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
```

## 结果

- 840 步 Release 全量构建成功；使用未发布的 AAC 容量候选，未使用 WIN813 的临时替换。VLC 24236，CLI 39932，FFmpeg 8140，dumpcap 21688。源自然退出 0，CLI 停源后因无进展超时退出 1，原错误为 "NotInitialized: realtime runtime made no progress before timeout"，AAC 关闭时尚有 2 帧。
- 首个有效 AAC 包前已提交 3 帧，观察到 1 个 priming 包。视频收到并接受 3599 个包。发送截止超限 0；CLI 平均整机占用 1.144691%，峰值工作集 305754112 字节。
- 回环捕获 99187 包，报告丢包 0；输出 99137 个 PT33 数据报，序号断点 0。剥离 RTP 头后逐包检查 188 字节 TS 同步，重建 120728148 字节。FFmpeg 对线端 TS 分别执行严格音频、视频解码，退出码均为 0。
- 逐个 ADTS 帧对比：线端 5120 个，VLC 录像 5111 个。前 5110 个逐字节相同，录像最后一帧只是线上对应 568 字节帧的前 354 字节。WIN814 的末包截断发生在线端采集之后。数据复用比较同时报告 DTS 非单调警告；本次包内容比对不验证时间戳单调性。
- VLC 录像视频 3560 帧，严格解码成功，未覆盖原片末尾 40 帧。22 个连续至少 200 ms 的低运动区段与原片匹配，VLC 迟显一次 44 ms。AAC 录像严格解码失败；未见超过 1 秒的静音。RC 快照无 PNG。
- 本轮不能作为成功交付。AAC 容量推导已获两位审查者认可；最终资源账本对键向量与区间事务副本的核算仍缺，整体代码审查尚未通过。单源 RTCP BYE 延续原失效语义，不能以源退出 0 推导整个会话的可信 EOS。

~~~powershell
& 'D:/mabs/local64/bin-video/ffmpeg.exe' -nostdin -hide_banner -v error -xerror -i out/acceptance/composition-win814-wire.ts -map 0:a:0 -f null NUL
& 'D:/mabs/local64/bin-video/ffmpeg.exe' -nostdin -hide_banner -v error -xerror -i out/acceptance/composition-win814-wire.ts -map 0:v:0 -f null NUL
~~~
