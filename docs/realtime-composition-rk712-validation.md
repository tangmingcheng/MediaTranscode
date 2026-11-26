# RK712 四源 4K 自动发送窗口复验

目标机运行脚本使用以下内容，启动命令为 `setsid nohup bash run.sh </dev/null >runner.log 2>&1 &`。Windows 使用下列三条独立命令。

```bash
#!/usr/bin/env bash
source /opt/mt-tools/mtenv.sh
mtenv on
source /etc/profile.d/ffenv.sh
ffenv on
export PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin:$PATH
export LD_LIBRARY_PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavcodec:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/lib:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-mpp-cancel-eos-20261118/lib:/opt/mt-tools/gcc-12.4-native/lib64
set -u
cd /home/tang/MediaTranscode-composition-09093919/acceptance/rk712
cat /proc/net/snmp >udp-before.txt
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200' >source0.out 2>source0.log &
s0=$!
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200' >source1.out 2>source1.log &
s1=$!
/home/tang/MediaTranscode-composition-09093919/out/build/rk-release/media_transcode_realtime_video_cli --media-id composition-rk712 --inputs '--input-type rtp --input-latency-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61030 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 150 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61040 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 200 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp '"'"'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210'"'"'' --inputs '--input-type rtp --input-latency-ms 250 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61050 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --preparation-storage-limit-bytes 2147483648 --grid fixed --audio-source 2 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42024 --sdp /home/tang/MediaTranscode-composition-09093919/acceptance/rk712/output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 >cli.log 2>cli-error.log &
cli=$!
cat /proc/$cli/maps >cli-maps.txt 2>/dev/null
printf 'SOURCE0=%s SOURCE1=%s CLI=%s\n' "$s0" "$s1" "$cli" >pids.txt
(while kill -0 "$cli" 2>/dev/null; do date -Ins; ps -p "$cli" -o pid=,etimes=,pcpu=,rss=,vsz=; sleep 1; done) >monitor.log &
mon=$!
python3 sample.py "$cli" >samples.log 2>&1 &
sampler=$!
printf 'SAMPLER=%s\n' "$sampler" >>pids.txt
printf 'MONITOR=%s\n' "$mon" >>pids.txt
wait "$cli"; printf 'CLI_EXIT=%s\n' "$?" >result.txt
wait "$mon"
wait "$sampler"
cat /proc/net/snmp >udp-after.txt
wait "$s0"; printf 'SOURCE0_EXIT=%s\n' "$?" >>result.txt
wait "$s1"; printf 'SOURCE1_EXIT=%s\n' "$?" >>result.txt
printf 'RUN_FINISHED=1\n' >>result.txt

```

```powershell
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -vf "drawtext=fontfile=''C\:/Windows/Fonts/consola.ttf'':text=''frame=%{frame_num} pts=%{pts}'':fontsize=48:fontcolor=white:box=1:boxcolor=black:x=16:y=16" -c:v h264_nvenc -rc cbr -b:v 8200k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk712-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk712-source2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk712-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk712-source3.log' -PassThru; Write-Output "SOURCE3_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE3_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk712-vlc.log --extraintf=rc --rc-host=127.0.0.1:42120 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk712-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk712-received.ts}}" --sout-keep --video-filter=scene --scene-format=png --scene-ratio=300 --scene-prefix=composition-rk712-frame- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:42024' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
```



## 单线程调用栈诊断

采样器连续两次看到同一 futex 系统调用参数后，短暂停止本轮 CLI 的 mt-n6，读 ARM64 寄存器与帧指针链，立即恢复该线程。采样会扰动时间，仅作归因。

