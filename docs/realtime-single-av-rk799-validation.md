# RK799 单源 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 发送窗口复验

沿用 [RK798](realtime-single-av-rk798-validation.md) 的临时原生 AAC 租约预算，仅改变发送规划。目标机 CLI PID 1955662、监控 1955663，Windows 源 36960、VLC 34504。CLI 于 12:38:08.793 进入 running，突破 RK798 的首个 IDR 门槛，VideoFilterNode 报告发布 3599 帧，源自然退出 0。CLI 随后因 realtime runtime made no progress before timeout 自行退出 1，FFmpeg 在关闭 AAC 时仍有两帧排队。最终 workerErrors=0、droppedBuffers=0，进程平均整机 CPU 11.825580%，峰值工作集 38350848 B。退出和尾部音频未通过。

本轮实流使用四文件窗口修改并保留 RK798 临时 AAC 对照。双审进一步发现共享时钟重入应采用同一输出提前量，最终提交 58412733 包含七个文件。本轮播放未运行最后三文件修改。抓取的画面连续性另见接收记录。诊断结束后恢复音频 builder 原文件并逐字节比对，最终七文件版本增量构建退出 0。

实际目标机在 acceptance/rk799 中以 mkfifo control 和 exec 9<>control 保持控制输入，沿用 RK798 环境。

~~~bash
/home/tang/MediaTranscode-composition-09093919/out/build/rk-release/media_transcode_realtime_video_cli --media-id single-rk799 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42868 --sdp output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 <control >cli.log 2>cli-error.log & cli=$!
~~~

~~~powershell
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk799-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk799-source2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
~~~
