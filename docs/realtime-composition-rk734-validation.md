# RK734 四源发送与硬件时钟对照

目标机通过 setsid nohup python3 clock-run.py 启动。临时 CLI 使用目标机原 Release 对象与 RK626 的两个 --wrap 符号重新链接，初次路径和随后缺少运行库环境的链接失败；在与 run.sh 一致的环境下使用正确的项目相对路径后链接成功。

目标机源 289198/289199，CLI 289200，采集 289201，监控 289203/289204；Windows 源 14592/25564、VLC 12612。CLI 退出 1，首错 MPEG-TS access unit has no transport service window，视频 dispatch_ns=5959088898，service_start_ns=6214222416，窗口已过 255.134 ms。video_cursor=17 构建 476.932 ms，四次候选帧归还合计 473.118 ms，其中源 1 一次归还 152.407 ms。平均 CPU 单核口径 287.57%，峰值工作集 69033984 B，droppedBuffers=0。VLC 录制 0 B，无有效快照、持续漂移或重入验收结果。源 0/1 清理退出 255。

记录了 543 条系统调用映射。采集器发现一个 socket 后仍等待第二个，CLI 先结束，读取 /proc/PID/fd 报 FileNotFoundError，未获得网卡样本。此失败发生在访问单元规划阶段，没有可归属给该失败单元的发送包。本轮同时再次测得慢归还；尚未证明锁等待是其原因。网卡配置在 finally 恢复 (0,0,0)，随后独立 SIOCGHWTSTAMP 读回复核一致。

## wrap.cpp

```
#include "internal/graph/runtime/network/MediaDatagramTransmitSession.h"
#include <sys/socket.h>
#include <linux/net_tstamp.h>
#include <cerrno>
#include <cstdio>
#include <time.h>
static long long mono(){ timespec t{}; clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1000000000LL+t.tv_nsec; }
static thread_local long long app, entry;
#include <cstdlib>
#include <array>
#include <atomic>
using namespace media::ffmpeg::graph;
using Entries=std::span<const MediaDatagramTransmitJobEntry>;
using R=MediaDatagramTransmitSubmitResult;
static thread_local Entries current;
extern "C" R realjob(MediaDatagramTransmitSession*,uint64_t,Entries,MediaRunningTime) noexcept asm("__real__ZN5media6ffmpeg5graph28MediaDatagramTransmitSession12trySubmitNewEmSt4spanIKNS1_29MediaDatagramTransmitJobEntryELm18446744073709551615EENS1_16MediaRunningTimeE");
extern "C" R wrapjob(MediaDatagramTransmitSession*,uint64_t,Entries,MediaRunningTime) noexcept asm("__wrap__ZN5media6ffmpeg5graph28MediaDatagramTransmitSession12trySubmitNewEmSt4spanIKNS1_29MediaDatagramTransmitJobEntryELm18446744073709551615EENS1_16MediaRunningTimeE");
extern "C" R wrapjob(MediaDatagramTransmitSession* s,uint64_t ep,Entries e,MediaRunningTime now) noexcept{app=now.nanoseconds();entry=mono();current=e;auto r=realjob(s,ep,e,now);current={};return r;}
extern "C" int __real_sendmmsg(int,mmsghdr*,unsigned,int);
struct Row {int fd;unsigned id;uint64_t seq;long long app,entry,before,after;};
static std::array<Row,32768> rows;static std::atomic<unsigned> count;
static thread_local unsigned next[4096];static thread_local bool enabled[4096];
extern "C" int __wrap_sendmmsg(int fd,mmsghdr* m,unsigned n,int flags){
 if(fd<0||fd>=4096)return __real_sendmmsg(fd,m,n,flags);
 if(!enabled[fd]){int f=SOF_TIMESTAMPING_TX_SOFTWARE|SOF_TIMESTAMPING_SOFTWARE|SOF_TIMESTAMPING_OPT_ID|SOF_TIMESTAMPING_OPT_TSONLY|SOF_TIMESTAMPING_OPT_TX_SWHW|SOF_TIMESTAMPING_RAW_HARDWARE|SOF_TIMESTAMPING_TX_HARDWARE;
 if(setsockopt(fd,SOL_SOCKET,SO_TIMESTAMPING,&f,sizeof f))std::abort();enabled[fd]=true;}
 auto before=mono(); int r=__real_sendmmsg(fd,m,n,flags);int err=errno;auto after=mono();
 for(int i=0;i<r;i++){unsigned pos=count.fetch_add(1);rows[pos%rows.size()]={fd,next[fd]++,current.size()==n?current[i].evidenceId:0,app,entry,before,after};}
 errno=err;return r;}
__attribute__((destructor)) static void finish(){FILE*f=fopen("mapping.csv","w");if(!f)return;unsigned n=count.load();for(unsigned i=n>rows.size()?n-rows.size():0;i<n;i++){auto r=rows[i%rows.size()];fprintf(f,"%d,%u,%llu,%lld,%lld,%lld,%lld\n",r.fd,r.id,(unsigned long long)r.seq,r.app,r.entry,r.before,r.after);}fclose(f);}
```

## clock-run.py

