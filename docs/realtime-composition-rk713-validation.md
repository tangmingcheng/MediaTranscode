# RK713 四源 4K 自动发送窗口复验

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
cd /home/tang/MediaTranscode-composition-09093919/acceptance/rk713
cat /proc/net/snmp >udp-before.txt
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200' >source0.out 2>source0.log &
s0=$!
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200' >source1.out 2>source1.log &
s1=$!
/home/tang/MediaTranscode-composition-09093919/out/build/rk-release/media_transcode_realtime_video_cli --media-id composition-rk713 --inputs '--input-type rtp --input-latency-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61030 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 150 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61040 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 200 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp '"'"'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210'"'"'' --inputs '--input-type rtp --input-latency-ms 250 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61050 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --preparation-storage-limit-bytes 2147483648 --grid fixed --audio-source 2 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42024 --sdp /home/tang/MediaTranscode-composition-09093919/acceptance/rk713/output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 >cli.log 2>cli-error.log &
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
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -vf "drawtext=fontfile=''C\:/Windows/Fonts/consola.ttf'':text=''frame=%{frame_num} pts=%{pts}'':fontsize=48:fontcolor=white:box=1:boxcolor=black:x=16:y=16" -c:v h264_nvenc -rc cbr -b:v 8200k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk713-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk713-source2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk713-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk713-source3.log' -PassThru; Write-Output "SOURCE3_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE3_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk713-vlc.log --extraintf=rc --rc-host=127.0.0.1:42120 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk713-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk713-received.ts}}" --sout-keep --video-filter=scene --scene-format=png --scene-ratio=300 --scene-prefix=composition-rk713-frame- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:42024' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
```




## 持锁线程诊断

目标 glibc 的 pthread 互斥量以 lock、count、owner 排列，先核验偏移，再取栈；只采本轮 CLI 的线程。此试验会扰动运行时序。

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
def snapshot(tid, mem):
    trace(16,tid,0,None)
    try:
        _,status = os.waitpid(tid,0x40000000)
        if not os.WIFSTOPPED(status): raise RuntimeError("thread exited")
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
    return pcs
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
                mutex=int(fields[1],16)
                def owner():
                    return struct.unpack('<i',os.pread(mem.fileno(),4,mutex+8))[0]
                pcs=snapshot(tid,mem)
                owner_tid=owner()
                owner_task=proc/'task'/str(owner_tid)
                if owner_tid > 0 and owner_tid != tid and owner_task.is_dir():
                    owner_name=(owner_task/'comm').read_text().strip()
                    owner_pcs=snapshot(owner_tid,mem)
                    same=(owner()==owner_tid and (task/'syscall').read_text().split()[:3]==list(key))
                    print('OWNER',start,time.monotonic_ns(),hex(mutex),owner_tid,owner_name,same,*(hex(v) for v in owner_pcs),flush=True)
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
## 第一次运行

runner 3874914，两远端源 3874923、3874924，CLI 3874925，监控 3874927，采样器 3874928，合屏 TID 3875877，本机源 6780、30556，VLC 10280。CLI 自行退出 1，VLC 0 B，第 12 秒 CPU 22.0%（单核口径），RSS 74512 KiB。原始错误 TS accepted-work admission check exceeds original deadline，stage=unmaterialized_PES。视频序号 2 的最小服务 47.827840 ms 超过 39.756653 ms 窗口。仅构建三帧，最慢构帧 5.581135 ms，未发生目标锁竞争；无持锁者结论、画面或音频验收。
第一次选窗只看到了视频序号 1 与音频序号 1。两远端源退出 255，已清理两端本轮进程、脚本与临时文件。

## 同规格复验

复用上述脚本及三条本机命令。runner 3883301，两源 3883304、3883305，CLI 3883306，监控 3883308，采样器 3883309，合屏 TID 3883885，本机源 28740、31652，VLC 29848。CLI 自行退出 1，VLC 文件 0 B；第 7 秒累计 CPU 47.4%（单核口径），RSS 64344 KiB，无可验收音画及漂移。原始错误 TS accepted-work admission check exceeds original deadline，stage=unpublished_AU_conservative_possible_report_allowance；剩余 6016 TS B、5 报，最少媒体与 RTCP 服务 1.009920 ms，缺口 9.005033 ms。

cursor 21 构建时间 876985109723449–876985238246191 ns，耗时 128.522742 ms，4 次释放合计 123.715704 ms，最长 53.332438 ms，源 1。按目标 pthread 头文件编译静态断言确认 lock 偏移 0、owner 偏移 8。四次读取的 owner TID 分别为 3883850、3883851、3883852、3883853，线程名依次 mt-n26、mt-n45、mt-n69、mt-n93。前两个样本完全在该构帧区间内；四次取栈后稳定性复核均为 False，故未证明快照期间持续持有同一把锁。

前两条候选持锁线程的程序计数器链相同。映射和 addr2line 解析到 VideoFilterNode::submitPendingFrame → MPP mpp_buffer_get_with_tag → mpp_buffer_create → mpp_allocator_alloc → os_allocator_dma_heap_alloc → ioctl。ARM64 帧指针可能跳过中间调用。目标 rkrga_common.c:602 向输出硬件帧池取缓冲，:792 初始化该池；结合上轮确认的 pool_release_buffer 锁等待，优先检查实际滤镜输出池的预分配与已准入持有量。尚未取得同时稳定的持锁链，不能据此修改 FFmpeg 或认定具体 ioctl 的等待原因。
复验两远端源退出 255，runner 已结束。本机及目标机临时文件、脚本与进程已逐项核实清理。

## 滤镜输出池容量核对

目标机当前 rkrga_common.c 在第 792 行初始化输出帧上下文，第 602 行按需获取输出帧。该文件未设置 initial_pool_size，也未读取 extra_hw_frames。hwcontext_rkmpp.c 第 215、299、314 行分别处理固定数量限制、固定池记录和底层 AVBufferPool 建立。仅设置通用滤镜 extra_hw_frames 不能为此实现建立固定输出池。

最终图在 MediaRealtimeCompositionResourcePlanner.cpp 中已按每个滤镜生产者复核可达持有量，并求得 filterReferences。此数约束已发布对象的逻辑驻留；MediaVideoFrameOwnershipStoragePlan 记录引用和所有权附件。两者都不能直接作为 DMA 内存额度。准备阶段 MediaRealtimeCompositionSourcePreparer 已从实际滤镜取得并验证 tile，可复用现有 canvas 对 DRM 对象大小的读回逻辑取得该样本的物理分配字节。准备图和运行图分别创建，须在生产 sink 再次核对，且一次采样不能证明整个池的上界。

实施前还需查明滤镜内部未发布输出是否与账本中的对象重叠，以及源重入期间两个池是否共存。数量与字节均有依据后才可预留，否则全量预热可能引入新的内存峰值。本次为源码与目标机核查，RK713 原验收结果仍为失败。

### RGA 输出帧和旧池的生命周期

目标机 rkrga_common.c 的非 overlay 缩放路径每次调用一次 query_frame 获取 DST。成功路径将同一 DST 放入 FIFO；async_depth=0 时本次调用内取出、imsync、向下游传帧，最后清空 aframe.dst->frame。同步前后指向同一表面，不能把 FIFO 项、滤镜输出和下游帧分别算作三次 DMA 分配。此结论只覆盖该非 overlay 成功路径，内部在途表面与最终图 receive reservation 是否覆盖同一操作仍须绑定核对。

目标机 libavutil/buffer.c 的 av_buffer_pool_get 在持有 pool->mutex 期间执行空池分支 pool_alloc_buffer，与归还操作竞争同一池锁。此源码证实分配可以阻塞同池归还；此前采样未能确定每次竞争的持锁者身份。VideoFilterNode 在 drain 后 resetFilterGraph，重建时另取 sink。销毁图只会解除图自身的引用；旧代下游帧可能延长旧池寿命。物理预算必须跟随池的实际所有权释放，并核对旧代最后一个引用与新池创建的先后。不能仅因图已 reset 就把旧池预算重新发给新池。[FFmpeg 缓冲池生命周期](https://ffmpeg.org/doxygen/trunk/group__lavu__bufferpool.html)
