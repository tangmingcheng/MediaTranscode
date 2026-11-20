# rk529 四源 MPP 解码缓冲与发送复验

目标机首轮运行 `nohup python3 acceptance/rk529/trace.py >acceptance/rk529/runner.log 2>&1 &`，重入运行 `nohup bash acceptance/rk529/reentry.sh >acceptance/rk529/reentry-runner.log 2>&1 &`。

```python
#!/usr/bin/env python3
import os, pathlib, subprocess
t=pathlib.Path('/sys/kernel/tracing')
g='mt_rk529'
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
 for name,off,fields in [('write',0x63c200,''),('au',0x812600,''),('sent',0x4814c4,'seq=%x1:u64 start=%x2:s64 done=%x3:s64'),('target',0x1589d4,'due=%x1:s64'),('prefix',0x80a4d0,'')]:
  put(t/'uprobe_events',f'p:{g}/{name} {exe}:0x{off:x} {fields}',True)
  owned.append(name)
 mpp=pathlib.Path('out/dependency-work/prefix-mpp-cancel-eos-20261118/lib/librockchip_mpp.so').resolve()
 for n,k,o,f in [('pool_limit','p',0x770a0,'grp=%x0:x64 count=%x2:u32'),('pool_check','p',0x76f40,'grp=%x0:x64'),('pool_count','r',0x76f40,'unused=$retval:s32')]:
  put(t/'uprobe_events',f'{k}:{g}/{n} {mpp}:0x{o:x} {f}',True)
  owned.append(n)
 put(i/'events'/g/'enable',1)
 put(i/'tracing_on',1)
 subprocess.run(['bash','acceptance/rk529/run.sh'],check=True)
finally:
 put(i/'tracing_on',0)
 with (i/'trace').open('rb') as src,open('acceptance/rk529/mux.trace','wb') as dst:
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
cd /home/tang/MediaTranscode-composition-09093919/acceptance/rk529
cat /proc/net/snmp >udp-before.txt
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200' >source0.out 2>source0.log &
s0=$!
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200' >source1.out 2>source1.log &
s1=$!
/home/tang/MediaTranscode-composition-09093919/out/build/rk-release/media_transcode_realtime_video_cli --media-id composition-rk529 --inputs '--input-type rtp --input-latency-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61030 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 150 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61040 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 200 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp '"'"'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210'"'"'' --inputs '--input-type rtp --input-latency-ms 250 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61050 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --preparation-storage-limit-bytes 2147483648 --grid fixed --audio-source 2 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62024 --sdp /home/tang/MediaTranscode-composition-09093919/acceptance/rk529/output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 1280 --height 720 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 >cli.log 2>cli-error.log &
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
cd /home/tang/MediaTranscode-composition-09093919/acceptance/rk529
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200' >reentry0.out 2>reentry0.log &
s0=$!
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200' >reentry1.out 2>reentry1.log &
s1=$!
printf 'REENTRY0=%s REENTRY1=%s\n' "$s0" "$s1" >reentry-pids.txt
wait "$s0"; echo REENTRY0_EXIT=$? >reentry-result.txt
wait "$s1"; echo REENTRY1_EXIT=$? >>reentry-result.txt
```

```powershell
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -vf "drawtext=fontfile=''C\:/Windows/Fonts/consola.ttf'':text=''frame=%{frame_num} pts=%{pts}'':fontsize=48:fontcolor=white:box=1:boxcolor=black:x=16:y=16" -c:v h264_nvenc -rc cbr -b:v 8200k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk529-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk529-source2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk529-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk529-source3.log' -PassThru; Write-Output "SOURCE3_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE3_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk529-vlc.log --extraintf=rc --rc-host=127.0.0.1:42120 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk529-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk529-received.ts}}" --sout-keep --video-filter=scene --scene-format=png --scene-ratio=300 --scene-prefix=composition-rk529-frame- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62024' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -vf "drawtext=fontfile=''C\:/Windows/Fonts/consola.ttf'':text=''frame=%{frame_num} pts=%{pts}'':fontsize=48:fontcolor=white:box=1:boxcolor=black:x=16:y=16" -c:v h264_nvenc -rc cbr -b:v 8200k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk529-reentry2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk529-reentry2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk529-reentry3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk529-reentry3.log' -PassThru; Write-Output "SOURCE3_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE3_EXIT=$($p.ExitCode)"; exit $p.ExitCode
```
首轮 trace 1869624、源 1869631/1869632、CLI 1869633、monitor 1869635、Windows 源 31908/35452、VLC 26452。VLC 原生第 2101 帧四格正常，左下 frame=2105、pts=70.166667。采样到四个运行时解码组配置上限均为 30；本轮启动期有三个组读到过 unused=0，随后均恢复，最长一次从首个 0 到下一次正值约 35.244 ms。此轮成功启动，不能据此断言 rk528 的源 2 长期停读是同一原因。

