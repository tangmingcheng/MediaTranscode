# RK777 四源 4K30 活动音频复验

本地提交 788342e0，RKMPP 增量编译，两个独立静态审查均通过。已锁钟且同代的解码视频和音频分别保留 FIFO；二者同时就绪时按共同呈现时间释放。控制和终止屏障保留事件次序。比较依据见 [GStreamer 同步时间模型](https://gstreamer.freedesktop.org/documentation/additional/design/synchronisation.html)。

执行 bash acceptance/rk777/run.sh，四源 FFmpeg、realtime CLI 和 VLC 参数沿用 [RK769](realtime-composition-rk769-validation.md)，文件标识 rk777、输出 RTP 42812、VLC RC 42814，VLC 实际监听 rtp://@:42812。H.264/HEVC 输入，H.264 3840×2160p30 VBR 8–12 Mbps 和 AAC 192 kbps 输出。目标源 2000579/2000580、CLI 2000582、监控 2000586/2000587；Windows 源 16248/4564、VLC 36512。四源均自然退出 0；全失源后 CLI 继续运行，核验 exe 后 TERM 停止，CLI 退出 0。VLC 经 RC stop、quit 关闭。

录制分析命令为 D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -i D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk777-received.ts -map 0:a:0 -af silencedetect=n=-60dB:d=1 -f null NUL。活动期 65.530023–67.545737 秒连续静音 2.015714 秒；另一次静音从 113.233719 秒延续至录制结束 146.285556 秒，包含失源阶段。活动音频门禁失败，本轮未执行第二轮重入。

76 个候选过期，最远 77596 个采样点（约 1.76 秒）；RK776 的同规格 C 入口录得 4983 个过期候选，最远约 34.91 秒。不同运行不能据此证明全部差异源自排序。最终 workerErrors=0，droppedBuffers=0，整机口径进程 CPU 平均 17.279328%，峰值工作集 82305024 字节，末次原始漂移相位 22677 ns。下一步核对这段活动静音与源代际、视频缺号及音频贡献过期事件的时间关系。

聚合输出最大事件间隔 31.45 ms，音频编码器输入最大间隔 59.28 ms。两秒静音期间下游仍持续产出音频，排查集中于聚合前的源音频供给。

源文件对照：同一 ffmpeg 命令的 -i 改为 D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4，检测完整 120.00 秒，没有达到 1 秒的静音段。第 65.53 秒的静音超出了源文件本身的结果。