```python
import ctypes, os, pathlib, struct, sys, time
pid = int(sys.argv[1])
proc = pathlib.Path('/proc') / str(pid)
lib = ctypes.CDLL(None, use_errno=True)
def trace(op, tid, addr, data):
    if lib.ptrace(op, tid, ctypes.c_void_p(addr), data) == -1:
        raise OSError(ctypes.get_errno(), os.strerror(ctypes.get_errno()))
class Iovec(ctypes.Structure):
    _fields_ = [('base',ctypes.c_void_p),('length',ctypes.c_size_t)]
while proc.is_dir():
    try:
        task = next((t for t in (proc/'task').iterdir() if (t/'comm').read_text().strip() == 'mt-n6'), None)
    except OSError:
        task = None
    if task: break
    time.sleep(.01)
else: sys.exit()
tid = int(task.name)
print('TID',tid,flush=True)
previous = None
with open(proc/'mem','rb',buffering=0) as mem:
    while task.is_dir():
        try:
            fields = (task/'syscall').read_text().split()
            key = tuple(fields[:3]) if fields and fields[0]=='98' else None
            if key and key == previous:
                maps = (proc/'maps').read_text()
                start = time.monotonic_ns()
                trace(16,tid,0,None)
                try:
                    _,status = os.waitpid(tid,0x40000000)
                    if not os.WIFSTOPPED(status): break
                    regs = (ctypes.c_uint64*34)()
                    io = Iovec(ctypes.addressof(regs),ctypes.sizeof(regs))
                    trace(0x4204,tid,1,ctypes.byref(io))
                    fp=regs[29]
                    pcs=[regs[32],regs[30]]
                    for _ in range(32):
                        if fp < regs[31] or fp-regs[31]>8388608 or fp%16: break
                        buf=os.pread(mem.fileno(),16,fp)
                        if len(buf)!=16: break
                        nxt,lr=struct.unpack('<QQ',buf)
                        if lr: pcs.append(lr)
                        if nxt<=fp: break
                        fp=nxt
                finally:
                    trace(17,tid,0,None)
                end=time.monotonic_ns()
                print('STACK',start,end,key,*(hex(x) for x in pcs),flush=True)
                pathlib.Path('sampler-maps.txt').write_text(maps)
                previous=None
                continue
            previous=key
            time.sleep(.01)
        except OSError as err:
            print('READ_ERROR',err,flush=True)
            break

```
## 运行结果

Release 程序 4a9f3ead；runner 3844271，两源 3844274、3844275，CLI 3844276，监控 3844278，采样器 3844279，合屏线程 3845496，本机源 15960、33736，VLC 15364。CLI 自行退出 1，VLC 录制 0 B，第 13 秒累计 CPU 42.7%（单核口径），RSS 84980 KiB。无可验收音画与漂移。原始错误 TS accepted-work admission check exceeds original deadline，stage=unpublished_AU_conservative_possible_report_allowance，剩余 3384 TS B、3 报，含 RTCP 需 0.576 ms，超限 57.506968 ms。

cursor 18 的构帧区间 876534333938762–876534580701373 ns，246.762611 ms；4 次释放合计 242.762340 ms，最长 129.979659 ms（源 0）。区间内的 16 个用户栈均经 buildVideo → releaseCandidate → MediaVideoDecodeBuffer 共享对象的 _M_dispose → libavutil.so.60.26.102 的返回地址 0x31218 → __GI___pthread_mutex_lock → __lll_lock_wait。ARM64 帧指针展开可能省略中间栈帧。CLI 使用 addr2line -fCe 核对返回地址减 4，符号可辨认；部分 DWARF 行号缺失。

目标 libavutil 的动态符号只给出附近的 av_buffer_default_free。objdump -d --start-address=0x311ec --stop-address=0x3124c 显示该导出函数在 0x311f4 跳至 av_free。另一个函数于 0x31200 开始，从 entry 读取 pool，在 0x31214 调用 pthread_mutex_lock，随后将 entry 链入 pool 的空闲链表并解锁。这与目标源码 libavutil/buffer.c 的 pool_release_buffer 一致。至此定位到归还 FFmpeg AVBufferPool 条目时的池互斥锁。源码的 av_buffer_pool_get 在空池时持同一锁执行 pool_alloc_buffer，但本轮没有采集锁持有者栈，尚不能认定慢分配为原因。未修改 FFmpeg，诊断取栈造成的附加开销不能计入性能验收。
远端两源退出 0，runner 已结束。本机与目标机的本轮脚本、临时文件和进程已逐项核实清理。
