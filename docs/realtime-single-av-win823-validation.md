# WIN823 单源 H.264/AAC 实时转码停流诊断

2026-12-03 在 T-ROG 使用 9986550b 独立工作树的 Release 构建。原片为连续 120 秒 H.264 1280×720p30、AAC 双声道，按原码流以独立 RTP/RTCP 会话输入。输出为 MPEG-TS/RTP，H.264 3840×2160p30、VBR 目标 8 Mb/s、上限 12 Mb/s，AAC 44.1 kHz 双声道、CBR 目标 192 kb/s。单源停流门禁失败。

## 实际命令

以下分别为抓包、VLC 接收、CLI 和 FFmpeg 源命令。CLI 和源由同一监测进程记录退出码。

~~~powershell
$p=Start-Process -FilePath 'D:/Wireshark/dumpcap.exe' -ArgumentList '-i "\Device\NPF_Loopback" -f "udp and (dst port 42872 or dst portrange 61020-61023)" -a duration:240 -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win823.pcapng -q' -WindowStyle Hidden -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win823-capture.log' -PassThru; $p.Id; $p.WaitForExit(); exit $p.ExitCode
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win823-vlc.log --extraintf=rc --rc-host=127.0.0.1:42874 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-win823-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win823-received.ts}}" --sout-keep rtp://@:42872' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
$env:Path='D:/mabs/local64/bin-video;'+$env:Path; $p=Start-Process 'D:/Code/MyCode/MediaTranscode/out/win823/out/build/x64-release/media_transcode_realtime_video_cli.exe' -ArgumentList '--media-id single-win823 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://127.0.0.1:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp "profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210" --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 42872 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win823.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win823-cli.log' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win823-cli-error.log' -PassThru; $p.Id; $p.WaitForExit(); exit $p.ExitCode
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://127.0.0.1:61020?rtcpport=61021&pkt_size=1200&localaddr=127.0.0.1" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://127.0.0.1:61022?rtcpport=61023&pkt_size=1200&localaddr=127.0.0.1"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win823-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win823-source2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
~~~

~~~text
D:/VideoLAN/VLC/vlc.exe --no-one-instance -I dummy --ignore-config --no-media-library --vout=dummy --avcodec-hw=none --no-audio --video-filter=scene --scene-format=png --scene-ratio=1 --scene-width=480 --scene-replace --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-win823-verify-60 --start-time=60 --stop-time=62 --play-and-exit file:///D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win823-received.ts
~~~

## 停流与输入证据

- FFmpeg PID 10272 自然退出 0，CLI PID 29376 自然退出 1。09:16:49.811 输出依次进入 failed、retired，原错误为 `NotInitialized: realtime runtime made no progress before timeout`。AAC 报 `2 frames left in the queue on closing`。首包有 3 个已提交帧、1 个 priming 包。日志中 terminal_received、codec_drained、frame_channel_closed 均为 0 次。最后整机口径 CLI 平均 CPU 1.219707%，峰值 5.617978%，初始、峰值、结束工作集分别为 155521024、305901568、286019584 B。
- dumpcap PID 31564 记录 211184 包，报告丢包 0。视频输入 SSRC 951359359，序号 2415–43549（含回绕）、106671 包。音频输入 SSRC 606231482，序号 1463–6691、5229 包。两路均无序号断点，分别各收到一个同 SSRC 的 RTCP BYE。最后视频 RTP 比视频 BYE 早 14.9415 ms。最后音频 RTP 时间戳 3426881307，比音频 BYE 早 1.4094 ms；视频 BYE 比音频 BYE 早 1.057 ms。末个输出 RTP 在两个 BYE 之间。
- 按 RFC 3640 AU 头长度及同一时间戳分片重组音频。5168 个完整 AU 的 SHA256 按顺序与原片索引 0–5167 一致。原片有 5169 个 AU，最后一个的 PTS 为 119.977506 秒、有效时长 0.022494 秒，在输入抓包中缺失。输入首包包含 MP4 priming 数据，输出经历解码重编码，不能将双方包数之差直接视为编码器欠帧数。

