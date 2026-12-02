# RK795 动态 1080p25 HEVC CBR 6 Mbps 发送诊断

本轮使用 RK794 相同规格；动态多输出与四源合屏属于不同场景。目标机脚本、CLI、源、抓包与监测 PID 分别为 1827957、1827960、1827961、1827959、1827962。前两路进入 running，12:07:40.924 同时报告失败。第一路序号 6242 在预约有效期内开始提交，完成时超出预约末端 59938 ns。第二路序号 1456 超过原发送期限。第三路报告 Encoded completion and planned lineage transport differ。预约失败诊断未触发，无法据此归因为共享仲裁。控制失败后停止源，源退出 255，CLI 退出 1，抓包退出 0。已逐字节核对目标端发送节点恢复至运行前版本，增量重建退出 0。

实际执行 `bash acceptance/rk795/run.sh`，脚本如下。

```bash
#!/usr/bin/env bash
base=$PWD/acceptance/rk795/dynamic-rk795
mkfifo "$base.control"
exec 9<>"$base.control"
/usr/sbin/tcpdump -i any -n -s 0 -U -w "$base.pcap" 'udp portrange 60620-60621 or udp portrange 61620-61627' > "$base-capture.log" 2>&1 &
capture_pid=$!
$PWD/out/build/rk-release/media_transcode_realtime_video_cli --media-id dynamic-rk795 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --output-layout mpegts --output-transport rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:60620 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --rtp-host 192.168.96.122 --rtp-port 61620 --sdp "$base.sdp" --video-codec hevc --rc cbr --width 1920 --height 1080 --fps 25 --bitrate 6000 --gop 50 --no-audio < "$base.control" > "$base-cli.log" 2>&1 &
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
```

### Windows 接收端画面与时间戳

四个 VLC 命令行分别指向本轮输出 0–3，PID 为 14476、36492、27032、35060，RTP 端口 61620、61622、61624、61626。目标 runner 结束后，第 0 路 RC 端口 62720 无监听，停止阶段按精确 PID 与录像路径核对后清理。接收结果如下。

|输出|录像字节|解码帧|首末 PTS 跨度|相邻 PTS 最小 / 中位 / 最大（90 kHz）|可判定的画面|
|---|---:|---:|---:|---|---|
|0|7439536|247|9.79750 s|−180 / 3600 / 4571|原生快照有内容；帧 188–209 低运动，原片平均亮度差 0.040/255|
|1|1557392|46|1.74999 s|−900 / 3600 / 3776|原生快照有内容；帧 0–9 低运动，原片平均亮度差 0.046/255|
|2|0|无|无|无|无法判定|
|3|0|无|无|无|无法判定|

分别执行 `ffprobe -v error -select_streams v:0 -show_entries frame=best_effort_timestamp -of csv=p=0 FILE`，按解码器输出顺序计算间隔。两路均见时间戳倒退。以 `ffmpeg -loglevel error -threads 4 -i FILE -map 0:v:0 -an -vf scale=48:27:flags=area,format=gray -fps_mode passthrough -f rawvideo -` 提取逐帧灰度，与 30 fps 连续源按 25 fps 输出对齐。覆盖段内没有检出超过约 200 ms 的额外冻结。接收 VLC 日志没有 picture is too late 条目；两段录像均短于 10 秒。

输出 0、1 各执行一次 `D:/VideoLAN/VLC/vlc.exe --no-one-instance -I dummy --ignore-config --no-media-library --vout=dummy --avcodec-hw=none --no-audio --video-filter=scene --scene-format=png --scene-ratio=1 --scene-width=480 --scene-replace --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-rk795-verify-I --play-and-exit file:///D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk795-I-received.ts`，I 为输出序号。两张原生 PNG 均为 480×272，亮度范围分别为 0–242 和 0–246。
