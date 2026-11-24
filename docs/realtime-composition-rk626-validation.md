# rk626 四源 H.264/HEVC RTP 至 H.264 720p30 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 的发送序号关联

在目标机复用现有 Release 对象及原链接命令，用 GNU ld --wrap 拦截 trySubmitNew 和 sendmmsg，临时诊断 CLI 独立输出到本轮目录。调用前读取作业全局序号，只为内核实际接受的报文递增对应 socket 编号。代码限于本轮观测；不进入发布物。两个输出 socket 的 CLI fd 280/283 对应读者 fd 4/5。双通知从首次发送前开始开启。

目标执行 python3 clock-run.py、bash reentry.sh，Windows FFmpeg、VLC 及监控按 [rk625](realtime-composition-rk625-validation.md) 的同规格命令运行，编号替换为 rk626。runner 3111106，目标源 3111131/3111132，CLI 3111133，监控 3111137，读者 3111134；Windows 源 8032/22796，VLC 32536。首轮四个源自然退出 0，第 901 帧四象限灰度标准差 17.09/17.09/22.44/17.08，第 3601 帧全黑。重入 runner 3122013，目标源 3122015/3122016，Windows 源 36092/4444。CLI 自然退出 1，目标重入源清理退出 255，Windows 重入源按 PID 清理，VLC 经 RC quit。接收录制 133.77 秒，同 rk625 的 FFmpeg silencedetect 命令测得 117.344830–133.767846 秒静音，未证实重入音画恢复。CLI 平均占整机 CPU 19.956411%，峰值工作集 67813376 字节，workerErrors=2。网卡配置读回 0/0/0。

首错为发送前检查 original deadline，generation 1、endpoint 1、序号 120409。not_before 140445891101 ns、deadline 140445911383 ns，允许窗口 20.282 µs；observed 140446064690 ns，比最早提交晚 173.589 µs，比最晚提交晚 153.307 µs。该报文尚未交给内核。最后成功提交序号为 120408，之前含该报文共 256 个连续全局序号，每个均关联到软件和硬件时间戳。最后 44 个报文的 43 个间隔之和在软件侧为 14.250207 ms，在网卡侧为 14.250000 ms；最后 256 个报文的 255 个间隔之和分别为 92.244570 ms 和 92.242000 ms。此处各时钟内独立做差，不作跨时钟绝对延迟推断。本轮失败直接发生在用户态最晚提交检查；网卡与软件发送间隔的累计差不足以解释此例。需要继续区分提交前的线程调度等待与运行时代码耗时。本轮有额外观测开销。

## 临时观测命令


run.sh

