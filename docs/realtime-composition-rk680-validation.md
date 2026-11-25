# RK680 自动出口驻留与输入启动约束

沿用 RK679 的真实 FFmpeg、realtime CLI、VLC 命令与全部参数，仅将测试标识换为 rk680。四源选中第 2 路音频，输出 3840×2160 H.264 30 fps、8–12 Mbps VBR、AAC 192 kbps，出口 50 Mbps，省略驻留参数。runner 2098075，目标机两源 2098078/2098079，CLI 2098080，监控 2098082，Windows 两源 3888/38544，VLC 34584。

CLI 自行退出 1，原始错误为 `Incomplete or inconsistent A/V synchronization plan: ordered startup thresholds: maximumInitialSkew < outputLead lhs_ns=40000000 rhs_ns=39756653`。自动出口值进入启动提前量后为 39.756653 ms，低于初始同步允许偏差 40 ms。错误发生在图预检，尚无发送、画面、音频与漂移证据。第 4 秒 ps 采样 CPU 28.0%、RSS 36272 KiB。此轮直接确定失败关系，数据不能用于推断整个会话的最大网络时延。
