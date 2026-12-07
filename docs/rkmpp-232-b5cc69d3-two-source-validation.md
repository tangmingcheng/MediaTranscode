# b5cc69d3 无线两段 RTP 排查

本轮 .232 使用候选 SHA-256 `0685a697b57ca3f3ccbc8e8e97a766f62a7443fdd25081f05702f24e84952774`。原片 SHA-256 `6e0de760672a6b8386b59b22f824de442e2a5ef7594d7b872c6851b64cabca9b`，1280×720、30 fps H.264。输出 MPEG-TS/RTP、1920×1080、30 fps HEVC、CBR 6000 kbps、GOP 60，纯视频。原计划同一个 CLI 和 output_id 连续接收两次 120 秒源：每次 FFmpeg 自然结束发送 BYE，等待 18 秒后再启第二源或向 CLI 请求 SIGINT。

## 实际运行

在 .232 的交互 SSH 中执行 `cd /tmp/mtresume232 && bash run.sh /opt/media-transcode-realtime-candidate-b5cc69d3/bin/media_transcode_realtime_video_cli 0685a697b57ca3f3ccbc8e8e97a766f62a7443fdd25081f05702f24e84952774 >run.log 2>&1 &`，作业 1795785。脚本如下，capture.py 内容同《RKMPP 有线和 WLAN 普通 Qt 对照》。CLI 1795823，监控 1795824，第一源 1795872，入/出采包 1795821/1795822。

```bash
set -u
cd /tmp/mtresume232
cli_path=$1
expected=$2
echo "$expected  $cli_path" | sha256sum -c - || exit 1
mkfifo control || exit 1
exec 3<>control
python3 capture.py lo control.pcap 'udp dst port 61031 or udp dst port 61030' >inputcap.log 2>&1 & echo $! >inputcap.pid
python3 capture.py wlan0 output.pcap 'udp dst port 42870' >outputcap.log 2>&1 & echo $! >outputcap.pid
stdbuf -oL -eL "$cli_path" --media-id mt232-sender --input-type rtp --video-rtp-url rtp://192.168.110.232:61030 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.110.204 --rtp-port 42870 --sdp single.sdp --video-codec hevc --rc cbr --width 1920 --height 1080 --fps 30 --bitrate 6000 --gop 60 --no-audio <control >cli.log 2>&1 & cli=$!; echo $cli >cli.pid
(while kill -0 "$cli" 2>/dev/null; do date +%s.%N; ps -p "$cli" -o pid=,%cpu=,rss=,nlwp=; echo 'status 1' >&3; sleep 2; done) >metrics.log & mon=$!; echo "$mon" >monitor.pid
sleep 1
for segment in 1 2; do
 if ! kill -0 "$cli" 2>/dev/null; then echo "cli unavailable before segment $segment" >>events; break; fi
 echo "source_start $segment $(date +%s.%N)" >>events
 /usr/bin/ffmpeg -nostdin -hide_banner -loglevel error -re -i /tmp/mtresume232-source.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.110.232:61030?pkt_size=1200' >"source$segment.sdp" 2>"source$segment.log" & src=$!
 echo "$src" >"source$segment.pid"
 wait "$src"; echo "source_exit $segment $? $(date +%s.%N)" >>events
 sleep 18
done
if kill -0 "$cli" 2>/dev/null; then echo "request_SIGINT $cli $(date +%s.%N)" >>events; kill -INT "$cli"; fi
wait "$cli"; echo "cli_exit $? $(date +%s.%N)" >>events
kill -INT "$(cat inputcap.pid)" "$(cat outputcap.pid)"
wait
```

Windows 常规 Qt VLC 54228，dumpcap 52864。执行：

