# 摄像机实时输出时序修复

## 失败边界

在 bfe755c0 的 .232 摄像机实测中，360p、720p 发送网卡分别出现 21.303 秒和 10.361 秒的视频 PES 空洞。同期 CLI 输入分别收到 426 和 208 个不同视频时间戳，输入序号连续。360p 的 2401 条可关联迟到日志中，2399 条在调度单元创建时已经超期。720p 发送端重组 TS 离线解码的最大帧 PTS 间隔为 10.467 秒。复验以发送端新视频帧为准，同时测直连 RTSP 作对照。

## 实现边界

当前视频调度器将首个 DTS 锚定到主时钟，后续使用固定偏移。规划器计算激活提前量时包含协议准备和传输时间，未单独计入直播输入和处理链路的时延变化。调度器、TS 适配器以及 PCR 时钟必须使用一致的主时钟映射。已发布数据的截止时间、字节上限和缺参考帧的保护必须保持有效。单纯修改复用器的超期判断会使 PCR、PTS 和发送计划失配。

GStreamer 的直播时延模型将源及处理时延计入同步点，要求在可缓冲范围内补偿，并在时延改变时重新计算。实现需明确观测点、补偿上界以及重新估计的触发条件，避免把出口堵塞解释为源时钟漂移。[GStreamer latency design](https://gstreamer.freedesktop.org/documentation/additional/design/latency.html)

## 验证

先复验发布构建同规格的 360p、720p 摄像机输出，保留发送前超期、缺参考帧、实际发送截止、输入帧与出口 PES 同窗计数。接收端解码结果单独报告，再验证共享 Windows 链路。1080p 尚无基线。当前阶段完成失败边界和源码核对，修复尚未通过验收。

## 2026-12-10 编码交付与调度分界

在 .232 使用 e88f193c 与发布包的 FFmpeg/RKMPP 动态库。诊断 CLI SHA256 为 4aa927604f4cb28123e23789ddcc3ab887e51439632a30c9329b30d1a68052eb。两次运行各发流 120 秒，纯视频，无 A/V 漂移指标。

```bash
LD_LIBRARY_PATH=/home/tang/test/lib "$r/media_transcode_realtime_video_cli" \
  --media-id camera232-360 --input-type rtp --video-rtp-url rtp://192.168.110.232:61884 \
  --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 \
  --open-timeout-ms 600000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 \
  --video-codec h264 --width 640 --height 360 --fps 30 --rc cbr --bitrate 6000 --gop 60 --no-audio \
  --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42990 \
  --egress-capacity-bps 50000000 --sdp "$r/out.sdp"
```

- 目录 $r 为 /tmp/mt-camera-e88f193c.snhX6GqU。PID 2782168 的日志有 856 条超期记录，单源链路未携带编码观测字段。
- PID 2795229 同命令增加 MT_ENCODER_TRACE=$r/encode.txt 和 LD_PRELOAD=$r/probe.so。临时探针在成功返回 avcodec_receive_packet 时读取 CLOCK_MONOTONIC、PTS、DTS 和编码上下文指针，未修改依赖。以调度序号从 1 开始对应实际编码输出顺序。全部 1240 个超期样本的 dispatch 减去相对首 DTS 的时长均为 389023816 ns，配对后没有一次调度时间早于编码交付。
- 2408 个编码包覆盖 120.307 秒，1240 个超期样本中 1235 个在编码交付时已错过调度期限。超期样本的编码交付相对期限中位数为晚 77.848 ms，交付至调度创建中位数 0.240 ms、最大 2.137 ms。连续 25 秒在 lo:61884 被动观测 500 个视频 RTP 帧结束标记，到达时间减 RTP 媒体时间的峰峰差为 337.799 ms。该值描述输入抖动，不能直接用作固定提前量。
- 目标为 30 fps，实际编码时间戳跨度为 3602 个 1/30 秒刻度，其中相邻编码包间隔为 1 和 2 刻度的分别有 1299、1095 次。不能按固定 30 fps 帧数推算截止时间。
- 第二轮 20 秒间隔采样中进程 CPU 为单核的 13.7%–15.5%，RSS 28252–28504 KiB。停源后清理 CLI，日志 end_reason=caller_stop，两次 PID 均核实已退出。本轮属于缺陷诊断，不构成修复验收。

Windows 候选 a1bd4c75 于 2026-12-10 完成 VS2026 Release 全量构建。以摄像机 RTSP/TCP 经 FFmpeg 原码流转发至 127.0.0.1:61884，CLI 选择 cuda-nvenc 360p 后在图构建阶段报错 Invalid VideoOnly runtime graph shape: scheduler option cardinality。新增内部调度选项后原有数量断言仍为 18，修正为 19 并保留每项值的独立校验。本次无出流，提前结束；CLI PID 5116、转发 PID 37064、采集 PID 34848。

## 发布版 CLI 与 C 库同参数对照（2026-12-10）

.232 发布包 bfe755c0 的 bin/realtime_beta_c 和 bin/media_transcode_realtime_video_cli 均通过包内 SHA256SUMS 核验。摄像机原生 H.264 720p，同一流 ID、SSRC 5、PT 96、时钟 90000；两轮顺序各发流 120 秒，出口 wlan0 使用相同内核端口过滤并离线解码。两次是不同的直播时段。

    /home/tang/test/bin/realtime_beta_c camera-c-360 192.168.110.232 61890 h264 96 90000 192.168.96.122 43004 h264 640 360 30 1 60 cbr 6000000 50000000
    /home/tang/test/bin/media_transcode_realtime_video_cli --media-id camera-c-360 --input-type rtp --video-rtp-url rtp://192.168.110.232:61890 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 10000 --first-output-timeout-ms 30000 --poll-interval-ms 100 --video-codec h264 --width 640 --height 360 --fps 30 --rc cbr --bitrate 6000 --gop 60 --no-audio --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 43004 --egress-capacity-bps 50000000 --sdp out.sdp

| 指标 | 发布包 C 示例 | 发布包 CLI |
|---|---:|---:|
| 进程 PID / 捕获 PID | 2984294 / 2984292 | 2998840 / 2998838 |
| 可解码 640×360 帧 | 1079 | 1259 |
| 出口首尾视频 PES 间隔（秒） | 120.026 | 112.167 |
| 最长无新视频 PES（秒） | 16.779 | 2.567 |
| 超过 500 ms 次数 | 17 | 38 |
| 复用输入超期单元 | 1572 | 238 |
| 最长空洞期间的复用输入超期单元 | 462 | 0 |
| 内核采集丢包 | 0 | 0 |
| 出口 RTP 序号断点 | 25 | 7 |

两者在持续供源期间均存活，每个 20 秒区间均有新视频，停源后由本轮控制请求停止。两者都出现秒级发送空洞。C 示例最长空洞期间仍有编码单元到达复用器；CLI 的最长空洞缺少同一原因的证据。样本不足以排名两个入口的稳定性。此前 C 示例回环路由的两次零帧是启动规划失败，分别报缺线路时延预算与显式 100 ms 超 SO_SNDBUF 能力，不能与无线出口比较。该组验证结束后已删除远端录制、抓包诊断和临时程序目录。

## 待修复：共享 planner 的回环自动发送预算

发布版 bfe755c0 的 C 示例在 .232 使用同一摄像机和 360p 编码参数、省略最大线路驻留时间。仅切换输出目的地址，在 MediaRealtimeTransportTimingPlanner::plan 入口读取到以下纳秒值：

| 出口 | targetResidence | maximumResidence | maximumReleaseJitter |
|---|---:|---:|---:|
| lo，MTU 65536 | 27237010 | 27237010 | 33273189 |
| wlan0，MTU 1500 | 27190628 | 27190628 | 668089 |

回环自动预算违反 maximumReleaseJitter < maximumResidence，启动规划失败。两项依据字符串均非空。显式指定 100 ms 会进入 Linux SO_SNDBUF 容量校验并失败。修复范围包括协议实际数据报上界、自动预算一致性与可定位的错误信息。验收要求使用发布包 C 示例对应的真实调用路径、省略驻留参数，在回环与无线出口分别验证 H.264 640×360 实际出帧，保留显式部署约束和发送队列硬上限。此项独立于无线发送空洞，当前状态为已复现、待修复。

## 候选 b20b118e 的剩余无线出口空洞

同一 .232 摄像机、上文 360p CLI 参数和 wlan0 出口。第一轮 PID 3018974、采集 PID 3018972，120 秒内编码 3369 个包，出口解码 2356 帧。最长空洞 3.142 秒，同期编码器实际交付 62 个包、收到 53 个不同输入时间戳，输入 RTP 序号连续，内核抓包丢包为零。发送器另有 187 个未提交数据报过期。
第二轮 PID 3035721、采集 PID 3035691，出口 3029 个视频 PES；最长 2.034 秒（42 个输入帧时间戳）。同段 edge=17 的队列容量为 3，15:59:05.458 满队列拒收，15:59:07.527 恢复。前八大空洞的前后各 500 ms 范围内均有 fanout.pressure 和 fanout.recovered；整轮复用器收到 3030 个 AU，过期和缺参考拒收均为零，抓包丢包为零。源码会在该分支拒收编码包后等待下一独立随机接入帧。这是修正首帧时间映射后仍会放大短暂压力的另一处机制。测试已停源，两轮均清理临时文件，不能据此宣布出流连续性通过。

### RKMPP 回环自动预算与输出连续性（2026-12-10）

在 .232 使用 9e25b26c 的发布示例源码和静态库，加载 /home/tang/test/lib 依赖。摄像机 H.264 720p RTP 输入，回环 MPEG-TS/RTP 输出 H.264 640×360、30 fps、CBR 6 Mbps、GOP 60。实际命令：

```sh
/tmp/mt-camera-9e25b26c.r04uJrnl/realtime_beta_c camera-c-360 192.168.110.232 61888 h264 96 90000 127.0.0.1 43002 h264 640 360 30 1 60 cbr 6000000 50000000
```

自动预算通过启动校验。接收跨度 120.133 秒，解码 2578 帧，解码错误 0，接收 RTP 序号断点 0。超过 500 ms 的空洞有 18 个，最长 2.167 秒，连续性验收失败。16:16:08.438 edge=17 满载，16:16:10.512 恢复，同段接收停顿 2.100 秒；edge=11 首次满载在 16:16:12.680。该停顿在本机回环即可复现。停止源接口返回 0，示例最终状态 4，临时接收目录清理后为空。

### Windows Release 摄像机发送侧对照（2026-12-10）

9e25b26c，Windows 本地回环，原生 H.264 720p 摄像机。首次 CLI 因进程未找到 DLL 退出（-1073741515）；重试使用 D:/mabs/local64/bin-video 和 D:/mabs/local64/bin 作为进程 PATH 前缀。源和 CLI 实际参数如下：

```text
ffmpeg.exe -nostdin -hide_banner -rtsp_transport tcp -i rtsp://192.168.110.232:15104/rtp/34020000001320000071_34020000001320000071 -map 0:v:0 -an -t 120 -c:v copy -f rtp -payload_type 96 -rtpflags send_bye rtp://127.0.0.1:61884?pkt_size=1200
media_transcode_realtime_video_cli.exe --media-id win-camera-360 --input-type rtp --video-rtp-url rtp://127.0.0.1:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-codec h264 --width 640 --height 360 --fps 30 --rc cbr --bitrate 6000 --gop 60 --no-audio --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 42990 --egress-capacity-bps 50000000 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/win-camera-9e25-dec10.sdp
```

源发送 2406 帧；抓包先于重试启动，有效出口覆盖 108.752 秒，2742 个视频 PES 起点，12 次间隔超过 500 ms。最长 2.000 秒，同时收到 41 个输入 RTP 帧尾标记，两端均无 RTP 序号断点，dumpcap 丢包 0/50414。16:21:29.810 编码输出 edge=16 满载（5/5）；出口停顿自 16:21:29.966 开始，队列在 16:21:31.795 恢复。与 RKMPP 在满队列后等待随机接入的现象一致。此轮仅作故障复现，不作为完整时长验收。

### 调度候选对照（2026-12-10）

Windows fdbfff2f 使用上一节同规格命令，CLI PID 7748，FFmpeg PID 39592，抓包 PID 29712，SDP 文件名改为 win-camera-fdbfff2f.sdp。输入 RTP 标记帧 2422 个（119.581 秒），输出视频 PES 693 个（119.093 秒），超过 500 ms 的空洞 39 次，最长 3.291 秒，同期输入帧尾 65 个。两端 RTP 序号连续，抓包 25644 个，内核丢包 0。该候选未通过发送连续性验收。

RKMPP .232 诊断版本 386c2eb3 以同一路 720p H.264 摄像机在 wlan0 输出 360p H.264、30 fps、CBR 6 Mbps、GOP 60。120 秒源得到 2843 个视频 PES，解码 2843 帧。超过 500 ms 的空洞 11 次，最长 2.43 秒。名义调度时间超过前瞻上界 19 帧，最大超出 303873256 ns。启动提前量 89413348 ns 正好等于传输提前量 62222720 ns 加协议准备提前量 27190628 ns，因此区分启动与稳态提前量在这组参数下无数值差异。

### Windows f85d06e8 无源中止（2026-12-10）

同上节 Windows 命令，SDP 文件名为 win-camera-f85d06e8.sdp。CLI 37440 已监听，抓包 36312 就绪后启动 FFmpeg 30752。摄像机 RTSP 返回 404，媒体服务两次查询均返回 code=0、rtp 流列表为空。CLI 的 30 秒打开期限届满，预检报告 matching_rtp_packets=0、matching_datagram_bytes=0、parameter_sets=none。本次没有进入转码阶段。

### Windows f85d06e8 摄像机恢复后复验（2026-12-10）

沿用上述 Windows 360p H.264 30 fps CBR 6 Mbps GOP 60 命令，进程 CLI 38496、抓包 32576、FFmpeg 33112。源输出时长 120.05 秒，输入 2408 个 RTP 帧尾，最长输入间隔 0.470 秒。出口 118.625 秒内有 3260 个视频 PES，离线解码得到 H.264 640×360 共 3260 帧，解码错误 0。捕获 57074 个包，内核丢包 0，两端 RTP 序号断点均为 0。出口仍有 5 次超过 500 ms 的空洞，最长 1.800 秒；该时间内入口收到 36 个帧尾。16:43:58.986 开始的最长空洞之前约 194 ms 出现 edge=16 压力，空洞开始后约 1.607 秒该队列恢复。连续性未通过。两次取自不同时刻的直播，不能将改善幅度完全归因于代码。

### Windows 3b62a930 恢复请求对照（2026-12-10）

沿用上述 Windows 360p H.264 30 fps CBR 6 Mbps GOP 60 命令，SDP 文件名为 win-camera-3b62a930.sdp。CLI 38720、抓包 2948、FFmpeg 4448。源时长 120.06 秒，2408 个输入 RTP 帧尾，最长输入间隔 0.322 秒。出口 118.487 秒，2516 个视频 PES；离线解码 H.264 640×360 共 2516 帧、解码错误 0，输入和出口 RTP 序号断点均为 0。两次出口间隔超过 500 ms，最长 2.267 秒，期间收到 46 个输入帧尾。编码线程在两次满载后分别经 117、55 ms 请求 I 帧；出口在各请求后 1.845、2.481 秒才观察到下一个 IDR（视频 PES 内 NAL type 5，按首包到达时间）。请求时刻不能证明该帧被编码为 IDR 或获准入队。连续性未通过。

### Windows c4ef8381 恢复帧准入对照（2026-12-10）

沿用 Windows 摄像机 360p H.264 30 fps CBR 6 Mbps GOP 60 命令，SDP 前缀为 win-camera-c4ef8381，CLI 32988、抓包 37664、FFmpeg 36396。源 120.09 秒，2400 个输入帧尾。输出 2659 个视频 PES，离线解码 2659 帧，无解码错误。出口 4 次间隔超过 500 ms，最长 2.463 秒，同期有 50 个输入帧尾。输入、出口均无 RTP 序号断点。5 次 I 帧请求均没有相同 PTS 的恢复 IDR 准入记录；下一次线上 IDR 距请求分别为 1.867、0.498、1.264、1.492、2.650 秒。另有一个 PTS 1197600 的 IDR 在 5/5 队列满时被拒收。连续性未通过。

纯视频链路的 encoder open contract 未启用 forced-idr。Windows FFmpeg nvenc.c 在强制 I 帧时依据该选项分别使用 FORCEINTRA 或 FORCEIDR。已有 adapter 可在打开和预检时设置并读回 forced-idr。7b3ce4db 把实时纯视频纳入同一契约；实际输出仍按 NAL 判定。

### RKMPP 无线摄像机交叉对照中止（2026-12-11）

f85d06e8，.232 wlan0，摄像机 RTP 61884 转 MPEG-TS/RTP 42990，30 fps、CBR 6 Mbps、GOP 60。360p H.264 和 HEVC 分别出现 3 和 15 次超过 500 ms 的间隔，最长 2.091 秒和 2.220 秒，均有解码错误。720p H.264 最长 0.348 秒，但解码报告宏块错误。720p HEVC 进入测试后本机监测会话中断，远端进程 3374069 继续运行，134 秒采样内视频 PES 3735 个，最长间隔 1.700 秒，有 2 次超过 500 ms，抓包丢包 0。次日发现时进程已运行超过 16 小时，RSS 31356 KiB；该点值无法证明连续出流或长期内存稳定。已用原 SSRC 3 停止本轮源，接口返回 0。以上均不计通过。后续测试由板上进程负责到时停源和清理。

### Windows 7b3ce4db 和 RKMPP 无线首次复验（2026-12-11）

Windows 沿用同一摄像机、360p H.264 30 fps CBR 6 Mbps GOP 60 命令，前缀 win-camera-7b3ce4db，CLI 35396、抓包 35164、转发 11808。源发出 2449 帧，媒体时长 120.05 秒。出口 120.506 秒内有 2400 个 PES，解码 H.264 640×360 共 2400 帧，错误 0。最长间隔 0.547 秒，同期有 11 个输入帧尾；仅此一处超过 500 ms。两端 RTP 序号断点 0，抓包 46509、内核丢包 0。此次没有 fanout.pressure 或恢复请求，不能据此确认 NVENC 的强制 IDR。帧率节点记录 2107 次 skip_missing_interval，输入 RTSP 报告 20.67 tbr，输出参数为 30 fps。需要验证正常输入间隔抖动是否被判为断流。

同版 .232 wlan0 输出 360p H.264，首次 120 秒样本最长视频 PES 间隔 0.189 秒。请求 PTS 358172 在下一毫秒按相同 PTS 的 IDR 入队，队列占用 1/3。解码 2906 帧并有 14 行解码错误，抓包内核报告 156982 包中丢失 94 包，无法凭此录制归因码流损坏；该组需以无抓包丢失的样本重验。


### 摄像机帧间抖动修复复验（2026-12-11）

Windows 55214ae4 沿用上文 360p H.264 命令，文件前缀 win-camera-55214ae4。CLI、dumpcap、FFmpeg PID 分别为 15956、35284、17924。FFmpeg 输入 2405 帧，媒体时长 120.07 秒。输出 3364 帧，640×360 H.264 解码错误 0。抓包 58114 包，内核丢包及输入、输出 RTP 序号断点均为 0。输出跨度 118.509 秒，最长间隔 0.522 秒，期间有 12 个输入帧尾。输入自身最长间隔 0.642 秒。skip_missing_interval 10 次，fanout.pressure 49 次，recovery_idr 50 条；其中请求 PTS 255174 并在 2 ms 后按相同 PTS 接纳 IDR。停源后按 PID 清理仍在等待的 CLI。本轮约 28.4 fps，未通过持续 30 fps 验收。

RKMPP 7b3ce4db 无线旧版基线，同一摄像头 720p H.264，逐项 RTP 转 MPEG-TS/RTP，30 fps CBR 6000 kbps，GOP 60。每项发流 120 秒。下表依次报告出口视频 PES 数、最长出口间隔、该间隔内输入帧尾数、出口 RTP 序号断点、离线解码错误行数、抓包内核丢包。

| 输出 | PES | 最长间隔 ms | 输入帧尾 | 出口断点 | 解码错误 | 抓包丢包 |
|---|---:|---:|---:|---:|---:|---:|
| 360p H.264 | 2906 | 189 | 5 | 14 | 14 | 94 |
| 360p HEVC | 3360 | 170 | 3 | 4 | 0 | 2 |
| 720p H.264 | 2846 | 333 | 8 | 4 | 5 | 0 |
| 720p HEVC | 2957 | 314 | 7 | 0 | 0 | 0 |
| 1080p H.264 | 3089 | 542 | 10 | 2 | 2 | 0 |
| 1080p HEVC | 2802 | 574 | 12 | 6 | 1 | 0 |

两个 1080p 样本均在输入序号连续且内核抓包无丢失时出现出口断点。上述均为诊断样本。各项实际 CLI 命令和 PID 如下。

- 360-h264 CLI PID 4072704，抓包 PID 4072703，命令 `/tmp/mt-camera-7b3ce4db.wMlXGUVZ/cli --media-id camera232-360-h264 --input-type rtp --video-rtp-url rtp://192.168.110.232:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-codec h264 --width 640 --height 360 --fps 30 --rc cbr --bitrate 6000 --gop 60 --no-audio --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42990 --egress-capacity-bps 50000000 --sdp /tmp/mt-camera-7b3ce4db.wMlXGUVZ/out.sdp`

- 360-hevc CLI PID 4085434，抓包 PID 4085432，命令 `/tmp/mt-camera-7b3ce4db.wMlXGUVZ/cli --media-id camera232-360-hevc --input-type rtp --video-rtp-url rtp://192.168.110.232:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-codec hevc --width 640 --height 360 --fps 30 --rc cbr --bitrate 6000 --gop 60 --no-audio --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42990 --egress-capacity-bps 50000000 --sdp /tmp/mt-camera-7b3ce4db.wMlXGUVZ/out.sdp`

- 720-h264 CLI PID 4098695，抓包 PID 4098694，命令 `/tmp/mt-camera-7b3ce4db.wMlXGUVZ/cli --media-id camera232-720-h264 --input-type rtp --video-rtp-url rtp://192.168.110.232:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc cbr --bitrate 6000 --gop 60 --no-audio --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42990 --egress-capacity-bps 50000000 --sdp /tmp/mt-camera-7b3ce4db.wMlXGUVZ/out.sdp`

- 720-hevc CLI PID 4111803，抓包 PID 4111802，命令 `/tmp/mt-camera-7b3ce4db.wMlXGUVZ/cli --media-id camera232-720-hevc --input-type rtp --video-rtp-url rtp://192.168.110.232:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-codec hevc --width 1280 --height 720 --fps 30 --rc cbr --bitrate 6000 --gop 60 --no-audio --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42990 --egress-capacity-bps 50000000 --sdp /tmp/mt-camera-7b3ce4db.wMlXGUVZ/out.sdp`

- 1080-h264 CLI PID 4126235，抓包 PID 4126234，命令 `/tmp/mt-camera-7b3ce4db.wMlXGUVZ/cli --media-id camera232-1080-h264 --input-type rtp --video-rtp-url rtp://192.168.110.232:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-codec h264 --width 1920 --height 1080 --fps 30 --rc cbr --bitrate 6000 --gop 60 --no-audio --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42990 --egress-capacity-bps 50000000 --sdp /tmp/mt-camera-7b3ce4db.wMlXGUVZ/out.sdp`

- 1080-hevc CLI PID 4140669，抓包 PID 4140668，命令 `/tmp/mt-camera-7b3ce4db.wMlXGUVZ/cli --media-id camera232-1080-hevc --input-type rtp --video-rtp-url rtp://192.168.110.232:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-codec hevc --width 1920 --height 1080 --fps 30 --rc cbr --bitrate 6000 --gop 60 --no-audio --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42990 --egress-capacity-bps 50000000 --sdp /tmp/mt-camera-7b3ce4db.wMlXGUVZ/out.sdp`


### 无线出口 RTP 序号断点归因（2026-12-11）

55214ae4，.232 wlan0，同一摄像头 RTP H.264 720p 输入，MPEG-TS/RTP H.264 640×360、30 fps、CBR 6000 kbps、GOP 60 输出。使用上一节 360p H.264 的板端命令，新测试目录 /tmp/mt-camera-55214ae4.UbfJ32FV，显式对齐 --poll-interval-ms 100 --progress-timeout-ms 10000 --first-output-timeout-ms 30000。输入 RTP 无序号断点，内核抓包 89156 包、丢失 0。出口 11 处向前跳号，共缺 216 个序号；发送器同时记录 216 个过期未提交数据报，超期后已提交数为 0。该样本能在发送进程内解释全部缺号。发送器 52 次 would_block，52 次等待可写，11 次取消 pacing 预约。不能把所有过期逐个归因于套接字暂不可写。

出口 120.262 秒内 3404 个视频 PES，约 28.3 fps，最长间隔 152 ms。可解码 3404 帧，解码错误 11 行。编码输出队列 58 次压力及 58 次 IDR 恢复，源帧率节点跳过 10 次间隔。尚未通过连续性验收。


### RKMPP 无线六组发送前过期对照（2026-12-11）

55214ae4，.232 wlan0，摄像头原生 720p H.264，逐项 RTP 转 MPEG-TS/RTP，30 fps、CBR 6000 kbps、GOP 60，每组单独发流 120 秒。六组均无输入 RTP 序号断点，抓包内核丢包均为 0。出口缺号按逐次向前跳变的序号差减一求和。编码输出队列出现压力后均恢复接纳 IDR。

| 输出 | PES / 秒数 | 最大间隔 ms | 间隔内输入时间戳数 | 出口断点 / 缺号 | 发送前过期 | 套接字暂不可写 | 解码错误行 |
|---|---:|---:|---:|---:|---:|---:|---:|
| 360p H.264 | 3404 / 120.262 | 152 | 4 | 11 / 216 | 216 | 52 | 11 |
| 360p HEVC | 3238 / 120.288 | 1437 | 16 | 15 / 359 | 359 | 63 | 3 |
| 720p H.264 | 3479 / 120.217 | 303 | 5 | 6 / 110 | 110 | 43 | 8 |
| 720p HEVC | 3527 / 120.186 | 247 | 7 | 8 / 86 | 86 | 43 | 1 |
| 1080p H.264 | 3509 / 120.732 | 652 | 11 | 6 / 100 | 100 | 58 | 6 |
| 1080p HEVC | 3510 / 120.689 | 500 | 9 | 4 / 37 | 37 | 41 | 1 |

六组共缺 908 个序号，与发送器 908 个过期未提交的数据报对应。1080p H.264 的 CLI PID 74355 在 25 秒内采样 2199 次，RTP 本地端口 52200 的内核发送队列最高 144384 字节，CLI 读回有效 SO_SNDBUF 为 142848 字节。该采样确认期间曾饱和；尚无逐次过期与内核队列的时间对齐证据。六组均不计验收通过。

- 360-h264 CLI PID 19207，抓包 PID 19206，命令 `/tmp/mt-camera-55214ae4.UbfJ32FV/cli --media-id camera232-360-h264 --input-type rtp --video-rtp-url rtp://192.168.110.232:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --poll-interval-ms 100 --progress-timeout-ms 10000 --first-output-timeout-ms 30000 --video-codec h264 --width 640 --height 360 --fps 30 --rc cbr --bitrate 6000 --gop 60 --no-audio --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42990 --egress-capacity-bps 50000000 --sdp /tmp/mt-camera-55214ae4.UbfJ32FV/out.sdp`

- 360-hevc CLI PID 32591，抓包 PID 32590，命令 `/tmp/mt-camera-55214ae4.UbfJ32FV/cli --media-id camera232-360-hevc --input-type rtp --video-rtp-url rtp://192.168.110.232:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --poll-interval-ms 100 --progress-timeout-ms 10000 --first-output-timeout-ms 30000 --video-codec hevc --width 640 --height 360 --fps 30 --rc cbr --bitrate 6000 --gop 60 --no-audio --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42990 --egress-capacity-bps 50000000 --sdp /tmp/mt-camera-55214ae4.UbfJ32FV/out.sdp`

- 720-h264 CLI PID 45948，抓包 PID 45947，命令 `/tmp/mt-camera-55214ae4.UbfJ32FV/cli --media-id camera232-720-h264 --input-type rtp --video-rtp-url rtp://192.168.110.232:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --poll-interval-ms 100 --progress-timeout-ms 10000 --first-output-timeout-ms 30000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc cbr --bitrate 6000 --gop 60 --no-audio --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42990 --egress-capacity-bps 50000000 --sdp /tmp/mt-camera-55214ae4.UbfJ32FV/out.sdp`

- 720-hevc CLI PID 59382，抓包 PID 59381，命令 `/tmp/mt-camera-55214ae4.UbfJ32FV/cli --media-id camera232-720-hevc --input-type rtp --video-rtp-url rtp://192.168.110.232:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --poll-interval-ms 100 --progress-timeout-ms 10000 --first-output-timeout-ms 30000 --video-codec hevc --width 1280 --height 720 --fps 30 --rc cbr --bitrate 6000 --gop 60 --no-audio --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42990 --egress-capacity-bps 50000000 --sdp /tmp/mt-camera-55214ae4.UbfJ32FV/out.sdp`

- 1080-h264 CLI PID 74355，抓包 PID 74354，命令 `/tmp/mt-camera-55214ae4.UbfJ32FV/cli --media-id camera232-1080-h264 --input-type rtp --video-rtp-url rtp://192.168.110.232:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --poll-interval-ms 100 --progress-timeout-ms 10000 --first-output-timeout-ms 30000 --video-codec h264 --width 1920 --height 1080 --fps 30 --rc cbr --bitrate 6000 --gop 60 --no-audio --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42990 --egress-capacity-bps 50000000 --sdp /tmp/mt-camera-55214ae4.UbfJ32FV/out.sdp`

- 1080-hevc CLI PID 89708，抓包 PID 89707，命令 `/tmp/mt-camera-55214ae4.UbfJ32FV/cli --media-id camera232-1080-hevc --input-type rtp --video-rtp-url rtp://192.168.110.232:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --poll-interval-ms 100 --progress-timeout-ms 10000 --first-output-timeout-ms 30000 --video-codec hevc --width 1920 --height 1080 --fps 30 --rc cbr --bitrate 6000 --gop 60 --no-audio --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42990 --egress-capacity-bps 50000000 --sdp /tmp/mt-camera-55214ae4.UbfJ32FV/out.sdp`


### 有线同规格首次对照（2026-12-11）

55214ae4，摄像头原生 H.264 720p，SSRC 8 从 .232 发往 .229 的 61886，CLI 1718608，抓包 1718606。沿用上述相同的 360p H.264 30 fps CBR 6 Mbps GOP 60 CLI 参数，输入地址改为 192.168.130.229:61886，出口为 eth0 至 192.168.96.122:42992。CLI 路径 /home/tang/mt-camera-55214ae4/build/media_transcode_realtime_video_cli。在 119.946 秒出口样本中解码 3363 帧，解码错误 0，最长 PES 间隔 149 ms，同期 3 个不同的输入时间戳。抓包 64193 包，内核丢包 0。按展开的序号去重，输入 RTP 共 10315 个不同包，10 个乱序、0 缺失；出口 RTP 共 53878 个不同包，0 重复、0 乱序、0 缺失。

发送器 would_block、可写等待和过期未提交均为 0；编码分支仍出现 74 次 fanout.pressure、74 次恢复。对应无线样本有 52 次 would_block、216 个发送前过期、58 次编码分支压力。有线样本证明这类编码队列压力在无发送超期时仍可复现。实得约 28.0 fps，未通过持续 30 fps 验收。


### 有线 1080p H.264 的长帧间隔与摄像头时间戳（2026-12-11）

55214ae4，.229 eth0，CLI 1777881、抓包 1777880，摄像头 H.264 720p 至 H.264 1920×1080、30 fps、CBR 6 Mbps、GOP 60，端口与有线首组相同。编码分支压力 0，发送器暂不可写及过期未提交均为 0。按出口 PES 起点的实际抓包时间排序，分别对照输出 PTS、期间 UDP 发送，以及从间隔前 1 秒至间隔后 0.2 秒内不同输入 RTP 时间戳间的最大跳变。表中单位均为毫秒。

| 出口帧间隔 | 输出 PTS 增量 | 窗口内最大输入 RTP 时间戳跳变 | 期间最大 UDP 包间隔 |
|---:|---:|---:|---:|
| 500 | 500 | 509 | 67 |
| 434 | 433 | 398 | 67 |
| 426 | 467 | 439 | 67 |
| 400 | 400 | 391 | 71 |

四次间隔开始前 62–178 ms，帧率节点均报告 skip_missing_interval。输入 RTP 时间戳跳变的幅度与帧率节点相邻 PTS 的差值分别对应。即使这些出口间隔内仍可收到后续输入帧，本组也有证据表明源时间线的空洞被保留到了出口。另一次 273 ms 间隔附近，输入时间戳最大跳变仅 52 ms，但发生了输入乱序等待到期；不归入前四项。本结果仅限此次有线样本。


### RKMPP 有线六组与无线对照（2026-12-11）

55214ae4，摄像头原生 H.264 720p RTP 至 MPEG-TS/RTP，逐组发流 120 秒，输出 30 fps、CBR 6000 kbps、GOP 60。六组有线出口均为 0 个缺失 RTP 序号、0 个过期未提交数据报、0 次套接字暂不可写、0 行解码错误，抓包内核丢包均为 0。输入缺包按展开序号的唯一个数核验，已排除乱序影响。

| 有线输出 | PES / 出口跨度秒 | 最大帧间隔 ms | 最大间隔内输入时间戳数 | 输入缺包 / 乱序 | 编码队列满载 | 同规格无线发送前过期 |
|---|---:|---:|---:|---:|---:|---:|
| 360p H.264 | 3363 / 119.946 | 149 | 3 | 0 / 10 | 74 | 216 |
| 360p HEVC | 3316 / 119.500 | 196 | 5 | 0 / 19 | 91 | 359 |
| 720p H.264 | 3507 / 119.664 | 315 | 6 | 0 / 18 | 2 | 110 |
| 720p HEVC | 3512 / 119.980 | 467 | 10 | 4 / 15 | 5 | 86 |
| 1080p H.264 | 3502 / 120.117 | 500 | 10 | 1 / 15 | 0 | 100 |
| 1080p HEVC | 3482 / 119.607 | 500 | 10 | 0 / 18 | 8 | 37 |

1080p HEVC 最长帧间隔 500 ms 的输出 PTS 增量也是 500 ms，期间仍有 28 个出口 UDP 包，最长包间隔 67 ms；同一窗口附近输入时间戳最大跳变 498 ms。有线与无线使用不同设备、路由和直播时段，差异不能仅归因于物理网卡。六组有线只证明发送完整性，不能据此判定画面连续性全部通过。

- 360-h264 CLI PID 1718608，抓包 PID 1718606，命令 `/home/tang/mt-camera-55214ae4/build/media_transcode_realtime_video_cli --media-id camera229-360-h264 --input-type rtp --video-rtp-url rtp://192.168.130.229:61886 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --poll-interval-ms 100 --progress-timeout-ms 10000 --first-output-timeout-ms 30000 --video-codec h264 --width 640 --height 360 --fps 30 --rc cbr --bitrate 6000 --gop 60 --no-audio --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42992 --egress-capacity-bps 50000000 --sdp /tmp/mt-wired-55214ae4.RmDTEBip/out.sdp`

- 360-hevc CLI PID 1731326，抓包 PID 1731324，命令 `/home/tang/mt-camera-55214ae4/build/media_transcode_realtime_video_cli --media-id camera229-360-hevc --input-type rtp --video-rtp-url rtp://192.168.130.229:61886 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --poll-interval-ms 100 --progress-timeout-ms 10000 --first-output-timeout-ms 30000 --video-codec hevc --width 640 --height 360 --fps 30 --rc cbr --bitrate 6000 --gop 60 --no-audio --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42992 --egress-capacity-bps 50000000 --sdp /tmp/mt-wired-55214ae4.RmDTEBip/out.sdp`

- 720-h264 CLI PID 1750835，抓包 PID 1750834，命令 `/home/tang/mt-camera-55214ae4/build/media_transcode_realtime_video_cli --media-id camera229-720-h264 --input-type rtp --video-rtp-url rtp://192.168.130.229:61886 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --poll-interval-ms 100 --progress-timeout-ms 10000 --first-output-timeout-ms 30000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc cbr --bitrate 6000 --gop 60 --no-audio --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42992 --egress-capacity-bps 50000000 --sdp /tmp/mt-wired-55214ae4.RmDTEBip/out.sdp`

- 720-hevc CLI PID 1764041，抓包 PID 1764040，命令 `/home/tang/mt-camera-55214ae4/build/media_transcode_realtime_video_cli --media-id camera229-720-hevc --input-type rtp --video-rtp-url rtp://192.168.130.229:61886 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --poll-interval-ms 100 --progress-timeout-ms 10000 --first-output-timeout-ms 30000 --video-codec hevc --width 1280 --height 720 --fps 30 --rc cbr --bitrate 6000 --gop 60 --no-audio --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42992 --egress-capacity-bps 50000000 --sdp /tmp/mt-wired-55214ae4.RmDTEBip/out.sdp`

- 1080-h264 CLI PID 1777881，抓包 PID 1777880，命令 `/home/tang/mt-camera-55214ae4/build/media_transcode_realtime_video_cli --media-id camera229-1080-h264 --input-type rtp --video-rtp-url rtp://192.168.130.229:61886 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --poll-interval-ms 100 --progress-timeout-ms 10000 --first-output-timeout-ms 30000 --video-codec h264 --width 1920 --height 1080 --fps 30 --rc cbr --bitrate 6000 --gop 60 --no-audio --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42992 --egress-capacity-bps 50000000 --sdp /tmp/mt-wired-55214ae4.RmDTEBip/out.sdp`

- 1080-hevc CLI PID 1791822，抓包 PID 1791821，命令 `/home/tang/mt-camera-55214ae4/build/media_transcode_realtime_video_cli --media-id camera229-1080-hevc --input-type rtp --video-rtp-url rtp://192.168.130.229:61886 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --poll-interval-ms 100 --progress-timeout-ms 10000 --first-output-timeout-ms 30000 --video-codec hevc --width 1920 --height 1080 --fps 30 --rc cbr --bitrate 6000 --gop 60 --no-audio --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42992 --egress-capacity-bps 50000000 --sdp /tmp/mt-wired-55214ae4.RmDTEBip/out.sdp`


### 同版 CLI 与 C 示例无线出口对照（2026-12-11）

55214ae4，.232，复用发布包的 C 示例源码，链接本提交 SDK；两程序均加载 /home/tang/test/lib。摄像头 H.264 720p RTP 61884 输入，.122:42990 无线出口，H.264 640×360、30 fps、CBR 6000000 bps、GOP 60、50 Mbps 出口容量、自动线路驻留预算。CLI 显式对齐 C 固定 profile 的启动/读取/探测/监测参数。相继两轮各发流 120 秒。

| 入口 | PID / 抓包 PID | 出口跨度秒 | 解码帧 | 最长帧间隔 ms | 出口 RTP 断点 / 缺号 | 发送器过期未提交 | 解码错误行 |
|---|---|---:|---:|---:|---:|---:|---:|
| CLI | 213278 / 213277 | 120.161 | 3391 | 145 | 33 / 747 | 748 | 34 |
| C 示例 | 225987 / 225986 | 120.184 | 3378 | 182 | 18 / 398 | 398 | 19 |

双方均无输入序号断点、抓包内核丢包或供源期间进程退出，两个出口最长间隔均低于 200 ms。C 示例停源并等待后由调用方主动停止，返回 0。CLI 的过期计数比采集到的 RTP 缺号多 1，尚未定位该差异。源在不同时段，不据此对两个入口作优劣排名。

实际 C 命令为 /tmp/mt-capi-55214ae4.tI95l9k3/realtime_beta_c camera232-360-h264 192.168.110.232 61884 h264 96 90000 192.168.96.122 42990 h264 640 360 30 1 60 cbr 6000000 50000000。CLI 沿用无线矩阵 360p H.264 参数，替换同目录 cli 可执行文件和 out.sdp。


### 回环自动线路预算的 CLI / C 复验（2026-12-11）

55214ae4，.232，沿用无线 CLI / C 对照全部媒体参数及本轮程序，唯一部署变化为 127.0.0.1:42990 回环出口。两个调用方均省略线路驻留参数，都通过启动规划、在 120 秒供源期间持续出流。该用例复验了先前失败的自动预算条件。捕获使用内核接收时间戳，两个样本均无内核抓包丢失、出口 RTP 断点、发送前过期、套接字暂不可写或离线解码错误。C 停源等待后由调用方主动停止，返回 0。

| 入口 | PID | 出口跨度秒 | 解码帧 | 最大帧间隔 ms | 编码队列满载 |
|---|---:|---:|---:|---:|---:|
| CLI | 238345 | 120.125 | 3382 | 153 | 76 |
| C 示例 | 251488 | 120.246 | 3309 | 292 | 102 |

以上验证自动线路预算与真实出流；编码队列仍有压力。发送器 expired_unsubmitted_datagrams 是整个发送器的计数，包含其管理的 RTP 与 RTCP 端点；出口序号分析只涵盖 RTP。无线 CLI 样本相差 1 的具体数据报无法用现有分端点证据确认。

- cli 抓包 PID 238344，命令 `/tmp/mt-capi-55214ae4.tI95l9k3/cli --media-id camera232-360-h264 --input-type rtp --video-rtp-url rtp://192.168.110.232:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --poll-interval-ms 100 --progress-timeout-ms 10000 --first-output-timeout-ms 30000 --video-codec h264 --width 640 --height 360 --fps 30 --rc cbr --bitrate 6000 --gop 60 --no-audio --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 42990 --egress-capacity-bps 50000000 --sdp /tmp/mt-capi-55214ae4.tI95l9k3/out.sdp`

- c 抓包 PID 251487，命令 `/tmp/mt-capi-55214ae4.tI95l9k3/realtime_beta_c camera232-360-h264 192.168.110.232 61884 h264 96 90000 127.0.0.1 42990 h264 640 360 30 1 60 cbr 6000000 50000000`


### 修复前发送阶段与调度窗口测量（2026-12-11）

d74bbc0b，摄像头 H.264 720p RTP 至 H.264 640×360 MPEG-TS/RTP，30 fps、CBR 6000 kbps、GOP 60，省略线路驻留参数。Windows 沿用上述摄像头 RTSP 经 FFmpeg 转原始 RTP 的命令，显式添加 --progress-timeout-ms 10000 --first-output-timeout-ms 30000 --poll-interval-ms 100，输出前缀 win-camera-d74bbc0b。CLI / 抓包 / 源 PID 为 24012 / 35640 / 31728。FFmpeg 自然结束 0；停源等候 5 秒后 CLI 仍在等待，由专属控制台发出停止请求后正常返回 0。

Windows 出口跨度 119.055 秒，3393 帧，最大帧间隔 449 ms，期间 11 个输入帧尾。输入输出 RTP 均无序号断点，52875 个捕获包、内核丢包 0，离线解码错误 0。队列压力 49 次。发送器无过期、无套接字暂不可写。规划调度前视为 166.667 ms，最终映射有 411 次超出该范围，最大额外超出 84.780 ms。

RKMPP 无线命令沿用上一节 CLI 参数与端口，在 /tmp/mt-diag-d74bbc0b.EHhsmNh8 运行，CLI / 抓包 PID 为 280190 / 280189。出口 3334 帧，跨度 120.172 秒，最大间隔 181 ms，解码错误 35 行，77554 个捕获包、内核丢包 0。622 个发送前过期判定包括预约不可行 594、可写等待 28，其余阶段 0；暂不可写 84 次。并行 10 ms 间隔内核队列采样共 7206 次，峰值 144384 字节；其覆盖的 22 次序号跳变前 100 ms 至跳变时均观察到队列至少 142848 字节。采样器运行期间曾占约 12% 单核，结果仅作阶段诊断。无线与板端回环的规划前视均为 100 ms，分别 473 和 382 次超过范围，最多额外 95.960 与 96.965 ms。三条链路均可触发共享调度器超界，不能仅靠修改无线出口解决。

### 2026-12-11 Windows 实测，候选版 c470fdb2

沿用上节 Windows 摄像机 RTSP 转发、回环 CLI 与抓包命令，产物前缀改为 win-camera-c470fdb2。输入 H.264 720p，输出 H.264 640×360、30 fps、CBR 6000 kbps、GOP 60。CLI PID 23872，抓包 PID 17188，FFmpeg PID 34464。120 秒源正常结束，观察 5 秒后由调用方停止 CLI，退出 0。输入 2435 个 RTP 帧尾，输出 3420 个视频 PES，跨度 120.039 秒。两端序号断点均为 0，离线解码 3420 帧、错误 0。单核等效平均 CPU 17.39%，峰值工作集 178167808 字节，仅视频。

最长输出间隔 519 ms，对应 PES PTS 增量也是 519 ms。以停顿前最后一个输出 PES 到达为零点，输入端从 −6 到 +393 ms 连续 10 个帧尾的 RTP 时间戳增量均为 0，+421 ms 才推进 810 个 90 kHz 时钟刻度。转发后的输入媒体时钟已出现停滞，尚不能区分摄像机和 RTSP 转发环节贡献。另有 215 次最终调度映射超过 166.667 ms 的规划前视，最大额外超出 105.599 ms。该项仍需修复，本轮不记为完整通过。

### 2026-12-11 RKMPP wlan0，c470fdb2 发送前过期复验

沿用上述 .232 摄像机输入 61884、出口 42990 的 CLI 命令和 120 秒流程，候选 CLI 在 /tmp/mt-camera-c470fdb2.FUFW0Yqg。H.264 720p 输入分别转 H.264 和 HEVC 640×360，30 fps、CBR 6000 kbps、GOP 60。CLI / 抓包 PID 分别为 372685 / 372684 和 385604 / 385603。停源观察期内 CLI 均未自然退出，随后由调用方结束。仅视频。

| 输出 | 出口时长 / 帧数 | 最大帧间隔 | 序号断点 / 缺包 | 预约、可写等待、仲裁前、仲裁不可行四阶段过期数 | 解码错误行 |
|---|---|---|---|---|---|
| H.264 | 120.229 s / 3350 | 895 ms | 74 / 1526 | 1450、26、6、44 | 76 |
| HEVC | 120.239 s / 3362 | 153 ms | 67 / 1278 | 1210、28、10、30 | 3 |

两轮抓包内核丢包均为 0；分别经历 82 / 83 次发送暂不可写。采样首尾单核 CPU 为 18.4% 至 18.9% / 19.8% 至 19.8%，RSS 为 29080 至 29768 / 28380 至 29316 KiB。两轮缺包总数均与发送前过期数相等，常态发送速率与物理峰值分离未消除无线侧过期。另用 ffprobe 通过 TCP 读取摄像机原始 RTSP 120 秒（-show_packets -show_entries packet=pts_time），2427 个有效 PTS，相邻最大增量 687 ms，无连续相等 PTS。非同时样本，不能据此归因 Windows 的重复时间戳。

### 2026-12-11 Windows 同会话 RTSP、转发 RTP 与出口三点对时（fdc5b935）

复用前述 Windows 摄像机 H.264 720p → H.264 360p、30 fps、CBR 6000 kbps 流程。dumpcap 同时捕获回环 UDP 61884 / 42990 与 WLAN 上发往或来自 192.168.110.232 的 TCP 15104；tshark 使用 -d tcp.port==15104,rtsp 解析交织 RTP 的 marker / timestamp。CLI、抓包、源 PID 为 26992、12168、18100。120 秒源退出 0，CLI 在停源观察期后由调用方停止，退出 0。出口跨度 119.354 秒，3390 帧均可解码，输入输出 RTP 序号无缺口；发送前过期和暂不可写均为 0。

最长帧间隔 512 ms，对应输出 PES 的 PTS 增量 512 ms。以间隔前的输出帧为零点，摄像机 RTSP 从 −194 到 +513 ms 的帧尾时间戳逐帧前进约 49–50 ms；转发后的输入 RTP 从 −90 到 +407 ms 出现连续 11 个零增量。FFmpeg stream copy 日志可见非单调 DTS 被重复校正到 5943240。该次相等时间戳是在转发环节形成。共享调度仍有 411 次超过规划窗口，最大额外 83.848 ms，需独立处理。

同日 Windows RTSP 直连补充对照未进入转码。沿用上一节输出参数，将输入改为 --input-type url --input rtsp://192.168.110.232:15104/rtp/34020000001320000071_34020000001320000071 --rtsp-transport tcp --no-audio，CLI PID 32084 预检退出 1。MediaAvSyncStartupPolicyPlanner 在纯视频观察分支要求 RtpPort，返回 A/V input observation requires stream-set and positive probe/read limits。此前两次引用旧参数 --input-layout session 与 --input-type rtsp，CLI 均在参数解析退出 2。三次均无有效媒体样本。

### 2026-12-11 RKMPP 无线发送预约过期分类（fdc5b935）

沿用 c470fdb2 无线两组命令，候选 CLI 目录改为 /tmp/mt-camera-fdc5b935.hjrqYK4g。H.264 720p 摄像机分别转 H.264 / HEVC 360p，30 fps、CBR 6000 kbps；无音频。CLI / 抓包 PID 为 487969 / 487968 和 500230 / 500229。出口分别为 3372 / 3364 帧，跨度 119.975 / 120.141 秒，最大帧间隔 259 / 218 ms；序号断点 67 / 49 处，解码错误 74 / 3 行。抓包内核丢包均为 0。最后一次采样单核 CPU 19.2% / 18.9%、RSS 29524 / 29056 KiB。停源观察期内 CLI 未自行退出，按流程停止。

| 输出 | 总过期 | 其中预约过期 | 批次激活前已过期 | 激活后且同批发生过暂不可写 | 激活后且同批未见暂不可写 |
|---|---:|---:|---:|---:|---:|
| H.264 | 1453 | 1386 | 809 | 163 | 414 |
| HEVC | 835 | 784 | 441 | 186 | 157 |

两种编码的预约过期中，最早允许发送时刻晚于最迟启动时刻的计数均为 0。批次开始处理时已经过期的占比分别为 58.4% 与 56.3%。这一观测涵盖上游交付和等待前序批次，不能直接归因为编码延迟。

2026-12-11，35177701：沿用 Windows 双接口抓包命令和同一 120 秒摄像机源，H.264 720p → H.264 360p、30 fps、CBR 6000 kbps、GOP 60。CLI / 抓包 / FFmpeg PID 32560 / 11532 / 34912。源正常退出，CLI 停源观察后由调用方停止，退出 0。入口 2433 个帧尾、跨度 120.516 秒、最长 1.021 秒；出口 2353 个 PES、跨度 120.245 秒、最长 840 ms，两端无 RTP 序号断点，全部 2353 帧可解码，抓包丢包 0，发送器暂不可写和过期均为 0。帧率节点触发 skip_missing_interval 2361 次，包含相邻输入 PTS 增量 4410/4500 个 90 kHz 刻度（49/50 ms）的正常帧距。实际出口约 19.6 fps，未达到目标 30 fps。共享调度仍有 28 次超前视，最大额外 53.606 ms。FFmpeg 转发源报告 90k tbr，不足以证明 CLI planner 的实际探测速率，须追溯 prepared 输入证据。

2026-12-11，020d272e Windows 摄像机 H.264 720p → H.264 360p、30 fps、CBR 6000 kbps、GOP 60。沿用上节实际命令和双接口抓包，CLI / 抓包 / FFmpeg PID 5700 / 10840 / 29660。120 秒源正常结束，停源观察后调用方结束 CLI，退出 0。入口 2462 个帧尾、跨度 121.619 秒，最长 283 ms。出口 3413 帧、跨度 121.293 秒、平均约 28.1 fps、最长 644 ms。全部可解码，两端序号连续，发送过期和暂不可写均为 0。跳过缺失区间 10 次，上一独立样本 2361 次；两轮源不是同一数据重放，不能据此作严格 A/B。最终调度映射仍 108 次超出规划前视，最大额外 107.112 ms。实际帧率改善，但尚未通过持续输出流畅度验收。

2026-12-11，35177701 RKMPP wlan0，沿用两组摄像机 H.264 720p → 360p、30 fps、CBR 6000 kbps 的 120 秒命令。H.264 首轮 CLI / 抓包 594908 / 594907，仅 130 帧、4.711 秒、12 个发送前过期。HEVC 为 606443 / 606442，3346 帧、119.966 秒，最长间隔 650 ms，16 个序号断点共缺 132 包，与发送前过期相等；解码错误 0。H.264 同版复现（622514 / 622513）：每 10 秒输入均为 198–203 个不同 RTP 时间戳，出口仅最初 75 帧、2.772 秒，其后持续为零，CLI 进程仍存活。第 76 个 AU 为 129924 字节关键帧，日志记录 output_id=1 state=retired；unmaterialized_PES 准入以 67.506 ms 与 62.223 ms 硬窗口比较，常态速率误作物理峰值。三轮抓包内核丢包均为 0。6afe4679 恢复峰值硬准入的正确语义，需真机重验。

2026-12-11，6afe4679 Windows 摄像机 H.264 720p → H.264 640×360、30 fps、CBR 6000 kbps、GOP 60。复用上述双接口捕获和 120 秒源命令，CLI / 抓包 / FFmpeg PID 30872 / 6988 / 5260。FFmpeg 正常结束，停源观察后调用方停止 CLI，退出 0。入口 2419 个帧尾、跨度 119.555 秒，出口 3439 帧、跨度 119.345 秒（28.82 fps），全部可解码。输入和输出 RTP 序号连续，发送前过期 0、暂不可写 0。最长间隔 398 ms，原始 RTSP 时间戳在该时段逐帧前进 50–51 ms，FFmpeg 转发的 RTP 帧尾时间戳连续重复。跳过缺失区间 10 次。硬准入未出现 unmaterialized_PES 故障；最终调度映射仍 362 次超前视，最大额外 73.952 ms。

2026-12-11，6afe4679 Windows 原始 RTP 对照。摄像机服务以独立 SSRC 63219 将原生 H.264 720p RTP 发往 192.168.110.204:61884，120 秒后仅停止本次发送。WLAN 捕获 PT96，但 CLI（PID 32896，抓包 35128）预检报告匹配包数为零并超时退出 1。未调整系统防火墙，未定位网卡至套接字之间的阻塞。将同批实拍 RTP 的 10348 个 UDP 载荷和原始包间隔在 127.0.0.1:61884 重放，CLI / 抓包 PID 22736 / 35192，输出仍为 H.264 360p、30 fps、CBR 6000 kbps、GOP 60。入口 2414 个帧尾、跨度 120.127 秒；出口 3442 帧、跨度 119.844 秒，最长间隔 267 ms，全部可解码，双端序号无缺口、发送前过期和套接字暂不可写均为零。跳过缺失区间 11 次；调度超前视仍有 373 次，最大额外 89.357 ms。重放结束后调用方停止 CLI，退出 0。本轮对照验证转发器之外的实际时间戳对处理链的影响，不能替代外部网卡直入或无线发送验收。

### 2026-12-11 关键帧准入修复后 .232 wlan0 实测（6afe4679）

同一 H.264 720p 摄像机，单路 360p 30 fps CBR 6 Mbps、GOP 60，出口 .122:42990。CLI 沿用上一组命令。链接同一版本静态 SDK 的发布示例执行参数为 realtime_beta_c camera232-sdk 192.168.110.232 61884 h264 96 90000 192.168.96.122 42990 h264 640 360 30 1 60 cbr 6000000 50000000。三个样本均持续供源 120 秒，捕获内核丢包 0，停源观察期间进程仍存活，随后由调用方停止。

| 程序及输出 | CLI 或示例 / 抓包 PID | 出口秒 / 帧 | 最长间隔 | RTP 断点数 | 发送前过期 | 解码错误行 |
|---|---|---|---|---:|---:|---:|
| CLI H.264 | 698562 / 698561 | 120.036 / 3406 | 141 ms | 46 | 724 | 53 |
| CLI HEVC | 710963 / 710962 | 120.163 / 3396 | 169 ms | 31 | 370 | 1 |
| C 示例 H.264 | 724364 / 724363 | 120.232 / 3256 | 1339 ms | 44 | 示例日志未提供计数 | 48 |

CLI H.264 全部 12 个完整的 10 秒区间均有媒体；C 示例 44 个序号断点合计缺 760 包。样本为顺序实拍，不用单次最大间隔对入口排名。最后采样单核 CPU 分别为 19.2%、19.1%、18.5%，RSS 为 29040、28456、27132 KiB。上版 H.264 硬准入提前退役本轮未复现，两入口的无线媒体完整性均未通过。

2026-12-11，6afe4679，.229 有线出口 .122:42992，Windows 以太网接收补充诊断。dumpcap 在本机以太网仅过滤 UDP dst port 42992，75 秒捕获 27749 包、内核丢包 0，跨两个独立测试会话。按 SSRC 拆分：H.264 720p 中途加入的 39.646 秒，21083 包、序号连续、997 个可解码帧，初始缺 PPS；HEVC 720p 的 11.117 秒，6666 包、序号连续、315 帧、解码错误 0。两个会话的启停间隔不能计作帧卡顿。正常 Qt VLC 第一次绑定具体地址，HTTP 指标停在 decodedvideo=2、displayedpictures=0，未触发条件快照。第二次命令 vlc.exe --no-one-instance --intf=qt --extraintf=rc --rc-host=127.0.0.1:63193 --rc-quiet --verbose=2 --file-logging --snapshot-format=png rtp://@:42992（PID 27572）；两次 RC snapshot 均返回 0。HEVC 的两张 1280×720 原生快照相隔 17.899 秒，RGB 每通道平均绝对像素差分别 7.62、7.41、7.80，画面确实更新。同期 RC stats 却报告 displayed=0、decoded=2。快照证明这两个时刻之间画面有变化，尚不能证明中间无短暂停顿。


### 2026-12-11 6afe4679 同一摄像机双出口分辨率与编码交叉诊断

沿用本页已列的 CLI 命令，输入为 H.264 720p 摄像机，输出 30 fps、CBR 6000 kbps、GOP 60；每项分别供源 120 秒。无线 SSRC 3、端口 61884/42990；有线 SSRC 8、端口 61886/42992，输出目的地址相同。有线首项 360p H.264 的临时抓包过滤器误选 wlan0/lo，没有有效抓包；原始发送器记录 239 包过期、0 次暂不可写，已安排重测。无线 360p 两项见上一节。下表为诊断结果。

| 出口 | 高度与编码 | CLI/抓包 PID | 秒 / PES数 | 最长间隔 ms | RTP缺包 / 发送前过期 | 解码错误行 | 暂不可写次数 |
|---|---|---|---|---:|---|---:|---:|
| eth0 | 1080-h264 | 2261442/2261441 | 120.698 / 3510 | 604 | 0 / 0 | 0 | 0 |
| eth0 | 1080-hevc | 2274033/2274032 | 121.310 / 3552 | 517 | 0 / 0 | 0 | 0 |
| eth0 | 360-hevc | 2219926/2219924 | 120.950 / 3328 | 527 | 23 / 23 | 0 | 0 |
| eth0 | 720-h264 | 2230859/2230858 | 121.153 / 3497 | 696 | 0 / 0 | 0 | 0 |
| eth0 | 720-hevc | 2243666/2243664 | 120.608 / 3506 | 306 | 0 / 0 | 0 | 0 |
| wlan0 | 1080-h264 | 773217/773216 | 120.426 / 3409 | 973 | 19 / 19 | 4 | 31 |
| wlan0 | 1080-hevc | 787948/787947 | 120.523 / 3529 | 466 | 85 / 85 | 4 | 63 |
| wlan0 | 720-h264 | 745687/745686 | 120.206 / 3472 | 705 | 37 / 37 | 6 | 37 |
| wlan0 | 720-hevc | 758880/758875 | 120.137 / 3469 | 675 | 327 / 327 | 2 | 75 |

1080p HEVC 的双机观测有相同源时间戳跳变（405、434、451、321 ms）。其中 434 ms 跳变在两边均对应 466.67 ms 输出 PTS 增量和约 466 ms 实际帧间隔；有线该轮出口无 RTP 缺包、无解码错误、无分支压力。另有独立的发送前丢弃：无线四个 720/1080 样本缺包数均等于本端发送前过期数，有线 360p HEVC 在没有套接字暂不可写时仍有 23 个发送前过期包。样本支持分别分析源时间线、发送调度和网卡背压。

### 6afe4679 有线 360p 复测及双网卡 UDP 对照

摄像头 H.264 720p 输入，CLI 输出 H.264 640×360、30 fps、6000 kbps CBR、MPEG-TS/RTP。有线发送端观测 120.163 秒、3383 帧，最长帧间隔 542.36 ms，解码器报错 33 行。出口缺 366 个 RTP 序号，发送器记录 366 个包过期，socket would-block 为 0；抓包内核丢包为 0。334 个包在预约阶段过期，另外 10 个在仲裁前过期，21 个判为共享出口期限不可达，1 个在提交前过期。

另用普通非阻塞 UDP socket，按同一抓包的相对时间重发 49083 个原始载荷，跨度 125.393 秒，实际 SO_SNDBUF 142848 字节。无线 .232 首发受阻 26 次，等待中位数 20.109 ms、最长 545.362 ms；有线 .229 首发受阻 0 次，发送调度迟到 P99 0.177 ms、最大 7.841 ms。原抓包已含上述 366 个序号缺口，重放不能用来判断接收端新增丢包。有线复测表明无 socket 背压时发送器也能过期，无线对照则独立复现系统发送背压。

### eb9cad58 Windows 摄像机 360p H.264 最长输出间隔

RTSP 摄像机经 FFmpeg 复制为本机 RTP，CLI 输入 H.264 1280×720，输出 H.264 640×360 30 fps、6000 kbps CBR、MPEG-TS/RTP。FFmpeg、CLI、dumpcap PID 分别为 31348、28300、23584。FFmpeg 转发 120 秒，退出码 0；停源 5 秒后 CLI 仍在运行，调用方停止后退出码 0。无音频。

输入 2420 帧跨度 119.599 秒，出口 3417 帧跨度 119.418 秒。两段均无 RTP 缺号，发送器未提交过期包为 0，FFprobe 解出全部 3417 帧，无报错。最长 411 ms 出口间隔的相邻 PES PTS 同样相差 411 ms；期间收到 9 个输入 RTP 帧尾，其中连续多个帧尾时间戳没有推进，直至间隔末端才推进 40 ms。第二长间隔 243 ms 也出现重复输入时间戳；第三长间隔 225 ms 附近，输入帧尾到达有 290 ms 的空档。此轮仅捕获回环，无法从这份数据单独定位重复时间戳发生在摄像机还是 FFmpeg 转发。

### eb9cad58 RKMPP 摄像头 720p 转 360p，30 fps、6 Mbps CBR

同一摄像头 H.264 RTP 输入，CLI 生成 MPEG-TS/RTP。出口到 192.168.96.122，有线 eth0 端口 42992，无线 wlan0 端口 42990。每组发流 120 秒。下表各组的发送器过期计数均与出口 RTP 缺包数相等，抓包内核丢包均为零。

| 出口 | 输出编码 | 输出跨度（秒） | 最大视频帧间隔（毫秒） | 过期包 | 解码报错行数 |
|---|---|---:|---:|---:|---:|
| 有线 | H.264 |119.749|147|701|43|
| 无线 | H.264 |120.096|166|1558|69|
| 有线 | HEVC |120.285|175|205|0|
| 无线 | HEVC |119.981|167|699|8|

有线 H.264 发送 socket 未受阻，175 包在批次激活前过期，486 包在激活后且无背压时过期；待发积压最高 42 包、55692 字节，最大驻留 56.761 ms。无线 H.264 有 70 次 would-block。两个编码都复现发送器过期；单次迟醒补偿未消除缺包。

### eb9cad58 摄像头 H.264 720p 转 H.264 720p，30 fps、6 Mbps CBR

有线 120.444 秒解出 3519 帧，251 个未提交过期包对应出口缺 251 包，socket would-block 为 0，解码报错 6 行。无线 120.182 秒解出 3500 帧，398 个未提交过期包对应出口缺 398 包，socket would-block 为 43，解码报错 16 行。两个发送端抓包内核丢包均为 0。最长 PES 帧间隔有线 333 ms、无线 320 ms，对应输出 PTS 分别推进 333 ms 和 320 ms；附近输入时间戳分别跳过 315 ms 和 337 ms。

成功提交样本可区分物化、批内等待及本包等待。有线序号 27879 在规范释放时间后 41.998 ms 完成物化；批次激活距最晚提交起点 18.506 ms，激活后 18.070 ms 才预约该包，实际提交时仅余 0.172 ms。无线序号 15218 对应 61.350、14.091、13.696、0.171 ms。两个样本本包等待调用次数都是 0。此记录取自最大迟到的成功提交；不能用来断定所有过期包经历相同。

### eb9cad58 摄像头 H.264 720p 转 360p，C 示例与 CLI，无线 wlan0

同一路摄像头分时测试，目标 30 fps、6 Mbps CBR、GOP 60、50 Mbps 出口容量。C 示例命令为 ./example sdk-camera 192.168.110.232 61884 h264 96 90000 192.168.96.122 42990 h264 640 360 30 1 60 cbr 6000000 50000000，HEVC 组仅将输出编码改为 hevc。

| 入口与输出 | 出流秒数 | 解码帧数 | 出口 RTP 前向缺号 | 解码报错行数 |
|---|---:|---:|---:|---:|
| CLI H.264 |120.096|3368|1558|69|
| C H.264 |120.100|3396|1335|67|
| CLI HEVC |119.981|3410|699|8|
| C HEVC |120.307|3352|801|4|

两次 C 调用都在停源 5 秒后仍存活，随后 SIGINT 请求停止并正常退出 0。两端口的采样均在发送板执行；上述四组抓包内核丢包为 0。C HEVC 最长输出间隔 907.24 ms，输出 PTS 推进 906.83 ms。附近相邻输入帧尾到达间隔约 992 ms，其 RTP 时间戳只推进 55 ms，随后多帧集中到达。当前只能定位输入到达停顿，尚不能把它分配给摄像头或转发服务。

无线 CLI 的 720p HEVC、1080p H.264、1080p HEVC 输出依次持续 120.022、120.299、120.363 秒，解出 3490、3489、3505 帧；出口前向缺号分别 128、24、95，发送器过期分别 130、24、95。有线 CLI 720p HEVC 持续 120.426 秒，3494 帧，缺号与解码报错均为零。有线 1080p H.264 控制 SSH 断开，stopSendRtp 未及时得到确认，抓包跨度 133.410 秒；已补停该 SSRC，原轮不作验收。有线 C 对照待补测。

### 364552ce 实际过期包基线：摄像头 H.264 720p 转 360p，30 fps、6 Mbps CBR

CLI 有线 H.264、HEVC 两组分别持续 120.303、120.548 秒，发送器过期 767、286 包；无线对应 120.046、120.115 秒，过期 1504、571 包。各组抓包内核丢包为零。

有线 H.264 序号 4997 属于 32 包批次，批内下标 12，批内无 would-block。规划预计可用至截止相隔 7.030 ms，物化后剩余 6.949 ms，激活后仅余 6.478 ms。31 个等长前序列化单位按峰值需 6.726 ms，即使末包很短，该完整批次到激活时也已不可行。该包预约时超最晚起点 0.089 ms。另一批次序号 5017 在激活时已经超过最晚起点 0.750 ms。无线 2429 在批内下标 26/29 处预约时超期 0.025 ms，2497 是单包批次，激活时已超过最晚起点 0.624 ms。

### e042117d Windows 摄像机 H.264 720p 转 H.264 360p、30 fps、6 Mbps CBR

沿用 eb9cad58 同规格 RTSP 摄像头经 FFmpeg 复制至 61884、realtime CLI 发往 42990 的命令。CLI、dumpcap、FFmpeg PID 为 30332、9392、34532。源媒体时长 120.09 秒，输入 2403 帧尾跨度 118.740 秒，输出 3414 帧跨度 118.480 秒，FFprobe 解出全部帧，解码报错 0。两段 RTP 缺号和发送器未提交过期包均为 0。最长输出 PES 间隔和 PTS 差均为 773 ms；期间相邻输入帧尾到达相隔约 812 ms，但 RTP 时间戳仅推进 49 ms，随后多帧集中到达。FFmpeg 正常退出，停源观察 5 秒后 CLI 仍存活，由调用方停止，退出码 0。此轮单源无音频。

### e042117d Windows 摄像头 H.264 720p 转 HEVC 1080p，30 fps、6 Mbps CBR

输入与 360p 同源同协议。CLI 参数改为 --video-codec hevc --width 1920 --height 1080，源持续 120 秒。CLI、dumpcap、FFmpeg PID 为 7240、32096、1436。回环输入 2449 帧尾跨度 120.937 秒；输出 3443 个视频 PES 跨度 120.726 秒，FFprobe 解出 HEVC 1920×1080 共 3443 帧，无解码报错。输入、输出均无 RTP 序号断裂；发送器未提交过期包为 0。最长输出帧间隔 749 ms，输出 PTS 同样推进 749 ms；附近相邻输入帧尾到达间隔 757 ms，其 RTP 时钟只推进 51 ms。次长输出间隔约 500 ms，附近输入 RTP 时钟跳变 483 ms。FFmpeg 退出 0，停源 5 秒后由调用方正常停止 CLI，退出 0。

### 364552ce 有线摄像头 H.264 720p 转 360p，C 示例与 CLI，30 fps、6 Mbps CBR

.229 eth0 使用相同目标、编码参数和自动窗口，输入 RTP 61884，输出 MPEG-TS/RTP 42992。C 示例参数为 sdk-camera 192.168.130.229 61884 h264 96 90000 192.168.96.122 42992 h264 640 360 30 1 60 cbr 6000000 50000000；HEVC 组替换输出编码。H.264 C 示例出流 119.738 秒、解出 3331 帧、32 段序号缺口共缺 583 包、34 行解码报错；CLI 缺 767 包。HEVC C 示例出流 120.460 秒、解出 3312 帧、3 段缺口共缺 34 包、解码报错 0 行；CLI 缺 286 包。两个 C 示例抓包内核丢包均为 0，停源后均由调用方请求停止并退出 0。各轮分时使用实时摄像头，计数差异不能单独归为入口实现差异。

同版有线 CLI 转 1080p H.264 和 HEVC 的输出跨度分别为 120.527 和 120.668 秒，解出 3528 和 3568 帧，均无出口序号断裂、发送器过期或解码报错。这两组结果属于修复前诊断基线。

### e042117d Windows 摄像头 H.264 720p 转 HEVC 720p，30 fps、6 Mbps CBR

沿用上一组 120 秒摄像机命令，将输出设为 --video-codec hevc --width 1280 --height 720。CLI、dumpcap、FFmpeg PID 为 34412、30044、24224。输入 2439 帧尾跨度 120.564 秒，输出 3471 个 PES 跨度 120.320 秒，全部解码为 HEVC 1280×720，无解码报错；输入出口均无 RTP 缺号，发送器未提交过期包为 0。最长出口帧间隔 488 ms，PTS 推进 488 ms，附近输入 RTP 时间戳跳变 491 ms。停源 5 秒后 CLI 由调用方正常停止，退出码 0。

### e042117d Windows 摄像头 H.264 720p 转 HEVC 360p，30 fps、6 Mbps CBR

沿用 120 秒 RTSP 摄像机复制至本机 RTP 的命令，CLI 输出 --video-codec hevc --width 640 --height 360。CLI、dumpcap、FFmpeg PID 为 30220、13828、4584。输入 2400 帧尾、跨度 118.693 秒；出口 3401 帧、跨度 118.373 秒，FFprobe 解出全部 640×360 HEVC 帧，无解码报错。输入和出口均无 RTP 缺号，发送器未提交过期包为 0。最长出口间隔及 PTS 差均为 241 ms，同期相邻输入帧尾到达相隔约 242 ms，时间戳推进 58 ms。停源 5 秒后由调用方停止 CLI，退出码 0。

### e042117d Windows 摄像头 H.264 720p 转 H.264 720p，30 fps、6 Mbps CBR

摄像机 RTSP 从 WLAN 进入 FFmpeg，复制至回环 RTP；CLI 输出 --video-codec h264 --width 1280 --height 720。CLI、dumpcap、FFmpeg PID 分别为 26188、18776、23788。按 SDP 的 PT97 原始视频和回环 PT96 视频分别提取帧尾，排除 PCMA PT8；WLAN 和回环共捕获 65106 包，两个接口抓包丢包均为零。

120 秒源输入 2435 帧尾、跨度 120.364 秒，出口 3455 个 PES、跨度 120.298 秒，FFprobe 解出全部帧，零解码报错。回环输入、出口无 RTP 缺号，发送器未提交过期包为 0。最长三段出口帧间隔为 462、444、366 ms，对应输出 PTS 跳变 462、444、367 ms。在这些区间之前，WLAN 原始 RTSP 视频 RTP 时间戳分别跳变 501、547、350 ms；FFmpeg 转发流中均观测到相同跳变。三个样本的跳变已经存在于 RTSP 服务出口，摄像头与服务端各自的贡献未获区分。停源 5 秒后由调用方停止 CLI，退出码 0。

### e042117d Windows 摄像头 H.264 720p 转 H.264 1080p，30 fps、6 Mbps CBR

沿用双接口采集原始 RTSP PT97 与回环 RTP PT96 的 120 秒命令，输出 --video-codec h264 --width 1920 --height 1080。CLI、dumpcap、FFmpeg PID 为 18644、30220、22956。回环输入 2431 帧尾、跨度 120.166 秒，输出 3468 个 PES、跨度 120.444 秒；FFprobe 解出全部 H.264 1920×1080 帧，无解码报错。回环输入和出口均无 RTP 序号断裂，未提交过期包为 0，WLAN 与回环抓包内核丢包均为 0。最长出口间隔及 PTS 差均为 560 ms，附近 WLAN 原始视频帧尾从 -76 ms 到 +520 ms 没有到达。第二长间隔 533 ms 附近，原始 RTSP 的 RTP 时间戳跳变 509 ms。停源观察后由调用方停止 CLI，退出码 0。

### e042117d RKMPP 摄像头 H.264 720p 转 H.264 360p，30 fps、6 Mbps CBR

有线 .229 出流 120.505 秒，解出 3354 帧，最长间隔 549 ms，出口缺包与发送器过期均为 144，解码报错 16 行，would-block 为 0。无线 .232 出流 120.059 秒，最长间隔 216 ms，缺包与过期均为 593，解码报错 51 行，would-block 为 78。两端抓包内核丢包均为 0。诊断基线同规格有线、无线分别过期 767、1504 个；两轮分时摄像头输入，差值仅代表这两次采样。

有线 144 个过期中，139 个在批次激活之前已过期，2 个激活后无背压时过期，2 个在仲裁前过期，1 个在提交前过期。单包批次 10880 在物化时已越过最晚可提交起点约 0.024 ms；激活时超约 0.274 ms。无线 593 个过期中，446 个在批次激活前已过期，122 个在批次发生背压后预约过期。后续须定位剩余可用时间在发布前后的消耗。

### e042117d RKMPP 摄像头 H.264 720p 转 HEVC 360p，30 fps、6 Mbps CBR

有线 120.033 秒，解出 3259 帧，64 个过期包与出口 64 个缺号一致，抓包内核丢包和解码报错均为 0。发送 socket 未受阻，62 个包在批次激活前已经过期。无线 120.134 秒，465 个过期包与出口 465 个缺号一致，抓包内核丢包 0，解码报错 1 行，would-block 为 62，265 个包在激活前已经过期。上轮同规格诊断基线分别过期 286、571 包。

对上一组 H.264 有线单包 10880，以最晚可提交起点为零，前包 10879 提交完成于 -258.7 微秒，本包规划时为 -87.5 微秒，mux 准备好发布为 -42.5 微秒，线包物化为 +23.7 微秒，激活为 +273.9 微秒。MediaTsMuxSession::emitPendingThrough 在同一 AU 还有剩余字节时等待前一前缀的事务解析完成，MediaTsPendingEmission::waitForCommit 将上一次解析和下一次发布串行化。该样本证明剩余时间在封装阶段用尽，尚不能单凭它确定应改变哪层事务边界。

### e042117d RKMPP 摄像头 H.264 720p 转 H.264 720p，30 fps、6 Mbps CBR

有线 .229 输出 120.636 秒，3454 帧全部解码，出口无 RTP 缺号、无未提交过期包、无 would-block。最长 PES 间隔仍达 1033 ms，期间输入记录 21 个不同 RTP 时间戳，凭这些计数无法区分源媒体时间跳变与 DAG 内部等待。无线 .232 输出 120.095 秒，解出 3496 帧，最长间隔 336 ms，出口前向缺号 168 个，发送器过期 169 个，解码报错 6 行。socket 受阻 58 次，149 个包在批次发生背压后预约过期。两端抓包内核丢包均为 0；无线两个计数相差 1，尚未逐包对齐。

### e042117d RKMPP 摄像头 H.264 720p 转 HEVC 720p，30 fps、6 Mbps CBR

有线输出 119.819 秒、3504 帧，socket 无背压，发送过期、出口缺号和解码报错均为零。无线输出 120.132 秒、3523 帧，socket 受阻 48 次，发送过期与出口前向缺号均为 167，解码报错 2 行。两块板发送端抓包内核丢包均为零。

两端都测到输出相邻 PES 间隔约 267 ms，输出 PTS 同样推进 267 ms；附近输入 RTP 帧尾的时间戳增量顺序同为 238、0、27、31、24 ms。有线该段无丢包。另一段输入连续到达空档分别约 320/329 ms（有线）及 324/329 ms（无线），输入媒体时间仅推进 56/61 ms，随后帧集中到达；对应输出间隔分别为 253、255 ms。有线全程最长输出间隔 318 ms 附近，输入媒体时间跳变 448 ms。

### e042117d RKMPP 摄像头 H.264 720p 转 H.264 1080p，30 fps、6 Mbps CBR

有线 eth0 出流 120.728 秒，解出 3458 帧，出口缺号、未提交过期、would-block 和解码报错均为零。无线 wlan0 出流 120.410 秒，解出 3447 帧，出口缺 22 包，发送器过期 22 包，would-block 26 次，解码报错 4 行。无线 6 包在批次激活前预约过期，14 包在出现背压后预约过期。

两端最长输出间隔分别为 670、774 ms。在对应输入片段，两端相邻视频 RTP 帧尾均约 1095 ms 没有到达，但 RTP 时间戳仅推进 126 ms，其后多帧集中到达，时间戳依次推进 117、109、102、96 ms。有线在出口无丢包时仍有长间隔，与该共同输入停顿一致。

### e042117d RKMPP 摄像头 H.264 720p 转 HEVC 1080p，30 fps、6 Mbps CBR

有线 .229 输出 120.560 秒，解出 3479 帧，过期、前向缺号、would-block、解码报错均为 0，最长帧间隔 1033 ms。无线 .232 输出 120.339 秒，解出 3512 帧，过期 67 包，出口前向缺 67 包，would-block 60 次，解码报错 3 行，最长帧间隔 531 ms，无线出口抓包内核丢包为 0。两端 CLI 的 360/720/1080p × H.264/HEVC 六组运行均已取得结果。六组无线均有前向缺号，有线的缺号出现在两组 360p。此轮无法从汇总计数确定 1080p HEVC 最长间隔的原因。

### e042117d RKMPP C 示例，摄像机 H.264 720p 转 360p，30 fps、6 Mbps CBR

两台目标机使用同一版本的 C 示例，输入为摄像机 RTP。两端均采用同一视频参数，命令为 `example sdk-camera CLIENT_IP 61884 h264 96 90000 192.168.96.122 PORT CODEC 640 360 30 1 60 cbr 6000000 50000000`。CLIENT_IP 为各板输入地址，PORT 有线为 42992、无线为 42990，CODEC 分别为 h264、hevc。

|出口|编码|输出时长（秒）|解出帧数|出口 RTP 前向缺号|最长帧间隔（毫秒）|解码报错行数|
|---|---|---:|---:|---:|---:|---:|
|.229 eth0|H.264|120.326|3257|407|1081|26|
|.229 eth0|HEVC|120.226|3317|151|486|0|
|.232 wlan0|H.264|120.204|3333|1098|217|59|
|.232 wlan0|HEVC|120.282|3337|560|501|1|

四次出口抓包的内核丢包均为零，调用方结束示例的退出码均为 0。CLI 与 C 示例均能持续出流且均有前向缺号。摄像机画面随时间变化，各次数据不能用于比较两个入口的性能高低。

### bb150c76 Windows 摄像机 H.264 720p 转 H.264 360p，30 fps、6 Mbps CBR

输入与输出命令沿用本记录的 Windows 摄像机 360p H.264 链路。FFmpeg 从 .232 的原生 RTSP 取 120 秒视频并复制至环回 RTP 61884，realtime CLI 从 42990 端口输出 MPEG-TS/RTP。CLI PID 34852，FFmpeg PID 7080，dumpcap PID 29100。发送器完成 47326 个媒体和控制数据报，would-block、过期、晚于截止提交均为 0。出口 PT33 共 47294 包，无缺号、重复或乱序，首末包跨度 123.313 秒，最大包间隔 84.033 ms；从抓包还原的码流能解出 3414 帧，640×360 H.264，解码报错 0 行。源自然结束，等待 5 秒后 CLI 仍在运行，调用方停止返回 0。运行中观测到队列暂满后的恢复和请求 IDR。该测量针对发送端，未观测 VLC 画面。

### bb150c76 Windows 摄像机 RTP H.264 720p 转 MPEG-TS/RTP HEVC 360p，30 fps、6 Mbps CBR

沿用上项 Windows 命令，将输出设为 `--video-codec hevc`。CLI、抓包和源进程 PID 分别为 18848、32716、34012。摄像机流复制 120 秒，源退出 0，5 秒后 CLI 仍运行，调用方正常停止退出 0。发送器完成 36701 个数据报，would-block、过期和晚提交均为 0。出口 PT33 有 36668 包，首末跨度 127.334 秒，无缺号、重复或乱序，包间隔最大 68.239 ms，解出 3371 帧 HEVC 640×360，解码报错 0 行。

同一抓包中最长相邻视频帧 PTS 间隔为 620.889 ms，对应视频 PES 首包到达相隔 622.798 ms。以第一帧首包为基准，自 -24 ms 至 +438 ms 的十个环回输入 RTP 帧尾共用时间戳 2785380508，到 +472 ms 才推进 26 ms。这段输入时间戳停滞真实存在；观察位置在 FFmpeg 复制后的 CLI 输入，摄像机原生 RTSP 和接收端 VLC 的表现仍待独立判定。

### bb150c76 Windows 摄像机 RTP H.264 720p 转 MPEG-TS/RTP H.264 720p，30 fps、6 Mbps CBR

沿用同版 Windows 360p H.264 命令，输出改为 `--width 1280 --height 720`。CLI、抓包、源 PID 为 30468、25548、29812。源复制 120 秒，自然退出 0，5 秒后 CLI 仍在运行，调用方正常停止退出 0。发送器提交 42211 个媒体和控制数据报，would-block、过期和晚提交均为 0。出口有 42179 个 PT33 包，首末跨度 123.531 秒，无缺号、重复或乱序，最大数据报间隔 68.484 ms。还原后解出 3480 帧 1280×720 H.264，解码错误 0 行，最大帧 PTS 间隔 481.100 ms；仅凭出口包连续性无法判定播放流畅性。

### bb150c76 RKMPP 摄像机 RTP H.264 720p 转 MPEG-TS/RTP H.264 360p，30 fps、6 Mbps CBR

两板使用原摄像机、PT96、90 kHz、GOP 60、50 Mbps 出口容量和原有 CLI 参数。有线 42992、无线 42990；输出均为 192.168.96.122。有线出流 120.416 秒，3319 帧，16 处缺号合计 84 包，与发送器过期 84 包相符，解码报错 17 行。无线出流 120.021 秒，3353 帧，39 处缺号合计 614 包，解码报错 42 行。两端抓包内核丢包均为 0。无线本次记录没有发送器最终汇总，不能将缺号全部归因于发送器过期。

有线 socket 背压为 0。79 包在批次激活前已过期，2 包在激活后、没有 socket 背压时预约过期，1 包在仲裁前过期，2 包在共享出口仲裁时已不可行。序号 2877 是单包批次，激活比最晚开始早 1.401 微秒，预约采样晚 7.349 微秒；紧随的 2878 仍为单包批次，激活晚 416.085 微秒。未提交数据的速率规划未消除剩余单包前缀的提交及跨节点交接耗时。此次有线最长相邻 PES 间隔 1124 ms，无线 429 ms。

### bb150c76 Windows 摄像机 H.264 RTP 720p 转 HEVC MPEG-TS/RTP 720p，30 fps、6 Mbps CBR

沿用上项 Windows H.264 720p 命令，输出改为 `--video-codec hevc`。CLI、抓包及 FFmpeg 源 PID 分别为 30504、32560、30660。源复制 120 秒，调用方在源结束 5 秒后正常停止 CLI。发送器提交 49424 个数据报，未提交过期、晚提交和套接字背压均为 0。出口 PT33 共 49392 包，无缺号、重复或乱序，首末跨度 125.998 秒，最大包间隔 82.542 ms。解出 3414 帧 1280×720 HEVC，解码错误 0 行。

最长相邻帧 PTS 和对应 PES 首包到达均相隔 1.172 秒。从首个 PES 前 50 ms 至其后 1074 ms，CLI 输入的连续 23 个 RTP 帧尾使用同一时间戳 1354910563。发送侧 RTP 序号连续，画面更新仍有停顿。该输入证据取自环回转发后，不能确定摄像机原始 RTP 的时间戳。

### bb150c76 RKMPP 摄像机 H.264 RTP 720p 转 HEVC MPEG-TS/RTP 360p，30 fps、6 Mbps CBR

与同版双板 H.264 360p 命令一致，输出改为 `--video-codec hevc`。有线 .229 出流 120.451 秒，3323 帧，11 处出口断号共缺 12 包；发送器有 12 包过期（9 包在批次激活前、3 包在激活后），socket 背压为 0。最大相邻 PES 间隔 567 ms，解码错误 0 行。无线 .232 出流 120.117 秒，3343 帧，41 处出口断号共缺 767 包，最大 PES 间隔 167 ms，解码错误 5 行。两端出口抓包内核丢包为 0；无线该轮未保存最终发送计数。

### bb150c76 RKMPP 摄像机 H.264 RTP 720p 转 H.264 MPEG-TS/RTP 720p，30 fps、6 Mbps CBR

沿用上项摄像机配置，CLI 参数为 `--width 1280 --height 720 --video-codec h264`。有线 .229 持续 120.363 秒，解出 3522 帧，套接字背压为 0，有 1 包在发送端过期，出口缺 1 包，解码报错 1 行，最长相邻 PES 间隔 434 ms。无线 .232 持续 120.142 秒，解出 3523 帧，11 处断号合计缺 159 包，解码报错 12 行，最长 PES 间隔 313 ms。两端出口抓包内核丢包均为 0，无线本轮未保存最终发送器汇总。

### bb150c76 RKMPP 摄像机 H.264 RTP 720p 转 HEVC MPEG-TS/RTP 720p，30 fps、6 Mbps CBR

沿用上项摄像机配置，CLI 参数为 `--width 1280 --height 720 --video-codec hevc`。有线 .229 持续 120.399 秒，解出 3502 帧，套接字背压、发送过期、出口缺号与解码错误均为 0，最长相邻 PES 间隔 362 ms。无线 .232 持续 120.231 秒，解出 3481 帧，1 处断号共缺 41 包，解码错误 0 行，最长 PES 间隔 362 ms。两端出口抓包内核丢包均为 0，无线本轮未保存最终发送器汇总。

### a7e9a3d9 Windows 摄像机 H.264 720p 转 MPEG-TS/RTP H.264 360p，30 fps、6 Mbps CBR

复用 bb150c76 的 360p 命令，同时在 WLAN 抓取 `.232:15104` 的 RTSP/TCP，在环回抓 CLI 输入 RTP 61884 和输出 42990。CLI、抓包和源进程 PID 为 34820、29076、3968。源 120 秒复制结束退出 0，5 秒后 CLI 仍运行，调用方停止退出 0。发送器提交 48209 个数据报，无过期、晚提交或 socket 背压；出口 PT33 共 48177 包，无缺号、重复或乱序，跨度 124.531 秒，最大包间隔 68.903 ms。解出 3392 帧 H.264 640×360，解码错误 0 行。

最长视频 PES 输出到达间隔 518.912 ms，PTS 推进 518.867 ms。对齐同一段输入，原生 RTSP 中 PT97 的帧尾时间戳每帧推进 4410 tick（49 ms）；经 FFmpeg 复制至环回的 PT96 输入从该段起点前 46 ms 至其后 455 ms 连续 11 个帧尾使用同一时间戳 1046454371。该段时间戳停滞产生于测试转发环节。在原生 RTSP 其他位置也观测到单次 528 ms 时间戳跳变，两种现象应分开归因。

### bb150c76 RKMPP 摄像机 H.264 RTP 720p 转 MPEG-TS/RTP H.264 1080p，30 fps、6 Mbps CBR

沿用本版双板 CLI 命令，规格为 `--video-codec h264 --width 1920 --height 1080`。有线持续 120.630 秒，解出 3459 帧，出口缺包、套接字背压、发送过期及解码错误均为 0，但最长相邻 PES 到达间隔为 1067 ms。无线持续 120.300 秒，解出 3488 帧，出口 6 处断号共缺 69 包，解码报错 8 行，最长 PES 到达间隔 533 ms。无线本轮没有发送器最终计数。

### a7e9a3d9 Windows 摄像机 H.264 RTP 720p 转 MPEG-TS/RTP HEVC 360p，30 fps、6 Mbps CBR

与上项 Windows H.264 360p 采集及命令一致，输出改为 `--video-codec hevc`。CLI、抓包与 FFmpeg 源 PID 分别为 7360、568、17944。源 120 秒自然结束，5 秒后由调用方停止 CLI 返回 0。发送器提交 36956 个数据报，过期、晚提交和套接字背压均为 0；出口 PT33 共 36924 包，跨度 123.600 秒，无断号、重复或乱序，最大包间隔 72.273 ms。出口媒体还原后解出 3380 帧 HEVC 640×360，无解码错误。

最长相邻视频 PES 首包到达间隔 375.943 ms，PTS 推进 375.678 ms。该窗口的原生 RTSP 两个视频帧尾到达也相隔约 375 ms，输入时间戳推进 71 ms，随后多帧集中到达。环回输入同样观测到约 376 ms 到达间隔。该段上游到达不均匀，发送器没有过期。

### bb150c76 RKMPP 摄像机 H.264 RTP 720p 转 MPEG-TS/RTP HEVC 1080p，30 fps、6 Mbps CBR

沿用上项双板 CLI 命令，输出改为 `--video-codec hevc`。有线 .229 输出 120.786 秒，解出 3566 帧，无套接字背压、发送过期、出口缺号或解码错误，最长 PES 到达间隔 428 ms。无线 .232 输出 120.103 秒，解出 3538 帧，出口 5 处断号共缺 28 包，解码报错 1 行，最长 PES 间隔 433 ms。无线该轮无发送端最终计数。

### a7e9a3d9 Windows 摄像机 RTP H.264 720p 转 MPEG-TS/RTP H.264 720p，30 fps、6 Mbps CBR

沿用 360p 三点采集命令，改用 `--width 1280 --height 720`。CLI、抓包、FFmpeg PID 为 12112、31368、32572。120 秒源自然结束，5 秒后调用方停止 CLI 退出 0。发送器提交 41066 个数据报，背压、过期和晚提交均为 0。出口 PT33 共 41033 包，跨度 129.796 秒，无缺号、重复或乱序，最大包间隔 82.650 ms；实际解出 3319 帧 1280×720 H.264，解码报错 0 行。

最长相邻视频 PES 到达间隔 3.374 秒，PTS 同步推进 3.374 秒。相同时间段原生 RTSP 的视频帧尾时间戳持续推进，环回输入在连续三秒以上的帧尾中重复 32442344。该段 CLI 实际收到的媒体时间已停滞。原生 RTSP 的其他时段另有 3.234 秒和 2.150 秒的时钟跳变。

接收命令 `D:/VideoLAN/VLC/vlc.exe --no-one-instance --intf=qt --extraintf=rc --rc-host=127.0.0.1:63041 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=win-camera-a7e9a3d9-h264720-vlc- --snapshot-format=png rtp://@127.0.0.1:42990`，正常窗口 PID 34208。14:29:02、14:29:25、14:30:39 的三张 VLC 原生快照均为 1280×720，相邻快照逐通道平均绝对差分别约 6 和 10，证实画面有更新。同期 RC 计数三次均报显示 0 帧，与快照不符，不能用于判定连续播放；三张快照也不足以排除中间短停顿。

### a7e9a3d9 Windows 摄像机 H.264 RTP 720p 转 MPEG-TS/RTP HEVC 720p，30 fps、6 Mbps CBR

沿用同版 Windows H.264 720p 命令，输出改为 `--video-codec hevc`，使用摄像机 RTSP、环回输入和 RTP 出口三点抓包。CLI、抓包和 FFmpeg 源 PID 分别为 3048、18496、19964。120 秒源退出 0，5 秒后调用方停止 CLI 返回 0。发送器提交 49564 个数据报，背压、过期及晚提交均为 0；出口 PT33 共 49532 包，无缺号、乱序或重复，首末跨度 124.298 秒，最大包间隔 69.813 ms。还原后解出 3474 帧 1280×720 HEVC，解码报错 0 行。

最长相邻视频 PES 的到达间隔为 449.218 ms，PTS 推进 449.444 ms。该窗口原始 RTSP 视频帧尾约 669 ms 未到达，而媒体时间仅推进 55 ms；CLI 环回输入同段到达间隔约 661 ms，随后多帧集中到达。此次长间隔与上游到达空档重叠。

### a7e9a3d9 Windows C 示例摄像机 H.264 RTP 720p 转 MPEG-TS/RTP H.264 360p，30 fps、6 Mbps CBR

直接使用本提交 `examples/realtime_beta_c.c`，链接同版 Release 库。命令 `win-camera-a7e9a3d9-example.exe sdk-camera 127.0.0.1 61884 h264 96 90000 127.0.0.1 42990 h264 640 360 30 1 60 cbr 6000000 50000000`，省略可选驻留参数。摄像机、FFmpeg、环回路由和捕获命令与同提交 CLI 相同。示例、抓包、源 PID 分别为 4032、13436、27764。摄像机供源 120 秒；停源 5 秒后由调用方停止示例，返回 0，终态 error=0。

自动线路预算成功建立并持续出流；发送器提交 47281 个数据报，背压、未提交过期、晚提交均为 0。出口 PT33 共 47249 包，无缺号、乱序或重复，首末跨度 126.798 秒，最大数据报间隔 72.797 ms；解出 3403 帧 640×360 H.264，无解码报错。同参数 CLI 和 C 示例在 Windows 上都完成了这项测试。最长相邻视频 PES 到达间隔 729 ms，期间原始 RTSP 多个视频帧尾推进，已转发至 C 示例的输入出现重复时间戳。此次复验不能替代 RKMPP 网卡测试。

### a7e9a3d9 Windows 摄像机 H.264 RTP 720p 转 MPEG-TS/RTP H.264 1080p，30 fps、6 Mbps CBR

沿用同版 Windows 三点采集命令，输出改为 `--width 1920 --height 1080 --video-codec h264`。CLI、抓包、FFmpeg 分别为 PID 20860、12276、17816。源发送 120 秒后自然结束，等待 5 秒，调用方停止仍在运行的 CLI，退出 0。发送器提交 47814 个数据报，无过期、晚提交或背压。出口 PT33 有 47782 包，跨度 126.463 秒，无缺号、重复或乱序，最大包间隔 68.823 ms，解出 3438 帧 1920×1080 H.264，解码报错 0 行。

最长相邻视频 PES 首包到达间隔 666.359 ms，帧 PTS 推进 666.667 ms。在其起点前约 79 ms，原生 RTSP 两帧尾相隔约 9 微秒抵达，RTP 时间戳跳增 56880 tick（632 ms）；转发给 CLI 的视频时间戳同样跳增 632 ms。该段存在原始媒体时钟跳变。

### a7e9a3d9 Windows 摄像机 H.264 RTP 720p 转 MPEG-TS/RTP HEVC 1080p，30 fps、6 Mbps CBR

沿用本版 1080p 命令，将输出改为 `--video-codec hevc`，同时抓取摄像机 RTSP、环回输入与 RTP 出口。CLI、抓包、FFmpeg PID 为 12088、14688、13260。源复制 120 秒自然退出，等待 5 秒后由调用方停止 CLI，退出 0。发送器提交 53907 个数据报，无背压、过期或晚提交。出口 PT33 有 53875 包，无缺号、重复或乱序，首末跨度 125.598 秒，最大数据报间隔 67.758 ms。解出 3467 帧 1920×1080 HEVC，解码报错 0 行。

最长相邻视频 PES 首包到达间隔 600.084 ms，对应 PTS 推进 600 ms。此前约 148 ms，原始 RTSP 的 RTP 时间戳跳增 51030 tick（567 ms），复制至 CLI 的输入也出现了相同跳变。同版 Windows 的 360p、720p、1080p 两种编码六项发送端复验均已获得结果。

### a7e9a3d9 RKMPP 摄像机 H.264 RTP 720p 转 MPEG-TS/RTP H.264 360p，30 fps、6 Mbps CBR

沿用同规格 CLI 命令。有线 .229 出流 120.160 秒，解出 3350 帧，2 处缺号共 2 包，均对应发送器批次激活前过期，套接字背压 0，解码报错 2 行，最大 PES 到达间隔 167 ms。样本序号 2439 是游标 338 第三次预约的单包前缀，序号 2438 已提交。材料化比最晚提交开始早 131.750 微秒，发送批次激活却晚 58.421 微秒。无线 .232 输出 120.087 秒，3389 帧，出口缺 182 包，发送器过期 182 包，套接字受阻 46 次；92 包激活前预约过期，77 包在有过背压的批次中预约过期，4 包激活后无背压预约过期。最大 PES 间隔 150 ms，解码报错 11 行。两端抓包内核丢包均为零。

本机正常窗口接收命令 `D:/VideoLAN/VLC/vlc.exe --no-one-instance --intf=qt --extraintf=rc --rc-host=127.0.0.1:63042 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=rk-camera-a7e9a3d9-wireless360-vlc- --snapshot-format=png rtp://@192.168.96.122:42990`。无线 CLI PID 1570140，VLC PID 27556。14:43:35.741 至 14:44:08.589 取得 18 张 640×360 原生快照，17 对相邻快照平均 RGB 绝对差均非零（46.56–85.17/255），确认采样期间画面多次更新；该采样间距不足以排除短暂停顿。

### a7e9a3d9 RKMPP C 示例摄像机 H.264 RTP 720p 转 MPEG-TS/RTP H.264 360p，30 fps、6 Mbps CBR

板上 C 调用命令 `example sdk-camera CLIENT_IP 61884 h264 96 90000 192.168.96.122 PORT h264 640 360 30 1 60 cbr 6000000 50000000`。CLIENT_IP 分别为有线 .229 和无线 .232，PORT 分别为 42992 和 42990，沿用同版 CLI 的真实摄像机与自动驻留预算。有线出流 120.512 秒，解出 3370 帧，出口缺 6 包，与发送器过期数一致，套接字背压 0，解码报错 6 行，最大相邻 PES 间隔 146 ms。无线出流 120.225 秒，解出 3341 帧，出口缺 495 包，与发送器过期数一致，背压 74 次，解码报错 41 行，最大 PES 间隔 167 ms。两入口均持续出流并复现出口缺包，摄像机各次输入不同，不能由单轮比较判定入口间的性能差异。

### a7e9a3d9 RKMPP 摄像机 H.264 RTP 720p 转 MPEG-TS/RTP HEVC 360p，30 fps、6 Mbps CBR

沿用本版双板 H.264 360p 命令，改用 `--video-codec hevc`。有线出流 119.807 秒、3297 帧，发送过期和出口缺号均为 28 包，套接字背压、解码报错均为 0。最长相邻 PES 间隔 800 ms。无线出流 120.000 秒、3286 帧，发送过期与出口缺号均为 501 包，套接字受阻 82 次，解码报错 1 行，最长 PES 间隔 791 ms。无线在批次激活前预约过期 248 包，有过背压的批次中预约过期 204 包，两端抓包均无内核丢包。

有线预约过期 22 包（19 包在激活前、3 包在无背压的激活后），仲裁前过期 3 包、共享出口不可行 2 包、提交前过期 1 包。样本序号 12187 的原始协议期限距 release 为 100 ms，但前缀完成期限距 release 仅 1.873 ms；序号 12188 来自另一个游标，与它共享同一完成期限。该样本说明仅用套接字背压或整帧比特率无法解释全部过期。

### a7e9a3d9 RKMPP C 示例摄像机 H.264 RTP 720p 转 MPEG-TS/RTP HEVC 360p，30 fps、6 Mbps CBR

复用本版 C 示例 H.264 360p 的完整命令，仅把输出编码改为 `hevc`。有线出流 119.811 秒、3301 帧，出口缺 10 包，与发送器过期数一致，套接字背压和解码报错均为零，最大相邻 PES 间隔 148 ms。无线出流 120.138 秒、3315 帧，发送器过期 260 包，出口前向缺号 258 包，两项观测相差 2 包；套接字受阻 64 次，解码报错 0 行，最长 PES 间隔 161 ms。无线有 120 包在批次激活前预约过期，有过套接字背压的批次中有 104 包预约过期。缺少解码器报错不能证明媒体无丢失。

### e00e3c99 Windows 摄像机 H.264 RTP 720p 转 MPEG-TS/RTP H264 360p，30 fps、6 Mbps CBR

沿用 a7e9a3d9 的 Windows 三点摄像机命令，CLI 使用本提交 Release，输出参数为 `--video-codec h264 --width 640 --height 360`。CLI、dumpcap、FFmpeg 的 PID 为 6952 33244 29972。源复制 120 秒退出后等待 5 秒，由调用方正常停止 CLI，抓包退出 0。出口 PT33 为 46716 包，前向缺号 0，跨度 126.462 秒，最大包间隔 73.012 ms。FFprobe 解码结果 `h264,640,360,3400`，报错 0 行，退出码 0。按视频 PES 首包统计，最长到达间隔为 573.629 ms，对应 PTS 推进 573.733 ms。发送器计数 `committed_datagrams=46748 expired_unsubmitted_datagrams=0 would_block=0 submitted_after_deadline=0`。

### a7e9a3d9 RKMPP 摄像机 H.264 RTP 720p 转 MPEG-TS/RTP H.264 720p，30 fps、6 Mbps CBR

沿用本版双板 CLI 摄像机命令，输出为 `--video-codec h264 --width 1280 --height 720`。有线 .229 持续 120.363 秒，解出 3474 帧，发送过期、套接字受阻、出口缺号、解码报错均为 0，最长相邻 PES 到达间隔 353 ms。无线 .232 持续 120.004 秒，解出 3467 帧，发送过期 70 包，6 处出口断号合计缺 70 包，套接字受阻 33 次，解码报错 10 行，最长相邻 PES 间隔 330 ms。

### e00e3c99 Windows 摄像机 H.264 RTP 720p 转 MPEG-TS/RTP HEVC 360p，30 fps、6 Mbps CBR

沿用 a7e9a3d9 的 Windows 三点摄像机命令，CLI 使用本提交 Release，输出参数为 `--video-codec hevc --width 640 --height 360`。CLI、dumpcap、FFmpeg 的 PID 为 22580 36196 35472。源复制 120 秒退出后等待 5 秒，由调用方正常停止 CLI，抓包退出 0。出口 PT33 为 39037 包，前向缺号 0，跨度 123.730 秒，最大包间隔 67.338 ms。FFprobe 解码结果 `hevc,640,360,3442`，报错 0 行，退出码 0。按视频 PES 首包统计，最长到达间隔为 194.481 ms，对应 PTS 推进 194.844 ms。发送器计数 `committed_datagrams=39069 expired_unsubmitted_datagrams=0 would_block=0 submitted_after_deadline=0`。

### a7e9a3d9 RKMPP C 示例摄像机 H.264 RTP 720p 转 MPEG-TS/RTP H.264 720p，30 fps、6 Mbps CBR

复用本版 C 示例 360p H.264 命令，将尺寸改为 `1280 720`。两端目标均为 192.168.96.122，.229 从 eth0 经 192.168.130.254 发出，.232 从 wlan0 经 192.168.110.1 发出。有线出流 120.088 秒、3557 帧，套接字背压、过期、出口缺号与解码报错均为 0，最长相邻 PES 间隔 267 ms。无线出流 120.507 秒、3550 帧，套接字背压 59 次，发送过期与出口缺号均为 83 包，解码报错 14 行。CLI 和库入口在本轮均表现为有线发送完整、无线出现发送过期。

### e00e3c99 Windows 摄像机 H.264 RTP 720p 转 MPEG-TS/RTP H264 720p，30 fps、6 Mbps CBR

沿用 a7e9a3d9 的 Windows 三点摄像机命令，CLI 使用本提交 Release，输出参数为 `--video-codec h264 --width 1280 --height 720`。CLI、dumpcap、FFmpeg 的 PID 为 27452 35880 3772。源复制 120 秒退出后等待 5 秒，由调用方正常停止 CLI，抓包退出 0。出口 PT33 为 41360 包，前向缺号 0，跨度 124.797 秒，最大包间隔 69.370 ms。FFprobe 解码结果 `h264,1280,720,3430`，报错 0 行，退出码 0。按视频 PES 首包统计，最长到达间隔为 1629.670 ms，对应 PTS 推进 1629.678 ms。发送器计数 `committed_datagrams=41392 expired_unsubmitted_datagrams=0 would_block=0 submitted_after_deadline=0`。

### a7e9a3d9 RKMPP 摄像机 H.264 RTP 720p 转 MPEG-TS/RTP HEVC 720p，30 fps、6 Mbps CBR

沿用双板同版 CLI 的 H.264 720p 命令，将输出改为 `--video-codec hevc`。有线出流 120.434 秒、3470 帧，套接字背压、未提交过期、出口缺号、解码报错均为 0；最长相邻 PES 首包间隔 513 ms。无线出流 120.094 秒、3485 帧，套接字背压 67 次，发送过期与出口缺号均为 347 包，解码报错 3 行，最长 PES 首包间隔 596 ms。

### e00e3c99 Windows 摄像机 H.264 RTP 720p 转 MPEG-TS/RTP HEVC 720p，30 fps、6 Mbps CBR

沿用 a7e9a3d9 的 Windows 三点摄像机命令，CLI 使用本提交 Release，输出参数为 `--video-codec hevc --width 1280 --height 720`。CLI、dumpcap、FFmpeg 的 PID 为 29536 30108 3372。源复制 120 秒退出后等待 5 秒，由调用方正常停止 CLI，抓包退出 0。出口 PT33 为 49028 包，前向缺号 0，跨度 125.600 秒，最大包间隔 67.522 ms。FFprobe 解码结果 `hevc,1280,720,3438`，报错 0 行，退出码 0。按视频 PES 首包统计，最长到达间隔为 826.463 ms，对应 PTS 推进 826.244 ms。发送器计数 `committed_datagrams=49060 expired_unsubmitted_datagrams=0 would_block=0 submitted_after_deadline=0`。

### a7e9a3d9 RKMPP C 示例 H.264 RTP 720p 转 MPEG-TS/RTP HEVC 720p，30 fps、6 Mbps CBR

沿用相同规格的 RKMPP C 示例命令，输出改为 `hevc 1280 720`。有线 PID 3106562，出流 120.510 秒、3513 帧，过期、背压、出口缺号和解码错误均为 0。无线 PID 1662637，出流 120.243 秒、3469 帧，过期 18 包、套接字受阻 31 次、出口缺 18 包、解码报错 1 行。两块板出口抓包内核丢包为 0。

本机同时执行 `D:/Wireshark/dumpcap.exe -i 以太网 -f "udp and dst host 192.168.96.122 and (dst port 42990 or dst port 42992)" -a duration:225 -w 本轮文件.pcapng -q`，接收捕获 176154 包，丢包 0。限定本轮 C 示例的出口、SSRC、RTP 时间戳和序号后，对两端共同观测区间逐包核对。有线 73924 个发送端媒体包全部在接收机出现，无重复、乱序；同一对视频 PES 首包的最长到达间隔为发送端 319.517 ms、接收端 319.373 ms。无线在板端实际发出的 72134 个媒体包中，接收机匹配 72131 个，另有 3 个未到达，未见重复、乱序；板端另有 18 个前向缺号。端口 42990 的源地址在板上为 .110.232、在接收机为 .96.124，通过连续序号及时间戳匹配归属。

无线最长画面更新间隔在板端为 975.626 ms，接收端同一对 PES 为 975.662 ms。附近的摄像机输入相邻不同 RTP 时间戳到达相隔 1127.61 ms，媒体时间仅推进 55 ms，随后集中到达。该段长间隔在板端已经存在。另有一对 PES 首包在板端相隔 65.911 ms、到达接收机时相隔 181.027 ms，说明网络也能放大较短间隔。本项仅衡量收发两端的包到达，与播放器渲染耗时独立。

### e00e3c99 Windows 摄像机 H.264 RTP 720p 转 MPEG-TS/RTP H264 1080p，30 fps、6 Mbps CBR

沿用 a7e9a3d9 的 Windows 三点摄像机命令，CLI 使用本提交 Release，输出参数为 `--video-codec h264 --width 1920 --height 1080`。CLI、dumpcap、FFmpeg 的 PID 为 17512 9608 31504。源复制 120 秒退出后等待 5 秒，由调用方正常停止 CLI，抓包退出 0。出口 PT33 为 47595 包，前向缺号 0，跨度 124.330 秒，最大包间隔 67.764 ms。FFprobe 解码结果 `h264,1920,1080,3484`，报错 0 行，退出码 0。按视频 PES 首包统计，最长到达间隔为 582.264 ms，对应 PTS 推进 582.422 ms。发送器计数 `committed_datagrams=47627 expired_unsubmitted_datagrams=0 would_block=0 submitted_after_deadline=0`。

### Windows e00e3c99 摄像机 720p H.264 经 RTP 转 1080p HEVC
沿用上项摄像机、FFmpeg 中继与 Windows realtime CLI 命令，输出参数改为 `--video-codec hevc --width 1920 --height 1080 --fps 30 --rc cbr --bitrate 6000`。观察 123.329 秒，出口捕获 53976 个 RTP 媒体包，序号缺失 0，未提交过期 0，超期提交 0。FFprobe 解码 3508 帧，1920×1080 HEVC，解码错误 0。最大包间隔 67.262 ms，最大视频 PES 墙钟间隔 300.013 ms，对应 PTS 推进 300 ms。发送期限通过，帧间隔仍有波动。

### RKMPP a7e9a3d9 摄像机 H.264 720p 转 1080p H.264，CLI 双出口
沿用本节真实摄像机 RTP 输入和 realtime CLI，输出 1920×1080、30 fps、6 Mbps CBR。eth0 120.430 秒解码 3503 帧，最大视频间隔 566.526 ms，过期、序号缺失、解码报错均为 0。wlan0 120.474 秒解码 3491 帧，最大间隔 566.937 ms，发送过期 33 包，出口序号缺失 33 包，would_block 34，解码错误日志 4 行。无线持续出流，完整性验收未通过。

### RKMPP a7e9a3d9 摄像机 H.264 720p 转 1080p H.264，C 示例双出口
相同输出设置，eth0 120.306 秒解码 3495 帧，最大间隔 546.609 ms，过期、缺包、解码错误均为 0。wlan0 120.553 秒解码 3557 帧，最大间隔 267.037 ms，发送过期 35 包，出口序号缺失 35 包，would_block 51，解码错误日志 8 行。C 示例和 CLI 均在无线上复现出口丢包。

### RKMPP a7e9a3d9 摄像机 H.264 720p 转 1080p HEVC，CLI 双出口
eth0 120.669 秒，出口序号缺失及发送过期均为 0，最大视频间隔 499.740 ms，解码 3552 帧且错误 0。wlan0 120.347 秒，发送过期 16 包、出口序号缺失 16 包、would_block 32、最大视频间隔 972.071 ms。该轮 ffprobe 计帧 90 秒超时，无完整解码结果。两端均使用同一 CLI 输出规格 1920×1080、30 fps、6 Mbps CBR。

### RKMPP a7e9a3d9 摄像机 H.264 720p 转 1080p HEVC，eth0 C 示例
同规格发布库 C 调用输出 1920×1080、30 fps、6 Mbps CBR，120.780 秒内解码 3498 帧，无解码错误，发送过期、would_block 和出口序号缺失均为 0。但最大视频间隔达 1106.889 ms，单凭发送成功尚无法判定画面流畅。

### RKMPP a7e9a3d9 无线摄像机 H.264 720p 转 1080p HEVC，C 示例
120.523 秒，34 个发送过期包，出口序号缺 34 包，would_block 46。最大视频 PES 间隔 367.478 ms，PTS 跨 366.667 ms。同时段输入有 7 个新 RTP 帧时间戳，重叠的最大输入帧起始间隔为 70.213 ms。仅有输入 RTP 时间戳不能证明每帧可解码。ffprobe 计帧 90 秒超时，未取得完整解码帧数。

### 发送过期的判定依据
发送过期数量用于定位。对单次事件，对齐输入帧到达、计划释放时间、维护包占用、系统调用和原始截止时间。若计划漏计已知负载、数据在可发送时被错误延迟，或短时背压导致退役，则按代码缺陷处理。若内核在可用窗口内持续拒绝提交，按期丢弃失效数据，并验证同一会话与输出在恢复可写后继续产生可解码视频。无法区分原因的样本保留为待定位。出口序号连续和可解码画面间隔分别记录。

### Windows f0429653 摄像机 H.264 720p 转 H.264 360p 回环
沿用 Windows 摄像机 RTSP 经 FFmpeg 流复制送回环 61884，realtime CLI 编码 640×360、30 fps、CBR 6000 kbps、GOP 60，MPEGTS/RTP 至 127.0.0.1:42990 的命令。CLI、dumpcap、FFmpeg PID 分别为 9392、28816、35772。120 秒摄像机供源结束，5 秒后 CLI 仍运行，调用方停止退出 0。出口捕获 47939 包，序号缺失 0，发送过期和超期提交均为 0，FFprobe 解码 3469 帧无错误。最大视频 PES 间隔 492.533 ms，对应 PTS 差 492.656 ms；原始 RTSP 帧尾时间戳持续推进，同时间段 FFmpeg 中继给 CLI 的多个帧尾重复时间戳 2638400775，至间隔开始后 462 ms 才再次推进。该样本的输入时间戳停滞可在进入 CLI 前观测到。

### Windows f0429653 同版 C 示例 360p H.264 回环
使用同版静态库链接 examples/realtime_beta_c.c，执行 `win-camera-f0429653-example.exe sdk-camera 127.0.0.1 61884 h264 96 90000 127.0.0.1 42990 h264 640 360 30 1 60 cbr 6000000 50000000`。示例、dumpcap、摄像机 FFmpeg 进程 PID 为 8416、37548、32540。供源 120 秒后等待 5 秒，示例仍运行，由调用方停止并返回 0。捕获 43362 包，出口无缺号，解码 3378 帧、错误 0；最大视频间隔 563.582 ms，PTS 跨 563.933 ms，同期 RTSP 在间隔末集中到达。本项记录独立于后续全程 VLC 交叉测试。

### f0429653 Windows CLI，360p H.264，VLC 回环播放
沿用上项 CLI 及 FFmpeg 摄像机参数，使用 VLC 正常窗口 `vlc.exe --intf=qt --extraintf=rc --rc-quiet --rc-host=127.0.0.1:63194 rtp://@127.0.0.1:42990`。120 秒供源，出口 RTP 46031 包、无缺号，FFprobe 解码 3380 帧、错误 0；两张 VLC 原生快照在 15:30:54 与 15:31:10 均为 640×360 且像素发生变化。最长视频 PES 间隔 940.963 ms，对应 PTS 差 940.822 ms，附近 RTSP 视频帧尾到达间隔约 1014 ms。首次重新加载 VLC 列表后曾处于停止状态，恢复播放后取得快照，因此只证明采样段确实播放。

### e00e3c99 双出口 CLI 对照，360p H.264
eth0 120.318 秒，解码 3350 帧，发送过期、RTP 缺号及解码错误均为 0，最长视频间隔 700.024 ms。wlan0 120.090 秒，解码 3382 帧；发送遇阻 51 次、过期 88 包，出口缺 88 包，离线解码错误日志 9 行。最后一次 RTP 缺口后，同一进程同一输出继续发送 61.968 秒，33205 个媒体包，1614 个不同 PTS 可解码；首个可解码画面在缺口后 60.754 ms，首个可解码关键帧在 355.570 ms。本轮为修订前对照。

### e00e3c99 双出口 C 示例，360p H.264
eth0 120.643 秒解码 3291 帧，出口无序号缺失，解码错误 0，最大视频间隔 895.825 ms。wlan0 120.183 秒解码 3310 帧，缺 53 包、解码错误日志 5 行，最大间隔 920.389 ms。最后一次出口缺口之后同一输出又运行 20.492 秒，8947 包、449 个可解码 PTS；首个可解码画面和首个可解码关键帧分别在缺口后 1.882 ms 和 289.319 ms。

### f0429653 Windows sdk，360p h264，VLC 回环
沿用同版本 sdk 摄像机 H.264 720p 供源 120 秒，输出 640×360、h264、30 fps、6 Mbps CBR、GOP 60，MPEGTS/RTP 127.0.0.1:42990。同一轮出口 forward_missing 0 span 124.70146179199219 max_datagram_gap 0.07114124298095703（时间单位秒），离线解码 codec,width,height,frames 为 h264,640,360,3418，解码错误日志 0 行。最大视频 PES 间隔的墙钟秒数 / PTS 秒数为 0.3961813449859619 / 0.3962111111111111。VLC 供源期间匹配输出分辨率的原生快照 6 张，首末快照像素变化已确认。

### f0429653 Windows cli，360p hevc，VLC 回环
沿用同版本 cli 摄像机 H.264 720p 供源 120 秒，输出 640×360、hevc、30 fps、6 Mbps CBR、GOP 60，MPEGTS/RTP 127.0.0.1:42990。同一轮出口 forward_missing 0 span 124.3306884765625 max_datagram_gap 0.06712722778320312（时间单位秒），离线解码 codec,width,height,frames 为 hevc,640,360,3402，解码错误日志 0 行。最大视频 PES 间隔的墙钟秒数 / PTS 秒数为 1.506160020828247 / 1.5067。VLC 供源期间匹配输出分辨率的原生快照 6 张，首末快照像素变化已确认。

### f0429653-vlc-sdk-hevc360 三处帧时间戳补充
本轮抓包采样中最长视频 PES 间隔的墙钟 / PTS 为 0.42090559005737305 / 0.42112222222222223 秒。对应间隔前后，原始 RTSP 13 个帧尾，最大到达间隔 0.347 秒，相邻时间戳重复 0 次；FFmpeg 中继 RTP 13 个帧尾，最大到达间隔 0.445 秒，相邻时间戳重复 0 次。该局部采样用于区分到达停顿与重复时间戳。

### f0429653 Windows sdk，360p hevc，VLC 回环
沿用同版本 sdk 摄像机 H.264 720p 供源 120 秒，输出 640×360、hevc、30 fps、6 Mbps CBR、GOP 60，MPEGTS/RTP 127.0.0.1:42990。同一轮出口 forward_missing 0 span 124.93065762519836 max_datagram_gap 0.06724214553833008（时间单位秒），离线解码 codec,width,height,frames 为 hevc,640,360,3399，解码错误日志 0 行。最大视频 PES 间隔的墙钟秒数 / PTS 秒数为 0.42090559005737305 / 0.42112222222222223。VLC 供源期间匹配输出分辨率的原生快照 6 张，首末快照像素变化已确认。

### Windows f0429653 CLI 720p H.264 的 VLC 播放计数
Windows VLC 正常窗口 RC 63194 在 15:40:35–15:40:43 三次采样均报告 video decoded=2、frames displayed=0、frames lost=0。15:40:39.369 与 15:40:44.330 的 VLC 原生快照均为 1280×720，逐像素 RGB 平均绝对差为 60.97、59.31、56.31（8 位），说明采样时画面已更新。该实例 RC 的 displayed=0 不能据此判为黑屏或无播放，也不能依赖 lost=0 证明整轮无卡顿。

### f0429653-vlc-cli-h264720 三处帧时间戳补充
本轮抓包采样中最长视频 PES 间隔的墙钟 / PTS 为 0.40007853507995605 / 0.4 秒。对应间隔前后，原始 RTSP 13 个帧尾，最大到达间隔 0.130 秒，相邻时间戳重复 0 次；FFmpeg 中继 RTP 13 个帧尾，最大到达间隔 0.128 秒，相邻时间戳重复 9 次。该局部采样用于区分到达停顿与重复时间戳。

### f0429653 Windows cli，720p h264，VLC 回环
沿用同版本 cli 摄像机 H.264 720p 供源 120 秒，输出 1280×720、h264、30 fps、6 Mbps CBR、GOP 60，MPEGTS/RTP 127.0.0.1:42990。同一轮出口 forward_missing 0 span 124.06272149085999 max_datagram_gap 0.06716585159301758（时间单位秒），离线解码 codec,width,height,frames 为 h264,1280,720,3492，解码错误日志 0 行。最大视频 PES 间隔的墙钟秒数 / PTS 秒数为 0.40007853507995605 / 0.4。VLC 供源期间匹配输出分辨率的原生快照 6 张，首末快照像素变化已确认。

### f0429653 Windows C 示例 720p H.264 的供源异常
本轮 FFmpeg 映射为 `Stream #0:0 -> #0:0 (copy)`，输入与输出时基均为 90 kHz。供源日志采样中观察到 204 次 `Non-monotonic DTS`，这 204 次均将当前 DTS 改写成前一 DTS，最大改写差 606420 tick（6.738 秒）。例如 previous=5057370、current=5015970 时改写为 5057370。这是 RTSP 经 FFmpeg 转 RTP 进入 C 示例之前发生的时间戳改写。差值表示时间戳修正幅度，实际画面停顿需看帧到达和出口 PES 间隔。RKMPP 直接 RTP 链路应单独判断。

### f0429653 Windows sdk，720p h264，VLC 回环
沿用同版本 sdk 摄像机 H.264 720p 供源 120 秒，输出 1280×720、h264、30 fps、6 Mbps CBR、GOP 60，MPEGTS/RTP 127.0.0.1:42990。同一轮出口 forward_missing 0 span 136.5297417640686 max_datagram_gap 0.06768345832824707（时间单位秒），离线解码 codec,width,height,frames 为 h264,1280,720,3261，解码错误日志 0 行。最大视频 PES 间隔的墙钟秒数 / PTS 秒数为 9.344725847244263 / 9.344944444444444。VLC 供源期间匹配输出分辨率的原生快照 6 张，首末快照像素变化已确认。

### Windows f0429653 720p H.264 C 示例长间隔
出口无 RTP 缺包但视频 PES 墙钟间隔达到 9.345 秒，PTS 差也为 9.345 秒。FFmpeg 在本轮多次改写 DTS；采集中的 RTSP 帧尾时间戳也观测到向前跳 6.760 秒和 5.413 秒。三段时间轴的补充分析读取到尚在写入的抓包末尾而中止，未建立该 9.345 秒与某一次输入跳变的逐帧对应。保持此项为待复验，不能由收包、离线解码和两张有变化的快照推断这段画面流畅。

### f0429653-vlc-cli-hevc720 三处帧时间戳补充
本轮抓包采样中最长视频 PES 间隔的墙钟 / PTS 为 0.4906466007232666 / 0.4908222222222222 秒。对应间隔前后，原始 RTSP 15 个帧尾，最大到达间隔 0.202 秒，相邻时间戳重复 0 次；FFmpeg 中继 RTP 16 个帧尾，最大到达间隔 0.119 秒，相邻时间戳重复 0 次。该局部采样用于区分到达停顿与重复时间戳。

### f0429653 Windows cli，720p hevc，VLC 回环
沿用同版本 cli 摄像机 H.264 720p 供源 120 秒，输出 1280×720、hevc、30 fps、6 Mbps CBR、GOP 60，MPEGTS/RTP 127.0.0.1:42990。同一轮出口 forward_missing 0 span 124.12936997413635 max_datagram_gap 0.06763124465942383（时间单位秒），离线解码 codec,width,height,frames 为 hevc,1280,720,3463，解码错误日志 0 行。最大视频 PES 间隔的墙钟秒数 / PTS 秒数为 0.4906466007232666 / 0.4908222222222222。VLC 供源期间匹配输出分辨率的原生快照 6 张，首末快照像素变化已确认。

### RKMPP f0429653 eth0 cli 360p h264
沿用该板的摄像机输入命令和 VLC 端口 42992，输出 640×360、30 fps、6 Mbps CBR，进程 PID 3337269。跨度 119.645794624 秒，解码结果 h264,640,360,3250，解码错误日志 0 行。出口缺包 0，发送过期 0，would_block 0，最大视频间隔 0.669760713 秒。capture kernel packets,drops (77596, 0)
。最后缺口后的恢复指标 null。匹配本轮 PID 和分辨率的 VLC 原生快照 3 张，首末像素变化已确认。

### RKMPP f0429653 wlan0 cli 360p h264
沿用该板的摄像机输入命令和 VLC 端口 42990，输出 640×360、30 fps、6 Mbps CBR，进程 PID 1893601。跨度 120.024277747 秒，解码结果 h264,640,360,3311，解码错误日志 0 行。出口缺包 0，发送过期 0，would_block 43，最大视频间隔 0.64135887 秒。capture kernel packets,drops (98976, 0)
。最后缺口后的恢复指标 null。匹配本轮 PID 和分辨率的 VLC 原生快照 2 张，首末像素变化已确认。

### f0429653 Windows sdk，720p hevc，VLC 回环
沿用同版本 sdk 摄像机 H.264 720p 供源 120 秒，输出 1280×720、hevc、30 fps、6 Mbps CBR、GOP 60，MPEGTS/RTP 127.0.0.1:42990。同一轮出口 forward_missing 0 span 126.06368350982666 max_datagram_gap 0.06731963157653809（时间单位秒），离线解码 codec,width,height,frames 为 hevc,1280,720,3452，解码错误日志 0 行。最大视频 PES 间隔的墙钟秒数 / PTS 秒数为 0.45622849464416504 / 0.45684444444444444。VLC 供源期间匹配输出分辨率的原生快照 6 张，首末快照像素变化已确认。

### RKMPP f0429653 eth0 sdk 360p h264
沿用该板的摄像机输入命令和 VLC 端口 42992，输出 640×360、30 fps、6 Mbps CBR，进程 PID 3347660。跨度 120.121725893 秒，解码结果 h264,640,360,3392，解码错误日志 0 行。出口缺包 0，发送过期 0，would_block 0，最大视频间隔 0.933579728 秒。capture kernel packets,drops (81073, 0)
。最后缺口后的恢复指标 null。匹配本轮 PID 和分辨率的 VLC 原生快照 2 张，首末像素变化已确认。

### f0429653-vlc-cli-h2641080 三处帧时间戳补充
本轮抓包采样中最长视频 PES 间隔的墙钟 / PTS 为 0.6315317153930664 / 0.6317666666666667 秒。对应间隔前后，原始 RTSP 19 个帧尾，最大到达间隔 0.667 秒，相邻时间戳重复 0 次；FFmpeg 中继 RTP 19 个帧尾，最大到达间隔 0.668 秒，相邻时间戳重复 0 次。该局部采样用于区分到达停顿与重复时间戳。

### RKMPP f0429653 有线 C 示例 360p H.264 的输入输出对时
最大出口画面间隔 933.580 ms，前后视频 PTS 为 3198730989 和 3198814989，媒体时间推进 933.333 ms。相同板端单调时钟窗口内，摄像机 RTP 收到 19 个不同的相邻帧起始时间戳。重叠的最大输入帧起始间隔 219.821 ms。全轮输入口有 16 处 RTP 序号跳变，图分支满载 45 次、恢复 44 次；这些全轮计数不能指认该间隔的具体成因。出口无缺包且未发生 socket 背压，需继续区分输入帧完整性、解码可用性及分支丢帧。

### RKMPP f0429653 wlan0 sdk 360p h264
沿用该板的摄像机输入命令和 VLC 端口 42990，输出 640×360、30 fps、6 Mbps CBR，进程 PID 1906217。跨度 120.255129922 秒，解码结果 h264,640,360,3358，解码错误日志 6 行。出口缺包 25，发送过期 25，would_block 40，最大视频间隔 0.621462733 秒。capture kernel packets,drops (99200, 0)
。最后缺口后的恢复指标 {"media_packets":5501,"pes":267,"duration_ms":14795.391918,"decoded_unique_pts":267,"first_decode_ms":1.800846,"first_decoded_keyframe_ms":1248.546227}。匹配本轮 PID 和分辨率的 VLC 原生快照 2 张，首末像素变化已确认。

### f0429653 Windows cli，1080p h264，VLC 回环
沿用同版本 cli 摄像机 H.264 720p 供源 120 秒，输出 1920×1080、h264、30 fps、6 Mbps CBR、GOP 60，MPEGTS/RTP 127.0.0.1:42990。同一轮出口 forward_missing 0 span 125.92931056022644 max_datagram_gap 0.06768012046813965（时间单位秒），离线解码 codec,width,height,frames 为 h264,1920,1080,3446，解码错误日志 0 行。最大视频 PES 间隔的墙钟秒数 / PTS 秒数为 0.6315317153930664 / 0.6317666666666667。VLC 供源期间匹配输出分辨率的原生快照 6 张，首末快照像素变化已确认。

### f0429653 摄像机 VLC 现场观看意见
用户反馈，亲自观看期间未察觉卡顿，画面可接受，从观看体验判断可出一版发布库。此次反馈未指定具体分辨率、出口或观看时段，作为本轮现场体验意见记录。各用例的 RTP 序号、解码、实际帧间隔及背压后同一输出的恢复情况继续按实测分别记载。

### RKMPP f0429653 eth0 cli 360p hevc
沿用该板的摄像机输入命令和 VLC 端口 42992，输出 640×360、30 fps、6 Mbps CBR，进程 PID 3358578。跨度 120.133265152 秒，解码结果 hevc,640,360,3316，解码错误日志 0 行。出口缺包 0，发送过期 0，would_block 0，最大视频间隔 0.26887279 秒。capture kernel packets,drops (78645, 0)
。最后缺口后的恢复指标 null。匹配本轮 PID 和分辨率的 VLC 原生快照 2 张，首末像素变化已确认。

### f0429653-vlc-sdk-h2641080 三处帧时间戳补充
本轮抓包采样中最长视频 PES 间隔的墙钟 / PTS 为 0.733126163482666 / 0.7333333333333333 秒。对应间隔前后，原始 RTSP 20 个帧尾，最大到达间隔 0.130 秒，相邻时间戳重复 0 次；FFmpeg 中继 RTP 20 个帧尾，最大到达间隔 0.130 秒，相邻时间戳重复 0 次。该局部采样用于区分到达停顿与重复时间戳。

### f0429653 Windows sdk，1080p h264，VLC 回环
沿用同版本 sdk 摄像机 H.264 720p 供源 120 秒，输出 1920×1080、h264、30 fps、6 Mbps CBR、GOP 60，MPEGTS/RTP 127.0.0.1:42990。同一轮出口 forward_missing 0 span 126.49984788894653 max_datagram_gap 0.06734132766723633（时间单位秒），离线解码 codec,width,height,frames 为 h264,1920,1080,3456，解码错误日志 0 行。最大视频 PES 间隔的墙钟秒数 / PTS 秒数为 0.733126163482666 / 0.7333333333333333。VLC 供源期间匹配输出分辨率的原生快照 6 张，首末快照像素变化已确认。

### RKMPP f0429653 wlan0 cli 360p hevc
沿用该板的摄像机输入命令和 VLC 端口 42990，输出 640×360、30 fps、6 Mbps CBR，进程 PID 1920814。跨度 120.066635 秒，解码结果 hevc,640,360,3338，解码错误日志 0 行。出口缺包 40，发送过期 40，would_block 51，最大视频间隔 0.197153526 秒。capture kernel packets,drops (97808, 0)
。最后缺口后的恢复指标 {"media_packets":20370,"pes":1005,"duration_ms":41986.898239,"decoded_unique_pts":1005,"first_decode_ms":2.67618,"first_decoded_keyframe_ms":1893.177986}。匹配本轮 PID 和分辨率的 VLC 原生快照 3 张，首末像素变化已确认。

### f0429653 双出口 CLI 360p HEVC 的最长画面间隔
使用板端单调时钟与当前实时时钟的偏移将 CLI 事件和抓包对齐。eth0 最长 268.873 ms 内出现 3 个不同输入帧起始时间戳、输入相邻 RTP 序号前跳 5，间隔起点后 237.5 ms 出现 skip_missing_interval。wlan0 最长 197.154 ms 内有 4 个不同输入帧起始时间戳，无相邻序号跳变；起点后 177.4 ms 记录 fanout.pressure。两台板的时钟偏移采样变化均小于 0.004 ms。该记录展示事件先后，单独一次队列满载不能解释之前已形成的全部间隔。

### RKMPP f0429653 eth0 sdk 360p hevc
沿用该板的摄像机输入命令和 VLC 端口 42992，输出 640×360、30 fps、6 Mbps CBR，进程 PID 3369514。跨度 120.336188826 秒，解码结果 hevc,640,360,3397，解码错误日志 0 行。出口缺包 0，发送过期 0，would_block 0，最大视频间隔 0.291251195 秒。capture kernel packets,drops (79313, 0)
。最后缺口后的恢复指标 null。匹配本轮 PID 和分辨率的 VLC 原生快照 3 张，首末像素变化已确认。

### f0429653 Windows cli，1080p hevc，VLC 回环
沿用同版本 cli 摄像机 H.264 720p 供源 120 秒，输出 1920×1080、hevc、30 fps、6 Mbps CBR、GOP 60，MPEGTS/RTP 127.0.0.1:42990。同一轮出口 forward_missing 0 span 126.99651551246643 max_datagram_gap 0.06721258163452148（时间单位秒），离线解码 codec,width,height,frames 为 hevc,1920,1080,3463，解码错误日志 0 行。最大视频 PES 间隔的墙钟秒数 / PTS 秒数为 0.7336201667785645 / 0.7333333333333333。VLC 供源期间匹配输出分辨率的原生快照 6 张，首末快照像素变化已确认。

### RKMPP f0429653 wlan0 sdk 360p hevc
沿用该板的摄像机输入命令和 VLC 端口 42990，输出 640×360、30 fps、6 Mbps CBR，进程 PID 1936176。跨度 120.205023092 秒，解码结果 hevc,640,360,3302，解码错误日志 1 行。出口缺包 71，发送过期 71，would_block 45，最大视频间隔 0.575654451 秒。capture kernel packets,drops (95542, 0)
。最后缺口后的恢复指标 {"media_packets":13566,"pes":634,"duration_ms":28820.234581,"decoded_unique_pts":634,"first_decode_ms":37.111748,"first_decoded_keyframe_ms":653.776263}。匹配本轮 PID 和分辨率的 VLC 原生快照 2 张，首末像素变化已确认。

### RKMPP f0429653 eth0 cli 720p h264
沿用该板的摄像机输入命令和 VLC 端口 42992，输出 1280×720、30 fps、6 Mbps CBR，进程 PID 3380709。跨度 120.308405946 秒，解码结果 h264,1280,720,3465，解码错误日志 0 行。出口缺包 0，发送过期 0，would_block 0，最大视频间隔 0.512099587 秒。capture kernel packets,drops (83585, 0)
。最后缺口后的恢复指标 null。匹配本轮 PID 和分辨率的 VLC 原生快照 2 张，首末像素变化已确认。

### f0429653-vlc-sdk-hevc1080 三处帧时间戳补充
本轮抓包采样中最长视频 PES 间隔的墙钟 / PTS 为 0.4332864284515381 / 0.43333333333333335 秒。对应间隔前后，原始 RTSP 14 个帧尾，最大到达间隔 0.071 秒，相邻时间戳重复 0 次；FFmpeg 中继 RTP 14 个帧尾，最大到达间隔 0.070 秒，相邻时间戳重复 7 次。该局部采样用于区分到达停顿与重复时间戳。

### f0429653 Windows sdk，1080p hevc，VLC 回环
沿用同版本 sdk 摄像机 H.264 720p 供源 120 秒，输出 1920×1080、hevc、30 fps、6 Mbps CBR、GOP 60，MPEGTS/RTP 127.0.0.1:42990。同一轮出口 forward_missing 8070 span 142.40441846847534 max_datagram_gap 3.1466822624206543（时间单位秒），离线解码 codec,width,height,frames 为 h264,1920,1080,3495，解码错误日志 4 行。最大视频 PES 间隔的墙钟秒数 / PTS 秒数为 8.637028694152832 / -33806.24091111111。VLC 供源期间匹配输出分辨率的原生快照 6 张，首末快照像素变化未证实。

### RKMPP f0429653 wlan0 cli 720p h264
沿用该板的摄像机输入命令和 VLC 端口 42990，输出 1280×720、30 fps、6 Mbps CBR，进程 PID 1951841。跨度 119.968393514 秒，解码结果 h264,1280,720,3512，解码错误日志 4 行。出口缺包 9，发送过期 9，would_block 36，最大视频间隔 0.299746088 秒。capture kernel packets,drops (102805, 0)
。最后缺口后的恢复指标 {"media_packets":42898,"pes":2054,"duration_ms":74790.898736,"decoded_unique_pts":2054,"first_decode_ms":9.822349,"first_decoded_keyframe_ms":1844.631945}。匹配本轮 PID 和分辨率的 VLC 原生快照 2 张，首末像素变化已确认。

### RKMPP f0429653 eth0 sdk 720p h264
沿用该板的摄像机输入命令和 VLC 端口 42992，输出 1280×720、30 fps、6 Mbps CBR，进程 PID 3391901。跨度 120.633453982 秒，解码结果 h264,1280,720,3515，解码错误日志 0 行。出口缺包 0，发送过期 0，would_block 0，最大视频间隔 0.301902351 秒。capture kernel packets,drops (84105, 0)
。最后缺口后的恢复指标 null。匹配本轮 PID 和分辨率的 VLC 原生快照 3 张，首末像素变化已确认。

### f0429653 Windows C 示例 720p H.264 独立复验
与出现 9.345 秒间隔的原用例使用同一摄像机、同版程序与参数，120 秒供源结束并关闭抓包后分析。出口 44863 个 RTP 包，媒体序号缺失 0，离线解码 3466 帧、错误 0；最长视频 PES 墙钟间隔 443.618 ms，对应 PTS 差 443.389 ms。原始 RTSP 和 FFmpeg 转发帧尾在该间隔末段均集中到达。本次未复现 9.345 秒间隔，最初长间隔的具体归因仍未确定。

### f0429653 Windows 1080p HEVC C 示例初次抓包边界
HEVC 供源在 15:58:44 结束、调用方于 15:58:51 停止，但 dumpcap 至 15:59:08 才关闭。下一轮 720p H.264 中继在 15:58:52 启动，两个抓包时段重叠。此前按整个文件报告的 H.264 解码类型、跨时钟的负 PTS 差和错误数不能作为 1080p HEVC 用例的验收依据。已安排独占端口、抓包关闭后分析的同参数复验。

### RKMPP f0429653 wlan0 sdk 720p h264
沿用该板的摄像机输入命令和 VLC 端口 42990，输出 1280×720、30 fps、6 Mbps CBR，进程 PID 1968154。跨度 120.301857859 秒，解码结果 h264,1280,720,3493，解码错误日志 2 行。出口缺包 66，发送过期 66，would_block 44，最大视频间隔 0.334070014 秒。capture kernel packets,drops (101372, 0)
。最后缺口后的恢复指标 {"media_packets":7545,"pes":382,"duration_ms":17393.772488,"decoded_unique_pts":382,"first_decode_ms":0.436062,"first_decoded_keyframe_ms":55.381641}。匹配本轮 PID 和分辨率的 VLC 原生快照 2 张，首末像素变化已确认。

### RKMPP f0429653 eth0 cli 720p hevc
沿用该板的摄像机输入命令和 VLC 端口 42992，输出 1280×720、30 fps、6 Mbps CBR，进程 PID 3402921。跨度 120.363161041 秒，解码结果 hevc,1280,720,3501，解码错误日志 0 行。出口缺包 0，发送过期 0，would_block 0，最大视频间隔 0.328464194 秒。capture kernel packets,drops (83808, 0)
。最后缺口后的恢复指标 null。匹配本轮 PID 和分辨率的 VLC 原生快照 2 张，首末像素变化已确认。

### f0429653 Windows 1080p HEVC C 示例独占回环端口复验
实际参数 `win-camera-f0429653-example.exe sdk-camera 127.0.0.1 61884 h264 96 90000 127.0.0.1 42990 hevc 1920 1080 30 1 60 cbr 6000000 50000000`。示例、dumpcap、摄像机 FFmpeg PID 分别为 348、30784、32828；120 秒供源结束，5 秒后仍运行，调用方停止返回 0，抓包正常退出。出口 56935 包，无序号缺失，离线解码 HEVC 1920×1080 共 3501 帧，错误 0；最大视频 PES 间隔 599.961 ms，对应 PTS 差 600 ms。VLC 四张原生快照均为 1920×1080，首末像素不同。本次结果取代混入下一场数据的首次结果。

### RKMPP f0429653 wlan0 cli 720p hevc
沿用该板的摄像机输入命令和 VLC 端口 42990，输出 1280×720、30 fps、6 Mbps CBR，进程 PID 1983189。跨度 120.243159863 秒，解码结果 hevc,1280,720,3370，解码错误日志 1 行。出口缺包 44，发送过期 44，would_block 56，最大视频间隔 1.267521567 秒。capture kernel packets,drops (101073, 0)
。最后缺口后的恢复指标 {"media_packets":6658,"pes":320,"duration_ms":16662.823803,"decoded_unique_pts":320,"first_decode_ms":3.678962,"first_decoded_keyframe_ms":810.895084}。匹配本轮 PID 和分辨率的 VLC 原生快照 2 张，首末像素变化已确认。

### RKMPP f0429653 eth0 sdk 720p hevc
沿用该板的摄像机输入命令和 VLC 端口 42992，输出 1280×720、30 fps、6 Mbps CBR，进程 PID 3414471。跨度 119.772773511 秒，解码结果 hevc,1280,720,3352，解码错误日志 0 行。出口缺包 0，发送过期 0，would_block 0，最大视频间隔 1.217282898 秒。capture kernel packets,drops (80235, 0)
。最后缺口后的恢复指标 null。匹配本轮 PID 和分辨率的 VLC 原生快照 3 张，首末像素变化已确认。

### f0429653 两个板端 720p HEVC 样本的长间隔
无线 CLI 最长输出间隔 1267.522 ms，该窗口内只有 1 个新的输入帧时间戳。跨过窗口的相邻输入帧到达间隔 1293.840 ms，输入 RTP 时钟仅推进 115 ms，窗口内无输入 RTP 序号跳变；skip_missing_interval 出现在窗口开始后 1233.0 ms。有线 C 示例最长输出间隔 1217.283 ms，该窗口内同样只有 1 个新输入时间戳，跨窗相邻输入帧间隔 1250.324 ms、媒体时钟推进 115 ms，窗口内无输入序号跳变；skip_missing_interval 出现在 1185.8 ms。这两次明显停顿在各自板端的转码输入口已可观察到。

### RKMPP f0429653 wlan0 sdk 720p hevc
沿用该板的摄像机输入命令和 VLC 端口 42990，输出 1280×720、30 fps、6 Mbps CBR，进程 PID 2002834。跨度 120.166652615 秒，解码结果 hevc,1280,720,3491，解码错误日志 2 行。出口缺包 174，发送过期 174，would_block 50，最大视频间隔 0.296859123 秒。capture kernel packets,drops (100930, 0)
。最后缺口后的恢复指标 {"media_packets":10780,"pes":507,"duration_ms":22064.241234,"decoded_unique_pts":507,"first_decode_ms":17.582763,"first_decoded_keyframe_ms":1710.931081}。匹配本轮 PID 和分辨率的 VLC 原生快照 2 张，首末像素变化已确认。

### RKMPP f0429653 eth0 cli 1080p h264
沿用该板的摄像机输入命令和 VLC 端口 42992，输出 1920×1080、30 fps、6 Mbps CBR，进程 PID 3426499。跨度 120.338285029 秒，解码结果 h264,1920,1080,3483，解码错误日志 0 行。出口缺包 0，发送过期 0，would_block 0，最大视频间隔 0.600233161 秒。capture kernel packets,drops (83372, 0)
。最后缺口后的恢复指标 null。匹配本轮 PID 和分辨率的 VLC 原生快照 2 张，首末像素变化已确认。

### RKMPP f0429653 wlan0 cli 1080p h264
沿用该板的摄像机输入命令和 VLC 端口 42990，输出 1920×1080、30 fps、6 Mbps CBR，进程 PID 2021245。跨度 120.276604783 秒，解码结果 h264,1920,1080,3529，解码错误日志 1 行。出口缺包 125，发送过期 125，would_block 44，最大视频间隔 0.314607151 秒。capture kernel packets,drops (101889, 0)
。最后缺口后的恢复指标 {"media_packets":4764,"pes":226,"duration_ms":12330.566662,"decoded_unique_pts":226,"first_decode_ms":7.30279,"first_decoded_keyframe_ms":2034.614103}。匹配本轮 PID 和分辨率的 VLC 原生快照 2 张，首末像素变化已确认。

### RKMPP f0429653 eth0 sdk 1080p h264
沿用该板的摄像机输入命令和 VLC 端口 42992，输出 1920×1080、30 fps、6 Mbps CBR，进程 PID 3438829。跨度 120.795911471 秒，解码结果 h264,1920,1080,3518，解码错误日志 0 行。出口缺包 0，发送过期 0，would_block 0，最大视频间隔 0.500224955 秒。capture kernel packets,drops (84188, 0)
。最后缺口后的恢复指标 null。匹配本轮 PID 和分辨率的 VLC 原生快照 2 张，首末像素变化已确认。

### RKMPP f0429653 wlan0 sdk 1080p h264
沿用该板的摄像机输入命令和 VLC 端口 42990，输出 1920×1080、30 fps、6 Mbps CBR，进程 PID 2039387。跨度 120.469332992 秒，解码结果 h264,1920,1080,3520，解码错误日志 8 行。出口缺包 47，发送过期 47，would_block 69，最大视频间隔 0.475169533 秒。capture kernel packets,drops (104589, 0)
。最后缺口后的恢复指标 {"media_packets":14217,"pes":656,"duration_ms":26326.25838,"decoded_unique_pts":656,"first_decode_ms":30.671011,"first_decoded_keyframe_ms":41.788097}。匹配本轮 PID 和分辨率的 VLC 原生快照 2 张，首末像素变化已确认。

### RKMPP f0429653 eth0 cli 1080p hevc
沿用该板的摄像机输入命令和 VLC 端口 42992，输出 1920×1080、30 fps、6 Mbps CBR，进程 PID 3457032。跨度 120.558174183 秒，解码结果 hevc,1920,1080,3460，解码错误日志 0 行。出口缺包 0，发送过期 0，would_block 0，最大视频间隔 0.70563101 秒。capture kernel packets,drops (83483, 0)
。最后缺口后的恢复指标 null。匹配本轮 PID 和分辨率的 VLC 原生快照 2 张，首末像素变化已确认。

### RKMPP f0429653 动态增加和移除输出，摄像机，双 VLC
在 .229 执行 `/home/tang/mt-camera-f0429653/build/rkmpp_beta_minimal 192.168.130.229 192.168.96.122`，PID 3483457；RTP 61884，PT96、90 kHz，120 秒摄像机供源。VLC 使用正常 Qt 窗口 `vlc.exe --intf=qt rtp://@192.168.96.122:6200` 与端口 6204 的同类命令，接收 HEVC 原输出与动态 H.264（均为 1920×1080、25 fps、6 Mbps CBR）。供源约 30 秒输入 `add h264 6204 baseline`，返回 status=0、output_id=2，随后收到 RUNNING；约 72 秒输入 `remove 2`，返回 status=0 并收到 RETIRED，`list` 仍显示原 output_id=1 RUNNING。
按新增请求之前、请求到观察到退役、退役之后三个窗口统计：原端口分别 17997、25821、27845 包，序号连续，解码 2850 帧、错误 0；动态端口分别 0、25117、0 包，序号连续，解码 1007 帧、错误 0。原输出在观察到动态退役后继续 51.531 秒；VLC 原生快照原路 3 张、新增路 2 张，每路均确认画面变化。先停摄像机，观察 5 秒后由调用方停止示例，退出 0。

### RKMPP f0429653 wlan0 cli 1080p hevc
沿用该板的摄像机输入命令和 VLC 端口 42990，输出 1920×1080、30 fps、6 Mbps CBR，进程 PID 2058033。跨度 120.399292719 秒，解码结果 未取得，解码错误日志 未知 行。出口缺包 105，发送过期 105，would_block 47，最大视频间隔 1.436763393 秒。。最后缺口后的恢复指标 {"media_packets":29141,"pes":1388,"duration_ms":53797.065671}。匹配本轮 PID 和分辨率的 VLC 原生快照 2 张，首末像素变化已确认。Command '['ffprobe', '-v', 'error', '-select_streams', 'v:0', '-show_frames', '-show_entries', 'frame=pts,key_frame', '-of', 'json', 'captured.ts']' timed out after 90 seconds

### RKMPP f0429653 eth0 sdk 1080p hevc
沿用该板的摄像机输入命令和 VLC 端口 42992，输出 1920×1080、30 fps、6 Mbps CBR，进程 PID 3469863。跨度 119.806878954 秒，解码结果 hevc,1920,1080,3509，解码错误日志 0 行。出口缺包 0，发送过期 0，would_block 0，最大视频间隔 0.500043916 秒。capture kernel packets,drops (84905, 0)
。最后缺口后的恢复指标 null。匹配本轮 PID 和分辨率的 VLC 原生快照 2 张，首末像素变化已确认。

### f0429653 无线 CLI 1080p HEVC 完整离线复核
板端对 captured.ts 执行 ffprobe 逐帧统计超过 90 秒。保留同一份 87707076 字节出口 TS，在 Windows 以 `ffprobe -v error -threads 2 -select_streams v:0 -show_frames -show_entries frame=pts,key_frame:stream=codec_name,width,height -of json` 重新分析。解码 HEVC 1920×1080 共 3364 帧，返回 0；丢包相关解码错误日志 116 行。出口 RTP 缺失 105 包，最后缺口后持续发送 53.797 秒、29141 个媒体包。按 TS 最后 1388 个视频 PES 的 PTS 与解码帧交叉匹配，得到 1331 个可解码 PTS，其中 35 个关键帧。证实原输出在丢包后继续提供可解码画面。

### RKMPP f0429653 wlan0 sdk 1080p hevc
沿用该板的摄像机输入命令和 VLC 端口 42990，输出 1920×1080、30 fps、6 Mbps CBR，进程 PID 2077140。跨度 120.082628683 秒，解码结果 未取得，解码错误日志 未知 行。出口缺包 0，发送过期 0，would_block 39，最大视频间隔 1.499079441 秒。。最后缺口后的恢复指标 null。匹配本轮 PID 和分辨率的 VLC 原生快照 2 张，首末像素变化已确认。Command '['ffprobe', '-v', 'error', '-select_streams', 'v:0', '-count_frames', '-show_entries', 'stream=codec_name,width,height,nb_read_frames', '-of', 'csv=p=0', 'captured.ts']' timed out after 90 seconds

### f0429653 无线 C 示例 1080p HEVC 完整离线复核
板端逐帧解码超过 90 秒。使用同一份完整的 87742984 字节出口 TS，在 Windows 用与上一项相同的 ffprobe 逐帧解码命令完成验证，返回 0，确认 HEVC 1920×1080，3406 个可解码帧，其中 68 个关键帧，解码错误日志 0 行。该场发送遇阻 39 次，出口 RTP 未缺号、发送过期 0，VLC 验证见前项。

### f0429653 板端资源与收尾
24 场均为单路摄像机 H.264 720p 输入，CLI/C、H.264/HEVC、360p/720p/1080p 各组合分别运行 120 秒。按各轮 `ps` 的进程 `%CPU` 样本取平均，有线各场在单核的 21.5%–23.8%，无线为 21.7%–23.2%。有线最高采样 RSS 为 28572 KiB，无线为 31372 KiB；这些为进程采样，未覆盖 GPU 内存或长期增长。全部 24 场调用方停止返回 0。本组是纯视频用例，不产生 A/V 漂移指标。

### 摄像机 H.264 时序信令与无线出口计数
用本机 FFmpeg 对原始摄像机执行 `ffmpeg -nostdin -hide_banner -rtsp_transport tcp -timeout 5000000 -i rtsp://192.168.110.232:15104/rtp/34020000001320000071_34020000001320000071 -map 0:v:0 -an -frames:v 1 -c:v copy -bsf:v trace_headers -f null -`。SPS 给出 `frame_mbs_only_flag=1`、`pic_order_cnt_type=0`、`timing_info_present_flag=0`、`bitstream_restriction_flag=1`、`max_num_reorder_frames=0`。因此实际摄像机向解码器声明无需重排，也没有 VUI 固定帧率可供读取。另在无线交叉矩阵采集 2348 个网卡统计样本，wlan0 的 tx_packets 增加 1436887，tx_dropped 和 tx_errors 均无增加。这是设备级统计，不能推断 Wi-Fi 重传次数。

### 分层 B 帧回归基线，Windows f0429653

从现场摄像机制作 120 秒 H.264 1280×720、30 fps 分层 B 诊断样本，SHA256 为 `26ca9adb70ed9cbfe27895b383451f73c382cf53447593b920c4fc0a2653185d`。原摄像机为零重排，分层 B 是本次重编码引入的。FFprobe 读得 3600 帧。Windows FFmpeg 按原速复制到 RTP 61884，CLI 转 H.264 640×360、30 fps、6 Mbps CBR 至 42990。输入首四个 marker 的 90 kHz 时间戳为 1757309465、1757333465、1757321465、1757312465。将实测 marker 输入链接 f0429653 生产归档的观测器，第四个返回 10/1，复现与已知 30 fps 不符。出口实际 57912 包、序号缺口 0、解码 3574 帧、错误 0。可持续解码并不能排除此内部误判。供源自然结束，5 秒后由调用方停止 CLI，退出 0。

### Windows e5182797 分层 B 帧，H.264 720p30 到 360p30，6 Mbps CBR

使用与 f0429653 基线逐字节相同的 120 秒摄像机衍生样本、CLI 参数与采集端口。采集 57889 个出口 RTP 包，跨度 124.097 秒，序号缺口 0，最大数据报间隔 67.19 ms，离线解码 H.264 640×360 共 3573 帧、错误 0。源和抓包退出 0，源结束五秒后由调用方结束 CLI，退出 0。另在 RKMPP 用同组实测输入 marker 和样本 SPS 链接对应提交的生产归档；旧库第四个 marker 得到 10/1，新库第六个得到 30/1，与已知帧率一致。此项覆盖展示序误判，动态增删另行统计。

### Windows e5182797 原始摄像机 H.264 720p 到 360p30，6 Mbps CBR

FFmpeg 从 .232 摄像机 RTSP 经 TCP 取视频，按 `-map 0:v:0 -an -t 120 -c:v copy -f rtp -payload_type 96 -rtpflags send_bye` 发送至本机 61884；新版 realtime CLI 输出 MPEG-TS/RTP 到 42990。源退出 0，5 秒后调用方停止 CLI，退出 0。输出 54011 包，跨度 127.896 秒，缺序 0，最大数据报间隔 67.31 ms；FFprobe 完整解码 3360 帧，识别 H.264 640×360，错误 0。源 SPS 的 max_num_reorder_frames 为 0。

### RKMPP e5182797 分层 B，H.264 720p30 到 360p30，6 Mbps CBR

.229 使用同一 SHA256 的 120 秒摄像机衍生样本，FFmpeg 原速复制到 lo:61884，CLI PID 3621874，输出 MPEG-TS/RTP 到 lo:42990。发送、CLI 和抓包 PID 分别为 3621883、3621874、3621873。合计采集 80378 个输入和输出 UDP 包，内核抓包丢弃 0；出口 9645 个 RTP 包、缺序 0，跨度 125.323 秒，解码 3581 帧 H.264 640×360。ffprobe 退出 0，stderr 唯一一行为 MPP 初始化提示 `client 12 driver is not ready!`。停源后调用方停止 CLI，退出 0。

### e5182797 动态测试首次尝试，Windows RTSP 转 RTP 供源

.229 C 示例 PID 3631490，抓包 PID 3631489，Windows FFmpeg 经 TCP 拉取同摄像机后复制到 .229:61884。示例在新增前结束；原错为 `raw RTP video signaling probe reached analysis limit before complete parameter sets; matching_rtp_packets=2381 matching_datagram_bytes=2764256 parameter_sets=sps,pps`。报错同时列出了 SPS/PPS，单凭这条日志不能判定缺少哪项准备事实。本轮未覆盖动态操作，另用原验收的摄像机原生 RTP 出口独立复验。

### RKMPP e5182797 原生摄像机 RTP 动态增删输出

.232 摄像机原生 H.264 720p 持续发送 120 秒至 .229 eth0 的 61884，运行 `/home/tang/mt-camera-e5182797/build/rkmpp_beta_minimal 192.168.130.229 192.168.96.122`，PID 3640273，tcpdump PID 3640272。Windows 双 VLC 正常 Qt 窗口播放 `rtp://@192.168.96.122:6200` 与端口 6204。原 HEVC 输出和新增 H.264 输出均为 1920×1080、25 fps、6 Mbps CBR。输入 `add h264 6204 baseline` 成功，输出 2 进入 RUNNING；约 42 秒后 `remove 2` 成功并收到 RETIRED；两秒后 `list` 仅有原输出 1 RUNNING。

按新增前、从新增至删除后 list、list 之后三个抓包窗口，原端口分别收到 15639、26800、30158 包，共 72597 包，缺序 0；新增端口分别为 0、25229、0 包，缺序 0。原输出在 list 后继续 55.58 秒。两路离线解码分别为 HEVC 2881 帧、H.264 1004 帧，均退出 0；各有一条 MPP 平台初始化提示，无视频解码错误。原路 3 张、新增路 2 张 VLC 原生快照均为 1920×1080，每路 RGB 像素哈希均变化。抓包内核丢弃 0。先停止摄像机，随后调用方结束示例，退出 0。

### 2026-12-14 e5182797 portable 原生摄像机回归

.229 SDK 位于 /home/tang/packages/media-transcode-beta-rkmpp-e5182797-20261214。CMake 显式指定 GCC 12.4 的 C 编译器后，原三份归档及 CLI 哈希未变。SDK、portable、归档校验通过，归档 SHA256 为 d901221b0b600b858f83d646b7c9cb317ba4a2edbc9b3421bfe2eca4ea1e59c6。进入 dist 下的 portable 目录运行：

~~~bash
env -u LD_LIBRARY_PATH -u LD_PRELOAD -u LD_AUDIT bin/media_transcode_realtime_video_cli --media-id portable55 --input-type rtp --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 60000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-codec h264 --width 640 --height 360 --fps 30 --rc cbr --bitrate 6000 --gop 60 --no-audio --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42992 --egress-capacity-bps 50000000 --sdp /tmp/mt55-portable.wOEhtv9I/out.sdp
~~~

.232 原生 H.264 720p 摄像机经 startSendRtp 发送 120 秒，CLI PID 696772，进程映射确认加载 portable/lib/libavcodec.so.62。VLC PID 3840，运行 vlc.exe --no-one-instance --intf=qt rtp://@192.168.96.122:42992。20、65、110 秒的原生快照均为 640×360，RGB 哈希不同。运行中平均进程整机 CPU 3.24%，工作集由 27578368 增至 29753344 字节。先 stopSendRtp，随后调用方 SIGINT，CLI 报停止成功，编码包推入和取出均为 13516，资源预留与释放均为 55999。无音频。本轮未抓包，快照仅验证采样时刻画面变化。

### 40c1b4b8 Windows 原生摄像机经 FFmpeg 转发

FFmpeg PID 18116，CLI PID 28780，VLC PID 13144。沿用 .232 摄像机，运行以下命令。

~~~text
ffmpeg.exe -nostdin -hide_banner -rtsp_transport tcp -timeout 5000000 -i rtsp://192.168.110.232:15104/rtp/34020000001320000071_34020000001320000071 -map 0:v:0 -an -t 120 -c:v copy -f rtp -payload_type 96 -rtpflags send_bye rtp://127.0.0.1:61884?pkt_size=1200
media_transcode_realtime_video_cli.exe --media-id portable55 --input-type rtp --video-rtp-url rtp://127.0.0.1:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 60000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-codec h264 --width 640 --height 360 --fps 30 --rc cbr --bitrate 6000 --gop 60 --no-audio --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 42990 --egress-capacity-bps 50000000 --sdp mt55win.sdp
vlc.exe --intf=qt --no-one-instance rtp://@127.0.0.1:42990
~~~

供源 120 秒后 FFmpeg 退出 0，观察 5 秒后由调用方停止 CLI，退出 0。20、65、110 秒的三张 VLC 快照均为 640×360，像素不同。编码包推入和取出均为 13561，errors、stalledIntervals、droppedBuffers 均为 0；平均进程整机 CPU 0.499%，初始和峰值工作集 55119872、180199424 字节。无音频。此实流未人为延迟 SPS。

### 40c1b4b8 RKMPP 转发输入启动和动态操作

在 .229 链接真实 core 归档，先输入之前采集的六个分层 B 帧尾时间戳再绑定样本 SPS，释放四个展示时刻得到 30/1；绑定前通知 discontinuity 后释放 0 项、无帧率。属于观测器定向检查。

现场沿用上节 FFmpeg 命令，目的改为 192.168.130.229:61884，PID 30688。运行 /home/tang/mt-camera-40c1b4b8/build/rkmpp_beta_minimal 192.168.130.229 192.168.96.122，PID 778199。VLC PID 30524、11800，使用 vlc.exe --intf=qt --no-one-instance rtp://@192.168.96.122:6200 及端口 6204。30 秒 add h264 6204 baseline，输出 2 进入 RUNNING；72 秒 remove 2，输出 2 进入 RETIRED，76 秒 list 仅输出 1 RUNNING。两次命令均返回 0。原路三张、新增路两张原生快照均为 1920×1080，像素不同。源 120 秒退出 0，调用方停止示例后退出 0。

最后运行快照 encoded=6565/6565、errors=0、整机 CPU 2.172%、峰值 RSS 30769152 字节。出现 29 条 complete_keyframe_received 记录，多次跳过缺失时间区间。实测确认启动及动态操作成功，此轮不能证明画面全程流畅，未采集双端包序，无法仅凭日志归因。

### 2026-12-14 RKMPP 40c1b4b8 portable

在 .229 的 /home/tang/packages/media-transcode-beta-rkmpp-40c1b4b8-20261214/dist/media-transcode-beta-rkmpp-40c1b4b8-20261214-portable-aarch64 运行上文 e5182797 portable 的同规格命令，SDP 改为 /tmp/mt55-portable.cUtzg3rt/out.sdp。CLI PID 796171，正常 VLC PID 26108，摄像机原生 RTP 供流 120 秒。进程实际加载包内 libavcodec.so.62。三张快照 640×360，RGB 哈希不同。SDK、portable 清单及归档校验通过，旧 r3 包 lib 名称全部覆盖。压缩包 SHA256 为 6ad2f9154a062364f68807763ac74c8c495393e37ec2b3ec5b6dae4d9ee87981。

停源后调用方停止，CLI 报停止成功，编码包 13758/13758，平均进程整机 CPU 2.968%，工作集从 27484160 到 29233152 字节，errors 和 droppedBuffers 为 0。共 3 条恢复关键帧记录。stalledIntervals 在 cpuSamples 500 和 520 时递增，两次 encodedPacketsPushed 均为 13754，最终排空到 13758。无同步抓包，无法精确划定两次停滞相对停源的时间。动态示例和此轮的输入路径、输出规格、程序均不同，恢复次数不可单独归因于中转。

### 40c1b4b8 portable 同机时间对齐

沿用上节 CLI 与 VLC 命令，SDP 改为 /tmp/mt55-portable.7J3y693a/out.sdp。CLI 826185、VLC 24116、tcpdump 826184、日志观察进程 826186。使用 tcpdump -i eth0 -nn -tt -l -s 64 'udp dst port 61884 or udp dst port 42992'，按板端系统时间对齐 CLI 报告到达时刻。输入 35042 包、跨度 120.140 秒、最大包间隔 291.08 ms；输出 72669 包、最大包间隔 68.34 ms，内核抓包丢弃 0。4 次 stalledIntervals 增量均在最后一个输入包之后，偏移 5.190、10.210、15.228、20.246 秒，此时 encodedPacketsPushed 均为 13773。先停源，后调用方停止 CLI，日志确认停止成功。该指标在等待输入时也会递增。数据报连续性不等同于视频帧连续性，本轮结果仅解释这次计数。

### 2026-12-14 发布版 40c1b4b8 有限探测失败

.229 使用前述 portable CLI 360p30 H.264 6 Mbps CBR 命令，PID 872187，SDP 在 /tmp/mt55-portable.DpV4mMy4。Windows FFmpeg PID 16148，从 .232 RTSP 经 TCP 复制 120 秒到 .229:61884，VLC PID 29768 接收 42992。tcpdump PID 872186 在 eth0 按 128 字节截取头部；socket 监测 PID 872188。CLI 在出画前失败，waiting_for=source_cadence，SPS、PPS 已齐，重排上界 0，展示样本 1/4，收到 1758 包。源退出 0，抓包 40000 包，内核抓包丢弃 0。

以前 1758 包的实测序号、时间戳、SSRC、marker、到达时间重放发布版生产重排器，只交付头 65 包、1 个不同展示时间戳。首个缺口后的到期点距首包 5006831 微秒，超过分析期限 5000000 微秒。其后有连续 664 包含 50 个不同帧尾。输入存在缺序，有限观察的截止逻辑使有效区间未获检查。此处只定位准备失败，不用于归因运行阶段的出口缺包。

参考 GStreamer rtpjitterbuffer 的等待到期后按丢失继续与 FFmpeg rtpdec.c 的排序出队策略。有限探测结束只检查已经缓冲的连续段，逐段重置，不拼接缺口前后样本；复用原接收线程和有界缓存，显式输入期限及全局打开时间保持原约束。

### 20fe8a4b Windows 摄像机实流回归及板端定向重放

Windows 沿用 40c1b4b8 的 120 秒 FFmpeg 转发、CLI 和正常 VLC 命令，SDP 换为 ing20fewin.sdp。FFmpeg PID 34104、CLI 29080、VLC 13468。源退出 0，5 秒后调用方停止 CLI，退出 0。编码包 13760/13760，错误、停滞、丢弃缓冲均为 0，平均整机 CPU 占用 0.452%，峰值工作集 180658176 字节。三张 640×360 原生快照 RGB 哈希各异。

另将 20fe8a4b 的重排实现与原版未改动的观测器链接，复用上述 1758 个包头。初次测试驱动先绑定 SPS 再观察首包，首包重置信令使结果无效。改为与生产一致的先观察、后绑定，截止前得到 1 个展示样本，按段释放 63 包得到 2 个，下一段 250 包独立得到 4 个，观测值为 1000/39。只验证重排及观测逻辑，不等同于完整 CLI 启动验收。

### 40c1b4b8 无线 C 示例的原始截止时间核对

将 .229 已校验 portable 临时解包到 .232 的 /tmp/ingress232.G69Zu2lR，复核归档与清单。执行 bin/realtime_beta_c sdk-camera 192.168.110.232 61884 h264 96 90000 192.168.96.122 42990 h264 640 360 30 1 60 cbr 6000000 50000000（PID 926269）。原生摄像机供流 120 秒，VLC PID 2764 接收 42990。tcpdump -i any -s 0 -B 12288 -w wire.pcap 'udp dst port 61884 or udp dst port 42990'（PID 926268）。先停源，再由调用方停止示例。抓包内核丢弃 0，输入无前向序号空洞，输出缺 75。发送器 would_block 44、可写等待 44，过期未提交 75，其中预约阶段 71（激活前 42、同批遇阻后 29），等待可写 1、物理仲裁不可行 2、提交前 1。无迟提交。

首个同批遇阻后过期的序号 6597，预约采样比最晚开始时间晚 0.973441 ms。另一序号 6665 的最晚开始为 13336195201 ns，批次激活为 13336232511 ns，晚 37.31 微秒。其所需服务 216960 ns，原截止 13336412161 ns，激活时剩余 179650 ns。这两个样本均符合原截止约束，不能推出所有过期由无线导致。最长两个 PES 间隔为 966.3、728.4 ms，窗口内均无出口缺包；相应输入帧起始间隔 1025.5、811.4 ms，分别从输出间隔开始前 108.3、139.5 ms 延伸到开始后 917.2、671.9 ms。另有 62 次 fanout.pressure。该记录不反推旧版某一次空洞的原因。

### 20fe8a4b RKMPP 回放跨代失败

.229 完整构建后以生产归档再次重放 1758 个包头，截止前 1 个样本，释放长度 63、250 的两段依次得到 2、4 个样本。随后运行与 40c1b4b8 相同规格的转发实流，CLI PID 971510，FFmpeg 36104，VLC 11412，tcpdump 971509，socket 监测 971511。分析阶段已通过。首缺口 first_missing=3135 resumed=3395，generation 0→1，收到完整关键帧后报 InvalidArgument: RTP video generation has no forward ingress interval，编码包为 0。抓包 40120 包，内核抓包丢弃 0。原始 marker 3128、3396、3458 的板端到达时间均递增，准备回放却以同一 runtimeOriginNs 代替物理收包时刻。516f4160 让协议包携带原观察时刻，重排和活动时钟继续使用回放调度时刻。

### Windows 516f4160 首次断序后恢复

沿用上文 Windows FFmpeg 120 秒 RTSP 复制命令（PID 27192），改发 .229:61984。板端 Python UDP 中继 PID 1012011 绑定 192.168.130.229:61984，以 recvfrom(65535) 取 PT96，首个 marker 后仅跳过下一包（序号 2745），其余原样 sendto 192.168.96.122:61884。收到 39546 包。CLI PID 5580，绑定 192.168.96.122:61884，SDP 为 time516win.sdp，其余与前述 Windows 360p30 命令一致，VLC PID 29128。

准备回放 1746 包，跨度 5134 ms。缺口 2745 后另有 2750 到 3110 的跳变，generation 从 0 增至 1，随后收到完整关键帧并恢复出流。源退出 0，5 秒后调用方停止 CLI，退出 0。编码包 7859/7859，errors=0，平均整机 CPU 0.443%，峰值工作集 180301824 字节。三张原生快照均为 640×360，RGB 哈希不同。全程 51 次重排缺口、27 次恢复关键帧、14 次分支背压；停滞计数分别在编码包 7039 和 7855 时增加，首次之后编码继续。该测试覆盖多次缺口，不能把全部缺口归因于手动跳包。

### 40c1b4b8 有线 C 示例负载对照

首次尝试时原 portable 路径已不存在，接收程序未启动，停源后改用 SHA256 与清单一致的 SDK bin/realtime_beta_c。运行参数同无线记录，监听 192.168.130.229:61884，输出到 192.168.96.122:42992。CLI 示例 PID 1036916，VLC 36660，tcpdump 1036915（eth0），实际 libavcodec 来自 /home/tang/ffmpeg-rkmpp-bfe755c0。摄像机供流 120 秒，停源后调用方停止。板端同时全核编译 516f4160，本轮仅作负载诊断。

抓包内核丢弃 0，输出 PES 3450，最长间隔 160.7 ms，未重现旧版 934 ms。出口序号缺 157，未提交过期 157，迟提交 6，would_block 0。预约时已过期 147，其中激活前 14、激活后 133；仲裁前 7、物理服务不可行 3。序号 2461 预约采样比最晚开始晚 624523 ns；16820 的激活时刻已超过前缀完成上限 225698 ns。说明无套接字背压时也能出现过期。因编译负载不同，不能直接用两轮计数比较网卡。另一次等待打包诊断期间的 .229 接收 PID 1045768 因 0 输入包超时退出，不计验收。

### 516f4160 .229 自然转发对照

运行与 20fe8a4b 相同的 120 秒 FFmpeg 摄像机转发命令。CLI PID 1051372，FFmpeg 25080，VLC 31580，eth0 全长抓包 1051371，socket 采样 1051373。准备 268 个 RTP 包，跨度 30 ms，未触发准备期断序。三张 VLC 快照均为 640×360，像素不同。源退出 0，调用方停止 CLI 成功。编码包 9283/9283，errors=0、stalledIntervals=4，平均整机 CPU 3.617%，峰值工作集 28770304 字节。出口过期未提交和缺号均为 14，would_block=0。

抓包内核丢弃 0。10:29:58.806 起最长视频 PES 间隔 7.005 秒。期间虽有 175 个输入时间戳，连续七个 H.264 IDR 的 FU-A 各只收到 64 片，均有开始位但无结束位，末片序号分别为 38283、38618、38955、39294、39634、39972、40311，紧接的缺号与七条重排日志吻合。下一 IDR 从 40586 到 40661 共 76 片，含结束位；10:30:05.754 报完整关键帧恢复，随后视频恢复。该窗口在接收网卡抓包点已缺关键帧尾部，无法仅凭接收侧定位更上游的丢失点。

### 516f4160 RKMPP 首次断序回放跨代恢复

Windows FFmpeg PID 28932 使用上文 120 秒复制命令，目的改为 .229:61984。板端中继 PID 1062020，Python UDP 绑定 192.168.130.229:61984，recvfrom(65535) 接收 40339 包，在首个 PT96 marker 后从 2657 起跳过 260 个收到的包，其他包原样 sendto 192.168.130.229:61884。CLI PID 1062018，沿用 .229 的 360p30 6 Mbps CBR 命令，VLC PID 1468 显示 42992，tcpdump 1062017 在 any 全长抓包，socket 采样 PID 1062019。

准备 1663 包，跨度 5008 ms；实际 first_missing=2657 resumed=3079（422 个序号，额外缺口不归因于受控跳包），generation 0→1 后收到完整关键帧。原错误未重现。出口 3078 个视频 PES，缺序 0、过期 0、would_block 0，三张 VLC 640×360 快照像素不同。最大 PES 间隔 1.0333 秒，期间输入时间戳仍推进，日志另报 7364 至 7368 的缺口及其后关键帧恢复。源退出 0，调用方停 CLI 成功，编码包 12391/12391，errors=0、stalledIntervals=2、平均整机 CPU 4.679%、峰值工作集 32874496 字节。证明缺口后恢复出流，不保证每个帧间隔连续。
