# RKMPP 四源 720p30 H.264 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 启动与重入 rk601

使用 2d029b94 的仲裁内准备状态、epoch 取样顺序和 b7b1d124 的前缀时序诊断。首轮及重入命令同 [rk599](realtime-composition-rk599-validation.md)，标识替换为 rk601。目标 runner 321582、首轮源 321584/321585、CLI 321586、监控 321588；Windows 源 29076/16764、VLC 26632。四路源自然退出 0。相同 CLI 上重入 runner 333582、目标源 333585/333586、Windows 源 37508/34656。

首轮越过 rk600 的准备阶段错误。VLC 00601 快照四格灰度标准差 20.2、20.2、24.8、24.3；03901 整幅亮度范围 [0,0]，04201、04501、04801 四格均为零标准差。平均整机口径进程 CPU 18.966628%，峰值工作集 60481536 字节，encodedPacketsPushed=49770，末次记录 filtered_phase_ns=9070。一次成功启动不能证明该间歇故障已消除。

重入 CLI 自然退出 1，首错为 TS accepted-work admission check exceeds original deadline（pending_media）。前一视频 AU 4449 的编码包为 295038 字节，三个前缀发布至提交累计 88.193292 ms。失败视频 AU 4450 包为 222375 字节，适配输出到 mux 写入 70.104384 ms；ready_master_ns=153398543356，deadline_ns=153439826190。该帧 published=completed=samples=1、would_block=2、incomplete=0，发布至协议提交 29.168399 ms。最长恢复区间的 steady ns 为 613376105285965 至 613376105439092，仅 0.153127 ms。尾部准入 observed_now_ns=153430043381、projected_available_ns=153430093213，剩余 9.732977 ms，服务需求 19.047680 ms，差 9.314703 ms。即使完全去掉该帧的提交后恢复等待仍差逾 9 ms；应核查相邻两帧在复用写入前的排队及首帧服务占用。

执行 ffmpeg -hide_banner -nostdin -i out/acceptance/composition-rk601-received.ts -map 0:a:0 -af silencedetect=n=-60dB:d=1 -f null NUL，119.592993–147.981066 秒静音至录制结束，重入音画未通过。按上述 PID 清理重入源，目标源清理退出 255，VLC 经 RC 42120 quit 关闭。

## 相邻编码包与复用排队的交集

rk539、rk540、rk601 均记录相邻视频编码包 295038 和 222375 字节。VideoEncodeNode 从实际 AVPacket.size 采样。rk542 的发送侧抓包还原出完整的第一个 295038 字节 PES 载荷，只有一个 type 1 NAL；第二个包只发出一部分，其余不作 NAL 类型推断。该包对在这些重入轮次重现，其他轮次须逐帧核对。

用 [rk539](realtime-composition-rk539-validation.md) 和 [rk540](realtime-composition-rk540-validation.md) 中的原始 steady ns 可给出重叠下界。单个 mux 会话先完成前一 AU 的所有前缀才能接收后一 AU；同一 AU 的各前缀提交区间互不重叠。在后一 AU 已适配、尚未进入 mux 的窗口内，前一 AU 的发布至提交累计时长，至少为其总时长减去从前一 AU 的 session_ready 至后一 AU 的 adapted_created 的全部时间。

| 轮次 | 后一帧写入前等待 | 前一帧前缀发布至提交累计 | 后一帧适配前最多可占用 | 至少重叠 |
|---|---:|---:|---:|---:|
| rk539 | 46.934859 ms | 88.091586 ms | 46.925692 ms | 41.165894 ms |
| rk540 | 48.850297 ms | 67.296306 ms | 22.883790 ms | 44.412516 ms |

这两个样本中，前一帧的前缀提交区间覆盖后一帧排队时间至少 87% 和 90%。区间包含协议提交前的全部等待；单凭覆盖率无法拆分发送、节奏控制与线程调度成本。rk601 留档缺少前一 AU 的 session_ready 原始时间，不能把上述比例套用到本轮。
