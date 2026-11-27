# RK765 四源 4K30 VLC 四格解码与 DMA32 失败

目标增量 Release 构建成功。真实命令沿用 [RK749](realtime-composition-rk749-validation.md)，将标识换为 rk765，CLI 的 --rtp-port 改为 42764。VLC 先启动，RTP 输入使用 rtp://@:42764，RC 使用 127.0.0.1:42766；移除 --sout 及其参数和 --sout-keep，保留 scene 和快照参数。Windows 核实 UDP 42764 和 TCP 42766 均由 VLC 15288 监听。目标源 1377008/1377009、CLI 1377010、监控 1377012/1377013，本机源 21956/29892。

VLC 原生 PNG 解码出 3840×2160 四格画面，四个区域均有可辨视频，左下画面有源 2 的 frame=60 pts=2.000000 标记。四张 PNG 哈希相同，不能证明持续播放。VLC stats 报 demux 930 KiB、视频解码 2、音频解码 2、显示帧及播放音频缓冲计数均 0；未验证选路音频内容或连续性。

CLI 退出 1，av_buffersink_get_frame(video) failed: Cannot allocate memory (native=-12)。终止前末次采样为 643 个同尺寸 system-dma32 对象、DMA 区 16819 空闲页、全局 DMA 堆缓存 0 kB。各源候选占用 104/104/93/104，容量均为 104。平均 CPU 单核口径 208.973888%，峰值工作集 75665408 字节，droppedBuffers=0。目标源清理退出 255。四源重入与 RTCP 调度修正未获复验。
