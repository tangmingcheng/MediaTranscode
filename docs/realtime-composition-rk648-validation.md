# RK648 四源 H.264/HEVC 至 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP 聚合线程采样

复用 [RK647](realtime-composition-rk647-validation.md) 的 bash run.sh、四路 FFmpeg、realtime CLI、VLC 与监控，编号改为 rk648。增加 bash sample-worker.sh "$cli" >worker.log 2>worker-error.log 后台观测，脚本如下。runner 3724420、目标源 3724422/3724423、CLI 3724424、采样 3724425、监控 3724430、Windows 源 18024/19832、VLC 34356。

```bash
#!/usr/bin/env bash
p=$1
while test -d /proc/$p; do
 for f in /proc/$p/task/*/comm; do
  if read -r n <"$f" && [ "$n" = mt-n6 ]; then
   d=${f%/comm}
   while test -d "$d"; do
    read -r u _ </proc/uptime
    printf '%s ' "$u"
    cat "$d/wchan"; printf ' '; cat "$d/schedstat"
    cat "$d/stack" 2>/dev/null | head -8
    sleep 0.01
   done
   exit
  fi
 done
 sleep 0.05
done
```

节点 6 的 build_video cursor 14 区间 698821301909816–698821471841359 steady ns，169.931543 ms；全轮 canvas 调用最大 17.792216 ms。/proc/uptime 秒读数仅两位小数，各文件逐次读取，不能视为同一瞬时原子快照。698821.34 的等待点与内核栈均为 futex_wait_queue_me；698821.42 的等待点仍读为 futex，但随后栈已是 rga_request_wait，经 rga_request_commit 和 ioctl。两个 schedstat 样本之间，线程累计执行时间增加 0.126292 ms、可运行队列等待增加 0.058916 ms，调度次数增加 3。不能把两次读取之间的全部时间归到同一把锁，也不能把后一栈的时间戳当作 RGA 开始时刻。源码中各源 epoch 快照会获取 transition service 互斥锁，但内核 futex 栈没有用户态调用点，尚未证实该锁就是等待对象。

失败视频 AU 15 ready=8496292328、dispatch=8477320928 ns。节点 96 在 pending_media 拒绝未发布尾部，earliest_start=8496443705、latest_start=8476094048 ns，差 20.349657 ms。CLI 自然退出 1；workerErrors=1、短程平均整机 CPU 33.501805%、峰值工作集 70959104 字节、filtered_phase_ns=11338。目标源清理退出 255、Windows 源按 PID 清理、VLC 经 RC quit，录制为 0 字节，无音画或重入验收结果。
