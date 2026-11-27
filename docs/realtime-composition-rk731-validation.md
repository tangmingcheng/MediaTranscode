# RK731 真实四源归还锁采样

目标机启动命令 `setsid nohup bash run.sh </dev/null >runner.log 2>&1 &`。

```bash
#!/usr/bin/env bash
source /opt/mt-tools/mtenv.sh
mtenv on
source /etc/profile.d/ffenv.sh
ffenv on
export PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin:$PATH
export LD_LIBRARY_PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/mpp-lineage/build/mpp:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavutil:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavfilter:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavformat:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libswresample:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libswscale:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavcodec:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/lib:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-mpp-cancel-eos-20261118/lib:/opt/mt-tools/gcc-12.4-native/lib64
set -u
cd /home/tang/MediaTranscode-composition-09093919/acceptance/rk731
cat /proc/net/snmp >udp-before.txt
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200' >source0.out 2>source0.log &
s0=$!
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200' >source1.out 2>source1.log &
s1=$!
python3 lockprobe.py /home/tang/MediaTranscode-composition-09093919/out/build/rk-release/media_transcode_realtime_video_cli --media-id composition-rk731 --inputs '--input-type rtp --input-latency-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61030 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 150 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61040 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 200 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp '"'"'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210'"'"'' --inputs '--input-type rtp --input-latency-ms 250 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61050 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --preparation-storage-limit-bytes 2147483648 --grid fixed --audio-source 2 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42024 --sdp /home/tang/MediaTranscode-composition-09093919/acceptance/rk731/output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 >cli.log 2>cli-error.log &
cli=$!
cat /proc/$cli/maps >cli-maps.txt 2>/dev/null
printf 'SOURCE0=%s SOURCE1=%s CLI=%s\n' "$s0" "$s1" "$cli" >pids.txt
(while kill -0 "$cli" 2>/dev/null; do date -Ins; ps -p "$cli" -o pid=,etimes=,pcpu=,rss=,vsz=; sleep 1; done) >monitor.log &
mon=$!
printf 'MONITOR=%s\n' "$mon" >>pids.txt
(while kill -0 "$cli" 2>/dev/null; do
    awk 'FNR==1 {size=0; exporter=""; inode=""} /^size:/ {size=$2} /^ino:/ {inode=$2} /^exp_name:/ {exporter=$2} size==5136384 && exporter!="" && inode!="" {seen[exporter "/" inode]=exporter} END {for(i in seen) n[seen[i]]++; for(e in n) print e,n[e]}' /proc/"$cli"/fdinfo/* 2>/dev/null
    sleep 1
done) >tile-exporters.log &
tilemon=$!
printf 'TILE_MONITOR=%s\n' "$tilemon" >>pids.txt
wait "$cli"; printf 'CLI_EXIT=%s\n' "$?" >result.txt
wait "$mon"
wait "$tilemon"
cat /proc/net/snmp >udp-after.txt
wait "$s0"; printf 'SOURCE0_EXIT=%s\n' "$?" >>result.txt
wait "$s1"; printf 'SOURCE1_EXIT=%s\n' "$?" >>result.txt
printf 'RUN_FINISHED=1\n' >>result.txt
```

```powershell
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -vf "drawtext=fontfile=''C\:/Windows/Fonts/consola.ttf'':text=''frame=%{frame_num} pts=%{pts}'':fontsize=48:fontcolor=white:box=1:boxcolor=black:x=16:y=16" -c:v h264_nvenc -rc cbr -b:v 8200k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk731-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk731-source2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk731-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk731-source3.log' -PassThru; Write-Output "SOURCE3_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE3_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk731-vlc.log --extraintf=rc --rc-host=127.0.0.1:42120 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk731-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk731-received.ts}}" --sout-keep --video-filter=scene --scene-format=png --scene-ratio=300 --scene-prefix=composition-rk731-frame- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:42024' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
```

临时目标机采样器 lockprobe.py 如下。

```python
import os, sys, struct, ctypes, mmap, time, fcntl, traceback
from pathlib import Path
P=os.getpid()
rd,wr=os.pipe()
if os.fork():
    os.close(wr)
    if os.read(rd,1)!=b'Y': sys.exit(2)
    os.close(rd)
    os.execv(sys.argv[1],sys.argv[1:])
os.close(rd)
lib=ctypes.CDLL(None,use_errno=True)
path=ctypes.create_string_buffer(os.path.realpath('../../out/dependency-work/ffmpeg-retry/libavutil/libavutil.so').encode())
fds=[]; page=os.sysconf('SC_PAGE_SIZE'); size=page*16
try:
    for cpu in os.sched_getaffinity(0):
        for offset in (0x31214,0x31218):
            a=bytearray(120);struct.pack_into('II',a,0,6,len(a));struct.pack_into('QQ',a,16,1,6)
            struct.pack_into('Q',a,40,3|(1<<25));struct.pack_into('I',a,48,1)
            struct.pack_into('QQ',a,56,ctypes.addressof(path),offset);struct.pack_into('i',a,92,1)
            fd=lib.syscall(241,(ctypes.c_char*len(a)).from_buffer(a),P,cpu,-1,8)
            if fd<0: raise OSError(ctypes.get_errno(),'perf_event_open')
            ring=mmap.mmap(fd,page+size,mmap.MAP_SHARED,mmap.PROT_READ|mmap.PROT_WRITE)
            fds.append((fd,ring,offset));fcntl.ioctl(fd,0x2400,0)
    with open('pool-events.txt','w',buffering=1) as out:
        print('observer',os.getpid(),'cli',P,'rings',len(fds),file=out)
        os.write(wr,b'Y');os.close(wr)
        while True:
            alive=os.path.exists('/proc/'+str(P))
            for fd,m,offset in fds:
                head,tail=struct.unpack_from('QQ',m,1024)
                def read(pos,n):
                    i=pos%size;k=min(n,size-i)
                    return m[page+i:page+i+k]+m[page:page+n-k]
                while tail<head:
                    kind,_,n=struct.unpack('IHH',read(tail,8))
                    if n<8 or n>size: raise RuntimeError('invalid record')
                    if kind==9:
                        pid,tid,t=struct.unpack('IIQ',read(tail+8,16))
                        print(t,tid,offset,file=out)
                    elif kind==2: print('lost',struct.unpack('QQ',read(tail+8,16))[1],file=out)
                    tail+=n
                struct.pack_into('Q',m,1032,tail)
            if not alive: break
            time.sleep(.02)
except Exception:
    traceback.print_exc(file=open('pool-error.txt','w'));os._exit(2)
```

