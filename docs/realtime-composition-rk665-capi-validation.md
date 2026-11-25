# RK665 四源 RTP 至 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps 的实时调度对照

复用 [RK663 命令](realtime-composition-rk663-capi-validation.md)，编号 rk665，正式 Windows 源日志编号 rk665-live。示例 SHA-256 复核为 52d90aeafd6a108e44e257dff8595b408acafce823cb24cfefc0adddb3eefcfd。首次脚本 bash -n 检出引号错误，未启动 SDK，按 PID 清理已启动的 Windows 源 38208/37280；修正后 bash -n 通过，重新运行完整 120 秒输入命令。VLC 27280。目标 setsid nohup bash run.sh，示例 ./example 192.168.130.229 192.168.96.122 --maximum-wire-residence-ms=100 42024。启动器 1341269、源 1341277/1341278、示例 1341279、监控 1341285、观察进程 1341280、Windows 源 38752/29548。未施加 RK664 的利用率提示。

经用户授权，仅在 run.sh 的 cli=$! 后追加以下临时操作。13:28:12.800 读回发送线程 1341717 为 SCHED_RR/1、CPU 组 /，示例主线程仍在 /user.slice。依据 [Linux 实时组调度](https://docs.kernel.org/scheduler/sched-rt-group.html)。

```bash
(while kill -0 "$cli" 2>/dev/null; do
 tid=$(ps -T -p "$cli" -o tid=,comm= | awk '$2=="mt-n102"{print $1;exit}')
 if [ -n "$tid" ] && [ "$(readlink -f /proc/$cli/exe)" = "$PWD/example" ] && [ "$(cat /proc/$cli/task/$tid/comm 2>/dev/null)" = mt-n102 ]; then
 date -Ins; echo "sender=$tid"; grep 'cpu,cpuacct:' /proc/$cli/task/$tid/cgroup
 grep -q 'cpu,cpuacct:/user.slice$' /proc/$cli/task/$tid/cgroup || exit 1
 echo "$tid" > /sys/fs/cgroup/cpu/tasks || exit 1
 if ! chrt -r -p 1 "$tid"; then
 if test -d "/proc/$cli/task/$tid"; then echo "$tid" > /sys/fs/cgroup/cpu/user.slice/tasks; fi
 exit 1
 fi
 chrt -p "$tid"; grep 'cpu,cpuacct:' /proc/$cli/task/$tid/cgroup; grep 'cpu,cpuacct:' /proc/$cli/cgroup; break
 fi
 sleep 0.05
done) >rr.log 2>&1 &
echo RR_WATCHER=$! >rr.pid
```

首错 13:28:13.995，节点 102、序号 4。进入提交时距最晚可提交时刻有 19.156 µs，提交区间 59.501 µs，完成晚 40.345 µs。该报物化距 release 已 66.294276 ms，距自身 deadline 仅 0.372392 ms。音频 AU 1 就绪比 emit 晚 66.110231 ms。首音频/视频头的 dispatch 同为 5655847101 ns，调度器分别于 5573128257、5621332863 ns 观测到，差 48.204606 ms。发送线程最低实时优先级不能保证这次启动窗口，且这次未复现上一轮稳态失败，无法比较稳态收益。

示例自行退出 1，末次 worker_errors=5、rss_bytes=65908736、cpu_machine_percent=31.285，filtered_phase_ns=13606。目标源清理退出 255，VLC 录制 0 字节，无快照、音频或重入证据。已核查 /proc/1341717 消失；根组和 user.slice 的实时预算仍为 950000/0 µs。此次设置没有加入产品。
