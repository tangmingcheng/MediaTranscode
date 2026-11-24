# rk625 四源重入发送时间戳实测

沿用 [rk617 的完整规格和 FFmpeg、CLI、VLC 命令](realtime-composition-rk617-validation.md)，本轮编号 rk625，出口 42024，VLC RC 42120。目标执行 python3 clock-run.py，内部运行 bash run.sh；仅 CLI 增加 LD_PRELOAD="$PWD/probe.so"，第二次启动源执行 bash reentry.sh。观测器用 gcc -std=gnu11 -Wall -Wextra -Werror -O2 -shared -fPIC probe.c -o probe.so 编译。独立 socket 的前置检查配对 256/256，调用方只收到 256 条软件通知。网卡配置每轮读回 0/0/0。

runner 3062937，目标源 3062940/3062941，CLI 3062942，监控 3062944；Windows 源 34344/18880，VLC 36032。首轮 VLC 第 901 帧四格亮度标准差 23.13/23.12/27.20/20.00，第 3901 帧全黑。重入 runner 3083403，目标源 3083405/3083406，Windows 源 14100/16896。CLI 自然退出 1，目标首轮源退出 0，目标重入源清理退出 255；Windows 重入源按 PID 清理，VLC 经 RC quit。接收录制 156.30 秒，FFmpeg -map 0:a:0 -af silencedetect=n=-60dB:d=1 -f null NUL 检出 119.521111–156.302676 秒静音。CLI 平均占整机 CPU 17.510753%，峰值工作集 58408960 字节，workerErrors=2。未证实重入恢复。

默认生产图的两个出口 socket 通过 pidfd_getfd 读回 SO_TIMESTAMPING 均为 0。独立 Python 读者临时在这两个 socket 启用双通知。初次 select 只监听异常集合，队列积压，未取得可分析记录；切换到每 1 ms 非阻塞排空后取得有效样本。以下仅分析后一个窗口。CLI 首错发送序号 122996，最早可发比最晚可发晚 65919 ns。

媒体端口 50467 得到连续 ID 44171–45251 的 1081 对时间戳，另一端口 34729 得 1 对。媒体相邻 1080 个间隔中，分别在软件时钟和 PHC 内做差，再比较这两个间隔，绝对差的中位值为 737 ns。最长软件间隔为 23.639729 ms，最长硬件间隔为 23.636660 ms。不能跨时钟直接相减，亦未建立 socket ID 到 CLI 全局序号的映射。这批样本不能定位失败报文或排除尾部延迟。本轮开启额外通知和采集进程，有观测开销，不作为发布验收。

临时观测器及数据读取逻辑如下。active.py 复用已开启的标志，将 live.py 的 select 替换为 time.sleep(.001);rr=ss，并写入 active.csv。观察开始前在独立 socket 完成验证；进程退出后 runner 恢复 eth0 配置。

```c
#define _GNU_SOURCE
#include <sys/socket.h>
#include <sys/syscall.h>
#include <netinet/in.h>
#include <linux/errqueue.h>
#include <linux/net_tstamp.h>
#include <unistd.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdatomic.h>
#include <string.h>
#include <time.h>
static struct event {int fd; unsigned id; long long sw,hw;} events[32768];
static _Atomic unsigned count;
static long long ns(struct timespec t){return (long long)t.tv_sec*1000000000+t.tv_nsec;}
int setsockopt(int fd,int level,int name,const void *opt,socklen_t len){
 if(level==SOL_SOCKET && name==SO_TIMESTAMPING && len==sizeof(int)){
 int flags;memcpy(&flags,opt,sizeof flags);
 if(flags&SOF_TIMESTAMPING_TX_SOFTWARE){
 flags|=SOF_TIMESTAMPING_TX_HARDWARE|SOF_TIMESTAMPING_RAW_HARDWARE|SOF_TIMESTAMPING_OPT_TX_SWHW;
 return syscall(SYS_setsockopt,fd,level,name,&flags,sizeof flags);}}
 return syscall(SYS_setsockopt,fd,level,name,opt,len);}
ssize_t recvmsg(int fd,struct msghdr *msg,int flags){
 if(!(flags&MSG_ERRQUEUE))return syscall(SYS_recvmsg,fd,msg,flags);
 size_t cap=msg->msg_controllen; socklen_t addr=msg->msg_namelen;
 for(;;){ssize_t n=syscall(SYS_recvmsg,fd,msg,flags);if(n<0)return n;
 struct scm_timestamping *t=NULL;struct sock_extended_err *e=NULL;
 for(struct cmsghdr *p=CMSG_FIRSTHDR(msg);p;p=CMSG_NXTHDR(msg,p)){
 if(p->cmsg_level==SOL_SOCKET && p->cmsg_type==SCM_TIMESTAMPING && p->cmsg_len>=CMSG_LEN(sizeof *t))t=(void*)CMSG_DATA(p);
 if(p->cmsg_level==IPPROTO_IP && p->cmsg_type==IP_RECVERR && p->cmsg_len>=CMSG_LEN(sizeof *e))e=(void*)CMSG_DATA(p);}
 if(!t||!e||e->ee_origin!=SO_EE_ORIGIN_TIMESTAMPING||e->ee_errno!=ENOMSG||e->ee_info!=SCM_TSTAMP_SND||(msg->msg_flags&MSG_CTRUNC))return n;
 long long sw=ns(t->ts[0]),hw=ns(t->ts[2]);unsigned idx=atomic_fetch_add(&count,1);
 events[idx%32768]=(struct event){fd,e->ee_data,sw,hw};
 if(sw||!hw)return n;
 msg->msg_controllen=cap;msg->msg_namelen=addr;msg->msg_flags=0;}}
__attribute__((destructor)) static void dump(void){unsigned n=atomic_load(&count);
 if(!n)return;
 FILE *f=fopen("tx-clock.csv","w");if(!f)return;
 fprintf(f,"fd,id,sw,hw\n");for(unsigned i=n>32768?n-32768:0;i<n;i++){struct event e=events[i%32768];fprintf(f,"%d,%u,%lld,%lld\n",e.fd,e.id,e.sw,e.hw);}fclose(f);}
```

```python
import os,ctypes as c,socket,time,struct,select,collections
pid=3062942;l=c.CDLL(None,use_errno=True);f=l.syscall(434,pid,0); assert f>=0
ss=[]
try:
 for i in [435,439]:
  v=l.syscall(438,f,i,0);assert v>=0
  s=socket.socket(fileno=v);assert s.getsockopt(1,37)==0
  s.setsockopt(1,37,1|2|16|64|128|2048|16384);ss.append(s)
 with open('live.csv','w',buffering=262144) as out:
  out.write('port,id,sw,hw\n')
  while os.path.exists('/proc/%d'%pid):
   _,_,rr=select.select([],[],ss,.25)
   for s in rr:
    while True:
     try: _,anc,fl,_=s.recvmsg(1,512,socket.MSG_DONTWAIT|socket.MSG_ERRQUEUE)
     except BlockingIOError:break
     t=e=None
     for a,b,d in anc:
      if (a,b)==(1,37):t=struct.unpack('6q',d[:48])
      if (a,b)==(0,11):e=struct.unpack('=IBBBBII',d[:16])
     if e and t and e[0]==42 and e[1]==4 and e[5]==0 and not fl&socket.MSG_CTRUNC:
      out.write('%d,%d,%d,%d\n'%(s.getsockname()[1],e[6],t[0]*10**9+t[1],t[4]*10**9+t[5]))
finally:
 for s in ss:s.setsockopt(1,37,0);s.close()
```