```
import socket,fcntl,ctypes as c,time,struct,collections
s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);h=(c.c_int*3)();b=c.create_string_buffer(40);b.value=b'eth0';c.c_void_p.from_buffer(b,16).value=c.addressof(h)
def cfg(cmd):fcntl.ioctl(s,cmd,b)
cfg(0x89b1);old=tuple(h);assert old==(0,0,0)
import subprocess
try:
 h[1]=1;cfg(0x89b0);subprocess.run(['bash','run.sh'],check=True)
finally:
 h[:]=old;cfg(0x89b0);cfg(0x89b1);print('restore',tuple(h),flush=True)
```

## live.py

```
import os,ctypes as c,socket,time,struct,select,collections
import sys
pid=int(sys.argv[1]);l=c.CDLL(None,use_errno=True);f=l.syscall(434,pid,0); assert f>=0
ss=[];seen=set()
try:
 for j in range(5000):
  for x in os.listdir('/proc/%d/fd'%pid):
   i=int(x)
   if i in seen:continue
   if not os.path.exists('/proc/%d/fdinfo/%s'%(pid,x)):continue
   try: target=os.readlink('/proc/%d/fd/%s'%(pid,x))
   except FileNotFoundError:continue
   if not target.startswith('socket:'):continue
   v=l.syscall(438,f,i,0)
   if v<0:continue
   s=socket.socket(fileno=v)
   if s.family==2 and s.getsockopt(1,37)!=0:ss.append(s);seen.add(i);print('fd mapping',i,s.fileno(),flush=True)
   else:s.close()
  if len(ss)>=2:break
  time.sleep(.01)
 for i in []:
  v=l.syscall(438,f,i,0);assert v>=0
  s=socket.socket(fileno=v);assert s.getsockopt(1,37)==0
  s.setsockopt(1,37,1|2|16|64|128|2048|16384);ss.append(s)
 with open('live.csv','w',buffering=262144) as out:
  out.write('port,id,sw,hw\n')
  while os.path.exists('/proc/%d'%pid):
   time.sleep(.001);rr=ss
   for s in rr:
    while True:
     try: _,anc,fl,_=s.recvmsg(1,512,socket.MSG_DONTWAIT|socket.MSG_ERRQUEUE)
     except BlockingIOError:break
     t=e=None
     for a,b,d in anc:
      if (a,b)==(1,37):t=struct.unpack('6q',d[:48])
      if (a,b)==(0,11):e=struct.unpack('=IBBBBII',d[:16])
     if e and t and e[0]==42 and e[1]==4 and e[5]==0 and not fl&socket.MSG_CTRUNC:
      out.write('%d,%d,%d,%d\n'%(s.fileno(),e[6],t[0]*10**9+t[1],t[4]*10**9+t[5]))
finally:
 for s in ss:s.setsockopt(1,37,0);s.close()
```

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
cd /home/tang/MediaTranscode-composition-09093919/acceptance/rk734
python3 -c 'import os,time; f=os.open("/dev/ptp0",os.O_RDONLY); c=((~f)<<3)|3; rows=[]; exec("for i in range(64):\n a=time.monotonic_ns(); p=time.clock_gettime_ns(c); b=time.monotonic_ns(); rows.append((b-a,a,p,b))"); print(*min(rows)); os.close(f)' >>clocks.txt
cat /proc/net/snmp >udp-before.txt
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200' >source0.out 2>source0.log &
s0=$!
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200' >source1.out 2>source1.log &
s1=$!
./observed-cli --media-id composition-rk734 --inputs '--input-type rtp --input-latency-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61030 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 150 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61040 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 200 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp '"'"'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210'"'"'' --inputs '--input-type rtp --input-latency-ms 250 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61050 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --preparation-storage-limit-bytes 2147483648 --grid fixed --audio-source 2 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42024 --sdp /home/tang/MediaTranscode-composition-09093919/acceptance/rk734/output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 >cli.log 2>cli-error.log &
cli=$!
python3 live.py "$cli" >live.log 2>&1 &
reader=$!
echo READER=$reader >reader.pid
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
python3 -c 'import os,time; f=os.open("/dev/ptp0",os.O_RDONLY); c=((~f)<<3)|3; rows=[]; exec("for i in range(64):\n a=time.monotonic_ns(); p=time.clock_gettime_ns(c); b=time.monotonic_ns(); rows.append((b-a,a,p,b))"); print(*min(rows)); os.close(f)' >>clocks.txt
wait "$reader"
wait "$mon"
wait "$tilemon"
cat /proc/net/snmp >udp-after.txt
wait "$s0"; printf 'SOURCE0_EXIT=%s\n' "$?" >>result.txt
wait "$s1"; printf 'SOURCE1_EXIT=%s\n' "$?" >>result.txt
printf 'RUN_FINISHED=1\n' >>result.txt
```

## Windows FFmpeg 和 VLC

```
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -vf "drawtext=fontfile=''C\:/Windows/Fonts/consola.ttf'':text=''frame=%{frame_num} pts=%{pts}'':fontsize=48:fontcolor=white:box=1:boxcolor=black:x=16:y=16" -c:v h264_nvenc -rc cbr -b:v 8200k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk734-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk734-source2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk734-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk734-source3.log' -PassThru; Write-Output "SOURCE3_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE3_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk734-vlc.log --extraintf=rc --rc-host=127.0.0.1:42120 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk734-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk734-received.ts}}" --sout-keep --video-filter=scene --scene-format=png --scene-ratio=300 --scene-prefix=composition-rk734-frame- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:42024' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
```
