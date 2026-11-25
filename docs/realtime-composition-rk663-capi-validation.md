# RK663 四源 H.264/HEVC RTP 至 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP 的 C 接口复验

dce24bbd 保留实际复制操作的校验，完整覆盖时省略未使用黑底的逐帧能力检查。目标 Release 增量构建退出 0。按 [RK662 实际命令](realtime-composition-rk662-capi-validation.md) 改轮号，示例 SHA-256 为 52d90aeafd6a108e44e257dff8595b408acafce823cb24cfefc0adddb3eefcfd。目标执行 setsid nohup bash run.sh，示例 ./example 192.168.130.229 192.168.96.122 --maximum-wire-residence-ms=100 42024。启动器 1272329、源 1272332/1272333、示例 1272334、监控 1272336、Windows 源 38500/11760、VLC 33880。

VLC 原生 3840×2160 快照第 301、601 帧的四格亮度标准差为 34.10/34.11/37.22/34.10、27.31/27.31/31.33/27.21。ffprobe -v error -show_entries stream=codec_name,width,height,sample_rate,channels:format=duration -of compact out/acceptance/composition-rk663-received.ts 得到 41.642133 秒 H.264 3840×2160、AAC 44100 Hz 双声道。ffmpeg -hide_banner -nostdin -i out/acceptance/composition-rk663-received.ts -map 0:a:0 -af volumedetect -f null NUL 得到均值 -17.5 dB。画布观测 black_count=0、tile_count=4。

失败视频 AU 1261，348674 编码字节。帧创建至编码出队 0.284963 ms，出队至成功送帧开始 0.074085 ms，送帧调用墙钟 17.872482 ms。复用就绪比 emit 早 10.537941 ms。三个前缀发布至协议提交累计 107.459859 ms，最长 44.532080 ms；提交至复用恢复累计 0.390548 ms。末个记录批次 85 报，计划服务 18.441600 ms，起发迟到累计 6.729027 ms、提交区间累计 4.132410 ms。剩余 20868 TS 字节、16 报需要 3.441280 ms，加控制预留 0.015360 ms，准入缺口 2.735806 ms。

示例自行退出 1，末次 worker_errors=1、rss_bytes=53260288、cpu_machine_percent=21.766、filtered_phase_ns=0。目标两源清理退出 255，VLC 经 RC quit。此轮验证有画面和非静音音频，未到达失源或重入；不能以不同运行的持续时长定量归因于校验优化。