采集期间执行 `cat /sys/kernel/tracing/instances/mt_rk529/trace >acceptance/rk529/startup.trace`；以下为 `python3 acceptance/rk529/report.py` 的实际脚本。
```python
import re,collections
from pathlib import Path
p=Path('acceptance/rk529')
logs=(p/'cli.log').read_text(errors='replace').splitlines()
fails=[l for l in logs if 'stage=pending_au_failure' in l]
if fails:
 v=dict(re.findall(r'(\w+)=([-\w]+)',fails[-1]))
 a,b=int(v['adapted_created_steady_ns'])/1e9,int(v['write_entered_steady_ns'])/1e9
 print('failed',v['stream'],v['canonical_sequence'],'prewrite ms',(b-a)*1000)
else:a,b=0,0
trace=p/'mux.trace'
if not trace.exists():trace=p/'startup.trace'
due={};ranges=collections.defaultdict(list);group={};seqs=[]
for l in trace.open():
 m=re.search(r'-(\d+) \[\d+\].*? (\d+\.\d+): (\w+): (.*)',l)
 if not m:continue
 tid,ts,k,data=m.groups(); t=float(ts)
 fields=dict(re.findall(r'(\w+)=(\S+)',data))
 if k=='pool_check':group[tid]=fields['grp']
 if k=='pool_count' and tid in group:ranges[group[tid]].append(int(fields['unused']))
 if k=='target':due[tid]=int(fields['due'])
 if k=='sent' and tid in due:
  s,e=int(fields['start']),int(fields['done'])
  seqs.append((t,int(fields['seq']),due.pop(tid),s,e))
print('pools',[(g,min(v),len(v),v.count(0)) for g,v in ranges.items()])
if fails:
 last=max([x[0] for x in seqs],default=b)
 for title,lo,hi in [('before-write',a,b),('after-write',b,last)]:
  rows=[x for x in seqs if lo<=x[0]<=hi]
  if not rows: continue
  print(title,'seq',rows[0][1],rows[-1][1],'count',len(rows),'ms (span / ideal gap / start lateness / submit)',(rows[-1][4]-rows[0][2])/1e6,sum(y[2]-x[4] for x,y in zip(rows,rows[1:]))/1e6,sum(x[3]-x[2] for x in rows)/1e6,sum(x[4]-x[3] for x in rows)/1e6,'seq skips',sum(y[1]!=x[1]+1 for x,y in zip(rows,rows[1:])))
```
首轮四源退出 0。重入 runner 1885217、目标源 1885223/1885224、Windows 源 12032/25164。CLI 自行退出 1，失败视频 4147；发送期限 145530867078 ns，可用起点 145520843505 ns，剩余需求 12104960 ns，短缺 2081387 ns。首段发布至协议提交完成 30.837449 ms，提交完成至 mux 恢复 0.088085 ms。平均整机口径进程 CPU 18.812664%，RSS 首次/峰值/末次为 13368/70136/70136 KiB。失败后目标重入源退出 255，VLC 经 RC quit 退出，未完成重入音频及 A/V 漂移验收。
视频适配完成到进入 mux 为 69.967280 ms。其间完整匹配连续发送序号 120707..120899，共 193 报，首个目标至最后完成 69.677694 ms，其中上报完成至下报目标间隔共 41.114880 ms、目标至提交开始共 16.710457 ms、提交开始至完成共 11.852357 ms。进入 mux 后到本次采得的最后提交序号 120900..120984，共 85 报，三个分量为 18.224640、10.025080、4.653324 ms。这些是时间窗口中的物理提交，未将所有包归属于一个视频帧；提交区间还包含许可和会话工作。
运行后移除 MediaScheduledDatagramSenderNode 每次真实提交前构造临时错误消息的步骤，按首次提交或重试的实际结果直接初始化。两个独立源码审查均 PASS。目标机全核心增量重新编译并链接 realtime CLI 成功，SHA-256 为 3e0a1b1daefc05c6b2e9c300819427594aea0301a9b28b13a7d09e9649605896。本轮统计来自修改前 CLI，不能据此认定节省的时间或重入结果。
Windows 重入源清理退出 -1。已清理本机 27 个测试文件及目标机本轮目录、探针、同步补丁和构建日志；8 个目标 PID 均已退出。
