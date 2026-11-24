# RK644 四源 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP 码控日志对照

目标 bash run.sh，沿用 [RK641](realtime-composition-rk641-validation.md) 的四路原始 FFmpeg、CLI、VLC 与监控命令，轮号替换为 rk644，仅在 CLI 命令前加 rc_debug=0x40（目标 MPP 的 RC_DBG_RC）。原始初始 QP 设置、50 Mbps 出口与 100 ms 上限均保留。runner 3656683、源 3656685/3656686/38392/36380、CLI 3656687、监控 3656689、VLC 20352。

三次 super-frame 配置读回均为 I/P 800000 bit、retries=1、split/out/drop=0。码控记录首个 qp: start 26，有 60 条 rc_model_v2_end，其中一次 real_bit=2269968，但没有一条 reenc check target_bps。与 [RK549 的目标库入口探针](realtime-composition-rk549-validation.md) 相符：非阻塞异步线程没有执行同步线程的重试检查。仅将次数改大缺少执行路径依据。当前模型在检查函数被调用时也会先检查重试次数，另有 QP 上界和调整量门槛，重试配置不能作为尺寸硬界。

VLC 原生第 301 帧为 3840×2160，四格灰度标准差 18.88/18.91/23.87/18.81。接收录制 1.62 秒，FFmpeg -map 0:a:0 -af silencedetect=n=-60dB:d=1 -f null NUL 未报告一秒以上静音。画面证明首段出画，时长不足以验证持续音频或恢复。

首错节点 96，视频 AU 60 ready=10907845764 ns，已晚于 dispatch=10551520019 ns 达 356.325745 ms。该帧仅 34385 编码字节，进入发送前已经逾期。其编码 send_begin/end=697842519377204/697842540625186 steady ns，receive_end=697842540642687，scheduler 创建=697842540953025。此前 AU 59 scheduler 创建=697842060875527，与 AU 60 相隔 480.077498 ms。维护提交令 available=10884853401 ns；即使去掉该维护等待也无法追回已经错过的 dispatch。该轮启用了逐帧日志，不能将空档归因于特定上游节点或推广为未加日志路径的稳定耗时。

CLI 自然退出 1，workerErrors=1，整机平均 CPU 32.455454%，峰值工作集 71245824 字节，末次 filtered_phase_ns=13605。核对 PID 后清理四源，目标源退出 255，VLC 经 RC quit。未执行重入；没有修改产品或依赖。
