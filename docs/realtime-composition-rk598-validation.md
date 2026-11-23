# RKMPP 四源缩放前移首次运行 rk598

复用 [rk593 实际命令和脚本](realtime-composition-rk593-validation.md)，标识改为 rk598。目标 runner 234298、源 234300/234301、CLI 234302、监控 234304；Windows 源 36668/37572、VLC 35072。

使用 8cfd3a52 对应的 Release CLI，通过此前的两项图预检并开始媒体处理。CLI 自然退出 1，首错为 “Hardware transfer publication differs from its initial preparation”。运行期 HardwareTransferNode 在启动释放前处理帧时要求已有相同代次和 releaseIdentity，暴露实际节点顺序与发布条件冲突。需将依赖释放授权的处理留在释放之后，保留原有校验。没有完成首次出画或重入。峰值工作集 69357568 字节，10 秒采样的进程 CPU 22.3%（单核口径）。按 PID 清理源和 VLC，无有效音频及漂移结果。
