# rk592 四源首次解码表面余量与重入复验

Release realtime CLI 含 5f18af31。沿用 [rk584 的四源 FFmpeg、CLI、VLC 命令](realtime-composition-rk584-validation.md)，标识替换为 rk592。目标机依次运行 nohup bash acceptance/rk592/run.sh、nohup bash acceptance/rk592/reentry.sh。仅 CLI 设置 LD_PRELOAD="$PWD/group.so"。临时包装器原样转发 mpp_buffer_group_limit_config 和 mpp_buffer_group_unused，记录前者的组、请求数量和返回值，后者仅在同线程观察的组或返回数量变化时记录单调时刻。未改变组限制；日志开销影响时序。

首轮源 57009、57010、29856、9928 均自然退出 0。CLI 57011、监控 57013、VLC 36696。源 2 节点 mt-n66 在 609620.024337903 秒给组 0x160d6f28 设置 30，返回 0。目标 MPP 源码对有限额的内部组返回 limit_count-count_used。启动观察中该组 13 次记录为零，运行约 39 秒时已恢复为正；所见零至下一条正值的最大采样间隔约 12.5684 ms，非逐时连续测量。此次首次启动已输出，故单次达到解码组上限不足以证明 rk591 的持续超时。

重入源 67314、67315、19808、36800。CLI 自然退出 1 后清理重入源，目标源退出 255，VLC 经 RC quit 退出。视频 AU 3899 的适配完成至复用 write 入口 69.670396 ms。ready_master_ns=133526893175、deadline_ns=133569341864，复用就绪时尚余 42.448689 ms；失败的 pending_media 检查采样于 133562543011，距就绪 35.649836 ms；预计可服务时刻 133562651178，距原截止仅 6.690686 ms。剩余 88 个媒体报文加 RTCP 预留共需 19.047680 ms，缺口 12.356994 ms。此为失败检查时的剩余工作量；不能直接推断 AU 初始完整工作量或这 35.65 ms 全部在等待。workerErrors=1，整机口径进程平均 CPU 19.021512%，峰值工作集 65019904 字节；末条 generation=1、sequence=4249、filtered_phase_ns=15873。

VLC 原生快照 00301 四格亮度均值 50.1、50.1、52.1、45.9；03601、03901、04201 四格全黑。离线执行 ffmpeg -hide_banner -nostdin -i out/acceptance/composition-rk592-received.ts -map 0:a:0 -af silencedetect=n=-60dB:d=1 -f null NUL。录制 129.62 秒，99.694853 至 129.616032 秒静音，所选音频和画面重入未通过。

发布状态复核：MediaTsAcceptedWorkPlanner::validateTail 对尚未发布的剩余部分始终向 advanceService 传 publication=0；该值不能判定同帧此前有无成功发布。MediaTsMuxSession::emitPendingThrough 在等待上一个前缀完成后也会再次检查未发布尾部。应把同 generation、stream、canonical_sequence 的 ts_prefix_commit_summary（stage=current_au_failure）的 published、completed、samples、incomplete 及发布至提交、提交至恢复时长一并留档。rk592 的现存记录缺少这条摘要，35.649836 ms 无法追溯分摊。作为实测对照，rk527 的同类尾部错误发生在首前缀已经完成之后。
