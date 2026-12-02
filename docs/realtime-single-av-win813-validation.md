# WIN813 单源实时 A/V 解码容量复验

生产修订 `ec38a22f`。沿用 WIN812 的临时原生 AAC 容量诊断，使视频解码节点能够接受原规格输入。这一处 AAC 差异仅在隔离构建目录，未纳入交付库。本轮检验此前第四包停止提交的问题，同时观察播放器是否出现停顿。

## 实流命令

```powershell
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win813-vlc.log --extraintf=rc --rc-host=127.0.0.1:42874 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-win813-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win813-received.ts}}" --sout-keep rtp://@:42872' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
$env:Path='D:/mabs/local64/bin-video;'+$env:Path; $p=Start-Process 'D:/Code/MyCode/MediaTranscode/out/win813/out/build/x64-release/media_transcode_realtime_video_cli.exe' -ArgumentList '--media-id single-win813 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://127.0.0.1:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp "profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210" --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 42872 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win813.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win813-cli.log' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win813-cli-error.log' -PassThru; $p.Id; $p.WaitForExit(); exit $p.ExitCode
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://127.0.0.1:61020?rtcpport=61021&pkt_size=1200&localaddr=127.0.0.1" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://127.0.0.1:61022?rtcpport=61023&pkt_size=1200&localaddr=127.0.0.1"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win813-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win813-source2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
```

## 运行结果

- 首次隔离构建在编译器检查返回 MSVC C1902；同一 VS 环境在沙箱外通过检查。最终复审版本加临时 AAC 对照，全量 Release 构建退出 0。
- VLC PID 39820，CLI PID 3532，FFmpeg PID 18216。源发送 120 秒后自然退出 0。解码节点收到、接受、解析、发布各 3599 帧；WIN812 相同 AAC 诊断下，第四包无法提交。发送截止超限 0。
- CLI 整机平均占用 0.860371%，峰值 4.825737%，峰值工作集 306044928 B。图缓冲申请和释放均为 96823，丢弃 0。最后一次 A/V 漂移记录为 22675 ns，频差 0 ppm。
- 停源后 CLI 自行以 1 退出，原错误为 "NotInitialized: realtime runtime made no progress before timeout"。原生 AAC 关闭时仍有 2 帧留在队列。活动期解码阻塞已解除，单源 A/V 结束排空仍失败，结果与 RKMPP 已知的停源后超时一致。
- VLC RC snapshot 已发出，未生成 PNG；播放日志记录一次迟显 46 ms。VLC 录像 119973704 B，H.264 3840×2160 严格解码退出 0，3557 帧，118.465389 秒。22 个持续至少 6 帧的低运动区段均与原片对应，在已对齐区间未检出额外至少 200 ms 冻结。原片最后 43 帧未被录像覆盖。
- VLC 录像中 AAC 44100 Hz 双声道 5107 包，118.508022 秒。未见持续 1 秒以上静音。末段严格解码报告 "decode_band_types: Input buffer exhausted before END element found"，退出 −1094995529。本轮没有独立线端 TS，无法区分输出本身和 VLC 录制收尾。
