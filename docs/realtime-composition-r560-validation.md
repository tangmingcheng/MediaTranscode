# r560 Windows 四源重入与 RKMPP 失败位置对照

使用 r554 的 Release realtime CLI（SHA-256 BDCE993E16F1780B6ECA1CD84BAB1C66E5AF83FCD8B3F25FC52B14350D285B7F）。在宿主网络执行 [r553 六条命令](realtime-composition-r553-validation.md)，标识替换为 r560。VLC 12132，CLI 30660，首轮源 2916/4964/24336/5956。四源全部退出 0 后重新执行四条 FFmpeg 命令，仅将日志中的 r560-source 替换为 r560-reentry，PID 4148/9968/9852/34680，均自然退出 0。CLI 在重入途中自然退出 1；后续 caller-stop 身份检查发现该进程已退出，未发信号。VLC 经 42120 端口 RC quit 退出。

VLC 接收 179.12 秒。原生场景快照 00001 四格有画面，03601 四格亮度均值及标准差均为 0，04501 四格亮度标准差依次为 14.8、16.9、23.5、14.5。对录制执行 ffmpeg -hide_banner -nostdin -i out/acceptance/composition-r560-received.ts -map 0:a:0 -af silencedetect=n=-60dB:d=1 -f null NUL，静音从 119.578163 秒持续至 137.789229 秒，随后恢复。第二代音频序号 1740 的滤后相位为 9070 ns。CLI 平均进程 CPU 为 61.04% 单核当量、2.77% 整机，最高工作集 309264384 字节，退出时 payload 计数归零，pressureFailures=1。

## 失败帧

Windows 视频 AU 5381 首次成功送编码器的调用区间为 2977108933000–2977241426600 steady ns，历时 132.493600 ms。返回至取到同 token 的编码包仅 27.3 µs。调度器首次观察该帧时比调度期限迟 69.585499 ms；复用就绪时迟 70.523299 ms，报 MPEG-TS access unit has no transport service window。调用区间覆盖线程可能未运行的时间，不能将 132 ms 全计为硬件编码时间。

Windows 重现了视频未及时进入复用器。与 [rk555](realtime-composition-rk555-validation.md) 的同类出口错误对照，rk555 的帧已经编码并适配，而后等待复用 68.271 ms；本轮 Windows 帧在调度器首次观察时已经超期。与 [rk558](realtime-composition-rk558-validation.md) 对照，Windows 最后完成批次只有一个包（130935），服务 36480 ns、起发迟到 478776 ns、提交区间 78500 ns，无法据此估计 RKMPP 连续 33 包的累计时间。两平台都存在出口时限失败，当前证据支持按失败帧区分上游编码调用、复用等待和发送积累。完整两轮未通过。
