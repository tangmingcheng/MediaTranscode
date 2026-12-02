# RK817 动态多输出回归

在 67f80dc9 上复验 RK794，保留显式 100 ms 驻留约束，控制失败后让 120 秒源自然结束。

~~~bash
#!/usr/bin/env bash
base=$PWD/out/acceptance/rk817/dynamic-rk817
mkfifo "$base.control"
exec 9<>"$base.control"
/usr/sbin/tcpdump -i any -n -s 0 -U -w "$base.pcap" 'udp portrange 60620-60621 or udp portrange 61620-61627' > "$base-capture.log" 2>&1 &
capture_pid=$!
$PWD/out/build/rk-release/media_transcode_realtime_video_cli --media-id dynamic-rk817 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --output-layout mpegts --output-transport rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:60620 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --rtp-host 192.168.96.122 --rtp-port 61620 --sdp "$base.sdp" --video-codec hevc --rc cbr --width 1920 --height 1080 --fps 25 --bitrate 6000 --gop 50 --no-audio < "$base.control" > "$base-cli.log" 2>&1 &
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
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk817-0-vlc.log --extraintf=rc --rc-host=127.0.0.1:62720 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk817-0-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk817-0-received.ts}}" --sout-keep rtp://@:61620' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk817-1-vlc.log --extraintf=rc --rc-host=127.0.0.1:62722 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk817-1-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk817-1-received.ts}}" --sout-keep rtp://@:61622' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk817-2-vlc.log --extraintf=rc --rc-host=127.0.0.1:62724 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk817-2-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk817-2-received.ts}}" --sout-keep rtp://@:61624' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk817-3-vlc.log --extraintf=rc --rc-host=127.0.0.1:62726 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk817-3-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk817-3-received.ts}}" --sout-keep rtp://@:61626' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
~~~

## 结果

基线 67f80dc9，脚本/CLI/FFmpeg/tcpdump/监控 PID 分别为 2900964/2900968/2900969/2900967/2900970；四路 VLC PID 16256/27348/14448/28416。源自然退出 0、CLI 1、控制 1、抓包 0，内核报告丢包 0。CLI 平均整机 CPU 4.524235%，峰值工作集 34705408 B，workerErrors=3。
第二路复用首个编码组进入 running。首路序号 4949 的 not_before=8483699553、not_after=8483563250，预约时已不可行，相差 136303 ns。第三路新建 H.264 组报 "Encoded completion and planned lineage transport differ"；第二路最终因停源无进展超时退出，未进行正常归零重建。
首路接收器跨轮次收到了两段不同 SSRC。按两轮各自的独立线端抓包核对，2b2a4b36 的前 197 帧属于本轮，4cb3cdaf 的后 196 帧属于 RK818。两段间 518.18 秒的 PTS 跳变跨越不同运行。第一次迟显 29 ms 属于本轮。第二路 HEVC 2775 帧、110.95 秒，16 个持续约 200 ms 以上的低运动区段均与原片相符，未记录迟显。两路 VLC 原生图均有内容，第三、四路无图。
