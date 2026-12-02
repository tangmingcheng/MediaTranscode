# RK794 动态 HEVC/H.264 1080p25 CBR 6 Mbps 回归

生产代码 a2d0a7d6。H.264 RTP 720p30 输入，目标 1920×1080p25 CBR 6 Mbps GOP50，显式驻留上限沿用原规格 100 ms。脚本 1800864、CLI 1800870、源 1800871、抓包 1800869、监控 1800872；四个 VLC 13376/19644/20920/23008。

首路 HEVC 正常运行，add 第二路成功预约并复用 group 1；原 RK793 的账户准入错误已关闭。第二路序号 170 的 observed_at=8682427056、deadline=8682400653，相差 26.403 微秒。首路序号 4988 在预约时 not_before=8687168721 晚于 not_after=8686973266，服务需求 216960 ns，原始 deadline=8687190226，队列占用 8552 wire bytes。两路均失败；第三路、归零和重建未执行。脚本按历史控制失败分支中止源，源返回 255，控制 1，CLI 无进度超时返回 1，抓包 0。四个 worker 错误，终态 payload 字节/对象均归零，整机平均进程 CPU 2.363%，峰值工作集 33972224 字节。

tcpdump 捕获 52793 包，内核丢包 0。端口 61620/61621/61622 各 4985/2/169 个包，以 IP 长度核对软件出口 50 Mbps 服务曲线，最大超额 1356 字节。首路录像 5808260 字节，HEVC 1080p25 共 196 帧，时长 7.789811 秒，2–4 秒 VLC 原生快照可见原片内容。对齐源片核对，唯一超过 200 ms 的低运动段在原片也近静止。其余三路录像为空。Windows 同配置也出现发送超期，尚不能区分调度迟醒、共享出口争用和突发多路同时就绪的具体责任；本轮未证实完整动态回归通过。[Windows 对照](realtime-dynamic-win794-validation.md)

实际命令如下。

~~~bash
#!/usr/bin/env bash
base=$PWD/acceptance/rk794/dynamic-rk794
mkfifo "$base.control"
exec 9<>"$base.control"
/usr/sbin/tcpdump -i any -n -s 0 -U -w "$base.pcap" 'udp portrange 60620-60621 or udp portrange 61620-61627' > "$base-capture.log" 2>&1 &
capture_pid=$!
$PWD/out/build/rk-release/media_transcode_realtime_video_cli --media-id dynamic-rk794 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --output-layout mpegts --output-transport rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:60620 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --rtp-host 192.168.96.122 --rtp-port 61620 --sdp "$base.sdp" --video-codec hevc --rc cbr --width 1920 --height 1080 --fps 25 --bitrate 6000 --gop 50 --no-audio < "$base.control" > "$base-cli.log" 2>&1 &
cli_pid=$!
/home/tang/ffmpeg-ab1e61a/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 'rtp://127.0.0.1:60620?rtcpport=60621&pkt_size=1200' > "$base-source.log" 2>&1 &
source_pid=$!
printf 'SCRIPT_PID=%s CLI_PID=%s SOURCE_PID=%s CAPTURE_PID=%s\n' "$$" "$cli_pid" "$source_pid" "$capture_pid"
wait_state() {
  local id=$1 state=$2 line
  for ((attempt=0; attempt<400; ++attempt)); do
    line=$(grep "output_id=$id state=$state" "$base-cli.log" | tail -n 1)
    if [ -n "$line" ]; then
      printf '%s\n' "$line"
      [[ "$line" != *" error="* ]]
      return $?
    fi
    if ! kill -0 "$cli_pid" 2>/dev/null; then return 1; fi
    sleep 0.1
  done
  return 1
}
add_output() {
  printf 'add --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port %s --sdp %s-%s.sdp --video-codec %s --rc cbr --width 1920 --height 1080 --fps 25 --bitrate 6000 --gop 50\n' "$2" "$base" "$1" "$3" >&9
}
drive() {
  wait_state 1 running || return 1
  cat "/proc/$cli_pid/maps" > "$base-maps.log"
  sleep 6
  add_output add 61622 hevc
  wait_state 2 running || return 1
  sleep 6
  add_output third 61624 h264
  wait_state 3 running || return 1
  sleep 5
  printf 'remove 1\n' >&9
  wait_state 1 retired || return 1
  sleep 5
  printf 'remove 2\n' >&9
  wait_state 2 retired || return 1
  printf 'remove 3\n' >&9
  wait_state 3 retired || return 1
  sleep 2
  add_output readd 61626 hevc
  wait_state 4 running || return 1
}
(while kill -0 "$cli_pid" 2>/dev/null; do ps -p "$cli_pid" -o etimes=,pcpu=,rss=; sleep 1; done) > "$base-monitor.log" & monitor_pid=$!
echo MONITOR=$monitor_pid
drive
control_exit=$?
printf 'CONTROL_EXIT=%s\n' "$control_exit"
if [ "$control_exit" -ne 0 ]; then kill -INT "$source_pid"; fi
wait "$source_pid"
source_exit=$?
wait "$cli_pid"
cli_exit=$?
kill -INT "$capture_pid"
wait "$capture_pid"
capture_exit=$?
exec 9>&-
exec 9<&-
printf 'DONE SOURCE_EXIT=%s CLI_EXIT=%s CAPTURE_EXIT=%s CONTROL_EXIT=%s\n' "$source_exit" "$cli_exit" "$capture_exit" "$control_exit"

~~~

~~~powershell
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk794-0-vlc.log --extraintf=rc --rc-host=127.0.0.1:62720 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk794-0-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk794-0-received.ts}}" --sout-keep rtp://@:61620' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk794-1-vlc.log --extraintf=rc --rc-host=127.0.0.1:62722 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk794-1-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk794-1-received.ts}}" --sout-keep rtp://@:61622' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk794-2-vlc.log --extraintf=rc --rc-host=127.0.0.1:62724 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk794-2-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk794-2-received.ts}}" --sout-keep rtp://@:61624' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk794-3-vlc.log --extraintf=rc --rc-host=127.0.0.1:62726 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk794-3-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk794-3-received.ts}}" --sout-keep rtp://@:61626' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
~~~
### 两路共存时的发送窗口

序号 4988 预约时距最晚开始还剩 8671 ns，但该输出自身 pacing controller 计算的最早开始比最晚开始晚 195455 ns；即使该次调用立即返回也无法按这份预约完成。reserveProtocol 以各输出 peakWireBytesPerSecond 的合计校验容量；这项检查没有使用各输出的 release/deadline 或同一窗口内的总服务需求。pacing controller 逐包以截止减服务时长校验。记录证明此包入预约时已不可调度，仍需以此前各路包的就绪、预约和完成时间区分突发需求重叠与上游迟交。

MediaScheduledDatagramSenderNode 在 reserve 阶段先查询自己的 pacing controller，之后才在提交前查询共享出口 arbiter。序号 4988 在前一阶段失败，没有为该包进入共享队列。共享仲裁器按各成员到达顺序排队，已有提交结束后唤醒队首。判断前序包是否被其他输出延后，需要对齐前序包在这两个阶段的时间，当前错误行不能证明跨输出期限倒置。
