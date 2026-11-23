# RKMPP 四源前置缩放释放边复验 rk597

复用 [rk593 实际命令和脚本](realtime-composition-rk593-validation.md)，标识改为 rk597。目标 runner 226283，源 226285/226286，CLI 226287，监控 226289。Windows 源 15952/29436，VLC 26900。

采用 f1681dd5 的释放消费节点校验。rk596 的首错已消失，CLI 进入同一预检的准备节点输入检查后自然退出 1。原始错误为 “Video preparation input differs from its planned final frame stage”。该检查仍按滤镜直接连接准备节点的旧拓扑校验节点类型、输出端口及边策略。未进入媒体运行阶段，无画面、音频或 A/V 漂移。末次采样 3 秒、进程 CPU 56.3%（单核口径）、RSS 42892 KiB。按 PID 清理测试源和 VLC，未执行重入。
