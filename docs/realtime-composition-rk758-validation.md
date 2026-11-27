# RK758 单帧交接的四源预检失败

完整 FFmpeg、CLI、VLC 命令同 [RK749](realtime-composition-rk749-validation.md)，标识替换为 rk758。Release 增量链接成功，CLI 922476，目标源 922474/922475，监控 922480/922481，本机源 36856/13164，VLC 29544。CLI 预检退出 1，InvalidArgument: Video preparation publication must be the exact planned consumer edge。目标机源均退出 0，VLC 录制 0 字节。没有进入运行图，无法验收输出、CPU 稳态、漂移或重入。

连接目录单独对源到聚合器的边采用一帧，注册数据仍持有原 preparedVideoFrame 策略。修订将单帧交接从连接目录移到源域 planCapacityPolicies，使建图与注册从同一份源产品读取，无需放宽逐字段校验。修订后的实机结果另记。
