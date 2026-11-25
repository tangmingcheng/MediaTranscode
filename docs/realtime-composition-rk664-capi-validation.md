# RK664 四源 RTP 至 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps 的发送线程调度对照

按 [RK663 全部 FFmpeg、C 示例和 VLC 命令](realtime-composition-rk663-capi-validation.md) 替换轮号。重新链接后示例 SHA-256 与 RK663 完全相同。目标 setsid nohup bash run.sh，示例 ./example 192.168.130.229 192.168.96.122 --maximum-wire-residence-ms=100 42024。启动器 1309916、目标源 1309919/1309920、示例 1309921、监控 1309927、调度属性观察进程 1309922、Windows 源 32440/32956、VLC 36416。唯一额外干预为对本轮发送线程设置利用率提示。参照 [Linux 内核 uclamp 文档](https://docs.kernel.org/scheduler/sched-util-clamp.html)。目标 governor 为 interactive，不能从请求值反推出实际频率或有界唤醒。

gcc -O2 clamp.c -o clamp；在 run.sh 的 cli=$! 后插入下列观察命令。临时 C 程序如下。

```bash
(while kill -0 "$cli" 2>/dev/null; do
 tid=$(ps -T -p "$cli" -o tid=,comm= | awk '$2=="mt-n102"{print $1;exit}')
 if [ -n "$tid" ] && [ "$(cat /proc/$cli/task/$tid/comm 2>/dev/null)" = mt-n102 ]; then
 date -Ins; ./clamp "$tid"; grep uclamp /proc/$cli/task/$tid/sched; break
 fi
 sleep 0.05
done) >clamp.log 2>&1 &
echo CLAMP_WATCHER=$! >clamp.pid
```

```c
#define _GNU_SOURCE
#include <linux/sched.h>
#include <linux/sched/types.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
int main(int argc,char **argv){
 if(argc!=2)return 2;
 int tid=atoi(argv[1]);
 if(tid<=0)return 2;
 struct sched_attr a={0};
 if(syscall(SYS_sched_getattr,tid,&a,sizeof a,0)){perror("get");return 1;}
 printf("tid=%d policy=%u nice=%d min=%u max=%u\n",tid,a.sched_policy,a.sched_nice,a.sched_util_min,a.sched_util_max);
 a.sched_flags|=SCHED_FLAG_UTIL_CLAMP_MIN;
 a.sched_util_min=1024;
 if(syscall(SYS_sched_setattr,tid,&a,0)){perror("set");return 1;}
 if(syscall(SYS_sched_getattr,tid,&a,sizeof a,0)){perror("readback");return 1;}
 printf("after policy=%u nice=%d min=%u max=%u\n",a.sched_policy,a.sched_nice,a.sched_util_min,a.sched_util_max);
 return a.sched_util_min!=1024;
}
```

13:20:53 设置并读回 mt-n102 的 TID 1310253；policy=0、nice=0、min=0→1024、max=1024，/proc/1309921/task/1310253/sched 的 effective uclamp.min=1024。进程退出后该线程属性随之释放。四源均自行退出 0。SDK 在 111286 ms 自行退出 1，worker_errors=2，rss_bytes=56426496，cpu_machine_percent=21.489，末次 filtered_phase_ns=11338。视频 AU 3241 编码包 403658 B，复用输入比 emit 晚 3.586457 ms，距原截止尚有 96.413543 ms。发送序号 105033 需要 216960 ns 服务；最早提交 111146045168 ns 晚于最晚提交 111145873252 ns，差 0.171916 ms。故障批已计 46 报，服务 9.980160 ms、起发迟到累计 1.371650 ms、提交区间累计 1.661356 ms。

VLC 原生 3840×2160 快照第 301/601 帧四格亮度标准差分别为 19.22/19.24/24.53/19.14、19.74/19.74/24.90/19.69。沿用 RK663 离线 ffprobe 及 volumedetect 命令，收到 107.740811 秒 4K H.264、44100 Hz 双声道 AAC，均值 −17.4 dB、最大 −0.1 dB。VLC 经 RC quit。未执行重入；单次运行长短不能证明调度提示产生性能增益。实测表明仅凭该提示无法保证本规格截止时间，未加入生产配置。
