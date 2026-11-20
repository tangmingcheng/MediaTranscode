# rk526 四源重入 mux 等待与轮询耗时

目标机首轮 `nohup python3 acceptance/rk526/trace.py >acceptance/rk526/runner.log 2>&1 &`，重入 `nohup bash acceptance/rk526/reentry.sh >acceptance/rk526/reentry-runner.log 2>&1 &`。

```python
#!/usr/bin/env python3
import os, pathlib, subprocess, time
t=pathlib.Path('/sys/kernel/tracing')
g='mt_rk526'
i=t/'instances'/g
exe=pathlib.Path('out/build/rk-release/media_transcode_realtime_video_cli').resolve()
def put(path,value,append=False):
 fd=os.open(path,os.O_WRONLY|(os.O_APPEND if append else 0))
 try: os.write(fd,(str(value)+'\n').encode())
 finally: os.close(fd)
owned=[]
i.mkdir()
try:
 put(i/'tracing_on',0)
 put(i/'trace_clock','mono')
 for name,off in [('write',0x63c200),('poll',0x6409c4),('au',0x812600)]:
  put(t/'uprobe_events',f'p:{g}/{name} {exe}:0x{off:x}',True)
  owned.append(name)
 for phase,kind,addr,fields in [('poll_end','r',0x6409c4,''),('wait_begin','p',0x4e2710,' policy=%x2:u8 ns=%x3:s64 timed=%x4:u8'),('wait_end','r',0x4e2710,'')]:
  put(t/'uprobe_events',f'{kind}:{g}/{phase} {exe}:0x{addr:x}{fields}',True)
  owned.append(phase)
 proc=subprocess.Popen(['bash','acceptance/rk526/run.sh'])
 ids=pathlib.Path('acceptance/rk526/pids.txt')
 while proc.poll() is None:
  if ids.exists() and 'CLI=' in ids.read_text():
   cli=ids.read_text().split('CLI=')[1].split()[0]
   matches=[p for p in pathlib.Path('/proc',cli,'task').glob('*/comm') if p.exists() and p.read_text().strip()=='mt-n96']
   if matches: break
  time.sleep(.2)
 if proc.poll() is not None: raise RuntimeError('mux worker unavailable')
 tid=matches[0].parent.name
 print('mux_tid',tid,flush=True)
 for name in owned: put(i/'events'/g/name/'filter',f'common_pid == {tid}')
 put(i/'events'/g/'enable',1)
 put(i/'tracing_on',1)
 proc.wait()
finally:
 put(i/'tracing_on',0)
 with (i/'trace').open('rb') as src,open('acceptance/rk526/mux.trace','wb') as dst:
  import shutil
  shutil.copyfileobj(src,dst)
 if owned: put(i/'events'/g/'enable',0)
 i.rmdir()
 for name in reversed(owned): put(t/'uprobe_events',f'-:{g}/{name}',True)
```

```bash
#!/usr/bin/env bash
source /opt/mt-tools/mtenv.sh
mtenv on
source /etc/profile.d/ffenv.sh
ffenv on
export PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin:$PATH
export LD_LIBRARY_PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/lib:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-mpp-cancel-eos-20261118/lib:/opt/mt-tools/gcc-12.4-native/lib64
set -u
cd /home/tang/MediaTranscode-composition-09093919/acceptance/rk526
cat /proc/net/snmp >udp-before.txt
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200' >source0.out 2>source0.log &
s0=$!
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200' >source1.out 2>source1.log &
s1=$!
/home/tang/MediaTranscode-composition-09093919/out/build/rk-release/media_transcode_realtime_video_cli --media-id composition-rk526 --inputs '--input-type rtp --input-latency-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61030 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 150 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61040 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 200 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp '"'"'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210'"'"'' --inputs '--input-type rtp --input-latency-ms 250 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61050 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --preparation-storage-limit-bytes 2147483648 --grid fixed --audio-source 2 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62024 --sdp /home/tang/MediaTranscode-composition-09093919/acceptance/rk526/output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 1280 --height 720 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 >cli.log 2>cli-error.log &
cli=$!
cat /proc/$cli/maps >cli-maps.txt 2>/dev/null
printf 'SOURCE0=%s SOURCE1=%s CLI=%s\n' "$s0" "$s1" "$cli" >pids.txt
(while kill -0 "$cli" 2>/dev/null; do date -Ins; ps -p "$cli" -o pid=,etimes=,pcpu=,rss=,vsz=; { date -Ins; ls -l /proc/$cli/fd; cat /proc/$cli/net/udp; } >>socket-monitor.log 2>&1; sleep 1; done) >monitor.log &
mon=$!
printf 'MONITOR=%s\n' "$mon" >>pids.txt
wait "$cli"; printf 'CLI_EXIT=%s\n' "$?" >result.txt
wait "$mon"
cat /proc/net/snmp >udp-after.txt
wait "$s0"; printf 'SOURCE0_EXIT=%s\n' "$?" >>result.txt
wait "$s1"; printf 'SOURCE1_EXIT=%s\n' "$?" >>result.txt
printf 'RUN_FINISHED=1\n' >>result.txt
```

```bash
#!/usr/bin/env bash
source /opt/mt-tools/mtenv.sh
mtenv on
source /etc/profile.d/ffenv.sh
ffenv on
export PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin:$PATH
export LD_LIBRARY_PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/lib:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-mpp-cancel-eos-20261118/lib:/opt/mt-tools/gcc-12.4-native/lib64
set -u
cd /home/tang/MediaTranscode-composition-09093919/acceptance/rk526
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200' >reentry0.out 2>reentry0.log &
s0=$!
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200' >reentry1.out 2>reentry1.log &
s1=$!
printf 'REENTRY0=%s REENTRY1=%s\n' "$s0" "$s1" >reentry-pids.txt
wait "$s0"; echo REENTRY0_EXIT=$? >reentry-result.txt
wait "$s1"; echo REENTRY1_EXIT=$? >>reentry-result.txt
```

