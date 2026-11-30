# RK790 独立单源 H.264/AAC RTP → 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps TS/RTP

使用 RK788 解压目录中的 realtime CLI，自动发送窗口。CLI PID 1447433 在建图时自行退出 1，VLC PID 33112 的接收录像为 0 字节。因此没有可供评价的音频、画面或卡顿数据。FFmpeg 发送进程 PID 14512。

原始错误为 `InvalidArgument: Incomplete or inconsistent A/V synchronization plan: ordered startup thresholds: maximumInitialSkew < outputLead lhs_ns=40000000 rhs_ns=39756653`。启动策略将最大初始偏差设为 40 ms，本次规划的 outputLead 为 39.756653 ms，两者违反当前严格次序。失败发生在建图阶段。四源合屏使用另一种输入时序，RK788/789 的成功不能覆盖此单源错误。

目标机启动命令与 Windows 命令如下。

~~~bash
env -u LD_LIBRARY_PATH -u LD_PRELOAD -u LD_AUDIT /home/tang/MediaTranscode-composition-09093919/out/delivery/unpacked-rk788/media-transcode-rkmpp-9e6b081e-20261130-portable/bin/media_transcode_realtime_video_cli --media-id single-rk790 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42864 --sdp output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 >cli.log 2>cli-error.log & cli=$!
~~~

~~~powershell
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk790-vlc.log --extraintf=rc --rc-host=127.0.0.1:42866 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk790-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk790-received.ts}}" --sout-keep rtp://@:42864' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk790-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk790-source2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
~~~

根因核对：trim 模式的 WindowSelector 取两者较晚的 PTS 作为 sourceStart，Coordinator 仍释放选中的较早视频。MediaPlaybackEpoch 将首帧映射为 masterRelease + (videoPTS - sourceStart)，故严格次序不能简单删除。需在 planner 分别对启动映射所需提前量与出口驻留建模，先核实保留队列中首发和后续视频的最早 PTS；不得为此抬高网络驻留值。GStreamer 对缓冲区运行时间与时钟基准的定义见 https://gstreamer.freedesktop.org/documentation/additional/design/synchronisation.html 。
FFmpeg 完整发送后自然退出 0。VLC 经专属 RC 的 stop/quit 关闭。

### 重排与调用路径核查

MediaAvStartupStreamStore::append 仅对 DecodedPresentationSpan 强制同代显示时间单调。IntervalCoverage 校验时长及区间算术，允许后到的单元具有更早的显示时间。appendSuffixSelections 从所选单元起按到达顺序释放后缀。因此所选视频 PTS 是前一模式的视频下界，在后一模式中无法充当完整后缀的下界。仅将发送提前量增加 40 ms 无法从现有契约证明安全。

MediaCompositionSourcePlanningKernel 将已规划的 activationOutputLead 交给共享 startup planner；MediaRealtimeCompositionGraphBuilder 会核验每个源的启动提前量与聚合激活提前量相等。直接改写共享 prepare 会影响已经验收的合屏路径。单源 finalizePrepared 又会重新写入 senderTransportLead。修复必须明确各调用点传入的提前量语义，并以实际释放集合或可证明的媒体下界建立启动时钟映射。核对时保留输出网络驻留预算及合屏已有的激活契约。