```powershell
D:/VideoLAN/VLC/vlc.exe --no-one-instance --intf qt --no-qt-minimal-view --embedded-video --no-fullscreen --network-caching=1000 --extraintf=http --http-host=127.0.0.1 --http-port=63232 --http-password=mt232-local --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=resume232- --snapshot-format=png --file-logging --log-verbose=2 --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/resume232-vlc.log rtp://@:42870
D:/Wireshark/dumpcap.exe -i 5 -f "src host 192.168.110.232 and udp dst port 42870" -a duration:320 -w D:/Code/MyCode/MediaTranscode/out/acceptance/resume232.pcapng -q
Invoke-RestMethod -Uri 'http://127.0.0.1:63232/requests/status.json?command=snapshot' -Headers @{Authorization='Basic Om10MjMyLWxvY2Fs'} | Select-Object state,time
```

## 第一段及失联边界

FFmpeg 于板端 Unix 秒 1796622829.962285 启动，1796622950.068585 自然退出 0。首段 13:54:27 已报 output_id=1 running；编码推入数先后观察到 4336、9544、12314，末次观测的 workerErrors=0、工作集 32591872 B。该指标对多条边累计，不能当作视频帧数。Windows 的四张原生快照（13:54:24、13:55:11、13:55:42、13:56:45）哈希前缀分别为 528a31fb、ed3f8921、05bd1280、a663a37a。末次快照晚于末包，不证明第二段播放。VLC 日志有 66 次 picture is too late，未检出 hardware acceleration picture allocation failed、avcodec_send_packet critical、PCR too late 或 buffer deadlock。无音频，A/V 漂移不适用。

接收端 PT33 RTP 共 71551 个，跨度 134.588 秒，相邻 RTP 序号发生 100 次不连续，最大包间隔 231.571 ms。PID 257 最后一个携带视频负载的 TS 位于首包后 119.658 秒；122 秒后至末包仅有 PID 257 的 189 个纯 adaptation field 包、PID 0/256 的 PAT/PMT 各 126 个。输出在首段视频负载停止后继续发送 TS 时钟和表约 14.93 秒。该证据从接收端证明输出延续超过旧的 5 秒无进展窗口。

随后交互 SSH 报 `client_loop: send disconnect: Connection reset`，两次重连报 `Connection closed by 192.168.110.232 port 22`。本机 WLAN 当时保持连接，IPv4 为 192.168.110.204，5 GHz，接收/发送链路速率均为 865 Mbps，RSSI −64 dBm。对 .232 的本机邻居为 Unreachable、MAC 全零，多次 ping 超时。抓包末尾没有第二段的视频负载。测试作业在交互 SSH 下后台运行，未与终端脱离，SSH 断线可能使测试作业收到 SIGHUP。最后读取的板端 events 只有第一源启动、自然退出；未取得的第二源 PID、第二 SSRC、CLI 退出状态、发端背压统计均不可推断。

接收端首末包本机时间为 13:54:03.157809500 和 13:56:17.746255500，唯一输出 SSRC 为 0x333489c3；末个视频负载约在 13:56:02.816，余下 14.93 秒收到控制和时钟。末包时间早于据首段实测时长和计划间隔推算的第二段起流时刻；两端未做本轮精确同步。末包不能充当第二段再入失败的直接证据。首段中途板端采样在 13:55:11 左右已捕获 72301 个输入 RTP、2434 个 marker、输入 SSRC 0x3a957a43、无序号缺口；未读取到本轮 BYE 抓包统计。

按用户要求暂停 .232 后，只核对既有 Windows 记录。VLC 54228 已关闭，接收抓包 52864 到时退出。抓包 93245500 B、SHA-256 `988763baf9103d3cc8a9b8e862ac0136ebf6f296ce2f0cd4286267b3f27ba083`；VLC 日志 SHA-256 `fe2f49a3602298ce87ed302cfa963066cd6039028410ed5b6e23a9fd78270796`。按仓库要求记录后清除本轮本机抓包、四张快照、日志和临时 known_hosts。板端暂停，未核验上述 PID 的最终状态，未清理 `/tmp/mtresume232/` 与本轮单独上传的 `/tmp/mtresume232-source.mp4`。缺少第二源启动、第二 SSRC 入流、再编码和正常退出证据，本轮不能判定通过。