## 线端、录像与播放

- 输出 PT33 的 99234 个 RTP 包序号连续，去头重组 120847904 B TS。FFprobe 读到 5125 个 AAC 包，首、末 PTS 为 −0.002989、118.976056 秒，末包时长 0.023211 秒。FFmpeg 使用 `-xerror -map 0:a:0` 严格解码成功。视频共 3571 个包，首末 PTS 为 −0.006、118.994 秒，严格解码报 corrupt decoded frame。
- VLC PID 1236，录像 120232016 B。AAC 有 5117 个包，最后 PTS 119.119944 秒。前 5116 个 ADTS 帧与线端逐字节相同；录像最后一个只含线端对应 538 B 的前 170 B，严格解码报 Invalid data found when processing input。线端这个 AAC 帧完整。
- 录像 H.264 视频 3564 帧，严格解码退出 0；null 复用器另报两条非单调 DTS。首末视频 PTS 为 0.400000、119.090300 秒。将录像及原片逐帧缩为 64×36 灰度，取相邻帧平均绝对亮度差不超过 1/255 且连续至少六个帧间隔的 83 段，在原片邻近 80 帧内匹配，各对应区间原片帧间平均差为 0.082–0.762/255。已覆盖区间未检出新增的持续 200 ms 低运动冻结。原片最后 36 帧未被录像覆盖。VLC 日志有一次迟显 44 ms；60–62 秒离线 VLC 原生快照显示战斗角色与绿色法阵。该次离线快照无现场显示时刻含义。

- 以单线程严格解码线端 H.264 时，最后成功输出的序号为 3569（从 0 计）；随后末图报 `error while decoding MB 206 48, bytestream -3` 和 `corrupt decoded frame`。线上最后一个视频包 PTS 为 118.994 秒，位于停流尾部。无持续 A/V 漂移遥测结论。
本轮 12 个抓包、日志、录像、快照及 SDP 已逐项清理，独立工作树已移除；四个测试 PID 已退出，原片保留。

## 旧代清理与输出完成的先后关系

09:16:44.425 时钟组记录 generation=2、invalidated_generation=1。09:16:44.433 复用器中 generation=1 的音频序号 5126 仍待处理，发送器同一毫秒记录 generation_purged。约 5.3 秒后才出现编码器关闭及会话超时结果。已抓到的 5125 个 AAC 包均可解码。清理时仍有待发媒体，停止线程时编码器仍有延迟帧，两处都需要覆盖。该顺序尚不能证明末张视频具体在哪一个字节被截断。

合屏汇聚节点在旧代源帧消费完毕后确认源排空。共享数据报发送节点则在批次输入全部排空、无待发序号缺口并成功完成 finishExecution 后才报告 finished。前者不能证明网络输出完成。单源需要在旧代失效前确定最后接收的数据边界，保留输出所有权直到编码、复用和发送完成，同时允许后续 RTP 源重入。超时退出要保留最早的错误原因。编码器析构时已无法证明下游仍能接受数据。[RTP 源离开语义](https://www.rfc-editor.org/rfc/rfc3550#section-6.6) · [FFmpeg 编解码器排空约定](https://ffmpeg.org/doxygen/trunk/group__lavc__encdec.html)

### Windows AAC 编码器重入能力

对本机 D:/mabs/local64/bin-video/avcodec-62.dll 调用 avcodec_find_encoder_by_name("aac")，读取 AVCodec.capabilities 得 0x62。仓库配套 codec.h 将 AV_CODEC_CAP_ENCODER_FLUSH 定义为 1 << 21，该能力位为零。AudioEncodeLineageState::clearOwnedLineage 在代际清理中调用 flushBuffers 后清除采样队列与映射，配套 avcodec.h 明确说明此 API 对编码器需要上述能力。另一路 sendFrame(nullptr) 可以排出延迟包，排空后实例处于 EOF。单源若让 BYE 触发编码器排空，必须同时解决下一代编码实例的所有权和重新绑定。该读回只覆盖本机原生 AAC。四源合屏输出编码器和各输入代际拥有独立的生命周期。