## 实测结果

目标机 09:53:25 启动。源 0/1 PID 233549/233551，Windows 源 2/3 PID 27520/26120，VLC PID 25728。CLI PID 233552 打印四路 fixed、audio_source=2 后以 2 退出，stderr 最后为 "[CLI] fatal exception: Bad address"。观察进程 PID 233582 建立 16 个环，事件文件仅有头行。唯一进程采样 CPU 0.0%、RSS 8312 KiB，无法估计趋势；VLC 接收 0 B，无漂移、画面及归还耗时样本。此次在采到目标路径前结束，异常与探针是否存在因果关系仍未证实。

## RK732 同规格直接启动对照

完整命令为上文 bash 与 PowerShell 命令中的 rk731 全部替换为 rk732，并移除 CLI 命令前缀 python3 lockprobe.py。目标机源 PID 244563/244564、CLI 244565、监控 244567/244569；Windows 源 PID 36664/32108、VLC 27804。源 0/1 清理退出 255。CLI 成功启动并输出，最终自行退出 1。原始错误为 IoFailure: scheduled datagram submit exceeded its original deadline，generation=1 sequence=7749 endpoint=1 deadline_ns=11895374751 observed_at_ns=11896047799，超期 673048 ns。VLC 录制 9241892 B 并生成三张帧图；未验证重入或持续 A/V 漂移。平均进程 CPU（单核口径）183.86%，峰值工作集 59535360 B，droppedBuffers=0。video_cursor=8 构建 25.383 ms、四次归还合计 20.218 ms。此次直接启动未出现 Bad address，单次对照不能证明采样器导致异常；发送截止失败在关闭采样器后仍可复现。

### RK732 发送时间线复核

序号 7749 的 reserved_at_ns=11889401485，not_before_ns=11889593070。预约至最早可提交相距 0.191585 ms；最早可提交至原期限有 5.781681 ms；从最早可提交至观察时刻实际经过 6.454729 ms。MediaScheduledDatagramSenderNode 的 TrySubmit 在本次调用传输 adapter 前读取主时钟并检查期限。因此这条错误证明本次提交尝试在调用前已经超期，不能由它计算 sendmmsg 耗时，也不能排除先前经历过 WouldBlock。waitUntil 已记录 wait_started 与 wait_completed，失败时 logFailure 关联同一序号。RK732 摘录未保留这两个时刻；后续清理前应按失败序号保留整条预约诊断及相应等待记录，以区分等待返回延后和返回后处理延后。

## RK733 同规格提交完成时间对照

实际命令沿用 RK732，全部 rk732 改为 rk733。目标机源 259650/259651、CLI 259652、监控 259654/259656，Windows 源 30576/16056、VLC 35800。CLI 自行退出 1，约 29 秒时错误为 InvalidArgument: Datagram pacing submit differs from its active GBRA reservation。序号与预约均为 24073，started_ns=29019722263 completed_ns=29032865847 not_before_ns=29019666510 not_after_ns=29028756053 duration_ns=216960 observed_ns=29019465592。开始检查时距截止尚有 9.034 ms，完成采样晚 4.110 ms。本次两个采样之间耗时 13.144 ms，包括共享额度获取、代际提交许可、传输调用以及可能发生的抢占；未测得单独的系统调用用时。would_block=0 writable_waits=0，物理提交已计费 24073 个数据报，pacing_submitted=24072。该包不能重发。RK732 的提交前超期在本次未复现。

平均 CPU 单核口径 174.94%，峰值工作集 57966592 B，droppedBuffers=0。VLC 录制 29051076 B、四张帧图，未完成重入、持续 A/V 漂移与完整验收。

### 时钟域核验

目标机路由到 VLC 使用 eth0。ethtool -T eth0 报告 TX_SOFTWARE、TX_HARDWARE 及 PTP Hardware Clock 0；tc qdisc show dev eth0 显示 mq 下两个 pfifo_fast。内核为 5.10.110-g1cf46ce40714-dirty。只读打开 /dev/ptp0，连续 128 次用两次 time.monotonic_ns() 夹住一次 PHC clock_gettime_ns()，最窄采样区间为 2625 ns。这只证明本机可读取两时钟并约束当次读数误差。RK733 当时缺少相应时钟配对与包号关联，无法追溯其实际发包时刻。

生产 Linux adapter 在请求 evidence 时设置 TX_SOFTWARE、SOFTWARE、OPT_ID、OPT_TSONLY，通过错误队列返回 LinuxSoftwareRealtime。RK626 临时观测已取得包号关联的硬件时间戳。后续可复用该观测，在同一轮记录主时钟到 monotonic 的映射及前后 PHC 对照，保留误差边界，再判断已提交的失败包是否实际错过发送期限。Linux 接口语义见 https://docs.kernel.org/networking/timestamping.html 。
