# RK737 四源发送等待与候选帧归还对照

原 Release CLI 328607，源 328605/328606、3296/6440，VLC 3468，观察器 328608、监控 328610/328611。目标机 setsid nohup bash run.sh 启动。全程 742 次候选归还最大 69.418 µs，未观察到持锁过滤线程栈。VLC 接收 6993224 B、生成三张帧图。CPU 单核口径平均 187.14%，峰值工作集 55283712 B，droppedBuffers=0。未完成持续 A/V 漂移与重入验收。

CLI 自然退出 1。序号 6079 的等待入口 9507112135 ns，目标 9507247427 ns，预期等待 135.292 µs；实际完成等待 9511826435 ns，总计 4.714300 ms，随后仅用 6.709 µs 到达提交前检查。检查晚于原预约截止 1.166779 ms。一次等待、一次 deadline 返回；Linux timer slack 设置耗时 309.173 µs，单此阶段已超过初始剩余等待；等待 API 墙钟 4.389669 ms。未采集内核唤醒到调度上 CPU 的间隔，不能拆分该等待 API 内部耗时。应用等待路径单独即可触发本轮失败。

## 原始失败诊断

[2026-11-27 10:16:14.473] [info] [graph][runtime.node] datagram_reservation_trace stage=submit_deadline_missed generation=1 endpoint=1 sequence=6079 release_master_ns=9471126672 deadline_master_ns=9510883325 publication_role=media original_protocol_deadline_master_ns=9598367306 prefix_completion_limit_master_ns=9564651635 materialized_master_ns=9453135244 planning_generation=1 planning_cursor=653 planning_cursor_revision=1 planning_publication=660 planning_protocol_begin=0 planning_protocol_end=85 planning_committed_sequence=6001 planning_observed_master_ns=9452990575 planning_projected_available_master_ns=9462001691 mux_publication_ready_master_ns=9453062034 planning_submitted_service=available planning_submitted_generation=1 planning_submitted_sequence=6001 planning_submit_completed_master_ns=9451553796 planning_service_duration_ns=126720 planning_scope_available_master_ns=9451680516 activation_started_master_ns=9462608471 activation_completed_master_ns=9462619555 permit_started_master_ns=9507092593 permit_completed_master_ns=9507094051 snapshot_started_master_ns=9507094926 snapshot_sampled_master_ns=9507107176 snapshot_completed_master_ns=9507108343 reservation_completed_master_ns=9507110093 wait_started_master_ns=9507112135 wait_completed_master_ns=9511826435 submit_observed_master_ns=9511833144 wait_attempts=1 wait_incomplete=0 wait_notified_count=0 wait_deadline_count=1 wait_interrupted_count=0 wait_unavailable_count=0 wait_call_count=1 wait_call_total_ns=4709051 wait_call_max_ns=4709051 wait_before_call_count=1 wait_before_call_total_ns=875 wait_before_call_max_ns=875 wait_arm_count=0 wait_arm_total_ns=0 wait_arm_max_ns=0 wait_api_wall_count=1 wait_api_wall_total_ns=4389669 wait_api_wall_max_ns=4389669 wait_linux_slack_set_count=1 wait_linux_slack_set_total_ns=309173 wait_linux_slack_set_max_ns=309173 wait_linux_slack_restore_count=1 wait_linux_slack_restore_total_ns=2334 wait_linux_slack_restore_max_ns=2334 wait_return_to_next_clock_count=1 wait_return_to_next_clock_total_ns=4375 wait_return_to_next_clock_max_ns=4375 wait_target_lateness_count=1 wait_target_lateness_total_ns=4579008 wait_target_lateness_max_ns=4579008 max_lateness_sequence=6079 max_lateness_target_master_ns=9507247427 max_lateness_next_master_ns=9511826435 max_lateness_requested_ns=135292 max_lateness_outcome=deadline max_lateness_sampled_steady_ns=946323155344491 max_lateness_next_steady_ns=946323160058792 max_lateness_api_begin_steady_ns=946323155659498 max_lateness_api_end_steady_ns=946323160049167 worst_wait_metric=call_wall worst_wait_sequence=6079 worst_wait_target_master_ns=9507247427 worst_wait_sampled_master_ns=9507112135 worst_wait_sampled_steady_ns=946323155344491 worst_wait_timeout_ns=135292 worst_wait_entered_steady_ns=946323155345366 worst_wait_returned_steady_ns=946323160054417 worst_wait_arm_before_steady_ns=unavailable worst_wait_arm_after_steady_ns=unavailable worst_wait_api_before_steady_ns=946323155659498 worst_wait_api_returned_steady_ns=946323160049167 worst_wait_windows_due_100ns=unavailable worst_wait_windows_result=unavailable worst_wait_windows_error=unavailable worst_wait_windows_pid=unavailable worst_wait_windows_tid=unavailable worst_wait_windows_qpc_frequency_hz=unavailable worst_wait_linux_tid=329226 worst_wait_linux_scheduler_policy=0 worst_wait_linux_timer_slack_ns=50000 worst_wait_linux_timer_slack_error=unavailable worst_wait_linux_slack_set_before_ns=946323155350033 worst_wait_linux_slack_set_after_ns=946323155659206 worst_wait_linux_slack_restore_before_ns=946323160049750 worst_wait_linux_slack_restore_after_ns=946323160052084 worst_wait_linux_slack_set_error=unavailable worst_wait_linux_slack_restore_error=unavailable worst_wait_next_master_ns=9511826435 worst_wait_next_steady_ns=946323160058792 worst_wait_outcome=deadline original_error="IoFailure: scheduled datagram submit exceeded its original deadline generation=1 sequence=6079 endpoint=1 release_ns=9471126672 reserved_at_ns=9507107176 not_before_ns=9507247427 deadline_ns=9510666365 observed_at_ns=9511833144"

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
cd /home/tang/MediaTranscode-composition-09093919/acceptance/rk737
cat /proc/net/snmp >udp-before.txt
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200' >source0.out 2>source0.log &
s0=$!
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200' >source1.out 2>source1.log &
s1=$!
/home/tang/MediaTranscode-composition-09093919/out/build/rk-release/media_transcode_realtime_video_cli --media-id composition-rk737 --inputs '--input-type rtp --input-latency-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61030 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 150 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61040 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 200 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp '"'"'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210'"'"'' --inputs '--input-type rtp --input-latency-ms 250 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61050 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --preparation-storage-limit-bytes 2147483648 --grid fixed --audio-source 2 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42024 --sdp /home/tang/MediaTranscode-composition-09093919/acceptance/rk737/output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 >cli.log 2>cli-error.log &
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
            if not t.exists():continue
            other=(t/'syscall').read_text().split()
            if len(other)!=9:continue
            data=os.pread(mem,2048,int(other[-2],16))
            matches=[]
            maps=(root/'maps').read_text().splitlines()
            for row in maps:
                cols=row.split()
                if len(cols)<6 or 'x' not in cols[1]:continue
                lo,hi=map(lambda x:int(x,16),cols[0].split('-'))
                for i,(v,) in enumerate(struct.iter_unpack('Q',data)):
                    if lo<=v<hi: matches.append((i,cols[-1].split('/')[-1],hex(v-lo+int(cols[2],16))))
            print(a,other[0],other[1],p.name,hex(addr),lock,owner,kind,name,state,matches,flush=True)
    except (FileNotFoundError,ProcessLookupError,PermissionError,OSError,ValueError,struct.error):pass
    time.sleep(.005)
os.close(mem)
```

## Windows 媒体命令

```
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -vf "drawtext=fontfile=''C\:/Windows/Fonts/consola.ttf'':text=''frame=%{frame_num} pts=%{pts}'':fontsize=48:fontcolor=white:box=1:boxcolor=black:x=16:y=16" -c:v h264_nvenc -rc cbr -b:v 8200k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk737-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk737-source2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk737-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk737-source3.log' -PassThru; Write-Output "SOURCE3_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE3_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk737-vlc.log --extraintf=rc --rc-host=127.0.0.1:42120 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk737-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk737-received.ts}}" --sout-keep --video-filter=scene --scene-format=png --scene-ratio=300 --scene-prefix=composition-rk737-frame- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:42024' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
```
