# rk622 四源 H.264/HEVC RTP 至 H.264 720p30 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 的编码 QP

沿用 [rk621 的实际命令与探针](realtime-composition-rk621-validation.md)，标识改为 rk622。目标执行 bash run.sh、bash reentry.sh，仅为 CLI 设置 LD_PRELOAD="$PWD/probe.so"。探针增加 libavutil/intreadwrite.h，成功收到视频包后使用 av_packet_get_side_data(p, AV_PKT_DATA_QUALITY_STATS, &len)，当字段至少 4 字节时读取 AV_RL32(q)，缺失记 -1。本轮 FFmpeg rkmppenc.c 1132–1134 将 KEY_ENC_AVERAGE_QP 乘以 FF_QP2LAMBDA 写入此字段，目标头文件常数为 118。各记录在退出时输出，不写逐包实时文件。

首轮 runner 2988252、目标源 2988254/2988255、CLI 2988256、监控 2988258、Windows 源 32604/27164、VLC 8328。四源自然退出 0。第 301 帧四格标准差 18.83/18.83/23.50/18.76，第 3901 帧全黑。重入 runner 2999703，目标源 2999704/2999705，Windows 源 35320/35688。CLI 自然退出 1，清理重入源退出 255/255/-1/-1，VLC 经 RC 42120 quit。按 rk621 的 FFmpeg silencedetect 命令检测录制，119.683469 秒至末尾 142.428095 秒静音。末次滤后相位 13605 ns，workerErrors=2，平均整机 CPU 19.515200%，峰值工作集 76652544 字节。

| 编码 PTS | MPP 平均 QP | 字节 |
|---|---:|---:|
| 4272–4280 | 1 | 每帧 43 |
| 4281 | 1 | 295038 |
| 4282 | 2 | 222375 |
| 4283 | 4 | 157434 |
| 4284 | 6 | 108909 |
| 4285 | 7 | 79369 |
| 4286 | 8 | 92537 |
| 4287 | 8 | 110206 |

这些输出均未标记为关键帧。重入首帧沿用黑场 QP 1，随后平均 QP 逐步上升，前七个恢复帧字节数逐项复现 rk621。目标 FFmpeg 在没有显式 qp_min 时为 VBR 写入 rc:qp_min=0；目标 MPP 的 h264e_api_v2.c:187 初始化 rc_cfg->qp_min=8，两层的 P 帧下限存在具体差异。该下限约束量化参数，无法单独证明最大帧字节数或发送期限。后续可用隔离单变量试验检查沿用 MPP 原生下限的效果，同时比较恢复前后的质量与输出速率。[Rockchip MPP 开发指南](https://github.com/rockchip-linux/mpp/blob/develop/doc/Rockchip_Developer_Guide_MPP_EN.md)

发送节点 102 的首错为序号 121743 提交完成超期。最晚提交时刻 150767302083 ns，起发 150767284653 ns，完成 150767315279 ns，早于限期 17.430 µs 开始、晚于限期 13.196 µs 完成。现场库与编码参数未改变，本轮未通过重入验收。