```powershell
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -vf "drawtext=fontfile=''C\:/Windows/Fonts/consola.ttf'':text=''frame=%{frame_num} pts=%{pts}'':fontsize=48:fontcolor=white:box=1:boxcolor=black:x=16:y=16" -c:v h264_nvenc -rc cbr -b:v 8200k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk526-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk526-source2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk526-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk526-source3.log' -PassThru; Write-Output "SOURCE3_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE3_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk526-vlc.log --extraintf=rc --rc-host=127.0.0.1:42120 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk526-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk526-received.ts}}" --sout-keep --video-filter=scene --scene-format=png --scene-ratio=300 --scene-prefix=composition-rk526-frame- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62024' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -vf "drawtext=fontfile=''C\:/Windows/Fonts/consola.ttf'':text=''frame=%{frame_num} pts=%{pts}'':fontsize=48:fontcolor=white:box=1:boxcolor=black:x=16:y=16" -c:v h264_nvenc -rc cbr -b:v 8200k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk526-reentry2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk526-reentry2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk526-reentry3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk526-reentry3.log' -PassThru; Write-Output "SOURCE3_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE3_EXIT=$($p.ExitCode)"; exit $p.ExitCode
```
首轮四源全部退出 0。trace 1707379，目标源 1707502、1707503，CLI 1707505，监控 1707512，mux TID 1707850，Windows 源 30440、36708，VLC 36548。VLC 第 2101 帧确认四格，左下 frame=2105、pts=70.166667。重入 runner 1723312、目标源 1723313、1723314、Windows 源 27024、36008。重入期间 CLI 自行退出 1。目标重入源中止退出 255，VLC 经 RC quit 退出。平均整机口径进程 CPU 19.001619%，RSS 首次/峰值/最后为 13044/62404/62404 KiB。每秒 FD 快照峰值 500，临近退出为 215；未记录到本轮内核 RGA fence FD 错误。
增加仅匹配 mux TID 的 sched_switch（prev_pid 或 next_pid）、sched_wakeup（pid）以及 commit_check、prefix_prepare、maintenance 入口（CLI 文件偏移 0x8197e4、0x80a4d0、0x8119a0）。保留的环形缓冲中 timed/untimed 等待都存在，最长配对间隔分别约 64.583/70.296 ms。各 CPU 独立覆盖旧记录，进出计数不完全匹配。这次终止点在视频滤镜初始化，不能用这些间隔解释 rk525 的 mux 失败。
首个失败节点 26 VideoFilterNode，scale_rkrga 配置输出 pad 时报告 No RGA2/RGA3 hw available，avfilter_graph_config(video) 返回 ENOSYS (-38)。目标 FFmpeg rkrga_common.c 第 1108–1120 行将 querystring(RGA_VERSION) 返回的字符串直接用于五次 strstr；vf_vpp_rkrga.c 第 316 行还有一次独立查询。CLI 映射的 /usr/local/lib/aarch64-linux-gnu/librga.so.2.2.0（SHA-256 53d97c03ad7f2e514106a9cd849eae2f17a61441a30b23856c08c5a93dc17e3c）中 querystring::info 是静态对象，反汇编出现赋值与 c_str()，构造使用 __cxa_guard_acquire/release。并行初始化共享返回存储是具体风险；尚无本次失败调用实际返回字符串的记录。音频恢复及持续漂移未通过验收。
Windows 两个重入源中止退出 -1。本机 27 个文件清理后复查为零；目标机文件按清单清理后已移除空目录，8 个 PID 已退出，探针无残留。

## RKMPP 官方候选库对照

目标库文件名为 librga.so.2.2.0，库内 API 版本为 1.10.5_[11]。Rockchip 官方仓库提交 2b32edcb97b601b25683e2941d888c8515da6d55 的 Linux gcc-aarch64 库为 1.10.6_[3]，Git blob 8e1010308767b158c7fc7b6a3e6fe99e87fb02c2，SHA-256 e150bda757fb5e8a649c429ec7cabaf851aa2a3be554ed494d5519e8790d943b。仅离线比对。其 ELF 符号表仍有 32 字节 querystring::info，类型 STT_OBJECT，所在节为可写分配节，无 TLS 标志。该事实不足以判定新版的同步行为。[官方版本记录](https://github.com/airockchip/librga/blob/2b32edcb97b601b25683e2941d888c8515da6d55/CHANGELOG.md)

官方 1.10.6 修复列表包含 task API 的 acquire fence FD 泄漏和设备节点重复打开；未列出版本查询并发修复。前者与 rk523 的 release fence FD 分配失败尚未建立因果关系。官方文档定义 querystring 的结果内容，未在该接口说明中给出返回字符串跨线程的生命周期保证。[官方 RGA 指南](https://github.com/airockchip/librga/blob/2b32edcb97b601b25683e2941d888c8515da6d55/docs/Rockchip_Developer_Guide_RGA_EN.md)

目标 FFmpeg 全部三个版本查询入口为 libavcodec/rkmppdec.c:413（AFBC ON_RGA 分支）、libavfilter/rkrga_common.c:1108 和 libavfilter/vf_vpp_rkrga.c:316。仅串行化一个滤镜初始化函数无法覆盖这些入口。rk526 是否执行了解码器的可选分支仍未证实。