```
#!/usr/bin/env bash
source /opt/mt-tools/mtenv.sh
mtenv on
source /etc/profile.d/ffenv.sh
ffenv on
export PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin:$PATH
export LD_LIBRARY_PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavcodec:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/lib:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-mpp-cancel-eos-20261118/lib:/opt/mt-tools/gcc-12.4-native/lib64
set -u
cd /home/tang/MediaTranscode-composition-09093919/acceptance/rk626
cat /proc/net/snmp >udp-before.txt
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200' >source0.out 2>source0.log &
s0=$!
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200' >source1.out 2>source1.log &
s1=$!
./probe-cli --media-id composition-rk626 --inputs '--input-type rtp --input-latency-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61030 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 150 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61040 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 200 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp '"'"'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210'"'"'' --inputs '--input-type rtp --input-latency-ms 250 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61050 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --preparation-storage-limit-bytes 2147483648 --grid fixed --audio-source 2 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42024 --sdp /home/tang/MediaTranscode-composition-09093919/acceptance/rk626/output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 1280 --height 720 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 >cli.log 2>cli-error.log &
cli=$!
python3 live.py "$cli" > live.log 2>&1 & echo $! > reader.pid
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

live.py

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
   if not os.readlink('/proc/%d/fd/%s'%(pid,x)).startswith('socket:'):continue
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

clock-run.py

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

reentry.sh

```
#!/usr/bin/env bash
source /opt/mt-tools/mtenv.sh
mtenv on
source /etc/profile.d/ffenv.sh
ffenv on
export PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin:$PATH
export LD_LIBRARY_PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavcodec:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/lib:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-mpp-cancel-eos-20261118/lib:/opt/mt-tools/gcc-12.4-native/lib64
set -u
cd /home/tang/MediaTranscode-composition-09093919/acceptance/rk626
cat /proc/net/snmp >udp-before.txt
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200' >reentry-source0.out 2>reentry-source0.log &
s0=$!
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200' >reentry-source1.out 2>reentry-source1.log &
s1=$!
echo "$s0 $s1" > reentry-pids.txt; wait "$s0"; echo $? >reentry0.exit; wait "$s1"; echo $? >reentry1.exit
```

wrap.cpp

```
#include "internal/graph/runtime/network/MediaDatagramTransmitSession.h"
#include <sys/socket.h>
#include <linux/net_tstamp.h>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <array>
#include <atomic>
using namespace media::ffmpeg::graph;
using Entries=std::span<const MediaDatagramTransmitJobEntry>;
using R=MediaDatagramTransmitSubmitResult;
static thread_local Entries current;
extern "C" R realjob(MediaDatagramTransmitSession*,uint64_t,Entries,MediaRunningTime) noexcept asm("__real__ZN5media6ffmpeg5graph28MediaDatagramTransmitSession12trySubmitNewEmSt4spanIKNS1_29MediaDatagramTransmitJobEntryELm18446744073709551615EENS1_16MediaRunningTimeE");
extern "C" R wrapjob(MediaDatagramTransmitSession*,uint64_t,Entries,MediaRunningTime) noexcept asm("__wrap__ZN5media6ffmpeg5graph28MediaDatagramTransmitSession12trySubmitNewEmSt4spanIKNS1_29MediaDatagramTransmitJobEntryELm18446744073709551615EENS1_16MediaRunningTimeE");
extern "C" R wrapjob(MediaDatagramTransmitSession* s,uint64_t ep,Entries e,MediaRunningTime now) noexcept{current=e;auto r=realjob(s,ep,e,now);current={};return r;}
extern "C" int __real_sendmmsg(int,mmsghdr*,unsigned,int);
struct Row {int fd;unsigned id;uint64_t seq;};
static std::array<Row,32768> rows;static std::atomic<unsigned> count;
static thread_local unsigned next[4096];static thread_local bool enabled[4096];
extern "C" int __wrap_sendmmsg(int fd,mmsghdr* m,unsigned n,int flags){
 if(fd<0||fd>=4096)return __real_sendmmsg(fd,m,n,flags);
 if(!enabled[fd]){int f=SOF_TIMESTAMPING_TX_SOFTWARE|SOF_TIMESTAMPING_SOFTWARE|SOF_TIMESTAMPING_OPT_ID|SOF_TIMESTAMPING_OPT_TSONLY|SOF_TIMESTAMPING_OPT_TX_SWHW|SOF_TIMESTAMPING_RAW_HARDWARE|SOF_TIMESTAMPING_TX_HARDWARE;
 if(setsockopt(fd,SOL_SOCKET,SO_TIMESTAMPING,&f,sizeof f))std::abort();enabled[fd]=true;}
 int r=__real_sendmmsg(fd,m,n,flags);int err=errno;
 for(int i=0;i<r;i++){unsigned pos=count.fetch_add(1);rows[pos%rows.size()]={fd,next[fd]++,current.size()==n?current[i].evidenceId:0};}
 errno=err;return r;}
__attribute__((destructor)) static void finish(){FILE*f=fopen("mapping.csv","w");if(!f)return;unsigned n=count.load();for(unsigned i=n>rows.size()?n-rows.size():0;i<n;i++){auto r=rows[i%rows.size()];fprintf(f,"%d,%u,%llu\n",r.fd,r.id,(unsigned long long)r.seq);}fclose(f);}
```

analyze.py

```
import csv,re,statistics
fds={b:a for a,b in (map(int,x.split()[2:]) for x in open('live.log') if x.startswith('fd mapping'))}
m={(int(f),int(i)):int(g) for f,i,g in csv.reader(open('mapping.csv'))}
err=open('cli-error.log').read()
seq=re.findall(r'previous_submitted_sequence=(\d+)',err)
last=int(seq[0]) if seq else max(m.values())
v={}
for r in csv.DictReader(open('live.csv')):
 g=m.get((fds[int(r['port'])],int(r['id'])))
 if g is not None and 0<=last-g<256:
  b=v.setdefault(g,{})
  for k in ('sw','hw'):
   if int(r[k]):b[k]=int(r[k])
print('matched final submission',last,v.get(last),'last successful mapped',max(m.values()),'paired in last 256',sum(len(b)==2 for b in v.values()))
for cnt in [8,44,256]:
 b=[(v[g]['sw']-v[g-1]['sw'],v[g]['hw']-v[g-1]['hw']) for g in range(last-cnt+2,last+1) if len(v.get(g,{}))==len(v.get(g-1,{}))==2]
 if b:print(cnt,'adjacent pairs',len(b),'SW/HW total ns',sum(x for x,y in b),sum(y for x,y in b),'median abs residual ns',statistics.median(abs(x-y) for x,y in b))
```
