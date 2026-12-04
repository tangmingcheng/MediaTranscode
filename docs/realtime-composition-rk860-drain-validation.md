# RK860 四源 H.264/HEVC RTP 合屏至 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps TS/RTP

2026-12-04，冻结 bc0a5dda。RK857 的关闭竞态在本轮验收正常完成排空。目标机回退目录为项目 out/rollback/bc0a5dda-rk860，保留旧源码、CLI 和 beta.a。基线 CLI SHA256 c6cad5e30b7f00e666c59b798655e205bbc9c975c3a30f13a9563ff2f61a0da4。新源码 SHA256 cfa4dafc5636331da985160cb33922797d0d8e35e85803f9ddf2419e3d6b072b 与 Windows 冻结源码一致。首次仅启用 ffenv 和 mtenv 链接，缺既有 MPP user_data 符号。恢复 RK843/RK848 的依赖搜索路径后八核增量编译链接退出 0，源码与依赖之间未作其他修改。新 CLI SHA256 为 50e25f602a3a4693fa0d48bab65e7ae1bfb1ae93eb882815423d062667af6b28，core.a 为 940b631c577b2f83652beacb58692d92c9ed4b786dbe0828b336a918337dbe0c，beta.a 为 b98870fefc97561f2c3e6bd178f1ac914ee830422645b80a5304e6f5ab3b565e。

**结果**　连续两轮四源与 caller_stop 通过。目标脚本 PID 2646921、CLI 2648601、采样 2648602，目标两源 PID 2648599/2648600、2659288/2659289；T-ROG 源 16916/30596、17020/33520。八次自然结束均为 0。全失源时持续输出黑屏及静音，第二轮四格恢复。11:05:55.240 请求排空，.490 排空完成并 stop.begin，.530 stop.done。CLI 明确报告 end_reason=caller_stop，退出 0。实际发送 deadline_misses=0。workerErrors、errors、stalledIntervals、droppedBuffers、graphPayloadPressureFailures 全为 0，96411 编码包全部弹出，349424 次载荷预留全部释放。

| 观测 | 线端 TS | VLC 录像 |
|---|---|---|
| 严格解码 | 视频与音频退出 0，8625 视频帧 | 视频与音频退出 0，8618 视频帧 |
| 全黑区间（帧，右开） | [3600,4344)、[8083,8625) | [3600,4344)、[8083,8618) |
| 低于 −60 dB 连续静音（秒） | 115.002–144.800、263.802–287.486 | 114.925–144.722、263.725–287.200 |
| 视频 PTS 首末、最大间隔 | 0–287.467 s，33.334 ms | 0.400–287.577 s，50.478 ms |
| 音频 PTS 首末、最大间隔 | 0–287.463 s，23.223 ms | 0.400–287.556 s，60.600 ms |

网卡 PID 30336，249070 包，捕获丢弃 0。248999 个 RTP 序号连续，302392924 字节 TS 载荷同步字与 188 字节边界均正确，71 个 RTCP SR 计数完全匹配。最大相邻 RTP 捕获间隔 44.761 ms。八核整机口径平均进程 CPU 18.584231%、峰值 37.037037%，工作集首末和峰值 45989888/66895872/66928640 B；两代末滤后相位 2269/6803 ns。

VLC PID 28444，共 60 张原生快照。帧 601 四格灰度标准差分别为 16.56/16.56/14.10/13.73，4051 四格全黑，6001 恢复为 17.77/17.81/19.77/31.40。VLC 报告两次迟显 52/19 ms，末尾录像比线端少 7 帧。两份媒体均按四格与原片对齐，第二代活动起点为 4469/4469/4344/4405。每份 627 个低运动段中 619 个可在原片范围内完整对齐，均未发现额外 ≥200 ms 冻结。8 个跨原片边界；第一代 Windows 两源各有一个定位样本因原片重复纹理与另外两个不一致。

## 实际命令

目标工作树 /home/tang/MediaTranscode-composition-09093919，使用 [RK843 依赖环境](realtime-single-av-rk843-frozen-validation.md)。在项目下创建 out/acceptance/rk860，以下为该目录内临时 validate.sh 内容。启动命令为 `bash out/acceptance/rk860/validate.sh 20 >out/acceptance/rk860/procs.log 2>&1 &`。

```bash
cd out/acceptance/rk860 || exit 1
mkfifo control || exit 1
exec 9<>control
sleep "$1"
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200' >s0.out 2>s0.log & s0=$!
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200' >s1.out 2>s1.log & s1=$!
/home/tang/MediaTranscode-composition-09093919/out/build/rk-release/media_transcode_realtime_video_cli --media-id composition-rk860 --inputs '--input-type rtp --input-latency-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61030 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 150 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61040 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 200 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp '"'"'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210'"'"'' --inputs '--input-type rtp --input-latency-ms 250 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61050 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --preparation-storage-limit-bytes 2147483648 --grid fixed --audio-source 2 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42878 --sdp output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 <control >cli.log 2>cli-error.log & cli=$!
echo PIDS=$s0,$s1,$cli; (while test -d /proc/$cli; do ps -p $cli -o pid=,pcpu=,rss=; sleep 2; done)>resources.log & mon=$!; echo MON=$mon; wait $s0;echo S0=$?;wait $s1;echo S1=$?;sleep 30
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200' >re-s0.out 2>re-s0.log & s0=$!
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200' >re-s1.out 2>re-s1.log & s1=$!
echo RE_PIDS=$s0,$s1;wait $s0;echo S0_2=$?;wait $s1;echo S1_2=$?;sleep 20; if [ "$(readlink /proc/$cli/exe)" = "/home/tang/MediaTranscode-composition-09093919/out/build/rk-release/media_transcode_realtime_video_cli" ];then kill -INT "$cli";fi;wait "$cli"; echo CLI_EXIT=$?
```

T-ROG 实际执行以下命令，结束后向本轮 VLC 专属 RC 127.0.0.1:42880 发送 stop、quit。线端抽取、两份严格音视频解码、PTS 与原片对齐方法同 [WIN859](realtime-composition-win859-drain-validation.md)。

```powershell
$p=Start-Process 'D:/Wireshark/dumpcap.exe' -ArgumentList '-i "\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}" -s 0 -f "udp and (dst portrange 42878-42879)" -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk860.pcapng -a duration:365 -q' -WindowStyle Hidden -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk860-capture.log' -PassThru; "CAP=$($p.Id)";$cap=$p
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk860-vlc.log --extraintf=rc --rc-host=127.0.0.1:42880 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk860-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=150 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-rk860-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk860-received.ts}}" --sout-keep rtp://@:42878' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
Start-Sleep -Seconds 10
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk860-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk860-source2.log' -PassThru; $s2=$p; "src2=$($p.Id)"
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk860-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk860-source3.log' -PassThru; $s3=$p; "src3=$($p.Id)"
$s2.WaitForExit(); $s3.WaitForExit(); "exits=$($s2.ExitCode),$($s3.ExitCode)"
Start-Sleep -Seconds 30
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk860-re-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk860-re-source2.log' -PassThru; $s2=$p; "src2=$($p.Id)"
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk860-re-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk860-re-source3.log' -PassThru; $s3=$p; "src3=$($p.Id)"
$s2.WaitForExit(); $s3.WaitForExit(); "exits=$($s2.ExitCode),$($s3.ExitCode)"
```

按本轮目录清单逐项清除 T-ROG 的 74 个抓包、快照、录像和分析文件，以及目标机的 15 项日志、控制管道和脚本，已移除空测试目录。本机与目标机本轮进程已结束。保留原片、已验证构建和回退文件。
