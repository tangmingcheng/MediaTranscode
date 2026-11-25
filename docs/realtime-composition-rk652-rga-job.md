# RK652 目标机 4K 画布 RGA 多任务提交核验

RK650 的画布处理最慢 14.91 ms。当前 RGA adapter 通过同步 improcess 逐次复制黑底和各有效格。目标机链接 /usr/local/lib/aarch64-linux-gnu/librga.so，运行时报告 1.10.5_[11]，存在 imbeginJob、improcessTask、imendJob、imcancelJob。参照 [Rockchip RGA 指南](https://github.com/airockchip/librga/blob/main/docs/Rockchip_Developer_Guide_RGA_EN.md)。

在目标项目 acceptance/rk652 中分别执行 g++ -std=c++17 -I/usr/local/include/rga NAME.cpp -L/usr/local/lib/aarch64-linux-gnu -lrga -o NAME 与 ./NAME。job 首编因目标头依赖 cstddef/cstdint 失败；加 -include cstddef -include cstdint 后退出 0。单个同步 job 对四个无重叠 1920×1080 RGBA 区域赋不同颜色，3840×2160 全像素一致。

nv 与 split 均使用 importbuffer_virtualaddr 导入源、目标；使用同一 NV12 画布连续测试四、三、二格，分别检查每个 Y 和 UV 字节。底图为 Y=16、UV=128，每格两个分量均加以 1 起算的格索引。nv 在一个 job 先加入整画布底图再加入四格；imendJob(IM_SYNC) 返回成功，但首轮 x=0、y=608 实际为黑底 16，期待格值 17，退出 6。split 将底图放在独立同步 job，完成后用第二个同步 job 提交全部有效格；三轮字节检查均通过，退出 0。实验不足以判定具体硬件调度顺序，但已证明在该环境直接合并重叠写入会给出错误画面。

该结果支持将不重叠的格组成一个提交，并在底图完成后才提交。生产实现仍需使用 DRM DMA-BUF、保持导入句柄到同步返回，并通过真实 realtime CLI 的时序与失源重入验证。当前没有速度对照或四路实流通过结论。
