# RK853 单源 H.264 RTP 动态 HEVC/HEVC/H.264/HEVC 四输出 1080p25 CBR 6 Mbps TS/RTP

2026-12-04，冻结 3aae26f6。RK849 基线七个原文件逐一校验归一化 Git blob，新增诊断头原先不存在。源归档 SHA-256 为 ace4e273ecae2ea9b560fc5e9a04ee2f34f3b8e7c1acaf31c49464eff210d4a3。写入前备份原七文件与 CLI 到 `out/source-backups/rk853-before-bad30068.tar.gz`，SHA-256 为 c28ae16615ade94e9e1a76b1d2723092944705763595b8e81ce409fdd8f5972e。可解包恢复并删除新增 MediaDatagramArbitrationObservation.h。逐字节核对八个新文件后八核增量 13/13 成功，PID 2368068，新 CLI SHA-256 为 c6cad5e30b7f00e666c59b798655e205bbc9c975c3a30f13a9563ff2f61a0da4。依赖沿用 RK849 的 rk748-pool、ffmpeg-retry、mpp-lineage 和 GCC 12.4。

## 控制与期限

单个 120 秒 720p30 H.264 原片以 RTP 输入，共享出口 50 Mbps。ID 1/2/3 先后 running，在三路并发后逐路 remove，按 1/2/3 顺序 retired，归零后添加 ID 4 并进入 running，控制序列退出 0。四个发送器分别记录 deadline_misses=0；pacing_maximum_submit_lateness_ns 分别为 21670211、14925982、46245051、37883588，该字段量度相对计划发送时刻的迟到。第一个分支最终已完成批次中的 release/deadline 分别为 21375375027/21407891942 ns。

源自然退出 0，末路约五秒后按既有 ProgressTimeout 结束会话，CLI 退出 1，结束时出现图载荷等待取消，workerErrors=1、stalledIntervals=1、droppedBuffers=0。此轮通过动态控制和发送期限检查，整会话的退出原因单列。进程 CPU 占整机平均 5.511654%、峰值 18.579235%，初始/末次/峰值工作集 27398144/38195200/38195200 B。

目标机脚本 2374467，CLI 2374474，FFmpeg 2374475，tcpdump 2374473，监控 2374476。本机 dumpcap 10160，四个 VLC 26476/9784/34644/32896 在开流前都已绑定目标端口。目标抓包 193995 包，内核丢弃 0，退出 0。Windows 接收网卡抓到 87300 包，丢弃 0。按完整 IP 长度和实际包时间戳计算共享 50 Mbps 服务曲线，发送端最大超额 1356 B（一个最大包），接收端 18566.125 B。

| ID | 编码 | RTP 包 / RTCP SR | 网卡严格解码帧 / VLC 录像严格解码帧 | VLC 迟显 |
|---|---|---:|---:|---|
| 1 | HEVC | 13036 / 6 | 527 / 522 | 无 |
| 2 | HEVC | 11892 / 6 | 478 / 473 | 37 ms |
| 3 | H.264 | 8144 / 4 | 332 / 327 | 39、21 ms |
| 4 | HEVC | 54192 / 20 | 2163 / 2158 | 46、32 ms |

四路序号均无断点，所有 SR 发送包数/字节数与实发 payload 相符。八次严格视频解码均退出 0，VLC 录像转 rawvideo 时有非单调 DTS 提示。四份网卡 TS 对应 13/12/11/52 段低运动，VLC 对应 13/12/10/51 段。按发端首包时间约束可能的原片位置，三处图像匹配校准 25→30 fps，同步到原片偏移约 24/264/484/1004 帧。在五个输出帧间隔（200 ms）以上的候选中，没有对应原片持续六个间隔运动的额外冻结。VLC 四路在现场均有原生快照，第一至三路自然退役后仍可显示最后一张图片。

## 实际命令

目标机在项目根目录沿用 RK848 的 mtenv、ffenv 与依赖环境。以下为本轮完整临时脚本。Windows 接收端运行其后的命令。

```bash
#!/usr/bin/env bash
base=$PWD/out/acceptance/rk853/dynamic-rk853
mkfifo "$base.control"
exec 9<>"$base.control"
/usr/sbin/tcpdump -i any -n -s 0 -U -w "$base.pcap" 'udp portrange 60620-60621 or udp portrange 61920-61927' > "$base-capture.log" 2>&1 &
capture_pid=$!
$PWD/out/build/rk-release/media_transcode_realtime_video_cli --media-id dynamic-rk853 --egress-capacity-bps 50000000 --input-type rtp --output-layout mpegts --output-transport rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:60620 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --rtp-host 192.168.96.122 --rtp-port 61920 --sdp "$base.sdp" --video-codec hevc --rc cbr --width 1920 --height 1080 --fps 25 --bitrate 6000 --gop 50 --no-audio < "$base.control" > "$base-cli.log" 2>&1 &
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
```

```powershell
$p=Start-Process 'D:/Wireshark/dumpcap.exe' -ArgumentList '-i "\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}" -s 0 -f "udp and (dst portrange 61920-61927)" -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk853.pcapng -a duration:200 -q' -WindowStyle Hidden -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk853-capture.log' -PassThru; "CAP=$($p.Id)";$cap=$p
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk853-0-vlc.log --extraintf=rc --rc-host=127.0.0.1:63040 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk853-0-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=50 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-rk853-0-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk853-0-received.ts}}" --sout-keep rtp://@:61920' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk853-1-vlc.log --extraintf=rc --rc-host=127.0.0.1:63042 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk853-1-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=50 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-rk853-1-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk853-1-received.ts}}" --sout-keep rtp://@:61922' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk853-2-vlc.log --extraintf=rc --rc-host=127.0.0.1:63044 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk853-2-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=50 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-rk853-2-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk853-2-received.ts}}" --sout-keep rtp://@:61924' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk853-3-vlc.log --extraintf=rc --rc-host=127.0.0.1:63046 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk853-3-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=50 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-rk853-3-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk853-3-received.ts}}" --sout-keep rtp://@:61926' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
```

网卡按端口剥离 RTP 得到各路 TS，分别与 VLC 录像解码；原片同尺寸缩放用于运动对照。

```text
D:/mabs/local64/bin-video/ffmpeg.exe -v error -xerror -err_detect explode -threads 5 -i FILE -map 0:v:0 -filter_threads 2 -vf scale=64:36:flags=area,format=gray -fps_mode passthrough -f rawvideo -
```

清理 186 个本机实流文件和本地同步归档，复核 RK853 残留 0 个。目标机清理 13 个本轮临时文件、构建日志、同步归档及空验收目录，保留回退包、新 CLI 和 r4。
