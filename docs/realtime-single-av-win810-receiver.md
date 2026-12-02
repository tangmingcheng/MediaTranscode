# WIN810 单源 H.264/AAC RTP 至 H.264 3840×2160p30 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 接收复核

VLC PID 6108，实时接收执行命令见 [WIN810 容量对照](realtime-single-av-win810-validation.md)。CLI PID 30492 自行退出 1 后，源 PID 14432 由测试方清理；VLC 经 RC stop、quit 退出并关闭日志。

接收日志记录 TS 的 PAT 和节目 1 的 PMT，PCR PID 为 257；播放缓冲从 0% 至 100%，日志原文为 Stream buffering done (1066 ms in 1005 ms)。VLC 选择 D3D11VA，并为 3840×2160 H.264 创建 24 个解码表面；退出时释放视频与音频复用输入。这些现象支持 VLC 收到并识别过部分媒体，且完成初始缓冲。

确认关闭后 composition-win810-received.ts 长度仍为 0 字节，未取得 VLC 原生快照或可复查的解码帧。无法执行相对原片的运动比对、音频严格解码或尾部核验，也无法判定画面是否卡顿、音频是否连续、音画是否同步。日志未出现 picture is too late；缺少播放帧证据，这个计数不能支持播放流畅。此次接收证据不足，未通过真实播放验收。
