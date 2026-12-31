# HDMI OUT 基础矩阵

每项均含 HDMI 显示。117 项中 104 项须逐条物理拔插。独立画面规格及外测另计。 “已拔插”仅标记已现场观察到拔插后恢复运动画面。画面质量、网络连续性与版本复测结论见结果列。

|序号|平台|输入|输入编码|并行网络输出|输出编码|拔插|结果|
|---|---|---|---|---|---|---|---|
|1|RKMPP|RTP|H.264|仅显示|—|—|D26 两段 1856 帧硬解，906 次计时完整，换 SSRC 恢复，P95 上界 73.93 ms，启动峰 875.88 ms，待目视|
|2|RKMPP|RTP|H.264|RTP|H.264|已拔插|现场及停源再发恢复，等待期编码包弹出 4020 → 4878，VLC 首图近黑，后 3 图变化|
|3|RKMPP|RTP|H.264|RTP|HEVC|已拔插|现场及停源再发恢复，同轮接收 16436 包序号连续，VLC 画面变化，迟显待查|
|4|RKMPP|RTP|H.264|TS/UDP|H.264|已拔插|现场及停源再发恢复，跨断流 PTS 与到包间隔一致，VLC 约 22 秒迟显待查|
|5|RKMPP|RTP|H.264|TS/UDP|HEVC|已拔插|现场及停源再发恢复，跨断流 PTS 与到包间隔一致，VLC 约 14 秒迟显待查|
|6|RKMPP|RTP|H.264|TS/RTP|H.264|已拔插|现场拔插恢复，原边 16 丢弃待查。D84 的类型 30 打断 FU-A 导致退出，D86 复测只丢受损帧，下一 IDR 恢复并输出 942 帧。D92 独立保留单元及混合 STAP-A 保留有效画面 943 帧，D96 原片同为 943 帧、AAC 736，仍有迟显。D173–175 原片各 943 帧，D175 两端 18304 个载荷顺序及内容一致，D174 秒级迟显仍待查|
|7|RKMPP|RTP|H.264|TS/RTP|HEVC|已拔插|现场恢复，4K30 提交 371，等待跳过 153，边 16 丢弃 419；18646 包连续，编码帧差待查。D176 无拔插对照准入和网络解码各 943 帧，18473 包连续，未复现原帧差，VLC 迟显 10–77 ms|
|8|RKMPP|RTP|H.264|RTSP Publish|H.264|已拔插|现场恢复，提交 1286，两次关键帧恢复发布，VLC 新会话有画面，重分包与缓冲迟到待查|
|9|RKMPP|RTP|H.264|RTSP Publish|HEVC|已拔插|现场恢复，提交 837，关键帧恢复发布，VLC 新会话有画面，重分包与缓冲异常待查|
|10|RKMPP|RTP|HEVC|仅显示|—|—|A-2 接屏 4K30，待目视。D80 原限额内第 2 帧缺包失败，D87A 缺包、D90 非法 TID 均在 5000000 字节内启动并从第 247 帧 CRA 恢复。D89 仅有损坏 IDR 时拒绝启动。D88A 相邻 FU 乱序准入 943，BYE 后硬解 941，排空缺口待查|
|11|RKMPP|RTP|HEVC|RTP|H.264|待验|提交 3766，VLC 首图近黑后出图，278743 B IDR 对应截断 28743 B，迟显待查，待目视拔插|
|12|RKMPP|RTP|HEVC|RTP|HEVC|待验|提交 3765，VLC 有画面，258257 B NAL 对应截断 8257 B，迟显待查，待目视拔插|
|13|RKMPP|RTP|HEVC|TS/UDP|H.264|待验|提交 3766，VLC 画面变化，7516 个 PTS 连续，待目视拔插|
|14|RKMPP|RTP|HEVC|TS/UDP|HEVC|待验|提交 3766，VLC 画面变化，7516 个 PTS 连续，待目视拔插|
|15|RKMPP|RTP|HEVC|TS/RTP|H.264|待验|待目视拔插。D83 类型 51 退出在 D85 已从 CRA 恢复。D91 截住 D78 末段封存迟帧。D93 正常双轨 943 帧，D94 连坏 5 帧后 800 帧可解码，缺帧期间音频提交 83 次。D95 一次损坏再换源，800+943 帧，两个阶段各 735 个 AAC PES，VLC 仍报 PSI 不连续和迟显。D172 无音频重复 BYE 诊断两段共 1886 帧，未拔插|
|16|RKMPP|RTP|HEVC|TS/RTP|HEVC|待验|提交 3766，VLC 初始迟显 5 次，7516 个 PTS 连续，待目视拔插|
|17|RKMPP|RTP|HEVC|RTSP Publish|H.264|待验|提交 3768，VLC 报截断 8759 B 及迟显，待复测及拔插|
|18|RKMPP|RTP|HEVC|RTSP Publish|HEVC|待验|服务中断 7.092 秒后 IDR 恢复，HDMI 持续提交，VLC 截断及迟显待查，待拔插|
|19|RKMPP|RTSP|H.264|仅显示|—|—|deab0245，HDMI-A-2 4K30，末次采样 375 次提交，现场确认全屏运动正常，源停自然退出|
|20|RKMPP|RTSP|H.264|RTP|H.264|已拔插|现场拔插恢复，双端 UDP 载荷一致，VLC 截断 12770 B，迟显待查|
|21|RKMPP|RTSP|H.264|RTP|HEVC|待验|提交 377，VLC 4 图有变化，迟显 2 次各 12 ms，待目视拔插|
|22|RKMPP|RTSP|H.264|TS/UDP|H.264|已拔插|原测迟显最大 81 ms；首轮 404，等发布后重试现场恢复，提交 344，等待窗口抓到 2359 包|
|23|RKMPP|RTSP|H.264|TS/UDP|HEVC|已拔插|原测 buffer deadlock prevented；短片结束后才拔线，加长片复测 1551→1557 现场拔插恢复，网络持续，单次 PTS 间隔 2827 待查|
|24|RKMPP|RTSP|H.264|TS/RTP|H.264|已拔插|提交 379，复测 467→472 现场拔插恢复，113 秒缺 2 个 RTP 包待查|
|25|RKMPP|RTSP|H.264|TS/RTP|HEVC|已拔插|复测 896→897 现场拔插恢复，双端 150335 包序号一致，迟显最大 77 ms|
|26|RKMPP|RTSP|H.264|RTSP Publish|H.264|已拔插|复测 2999→3002 现场拔插恢复，转发时间戳连续，VLC 截断 18892 B|
|27|RKMPP|RTSP|H.264|RTSP Publish|HEVC|已拔插|复测 730→732 现场拔插恢复，转发时间戳连续，VLC 截断 18229 B|
|28|RKMPP|RTSP|HEVC|仅显示|—|—|现场全屏运动正常，复测提交 337，DRM PRIME 解码 693|
|29|RKMPP|RTSP|HEVC|RTP|H.264|已拔插|现场恢复，等待期间编码包弹出 267 → 945，VLC 同轮超时，另轮 4 图变化，待同轮复核|
|30|RKMPP|RTSP|HEVC|RTP|HEVC|已拔插|复测 994→1002 现场恢复，RTP 序号连续，时间戳两处偏差，VLC 截断 8041 B、迟显 273 ms（前轮 606 ms）|
|31|RKMPP|RTSP|HEVC|TS/UDP|H.264|已拔插|复测 1565→1568 现场恢复，7283 个视频 PES 时间戳连续，首轮计数差 1 未复现，VLC 迟显 77 ms|
|32|RKMPP|RTSP|HEVC|TS/UDP|HEVC|已拔插|复测 963→968 现场恢复，7283 个视频 PES 时间戳连续，VLC 迟显 87 ms|
|33|RKMPP|RTSP|HEVC|TS/RTP|H.264|已拔插|复测 1278→1285 现场恢复，7033 个视频 PES 时间戳连续，编码包计数差 1 复现，VLC 迟显 78 ms|
|34|RKMPP|RTSP|HEVC|TS/RTP|HEVC|已拔插|复测 609→612 现场恢复，发送端过期未发 3 包，RTP 缺 4956–4958，VLC 迟显 78 ms。25028527 拔插 369→370 恢复，未复现过期，VLC 纹理错误待查|
|35|RKMPP|RTSP|HEVC|RTSP Publish|H.264|已拔插|1288→1293 现场恢复，转发时间戳连续，VLC 截断 53277 B（前轮 26716 B）|
|36|RKMPP|RTSP|HEVC|RTSP Publish|HEVC|已拔插|1353→1357 现场恢复，CLI 无 PPS 错误，MPP 四条 CRA 参考项提示，VLC 截断 32619 B（前轮 4576 B）|
|37|RKMPP|TS/UDP|H.264|仅显示|—|—|断流复测 453→4222，起播前 30、旧段隔离 2、静默尾包 2，解码 8453 与显示及队列计数相符，待目视|
|38|RKMPP|TS/UDP|H.264|RTP|H.264|待验|HDMI 427→896，VLC 有运动，待目视拔插及迟显核查|
|39|RKMPP|TS/UDP|H.264|RTP|HEVC|待验|HDMI 427→896，VLC 有运动，待目视拔插及迟显核查|
|40|RKMPP|TS/UDP|H.264|TS/UDP|H.264|已拔插|现场恢复，等待期 VLC 画面变化。a24ec5e1 显式重启对照发送 38301 报无过期，VLC 迟显待查，待原条件复验|
|41|RKMPP|TS/UDP|H.264|TS/UDP|HEVC|待验|断流恢复，HDMI 提交 895 次，发送 37688 报无过期，待目视、拔插及 VLC 迟显核查|
|42|RKMPP|TS/UDP|H.264|TS/RTP|H.264|待验|HDMI 与 VLC 均有恢复证据，待目视拔插及迟显核查|
|43|RKMPP|TS/UDP|H.264|TS/RTP|HEVC|待验|HDMI 与 VLC 均有恢复证据，待目视拔插及迟显核查|
|44|RKMPP|TS/UDP|H.264|RTSP Publish|H.264|待验|RTSP 关键帧恢复，等待期间 HDMI 445→475，待目视拔插及迟显核查|
|45|RKMPP|TS/UDP|H.264|RTSP Publish|HEVC|待验|RTSP 关键帧恢复，等待期间 HDMI 430→475，待目视拔插及迟显核查|
|46|RKMPP|TS/UDP|HEVC|仅显示|—|—|61d349f8 断流恢复，4K30 长段 29.97 次提交/秒，8239 包与 8233 帧差额对应 4 个前导图像和 2 个晚于末帧的 PTS，待目视|
|47|RKMPP|TS/UDP|HEVC|RTP|H.264|已拔插|现场恢复，等待期间网络计数增长，VLC 首图异常，复测 16370 包连续，首 IDR 接收截断 89775 字节|
|48|RKMPP|TS/UDP|HEVC|RTP|HEVC|已拔插|现场恢复，等待期间网络计数增长，VLC 另轮截断 7919 字节，待同轮复核|
|49|RKMPP|TS/UDP|HEVC|TS/UDP|H.264|已拔插|现场恢复，等待期编码包弹出 950 → 1554，同轮 VLC 6 图变化，待停源再发|
|50|RKMPP|TS/UDP|HEVC|TS/UDP|HEVC|已拔插|停源再发及现场恢复，等待期编码包弹出 3754 → 4656，同轮 VLC 画面变化|
|51|RKMPP|TS/UDP|HEVC|TS/RTP|H.264|已拔插|现场及停源再发恢复，等待期编码包弹出 349 → 829，两轮 VLC 画面变化|
|52|RKMPP|TS/UDP|HEVC|TS/RTP|HEVC|已拔插|现场及停源再发恢复，等待期编码包弹出 886 → 1666，两轮 VLC 画面变化|
|53|RKMPP|TS/UDP|HEVC|RTSP Publish|H.264|已拔插|现场及停源再发恢复，等待期编码包弹出 1187 → 1289，VLC 画面变化，迟显待查|
|54|RKMPP|TS/UDP|HEVC|RTSP Publish|HEVC|已拔插|现场及停源再发恢复，等待期编码包弹出 1050 → 1232，VLC 画面变化，迟显待查|
|55|RKMPP|HDMI IN|原始帧|仅显示|—|—|已现场确认运动画面及拔插恢复|
|56|RKMPP|HDMI IN|原始帧|RTP|H.264|待验|D99A A-2 提交 8625，发送 224811 报无断号，Windows 前 180.762 秒 153094 报无断号，发布离线 17291 帧，VLC 有水扇动作，迟到 11 次及缓冲告警，桌面保护先触发，待目视拔插|
|57|RKMPP|HDMI IN|原始帧|RTP|HEVC|待验|D100 A-2 提交 4825，两端各 124530 报无断号，离线 9581 帧，VLC 有水扇动作，迟到 12 次，待目视拔插|
|58|RKMPP|HDMI IN|原始帧|TS/UDP|H.264|待验|原超大 14、缺参考 1522。D31 接屏 2340 次、84447 报、4675 帧连续，首批延迟峰值 562 ms、VLC 迟显 5 次，待目视拔插。D63 等帧查时序失败。D66 采集连续 15112 帧，提交 7492，解码 15076，未触发复核。仍有迟显|
|59|RKMPP|HDMI IN|原始帧|TS/UDP|HEVC|待验|原过期 122、另轮花屏。D32 接屏 2244 次、74429 报、4481 帧连续，采集查询时序 EINVAL 退出 1，待修复与拔插。D62 采集连续 6859 帧，提交 3414，解码 6823，未复现 EINVAL，仍有迟显|
|60|RKMPP|HDMI IN|原始帧|TS/RTP|H.264|待验|原超大 11、缺参考 1270、末帧损坏。D28 连续 11455 帧，D29c/d 排空 23/21 ms 无积压，D29d 实抓 PCR 间隔 100293 µs 一次、迟显 5 次，待查及目视拔插。D65 采集连续 6845 帧，提交 3406，解码 6807，PCR 最大间隔 94.076 ms，仍有迟显及停机后取消记录|
|61|RKMPP|HDMI IN|原始帧|TS/RTP|HEVC|待验|原过期 351、迟交 1，另轮 EINVAL。D22 离线等待，D30 接屏 2393 次、78048 报、4779 帧连续，首批延迟峰值 565 ms、VLC 迟显 5 次，待目视拔插。D64 采集连续 6905 帧，提交 3437，解码 6868，仍有迟显及停机后取消记录|
|62|RKMPP|HDMI IN|原始帧|RTSP Publish|H.264|待验|此前服务端报丢弃 144。D101 A-2 提交 4637，MediaMTX 重新分包，转发 8756 帧与发布 516–9271 逐 VCL 一致，VLC 有水扇动作，播放中迟到 7 次、停源超时后 5 次，待目视拔插|
|63|RKMPP|HDMI IN|原始帧|RTSP Publish|HEVC|待验|此前服务端报丢弃 51。D102B A-2 提交 4645，MediaMTX 重新分包，转发 8794 帧与发布 496–9289 逐 VCL 一致，VLC 有水扇动作，播放中迟到 2 次、停源超时后 5 次，待目视拔插|
|64|Windows|RTP|H.264|仅显示|—|—|未执行|
|65|Windows|RTP|H.264|RTP|H.264|待验|未执行|
|66|Windows|RTP|H.264|RTP|HEVC|待验|未执行|
|67|Windows|RTP|H.264|TS/UDP|H.264|待验|未执行|
|68|Windows|RTP|H.264|TS/UDP|HEVC|待验|未执行|
|69|Windows|RTP|H.264|TS/RTP|H.264|待验|未执行|
|70|Windows|RTP|H.264|TS/RTP|HEVC|待验|未执行|
|71|Windows|RTP|H.264|RTSP Publish|H.264|待验|未执行|
|72|Windows|RTP|H.264|RTSP Publish|HEVC|待验|未执行|
|73|Windows|RTP|HEVC|仅显示|—|—|未执行|
|74|Windows|RTP|HEVC|RTP|H.264|待验|未执行|
|75|Windows|RTP|HEVC|RTP|HEVC|待验|未执行|
|76|Windows|RTP|HEVC|TS/UDP|H.264|待验|未执行|
|77|Windows|RTP|HEVC|TS/UDP|HEVC|待验|未执行|
|78|Windows|RTP|HEVC|TS/RTP|H.264|待验|未执行|
|79|Windows|RTP|HEVC|TS/RTP|HEVC|待验|未执行|
|80|Windows|RTP|HEVC|RTSP Publish|H.264|待验|未执行|
|81|Windows|RTP|HEVC|RTSP Publish|HEVC|待验|未执行|
|82|Windows|RTSP|H.264|仅显示|—|—|未执行|
|83|Windows|RTSP|H.264|RTP|H.264|待验|未执行|
|84|Windows|RTSP|H.264|RTP|HEVC|待验|未执行|
|85|Windows|RTSP|H.264|TS/UDP|H.264|待验|未执行|
|86|Windows|RTSP|H.264|TS/UDP|HEVC|待验|未执行|
|87|Windows|RTSP|H.264|TS/RTP|H.264|待验|未执行|
|88|Windows|RTSP|H.264|TS/RTP|HEVC|待验|未执行|
|89|Windows|RTSP|H.264|RTSP Publish|H.264|待验|未执行|
|90|Windows|RTSP|H.264|RTSP Publish|HEVC|待验|未执行|
|91|Windows|RTSP|HEVC|仅显示|—|—|未执行|
|92|Windows|RTSP|HEVC|RTP|H.264|待验|未执行|
|93|Windows|RTSP|HEVC|RTP|HEVC|待验|未执行|
|94|Windows|RTSP|HEVC|TS/UDP|H.264|待验|未执行|
|95|Windows|RTSP|HEVC|TS/UDP|HEVC|待验|未执行|
|96|Windows|RTSP|HEVC|TS/RTP|H.264|待验|未执行|
|97|Windows|RTSP|HEVC|TS/RTP|HEVC|待验|未执行|
|98|Windows|RTSP|HEVC|RTSP Publish|H.264|待验|未执行|
|99|Windows|RTSP|HEVC|RTSP Publish|HEVC|待验|未执行|
|100|Windows|TS/UDP|H.264|仅显示|—|—|CUDA 纹理格式探测成功，直显预检因缺少 Windows 后端退出 1，未发流|
|101|Windows|TS/UDP|H.264|RTP|H.264|待验|未执行|
|102|Windows|TS/UDP|H.264|RTP|HEVC|待验|未执行|
|103|Windows|TS/UDP|H.264|TS/UDP|H.264|待验|未执行|
|104|Windows|TS/UDP|H.264|TS/UDP|HEVC|待验|未执行|
|105|Windows|TS/UDP|H.264|TS/RTP|H.264|待验|未执行|
|106|Windows|TS/UDP|H.264|TS/RTP|HEVC|待验|未执行|
|107|Windows|TS/UDP|H.264|RTSP Publish|H.264|待验|未执行|
|108|Windows|TS/UDP|H.264|RTSP Publish|HEVC|待验|未执行|
|109|Windows|TS/UDP|HEVC|仅显示|—|—|未执行|
|110|Windows|TS/UDP|HEVC|RTP|H.264|待验|未执行|
|111|Windows|TS/UDP|HEVC|RTP|HEVC|待验|未执行|
|112|Windows|TS/UDP|HEVC|TS/UDP|H.264|待验|未执行|
|113|Windows|TS/UDP|HEVC|TS/UDP|HEVC|待验|未执行|
|114|Windows|TS/UDP|HEVC|TS/RTP|H.264|待验|未执行|
|115|Windows|TS/UDP|HEVC|TS/RTP|HEVC|待验|未执行|
|116|Windows|TS/UDP|HEVC|RTSP Publish|H.264|待验|未执行|
|117|Windows|TS/UDP|HEVC|RTSP Publish|HEVC|待验|未执行|
