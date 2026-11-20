# rk555 RKMPP 四源重入时的编码与封装时间

目标机增量构建 312/312、退出 0。源码 8a20c38d，realtime CLI SHA-256 为 5f9685c340e7d8c5d7f30f3ea20d4de54cc2adc40e0bc634b889aab94c59724c，新链接示例为 db5d91117d9f4d3b9497acd84d1d48027b21d8f02fbccdd0be0ab53ae9a7b4d5。执行 [rk552](realtime-composition-rk552-validation.md) 相同脚本及 VLC、FFmpeg 命令，运行标识改为 rk555-capi。目标机执行 nohup bash acceptance/rk555-capi/run.sh >acceptance/rk555-capi/runner.log 2>&1 &。运行前已启用与 rk552 一致的依赖。首轮四源 PID 3267451/3267452/36316/36168，均自然退出 0。C 示例 3267453、监控 3267456、VLC 19692。运行 138 秒时仍有输出、44671 个编码包、worker_errors=0、RSS 64100 KiB。重入 PID 3293361/3293362/40560/35924，示例自然退出 1，随后清理余下源。离线 ffmpeg -hide_banner -nostdin -i out/acceptance/composition-rk555-capi-received.ts -map 0:a:0 -af silencedetect=n=-60dB:d=1 -f null NUL 检出 119.694195–149.069342 秒静音，未证明持续恢复。

| 视频 AU | 编码包字节数 | 首次接受送帧起止（steady ns） | 取包结束（steady ns） |
|---|---:|---|---:|
| 4478 | 291230 | 360993203017537–360993208304372 | 360993208329455 |
| 4479 | 218523 | 360993235743063–360993241176901 | 360993241210735 |

4479 为 submission_order 关联。成功送帧调用耗时 5.433838 ms，从调用返回到取包结束仅 0.033834 ms。适配完成至进入封装（360993294502009–360993362772649）历时 68.270640 ms。前一帧 4478 的三个前缀从发布到协议提交累计 104.903980 ms，提交到封装恢复累计 0.393464 ms。这些区间部分重叠。4479 在入封装时剩 34.142807 ms，尚未发布任何报文，尾段预计需 36.838400 ms；实际检查处 available=154130804048、deadline=154162726944 ns，最终缺 4.915504 ms。失败帧在进入封装时已无法容纳预计服务时间。直接定位到编码出包后、封装开始前的等待和相邻大帧的串行服务；底层报文间隔仍需分解。完整复验未通过。

### 前缀计时边界与目标机跟踪能力

preparePendingPrefix 将批次放入 m_protocolBatches 后记录起点；终点由 MediaTsProtocolCommitPrefix::commitNextPrefix 在整个事务成功提交后记录。三批的 104.903980 ms 包含从封装队列到事务确认的全过程。4478 的 291230 字节净载荷按 50 Mbps 换算为 46.596800 ms；两者相差 58.307180 ms，差值还包含协议开销、计划释放、其他流竞争与线程执行，不能全部计为额外调度开销。

在实际目标内核 5.10.110-g1cf46ce40714-dirty 上只读检查了 /sys/kernel/tracing/available_events 和 trace_clock。存在 sched_wakeup、sched_switch、raw_syscalls:sys_enter/sys_exit、net_dev_queue/net_dev_xmit 和 mono 时钟；专用 syscalls:sys_enter_sendmmsg 事件未检出。本机 aarch64 头文件定义 __NR_sendmmsg=269。下一次同规格重入可通过独立 tracefs 实例限定本轮发送线程和重入区间，关联唤醒到运行、sendmmsg 入口到出口及返回值；保留实例丢事件计数。内核能力检查只确认可观测性，本轮没有测得上述分项耗时。
