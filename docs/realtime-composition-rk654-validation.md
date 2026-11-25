# RK654 四源 H.264/HEVC 至 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP

沿用 [RK653](realtime-composition-rk653-validation.md) 四源、realtime CLI、VLC 与监控命令，编号替换为 rk654。目标机执行 setsid nohup bash run.sh </dev/null >runner.log 2>&1，PID 855488 为 setsid 启动器；源 855491/855492、CLI 855493、监控 855500、Windows 源 13340/13292、VLC 34908。出口保持 50 Mbps、驻留 100 ms。CLI 自行退出 1，目标源在清理后退出 255；未执行重入。整机平均 CPU 22.591902%，峰值工作集 56700928 B，workerErrors=2，末次 filtered_phase_ns=11338。

1026 次构帧中 canvas 最大 27.540699 ms。关联的画布报告含黑底同步 4.013411 ms、四格准备共 0.968061 ms、一次同步批提交 2.203584 ms，各阶段结果成功。阶段耗时不代表每帧分布或性能提升。首错来自节点 102 序号 32838：not_before=36287683613、not_after=36287747911、started=36287735284、completed=36287783118 ns。起发时距最晚提交还有 12.627 µs，提交历时 47.834 µs，完成迟 35.207 µs。区别于 RK651 在预留阶段就拒绝。本轮没有单独的系统调用耗时，不能将全部 47.834 µs 归于网卡或内核。

VLC 原生 3840×2160 快照 301/601/901 图像哈希与四格亮度均发生变化。接收录制 33.74 秒；ffmpeg -hide_banner -nostdin -i composition-rk654-received.ts -map 0:a:0 -af silencedetect=n=-60dB:d=1 -f null NUL 未报告超过一秒的静音。取得真实生产画布推进及所选音轨的部分运行证据，100 ms 期限、完整时长和失源重入门禁仍未通过。
