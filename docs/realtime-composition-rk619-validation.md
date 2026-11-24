# rk619 SDK 同包重编与四源 H.264/HEVC RTP 至 H.264 720p30 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 验证

在目标机使用 package_release.py 的 GCC 12.4 C11 编译、C++ 链接参数，仅使用 SDK 的 include、examples/rkmpp_composition.c、lib/libmedia_transcode_beta.a 及现场动态依赖。新编译程序与 SDK/bin/rkmpp_composition 经 cmp 逐字节相同，SHA-256 为 ddfbad9517fba9bb0cad308b1edb01999827244d5a6dac1d9f1aaad1826a94ed。

Windows 对示例目的端口 62024/62025 绑定均返回 10013。实流使用 SDK 示例临时副本，将输出端口改为 42024、源 0/1 绑定地址改为 127.0.0.1，链接同一合并静态库，RUNPATH 指向解包目录 lib。在目标机执行 bash run.sh 和 bash reentry.sh；C 入口启动命令为 env -u LD_LIBRARY_PATH -u LD_PRELOAD -u LD_AUDIT ./site 192.168.130.229 192.168.96.122。FFmpeg、VLC 和监控沿用 [rk612 命令](realtime-composition-rk612-validation.md)，运行号替换为 rk619。活动期间进程 maps 的 libavcodec.so.62、librockchip_mpp.so.1、librga.so.2 全在该解包目录。此项覆盖按现场配置重编的 SDK 调用者；原样解包的示例程序仍缺实流证据。

首轮 runner 2891471、目标源 2891473/2891474、示例 2891475、监控 2891477，Windows 源 35348/28024，VLC 8432。四源自然退出 0；第 601 帧四格亮度标准差 19.87/19.87/24.47/19.85，第 3601 帧全黑。重入 runner 2902393、目标源 2902394/2902395、Windows 源 11948/34424。示例自然退出 1，清理重入源分别退出 255/255/-1/-1，VLC 经 RC 42120 quit。对接收录制执行 rk612 的 FFmpeg silencedetect 命令，119.698413 秒至录制末尾 134.141270 秒静音。重入音画未恢复。末次状态 elapsed_ms=139545、encoded=45075、worker_errors=2、RSS 63897600 字节、平均整机 CPU 20.555%，首代末次滤后相位 11338 ns。

首错在发送节点 102。报文 120539 的最早起发为 139397991978 ns，最晚起发为 139397945974 ns，预约时两个约束已经相差 46.004 µs。之前已完成的 64 个报文累计服务时间 13.885440 ms、起发迟到 5.507191 ms、提交区间 4.081361 ms。此前序号 120538 已提交；本包无法预约。失败发生在等待本包之前。SDK 生成与链接可复现，实时发送可靠性仍未通过。
