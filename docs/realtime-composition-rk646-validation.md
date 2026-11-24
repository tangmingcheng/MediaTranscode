# RK646 四源 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP 的画布预检去重

更正 [RK645](realtime-composition-rk645-validation.md) 的计数范围：6 次目标导入是 copyBatch 内部，compose 此前还对四个有效图块各预检一次。去除这层重复后，四源齐全时完整运行时路径的目的导入 10→6、源导入 14→10，共 24→16。启动准备仍单独验证；运行期保留颜色检查、批几何、readiness、黑底及所有有效图块硬件预检，全部成功才写入。多项输入同时非法时，先报告的错误可能改变。两名独立审查者均通过，CUDA 和 RGA 共享该入口；仅 RKMPP 完成增量构建和本轮实流。备份 out/rollback/canvas-646/original.tgz。

按 RK645 的 bash run.sh 与 FFmpeg、realtime CLI、VLC 命令，仅替换运行号为 rk646，无探针，4K30、50 Mbps 出口、100 ms 驻留。runner 3695866、目标源 3695870/3695871、CLI 3695872、监控 3695874、Windows 源 26876/35672、VLC 33100。一条四格画布记录 wall=12.643329 ms、线程 CPU=3.076790 ms、validate_count=4、validate_total=0.324338 ms、黑底 3.307542 ms。单个样本不能用于跨轮推断总收益。

节点 96 在前缀发布前报告已超期，release=4907641557、deadline=4974308225、observed=5008913179 ns。临近错误的 late_mux_input 是音频 AU 1，其 dispatch=5007641557、ready=5008907054 ns。两条记录的截止时刻不同，不能把前缀错误的 deadline 直接解释为该音频帧的 dispatch。CLI 自然退出 1，workerErrors=1、短程平均整机 CPU 24.900321%、峰值工作集 62664704 字节、filtered_phase_ns=11337。按 PID 清理后两目标源退出 255，VLC 经 RC quit，录制为 0 字节。未验证画面、持续音频或重入。
