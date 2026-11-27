# RK736 四源帧池锁持有者核验

原 Release CLI 317223，源 317221/317222、27532/16964，VLC 2836，旁路采集 317224、监控 317226/317228。目标机 setsid nohup bash run.sh 启动。目标机头文件实编 offsetof 核实 pthread_mutex_t 的 lock/owner/kind 偏移为 0/8/16。观察器只读本次 CLI。

视频游标 22、源 3 候选帧归还历时 153.843035 ms，单调时钟区间 [946156822102254,946156975945289]。区间内 12 次采样均为 mt-n6（318082）等待 0x7e48001310，锁值 2、kind 0、owner 318050，线程名 mt-n93。planner 日志明确 composition_filter_residence source=3 node=93 maximum_references=9810 prepared_surface_bytes=5136384。后两个数是规划产品，不是实际分配数。持有者 7 次 wchan=futex_wait_queue_me，5 次为 0。首样本用户栈槽 1 包含 libavutil+0x31218（pool_release_buffer 中 pthread_mutex_lock 返回地址），另有 0x31474 av_buffer_unref、0x3e338 av_frame_unref、0x3e42c av_frame_free。地址通过目标 libavutil addr2line -fe 核实；未取得 DWARF 行号。扫描栈槽并非完整回溯。同步对象及源过滤工作线程已识别，尚无持有者调用栈区分空池分配与其他池内操作。

CLI 自然退出 1，首错 MPEG-TS access unit has no transport service window，视频 dispatch_ns=8950148266，service_start_ns=9073516398，差 123.368132 ms。平均 CPU 单核口径 301.69%，峰值工作集 69431296 B，droppedBuffers=0。VLC 接收 0 B；无持续漂移、画面与重入验收结论。两路目标机源清理退出 255。

## run.sh

```
#!/usr/bin/env bash
source /opt/mt-tools/mtenv.sh
mtenv on
source /etc/profile.d/ffenv.sh
ffenv on
export PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin:$PATH
export LD_LIBRARY_PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/mpp-lineage/build/mpp:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavutil:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavfilter:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavformat:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libswresample:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libswscale:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavcodec:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/lib:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-mpp-cancel-eos-20261118/lib:/opt/mt-tools/gcc-12.4-native/lib64
set -u
cd /home/tang/MediaTranscode-composition-09093919/acceptance/rk736
cat /proc/net/snmp >udp-before.txt
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200' >source0.out 2>source0.log &
s0=$!
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200' >source1.out 2>source1.log &
s1=$!
/home/tang/MediaTranscode-composition-09093919/out/build/rk-release/media_transcode_realtime_video_cli --media-id composition-rk736 --inputs '--input-type rtp --input-latency-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61030 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 150 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61040 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 200 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp '"'"'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210'"'"'' --inputs '--input-type rtp --input-latency-ms 250 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61050 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --preparation-storage-limit-bytes 2147483648 --grid fixed --audio-source 2 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42024 --sdp /home/tang/MediaTranscode-composition-09093919/acceptance/rk736/output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 >cli.log 2>cli-error.log &
cli=$!
python3 observe.py "$cli" >waits.txt &
obs=$!
echo OBS=$obs >observer.pid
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
wait "$obs"
wait "$mon"
wait "$tilemon"
cat /proc/net/snmp >udp-after.txt
wait "$s0"; printf 'SOURCE0_EXIT=%s\n' "$?" >>result.txt
wait "$s1"; printf 'SOURCE1_EXIT=%s\n' "$?" >>result.txt
printf 'RUN_FINISHED=1\n' >>result.txt
```

## observe.py

```
import os,sys,time,struct,pathlib
root=pathlib.Path('/proc')/sys.argv[1]
mem=os.open(root/'mem',os.O_RDONLY)
nodes=[]
while root.exists():
    try:
        if not nodes or not all(p.exists() for p in nodes):
            nodes=[p for p in (root/'task').iterdir() if (p/'comm').read_text().strip()=='mt-n6']
        for p in nodes:
            a=time.monotonic_ns(); call=(p/'syscall').read_text().split()
            if len(call)!=9 or call[0]!='98' or call[2]!='0x80':continue
            addr=int(call[1],16); lock,count,owner,users,kind=struct.unpack('iIiii',os.pread(mem,20,addr))
            t=root/'task'/str(owner)
            name=(t/'comm').read_text().strip() if t.exists() else '-'
            state=(t/'wchan').read_text().strip() if t.exists() else '-'
            data=os.pread(mem,512,int(call[-2],16))
            matches=[]
            maps=(root/'maps').read_text().splitlines()
            for row in maps:
                cols=row.split()
                if len(cols)<6 or 'x' not in cols[1]:continue
                lo,hi=map(lambda x:int(x,16),cols[0].split('-'))
                for i,(v,) in enumerate(struct.iter_unpack('Q',data)):
                    if lo<=v<hi: matches.append((i,cols[-1].split('/')[-1],hex(v-lo+int(cols[2],16))))
            print(a,p.name,hex(addr),lock,owner,kind,name,state,matches,flush=True)
    except (FileNotFoundError,ProcessLookupError,PermissionError,OSError,ValueError,struct.error):pass
    time.sleep(.005)
os.close(mem)
```

## Windows 媒体命令

```
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -vf "drawtext=fontfile=''C\:/Windows/Fonts/consola.ttf'':text=''frame=%{frame_num} pts=%{pts}'':fontsize=48:fontcolor=white:box=1:boxcolor=black:x=16:y=16" -c:v h264_nvenc -rc cbr -b:v 8200k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk736-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk736-source2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk736-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk736-source3.log' -PassThru; Write-Output "SOURCE3_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE3_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk736-vlc.log --extraintf=rc --rc-host=127.0.0.1:42120 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk736-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk736-received.ts}}" --sout-keep --video-filter=scene --scene-format=png --scene-ratio=300 --scene-prefix=composition-rk736-frame- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:42024' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
```
