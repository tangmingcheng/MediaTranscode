# RK820 动态多输出自动驻留预算对照

使用 c8c86996 与 RK818 相同的连续源、输出规格和控制顺序，省略可选的 100 ms 部署约束。分配独立的接收端口和输出路径。显式上限场景仍以 RK818 的结果为准。

~~~bash
#!/usr/bin/env bash
base=$PWD/out/acceptance/rk820/dynamic-rk820
mkfifo "$base.control"
exec 9<>"$base.control"
/usr/sbin/tcpdump -i any -n -s 0 -U -w "$base.pcap" 'udp portrange 60620-60621 or udp portrange 61920-61927' > "$base-capture.log" 2>&1 &
capture_pid=$!
$PWD/out/build/rk-release/media_transcode_realtime_video_cli --media-id dynamic-rk820 --egress-capacity-bps 50000000 --input-type rtp --output-layout mpegts --output-transport rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:60620 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --rtp-host 192.168.96.122 --rtp-port 61920 --sdp "$base.sdp" --video-codec hevc --rc cbr --width 1920 --height 1080 --fps 25 --bitrate 6000 --gop 50 --no-audio < "$base.control" > "$base-cli.log" 2>&1 &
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
  add_output add 61922 hevc
  wait_state 2 running || return 1
  sleep 6
  add_output third 61924 h264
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
  add_output readd 61926 hevc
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
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk820-0-vlc.log --extraintf=rc --rc-host=127.0.0.1:63040 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk820-0-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk820-0-received.ts}}" --sout-keep rtp://@:61920' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk820-1-vlc.log --extraintf=rc --rc-host=127.0.0.1:63042 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk820-1-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk820-1-received.ts}}" --sout-keep rtp://@:61922' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk820-2-vlc.log --extraintf=rc --rc-host=127.0.0.1:63044 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk820-2-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk820-2-received.ts}}" --sout-keep rtp://@:61924' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk820-3-vlc.log --extraintf=rc --rc-host=127.0.0.1:63046 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk820-3-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk820-3-received.ts}}" --sout-keep rtp://@:61926' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
~~~

## 结果

- 脚本/CLI/源/抓包/监控 PID 3086974/3086977/3086978/3086976/3086979；四路 VLC PID 31796/34968/10476/39276。CLI 平均整机 CPU 5.227819%，峰值工作集 37998592 B。纯视频输出无音频漂移项。
- 1、2、3 依次 running，1、2、3 按控制命令逐路 draining 和 retired，归零后新建路 4 并进入 running。动态控制退出 0。源自然退出 0，末路随后报无进展超时，CLI 退出 1，停机时出现一项 graph payload waiter cancelled。全会话含收尾不计通过。
- 各发送器 deadline_misses 均为 0。成功提交样本中，原协议截止减释放时间出现 80 ms 和 527.9456 ms 两个值，不能将其中之一视为所有包的统一截止或实际驻留时间。
- tcpdump 共捕获 194075 包，内核报告丢包 0，退出 0。输出 61920 至 61927 分别为 12942/6/11859/6/8080/3/54458/24 包，四路媒体的 RTP 序号断点均为 0。对全体输出 IP 长度按 50 Mbps 服务曲线核算，最大超额 1356 B，等于最大 IP 包长。此为软件抓包时间。
- 四路均取得 480×272 VLC 原生快照并实际出画。HEVC/HEVC/H.264/HEVC 各录到 515/465/320/2164 帧，20.57/18.54/12.73/86.51 秒。分别对齐 2/3/3/13 个至少约 200 ms 低运动区段，均匹配原片，四份日志均无迟显。录像包顺序出现相邻 PTS 回退，本轮不据此判定解码后画面回退。
