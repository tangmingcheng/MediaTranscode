# HDMI IN 实时转码进度

## 2026-12-17 验收矩阵

当前命令见[实时转码指南](guide/transcode.md#hdmi-输入)。下表按物理输入、生产 CLI 和本机 VLC 的完整路径区分证据。编号对应下文实测记录。各轮使用的提交不同，不能据此判定最新提交整体验收通过。

| 输出 | 接收器确认有音频 | 接收器确认无音频 |
|---|---|---|
| MPEG-TS/UDP | 第 124 轮正式 CLI 动态双轨、丢图保持 22，第 57 轮 C API 播放，第 62 轮诊断版声画对照 | 第 85 轮 VLC 时钟更新，丢图 5→5，发送无超期 |
| MPEG-TS/RTP | 第 120 轮 VLC 双轨及动态画面，第 121、122 轮指定 MP4 有不同动作，源端 mpv 存在丢帧，未证明流畅度 | 第 123 轮接收器无音频，VLC 单轨动态画面，两端采样无跳号。第 84 轮恢复音频后退出 |
| 裸 RTP | 第 111 轮按接收端 100 Mbps 规划，双轨采样无跳号、无超期，VLC 丢图 10，仍需核对播放同步。第 112 轮 Windows 预检失败，第 113 轮修复后通过预检。第 116、117 轮同场观测显示 DAG 输入至 RTP 偏差变化小于 0.41 ms，仍需区分桌面与接收器偏差 | 第 107、109 轮按千兆规划时板端缺包，第 108 轮缓冲试验已撤销。第 110 轮按 100 Mbps 规划，未观察到发送超期和队列丢包 |
| RTSP/TCP | 第 70、71 轮双轨播放、停服和同址重开。第 70 轮丢 1 个音频缓冲 | 第 91 轮 VLC 单轨播放，丢图 1 帧，音频恢复后发布和读取会话均释放 |

- 纯视频以接收器报告 `audio_present=0` 为准。静音 PCM 保留音轨，显式关闭音频不能作为纯视频探测证据。
- 拔线、无信号启动、同一标识恢复见下文 0660a3c7 的 2598221、2607749 和 2626208。第 47、48 轮分别覆盖发布拒绝和 PCM 独占重开。第 124 轮源端停止播放后接收器仍有音频。
- 第 81 轮确认 HDMI-1 切换分辨率时失锁并释放设备。第 84 轮验证音频出现。仅音频消失、采样率变化及末帧缓冲归还失败仍需验证。
- 第 72、73 轮区分 Windows RTSP 断连与拒绝发布。第 74、75 轮验证裸 RTP 空闲报告修订。第 77、78 轮核对 Windows 与 AArch64 公共布局。第 88 轮 Windows 网络源裸 RTP 发送零超期，未消除 RK3588 实机上的超期。

## 早期实测记录（保留当时的路径、命令和结论）

桌面主机的 HDMI 输出直连 RK3588 的 HDMI IN。桌面可以播放视频，也可以显示其他动态内容。设备参数由采集适配器解析。此板当前的标识是 `/dev/video11`。

以下命令在板端运行。先在接收机的 VLC 打开 `udp://@:62148`。命令中的接收地址和出口容量来自本次部署。

```bash
./build/media_transcode_realtime_video_cli \
  --media-id hdmi-desktop --input-type hdmi --input /dev/video11 \
  --output-layout mpegts --output-transport udp \
  --output udp://192.168.96.122:62148 --egress-capacity-bps 1000000000 \
  --video-codec h264 --width 1920 --height 1080 --fps 60 \
  --rc cbr --bitrate 8000 --gop 60 \
  --audio-codec aac --audio-rc cbr --audio-bitrate 128
```

### 早期观测行为

- **视频诊断**。将上例最后一行替换为 `--no-audio` 后，VLC 已显示真实桌面和变化的画面。驱动检测到音频，因此该试验只覆盖显式关闭音频的模式。实测出队帧率有波动，接收画面出现过损坏，尚未通过验收。
- **音视频**。在 7f4d334c 上执行上例，CLI 选择 h264_rkmpp（BGR24、zero_copy=false）；MPP 读回 1080p60、CBR 8 Mb/s、GOP 60。CLI 随后在预检以状态 1 退出，视频设备无持有者，PCM 为 closed。首次执行漏传 --media-id，在参数解析阶段退出（状态 2）。补齐参数后复现启动错误 `A/V startup requires a prepared input retention product`。板端适配器已验证单调时间戳，启动资源规划可区分帧与包。仍需从设备事实生成同步启动预算，将原始帧接入共同时间线和释放节点，并实测 VLC 声画同步。
- **RTSP**。已用 FFmpeg 向板端 MediaMTX 发布并用本机 VLC 拉流。板端发布地址为 `rtsp://127.0.0.1:8554/hdmi`，VLC 拉流地址为 `rtsp://192.168.130.229:8554/hdmi`。独立故障测试中，拒绝发布发生在写头阶段，已发布后断连发生在写包阶段。项目 CLI 的通用 RTSP 输出尚待接入。
- **设备占用与释放**。在提交 754c0784 上，使用 `arecord -D hw:CARD=rockchiphdmiin,DEV=0 -t raw -f S16_LE -r 44100 -c 2 > /dev/null` 占用 PCM 后运行上述音视频命令，CLI 在预检报告 open HDMI capture PCM hw:3,0: Device or resource busy (native=16) 并以状态 1 退出。视频设备随后无持有者，清理录音进程后 PCM 为 closed。另用纯视频诊断命令主动停止并重开两次，均以状态 0 退出，设备占用与图载荷计数均归零。
- **运行中切换分辨率**。在版本 754c0784 上，桌面 HDMI-1 从 1080p60 切换为 720p60，接收器读回 1280×720。纯视频 CLI 报告 `HardwareUnavailable: HDMI source changed; reopen capture with the newly detected timing` 后自行退出（状态 1），设备无持有者。维持 1080p 输出规格重新打开 720p 输入时，planner 因直接编码要求源尺寸与目标一致而拒绝启动。测试结束已恢复原 1080p60 模式。
- **缩放修复复测（7031d3f3）**。桌面切换到 720p60 后，板端确认输入为 1280×720，并使用原设备标识将纯视频放大至 1080p，按 H.264 CBR 8 Mb/s、GOP 60 输出 MPEG-TS/UDP。VLC 读回 1920×1080，约 3 秒内显示帧从 450 增至 551，累计丢失帧均为 16。输出声明为 60 fps，实测尚未证明持续满帧。恢复原桌面模式后 CLI 正确报告源变化，释放全部图载荷。
- **画面底部条纹定位**。板端对同一帧 1920×1080 BGR24 桌面采集数据执行 FFmpeg 单帧 H.264 RKMPP 编码（CBR 8 Mb/s、GOP 60）及软件解码。底部第 912 至 1079 行的采样相邻行平均绝对差在编码前为 4.222，解码后为 3.314，对应位置的编解码平均绝对误差为 2.887。该帧在独立编码后仍保有底部行间细节。生产 DAG、连续编码及网络接收仍需逐段比对。板端记录为 hdmi-local-codec-row-comparison.txt。
- **接收器确认无音频（1ae98b3f）**。桌面端运行 `xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi`，229 读回 1080p60、audio_present=0、audio_rate=44100。沿用上例含 AAC 参数的 CLI 命令，PID 1308669 在视频输出分支启动时报告 `NotInitialized: encoded fanout requires its planned packet layout and IDR contract`，退出码 1，未进入 VLC 播放。进程在首次资源采样前已退出。桌面恢复 output_hdmi_dvi=auto 后接收器读回 audio_present=1。视频设备无持有者，PCM 为 closed，临时日志已清理。
- **自动纯视频复测（2c18d40e）**。重复上项 force_dvi 和含 AAC 参数的 CLI 命令。229 确认 audio_present=0，本机以 `D:\VideoLAN\VLC\vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=63427 --http-password=hdmi-probe udp://@:62148` 接收，仅检出 H.264 1920×1080、标称 60 fps。两次采样间隔约 2 秒，显示帧 221→300，丢失帧 11→11。CLI PID 1321242 在第 1、20 秒的累计 CPU 分别为 62.0%、69.5%，RSS 为 22824、26036 KiB，日志出现 skip_missing_interval。第 38 秒主动 SIGINT 后退出码 0。未核验条纹或持续满帧，运行期队列趋势未取得。恢复 auto 后 audio_present=1；视频设备、PCM、VLC PID 31788 和临时日志均已清理。
- **驱动序号诊断（91cfb7af）**。按上例将音频参数替换为 `--no-audio`。首次 PID 1330905 的 shell 管道无法等待父 shell 启动的 CLI，wait=127，未取得退出摘要；重测前确认进程已退出。重测 PID 1334342 在 5、10、15 秒的累计 CPU 为 66.2%、68.0%、67.4%，RSS 为 26732、28660、28660 KiB。主动 SIGINT 后 CLI 退出码 0，视频设备无占用，PCM 为 closed。采集出队 781 帧，驱动序号 0 至 780 连续，帧率节点却报告 352 次 skip_missing_interval；其中一次 PTS 差为 16669 微秒。该标记不能直接计作丢帧。未启动 VLC，本轮只验证采集端，临时日志已删除。
- **固定轮询截止时间复测（e1640dd1）**。沿用上项 1080p60、CBR 8 Mb/s、GOP 60 的 MPEG-TS/UDP 命令和 15 秒主动停止条件，CLI PID 1343766。第 5、10、15 秒累计 CPU 为 64.4%、65.8%、67.4%，RSS 为 26724、28652、28652 KiB。出队 735 帧，序号 0 至 734 连续，skip_missing_interval 为 344 次。前次同条件出队 781 帧，本次未显示吞吐改善。SIGINT 后退出码 0，视频设备释放，PCM 为 closed，临时日志已删除。两次均未测量首末帧的采集跨度，不能以观测窗口计算准确的采集帧率。
- **驱动采集基准**。在 229 执行 `v4l2-ctl -d /dev/video11 --stream-mmap=4 --stream-count=600 --stream-to=/dev/null --verbose`，PID 1348055 正常退出 0。首帧和末帧序号为 0、599，驱动单调时钟的帧结束时间戳分别为 1983200.895153 s、1983210.878580 s。599 个间隔共 9.983427 s，平均 59.9994 fps，每帧 6220800 字节。该结果覆盖设备到直接出队，未经过 DAG、编码器或 VLC。测试后视频设备无占用，PCM 为 closed，未保存画面，临时日志已清理。
- **生产 CLI 采集速率（12a58a30）**。使用上述显式关闭音轨的 1080p60 H.264 CBR 8 Mb/s MPEG-TS/UDP 命令，PID 1354280。首末帧驱动 PTS 分别为 1983294629357、1983310696181 微秒，756 帧的 755 个间隔共 16.066824 s，实际交付 46.9912 fps，驱动序号连续。skip_missing_interval 共 368 次。第 5、10、15 秒累计 CPU 为 70.6%、69.3%、70.0%，RSS 为 26312、28240、28240 KiB。主动 SIGINT 后以 0 退出，视频设备释放，PCM 为 closed，临时日志已删除。本次未启动 VLC。
- **历史帧缓冲预算复测（74492a9e）**。沿用上一项 CLI 命令与主动停流条件。采集预算加入帧率节点保留的上一帧后，PID 1365763 实际交付 903 帧，首末 PTS 为 1983475264353、1983491347831 微秒，902 个间隔共 16.083478 s，平均 56.0824 fps。序号不连续次数为 0，skip_missing_interval 共 348 次。第 5、10、15 秒累计 CPU 为 67.0%、70.2%、69.9%，RSS 为 27140、28248、28248 KiB。本轮高于前次 46.9912 fps，仍低于直接采集的 59.9994 fps。主动 SIGINT 后退出码 0，视频设备释放，PCM 为 closed，未启动 VLC，临时日志已清理。
- **缓冲持有峰值（8c112056）**。沿用前项显式关闭音轨的 CLI 命令，PID 1374182。实配 5 个 V4L2 缓冲，同时借出峰值为 4；在峰值时池内仅有 1 个未借出。共交付 857 帧，首末 PTS 1983597582125、1983613665606 微秒，平均 53.2223 fps，驱动序号连续。运行时出现 346 次 skip_missing_interval。第 5、10、15 秒累计 CPU 为 69.4%、70.0%、70.1%，RSS 为 27192、28488、28488 KiB。峰值未与具体缺帧时间关联。主动停流后退出码 0，视频设备释放，PCM 为 closed，无临时日志残留。
- **发布前缓冲复测（88b8902b）**。沿用上项 CLI 命令，PID 1382193，实配 6 槽，借出峰值 5 槽。935 帧首末驱动 PTS 为 1983722316580、1983738383390 微秒，平均 58.1323 fps，序号连续，skip_missing_interval 为 305 次。第 5、10、15 秒累计 CPU 为 68.4%、69.9%、69.8%，RSS 为 27188、28560、28560 KiB。主动停流退出码 0，视频设备已释放，PCM 为 closed，临时日志已清理。此为未开启 VLC 的短时诊断，尚不能证明持续满帧。
- **裸 RTP 诊断（88b8902b）**。沿用上项 HDMI CLI 命令，将输出布局、目的地替换为 `--output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62152 --sdp /dev/shm/hdmi-rtp.qgd1y1/output.sdp`，保留 --no-audio。板端 PID 1388605，约 45 秒后主动停流。VLC 命令为 `D:\VideoLAN\VLC\vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=63427 --http-password=hdmi-probe %TEMP%\hdmi-rtp-qgd1y1.sdp`。VLC 识别 H264/90000（PT 96），两次采样解码和显示均为 0。输出分支报告 RTCP sender report exceeded maximum lateness，板端统计已提交 3054 个 RTP 和 1 个 RTCP 数据报。CLI 主动停止时退出码 0。第 2、45 秒 CPU 为 55.5%、13.2%，RSS 为 26860、30028 KiB。设备和 VLC 已释放，两端临时 SDP 和日志已清理，诊断摘要保存在 229。
- **裸 RTP 发送端超时复测（fd63a13f）**。沿用上项裸 RTP 命令，SDP 位于本轮目录 /dev/shm/hdmi-rtcp.tRMzC3。PID 1397647，约 13 秒时输出失败，RTCP 截止时刻 13184533425 ns，传入调度检查的首个数据报计划释放时刻 13213377369 ns，比截止时刻晚 28843944 ns，规划上限 13713189 ns。此处比较的是批次释放时间；本次记录没有工作线程的实际唤醒时刻。同期出队 900 帧，序号连续，6 槽的借出峰值为 5。第 5、10、15 秒 CPU 为 63.0%、66.2%、58.7%，RSS 为 28804、29068、30252 KiB。主动停流退出码 0，设备释放，临时日志和 SDP 已删除。此次只观察发送端，未启动 VLC。
- **裸 RTP 报告时刻对照（e914fee5）**。沿用上项裸 RTP 命令，PID 1414383，第 30 秒结束观测。报告截止 29162668262 ns，批次首包计划释放 29190625984 ns，实际准备 29202615184 ns。批次释放已比报告截止晚 27.958 ms，超过 13.713 ms 上限；实际准备又比释放晚 11.989 ms。输出分支失败。第 5 至 30 秒累计 CPU 为 61.4% 至 67.2%，RSS 为 28928 至 30232 KiB。实际交付 1764 帧，六槽借出峰值五槽，序号连续。主动停止 CLI，退出码 0，视频设备释放，PCM 为 closed，临时日志与 SDP 已清理。未启动 VLC。
- **独立 RTCP 截止唤醒复测（de9b4b58）**。沿用上述裸 RTP CLI 和 VLC 命令，板端 SDP 为 /dev/shm/hdmi-report.8WuUF9/output.sdp，本机为 %TEMP%\hdmi-1439387.sdp。首次后台启动 PID 1437646 被终端作业控制挂起，第二次 PID 1438492 因 PCM 占用退出。清理后以标准输入 /dev/null 启动 PID 1439387，发送 1080p60 H.264 CBR 8 Mbps，显式关闭音轨。51 秒观测内已提交 15731 个 RTP 和 13 个 RTCP 数据报，未复现报告超时。VLC PID 29864 解复用字节从 1720536 增至 2741259，两次解码和显示计数均为 0，播放验收未通过。采集 3104 帧，序号无缺口，槽位峰值 5/6，编码器接收 2229 帧，队列峰值 22。第 2、10、35、51 秒 CPU 为 63.5%、71.2%、67.0%、66.8%，RSS 为 26744、28856、28856、28856 KiB。主动停止 CLI，退出码 0，视频设备释放、PCM closed；已清除本轮 VLC、临时 SDP 和板端临时目录，摘要留在 229。
- **RTSP 服务探测复核**。229 已有 MediaMTX 监听 8554。板端执行 `timeout 12 ffmpeg -nostdin -hide_banner -loglevel info -re -f lavfi -i color=size=320x240:rate=5 -frames:v 5 -c:v mjpeg -threads 1 -f rtsp -rtsp_transport tcp URL`。URL 为 `rtsp://192.168.130.229:8554/hdmi-in-de9b4b58` 时，PID 1451949 写头返回 400，退出码 1；URL 为 `rtsp://127.0.0.1:8554/hdmi` 时，PID 1455630 成功写头，退出码 0，RTP 打包器另报 JPEG Huffman 表警告。两次探测均已结束，无临时文件，仅用于区分发布阶段结果。
- **项目 CLI 发布预检（04d23e6e）**。229 满核构建后执行 `./build/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --no-audio`。PID 1496797，接收器查询为 1080p60，编码器准备选择 h264_rkmpp，读回 CBR 8 Mbps、GOP 60。部署路由探测将 RTSP URL 交给数据报端点解析器，预检报 `InvalidArgument: Raw RTP input requires rtp:// or udp:// URL` 并退出 1，尚未向服务器发布。视频设备无占用，PCM closed，临时日志已清理，诊断摘要留在 229。本轮未启动 VLC。
- **RTSP 发布图实机复测**。两次均执行 04d23e6e 项的完整 1080p60 H.264 CBR 8 Mbps 发布命令。a16de933 上 PID 1561614 通过预检，图编译报 `final graph resource ledger rejects queue storage without a preallocated slot bound`。资源边改为继承实时 planner 的有界队列后，c83cc2d0 上 PID 1567329 完成图构建，注册了 FileOutput 和 FileMux 节点，应用随后报 `video-only session has no typed video session facts`。两次 CLI 均在第 2 秒采样前以状态 1 退出，尚未发布，未启动 VLC。视频设备已释放、PCM closed；临时目录已删除，诊断摘要留在 229。
- **固定发布会话启动诊断**。同上述 RTSP CLI，5bfc48d1（PID 1578128）在启动 encoded fanout 时缺少动态加入契约；9ad2be81（PID 1584970）移除固定会话的分发器后，图校验发现编码端实际连接 codec，要求 codec_parameters。两次均在 5 秒前退出 1，未发布，未启动 VLC；设备释放，临时目录已清理。
- **桌面 HDMI → H.264 → RTSP → VLC 显示（0e944e24）**。沿用 04d23e6e 项的 CLI，1080p60 配置、CBR 8 Mbps、GOP 60、显式 --no-audio。CLI PID 1590130 发布 60 秒。Windows 执行 `D:\VideoLAN\VLC\vlc.exe --no-one-instance --no-media-library --rtsp-tcp --extraintf=http --http-host=127.0.0.1 --http-port=63427 --http-password=hdmi-probe rtsp://192.168.130.229:8554/hdmi`，PID 10132。两次采样显示 142→454 帧，解码 304→930，解复用 4682435→9060052 字节，lostpictures 3→6。VLC 原生截图可见完整桌面图标、山景和底部任务栏。板端队列峰值 13，结束时为 0，工作线程错误 0；编码包 2680，未证明持续 60 fps。第 5 至 60 秒累计 CPU 61.4%–62.4%，RSS 从 23916 KiB 升到 24796 KiB 后持平。SIGINT 主动停止，caller_stop，退出 0，视频设备释放、PCM closed。此次验证桌面可见和解码持续增长，未覆盖动态影片、接收器确认无音频或声画同步。
- **固定帧率时间栅格（f63faf46）**。使用 0e944e24 项相同的 RTSP CLI、VLC 命令和显式 --no-audio。CLI PID 1604931，VLC PID 15612，约 61 秒后主动 SIGINT，退出 0。驱动时间戳 1987090966450 至 1987151317107 微秒，3601 帧、3600 个间隔，平均约 59.65 fps；编码器接收 3601 帧，输出 3601 包。V4L2 序号无缺口，借出峰值 5/6，队列峰值 12，结束时为 0，workerErrors 和 droppedBuffers 均为 0。累计 CPU 62.0%–64.3%，RSS 23812→24604 KiB 后持平。VLC 回报 H.264 1920×1080、名义 60 fps；两次采样显示 213→765，解码 446→1562，lostpictures 4→10。视频设备与 PCM 已释放。此次为板端视频帧数对照，未覆盖 Windows 转码器、动态影片或 A/V。
- **剩余验收**。四种输出均需覆盖有音频和接收器确认无音频的输入，并核对持续 A/V 漂移、失锁、格式变化、重开流及 Windows 共享链路回归。

板端诊断记录位于 `/home/tang/hdmi-cli-9f5ec6ee`。每次测试后按本轮 PID 和文件清单清理临时进程、抓包、录制和截图。

### 桌面播放动态画面经 HDMI 和 RTSP 到 VLC

源机以桌面用户运行 `mpv --no-config --fullscreen /home/tang/Video_weapon_skin_shuishanhunyu.mp4`，一次播放结束，返回 0。板端执行 `./build/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --no-audio`。本机以 `D:\VideoLAN\VLC\vlc.exe --rtsp-tcp rtsp://192.168.130.229:8554/hdmi` 拉流，三张 VLC 原生截图显示游戏角色动作变化。此轮显式关闭音频。

约 121 秒后调用方停止，CLI 返回 0。编码包入队、出队均为 7193，队列峰值 15，结束时为 0，丢弃缓冲 0。八核整机口径进程平均 CPU 8.34%，峰值工作集 25583616 字节。板端诊断摘要为 hdmi-dynamic-f63-summary.txt。

### 项目 CLI 遇到 RTSP 服务器拒绝发布

板端执行 `./build/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi-in-de9b4b58 --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --no-audio`。PID 1634411 在下一次一秒采样前自行退出，退出码 1。CLI 报告 `avformat_write_header (rtsp, session setup) failed: Server returned 400 Bad Request`，原生错误码 -808465656。编码包 0，队列峰值 6，结束时为 0，图缓冲申请和归还各 3 次。进程生存时间不足以取得 CPU 或内存趋势。退出后 /dev/video11 无占用，两处采集 PCM 状态均为 closed。板端临时目录已删除，摘要 hdmi-rtsp-refusal-summary.txt 留在 229。本轮覆盖发布建立阶段，未启动 VLC。

### 发布成功后断开 RTSP 控制连接

独立接收器预检命令 `ffmpeg -nostdin -hide_banner -loglevel info -rtsp_flags listen -rtsp_transport tcp -i rtsp://127.0.0.1:18554/hdmi -map 0:v:0 -c copy -f null -` 在项目 CLI 启动前退出 222，未取得具体错误，端口无监听。

随后使用上节项目 CLI 命令，将输出改为 rtsp://127.0.0.1:8554/hdmi。输出进入 running，第 3 秒 PID 1642574 的 CPU 为 64.6%（单核口径），RSS 为 23848 KiB。确认该 PID 的连接源端口为 57106 后执行 `ss -K state established "( src 127.0.0.1 and sport = :8554 and dst 127.0.0.1 and dport = :57106 )"`，命中服务器侧连接。四秒内 CLI 未报告断连，主动 SIGINT 后退出 0，end_reason=caller_stop。队列峰值 12，结束时为 0，编码包入队出队各 444，workerErrors=0。该结果未通过运行中断连验收。视频设备无占用，采集 PCM closed，板端临时文件已删除，摘要 hdmi-disconnect-result.txt 留在 229。

沿用上述本地 8554 端口 CLI 命令，两轮均显式关闭音频。第一轮 PID 1656503 使用 `tcpdump -i lo -nn -l -A 'tcp port 8554'` 采样，捕获 1408 个 TCP 包，按行首筛选未取得 Transport 字段。第 3 秒 CPU 58.0%，RSS 25408 KiB，主动停止，编码包 405，队列峰值 12。第二轮 PID 1660490 使用 `timeout 6 tcpdump -U -i lo -w - 'tcp port 8554' | strings | grep -i 'Transport: RTP'`，仍未取得握手字段。用 ss 按该 PID 确认发布端连接后执行 `ss -K state established "( src 127.0.0.1 and sport = :57602 and dst 127.0.0.1 and dport = :8554 )"`，命中发布端。12 秒内 CLI 未报告断连，以 SIGINT 清理，退出码 0，原因为 caller_stop。第 3 秒 CPU 63.3%，RSS 23844 KiB，最终工作集 25403392 字节，队列峰值 13，编码包 1045。两轮结束时视频设备无占用，PCM closed，无抓包落盘，临时目录已清理，摘要分别为 hdmi-transport-result.txt 和 hdmi-setup-result.txt。

同规格发布的 SETUP 复核。板端沿用上节 CLI，PID 1666235。先启动 `tcpdump -Z root -i lo -c 60 -s 2048 -w "$d/setup.pcap" 'tcp port 8554'`（PID 1666226，目录在 /dev/shm），捕获 60 包后自行结束。客户端先请求 UDP，再请求 TCP，服务端 200 OK 应答携带 `Transport: RTP/AVP/TCP;unicast;interleaved=0-1`，确认本次音轨关闭时的视频 RTP 与 RTCP 使用同一 RTSP TCP 连接。第 4 秒 CPU 63.0%，RSS 24060 KiB；主动停止 CLI，退出码 0，编码包入队出队各 245，队列峰值 12。该轮未注入断连。抓包和临时日志已清理，视频设备无占用，PCM closed。板端摘要 hdmi-bounded-setup-result.txt。

### RTSP 依赖修订的单进程复测（726a357c）

板端按 ab1e61a 源码及已有配置满核编译并链接 libavformat。执行 `LD_PRELOAD=/home/tang/hdmi-cli-9f5ec6ee/hdmi-fmt-W5TSUQ.so ./build/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --no-audio`。PID 1697094 的 maps 显示修订库已加载，avcodec、avutil 来自 ffenv 的 ab1e61a 目录。分支进入 running，第 3 秒 CPU 62.0%，RSS 24472 KiB。按发布端源端口执行 `ss -K state established "( src 127.0.0.1 and sport = :8554 and dst 127.0.0.1 and dport = :59406 )"`，输出列出目标连接；未复查连接是否消失或捕获 TCP RST。12 秒内 CLI 未报告失败，SIGINT 后返回 0，原因为 caller_stop。队列峰值 15，结束为 0，编码包 935，工作集峰值 26046464 字节。断连验收未通过，尚不能区分故障注入是否生效与错误是否继续被吞掉。测试库、临时构建目录和日志均已清理，视频设备无占用，PCM closed，板端摘要 hdmi-patched-fault-result.txt。

### 已确认的发布连接关闭（板端已部署 ab1e61a）

启动独立转发器 `systemd-socket-activate -l 127.0.0.1:18554 /lib/systemd/systemd-socket-proxyd 127.0.0.1:8554`。执行 `./build/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:18554/hdmi --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --no-audio`。使用 ffenv on 的现有库。CLI PID 1704539 进入 running 后，ss 确认其 47422 端口与转发器 PID 1704519 的 18554 端口已建立连接。执行 `kill -TERM 1704519` 后，转发器退出 143，1 秒后该端口的已建立连接为 0。CLI 自行退出 1，输出分支 failed，诊断为 `av_interleaved_write_frame (rtsp, media delivery) failed: Broken pipe`，native=-32。对比写头阶段的 400，可区分建立失败与运行中断连。前述 ss -K 场景未证实连接消失。

第 3 秒 CLI 单核口径 CPU 63.0%，RSS 24528 KiB，队列峰值 12，结束为 0，编码包入队出队各 176，缓冲申请归还各 889。此故障测试显式关闭音频，未启动 VLC。退出后视频设备无占用，PCM closed，18554 无监听，临时目录已清理，板端摘要 hdmi-proxy-close-summary.txt。

### 接收器确认无音频 → HDMI 1080p60 → RTSP H.264 CBR 8 Mbps → VLC

桌面执行 `xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi`。板端探测 1920×1080 progressive，像素时钟 148504000 Hz，60.00 fps，audio_present=0。执行 `./build/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128`。本机执行 `D:\VideoLAN\VLC\vlc.exe --no-one-instance --no-media-library --rtsp-tcp --extraintf=http --http-host=127.0.0.1 --http-port=63427 --http-password=hdmi-probe rtsp://192.168.130.229:8554/hdmi`。VLC PID 6724 只识别 H.264 1920×1080 60 fps，显示帧 219→1465，视频解码 460→2962，音频解码 0，丢失画面 5→9。本轮核验自动选轨与连续显示计数，未另取画质截图。

CLI PID 1710985，约 64 秒，采集 3828 帧，驱动序号连续，借出槽峰值 5/6，编码包 3827。队列峰值 12，结束为 0。第 2、34 秒 CPU 62.0%、64.7%，RSS 22288、23700 KiB。主动 SIGINT 后退出 0，视频设备和 PCM 释放，VLC 已退出，板端临时目录删除。桌面属性已从 force_dvi 恢复为初始 auto；板端最后一次 audio_present 仍为 0，尚未确认音频恢复。板端摘要 hdmi-dvi-rtsp-result.txt。

### 静音 PCM 的接收器存在状态

桌面 HDMI 输出模式为 auto，默认 PulseAudio sink 为 all-outputs。播放前 hdmi0 与 hdmi1 均为 SUSPENDED，板端 audio_present=0。首次尝试在切换桌面用户后显式打开 /dev/stdin，因权限不足退出 1。随后使用 `runuser -u firefly -- env XDG_RUNTIME_DIR=/run/user/1000 bash -o pipefail -c 'head -c 3528000 /dev/zero | pacat --playback --raw --format=s16le --rate=44100 --channels=2'`，20 秒全零双声道 PCM 播放完毕后退出 0。板端每秒读取 /sys/class/video4linux/video11/device/hdmirx/hdmirx 下的 audio_present 与 audio_rate，11:54:45 为 0、44100，11:54:46 起为 1、44100，至 11:55:16 仍为 1。本项验证静音样本也可触发接收器音频存在状态；未启动转码或 VLC，未生成临时媒体。

### HDMI 带音频启动资源预检（736211a4）

229 接收器 audio_present=1。沿用文首完整 H.264 1080p60 CBR 8 Mbps、AAC CBR 128 kbps 的 CLI，仅将目的地改为 `--output udp://127.0.0.1:62148`。PID 1755956，预检选中 h264_rkmpp，随后报告 `InvalidArgument: realtime transport timing requires an authoritative wire latency budget`，返回 1。未取得输出或运行期指标；进程在 1 秒采样前结束。视频设备无占用，PCM closed，临时日志已删除，摘要 hdmi-av-736211a4-summary.txt 留在板端。回环目的地与早前局域网部署不同，尚未验证原目的地下的完整预检和采集槽分配。

回环预算数值复测（984e2c72）。使用上一项相同 CLI，接收器 audio_present=1，PID 1770389 在 2 秒采样前退出 1。实际 target_residence_ns 和 maximum_residence_ns 均为 15916054，maximum_release_jitter_ns 为 23464671。释放抖动预算由最大数据报的序列化时间推导，已超过自动估算的突发驻留上限。未发送媒体，未启动 VLC。视频设备与 PCM 已释放，临时日志已删除，板端摘要 hdmi-wire-984e2c72-summary.txt。

修正自动驻留预算后（515b30fe），同一 1080p60 H.264 CBR 8 Mbps、AAC CBR 128 kbps 回环命令复测，audio_present=1。PID 1778522 完成传输时序预检，随后同步 planner 报 Unsupported: Realtime A/V input clock is not supported，退出 1。未运行到两秒采样点，未启动 VLC。设备已释放，临时日志已删除，板端摘要 hdmi-wire-515b30fe-summary.txt。共享发送预算的 Windows 回归与带音频发布均未完成。

采集时钟装配复测（1b12ca30），沿用上节回环命令。接收器 audio_present=1，PID 1836959 完成时钟规划和 PCM 队列推导，在生产装配公共校验报 Invalid synchronized runtime product: production assembly common contract，退出 1。未运行到 2 秒采样点，视频和 PCM 均已释放。临时日志已清理，板端摘要 hdmi-clock-1b12ca30-summary.txt。公共校验要求已排序前的压缩视频解码时序，与采集输入的原始帧时序类型冲突。

9590cc62 在 229 满核增量编译通过。沿用上节 HDMI → H.264 1080p60 CBR 8 Mbps + AAC CBR 128 kbps → MPEG-TS/UDP 回环命令，audio_present=1。PID 1846047 选中 h264_rkmpp，随后在构建同步图时报 NotInitialized: Synchronized realtime graph requires a prepared input clock and epoch endpoints，退出 1。采集分支提供原始帧端口，但尚未提供同步图要求的时钟和 epoch 端点。设备 fuser 返回 1，PCM 均为 closed。板端摘要 hdmi-clock-9590cc62-summary.txt。

43d5fda1 在 229 满核编译通过，沿用上节 HDMI → H.264 1080p60 CBR 8 Mbps + AAC CBR 128 kbps → MPEG-TS/UDP 回环命令。PID 1875570 完成编码规划，在构图时报 InvalidArgument: Synchronized input source endpoint does not match its planned type，退出 1。同步源端口校验要求支持多连接，采集时钟事件端口未声明此能力。未到两秒采样点，未启动 VLC。视频设备 fuser 返回 1，PCM 均 closed，临时日志已删除，板端摘要 hdmi-43d5fda1-summary.txt。

b0901295 在 229 满核重编通过。沿用上节 MPEG-TS/UDP 回环命令，PID 1880937 通过同步源端口校验，在配置启动节点时报 InvalidArgument: Canonical input rejects a decoded presentation assembly，退出 1。采集视频使用原始帧时序，该节点此前仅支持压缩视频时序。未到两秒采样点，未启动 VLC。视频设备 fuser 返回 1，PCM 均 closed，临时日志已清理，板端摘要 hdmi-b0901295-summary.txt。

fc1d0e59 在 229 满核编译通过。沿用上节 MPEG-TS/UDP 回环命令，PID 1895952 通过原始帧启动节点配置，但在构图时返回 Unsupported: A/V sync source clock mode cannot be encoded，退出 1。节点选项编解码器遗漏 CaptureMonotonic。未到两秒采样点，未启动 VLC。视频设备 fuser 返回 1，PCM 均 closed，临时日志已删除，板端摘要 hdmi-fc1d0e59-summary.txt。

1f1d211e 在 229 满核编译通过。沿用上节 MPEG-TS/UDP 回环命令，PID 1900529 通过同步时钟选项装配，在创建视频转码分支时报 InvalidArgument: shared decode branch requires video-only frame and source codec endpoints，退出 1。分支拒绝带同步容量的原始帧输入，尚未出流。未到两秒采样点，未启动 VLC。视频设备 fuser 返回 1，PCM 均 closed，临时日志已删除，板端摘要 hdmi-1f1d211e-summary.txt。

57ad10b2 在 229 满核增量编译通过，沿用上节 HDMI 音视频 → MPEG-TS/UDP 回环命令。PID 1907341 通过同步释放帧端口校验，随后报 InvalidArgument: Synchronized video branch requires planner lineage propagation contracts，退出 1。该校验要求原始帧分支提供不存在的解码器传播契约。未到两秒采样点，未启动 VLC。视频设备 fuser 返回 1，PCM 均 closed，临时日志已删除，板端摘要 hdmi-57ad10b2-summary.txt。

84dd2786 在 229 满核编译通过，沿用上节 HDMI 音视频 → MPEG-TS/UDP 回环命令。PID 1913592 已完成可执行图构建，运行时编译报 Unsupported: Source-clock shape has an unsupported planner mode。输出 1 依次进入 failed 和 retired，CLI 退出 1。时钟拓扑校验缺少采集模式。未到两秒采样点，未启动 VLC。视频设备 fuser 返回 1，PCM 均 closed，临时日志已删除，板端摘要 hdmi-84dd2786-summary.txt。

686a4a9b 在 229 满核编译通过，沿用上节 HDMI 音视频 → MPEG-TS/UDP 回环命令。PID 1918832 通过单调采集时钟拓扑校验，生产图编译时报 InvalidArgument: A/V common core shape requires exactly 1 video decoder node(s), found 0，退出 1。采集设备已交付原始视频和 PCM，共享拓扑仍按压缩输入统计音视频解码器。未到两秒采样点，视频设备 fuser 返回 1，PCM 均 closed，临时日志已删除，板端摘要 hdmi-686a4a9b-summary.txt。

86c5500e 在 229 满核编译通过。相同回环命令通过原始输入解码节点数量校验，PID 1923402 随后在运行时编译时报 InvalidArgument: A/V registration roles conflict with processing ownership，退出 1。视频启动准备节点被分给输出域，注册契约要求归属源域。视频设备 fuser 返回 1，PCM 均 closed，临时日志已删除，板端摘要 hdmi-86c5500e-summary.txt。

58b29574 在 229 满核编译通过，相同 HDMI 音视频 → MPEG-TS/UDP 回环命令完成生产图编译并进入运行时节点注册。PID 1928506 注册至调度发送节点后在代次参与者封存时报 InvalidArgument: Generation participant can seal exactly once with its complete child set，退出 1。代次 planner 对原始视频和 PCM 仍声明视频与音频解码器子项，而实际拓扑无解码器。未到两秒采样点，未启动 VLC。视频设备 fuser 返回 1，PCM 均 closed，临时日志已删除，板端摘要 hdmi-58b29574-summary.txt。

e4c29243 在 229 满核编译通过，相同回环命令完成节点注册。PID 1933603 启动采集时返回 AllocationFailed: V4L2 allocated 20 capture buffers, planned 42，退出 1。队列峰值为零，视频设备已释放，两路 PCM 均 closed，临时日志已清理，板端摘要 hdmi-e4c29243-summary.txt。参考 GStreamer V4L2 缓冲池在驱动槽紧张时深拷贝并归还槽位的做法，planner 对需要启动保留的输入选择图内存承载视频帧，驱动池只承担接收器和当前读取。CPU 和图内存开销待实测。

d1c01874 在 229 满核编译完成 65/65，沿用上节 HDMI 音视频 → MPEG-TS/UDP 回环命令。PID 1949340 启动时返回 InvalidArgument: A/V bound release extractor requires bounded FIFO blocking ordered outputs，退出 1。释放节点到原始帧处理分支的首条边尚未使用规划好的原子释放策略。无 VLC 和漂移数据。临时日志已清理，视频设备 fuser 返回 1，两路 PCM 均 closed，板端摘要 hdmi-d1c01874-summary.txt。

7fcf794f 在 229 满核编译完成 65/65。相同 HDMI 音视频 → MPEG-TS/UDP 回环命令首次进入 ThreadedRunning。PID 1961261 随后在 CaptureInputNode 报 NotInitialized: FFmpegNodeRuntime emitOutput failed: no output channel，退出 1。同步分支使用设备时钟，没有视频时间戳归一化节点订阅 source_codec，采集节点仍尝试发送该元数据。发送端未证明媒体交付；视频设备 fuser 返回 1，两路 PCM 均 closed，临时日志已清理，板端摘要 hdmi-7fcf794f-summary.txt。

7f994ca3 在 229 满核编译通过。相同 HDMI 音视频 → MPEG-TS/UDP 回环命令进入 ThreadedRunning，PID 1967521 的视频和音频均到达启动协调器。第 96 个 PCM 块到达时音频已占满 95 块 / 97280 字节，未形成同步释放，CLI 退出 1。该记录没有双轨时间窗口，不能据此确定积压原因。未到两秒采样点，视频设备 fuser 返回 1，两路 PCM 均 closed，临时日志已删除；板端摘要 hdmi-7f994ca3-summary.txt。

ef175b90 在 229 满核编译通过。相同回环命令 PID 1972741 在 PCM 第 96 块退出 1。首个视频 PTS 1992678624498000 ns，首个音频 PTS 1992678518390023 ns，音频提前 106.108 ms。已缓冲 25 个独立视频帧，覆盖约 450 ms，未满足 500 ms 预卷；音频已达 95 块上限。将 PCM 启动移至首个有效视频帧，保留采集时钟和原预卷容量。未到两秒采样点，视频设备已释放，两路 PCM 均 closed，临时日志已删除，板端摘要 hdmi-ef175b90-summary.txt。

ecf6805c 在 229 满核编译通过。同一回环命令 PID 1980414 首次同步释放 28 帧视频和 91 块 PCM，提交数据报 0；复测 PID 1983558 释放 30 帧视频和 87 块 PCM。两次均退出 1，复测定位到 AudioEncodeNode，输出编码包队列峰值 0，报 Audio canonical lineage lease capacity exhausted。运行库为 ab1e61a，旧版 92aec19 不在板端 Git 历史，已直接检查当前版本源码：libavcodec/aacenc.c 840、849、1123、1191–1192，帧长和初始填充各 1024 样本；audio_frame_queue.c 31、53–65、91–94 按样本数保留和消费，encode.c 502–519 实现单帧暂存。针对原生 AAC 复用已有保留预算计算。两次均在两秒采样前退出，设备已释放，临时日志已删除。板端摘要 hdmi-ecf6805c-summary.txt 和 hdmi-ecf6805c-node-summary.txt。

### 04227b7f 板内 MPEG-TS/UDP 音视频诊断

实际运行命令为 `./build/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://127.0.0.1:62148 --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128`。板内接收器在 4 秒内收到 570 个 UDP 数据报，PMT 标识 PID 257 为 H.264、258 为 AAC，分别收到 18469 和 173 个 TS 包。

运行到 136 秒时队列为 42、峰值 217，丢弃缓冲和工作线程错误均为 0。平均进程 CPU 折合单核 110.3%，RSS 为 152780 KiB。向 PID 1996298 发送 SIGINT 后 CLI 返回 1，报告 `MPEG-TS mux session cannot finish with an outstanding sender receipt`。随后设备无进程占用，PCM 已关闭。此结果仅验证板内音视频出包，停止流程仍有错误，本次未测 VLC 播放及持续 A/V 漂移。

### 81edc686 板内主动停止复测

沿用上节完整 CLI 命令和环回地址。首次只启用 ffenv，加载系统 libstdc++ 时缺少 GLIBCXX_3.4.30、GLIBCXX_3.4.29、CXXABI_1.3.13，进程未进入采集。按项目环境启用 mtenv on 和 ffenv on 后，PID 2027854 运行 10 秒，执行 `kill -INT 2027854`，wait 返回 0，CLI 报告 end_reason=caller_stop。停止前 CPU 105%、RSS 146748 KiB、队列 43、峰值 210、丢弃 0；停止后队列和 workerErrors 均为 0。fuser /dev/video11 返回 1，两项 PCM 状态均为 closed。临时日志随远程 shell 退出删除。本次仅复测主动停止。

### bf5b6e7d RTSP 单视频发布端回归

执行 `./build/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --no-audio`。第 8 秒 PID 2052506 的控制连接为 ESTAB，CPU 62%、RSS 26332 KiB。SIGINT 后退出 0，caller_stop。采集 485 帧，V4L2 序列跳变 0，6 个采集缓冲最多同时持有 4 个；最终队列 0，峰值 12，workerErrors=0。fuser /dev/video11 返回 1。测试日志随 shell 退出清除。本次为发布端回归，显式关闭音轨，未启动 VLC。

### b0176117 HDMI 音视频裸 RTP 启动失败

运行上一节 CLI，输出改为 `--output-layout separate --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 62152 --sdp ./hdmi-av-rtp.DgzNoT.sdp`，音频改为 `--audio-codec aac --audio-rc cbr --audio-bitrate 128`。注册节点时报 Generation participant can seal exactly once with its complete child set，CLI 自行退出 1，未发布 SDP，未进入 CPU、内存和漂移采样阶段。设备空闲，PCM 已关闭，临时文件已清理。生产图为每条 RTP 轨构建一个 materializer，工厂按轨注册对应的 generation purge target；原计划还要求两个在生产图中没有节点的 output_generation_state。

### 51268b2d HDMI 双轨裸 RTP 板内复测

相同 CLI 参数，临时 SDP 为 ./hdmi-av-rtp.xKmsZA.sdp。注册成功，SDP 声明 H264/90000 PT96（62152/62153）及 MP4A-LATM/44100/2 PT97（62154/62155）。第 10 秒 PID 2066917，CPU 98.4%、RSS 153316 KiB。发出 SIGINT，本轮结束时 CLI 返回 1，报告 scheduled datagram submit violated physical service spacing。发送器累计提交 1012 个数据报、9579122 字节，60 个数据报超期未发，最后队列 0、峰值 220、workerErrors=2。本轮不能区分主动停止与该发送错误的因果关系，未用 VLC 验证，未测 A/V 漂移。视频设备空闲、PCM closed，临时 SDP 和日志已清理。

### 87f90971 裸 RTP 主动停止复测

沿用 51268b2d 的 CLI 命令和板内回环端口，满核构建成功。第 10 秒 PID 2077733，CPU 99.1%、RSS 213344 KiB，SDP 声明 H264/90000 和 MP4A-LATM/44100/2。执行 `kill -INT 2077733` 后退出码 0、end_reason=caller_stop，工作线程错误 0、最终队列 0、峰值 219。发送器记录 committed_datagrams=1000、committed_payload_bytes=9579467、expired_unsubmitted_datagrams=65，停止时发送器诊断仍标记 stage=failed。该次主动停止未重现间隔错误，仍存在发送超期，本轮未验证接收播放和音画同步。fuser /dev/video11 返回 1、PCM 均为 closed，临时 SDP 与日志随 shell 退出删除。

### b4bc9651 HDMI 双轨 MPEG-TS/RTP 板内接收

执行 `./build/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 62156 --sdp "$sdp" --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128`，sdp 位于本轮 /dev/shm 临时目录。首次仅用 --output rtp://127.0.0.1:62156 指定目的地，PID 2084666 预检报 Realtime RTP output host and base port must be explicit，退出 1。

重试 PID 2086692，12.37 秒主动停止，CLI 返回 0、caller_stop；采样 CPU 106%、RSS 159628 KiB。板内接收器绑定 127.0.0.1:62156，在内存中解析 1627 个 PT33 RTP 包；PMT PID 256，H.264 PID 257 有 62007 个 TS 包，AAC PID 258 有 484 个。发送方提交 1667 个数据报、11873628 字节，deadline_misses=0。两端统计窗口和流量范围不同，未计算丢包率。最终队列 0、峰值 212、workerErrors=0；停止时发送器诊断仍标记 stage=failed。视频设备无持有者，临时 SDP 和日志已清理。此项为板内传输诊断，未测 VLC 显示、听感和持续音画漂移。

### 6436acf9 HDMI 分辨率切换、释放与同标识重开

板上两次执行 `./build/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://127.0.0.1:62148 --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128`。首次 PID 2095106，第 4 秒 CPU 97.7%、RSS 171300 KiB、队列 47、峰值 210、workerErrors=0。桌面以 firefly 用户在 DISPLAY=:0 上执行 `xrandr --output HDMI-1 --mode 1600x900 --rate 60`，查询确认 1600×900。CLI 自行退出 1，采集节点和输出事件均报告 HardwareUnavailable: HDMI source changed; reopen capture with the newly detected timing，fuser /dev/video11 返回 1，两个 PCM 状态均为 closed。

桌面执行 `xrandr --output HDMI-1 --mode 1920x1080 --rate 60`，查询确认恢复。使用原设备标识和参数重开，PID 2100615，第 6 秒 CPU 103%、RSS 153864 KiB、队列 41、峰值 211、workerErrors=0。发送 797 个数据报、6172228 字节，超期 0。SIGINT 后返回 0、caller_stop，视频及 PCM 已释放。停止时发送器仍打印 stage=failed。本轮临时日志已清理，无本地录制。此项覆盖主动切换时序和恢复，物理拔线另验。

### 720691a5 HDMI 无时序锁定启动

桌面先确认 HDMI-1 为 1920×1080+0+0，再执行 `xrandr --output HDMI-1 --off`。板端执行 `v4l2-ctl -d /dev/video11 --query-dv-timings` 返回 255，驱动报告 No locks available，活动宽高及像素时钟均为 0。使用上一节相同的双轨 TS/UDP 命令，PID 2108208 在预检自行退出 1，原始错误为 IoFailure: HDMI VIDIOC_QUERY_DV_TIMINGS (native=37)。未开始发送，无 CPU/队列或漂移采样；视频设备空闲，PCM 均为 closed，临时日志已清除。该场景是线缆接通的源端关闭输出。

### 4d1252be HDMI 无锁启动与恢复后同标识重开

沿用 6436acf9 分辨率切换项的完整 MPEG-TS/UDP 回环 CLI 命令。源端执行 `xrandr --output HDMI-1 --off`。229 用 `v4l2-ctl -d /dev/video11 --query-dv-timings` 确认 No locks available 后开流，PID 2119921 在预检自行返回 1，错误为 HardwareUnavailable: HDMI VIDIOC_QUERY_DV_TIMINGS: receiver cannot lock to the input signal (native=37)。fuser /dev/video11 返回 1。

源端执行 `xrandr --output HDMI-1 --mode 1920x1080 --rate 60 --pos 0x0` 恢复，板端重新探测到 1920×1080、148500000 Hz、60.00 fps。相同标识和 CLI 参数重开，PID 2124541，第 6 秒 CPU 70.8%、RSS 26664 KiB；发送 596 个数据报、6166588 字节、deadline_misses=0。SIGINT 后退出码 0、caller_stop，队列 0、峰值 33，workerErrors=0。此轮未读取 PMT，无法确认恢复后的轨道数。视频设备空闲，两项 PCM 状态均为 closed，内存目录临时日志随会话退出删除。

### e892ff10 复用协议调度计划后的 TS/UDP 发布端回归

沿用 6436acf9 分辨率切换项的完整 CLI 命令，无源端切换。PID 2153083 运行 8 秒，CPU 102%、RSS 165364 KiB。发送 1084 个数据报、8099416 字节，deadline_misses=0。SIGINT 后退出码 0、caller_stop，队列峰值 214、最终 0、workerErrors=0；停止时发送器仍记录 stage=failed。视频设备无持有者，两个 PCM 状态均为 closed，内存目录临时日志已清理。额外查询 `v4l2-ctl -d /dev/video11 --get-ctrl=audio_present` 返回 unknown control，未检查 PMT，本轮不作音轨及双轨 RTSP 验收证据。

### f7665547 HDMI 双轨 TS/UDP 接收侧时间戳观测

沿用 6436acf9 分辨率切换项的完整 CLI 命令，目的地为 127.0.0.1:62148；不切换源模式。板端 sysfs audio_present=1、audio_rate=44100。接收器先绑定端口，从 PAT/PMT 识别 H.264 PID 257 和 AAC PID 258，按 PES 头读取 33 位 PTS，每约 1 秒计算两轨最新 PTS 之差（音频减视频，按 90 kHz 换算）。45.17 秒内收到 6385 个数据报，解析到视频 2654 个、音频 1904 个带 PTS 的 PES 起点。44 次采样范围 -22.689 至 +16.422 ms，首末为 +9.100、-11.900 ms。该差值含两轨包到达顺序及帧周期的影响，不能直接换算成源时钟漂移率或播放器音画误差。

PID 2167432 在第 5、20、40 秒 CPU 为 97.6%、102%、103%，RSS 分别为 164880、159020、171172 KiB。发送器提交 6393 个数据报、43338324 字节，发送超期 0。SIGINT 后 cli_rc=0、caller_stop，队列最终 0、峰值 214、workerErrors=0；发送器退出阶段仍标记 failed。接收截止早于发送器退出，两侧计数不可直接推断丢包。视频设备空闲，两项 PCM closed，内存临时日志随文件关闭删除，未保存媒体。

### 25a50925 TS/UDP 主动停止诊断

沿用 6436acf9 的板内双轨 TS/UDP 命令，两次 audio_present=1，各运行 8 秒后发送 SIGINT，均返回 0、caller_stop、workerErrors=0、deadline_misses=0。PID 2182399 记录 stage=finished，CPU 102%、RSS 146972 KiB、队列峰值 211；PID 2186438 记录 stage=failed，CPU 103%、RSS 153360 KiB、队列峰值 212。第二次保留的原因为 Cancelled: scheduled datagram sender reservation wait was interrupted。说明这次诊断源于停止请求打断定时等待。视频设备与 PCM 均释放，临时日志已清理。

### 4bb20b94 取消修复后的板内复测

相同 TS/UDP CLI 命令，audio_present=1，PID 2192916，第 8 秒 CPU 103%、RSS 153592 KiB。发送 1084 个数据报、8028352 字节，超期 0。SIGINT 后发送器 stage=finished，CLI 返回 0、caller_stop；最终队列 0、峰值 213，workerErrors=0。视频和 PCM 已释放，内存临时日志已清理。该次观测未复现停止误报；未运行 Windows 同规格回归。

### 02f070d7 Windows 1080p60 网络源 TS/UDP 回归失败

VS2026 x64 Release 全量构建通过。指定的连续源经 ffprobe 确认为 120 秒 H.264 1280×720p30、AAC 44100 Hz 双声道。用 FFmpeg 在发送端实时缩放并转换到 1080p60。实际命令如下。

```powershell
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=hdmi-local udp://@127.0.0.1:45386
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -vf scale=1920:1080,fps=60 -c:v libx264 -preset ultrafast -b:v 8M -maxrate 8M -bufsize 8M -g 60 -bf 0 -c:a aac -ar 44100 -ac 2 -b:a 128k -pcr_period 20 -f mpegts udp://127.0.0.1:45384?pkt_size=1316
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win-hdmi-reg --input-type mpegts-udp --input udp://127.0.0.1:45384 --open-timeout-ms 30000 --read-timeout-ms 3000 --analyze-duration-us 5000000 --probe-size 5000000 --mpegts-max-pcr-gap-ms 100 --egress-capacity-bps 1000000000 --output-layout mpegts --output-transport udp --output udp://127.0.0.1:45386 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128
```

初试未探测到 TS 包，报 failed to probe MPEG-TS input (native=-5)。改在宿主回环运行 FFmpeg PID 11216 和 CLI 后，预检读取 H.264，起初出现 non-existing PPS 0 referenced，随后成功打开 CUDA 解码和 h264_nvenc 编码链。最终错误为 NotInitialized: A/V startup requires a prepared input retention product，CLI 返回 1，未进入生产 DAG，无 VLC 画面、运行期间资源或 A/V 漂移结果。启动策略读取 ledger.inputRetention，当前总 planner 对 HDMI 和裸 RTP 提交了该产品，此次 MPEG-TS 输入未提供。未新建测试脚本、录制、截图或抓包；清理并核对了本轮 FFmpeg 和 VLC PID。

### 64bb3876 Windows TS/UDP 进入 DAG 后启动窗口耗尽

相同 02f070d7 项的 VLC、FFmpeg 和 realtime CLI 命令，VLC PID 3680、源 PID 35544。满核全量构建成功，两次真实调用均通过先前缺失 inputRetention 的预检并进入 DAG，退出码 1。复测原因为 atomic_startup: startup buffer capacity exceeded，视频第 39 个包到达时 38/38 个槽已占用，已有 455947 字节、待加入 6107 字节、字节上限 236390400，视频关键帧数 0。启动策略允许等待关键帧 5 秒、总采集窗口 10 秒，但原容量只覆盖 preroll 和起始偏差。首次最终队列 0、峰值 32、workerErrors=1、编码包 0、峰值工作集 178524160 字节、73 次载荷申请均已归还。没有 VLC 播放或漂移证据。按 PID 清理并确认源、VLC 退出，未录制媒体。

### 94c0baf5 Windows MPEG-TS/UDP 音视频启动与停源

2026-12-09 使用上列 02f070d7 项的三条命令。源、CLI、VLC 的 PID 分别为 18876、34468、3212。输入输出均为 H.264 1920×1080 60 fps 和双声道 AAC 44.1 kHz，输出设置 CBR 8000/128 kbps。首批释放视频 34 个、音频 23 个。VLC 两次采样的已显示帧从 1080 增至 2132，已播放音频块从 816 增至 1571，丢失视频帧数两次均为 5。CLI 平均占用整机 CPU 1.05%，峰值工作集 227155968 字节；载荷峰值 13928225 字节，92370 次申请均已归还，droppedBuffers=0。源结束后 CLI 自行返回 1，原因是 MPEG-TS av_read_frame lost its input source (native=-5)。未取得持续 A/V 漂移或口型同步观测，整项验收仍待完成。未录制媒体，已按上述 PID 核对三个进程均已退出。

### 229 正式工程目录重新部署

2026-12-09 按正式目录要求重新部署并重编。源码取自 HDMI 分支提交 5dfa6cc4 的完整 git archive，工程位于 /home/tang/MediaTranscode，旧现场同盘改名为 /home/tang/MediaTranscode.before-5dfa6cc4。使用 GCC 12.4.0、Ninja Release、8 核并行，构建目录为 /home/tang/MediaTranscode/out/build/rk-release，目标产物为该目录中的 media_transcode_realtime_video_cli。CMake 确认 FFmpeg 运行时及 pkg-config 来自 /home/tang/ffmpeg-rkmpp-bfe755c0，libavformat 版本 62.12.102。

正式目录八核构建完成 843/843，链接生成 realtime CLI。ldd -r 检查中 libavformat.so.62 解析到上述前缀，未报告缺失库或未定义符号。编译期间复核 /dev/video11 输入为 1920×1080 逐行 60 Hz、148.5 MHz，接收器 audio_present=1、audio_rate=44100，fuser 未发现设备占用。已逐个核对并清除本功能此前十个临时源码传输包。

### 229 正式目录首次双轨 RTSP 预检

2026-12-09 接收器报告 audio_present=1、audio_rate=44100。在 ffenv on 下执行：

~~~sh
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-av-rtsp --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128
~~~

PID 3045745 在首个资源采样前返回 1，原因为 Unsupported: ALSA capture support is unavailable for hw:3,0。fuser 未发现视频设备持有者，两路 PCM 均 closed。未产生媒体或临时日志。正式构建缓存的 ALSA_INCLUDE_DIR 和 ALSA_LIBRARY 均为 NOTFOUND。为复测同一版本 5dfa6cc4，在原 rk-release 内复用前次开发头文件，显式配置本构建目录 alsa-dev/include 与板载 /usr/lib/aarch64-linux-gnu/libasound.so.2；源码、目标、FFmpeg 前缀均沿用上项。

同版本启用 ALSA 后满核重编完成 829/829。ldd -r 显示 libasound.so.2 来自系统库，libavformat.so.62 来自规定 FFmpeg 前缀。沿用上项同一条 CLI 命令，接收器 audio_present=1、audio_rate=44100。PID 3139563 完成采集预检，planner 选中 h264_rkmpp，1920×1080p60、CBR 8000000 bps、GOP 60、zero_copy=false。随后预检报 Unsupported: RTSP A/V publication requires a synchronized mux input plan，返回 1。启动瞬间唯一采样 RSS 9176 KiB，CPU 0.0%；未进入运行态，无队列或漂移样本。fuser 返回 1，两路 PCM 均 closed。未启动 VLC，未生成测试文件。

2026-12-09 为验证同步 planner 改动 2bcd975b，从 05e5d891 的 Git 归档同步自 5dfa6cc4 以来的五个差异文件到 /home/tang/MediaTranscode。首次 SSH 在认证阶段超时，重试后在 out/build/rk-release 八核增量构建完成 16/16，生成 media_transcode_realtime_video_cli。ldd -r 显示系统 libasound.so.2 和 /home/tang/ffmpeg-rkmpp-bfe755c0/lib/libavformat.so.62 均已解析。该次仅验证编译链接。

2026-12-09 同步 28296dd4 至正式工程，为验证双轨 RTSP 输出时钟在原 rk-release 满核重编，完成 243/243。沿用上述 FFmpeg 前缀、ALSA 和 CLI 位置。随后同步 2ee68c4d 的两个文件，Ninja 报 no work to do，归档时间戳早于已有对象，本次运行不能作为后两个改动的验证。使用上述完整双轨 RTSP 命令，audio_present=1、44100 Hz，PID 3302358 预检返回 1。原因为 ordered startup thresholds: maximumGap < preroll lhs_ns=511937500 rhs_ns=500000000。启动采样 RSS 12076 KiB，CPU 0.0%，未进入运行态。视频设备无持有者，PCM 均 closed，未生成测试文件。后续增量部署按实际解包时间更新变更文件，确保 Ninja 重编。

2026-12-09 从 8cde5701 Git 归档同步差异，用解包时刻更新源文件时间戳。复用正式工程的 rk-release、ALSA 和 ffenv 前缀，8 核增量构建 4/4，确认 MediaRealtimeAvSyncPlanningFactsResolver.cpp 和 MediaRealtimeRtpTranscodePlanner.cpp 均重新生成对象并链接 CLI。相同双轨 RTSP 命令，PID 3317169，audio_present=1、44100 Hz，启动瞬间 RSS 13760 KiB、CPU 0.0%。通过先前 maximumGap 与 preroll 校验，在运行时规划报 NotInitialized: A/V protocol output requires deployment and resolved output audio facts，退出 1。未进入运行态，无队列或漂移样本，无 VLC 播放。fuser 返回 1，两路 PCM 均 closed，无本轮临时测试文件。

2026-12-09 为验证协议层接管数据报部署约束，从 36b7e0dc Git 归档同步增量到 /home/tang/MediaTranscode。复用 out/build/rk-release 及其 ALSA 缓存，8 核编译完成 7/7，产物为该目录的 media_transcode_realtime_video_cli。ldd -r 解析到系统 libasound.so.2 及 /home/tang/ffmpeg-rkmpp-bfe755c0/lib/libavformat.so.62。该次只验证构建和动态链接。

### 2026-12-15 合并主线后恢复构建

229 正式工程上次 a76f42c8 构建日志停于 78/125，cc1plus 被终止，Ninja 报失败。核对源码换行后，从 Git 提交 00a938d3 同步相对 a76f42c8 的差异，验证 master 4fcdc2fd 合并结果。复用 /home/tang/MediaTranscode/out/build/rk-release、ALSA 缓存与 /home/tang/ffmpeg-rkmpp-bfe755c0，八核构建目标为该目录下的 media_transcode_realtime_video_cli。源机 xrandr 显示 HDMI-1 为 1920×1080 60 Hz，229 的 /dev/video11 查询时序返回 Link has been severed，power_present=0，未取得有效采集输入。

2026-12-15 重新插拔后 power_present=1，时序 1920×1080p60、148.5 MHz，audio_present=1、audio_rate=44100。00a938d3 编译在纯视频 RTSP 初始化缺少前瞻字段处失败；从 Git 同步 b1eee184 修复该字段后，重编暴露双轨 RTSP 错用 TS 会话描述重载。同步 d9f363ac 修正分派，复用上项工程、构建目录和库前缀八核重编完成 9/9，realtime CLI 链接系统 ALSA 和 ffenv 的 libavformat.so.62。仅验证信号恢复与构建。

2026-12-15 d9f363ac 使用正式目录首次双轨 RTSP 预检项的完整命令。PID 2325392，audio_present=1、44100 Hz，选中 h264_rkmpp 1080p60 CBR 8 Mbps，启动采样 CPU 0.0%、RSS 9248 KiB。协议规划返回 Unsupported: RTSP mux requires a scheduled publication runtime product，退出 1，未产生播放、队列及漂移样本。fuser 返回 1，两路 PCM 均 closed，未创建临时文件。

2026-12-15 从 Git 同步 97cddb15 至 /home/tang/MediaTranscode，复用 out/build/rk-release、系统 ALSA 和 /home/tang/ffmpeg-rkmpp-bfe755c0，八核构建 realtime CLI 完成 126/126。使用上项双轨 RTSP 命令，PID 2354828，44100 Hz 音频存在，启动 CPU 0.0%、RSS 9240 KiB。协议规划通过，图编译报 A/V domains must cover the complete graph with one output authority，返回 1。RTSP resource 与 mux 节点未加入输出域。无播放或漂移样本，fuser 返回 1，PCM 均 closed，无临时文件。

2026-12-15 从 Git 同步 1af1bf7c，沿用上项 229 工程、构建目录、库前缀和 CLI 位置。为验证节点归属，八核重编完成 5/5。同一双轨 RTSP 命令 PID 2360493，AAC 44100 Hz 双声道、1024 个采样/帧，启动 CPU 0.0%、RSS 14396 KiB。图覆盖校验通过后，注册校验报 A/V registration has no processing ownership contract for this node kind，FileOutput 缺少输出归属规则。退出 1，fuser 返回 1，PCM 均 closed。无播放或漂移样本，无临时文件，8554 未见监听。

2026-12-15 Git 872f7996 在上项相同环境中八核重编注册校验及 CLI 完成 3/3。同一命令 PID 2364814，启动 CPU 0.0%、RSS 13492 KiB，44100 Hz。因 switch 分组错误，其他输出节点也执行了 FileOutput 专属检查，报 A/V output resource must match the planned RTSP publication，退出 1。无运行期样本，fuser 返回 1，PCM 均 closed，无临时文件。

2026-12-15 Git b50e4b0a 在上项相同环境中八核重编节点分组修复及 CLI 完成 3/3。同一双轨命令 PID 2368640，44100 Hz，启动 CPU 0.0%、RSS 13504 KiB。编译出 26 个节点、37 条边和 37 条通道，同步域初始化报 A/V sync output authority is missing，退出 1。NTP 需求解析未识别 RTSP。fuser 返回 1，两路 PCM 均 closed，无临时文件或播放样本。

2026-12-15 Git b15a3017 在正式工程按上项环境八核重编 NTP 归属及 CLI 完成 3/3。相同双轨 RTSP 命令 PID 2373829，44100 Hz，已进入运行时启动，报 Scheduled output router requires bounded FIFO blocking ordered outputs。双轨 mux 边使用可丢帧策略，与路由器预留要求冲突。退出 1，fuser 返回 1，PCM 均 closed，无持续资源、漂移或播放样本，无临时文件。

2026-12-15 Git 06daba1d 原环境八核重编同步队列与 CLI 完成 3/3。相同命令 PID 2379328，audio_present=1、44100 Hz，启动 RSS 15176 KiB、CPU 0.0%。8554 未监听，进入运行期后 avformat_write_header (rtsp, session setup) 报 Connection refused (native=-111)，退出 1；峰值工作集 27873280 字节，载荷申请及归还各 14 次，编码包 0。fuser 返回 1，PCM 均 closed，无临时文件。此次仅验证 TCP 连接拒绝，未覆盖服务器认证拒绝及播放。

2026-12-15 06daba1d 使用上述双轨 CLI 命令，PID 2383122。服务端在 /home/tang/mediamtx-hdmi-v1.22.1 执行 MT_RTSPADDRESS=127.0.0.1:8554 MT_RTSPTRANSPORTS=tcp MT_RTMP=no MT_HLS=no MT_WEBRTC=no MT_SRT=no ./mediamtx mediamtx.yml，PID 2383086。启动日志显示环境变量未生效，短暂开启默认多协议监听。15:02:47 服务端报告 hdmi 两轨 MPEG-4 Audio、H264。15:02:48 节点 7 atomic_startup 报 audio sequence=96，已占 95/95 块、97280/97280 字节，新增 1024 字节失败。整机口径进程 CPU 平均 7.34%，工作集 27942912 至 141750272 字节，队列峰值 20，编码包 0，未验证播放与漂移。CLI 返回 1，服务已正常关闭并回收，fuser 返回 1，PCM 均 closed，无临时录制或日志。

2026-12-15 Git 3a31170d，/home/tang/MediaTranscode，ffenv /home/tang/ffmpeg-rkmpp-bfe755c0，八核重编启动保留规划，out/build/rk-release/media_transcode_realtime_video_cli 链接完成。重插后 1080p60 148.5 MHz，音频存在 44100 Hz。同上双轨命令 PID 2398710，/home/tang/mediamtx-hdmi-v1.22.1/mediamtx /dev/shm/hdmi.1ySaj2.yml PID 2398652，RTSP TCP 127.0.0.1:8554，默认 MoQ 另监听 8892/8893，生成 auto.key、auto.crt。两轨在线后节点 10 报 Activation release sequencer output has no planned target。CPU 整机 7.05%，工作集 28246016 至 155418624 字节，队列峰值 25，载荷申请归还各 453，编码包 0，无播放漂移证据。退出 1，PCM 均 closed，fuser 返回 1，配置已移除，服务监听已关闭。

2026-12-15 Git 3dbf5396，沿用上项源码目录、基础库及产物路径，八核重编启动释放端口校验完成 3/3。相同 HDMI 双轨 RTSP CLI 命令 PID 2419603，音频 44100 Hz。/home/tang/mediamtx-hdmi-v1.22.1/mediamtx /dev/shm/hdmi.ggSd7k.yml PID 2419253，关闭 MoQ、SRT、HLS、RTMP、WebRTC，ss 确认仅监听 127.0.0.1:8554 TCP，配置已删除。15:09:51 上线 MPEG-4 Audio + H264，15:10:10 执行 kill -INT 2419253。CLI 报 av_interleaved_write_frame (rtsp, media delivery) failed: Broken pipe (native=-32)，自行退出 1。整机口径 CPU 平均 12.61%、峰值 23.28%，工作集初始 27533312、峰值 241057792、末次 93114368 字节，队列峰值 206，末值 0，droppedBuffers=0，编码包计数 6306/6259，载荷申请归还各 31759。源时钟 19.349 秒时 filtered_phase_ns=22016、filtered_frequency_ppm=0。fuser 返回 1，两路 PCM closed，服务已回收。仅为发布及断连诊断，未验证 VLC 播放或长期同步。

2026-12-15 复用 Git 3dbf5396 板端 CLI。/home/tang/mediamtx-hdmi-v1.22.1/mediamtx /dev/shm/hdmi.SNxnLd.yml PID 2426662，仅回环 RTSP TCP，唯一配置路径 allowed。./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-av-rtsp --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 PID 2426731。音频存在 44100 Hz，15:11:32 服务端报 path 'hdmi' is not configured，CLI 报 avformat_write_header (rtsp, session setup) failed: Server returned 400 Bad Request (native=-808465656)，自行退出 1，区别于运行中断连的 media delivery。工作集峰值 27811840 字节，队列峰值 12、末值 0，编码包 0，无持续 CPU 或漂移样本。服务已回收，配置已删除，fuser 返回 1，PCM 均 closed。

2026-12-15 板端 Git 3dbf5396，/home/tang/mediamtx-hdmi-v1.22.1/mediamtx /dev/shm/hdmi.8fmq3I.yml PID 2443166，回环路径 hdmi 已配置。15:15:32 起两次 v4l2-ctl -d /dev/video11 --query-dv-timings 均返回 Link has been severed，audio_present=0，残留 rate=44100 不能证明音轨存在。上项相同 CLI 命令 PID 2443424、2443475 均预检报 HardwareUnavailable: HDMI input has no source power，退出 1。未进入 DAG，无持续资源和漂移样本。fuser 返回 1，PCM 均 closed，服务已回收、配置已移除。本次仅覆盖无信号启动，未覆盖运行中拔线。

2026-12-15 重插后排查。175 执行 DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority xrandr --query，两个 HDMI 均报 connected 1080p60。随后对 /sys/class/drm/card0-HDMI-A-{1,2}/edid 分别执行 wc -c 和 sha256sum，HDMI-1 为 256 字节（56960c5f…），HDMI-2 为 0 字节。229 执行 v4l2-ctl -d /dev/video11 --get-edid=format=raw | sha256sum 得 40436466…，--get-ctrl=power_present 为 0，--query-dv-timings 返回 Link has been severed。未确认任何一路与接收器匹配。--all 保留的 1080p60 不代表当前锁定。只读轮询 PID 2451794 已结束，未启动媒体进程，无文件残留。

### 2026-12-15 Windows 网络源双轨 RTSP 诊断

72cbf7b0，源码 D:/Code/MyCode/MediaTranscode，VS2026 在 out/build/x64-release 全量重建共享启动释放改动，两个 CLI 均链接完成。MediaMTX 1.22.1 仅启用回环 TCP，路径 hdmi。

```powershell
D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-mtx-1221.exe D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-mtx-1221.yml
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -vf scale=1920:1080,fps=60 -c:v libx264 -preset ultrafast -b:v 8M -maxrate 8M -bufsize 8M -g 60 -bf 0 -c:a aac -ar 44100 -ac 2 -b:a 128k -pcr_period 20 -f mpegts udp://127.0.0.1:45384?pkt_size=1316
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win-hdmi-reg --input-type mpegts-udp --input udp://127.0.0.1:45384 --open-timeout-ms 30000 --read-timeout-ms 3000 --analyze-duration-us 5000000 --probe-size 5000000 --mpegts-max-pcr-gap-ms 100 --egress-capacity-bps 1000000000 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=hdmi-local --rtsp-tcp rtsp://127.0.0.1:8554/hdmi
```

服务 PID 696。首次 CLI 先于源流启动，预检 failed to probe MPEG-TS input (native=-5)，退出 1。FFmpeg PID 35128 从 15:23:58 运行完整 120 秒，自行退出 0。15:24:08 CLI PID 36232 加入，初始 non-existing PPS 0 referenced，15:24:09 发布 H264、MPEG-4 Audio 两轨，服务提示 1472 > 1452 重新分包。VLC PID 36480 于 15:24:19 拉取两轨，原生 snapshot 15:24:47 确认游戏画面，显示帧 344→1632→2811→4775，播放音频块 302→1226→2074→3484，丢图 3、丢音频块 0。CLI 整机 CPU 均值 0.763%、峰值 4.645%，工作集 78544896→224010240→228335616 字节，峰值 228388864，队列峰值 264、末值 0，droppedBuffers=0，载荷申请归还各 127493。源时钟 27.96、53.25、95.39、109.44 秒 filtered_phase_ns 均为 20409、filtered_frequency_ppm=0。15:26:02 源结束后 CLI 自行报告 MPEG-TS av_read_frame lost its input source: I/O error (native=-5)，服务报告连接被重置。未取得该次 CLI 退出码，未覆盖全长播放或 HDMI 实机验收。
清理核验：按本轮进程身份关闭 VLC 和 MediaMTX，四个 PID 均已退出，已移除本轮服务程序、配置、压缩包和 VLC 快照，保留指定源。

2026-12-15 Windows 复测，同上四条命令，未改包长。MediaMTX PID 13140，CLI PID 26904 于 15:30:19 先启动，FFmpeg PID 19676 从 15:30:22 发送指定完整 120 秒源后退出 0。VLC PID 35308 首次请求早于 15:30:24 双轨上线，服务报 no stream is available，仍有 1472 > 1452 重新分包。15:31:10 经 VLC 本机 HTTP in_play 重开原地址，服务确认 TCP 双轨，15:31:20 原生快照确认画面，显示帧 534→1636→2708，播放音频块 440→1232→2002，丢图 1，丢音频块 0。CLI 整机 CPU 均值 0.756%、峰值 2.71%，工作集 78589952→227004416→227540992→228724736 字节，队列峰值 272、末值 0，droppedBuffers=0，载荷申请归还各 137555。源时钟 39.08、72.80、89.65、117.75 秒 filtered_phase_ns=20409、filtered_frequency_ppm=0。源自然结束后 CLI 报 MPEG-TS av_read_frame lost its input source: I/O error (native=-5)，退出 1。覆盖全长源输入，VLC 仅部分时段播放，不能据此判定丢图原因或全链路通过。

2026-12-15 运行中拔线失败。板端 Git 3dbf5396，沿用上述 /dev/video11 双轨 RTSP 命令，MediaMTX /dev/shm/hdmi.EPjzsj.yml PID 2578407，CLI PID 2578476。15:49:20 1080p60、44100 Hz 发布两轨，22.08 秒 filtered_phase_ns=2504。拔线后编码计数停在 14441/13778，排队 1284，15:50:09 服务端读超时。15:51:00 v4l2-ctl -d /dev/video11 --get-ctrl=power_present --query-dv-timings 返回 0、Link has been severed，ps -L -p 2578476 显示采集线程 mt-n1 等待 futex，ss 显示 CLOSE-WAIT。15:51:41 图中止，最终仅报 av_write_trailer Broken pipe (-32)，退出 1，未正确报告失锁。整机 CPU 均值 4.39%、峰值 22.34%，工作集初始 27942912、峰值 253603840、末值 54882304 字节，峰值队列 1368，停滞 17 个区间，载荷申请归还各 100678。清理检查时原 PID 已退出，未发清理信号。重试 PID 2588199 无源供电退出 1，fuser 返回 1、PCM 均 closed，服务器已回收，临时配置已删除。

2026-12-15 Git 0660a3c7，/home/tang/MediaTranscode，ffenv /home/tang/ffmpeg-rkmpp-bfe755c0，八核重编接收器失锁复核，out/build/rk-release/media_transcode_realtime_video_cli 完成 4/4。沿用上述 HDMI /dev/video11 → H.264 1080p60 CBR 8 Mbps、AAC CBR 128 kbps → RTSP 回环命令，MediaMTX /dev/shm/hdmi.Q6tMVS.yml PID 2598152，CLI PID 2598221，44100 Hz。15:54:11 两轨上线，15:56:23.529 拔线后节点 1 报 HardwareUnavailable: HDMI input has no source power，CLI 自行退出 1，服务同秒收到 EOF。132.777 秒 filtered_phase_ns=12032、filtered_frequency_ppm=0，整机 CPU 均值 12.66%、峰值 20.86%，工作集初始 28274688、峰值 207081472、末值 49876992 字节，峰值队列 204、末值 0，停滞 0，载荷申请归还各 228219。实时查询 Link has been severed，重试 PID 2607749 同因预检退出 1，fuser 返回 1、PCM 均 closed，服务已回收、配置已删除。验证拔线故障处理，未接 VLC。

2026-12-15 Git 0660a3c7 拔线后插回。16:00:33 /dev/video11 重新锁定 1920×1080p60、148.5 MHz，audio_present=1、44100 Hz。相同双轨 RTSP 命令 PID 2626208，MediaMTX /dev/shm/hdmi.JIwDOO.yml PID 2626142，16:01:05 发布 H264 和 MPEG-4 Audio，编码计数 68→6402。16:01:23 执行 kill -INT 2626142，CLI 报 av_interleaved_write_frame (rtsp, media delivery) Broken pipe (native=-32) 自行退出 1。整机 CPU 均值 12.71%、峰值 20.21%，工作集初始 28069888、峰值 211116032、末值 93777920 字节，队列峰值 203、末值 0，停滞和丢帧计数均 0。19.02 秒 filtered_phase_ns=16689，filtered_frequency_ppm=0。载荷申请归还各 31461，fuser 返回 1、PCM 均 closed，服务已回收，临时配置已删除。确认原设备标识可重开，未接 VLC。

2026-12-15 Git 0660a3c7，沿用上述双轨 RTSP 回环命令 PID 2637567，MediaMTX /dev/shm/hdmi.sbvLpf.yml PID 2637435。16:03:48 两轨上线。175 在 DISPLAY=:0 下执行 xrandr --output HDMI-2 --mode 1280x720 --rate 60 --pos 0x0，xrandr --query 确认切换，再执行 xrandr --output HDMI-2 --mode 1920x1080 --rate 60 --pos 0x0，确认两路均已恢复 1080p。229 执行 v4l2-ctl -d /dev/video11 --query-dv-timings，51 次宽度均为 1920，像素时钟 148500000 Hz，未触发接收端分辨率变化。52.71 秒 filtered_phase_ns=16361，整机 CPU 均值 12.67%、峰值 18.97%，工作集初始 27856896、峰值 410095616、末值 94769152 字节，队列峰值 209、末值 0。16:04:41 关闭服务器，CLI 报 media delivery Broken pipe (-32) 退出 1，fuser 返回 1、PCM 均 closed，服务已回收、配置已删除。该轮不能作为变更输入格式验收。

2026-12-15 同版同命令 PID 2648463，MediaMTX /dev/shm/hdmi.CTBLDO.yml PID 2648096。16:05:54 双轨上线，175 执行 xrandr --output HDMI-1 --mode 1280x720 --rate 60 --pos 0x0，随后 xrandr --output HDMI-1 --mode 1920x1080 --rate 60 --pos 0x0，xrandr 确认 HDMI-1 切换并恢复，HDMI-2 保持 1080p。229 同上 51 次时序查询仍为 1920 宽、148500000 Hz。53.30 秒 filtered_phase_ns=7833，整机 CPU 均值 12.41%、峰值 19.69%，工作集初始 27488256、峰值 206143488、末值 49930240 字节，队列峰值 201、末值 0。16:06:46 关闭服务器，CLI 报 media delivery Broken pipe (-32) 退出 1，fuser 返回 1、PCM 均 closed，服务已回收、配置已删除。接收端时序变化仍未复现。

2026-12-15 无 CLI 的双端时序对照。175 沿用 HDMI-2 的 xrandr 切换与恢复命令，grep -E 'Connector|Display mode' /sys/kernel/debug/dri/0/summary 确认 16:08:13 HDMI-A-2 为 1280x720p60，16:08:29 恢复 1920x1080p60。HDMI-A-1 保持 1080p60。229 从 16:08:09 至 16:08:41 执行 v4l2-ctl -d /dev/video11 --query-dv-timings 共 32 次，均为 1920 宽、148500000 Hz、60 fps。未启动媒体进程，无临时文件。源端模式变化未在接收器复现，不能据此认定 CLI 漏报。

### 2026-12-15 裸 RTP 双轨回环超期

Git 0660a3c7，d=/dev/shm/hdmi-rtp.rCuq3B。先执行 python3 -c，参数为下方代码，PID 2676124。确认绑定后启动 PID 2676206，每秒 ps -p 2676206 -o pid,pcpu,rss --no-headers。

```bash
./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 62152 --sdp "$d/output.sdp" --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128
```

```python
import socket,select,time,struct,os
socks={}
for port in range(62152,62156):
 s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM)
 s.bind(("127.0.0.1",port))
 socks[s]=port
print("bound",os.getpid(),flush=True)
stats={}
end=time.monotonic()+30
while time.monotonic()<end:
 for s in select.select(list(socks),[],[],0.2)[0]:
  b=s.recv(65536)
  if len(b)<8:continue
  p=socks[s]
  pt=b[1] if p%2 else b[1]&127
  seq,ts=struct.unpack("!HI",b[2:8])
  a=stats.setdefault((p,pt),[0,0,None,0,0])
  a[0]+=1
  a[1]+=len(b)
  if not p%2:
   if a[2]!=None and seq!=(a[2]+1)%65536:a[3]+=1
   a[2]=seq
   a[4]=ts
print("rx_stats",stats,flush=True)
```

1080p60，音频存在。收到 H264 PT96 共 100 包 952827 字节、序号跳变 0，MP4A-LATM/44100/2 PT97 共 54 包 1026 字节、序号跳变 6，未收到 RTCP。发送端提交 154 包 953853 字节，8 包在批次激活前超期，无 WouldBlock。16:10:04.593 节点 26 报 RTCP sender report exceeded maximum lateness，deadline_ns=2141417776，late_ns=79607008，limit_ns=42297898，自行退出 1。整机 CPU 均值 12.59%、峰值 16.67%，工作集 29405184 至 192847872 字节，队列峰值 209、末值 0。源时钟 2.77 秒 filtered_phase_ns=1，无长期漂移依据。fuser 返回 1，PCM 均 closed，接收进程已结束。未验收播放。

同版同命令 d=/dev/shm/hdmi-rtp.4A1hdB，CLI PID 2694127。接收 PID 2694013 使用 python3 -c 如下，只保留最近 14 个包头摘要，55 毫秒只用于筛选诊断输出。

```python
import socket,select,time,struct,os
socks={}
for port in range(62152,62156):
 s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM)
 s.bind(("127.0.0.1",port))
 socks[s]=port
print("bound",os.getpid(),flush=True)
stats={}
from collections import deque
history=deque(maxlen=14)
last={}
gaps=0
end=time.monotonic()+30
while time.monotonic()<end:
 for s in select.select(list(socks),[],[],0.2)[0]:
  b=s.recv(65536)
  if len(b)<8:continue
  p=socks[s]
  pt=b[1] if p%2 else b[1]&127
  seq,ts=struct.unpack("!HI",b[2:8])
  now=time.monotonic_ns()
  if p%2==0:
   if p in last and now-last[p]>55000000 and gaps<6:
    print("gap",p,(now-last[p])//1000,list(history),flush=True)
    gaps+=1
   last[p]=now
   history.append((p,seq,ts,len(b),now//1000))
  a=stats.setdefault((p,pt),[0,0,None,0,0])
  a[0]+=1
  a[1]+=len(b)
  if not p%2:
   if a[2]!=None and seq!=(a[2]+1)%65536:a[3]+=1
   a[2]=seq
   a[4]=ts
print("rx_stats",stats,flush=True)
```

首次音频间隔 152939 微秒，期间视频序号 6 至 14 连续，包长 790 至 10215 字节。首个超期 endpoint=3 sequence=17 的最迟启动 794535019 ns、实际激活 862579133 ns。接收视频 1155、音频 650、两轨 SR 各 4，合计 1813 与发送提交一致。视频序号跳变 0，音频 95 次，发送端 115 包激活前超期、WouldBlock=0。16:14:00.281 音频节点 26 报 RTCP sender report exceeded maximum lateness，迟到 44855407 ns，上限 42297898 ns，自行退出 1。整机 CPU 平均 12.95%、峰值 14.89%，工作集初始 28479488、峰值 229122048、末值 217886720 字节，队列峰值 218、末值 0，源时钟 18.96 秒 filtered_phase_ns=0。fuser 返回 1、PCM 均 closed，接收已结束。未接 VLC。

2026-12-15 Git a11a0c26，/home/tang/MediaTranscode，ffenv /home/tang/ffmpeg-rkmpp-bfe755c0，八核重编串行额度排队，out/build/rk-release/media_transcode_realtime_video_cli 完成 30/30。沿用上一轮双轨裸 RTP 命令及接收代码，d=/dev/shm/hdmi-rtp.f8cpM7，CLI PID 2715479，接收 PID 2715439。约 25 秒后 kill -INT 2715479，退出 0。视频 1577、音频 1044，序号均连续，两轨 SR 各 6，合计 2633 包 9340475 字节与提交一致。音频曾间隔 56255 微秒。deadline_misses=0、WouldBlock=0、workerErrors=0。整机 CPU 平均 12.95%、峰值 15.51%，工作集 29319168 至 218136576 字节，队列峰值 209、末值 0，源时钟 25.01 秒 filtered_phase_ns=0、filtered_frequency_ppm=0。fuser 返回 1、PCM 均 closed。仅板内短时诊断，不能替代长时或 VLC 验收。

### 2026-12-15 Windows 双轨裸 RTP 对照

Git a11a0c26，D:/Code/MyCode/MediaTranscode，VS2026 Release 在 out/build/x64-release 重新生成共享额度排队修改，配置及构建均返回 0。依次运行下列命令，PID 37492、35488、33576、23332。

```powershell
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win-hdmi-reg --input-type mpegts-udp --input udp://127.0.0.1:45384 --open-timeout-ms 30000 --read-timeout-ms 3000 --analyze-duration-us 5000000 --probe-size 5000000 --mpegts-max-pcr-gap-ms 100 --egress-capacity-bps 1000000000 --output-layout separate --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 62152 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-av-win11.sdp --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -vf scale=1920:1080,fps=60 -c:v libx264 -preset ultrafast -b:v 8M -maxrate 8M -bufsize 8M -g 60 -bf 0 -c:a aac -ar 44100 -ac 2 -b:a 128k -pcr_period 20 -f mpegts udp://127.0.0.1:45384?pkt_size=1316
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=hdmi-local D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-av-win11.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win11-vlc.log D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-av-win11.sdp
```

FFmpeg 120 秒自然结束返回 0。CLI 收到源中断报 MPEG-TS av_read_frame lost its input source (native=-5) 退出 1。整机 CPU 均值 1.25%、峰值 3.89%，工作集初始 79446016、峰值 233865216、末值 233840640 字节，队列峰值 254、末值 0，源时钟 25.57、69.78、105.77、119.15 秒 filtered_phase_ns=20409、filtered_frequency_ppm=0。78016 个数据报已提交，5 个批次激活前超期，首个 endpoint=4 sequence=8333，最迟启动 14520021410 ns、实际激活 14523780100 ns。VLC 初次 stopped，经 HTTP in_play 使用 file URI 重开后播放计数仍为 0，未观察到持续绑定接收端口，诊断日志未定位到原因。未通过播放验收。

2026-12-15 Windows 同版诊断，依次执行以下命令。首次 CLI PID 13268 早于源约 5 秒，预检 failed to probe MPEG-TS input (-5) 退出 1，VLC PID 34296 初次打开时 SDP 尚未生成。FFmpeg PID 36532 完整运行 120 秒退出 0。在同一源上重试 CLI PID 4672，VLC 经本机 HTTP in_play 重开 file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win12.sdp。

```powershell
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win-hdmi-reg --input-type mpegts-udp --input udp://127.0.0.1:45384 --open-timeout-ms 30000 --read-timeout-ms 3000 --analyze-duration-us 5000000 --probe-size 5000000 --mpegts-max-pcr-gap-ms 100 --egress-capacity-bps 1000000000 --output-layout separate --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 62152 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win12.sdp --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -vf scale=1920:1080,fps=60 -c:v libx264 -preset ultrafast -b:v 8M -maxrate 8M -bufsize 8M -g 60 -bf 0 -c:a aac -ar 44100 -ac 2 -b:a 128k -pcr_period 20 -f mpegts udp://127.0.0.1:45384?pkt_size=1316
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=hdmi-local --verbose=2 --log-verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win12.log D:\Code\MyCode\MediaTranscode\out\acceptance\hdmi-win12.sdp
```

VLC Live555 读取 578 字节，识别 video/H264 和 audio/MP4A-LATM，报 no data received in 10s, aborting。未证实整个接收等待窗口均有发包。CLI 提交 17686 个数据报，endpoint=4 sequence=8227 激活前超期。16:25:45.772 音频节点 30 输入队列 0，RTCP 报告迟到 19033254 ns，限制 16691726 ns，自行退出 1。整机 CPU 均值 1.49%、峰值 3.73%，工作集初始 79368192、峰值 231440384、末值 230055936 字节，队列峰值 155、末值 0。源时钟 28.87 秒 filtered_phase_ns=20408，filtered_frequency_ppm=0。未通过验收。

2026-12-15 Git 8d989477，/home/tang/MediaTranscode，ffenv /home/tang/ffmpeg-rkmpp-bfe755c0，八核重编 RTCP 定时器调度，out/build/rk-release/media_transcode_realtime_video_cli 完成 3/3。沿用双轨裸 RTP 命令和接收统计（准确脚本见 PID 2694013 项，仅将 end=time.monotonic()+30 改为 +135），d=/dev/shm/hdmi-rtp.0by8N7，接收 PID 2824575，CLI PID 2824734。120 次每秒采样后 kill -INT 2824734，退出 0。视频 8064 包、音频 5342 包，均无序号跳变，视频 SR 28、音频 SR 32，合计 13466 包 45035974 字节与发送提交一致，超期 0，workerErrors=0。整机 CPU 均值 12.94%、峰值 15.59%，工作集初始 28401664、末值及峰值 217362432 字节，队列峰值 211、末值 0。源时钟 24.03、86.70、116.01、125.10 秒 filtered_phase_ns=1，filtered_frequency_ppm=0。fuser 返回 1、PCM 均 closed，未接 VLC，仅板内发送及接收诊断。

2026-12-15 Git 8d989477，D:/Code/MyCode/MediaTranscode，VS2026 Release 在 out/build/x64-release 全量重编报告定时器。沿用上项三条命令，文件名 win12 改为 win14。CLI PID 37484，FFmpeg PID 34932 完整 120 秒返回 0，VLC PID 7860 在 SDP 生成后启动。Live555 识别两轨后无数据，netstat -ano -p UDP 未见绑定。netsh interface ipv4 show excludedportrange protocol=udp 确认 62152–62155 位于系统排除范围 62140–62239。未改系统设置。CLI 提交 77687 包，26 包激活前超期，源结束后报告 MPEG-TS av_read_frame lost its input source (-5) 自行退出 1。CPU 整机均值 0.775%、峰值 3.02%，工作集 79380480 至 233353216 字节，队列峰值 253、末值 0。源时钟 52.38、78.08、119.20 秒 filtered_phase_ns=20409、filtered_frequency_ppm=0。未通过接收验收。

2026-12-15 Windows 8d989477 沿用 win14 三条命令，仅将 --rtp-port 62152 改为 --rtp-port 45392，文件名 win14 改为 win15。CLI PID 17764，FFmpeg PID 37984 使用本机 test-continuous-120s.mp4 完整 120 秒返回 0，未经过 HDMI。VLC PID 33748 绑定 45392–45395，原生 snapshot 16:47:02 确认游戏画面，显示帧 1230→2290→3074→4569，播放音频块 942→1698→2261→3325，丢图 1、丢音频块 0。CLI 提交 77674 包，24 包激活前超期，首个 endpoint=3 sequence=1385。源结束报 MPEG-TS av_read_frame lost its input source (-5) 退出 1。CPU 整机均值 0.80%、峰值 2.90%，工作集 79495168 至 234455040 字节，峰值 234471424，队列峰值 254、末值 0。源时钟 43.09、60.58、86.28、119.18 秒 filtered_phase_ns=20409、filtered_frequency_ppm=0。确认回环双轨可播放，发送超期待查。

### 2026-12-15 指定桌面视频与板端回环对照

Git 8d989477，板端沿用双轨裸 RTP 命令，d=/dev/shm/hdmi-rtp.OIM94g，CLI PID 2883813。175 的 runuser PID 2166631、mpv PID 2166635，命令如下，时间戳 1797324647 至 1797324655，播放器退出 0，pgrep 未见残留。原文件为 2560×1440、AAC 44100 Hz、6.567 秒，未循环。

```bash
runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --no-terminal /home/tang/Video_weapon_skin_shuishanhunyu.mp4
```

板端 python3 -c 参数如下，PID 2883767，仅收包计数，不保存媒体。

```python
import socket,select,time,struct,os
socks={}
for port in range(62152,62156):
 s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM)
 s.bind(("127.0.0.1",port))
 socks[s]=port
print("bound",os.getpid(),flush=True)
stats={}
bins={}
end=time.monotonic()+50
while time.monotonic()<end:
 for s in select.select(list(socks),[],[],0.2)[0]:
  b=s.recv(65536)
  if len(b)<8:continue
  p=socks[s]
  pt=b[1] if p%2 else b[1]&127
  seq,ts=struct.unpack("!HI",b[2:8])
  if not p%2:
   bucket=bins.setdefault(int(time.time()),[0,0])
   bucket[(p-62152)//2]+=len(b)
  a=stats.setdefault((p,pt),[0,0,None,0,0])
  a[0]+=1
  a[1]+=len(b)
  if not p%2:
   if a[2]!=None and seq!=(a[2]+1)%65536:a[3]+=1
   a[2]=seq
   a[4]=ts
print("rx_stats",stats,flush=True)
for t,b in sorted(bins.items()):print("bin",t,*b)
```

1797324640 至 1797324661 视频约 363792 字节/秒，音频约 817 字节/秒，播放前后无明确变化。收到视频 2880、音频 1908、两轨 SR 各 11，与发送 4810 包一致，序号连续，超期 0。整机 CPU 均值 12.48%、峰值 15.10%，工作集 28749824 至 199270400 字节，队列峰值 209、末值 0，45.22 秒 filtered_phase_ns=0。kill -INT 2883813，退出 0，fuser 返回 1、PCM 均 closed。未确认内容对应关系，不作为音画验收。

同日独立输入诊断。175 同一 mpv 命令（runuser PID 2180007，mpv PID 2180014），1797324807 至 1797324819，退出 0，pgrep 无残留。runuser -u firefly -- env LC_ALL=C XDG_RUNTIME_DIR=/run/user/1000 pactl list short sinks 显示 hdmi0、hdmi1、all-outputs 均 RUNNING。229 不经转码，在 1797324798 至 1797324830 执行 v4l2-ctl -d /dev/video11 --stream-mmap=6 --stream-count=1800 --stream-to=-（PID 2895079），管道接 python3 -c（PID 2895080），参数如下。

```python
import sys,time,os
print("sampler",os.getpid(),flush=True)
last=None
bins={}
while True:
 frame=sys.stdin.buffer.read(1920*1080*3)
 if not frame:break
 sample=frame[::3072]
 b=bins.setdefault(int(time.time()),[0,0])
 b[0]+=1
 if last!=None and sample!=last:b[1]+=1
 last=sample
for t,b in sorted(bins.items()):print(t,*b)
```

BGR3、5760 字节/行、6220800 字节/帧。1800 帧每隔 3072 字节取样，全部相邻帧采样值相同。采样不能证明整帧逐字节相同。管道退出 0，fuser 返回 1，未落盘。未证实 175 播放内容到达 229，无转码或播放验收结论。

2026-12-15 X11 前台及整帧复核。175 的 loginctl show-session c4 显示 :0 Active=yes、LockedHint=no，xset q 显示 Monitor is On。执行以下命令，runuser PID 2190614，mpv PID 2190618。

```bash
runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal /home/tang/Video_weapon_skin_shuishanhunyu.mp4
```

1797324927 至 1797324941，xprop -root _NET_ACTIVE_WINDOW 结合 xprop -id 和 xwininfo -id 确认前台从 Mate-terminal 切换为全屏可见 mpv，1920×1080。播放器报告 VO x11 2560×1440、AO pulse 44100 Hz 双声道，源端丢帧 282，EOF 退出 0，pgrep 无残留。仅用于定位输入，无播放质量结论。

229 执行 v4l2-ctl -d /dev/video11 --stream-mmap=6 --stream-count=2100 --stream-to=-（PID 2903640），管道接 python3 -c（PID 2903641），参数如下。

```python
import sys,time,os
print("sampler",os.getpid(),flush=True)
last=None
bins={}
while True:
 frame=sys.stdin.buffer.read(1920*1080*3)
 if not frame:break
 sample=frame
 b=bins.setdefault(int(time.time()),[0,0])
 b[0]+=1
 if last!=None and sample!=last:b[1]+=1
 last=sample
print("last_bytes",len(last),"minmax",min(last),max(last))
for t,b in sorted(bins.items()):print(t,*b)
```

1797324916 至 1797324955，BGR3 每帧 6220800 字节，2100 帧逐字节比较未发生变化，末帧字节范围 0 至 255。管道退出 0，fuser 返回 1，无录制文件。未经过 CLI，未证实桌面变化到达接收器。

2026-12-16 用户从 175 端拔线后，09:18:35 在 229 运行 `v4l2-ctl -d /dev/video11 --query-dv-timings` 返回 Link has been severed，`v4l2-ctl -d /dev/video11 -L` 显示 power_present=0。175 的 `xrandr --query` 和 `grep . /sys/class/drm/*HDMI*/status` 仍报两个 connected。09:19:25 `wc -c /sys/class/drm/*HDMI*/edid` 分别为 256、0 字节，`dmesg | grep -i hdmi | tail -6` 显示 fdea0000.hdmi 的 DDC 读取失败。源端连接标志不能单独证明实际输出。只读查询，无媒体进程或临时文件。

2026-12-16 重插后 09:20:30，229 的 --query-dv-timings 和 --get-fmt-video 确认 1920×1080p60、148500000 Hz、BGR3。175 的 HDMI-A-2 EDID 仍为 0 字节。实际命令依次为 229 和 175。

```bash
set -o pipefail; date +%s; v4l2-ctl -d /dev/video11 --stream-mmap=6 --stream-count=2100 --stream-to=- 2> >(tr -d "<" >&2) | python3 -c 'import sys,os,time,itertools;print(os.getpid(),flush=True);it=iter(lambda:sys.stdin.buffer.read(6220800),b"");a,b=itertools.tee(it);next(b,None);print(sum(x!=y for x,y in zip(a,b)))' & p=$!; jobs -l; wait $p; echo rc=$?; date +%s; fuser /dev/video11; echo busy=$?
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /home/tang/Video_weapon_skin_shuishanhunyu.mp4 & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv
```

229 PID 2360112、2360113，1797384050 至 1797384090，2100 帧中相邻整帧仅 1 次不同，管道退出 0，采样速率约 45 至 60 fps。175 PID 1863796、1863809，1797384053 至 1797384067，退出 0。不能证明视频动作到达 HDMI IN。fuser 返回 1，ps、pgrep 无残留，无落盘媒体。

2026-12-16 重插后显示控制器复核。175 的 /sys/kernel/debug/dri/0/summary 两路均指向 0xf3006000，读取 crtc-{0,1}/crc/data 均返回无效参数。实际命令依次为 229、175。

```bash
set -o pipefail; date +%s; v4l2-ctl -d /dev/video11 --stream-mmap=6 --stream-count=2100 --stream-to=- 2> >(tr -d "<" >&2) | python3 -c 'import sys,os,time,itertools;print(os.getpid(),flush=True);it=iter(lambda:sys.stdin.buffer.read(6220800),b"");a,b=itertools.tee(it);next(b,None);import collections;print(collections.Counter(int(time.time()) for x,y in zip(a,b) if x!=y))' & p=$!; jobs -l; wait $p; echo rc=$?; date +%s; fuser /dev/video11; echo busy=$?
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /home/tang/Video_weapon_skin_shuishanhunyu.mp4 & p=$!; echo $p; sleep 1; pgrep -a -P $p; for i in {1..80}; do grep -E "fb=[1-9]" /sys/kernel/debug/dri/0/state | xargs; sleep 0.12; done | sort | uniq -c; wait $p; echo rc=$?; date +%s; pgrep -x mpv
```

229 PID 2368546、2368548，1797384195 至 1797384234，2100 帧相邻差异计数为空。175 PID 1876948、1876952，1797384199 至 1797384213，80 次采样两路均引用 fb=285，不能据此判断缓冲内容是否改变。双方退出 0，fuser 返回 1，ps、pgrep 无残留，无临时文件。

2026-12-16 HDMI 音频对照。175 的 pactl list sinks 显示两个 HDMI 均未静音、音量 100%。按顺序执行 229 和 175 命令。

```bash
set -o pipefail; date +%s; arecord -D hw:CARD=rockchiphdmiin,DEV=0 -t raw -f S16_LE -r 44100 -c 2 -d 30 | python3 -c 'import sys,array;print([max(map(abs,array.array("h",x))) for x in iter(lambda:sys.stdin.buffer.read(176400),b"")])' & a=$!; jobs -l; wait $a; echo rc=$?; date +%s; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status
date +%s; runuser -u firefly -- env XDG_RUNTIME_DIR=/run/user/1000 timeout 18 parec --device=alsa_output.platform-hdmi1-sound.stereo-fallback.monitor --format=s16le --rate=44100 --channels=2 | python3 -c 'import sys,array;print([max(map(abs,array.array("h",x))) for x in iter(lambda:sys.stdin.buffer.read(176400),b"")])' & a=$!; jobs -l; date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /home/tang/Video_weapon_skin_shuishanhunyu.mp4 & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv; wait $a; pgrep -x parec
```

175 监视管道 PID 1888450、1888451，播放 PID 1888453、1888461，1797384330 至 1797384345，mpv 退出 0。PulseAudio hdmi1 监视器前七秒峰值为 25127、21615、14374、23589、27799、10173、1030，随后为零。229 PID 2379630、2379631，1797384328 至 1797384358，30 个一秒窗口峰值全为 0，退出 0。源端混音存在信号，无法证明物理接口送出。板端收到静音 PCM，不能归为无音轨。PCM closed，pgrep 无播放器或采集残留，无临时文件。

2026-12-16 Windows 8d989477 本机网络回归，沿用 win15 三条命令，仅将 win15 换为 win19。FFmpeg PID 4212 完整 120 秒退出 0，CLI PID 30228 源结束报 av_read_frame lost its input source (-5) 退出 1。VLC PID 28736 显示帧 567→2131→3246→4315，播放音频块 490→1608→2406→3172，丢图 11→16。CLI CPU 整机均值 0.783%、峰值 3.867%，工作集 79462400→234274816 字节，峰值 234295296，排队峰值 254、末值 0。filtered_phase_ns=20409，filtered_frequency_ppm=0，末次源时钟 119.20 秒。提交 77750 包，25 包激活前过期。首个 endpoint=3 sequence=1378，latest_start_master_ns=4011717713，activation_started_master_ns=4012284700，晚 566987 ns，未发生 WouldBlock。缺少相邻批次时间，未定位等待阶段。

2026-12-16 Windows Git 0608f151，VS2026 在 D:/Code/MyCode/MediaTranscode/out/build/x64-release 全量重编两个 CLI，复核首个过期事件前一批的时序。沿用 win19 三条命令，文件名 win19 换为 win20。FFmpeg PID 15752 完整 120 秒退出 0。CLI PID 32512 源结束报 av_read_frame lost its input source (-5) 退出 1，末次源时钟 116.46 秒。VLC PID 6876 显示帧 286→2169→3506，播放音频块 303→1648→2605，丢图 15→18。整机 CPU 中 CLI 均值 1.22%、峰值 4.31%，工作集 79392768→232710144 字节、峰值 232722432，最大排队 244、末值 0。filtered_phase_ns=20408，filtered_frequency_ppm=0。提交 75674 包，22 包激活前过期。序号 6039–6045 release=11509298969、last_submitted=11512580500；随后 endpoint=4 序号 6046 release=11494525000、latest_start=11511215958、activation_started=11512621400（均为主时钟 ns）。前批发完时后包已超过最晚启动时间 1364542 ns，证实全局序号与释放时间逆序。尚未证明后包何时进入预约队列。

2026-12-16 Git 5ccd953b。参照 [GStreamer clocksync](https://gstreamer.freedesktop.org/documentation/coreelements/clocksync.html)，保留单个待发访问单元，以主时钟在计划释放点和较早 RTCP 时刻唤醒，避免提前占用串行票号。沿用原队列、代际取消和超期处理。Windows VS2026 在 out/build/x64-release 全量重建两个 CLI。229 从 8d989477 同步两个已提交源码差异并核对 Git 对象哈希，在 /home/tang/MediaTranscode/out/build/rk-release 复用 /home/tang/ffmpeg-rkmpp-bfe755c0 八核重编 media_transcode_realtime_video_cli，复测跨轨发送次序。板端执行如下。

```bash
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; python3 -c 'exec("import socket,select,time\ns=[socket.socket(socket.AF_INET,socket.SOCK_DGRAM) for i in range(4)]\nfor i,x in enumerate(s):x.bind((chr(46).join(map(str,[127,0,0,1])),62152+i))\nn=[0]*4;t=time.monotonic()+47\nwhile time.monotonic()<t:\n for x in select.select(s,[],[],0.2)[0]:x.recv(65535);n[s.index(x)]+=1\nprint(n)")' & a=$!; sleep 1; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 62152 --sdp "$d/output.sdp" --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $a $p; for i in {1..4}; do sleep 10; ps -p $p -o pid,pcpu,rss || break; grep -oE "filtered_phase_ns=[^ ]+" "$d/cli.log" | tail -1; done; kill -INT $p; wait $p; echo cli=$?; wait $a; fuser /dev/video11; echo busy=$?; grep -oE "committed_datagrams=[0-9]+|deadline_misses=[0-9]+|reservation_expired_before_batch_activation=[0-9]+" "$d/cli.log"; tail -2 "$d/cli.log"
```

229 PID 2431615 接收、2431619 转码，目录 /dev/shm/hdmi.g0HWdk。1080p60，40 秒主动 SIGINT 退出 0。视频 RTP/RTCP 2568/10，音频 1701/10，共 4289 与提交数一致。另有 1 包仲裁前过期，激活前过期 0。整机 CPU 中进程均值 13.04%、峰值 16.15%，10 至 40 秒 RSS 200444 KiB，filtered_phase_ns=22676，排队峰值 204、末值 0。ps 无残留，fuser 返回 1。仅诊断，未通过。

2026-12-16 Windows 5ccd953b，沿用 win20 的三条命令，仅将文件名 win20 改为 win21。MPEG-TS/UDP H.264 1080p60 8 Mbps、AAC 44.1 kHz 双声道 128 kbps 转双轨 RTP 同规格 CBR。FFmpeg PID 17852 完整 120 秒退出 0，CLI PID 17296 源结束后 av_read_frame lost its input source (-5) 退出 1。提交 75588 个数据报，deadline_misses、expired_unsubmitted_datagrams、submitted_after_deadline 均为 0。整机 CPU 中 CLI 均值 0.927%、峰值 2.494%，工作集 79552512→232898560 字节，队列峰值 248、末值 0。源时钟 8.33 至 116.28 秒采样 filtered_phase_ns=20408、filtered_frequency_ppm=0。VLC PID 7408 显示帧 2→1534→3547→5731，播放音频块 105→1206→2650→4218，丢图 0→31→31→31。发送超期未复现，不据此认定端到端无丢图或 HDMI 验收通过。

2026-12-16 5ccd953b HDMI BGR3 1080p60、PCM 44.1 kHz → 双轨 RTP H.264 1080p60 8 Mbps CBR、AAC 128 kbps CBR。沿用上节命令，接收器 +47 改为 +137，采样 {1..4} 改为 {1..13}，每次同时用 `grep -oE "queued=[0-9]+, peakQueued=[0-9]+" "$d/cli.log" | tail -1` 查看队列。/dev/shm/hdmi.5IUwvY，接收 PID 2449247，CLI PID 2449416。约 130 秒后 SIGINT 退出 0。视频 RTP/RTCP 8455/29、音频 5600/33，共 14117，与提交数一致，deadline_misses=0。整机 CPU 中进程均值 13.15%、峰值 15.43%，10 至 130 秒 RSS 均为 213148 KiB，排队 36 至 45、峰值 214、末值 0，workerErrors=0。131 次 filtered_phase_ns=22676、filtered_frequency_ppm=0。ps 无残留，fuser 返回 1，PCM closed。未复现上次仲裁前超期，不能据此排除偶发问题。未验证动态画面、实际声音和 VLC。

2026-12-16 229 缓冲导出探测。依据 [VIDIOC_EXPBUF](https://docs.kernel.org/userspace-api/media/v4l/vidioc-expbuf.html) 及目标 aarch64 /usr/include/linux/videodev2.h，空闲 /dev/video11 为 1080p BGR3 单平面，执行如下。

```bash
python3 -c 'import os,fcntl,array;print(os.getpid());v=os.open("/dev/video11",os.O_RDWR|os.O_NONBLOCK);r=array.array("I",[3,9,1,0,0]);fcntl.ioctl(v,0xc0145608,r);print(r);e=array.array("I",[9,0,0,os.O_CLOEXEC]+[0]*12);fcntl.ioctl(v,0xc0405610,e);print(e[4],os.readlink("/proc/self/fd/"+str(e[4])),os.lseek(e[4],0,os.SEEK_END));os.close(e[4]);r=array.array("I",[0,9,1,0,0]);fcntl.ioctl(v,0xc0145608,r);print(r);os.close(v)'
ffenv on
ffmpeg -hide_banner -h encoder=h264_rkmpp
ffmpeg -hide_banner -h filter=scale_rkrga
```

PID 2463631，REQBUFS 返回 3、capabilities=85，槽 0 平面 0 导出 fd 4，/dmabuf:2463631-python3，6221824 字节。close 后 REQBUFS(0) 返回 0 个，进程退出 0，fuser 返回 1。未采集内容、无临时文件。bfe755c0 的 h264_rkmpp 声明支持 bgr24 和 drm_prime，scale_rkrga 存在，两次查询都提示 mpp_platform: client 12 driver is not ready!。导出成功不证明导入或编码，生产仍使用 MMAP。

2026-12-16 Git 5ccd953b，本机 VLC 接收 HDMI MPEG-TS/UDP 单播。依次执行（本机口令隐去）。

```
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<本机临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-lan22- --snapshot-format=jpg udp://@:45386
cd /home/tang/MediaTranscode; source /opt/mt-tools/mtenv.sh; mtenv on; source /etc/profile.d/ffenv.sh; ffenv on; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; date +%s; sleep 3; tail -2 "$d/cli.log" | cut -c1-160
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /home/tang/Video_weapon_skin_shuishanhunyu.mp4 & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv
```

VLC PID 33928 绑定 45386，HTTP status.json?command=snapshot 两次原生快照，09:52:08 画面为终端与磁盘提醒，终端地址显示 174。175 的 runuser 2009901、mpv 2009911 在 1797385920 至 1797385934 播放指定视频，退出 0。VLC 显示帧 376→1187→1569，播放音频块 308→888→1160，丢图 5，丢音频块 0。229 PID 2470699，/dev/shm/hdmi.E0UFO6，09:51:43 至 09:52:11 自行退出 1，随后 SIGINT 未命中。InvalidArgument: MPEG-TS output clock already has a pending transaction or exhausted revisions。11470 包提交，超期 123、未提交 113。进程 CPU 整机均值 14.41%、峰值 18.32%，工作集 28676096→137850880、峰值 198447104 字节，排队峰值 203 末值 0，filtered_phase_ns=1258、filtered_frequency_ppm=0。fuser 返回 1、PCM closed。未通过。

2026-12-16 .174 HDMI-1 的 sha256sum /sys/class/drm/card0-HDMI-A-1/edid 与 .229 v4l2-ctl -d /dev/video11 --get-edid=format=raw | sha256sum 同为 40436466…e9448。使用 scp -3 -P 10022 root@192.168.130.175:/home/tang/Video_weapon_skin_shuishanhunyu.mp4 root@192.168.130.174:/dev/shm/hdmi.mfRuzj.mp4 临时传入 6935837 字节。沿用 lan22 单播 CLI 和 VLC，前缀改 hdmi-lan23-，加 --snapshot-width=480，执行 date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /dev/shm/hdmi.mfRuzj.mp4 & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv。

.174 PID 1812013、1812017 从 1797386185 至 1797386194，退出 0。229 PID 2486204，/dev/shm/hdmi.DdODDo，09:56:20 至 09:56:29.950，FileMuxNode 25 同一 MPEG-TS output clock pending transaction 错误自行退出 1。3004 包提交、514 超期、WouldBlock 1。进程 CPU 整机均值 13.37%、峰值 20.62%，工作集 28585984→184553472 字节、峰值 911740928，排队峰值 204 末值 0，filtered_phase_ns=2905。VLC 31020 两次快照均在 CLI 退出后，显示 282 帧，播放音频块 241，丢图 10，丢音频块 0，首张仍为桌面。fuser 返回 1、PCM closed。未通过。

2026-12-16 Git 3450a0be。参考 [FFmpeg 发送与接收状态机](https://ffmpeg.org/doxygen/trunk/group__lavc__encdec.html) 的背压处理，复用器在预取单元被跳过后继续轮询上一轨发送回执，再允许下一笔时钟事务。Windows VS2026 out/build/x64-release 全量重建两 CLI，229 从 5ccd953b 同步 MediaTsMuxSession.cpp 并核对 6431a959，复用 /home/tang/MediaTranscode/out/build/rk-release、/home/tang/ffmpeg-rkmpp-bfe755c0 八核重编 media_transcode_realtime_video_cli 复现同一过期场景。

沿用 lan22 的 HDMI 1080p60 → H.264 8 Mbps CBR、AAC 128 kbps CBR MPEG-TS/UDP CLI 命令，VLC 前缀 hdmi-lan24-，加 --snapshot-width=480 --snapshot-height=270。scp -3 -P 10022 root@192.168.130.175:/home/tang/Video_weapon_skin_shuishanhunyu.mp4 root@192.168.130.174:/dev/shm/hdmi.vY1fCO.mp4 首次超时，重试成功 6935837 字节。174 两次单独执行 date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /dev/shm/hdmi.vY1fCO.mp4 & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv。PID 1858026/1858030、1862716/1862722，均退出 0。229 PID 2512483 /dev/shm/hdmi.oKYuKy，1797386646 至 1797386711 共 65 秒，SIGINT 退出 0，workerErrors=0，原事务错误未复现。VLC PID 33420 原生快照 10:04:19、22、52、55、58，见指定游戏、桌面和再次游戏，首图底部有条纹。显示 385→572→1269→2351→2526→2695→3515 帧，音频块 339→2657，丢图 20，丢音频块 0，听感未确认。整机 CPU 中 CLI 均值 14.83%、峰值 22.40%，工作集 28499968→173924352、峰值 422498304 字节，队列峰值 209、末值 0。65 次 filtered_phase_ns=17392、filtered_frequency_ppm=0。提交 34712，超期 2174，未提交 2165，其中激活前过期 1884。eth0 千兆全双工，采样时 TX dropped=0。fuser 返回 1、PCM closed。画面损坏，未通过。

2026-12-16 Windows 3450a0be MPEG-TS/UDP 网络源转 MPEG-TS/UDP，H.264 1080p60 8 Mbps CBR、AAC 128 kbps CBR。实际命令（口令隐去）。

```powershell
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win25- --snapshot-format=jpg --snapshot-width=480 --snapshot-height=270 udp://@127.0.0.1:45386
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win-hdmi-reg --input-type mpegts-udp --input udp://127.0.0.1:45384 --open-timeout-ms 30000 --read-timeout-ms 3000 --analyze-duration-us 5000000 --probe-size 5000000 --mpegts-max-pcr-gap-ms 100 --egress-capacity-bps 1000000000 --output-layout mpegts --output-transport udp --output udp://127.0.0.1:45386 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -vf scale=1920:1080,fps=60 -c:v libx264 -preset ultrafast -b:v 8M -maxrate 8M -bufsize 8M -g 60 -bf 0 -c:a aac -ar 44100 -ac 2 -b:a 128k -pcr_period 20 -f mpegts udp://127.0.0.1:45384?pkt_size=1316
```

FFmpeg 17052 完整 120 秒退出 0，CLI 32800 源结束报 av_read_frame lost its input source (-5) 退出 1。82799 包提交，零超期，无时钟事务错误。整机 CPU 中 CLI 均值 1.20%、峰值 3.49%，工作集 79638528→230842368 字节，排队峰值 262、末值 0，载荷预约释放均 98796。源时钟末次 119.28 秒，采样 filtered_phase_ns=20409、filtered_frequency_ppm=0。VLC 33912 原生快照 10:06:41 见游戏画面，显示 521→3229→5708→7054 帧，播放音频块 411→5073，丢图 5、丢音频块 0。未复现板端单播发送压力。

2026-12-16 3450a0be，当前桌面静态对照。沿用 lan22 CLI、VLC 去除全部 --snapshot-* 参数，不启动 mpv。229 PID 2540121，/dev/shm/hdmi.eygAKZ，1797387014 至 1797387055，SIGINT 返回 0。VLC PID 33424 显示帧 661→1739、播放音频块 514→1287，丢图 10、丢音频块 0。CLI 整机 CPU 均值 14.30%、峰值 19.79%，工作集 28844032→137285632、峰值 207024128 字节，队列峰值 200、末值 0，42 次 filtered_phase_ns=14165、filtered_frequency_ppm=0。提交 16319、超期 237、未提交 229、WouldBlock 0。前后 grep ^Udp: /proc/net/snmp 的 SndbufErrors 均 10，tc -s qdisc show dev eth0 dropped 均 0。序号 694–727 共 34 包耗时 11.245 ms，累计物理服务 0.366 ms。序号 729 规划时刻 1783273579、物化 1783461415、激活 1783750753、最晚启动 1783763467、预约采样 1783782837 ns。序号 798 在物化时已晚于前缀截止点，不能只归因于网卡阻塞。fuser 返回 1、PCM closed，未通过。

2026-12-16 578423e8，依据 [FFmpeg mpegtsenc 周期检查](https://github.com/FFmpeg/FFmpeg/blob/master/libavformat/mpegtsenc.c) 将不可抢占批次的增长范围限制到最近维护释放时刻，保留硬截止点。229 从 3450a0be 同步 planner 对象 ce998a5d，复用 /home/tang/MediaTranscode/out/build/rk-release、/home/tang/ffmpeg-rkmpp-bfe755c0 八核重编 media_transcode_realtime_video_cli。沿用上一项静态单播命令，PID 2552832，/dev/shm/hdmi.0DgzrA，约 9 秒自行退出 1，IoFailure: HDMI VIDIOC_QUERY_DV_TIMINGS (native=22)。随后 v4l2-ctl -d /dev/video11 --query-dv-timings 为 1080p60、power_present=1，不能认定实际拔线。提交 3381 包，超期 20，序号 1243 物化 3449960725、截止 3450041076、激活 3450074768 ns。进程 CPU 整机均值 14.29%、峰值 19.90%，工作集 28811264→144699392 字节、峰值 416342016，排队峰值 203 末值 0，filtered_phase_ns=7116、filtered_frequency_ppm=0。VLC PID 10304 显示 405 帧、播放 328 音频块，丢图 5、丢音频块 0。fuser 返回 1、PCM closed，未完成对照。

2026-12-16 578423e8 同一静态单播命令重开。229 PID 2557326，/dev/shm/hdmi.GI2aLz，约 3.5 秒自行退出 1，A/V sync code=12 operation=atomic_startup，音频第 608 块超出 607 块容量，已保留 621568 字节。视频 197 帧覆盖 3.533349 秒，首尾 PTS 575837616643000、575841149992000 ns，音频 575837643854875 至 575841161678005 ns，maximum_gap_ns=16368883、preroll_ns=500000000。未编码，未形成漂移采样，VLC PID 2004 收到 0 字节。整机 CPU 中 CLI 均值 8.90%、峰值 10.36%，工作集 28798976→1203978240 字节，排队峰值 19、末值 0，载荷预约释放均 2468。fuser 返回 1、PCM closed，时序读回 1080p60。未通过，失败早于 TS 发送阶段。

2026-12-16 229 独立采集，先用 v4l2-ctl -d /dev/video11 --stream-mmap=6 --stream-count=6 --verbose --stream-to=/dev/null 确认 ts-monotonic、ts-src-eof，随后执行如下。

```bash
set -o pipefail; v4l2-ctl -d /dev/video11 --stream-mmap=6 --stream-count=1200 --verbose --stream-to=/dev/null 2>&1 | awk '/^cap dqbuf:/ {if(n){d=$9-t;if($5!=s+1)g++;if(d>0.033035){b++;if(b<8)print $5,d};if(d>m)m=d} else a=$9;t=$9;s=$5;n++} END{print n,t-a,g+0,b+0,m}' & q=$!; jobs -l; wait $q; echo rc=$?; fuser /dev/video11; echo busy=$?
```

PID 2561945、2561946 退出 0，1200 帧跨 19.9835 秒，序号连续，最大帧间隔 17.066 ms，无超过 33.035 ms 的样本，fuser 返回 1，无媒体落盘。此次没有同时运行转码，无法排除负载下的采集停顿。

2026-12-16 578423e8 再次沿用同一静态桌面单播 CLI、VLC 命令。229 PID 2564969，/dev/shm/hdmi.CgDMtT，1797387453 至 1797387494，41 秒后 SIGINT 退出 0。VLC PID 31512 显示 263→1637 帧，播放音频块 262→1246，丢图 10、丢音频块 0。整机 CPU 中 CLI 均值 14.36%、峰值 23.53%，工作集 28794880→182407168 字节，峰值 509378560，队列峰值 204 末值 0，41 次 filtered_phase_ns=22012、filtered_frequency_ppm=0。提交 16341，超期 132、未提交 124、激活前过期 81、WouldBlock 0。序号 793 的原始截止点和批次截止点均 2913158187 ns，激活 2911498400，预约采样 2913544474 ns。fuser 返回 1、PCM closed。与前次 41 秒相比超期减少，仍未通过，不能推定动态负载改善。

2026-12-16 543a26b3，参考 [WebRTC 队列排空速率](https://webrtc.googlesource.com/src/+/refs/heads/main/modules/pacing/pacing_controller.cc#720)，按剩余 TS 数据与每轨计划服务窗口计算速率下限，保留传输硬截止点和峰值。229 从 578423e8 同步五个 Git 源文件并核对哈希，复用 /home/tang/MediaTranscode/out/build/rk-release、/home/tang/ffmpeg-rkmpp-bfe755c0 八核重编 media_transcode_realtime_video_cli。沿用同一静态桌面单播 CLI、VLC 命令。229 PID 2581059，/dev/shm/hdmi.Ygm5hE，1797387741 至 1797387782，41 秒 SIGINT 退出 0。VLC PID 12048 显示 524→1528 帧，播放音频块 416→1138，丢图 5、丢音频块 0。整机 CPU 中 CLI 均值 14.46%、峰值 23.56%，工作集 29347840→163434496 字节、峰值 329187328，排队峰值 200 末值 0，42 次 filtered_phase_ns=18097、filtered_frequency_ppm=0。提交 16845，WouldBlock 10，超期 0，fuser 返回 1、PCM closed。静态对照不能替代动态验收。

2026-12-16 543a26b3，同 lan24 的 CLI、VLC 和文件临时传输命令，快照前缀 hdmi-lan30-，临时名 /dev/shm/hdmi.VkAhLs.mp4，174 执行一次 date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /dev/shm/hdmi.VkAhLs.mp4 & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv。PID 1981536/1981540 退出 0。229 PID 2590207，/dev/shm/hdmi.pq0aM9，1797387907 至 1797387952，45 秒 SIGINT 返回 0。VLC 28064 原生快照 10:25:25、29 两张游戏画面下部均有条纹，显示 805→1032→1324 帧，音频块 614→776→985，丢图 4、丢音频块 0。整机 CPU 中 CLI 均值 14.65%、峰值 21.05%，工作集 28880896→161771520 字节、峰值 329277440，队列峰值 202 末值 0，46 次 filtered_phase_ns=6857、filtered_frequency_ppm=0。提交 22573 包、WouldBlock 16、超期 1504、未提交 1501、激活前过期 1425。TS peak_pending_bytes=1104312、maximum_mux_input_after_emit_ns=61787954，序号 5628 在提交前已晚于协议截止点。最迟成功包 21970 的 not_before=40144251653、submit_started=40176718343 ns，晚 32.47 ms。fuser 返回 1、PCM closed。动态复测失败。

2026-12-16 Git 543a26b3，复核共享 TS 速率规划，Windows VS2026 在 out/build/x64-release 全量重编两个 CLI。沿用 win25 三条命令，仅快照前缀改 hdmi-win31-。FFmpeg PID 7256 完整 120 秒返回 0，CLI PID 21224 在源结束后报 av_read_frame lost its input source (-5) 退出 1。提交 83261 包，零超期，WouldBlock 0。整机 CPU 中 CLI 均值 1.42%、峰值 3.90%，工作集 79511552→230498304 字节，排队峰值 267、末值 0，末次源时钟 119.34 秒，采样 filtered_phase_ns=20409、filtered_frequency_ppm=0。VLC PID 3396 原生快照 10:27:26 显示游戏画面，显示 625→3060→5284→7053 帧，音频块 487→5073，丢图 5、丢音频块 0。未复现板端动态画面条纹。

2026-12-16 543a26b3，沿用 lan30 CLI 和单次播放，临时文件名换为 /dev/shm/hdmi.4Pc2Sm.mp4，VLC 用 lan26 无快照命令。229 PID 2617802，/dev/shm/hdmi.A0uI83，1797388274 至 1797388335，61 秒 SIGINT 返回 0。174 PID 2019174、2019178 单次播放退出 0，VLC 16320 显示 1379→2777 帧，音频块 1062→2114，丢图 21、丢音频块 0。进程 CPU 整机均值 14.43%、峰值 24.47%，工作集 28807168→185925632 字节，峰值 708325376，队列峰值 210 末值 0，60 次 filtered_phase_ns=22530、filtered_frequency_ppm=0。提交 27616，超期 1629、未提交 1626、WouldBlock 54。fuser 返回 1、PCM closed。ss -unamp 确认 CLI UDP fd 24，以下内存采样 PID 2618919，SndbufErrors 全程 36→90，采样窗口 49→79。线程 2617841 在发送队列常见 0x1cb00 字节时多次等待 poll，观测最长 29.62 ms，对应 schedstat 等待 CPU 增量 19542 ns。为采样值，不能当作完整系统调用耗时。未通过。

```bash
python3 -c 'import os,time,sys,glob
root="/proc/"+sys.argv[1]
inode=os.readlink(root+"/fd/24")[8:-1]
def errors():return int([l for l in open("/proc/net/snmp") if l.startswith("Udp:")][-1].split()[6])
n=errors();end=time.monotonic()+24
print(os.getpid(),inode,n,flush=True)
while time.monotonic()<end and os.path.isdir(root):
 m=errors()
 if m>n:
  n=m
  q=[l.split()[4] for l in open("/proc/net/udp") if inode in l]
  for t in glob.glob(root+"/task/*"):
   if "poll" in open(t+"/wchan").read():
    a=time.monotonic();s=open(t+"/schedstat").read().split()
    while "poll" in open(t+"/wchan").read() and time.monotonic()<end:time.sleep(.001)
    print(n,q,t,round(1000*(time.monotonic()-a),2),int(open(t+"/schedstat").read().split()[1])-int(s[1]),flush=True)
 time.sleep(.002)
print("end",n)' "$p"
```

2026-12-16 d911cec8，依据 Linux v5.10 include/net/sock.h 的 sock_writeable 半容量门限及 socket(7) 双倍记账，复用现有实测计费，在原最低要求以上按单次原子提交和内核上限规划，未调整系统。功能分支源码同步至 .229 /home/tang/MediaTranscode，ffenv /home/tang/ffmpeg-rkmpp-bfe755c0，out/build/rk-release 8 核增量生成同目录 CLI。Windows VS2026 out/build/x64-release 全量 854 步成功。

```text
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /dev/shm/hdmi.eYG0y1.mp4 & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv
cd /home/tang/MediaTranscode; source /opt/mt-tools/mtenv.sh; mtenv on; source /etc/profile.d/ffenv.sh; ffenv on; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; date +%s; sleep 3; tail -2 "$d/cli.log" | cut -c1-160
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-lan33- --snapshot-format=jpg --snapshot-width=480 --snapshot-height=270 udp://@:45386
```

lan33 失败。CLI 2640319 启动约 3.53 s 后退出 1，atomic_startup code=12，PCM 第 608 块超过 607 块容量，视频 190 帧跨 3533359000 ns，峰值队列 19，进程平均单核 75.24%，RSS 28536832 → 1168924672 B。未编码，无漂移样本。VLC 31028 收 0 B，无快照。.174 runuser 2057334 / mpv 2057338 在 CLI 退出后播放 14 s 返回 0。不能判断发送缓冲效果。

### lan34 动态 HDMI 1080p60 → H.264 8000 kbps CBR / AAC 128 kbps CBR → MPEG-TS/UDP 诊断

沿用 lan33 d911cec8 的三条命令，替换 eYG0y1 为 G922R6、lan33 为 lan34。指定视频来自 .175，.174 runuser 2079110 / mpv 2079114 播放 14 s 返回 0。板端 CLI 2652644 共 34 s，VLC 31484 原生快照从桌面切入游戏，底边细绿线待查，显示 1717 帧丢 12 帧，播放 1274 音频块丢 0，尚未确认听感同步。发送 18651 包，would_block、deadline_misses、expired 均 0，系统 SndbufErrors 90 → 90。单核平均 117.41%，RSS 178420 → 181276 → 175304 KiB，启动峰值 748965888 B，队列 51 → 49 → 0，峰值 202，33 个漂移样本相位 17263 ns、频差 0 ppm。桌面继续输出，观测后 SIGINT 清理返回 0，视频无占用、ALSA closed。仅诊断，启动间歇失败仍需处理。

lan35，沿用 lan33 的 CLI、VLC（前缀 hdmi-lan35-），仅桌面。v4l2-ctl -d /dev/video11 --query-dv-timings 实测 1920×1080p60，148500000 Hz。CLI 2659671 运行 16 s，单核平均 111.68%，RSS 153380 → 165716 KiB，队列 43 → 0 峰值 202，17 个相位样本 19950 ns / 0 ppm，6249 包零阻塞零过期。VLC 10512 显示 593 丢 5，播放音频 464 丢 0。SIGINT 清理返回 0，V4L2、ALSA 释放。关键异常为 3 槽峰值租用 1，序号 0 至 749 连续，但 PTS 577529327511 至 577545160959 µs 覆盖约 950 个帧周期，实际只有 749 个间隔，序号连续不足以证明采集完整。

2026-12-16 lan36，功能分支 a2aeea0d 同步至 .229 /home/tang/MediaTranscode，使用 /home/tang/ffmpeg-rkmpp-bfe755c0，out/build/rk-release 8 核重编同目录 CLI。根据 Rockchip develop-5.10 rk_hdmirx.c:2811–2833 缺 next_buf 跳过完成通知，以及 GStreamer gstv4l2object.c:5545–5566 区分驱动和下游持有量，按复制租用和待取批次分别记槽。沿用 lan35 CLI 与 VLC，前缀 hdmi-lan36-。CLI 2668222 运行 17 s，单核平均 115.59%，RSS 152152 → 146128 KiB，峰值 222339072 B，队列 41 → 0 峰值 198，18 个相位样本 1701 ns / 0 ppm，7007 包零阻塞零过期。VLC 33436 显示 720 丢 5，播放 555 丢 0。SIGINT 清理返回 0，设备释放。4 槽峰值租用 1，序号 0–925，PTS 577682678578 至 577699478692 µs，约 55.06 fps，仍差约 83 帧，未通过采集完整性验证。

2026-12-16 lan37，功能分支 3a7dc90f 同步至 .229 /home/tang/MediaTranscode，以 /home/tang/ffmpeg-rkmpp-bfe755c0 在 out/build/rk-release 8 核重编同目录 CLI。参考 GStreamer latency tracer 分阶段统计。沿用 lan35 命令，VLC 前缀 hdmi-lan37-。CLI 2677003 约 17 s，单核平均 116.14%，RSS 152912 → 158852 KiB，峰值 204677120 B，队列 43 → 0 峰值 201，18 个样本相位 19452 ns / 0 ppm，7015 包零阻塞零过期。VLC 1496 显示 714 丢 5，播放 549 丢 0。SIGINT 清理返回 0，设备释放。4 槽 924 帧跨 16833452 µs，成功读取、分配、复制含属性、归还累计分别为 16868、6070、9544813、14472 µs。复制平均 10.33 ms，租用最长 48.301 ms，120 次超过帧周期，归还至下次读出最长 22.148 ms。未通过采集完整性验证。

2026-12-16 lan38，功能分支 40d8a538 同步至 .229 /home/tang/MediaTranscode，使用 /home/tang/ffmpeg-rkmpp-bfe755c0 在 out/build/rk-release 8 核重编同目录 CLI，比较 FFmpeg AVBufferPool。沿用 lan35 命令，VLC 前缀 hdmi-lan38-。CLI 2685776 约 16 s，单核平均 118.03%，RSS 两次 231076 KiB，峰值 236621824 B，队列 42 → 0 峰值 192，18 个样本相位 5851 ns / 0 ppm，6672 包零阻塞零过期。VLC 19008 显示 694 丢 5，播放 535 丢 0。SIGINT 清理返回 0，设备释放。4 槽 895 帧跨 16316777 µs，约 54.79 fps，复制平均 9.94 ms，租用最长 50.451 ms，118 次超过帧周期，归还至下次读出最长 21.359 ms。缓冲池保留更多内存且未改善完整性，撤回该方案。

2026-12-16 功能分支 2d7d745c 同步至 .229 /home/tang/MediaTranscode，撤回无收益的图像池后使用 /home/tang/ffmpeg-rkmpp-bfe755c0 在 out/build/rk-release 8 核重编同目录 CLI 成功，CaptureInputNode.cpp 哈希恢复为 f4f804a458e6fbf73e04d2779326d5a97b75b02c。视频设备无占用，PCM closed。

### 2026-12-16 HDMI DMA-BUF 互操作诊断（不计入链路验收）

当前分支 b424ce06，.229 /home/tang/MediaTranscode，mtenv on、ffenv on（/home/tang/ffmpeg-rkmpp-bfe755c0）。在 out/build/rk-release 用 g++ -std=c++20 -O2 -x c++ - -o "$probe" $(pkg-config --cflags --libs libavcodec libavutil librga) 从标准输入编译一次性能力探针，probe=out/build/rk-release/hdmi-probe.5r2auJ。执行 `"$probe" & pid=$!; echo pid=$pid; for i in 1 2 3; do sleep 1; ps -p "$pid" -o pid,pcpu,rss || break; done; wait "$pid"; echo rc=$?; fuser /dev/video11; echo busy=$?`。无媒体文件或测试脚本落盘。

PID 2697779，/dev/video11 实测 BGR3 1920×1080p60、行距 5760，4 个 MMAP 槽各 VIDIOC_EXPBUF 6221824 B，importbuffer_fd 返回 1–4。每帧 DQBUF 后由 av_hwframe_get_buffer 取得 RKMPP DRM_PRIME NV12（探针池 8，首帧 pitch 1920、色度偏移对应 1080 行、对象 5136384 B），imcvtcolor 同步转换后释放目标导入句柄、QBUF，再向 h264_rkmpp 送同一帧并收包，STREAMOFF 后排空。CBR 8000 kbps、GOP 60，360 帧跨 5983374 µs，360 包 2404408 B。出队后至归还累计 634926 µs，峰值 2660 µs，CPU 7 → 6.3%，RSS 8732 → 9652 KiB。退出 0，设备释放。启动 client 12 driver is not ready，退出 mpp_mem_pool_put invalid mem pool ptr caller mpp_frame_deinit，须核实生命周期。未经过 DAG、PCM 或网络，无 A/V 漂移与队列结论。

2026-12-16 4a7e5a2c，沿用上一项板端目录、前缀、编译及运行命令，临时产物 out/build/rk-release/hdmi-probe.Z2H6Of，增加排空和释放边界标记，执行 "$probe" 2>&1，ldd 确认 libavcodec.so.62、librga.so.2、librockchip_mpp.so.1 均来自 bfe755c0。PID 2704325，360 帧跨 5983377 µs，360 包 2404514 B，出队至归还累计 646254 µs、峰值 2650 µs，CPU 9 → 4.7%，RSS 8660 → 9452 KiB。启动仍报告 client 12 driver is not ready。收到 AVERROR_EOF 后，avcodec_free_context 内再次出现 mpp_mem_pool_put invalid mem pool ptr caller mpp_frame_deinit，此时外部帧池、设备及源 RGA 句柄仍在，随后分别释放，退出 0，无设备占用。未确认库内部具体责任，不能把其他版本源码当作当前二进制证据。

2026-12-16 功能分支 f8b77e84，接入 RGA 独立硬件帧。Windows VS2026 out/build/x64-release 全量 854 步成功，.229 /home/tang/MediaTranscode 在 /home/tang/ffmpeg-rkmpp-bfe755c0 下 out/build/rk-release 8 核重编同目录 CLI 187 步成功。win39 共享规划回归命令如下。

```text
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win39- --snapshot-format=jpg --snapshot-width=480 --snapshot-height=270 udp://@127.0.0.1:45386
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win-hdmi-reg --input-type mpegts-udp --input udp://127.0.0.1:45384 --open-timeout-ms 30000 --read-timeout-ms 3000 --analyze-duration-us 5000000 --probe-size 5000000 --mpegts-max-pcr-gap-ms 100 --egress-capacity-bps 1000000000 --output-layout mpegts --output-transport udp --output udp://127.0.0.1:45386 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -vf scale=1920:1080,fps=60 -c:v libx264 -preset ultrafast -b:v 8M -maxrate 8M -bufsize 8M -g 60 -bf 0 -c:a aac -ar 44100 -ac 2 -b:a 128k -pcr_period 20 -f mpegts udp://127.0.0.1:45384?pkt_size=1316
```

FFmpeg 18948 完整 120 s 退出 0，CLI 28860 源结束后 av_read_frame native=-5 退出 1，单核平均 19.93%，工作集 225865728 → 227512320 → 229523456 → 230580224 B，队列峰值 246 结束 0，相位采样 20410 ns / 0 ppm。发送 82589 包，零阻塞零过期。VLC 6008 显示 7053 丢 5，播放 5073 丢 0。两次缩略快照内容变化，底边细绿线在 Windows 回环亦出现，待原尺寸复核。

### lan40 HDMI 1080p60 BGR3 → RGA NV12 DRM PRIME → H.264 8000 kbps CBR / AAC 128 kbps CBR → MPEG-TS/UDP

f8b77e84，命令如下。

```text
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-lan40- --snapshot-format=jpg udp://@:45386
cd /home/tang/MediaTranscode; source /opt/mt-tools/mtenv.sh; mtenv on; source /etc/profile.d/ffenv.sh; ffenv on; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; date +%s; sleep 3; tail -2 "$d/cli.log" | cut -c1-160
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /dev/shm/hdmi.3aSL6T.mp4 & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv
```

CLI 2750588 共 116 s，日志确认 video_encode.input_contract drm_prime=1，MPP stride 1920×1080。.174 runuser 2246090 / mpv 2246100 播放指定 MP4 15 s 退出 0。VLC 36036 显示 6554 丢 9，播放 4772 丢 0。三张原尺寸快照覆盖桌面和游戏，底三行未找到 G 同时超过 R、B 各 40 的像素，不作为颜色验收。单核平均 64.67%，RSS 30776 → 30776 → 32364 KiB，CmaFree 20504 → 20504 → 退出后 43488 KiB，FD 两次 65。队列 44 → 45 → 0 峰值 197，116 样本相位 22676 ns、0 ppm。提交 52372 包，无阻塞，但切换动态内容期间共 653 次超期，587 包激活前过期、63 包激活后过期、3 包晚交。首个超期序号 34881，批次 31/34，释放至截止 23.258 ms，激活时仅剩 1.026 ms。观测后 SIGINT，退出 1，Cancelled: FFmpegNodeRuntime output channel closed，未打印采集序号汇总，无法证明帧率。图载荷预留/释放均 228904，设备已释放，未见 invalid mem pool。未通过。

2026-12-16 lan41，功能分支 27e4f072 同步至 .229 /home/tang/MediaTranscode，使用 /home/tang/ffmpeg-rkmpp-bfe755c0 在 out/build/rk-release 8 核重编同目录 CLI 以统一采集退出统计。沿用 lan40 CLI、VLC 命令，前缀 hdmi-lan41-，仅桌面。CLI 2767302，20 s，DRM PRIME 1920×1080，4 槽峰值租用 1，序号 0 至 1220 无断点，PTS 579372422344 → 579392755803 µs，对应 59.9996 fps。单核平均 63.20%，RSS 三次 30732 KiB，队列 46 → 44 → 0 峰值 195，22 样本 0 ns / 0 ppm。VLC 30460 显示 941 丢 5，播放 710 丢 0。提交 8317 包、阻塞 0、过期 59。首个过期序号 38，批次 0/34，规划时刻 687578334、交付 687636377、物化 687799421、激活 688009424、截止 687988529 ns，单包服务 10752 ns。SIGINT 清理退出 0，设备释放，未复现取消异常。

lan42 27e4f072，沿用 lan40 三条命令，VLC 前缀 hdmi-lan42-，.174 内存文件 hdmi.9mOYl0.mp4，runuser 2287918、mpv 2287925 播放 15 s 返回 0。CLI 2778539 共 45 s，2706 帧跨度 45083638 µs，无序号中断，约 59.9996 fps。单核平均 66.80%，RSS 30580 → 31896 → 31896 KiB，队列 47 → 44 → 0 峰值 196，46 个样本 22676 ns / 0 ppm。VLC 32868 显示 2356 丢 5，播放 1743 丢 0，原尺寸快照底三行未见强绿像素。提交 23195 包、阻塞 0，730 次超期含 728 次未交、2 次晚交，686 次在激活前已过期，峰值待发 1365068 B。首个过期序号 7577，前一批次只有 7575，启动晚 144745 ns，提交耗时 29459 ns。媒体批次 [476,510) 规划时刻 17177169120、预计可用 17177403168、物化 17177794463、激活 17178027509、截止 17178049640 ns，激活时剩 22.131 µs。清理 SIGINT 返回 0，设备释放。未通过。

### lan43 HDMI BGR3 1080p60 → RGA NV12 → H.264 8000 kbps CBR / AAC 128 kbps CBR → MPEG-TS/UDP 复测

2026-12-16 2664608c 同步至 .229 /home/tang/MediaTranscode，使用 /home/tang/ffmpeg-rkmpp-bfe755c0 在 out/build/rk-release 8 核重编同目录 CLI，Windows VS2026 out/build/x64-release 全量 854 步通过。参考 [RFC 2212](https://www.rfc-editor.org/rfc/rfc2212.html) 区分串行服务和额外延迟，自动估计按整批之间的交付次数计入既有释放抖动，非实测上界，不改显式部署限制。沿用 lan40 三条命令，前缀 hdmi-lan43-，文件 hdmi.RPx28l.mp4。首次 SSH reset，VLC 收 0 B，重新登录确认没有 CLI、设备占用或临时目录后同命令开流。

.174 runuser 2360000、mpv 2360004 播放 14 s 返回 0。CLI 2827426 运行 46 s，2795 帧跨 46567218 µs，序号连续。单核平均 68.67%，RSS 30972 → 32344 → 32344 KiB，队列 45 → 44 → 0 峰值 201，48 样本 22676 ns / 0 ppm。AU 窗口 59704893 ns，两轨初始窗口均 7948716 ns，积压最大驻留 20884062 ns，峰值待发 1155824 B，小于 lan42。提交 24886 包，零阻塞、零超期、未发布过期 AU 为 0。VLC 36140 显示 2428 丢 10，播放 1783 丢 0，原尺寸快照底三行强绿像素数 0/1/0。SIGINT 清理返回 0，设备释放。单轮诊断不能证明覆盖更大突发，声音内容与同步尚未验收。

win44 2664608c Windows MPEG-TS/UDP 1080p60 H.264 8 Mbps、AAC 44.1 kHz 128 kbps 转同规格 CBR。沿用 win39 三条命令，前缀 hdmi-win44-，删除 --snapshot-width=480 --snapshot-height=270。FFmpeg 3056 完整 120 s 退出 0，CLI 28960 源结束后报 av_read_frame native=-5 退出 1。单核平均 20.82%，工作集 226623488 → 228331520 → 229761024 → 230408192 B，队列峰值 258 结束 0，116 个漂移样本，末值 20408 ns / 0 ppm。AU 窗口 120922548 ns，两轨初始服务窗口 7755676 ns。81922 包零阻塞零超期。VLC 4428 显示 6994 丢 5，播放 5030 丢 0，两次原尺寸快照底三行强绿像素均为 0。

### 45 · 2026-12-16 HDMI 1080p60 → H.264 CBR 8000 kb/s + AAC CBR 128 kb/s → RTSP/TCP（读端丢帧，未通过）

代码 2664608c。使用 scp -3 -P 10022 由 .175 的 /home/tang/Video_weapon_skin_shuishanhunyu.mp4 临时复制到 .174 内存。板端目录 /dev/shm/hdmi.0cn0tJ。命令如下。

```sh
cd /home/tang/MediaTranscode; source /opt/mt-tools/mtenv.sh; mtenv on; source /etc/profile.d/ffenv.sh; ffenv on; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/^rtspAddress: :8554$/rtspAddress: 127.0.0.1:8554/' "$m/hdmi.yml" >"$d/mtx.yml"; grep -qx 'rtspAddress: 127.0.0.1:8554' "$d/mtx.yml" || exit; "$m/mediamtx" "$d/mtx.yml" >"$d/mtx.log" 2>&1 & srv=$!; echo $srv; sleep 1; tail -3 "$d/mtx.log"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; date +%s; sleep 3; tail -2 "$d/cli.log" | cut -c1-160
ssh -T -o ExitOnForwardFailure=yes -L 127.0.0.1:45386:127.0.0.1:8554 root@192.168.130.229 'bash -s'
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-lan45- --snapshot-format=jpg --rtsp-tcp rtsp://127.0.0.1:45386/hdmi
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /dev/shm/hdmi.FKqBOJ.mp4 & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv
```

MediaMTX 2855346、CLI 2855532、SSH 11480、VLC 30716、runuser/mpv 2410909/2410913。mpv 14 s 正常结束后桌面继续。采集 63.10 s 共 3787 帧，序号无断点，峰值占 1/4。单核平均 54.90%，RSS 30796→32552→33340 KiB，队列 49→0 峰值 211，48 次内部相位与频偏均零。观测后 SIGINT 返回 0，设备释放。VLC 原生 1920×1080 快照为游戏人物与秋景，显示 849→1477→2074，音频缓冲 696→1173→1602，丢图 0、丢音频缓冲 1。MediaMTX 双轨发布与拉流，1472→1452 重封包，11:39:05 报 reader is too slow, discarding 159 frames。内部漂移不能证明听感同步，VLC 统计不能排除服务器丢帧。

### 46 · HDMI 1080p60 → H.264 CBR 8000 kb/s + AAC CBR 128 kb/s → RTSP/TCP 队列对照与运行断连

2026-12-16，2664608c。沿用第 45 轮源、SSH 命令及规格。仅在临时配置把 [MediaMTX 发送队列](https://mediamtx.org/docs/references/configuration-file) 从 512 增至 1024。目录 /dev/shm/hdmi.J0iPdu。

```sh
cd /home/tang/MediaTranscode; source /opt/mt-tools/mtenv.sh; mtenv on; source /etc/profile.d/ffenv.sh; ffenv on; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; m=/home/tang/mediamtx-hdmi-v1.22.1; sed -e '1iwriteQueueSize: 1024' -e 's/^rtspAddress: :8554$/rtspAddress: 127.0.0.1:8554/' "$m/hdmi.yml" >"$d/mtx.yml"; grep -qx 'rtspAddress: 127.0.0.1:8554' "$d/mtx.yml" || exit; "$m/mediamtx" "$d/mtx.yml" >"$d/mtx.log" 2>&1 & srv=$!; echo $srv; sleep 1; tail -3 "$d/mtx.log"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; date +%s; sleep 3; tail -2 "$d/cli.log" | cut -c1-160
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-lan46- --snapshot-format=jpg --rtsp-tcp rtsp://127.0.0.1:45386/hdmi
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /dev/shm/hdmi.f6TZkf.mp4 & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv
kill -INT 2868338
```

SSH 9208，VLC 4428，runuser/mpv 2432135/2432139 播放 14 s 返回 0。MediaMTX 2868338 双轨 TCP，RSS 42432→46248→44508 KiB，仍重封包 1472→1452，本轮无慢读告警。VLC 快照 1920×1080，显示 699→1291→1966→2747，音频缓冲 589→1049→1534→2095，丢图/丢音频缓冲维持 2/1。单次对照不足以确立容量要求或证明声画同步。

CLI 2868354 采集 60.884 s 共 3654 帧，序号连续，占用峰值 1/4，平均单核 56.67%，RSS 30140→32864→32864 KiB，队列 48→49→0 峰值 212，46 条相位及频偏均零。停止服务器返回 0，CLI 自动返回 1，保留 Failed reading RTSP data: End of file 和 av_interleaved_write_frame (rtsp, media delivery) failed: Broken pipe (native=-32)，stage=3 failed→retired。11:43:10.531 写失败，10.761 记录采集关闭，video11 无占用，ALSA closed。

### 47 · HDMI 1080p60 → H.264 CBR 8000 kb/s + AAC CBR 128 kb/s → RTSP 拒绝发布

2026-12-16，2664608c，.229 读到 1920×1080p60、audio_present=1、audio_rate=44100。目录 /dev/shm/hdmi.UrWgcm。

```sh
cd /home/tang/MediaTranscode; source /opt/mt-tools/mtenv.sh; mtenv on; source /etc/profile.d/ffenv.sh; ffenv on; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; m=/home/tang/mediamtx-hdmi-v1.22.1; printf 'rtspAddress: 127.0.0.1:8554\nrtspTransports: [tcp]\nrtmp: false\nhls: false\nwebrtc: false\nsrt: false\npaths:\n  hdmi:\n    source: publisher\n' >"$d/mtx.yml"; grep -qx 'rtspAddress: 127.0.0.1:8554' "$d/mtx.yml" || exit; "$m/mediamtx" "$d/mtx.yml" >"$d/mtx.log" 2>&1 & srv=$!; echo $srv; sleep 1; tail -3 "$d/mtx.log"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/denied --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; date +%s; sleep 3; tail -2 "$d/cli.log" | cut -c1-160
kill -INT 2881257
```

MediaMTX 2881257 报 path 'denied' is not configured。CLI 2881429 约 1 秒内自动返回 1，avformat_write_header (rtsp, session setup) failed: Server returned 400 Bad Request (native=-808465656)。队列峰值 12，结束 0，工作集 28336128 B，CPU 无采样，无可用漂移或 VLC 播放阶段。video11 无占用，ALSA closed。临时配置漏写 moq: false，除回环 RTSP 外短暂监听 :8892 和 :8893，连接日志仅见回环 RTSP，未发布成功，已停止并确认无监听。后续复用禁用 MoQ 的 hdmi.yml。

### 48 · HDMI 1080p60 → H.264 CBR 8000 kb/s + AAC CBR 128 kb/s → MPEG-TS/RTP 回环，音频独占与恢复

2026-12-16，2664608c，.229 的 audio_present=1、audio_rate=44100，/dev/shm/hdmi.m8VHaM。命令如下。

```sh
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; arecord -D hw:CARD=rockchiphdmiin,DEV=0 -t raw -f S16_LE -r 44100 -c 2 -d 10 >/dev/null & a=$!; echo $a; sleep 1; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status | head -2; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/busy.log" 2>&1 & b=$!; echo $b; wait "$b"; echo busy_rc=$?; tail -4 "$d/busy.log" | cut -c1-230; wait "$a"; echo arecord_rc=$?
./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; for i in 1 2 3; do sleep 4; ps -p $p -o pid,pcpu,rss || break; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-65; grep -oE "filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+" "$d/cli.log" | tail -1; done; cat "$d/output.sdp"
kill -INT 2888088
```

arecord 2887059 实际为 PCM owner，运行 10 s 返回 0。CLI 2887073 在预检返回 1，IoFailure: open HDMI capture PCM hw:3,0: Device or resource busy (native=16)，未降级。重开 2888088，SDP PT 33 MP2T/90000，RTCP 45387。采集时戳跨度 19.084 s，1146 帧无序号断点，峰值占用 1/4。单核平均 67.12%，RSS 四次均 31352 KiB，队列 49→49→50→0，峰值 239，18 条相位及频偏均零。提交 2894 个数据报，would_block=0、deadline_misses=0。观测后 SIGINT 返回 0，video11 无占用，PCM closed。未接 VLC，仅证明故障处理及板端重开。

### 49 · Windows MPEG-TS/UDP → H.264 1080p60 CBR 8000 kb/s + AAC CBR 128 kb/s → MPEG-TS/RTP

2026-12-16，2664608c，回环。按 VLC、CLI、FFmpeg 启动，首次 CLI 在源就绪前 failed to probe MPEG-TS input (native=-5)，未取到该短进程 PID。源运行中以相同命令重启 CLI。

```powershell
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win49- --snapshot-format=jpg rtp://@127.0.0.1:45386
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win-hdmi-reg --input-type mpegts-udp --input udp://127.0.0.1:45384 --open-timeout-ms 30000 --read-timeout-ms 3000 --analyze-duration-us 5000000 --probe-size 5000000 --mpegts-max-pcr-gap-ms 100 --egress-capacity-bps 1000000000 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 45386 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win49.sdp --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -vf scale=1920:1080,fps=60 -c:v libx264 -preset ultrafast -b:v 8M -maxrate 8M -bufsize 8M -g 60 -bf 0 -c:a aac -ar 44100 -ac 2 -b:a 128k -pcr_period 20 -f mpegts udp://127.0.0.1:45384?pkt_size=1316
```

FFmpeg 21308 播完指定源返回 0，CLI 9532 源时钟末次 98.874 s，源结束后自行报 MPEG-TS av_read_frame lost its input source: I/O error (native=-5) 返回 1。平均整机 CPU 0.854%，峰值 2.957%，工作集 228413440→228843520→229732352 B，峰值 230531072 B，队列峰值 252 末值 0，载荷申请归还各 80767。96 条相位 20409 ns、频偏 0 ppm。发送 68046 数据报，would_block、deadline_misses、droppedBuffers 均为 0。SDP MP2T/90000 PT 33，RTCP 45387。VLC 36544 的 HTTP 播放计数全零，原生快照 11:50:25.947 和 11:50:57.556 均为 1920×1080，可见不同游戏动作。未证实音频播放与完整时长，不作通过结论。

### 50 · Windows MPEG-TS/UDP → H.264 1080p60 CBR 8000 kb/s + AAC CBR 128 kb/s → MPEG-TS/RTP 双轨复查

2026-12-16，2664608c。CLI 与 FFmpeg 并发启动，生成 SDP 后启动 VLC。

```powershell
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win-hdmi-reg --input-type mpegts-udp --input udp://127.0.0.1:45384 --open-timeout-ms 30000 --read-timeout-ms 3000 --analyze-duration-us 5000000 --probe-size 5000000 --mpegts-max-pcr-gap-ms 100 --egress-capacity-bps 1000000000 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 45386 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win50.sdp --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -vf scale=1920:1080,fps=60 -c:v libx264 -preset ultrafast -b:v 8M -maxrate 8M -bufsize 8M -g 60 -bf 0 -c:a aac -ar 44100 -ac 2 -b:a 128k -pcr_period 20 -f mpegts udp://127.0.0.1:45384?pkt_size=1316
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win50- --snapshot-format=jpg --stats D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win50.sdp
```

CLI 35844 首次预检成功，FFmpeg 35292 播完指定源返回 0。VLC 18008 读取 PT 33 的 SDP 后未见端口绑定，经本机 HTTP /requests/status.json?command=in_play&input=rtp%3A%2F%2F%40127.0.0.1%3A45386 打开 RTP。VLC 返回 PID 257 H264 1920×1080 60 fps DX11、PID 258 ADTS 解码 f32le 44100 Hz 双声道。11:53:45.690 和 11:54:05.132 原生快照可见不同动作。HTTP 计数仍为零，未证实全程播放和声画同步。

CLI 113 条内部相位均 20408 ns，频偏 0 ppm，末次源时钟 116.545 s。整机 CPU 平均 0.783%、峰值 3.039%，工作集 228044800→230162432→230678528→231784448 B，队列峰值 248、末值 0，载荷申请归还各 95590。发送 80547 数据报，would_block、deadline_misses、droppedBuffers 均为零。源结束后 CLI 自行返回 1，MPEG-TS av_read_frame lost its input source: I/O error (native=-5)。

### 51 · Windows MPEG-TS/UDP → 1080p60 H.264 CBR 8000 kb/s + AAC CBR 128 kb/s → 裸 RTP/RTCP

2026-12-16，2664608c，FFmpeg 与 CLI 并发启动，生成 SDP 后启动 VLC 3.0.24。

```powershell
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win-hdmi-reg --input-type mpegts-udp --input udp://127.0.0.1:45384 --open-timeout-ms 30000 --read-timeout-ms 3000 --analyze-duration-us 5000000 --probe-size 5000000 --mpegts-max-pcr-gap-ms 100 --egress-capacity-bps 1000000000 --output-layout separate --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 45386 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win51.sdp --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -vf scale=1920:1080,fps=60 -c:v libx264 -preset ultrafast -b:v 8M -maxrate 8M -bufsize 8M -g 60 -bf 0 -c:a aac -ar 44100 -ac 2 -b:a 128k -pcr_period 20 -f mpegts udp://127.0.0.1:45384?pkt_size=1316
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win51- --snapshot-format=jpg --stats --verbose=2 --log-verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win51.log D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win51.sdp
```

最初 VLC 30828 未见接收端口绑定，日志 0 B。用本机 VLC HTTP /requests/status.json?command=in_play&input=file%3A%2F%2F%2FD%3A%2FCode%2FMyCode%2FMediaTranscode%2Fout%2Facceptance%2Fhdmi-win51.sdp 重开同一文件后绑定 UDP 45386–45389。Live555 读取 578 B，PT 96 H264/90000 和 PT 97 MP4A-LATM/44100/2，两次 hasBeenSynchronizedUsingRTCP()。VLC 识别 1920×1080 60 fps 和 44100 Hz 立体声，11:57:09.900、11:57:23.502 原生快照动作不同。显示帧 649→1466→2298→3329→4405，播放音频缓冲 555→1141→1739→2479→3251，对应丢失计数均 0。接收端中途加入，未验证首次打开或全长播放。

FFmpeg 34672 完整播放指定源退出 0。CLI 12012 末次源时钟 118.481 s，115 条相位 20408 ns、频偏 0 ppm。整机 CPU 均值 0.994%、峰值 3.743%，工作集 230211584→231796736→232308736→232779776 B，队列峰值 245，末值 0，载荷申请归还各 98295。77022 个数据报，would_block、deadline_misses、droppedBuffers 均零，未复现 RTCP 超期。源结束后 CLI 自行报 MPEG-TS av_read_frame lost its input source: I/O error (native=-5) 返回 1。

### 52 · Windows MPEG-TS/UDP → H.264 1080p60 CBR 8000 kb/s + AAC CBR 128 kb/s → RTSP/TCP

2026-12-16，2664608c。官方 MediaMTX v1.22.1 windows_amd64.zip 在内存校验 SHA-256 6e089bab90e6bc95ac1493665935c27c6f0c317df085785f14ed704c366b80a2。临时配置仅启用回环 RTSP/TCP，路径 hdmi，writeQueueSize 1024，关闭 RTMP、HLS、WebRTC、SRT、MoQ、API、metrics、playback、pprof。

```powershell
D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win52.exe D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win52.yml
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win-hdmi-reg --input-type mpegts-udp --input udp://127.0.0.1:45384 --open-timeout-ms 30000 --read-timeout-ms 3000 --analyze-duration-us 5000000 --probe-size 5000000 --mpegts-max-pcr-gap-ms 100 --egress-capacity-bps 1000000000 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -vf scale=1920:1080,fps=60 -c:v libx264 -preset ultrafast -b:v 8M -maxrate 8M -bufsize 8M -g 60 -bf 0 -c:a aac -ar 44100 -ac 2 -b:a 128k -pcr_period 20 -f mpegts udp://127.0.0.1:45384?pkt_size=1316
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win52- --snapshot-format=jpg --rtsp-tcp rtsp://127.0.0.1:8554/hdmi
```

MediaMTX 35680 在 127.0.0.1:8554 监听。并发启动 CLI 35380 和 FFmpeg 18064。12:04:23 双轨发布，服务将 1472 字节 RTP 包重新分包至 1452 上限。VLC 32384 于 12:04:37 加入，识别 H264 1080p60 DX11 与 AAC 44100 Hz 立体声。12:04:51.162、12:04:59.962 两张原生快照动作不同，显示 717→1239→2312→3523→4718→5990，音频缓冲 595→969→1739→2608→3466→4379，丢图 4 未增长，丢音频缓冲 0，未见服务慢读告警。未覆盖拉流前 14 秒。

CLI 平均整机 CPU 0.664%、峰值 3.779%，工作集 227860480→227643392→228339712→228814848→229588992 B，队列峰值 259 末值 0，申请归还各 137365，droppedBuffers=0。43 条相位 20410 ns、频偏 0 ppm，末次源时钟 117.625 s。FFmpeg 完整播放 120 秒返回 0，CLI 随后自行报 MPEG-TS av_read_frame lost its input source: I/O error (native=-5) 返回 1。12:06:25 服务记录发布端连接被重置及读端关闭。

### 53 · 2026-12-16 CLI 帮助复核

旧版实际执行 --help 漏列 rtsp。源码来自 D:/Code/MyCode/MediaTranscode 的 59b688b1，仅修改 tools/realtime_video_cli/main.cpp。Windows VS2026 使用项目 3rds/ffmpeg，在 out/build/x64-release 全量重建完成，D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --help 返回 0。板端 /home/tang/MediaTranscode 同步该提交差异，mtenv on、ffenv on，基础库 /home/tang/ffmpeg-rkmpp-bfe755c0，复用 out/build/rk-release 八核重编。两端源文件 Git 哈希 eac2ed25a2fe92f97d31d4cf228dd7a65980b3f4。板端 ./out/build/rk-release/media_transcode_realtime_video_cli --help 首次接 head -3 时返回 141，改用 sed -n '1,3p' 消费完整输出后返回 0。两端均列出 HDMI 设备标识及 RTSP 发布 URL。此项仅核对帮助。

### 54 · HDMI PCM 未指定 AAC 目标码率的预检失败

2026-12-16，59b688b1，板端回环，PID 2987997，/dev/shm/hdmi.wVM0fE。

```sh
cd /home/tang/MediaTranscode; source /opt/mt-tools/mtenv.sh; mtenv on; source /etc/profile.d/ffenv.sh; ffenv on; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://127.0.0.1:45386 --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac >"$d/cli.log" 2>&1 & p=$!; echo $p; date +%s; sleep 3; tail -2 "$d/cli.log" | cut -c1-160
```

h264_rkmpp 读回 1080p60 CBR 8000000 bps、GOP 60、DRM PRIME/NV12。CLI 预检返回 1，NotInitialized: audio encoder requires authoritative target bitrate。video11 无占用，PCM closed。未进入运行阶段，无 CPU、队列、漂移或 VLC 数据。单路 Beta C API 在 commonRequest 中继承 VideoOnly，未提供音频输出码率。此项为 CLI 双轨缺少码率的复现，不能作为 C API 实测。

### 55 · HDMI 1080p60 → H.264 CBR 8000 kb/s + AAC 自动码率 → MPEG-TS/UDP 回环

2026-12-16，依据 [FFmpeg 原生 AAC 初始化](https://github.com/FFmpeg/FFmpeg/blob/master/libavcodec/aacenc.c) 的声道布局码率选择，在原有编码器预检读取有效码率。板端 `ffmpeg -hide_banner -f lavfi -i anullsrc=r=44100:cl=stereo -frames:a 2 -c:a aac -f null -` PID 2992914 返回 0，AAC LC 128 kb/s，仅作能力探测。自动模式只适用于未指定速率等控制的原始帧 AAC 目标，拒绝无效或无法无损转换为整数 kbps 的读回。无新公开字段、工作线程或额外队列。

源码 D:/Code/MyCode/MediaTranscode c6b5095f，因第 54 轮预检失败重编。Windows VS2026 使用项目 3rds/ffmpeg，out/build/x64-release 全量构建成功。板端同步差异首次审批超时，核对未应用后重试，在 /home/tang/MediaTranscode 使用 mtenv on、ffenv on 和 /home/tang/ffmpeg-rkmpp-bfe755c0，八核重编 out/build/rk-release 成功，产物 media_transcode_realtime_video_cli、libmedia_transcode_beta.a。

```sh
cd /home/tang/MediaTranscode; source /opt/mt-tools/mtenv.sh; mtenv on; source /etc/profile.d/ffenv.sh; ffenv on; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://127.0.0.1:45386 --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac >"$d/cli.log" 2>&1 & p=$!; echo $p; date +%s; sleep 3; tail -2 "$d/cli.log" | cut -c1-160
```

/dev/shm/hdmi.hWZxwe，PID 3026206，CLI 报 audio_plan transcode_frame AAC 44100 Hz 双声道 1024 samples、bitrate_kbps=128。采集 16.800 s，1009 帧序号连续，槽位峰值 1/4。单核平均 59.23%，RSS 两次 29132 KiB，队列 49→50→0 峰值 231，16 条相位 22676 ns、频偏 0 ppm，发送 2538 数据报无超期。观测后 SIGINT 返回 0，视频和 PCM 已释放。仅复核缺少码率的预检及发送。

### 56 · Beta C API HDMI 1080p60 → H.264 CBR 8000 kb/s + AAC 自动码率 → RTSP/TCP

2026-12-16，c6b5095f。/dev/shm/hdmi.ynYAli 中用临时 C 调用程序链接原构建目录的 Beta 静态库。零初始化 mt_beta_realtime_config，media_id 为 hdmi-beta，input.kind 为 MT_BETA_INPUT_HDMI，device_id 为 /dev/video11，出口 1000000000 bps，MT_BETA_OUTPUT_RTSP_PUBLISH，rtsp://127.0.0.1:8554/hdmi，端口字段 0，H264 1920×1080 60/1 GOP 60 CBR 8000000 bps。注册事件回调，start 后每 4 秒 get_snapshot 共四次，再 request_stop 和 release。未传音频参数。

```sh
m=/home/tang/mediamtx-hdmi-v1.22.1; sed -e '1iwriteQueueSize: 1024' -e 's/^rtspAddress: :8554$/rtspAddress: 127.0.0.1:8554/' "$m/hdmi.yml" >"$d/mtx.yml"; grep -qx 'rtspAddress: 127.0.0.1:8554' "$d/mtx.yml" || exit; "$m/mediamtx" "$d/mtx.yml" >"$d/mtx.log" 2>&1 & srv=$!; echo $srv; sleep 1; tail -3 "$d/mtx.log"; "$d/hdmi-beta" >"$d/api.log" 2>&1 & p=$!; echo $p; sleep 5; tail -5 "$d/mtx.log"; grep -E '^start=|^state=' "$d/api.log" | tail -6; wait $p; echo rc=$?; tail -8 "$d/api.log" | cut -c1-210; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status
```

MediaMTX 3037202 仅监听回环，12:29:13 确认双轨 MPEG-4 Audio、H264，报告 1472→1452 重封包。调用程序 3037420，start=0，随后 state=2、output_state=3。四次单核 CPU 50.64/53.29/52.55/53.66%，工作集 27217920→27488256 B 后持平，队列 49/49/50/49 峰值 208，编码包推送计数 1205→2627→4043→5464。13 条相位和频偏均 0，采集 951 帧序号连续，槽位峰值 1/4。stop=0，state=4，程序返回 0，video11 无占用、PCM closed。停止服务器返回 0。本轮只验证 C API 与服务端双轨发布，未接 VLC。

### 57 · Beta C API HDMI 1080p60 → H.264 CBR 8000 kb/s + AAC 自动码率 → MPEG-TS/UDP → Windows VLC

2026-12-16，c6b5095f，板端 /dev/shm/hdmi.xbWTWA。v4l2-ctl -d /dev/video11 --query-dv-timings 读回 1920×1080 逐行 148500000 Hz、60 fps，audio_present=1、audio_rate=44100。沿用第 56 轮临时 C 调用程序，改用 MT_BETA_OUTPUT_MPEGTS_UDP、destination_address 为 192.168.96.122、destination_port 为 45386，每 4 秒采样一次共 16 次，再请求停止并释放。指定视频从 .175 临时传到 .174 内存，由桌面播放器打开。

```sh
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-lan57- --snapshot-format=jpg udp://@:45386
"$d/hdmi-beta" >"$d/api.log" 2>&1 & p=$!; echo $p; sleep 5; grep -E "^start=|^state=" "$d/api.log" | tail -8
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /dev/shm/hdmi.vGSvYC.mp4 & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv
```

VLC 18476 先绑定，C 调用程序 3048292，start=0，随后 state=2、output_state=3。runuser/mpv 2719945/2719949，播放 14 s 返回 0，桌面继续。VLC 识别 PID 257 H264 1080p60 DX11 和 258 ADTS 双声道 44100 Hz。12:33:00.017、12:33:06.678 原生快照分别为游戏人物站立和挥动动作。显示帧 699→1658→2053→3259，音频缓冲 538→1247→1533→2399，丢图维持 5、丢音频缓冲 0。实际声音与动作偏差未测。

采集时间戳跨度 63.834 s，3831 帧无序号断点，峰值 1/4。单核 CPU 58.23→68.83→67.97%，工作集 27508736→28790784 B 后持平，队列采样 43–45、峰值 201。65 条内部相位 22676 ns、频偏 0 ppm。发送 31828 数据报，would_block=0、deadline_misses=0。stop=0，程序返回 0，视频及 PCM 已释放。

### 58 · HDMI 1080p60 → H.264 CBR 8000 kb/s + AAC CBR 128 kb/s → MPEG-TS/UDP → VLC 内容同步诊断

2026-12-16，c6b5095f。板端 /dev/shm/hdmi.Dd1cfx，实测 1920×1080p60、148500000 Hz、audio_present=1、44100 Hz。桌面产生同起点的方块和短音。停止发送后通过 VLC HTTP pl_stop 关闭临时 TS，再离线分析。

```sh
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-lan58- --snapshot-format=jpg --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-lan58.ts}}" udp://@:45386
cd /home/tang/MediaTranscode; source /opt/mt-tools/mtenv.sh; mtenv on; source /etc/profile.d/ffenv.sh; ffenv on; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; date +%s; sleep 3; tail -2 "$d/cli.log" | cut -c1-160
runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 ffplay -hide_banner -loglevel warning -nostats -autoexit -fs -f lavfi "color=black:s=1920x1080:r=60:d=14,drawbox=x=640:y=220:w=640:h=640:color=white:t=fill:enable='lt(mod(t+1,2),0.15)'[out0];aevalsrc='0.08*sin(2*PI*880*t)*lt(mod(t+1,2),0.15)':s=44100:d=14[out1]" & p=$!; echo $p; sleep 1; pgrep -P $p; wait $p; echo rc=$?
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -i D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-lan58.ts -vf "crop=320:320,blackdetect=d=0.3:pix_th=0.1" -af "silencedetect=n=-42dB:d=0.3" -f null -
```

VLC 18084，CLI 3062346，.174 runuser/ffplay 2743132/2743136。FFplay 报 libGL failed to create dri screen、failed to load driver: rockchip 和 EOF timestamp not reliable，返回 0。CLI 采集 25.067 s，1505 帧序号连续，峰值 1/4，单核均值 68.13%，RSS 两次 28824 KiB，队列 44→0 峰值 198，26 条相位和频偏均零。6810 数据报无阻塞或超期。观测后 SIGINT 返回 0，视频及 PCM 释放。

VLC duplicate 模式播放计数为零，未生成快照。临时 TS 5231100 B，离线 FFmpeg 返回 0，读到 24.41 s、H264 1080p60 与 AAC LC 44100 Hz 双声道。配对前七组 black_end − silence_end 得 65.64、65.67、48.98、65.66、98.98、65.65、65.67 ms，中位 65.66 ms，音频先到。末次黑场结束是桌面恢复，未计入。首尾差约 0.03 ms 小于帧间隔，不能据此推断亚毫秒精度或长期漂移。包含桌面播放、物理采集、转码和 VLC 重封装，尚未定位偏差来源，不作为同步通过证据。

### 59 · HDMI 1080p60 → H.264 CBR 8000 kb/s + AAC CBR 128 kb/s → MPEG-TS/UDP 桌面 mpv 直接读取 lavfi 失败

2026-12-16，c6b5095f，板端 /dev/shm/hdmi.5tzuvF，输入同第 58 轮。实际命令如下。

```sh
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-lan59- --snapshot-format=jpg --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-lan59.ts}}" udp://@:45386
cd /home/tang/MediaTranscode; source /opt/mt-tools/mtenv.sh; mtenv on; source /etc/profile.d/ffenv.sh; ffenv on; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; date +%s; sleep 3; tail -2 "$d/cli.log" | cut -c1-160
runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --no-input-terminal --fullscreen --vo=x11 --no-osc --no-osd-bar --msg-level=all=warn "av://lavfi:color=black:s=1920x1080:r=60:d=14,drawbox=x=640:y=220:w=640:h=640:color=white:t=fill:enable='lt(mod(t+1,2),0.15)'[out0];aevalsrc='0.08*sin(2*PI*880*t)*lt(mod(t+1,2),0.15)':s=44100:d=14[out1]" & p=$!; echo $p; sleep 1; pgrep -P $p; wait $p; echo rc=$?
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -i D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-lan59.ts -vf "crop=320:320,blackdetect=d=0.3:pix_th=0.1" -af "silencedetect=n=-42dB:d=0.3" -f null -
```

VLC 24712，CLI 3071449，runuser/mpv 2758358/2758367。mpv 报 legacy VO 和 Too many packets in the demuxer packet queues，视频 51 包 158656512 B，音频 0。14 s 标记源未按时结束，观测中止后核对命令行与 PID，TERM 清理返回 143。VLC duplicate 模式播放统计 0，pl_stop 后离线读取 28.36 s，仅两个完整黑场结束事件，不能配对七组标记。CLI 采集 29.067 s 共 1745 帧无序号断点，槽位峰值 1/4，单核均值 64.74%，RSS 两次 29216 KiB，队列 44→0 峰值 203，30 条相位 22676 ns、频偏 0 ppm。发送 6504 数据报无超期，观测中止后 SIGINT 返回 0，视频与 PCM 已释放。

### 60 · HDMI 1080p60 → H.264 CBR 8000 kb/s + AAC CBR 128 kb/s → MPEG-TS/UDP 预编码同步标记对照

2026-12-16，c6b5095f，板端 /dev/shm/hdmi.cCam8o。输入同第 58 轮，.174 内存中先生成 1355876 B 的 MKV，再用 mpv X11 播放。

```sh
runuser -u firefly -- ffmpeg -nostdin -y -loglevel error -f lavfi -i "color=black:s=1920x1080:r=60:d=14,drawbox=x=640:y=220:w=640:h=640:color=white:t=fill:enable='lt(mod(t+1,2),0.15)'[out0];aevalsrc='0.08*sin(2*PI*880*t)*lt(mod(t+1,2),0.15)':s=44100:d=14[out1]" -c:v libx264 -preset ultrafast -g 60 -c:a pcm_s16le /dev/shm/hdmi.KP7oAv.mkv & g=$!; echo $g; sleep 1; pgrep -P $g; wait $g; echo gen=$?; ls -l /dev/shm/hdmi.KP7oAv.mkv
ffmpeg -nostdin -hide_banner -i /dev/shm/hdmi.KP7oAv.mkv -vf "crop=320:320,blackdetect=d=0.3:pix_th=0.1" -af "silencedetect=n=-42dB:d=0.3" -f null - 2>&1 | grep -oE 'black_end:[0-9.]+|silence_end: [0-9.]+'; echo rc=${PIPESTATUS[0]}
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-lan60- --snapshot-format=jpg --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-lan60.ts}}" udp://@:45386
cd /home/tang/MediaTranscode; source /opt/mt-tools/mtenv.sh; mtenv on; source /etc/profile.d/ffenv.sh; ffenv on; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; date +%s; sleep 3; tail -2 "$d/cli.log" | cut -c1-160
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /dev/shm/hdmi.KP7oAv.mkv & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -i D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-lan60.ts -vf "crop=320:320,blackdetect=d=0.3:pix_th=0.1" -af "silencedetect=n=-42dB:d=0.3" -f null -
```

生成 runuser/FFmpeg 2772601/2772606 返回 0。源文件七组视频标记起点 1、3、5、7、9、11、13 s，与音频差不超过 0.02 ms。播放 runuser/mpv 2777352/2777356 返回 0，但从 1797396145 至 1797396167 用时 22 s。VLC 5176 duplicate 统计 0，pl_stop 后离线 FFmpeg 返回 0，TS 时长 26.78 s，音频七次起点 9.813 至 21.811 s，中心视频黑场结束仅 21.072、23.189、25.205 s，不能配对。未取得可靠的 mpv 同步对照。

CLI 3081568 采集 27.584 s 共 1656 帧无序号断点，占用峰值 1/4，单核均值 66.94%，RSS 两次 29172 KiB，队列 45→0 峰值 201，29 条相位 1 ns、频偏 0 ppm。发送 6310 数据报无阻塞或超期。观测后 SIGINT 返回 0，视频和 PCM 已释放。

### 61 · HDMI 1080p60 BGR24 + 44100 Hz 双声道 PCM 采集层内容偏差

2026-12-16，c6b5095f。在 .229 的 /dev/shm/hdmi.a0OFvS 临时链接 out/build/rk-release/libmedia_transcode_core.a，直接调用 MediaCaptureInput::open("/dev/video11")，startVideo(4)，首个有效视频帧时 startAudio，按设备 periodSamples 读 S16。以帧中心 BGR 三通道均大于 220 的上升沿为视频标记，以首声道绝对值超过 260、与上次越阈间隔超过 300 ms 的首个样本为音频标记。各自从帧 PTS 和样本偏移转换至单调微秒。仅记录时间戳，未进入 RGA、编码、网络或播放器接收端。

```sh
"$d/marks" >"$d/marks.log" 2>&1 & p=$!; echo $p; sleep 1; ps -p $p -o pid,pcpu,rss
runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 ffplay -hide_banner -loglevel warning -nostats -autoexit -fs -f lavfi "color=black:s=1920x1080:r=60:d=14,drawbox=x=640:y=220:w=640:h=640:color=white:t=fill:enable='lt(mod(t+1,2),0.15)'[out0];aevalsrc='0.08*sin(2*PI*880*t)*lt(mod(t+1,2),0.15)':s=44100:d=14[out1]" & p=$!; echo $p; sleep 1; pgrep -P $p; wait $p; echo rc=$?
```

采集程序 3091692，runuser/FFplay 2794281/2794285。两者返回 0，FFplay 仍报 libGL failed to load driver: rockchip、EOF timestamp not reliable。采集 2093 帧无序号断点，槽位峰值 1/4，CPU 9.0→5.2→5.0%，RSS 均 13732 KiB，停止后 video11 空闲且 ALSA closed。七个音频起点从 584825433946 µs 起每隔 2000000 µs，视频减音频依次为 33.266、49.943、33.293、33.311、49.993、83.345、50.028 ms，中位数 49.943 ms。排除开始及恢复桌面两次亮度变化。偏差已存在于采集层输出，仍包含源端播放及采集时钟误差。与第 58 轮非同场，不能相减推断编码增量。

### 62 · HDMI 1080p60 → H.264 CBR 8000 kb/s + AAC CBR 128 kb/s → MPEG-TS/UDP → VLC 同场内容偏差

2026-12-16，c6b5095f，.229 在 /dev/shm/hdmi.w5Dmvf 临时链接 out/build/rk-release 的原 CLI 对象及静态库，FFmpeg /home/tang/ffmpeg-rkmpp-bfe755c0。用链接器 --wrap 在 wrapV4l2PackedVideoFrame 返回后只读中心像素，在 FFmpegFrameBuffer::bindCaptureClock 成功后取该帧实际 PTS 与 PCM 样本时间，阈值同第 61 轮。不改正式库和 CLI。输入及声画标记同第 58 轮。

```sh
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-lan62- --snapshot-format=jpg --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-lan62.ts}}" udp://@:45386
"$d/observe" --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; date +%s; sleep 3; tail -2 "$d/cli.log" | cut -c1-160
runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 ffplay -hide_banner -loglevel warning -nostats -autoexit -fs -f lavfi "color=black:s=1920x1080:r=60:d=14,drawbox=x=640:y=220:w=640:h=640:color=white:t=fill:enable='lt(mod(t+1,2),0.15)'[out0];aevalsrc='0.08*sin(2*PI*880*t)*lt(mod(t+1,2),0.15)':s=44100:d=14[out1]" & p=$!; echo $p; sleep 1; pgrep -P $p; wait $p; echo rc=$?
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -i D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-lan62.ts -vf "crop=320:320,blackdetect=d=0.3:pix_th=0.1" -af "silencedetect=n=-42dB:d=0.3" -f null -
```

VLC 18048，诊断 CLI 3102613，runuser/FFplay 2812922/2812933。FFplay 仍报 libGL failed to load driver: rockchip、EOF timestamp not reliable，返回 0。采集 27.584 s 共 1656 帧无序号断点，占用峰值 1/4，单核平均 65.47%，RSS 两次 29072 KiB，队列 44→0 峰值 195，29 条相位和频偏均零。发送 7982 数据报无阻塞或超期。观测后 SIGINT 返回 0，video11 空闲，PCM closed。VLC duplicate 播放计数为零，pl_stop 后离线 FFmpeg 返回 0。

七组同步标记按时间顺序配对，正值表示音频先到，单位 ms。采集点首个短音 PTS 585023772608 µs，间隔 2000000 µs。剔除进入和退出桌面标记画面的边界。

| 测量位置 | 1 | 2 | 3 | 4 | 5 | 6 | 7 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 采集视频减 PCM | 62.884 | 29.566 | 62.913 | 79.596 | 79.617 | 29.629 | 29.644 |
| VLC 临时 TS 视频减音频 | 62.8 | 29.474 | 62.809 | 79.468 | 79.466 | 29.473 | 29.478 |
| 输出与采集的差 | -0.084 | -0.092 | -0.104 | -0.128 | -0.151 | -0.156 | -0.166 |

同场观测差绝对值最大 0.166 ms。阈值、AAC 编码及时间戳量化均会影响读数。此次未见采集之后新增整帧偏差。不能证明显示器与扬声器的物理同步，亦不能区分桌面源与接收器时间戳误差。临时诊断版仅用于定位，不代替正式 CLI 验收。

### 63　RK3588 静态 SDK 链接对照（非播放验收）

.229 在 /home/tang/MediaTranscode 使用 c6b5095f 的 Release 库，mtenv on、ffenv on。打包脚本要求的 CMAKE_C_COMPILER 在现有缓存中缺失。独立复现示例链接如下。

```bash
b=out/build/rk-release; grep -E '^CMAKE_C_COMPILER:|^CMAKE_AR:|^CMAKE_RANLIB:' "$b/CMakeCache.txt"; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo $d; cc -std=c11 -Wall -Wextra -Werror -Iinclude -c examples/realtime_beta_c.c -o "$d/sdk.o" && g++ "$d/sdk.o" -L"$b" -lmedia_transcode_beta -lmedia_transcode_realtime_application -lmedia_transcode_core $(pkg-config --libs libavfilter libavcodec libavformat libavutil libswscale libswresample) /usr/local/lib/aarch64-linux-gnu/librga.so -pthread -ldl -o "$d/sdk" 2>"$d/link.log"; echo rc=$?; head -5 "$d/link.log"
g++ "$d/sdk.o" -L"$b" -lmedia_transcode_beta -lmedia_transcode_realtime_application -lmedia_transcode_core $(pkg-config --libs libavfilter libavcodec libavformat libavutil libswscale libswresample) /usr/local/lib/aarch64-linux-gnu/librga.so /usr/lib/aarch64-linux-gnu/libasound.so.2 -pthread -ldl -o "$d/sdk" && ldd -r "$d/sdk" | grep -E "asound|undefined|not found"
```

首次返回 1，AlsaCapturePcm.cpp 引用的 snd_pcm_start、snd_strerror 未解析。仅增加缓存 ALSA_LIBRARY 后链接成功，ldd -r 解析到 libasound.so.2，未见缺库或未解析符号。未生成发布包。

### 64　4bf7adec 三个 C 示例链接复核

.229 在 /home/tang/MediaTranscode 使用 mtenv on、ffenv on，复用 c6b5095f 的静态库。执行如下。

```bash
b=out/build/rk-release; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; python3 -B tools/packaging/package_release.py --help | head -2; alsa=$(sed -n 's/^ALSA_LIBRARY:FILEPATH=//p' "$b/CMakeCache.txt"); for n in realtime_beta_c rkmpp_beta_minimal rkmpp_composition; do echo "$n"; gcc -std=c11 -Wall -Wextra -Werror -Iinclude -c "examples/$n.c" -o "$d/sdk.o" && g++ "$d/sdk.o" -L"$b" -lmedia_transcode_beta -lmedia_transcode_realtime_application -lmedia_transcode_core $(pkg-config --libs libavfilter libavcodec libavformat libavutil libswscale libswresample) /usr/local/lib/aarch64-linux-gnu/librga.so "$alsa" -pthread -ldl -o "$d/sdk" && ldd -r "$d/sdk" | grep -E "asound|undefined|not found" || break; done; ls "$d"
```

三个示例均成功链接，ldd -r 均解析 libasound.so.2，未见缺库或未解析符号。脚本帮助正常。此轮使用三份独立静态库，未验证合档发布流程，正式打包配置需显式记录 CMAKE_C_COMPILER。

### 65　Windows MPEG-TS/UDP 回归

```powershell
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win-hdmi-reg --input-type mpegts-udp --input udp://127.0.0.1:45384 --open-timeout-ms 30000 --read-timeout-ms 3000 --analyze-duration-us 5000000 --probe-size 5000000 --mpegts-max-pcr-gap-ms 100 --egress-capacity-bps 1000000000 --output-layout mpegts --output-transport udp --output udp://127.0.0.1:45386 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -vf scale=1920:1080,fps=60 -c:v libx264 -preset ultrafast -b:v 8M -maxrate 8M -bufsize 8M -g 60 -bf 0 -c:a aac -ar 44100 -ac 2 -b:a 128k -pcr_period 20 -f mpegts udp://127.0.0.1:45384?pkt_size=1316
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win65- --snapshot-format=jpg udp://@127.0.0.1:45386
```

FFmpeg PID 35004，VLC PID 36364。未指定音频 RC 和码率，CLI 在 CUDA 解码预检后退出，NotInitialized: wire planning requires authoritative opened audio emission readback。未取得 CLI PID 和稳定运行指标，VLC 视频和音频计数均为 0。网络解码输入不满足采集 PCM 的 suppliedFrames 条件，不能以本轮证明自动规划通过。

### 66　Windows MPEG-TS/UDP 回归

```powershell
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win-hdmi-reg --input-type mpegts-udp --input udp://127.0.0.1:45384 --open-timeout-ms 30000 --read-timeout-ms 3000 --analyze-duration-us 5000000 --probe-size 5000000 --mpegts-max-pcr-gap-ms 100 --egress-capacity-bps 1000000000 --output-layout mpegts --output-transport udp --output udp://127.0.0.1:45386 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -vf scale=1920:1080,fps=60 -c:v libx264 -preset ultrafast -b:v 8M -maxrate 8M -bufsize 8M -g 60 -bf 0 -c:a aac -ar 44100 -ac 2 -b:a 128k -pcr_period 20 -f mpegts udp://127.0.0.1:45384?pkt_size=1316
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win66- --snapshot-format=jpg udp://@127.0.0.1:45386
```

Windows H.264 1080p60 8 Mbps CBR + AAC 44.1 kHz 双声道 128 kbps 经 MPEG-TS/UDP 转同规格 H.264 CBR + AAC CBR。120 秒源 FFmpeg PID 35804 自然返回 0，CLI PID 17728 在断源后报告 IoFailure: MPEG-TS av_read_frame lost its input source: I/O error (native=-5)，退出 1。VLC PID 36736 两张原生快照间隔约 21 秒，画面不同，最终显示 7052 帧、播放 5073 音频缓冲、丢 7 帧。CLI 全机平均 CPU 1.296%，峰值 3.979%，工作集采样 226861056→227950592→229564416→230285312→230465536 字节，队列 51→49→0，峰值 254，背压 54，droppedBuffers=0，载荷申请和归还各 98598。116 个 filtered_phase_ns 均为 20410。显式 AAC 可播放，未证明自动码率或零丢帧。

### 67　Windows MPEG-TS/UDP 回归

```powershell
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win-hdmi-reg --input-type mpegts-udp --input udp://127.0.0.1:45384 --open-timeout-ms 30000 --read-timeout-ms 3000 --analyze-duration-us 5000000 --probe-size 5000000 --mpegts-max-pcr-gap-ms 100 --egress-capacity-bps 1000000000 --output-layout mpegts --output-transport udp --output udp://127.0.0.1:45386 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -vf scale=1920:1080,fps=60 -c:v libx264 -preset ultrafast -b:v 8M -maxrate 8M -bufsize 8M -g 60 -bf 0 -c:a aac -ar 44100 -ac 2 -b:a 128k -pcr_period 20 -f mpegts udp://127.0.0.1:45384?pkt_size=1316
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win67- --snapshot-format=jpg udp://@127.0.0.1:45386
```

2026-12-16，daabd0a4 修复第 65 轮预检。Windows 在 out/build/x64-release 全量 Release 重建成功。同步本地提交的两个 planner 文件至 .229 /home/tang/MediaTranscode，使用 mtenv on、ffenv on（/home/tang/ffmpeg-rkmpp-bfe755c0），在 out/build/rk-release 以 8 核重编 media_transcode_realtime_video_cli 成功。依据 [FFmpeg AAC 初始化](https://ffmpeg.org/doxygen/trunk/aacenc_8c_source.html) 的声道布局协商，仅在无可用目标和源码率且未指定其他码控时读取编码器结果。

Windows MPEG-TS/UDP H.264 1080p60 8 Mbps CBR + AAC 44.1 kHz 双声道 128 kbps 转同规格视频和 AAC Auto。FFmpeg PID 29728 播放指定 120 秒文件自然返回 0。CLI PID 30388 本轮规划 transcode_frame，源信息折算 131 kbps，未走无源码率协商。VLC PID 9404 两次原生快照间隔约 25 秒，画面变化，最终显示 6933 帧、播放 4987 音频缓冲，丢 7 帧。CLI 全机 CPU 平均 0.805%，峰值 5.211%，工作集采样 227082240→229228544→231211008→231264256→231444480 字节，队列 48→0，峰值 246，背压 54，droppedBuffers=0，载荷申请及归还各 96785。114 个 filtered_phase_ns 均为 20408。断源后 CLI 自行退出 1，IoFailure: MPEG-TS av_read_frame lost its input source: I/O error (native=-5)。已复核预检与播放，未证明零丢帧。

### 68　HDMI 1080p60 → H.264 CBR 8 Mbps + AAC CBR 128 kbps → 裸 RTP 板端回环诊断

2026-12-16，daabd0a4，.229 接收器 audio_present=1，audio_rate=44100。仅用 mpv 诊断回环解码，未接本机 VLC。

```bash
cd /home/tang/MediaTranscode; source /opt/mt-tools/mtenv.sh; mtenv on; source /etc/profile.d/ffenv.sh; ffenv on; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; tcpdump -i lo -s 100 -c 32 -w "$d/rtcp.pcap" 'udp dst port 62153 or udp dst port 62155' >"$d/cap.log" 2>&1 & cap=$!; echo cap=$cap; sleep 1; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 62152 --sdp "$d/output.sdp" --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; date +%s; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"; mpv --no-config --vo=null --ao=null '--demuxer-lavf-o=protocol_whitelist=[file,udp,rtp]' "$d/output.sdp" >"$d/mpv.log" 2>&1 & player=$!; echo player=$player; sleep 2; head -c 360 "$d/mpv.log"
date +%s; ps -p $p,$player,$cap -o pid,pcpu,rss,comm; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-65; grep -oE "filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+" "$d/cli.log" | tail -1; tail -c 280 "$d/mpv.log"; du -sh "$d"
ps -p $p -o pid,pcpu,rss; date +%s; if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep 'final runtime report' "$d/cli.log" | cut -c1-600; grep 'scheduled_datagram_sender stage=finished' "$d/cli.log" | cut -c1-380; grep -oE "filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+" "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; echo busy=$?; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; tail -2 "$d/cli.log" | cut -c1-160; grep 'HDMI capture dequeued' "$d/cli.log"; sleep 1; if [ "$(readlink /proc/$cap/exe)" = /usr/sbin/tcpdump ]; then kill -INT "$cap"; fi; if [ "$(readlink /proc/$player/exe)" = /usr/bin/mpv ]; then kill -TERM "$player"; fi; wait "$cap"; wait "$player"; cat "$d/cap.log"; tcpdump -nr "$d/rtcp.pcap" -T rtcp | head -5; tr '\r' '\n' <"$d/mpv.log" | grep -E 'missed|^AV:' | tail -5; ls "$d"
```

目录 /dev/shm/hdmi.xJqBrg。tcpdump 3202604 抓到 16 个控制包，首批两轨 SR 均已有非零包计数，未覆盖长空闲。CLI 3202631 采集 32.600314 s、1957 帧，序号连续，缓冲峰值 1/4，单核平均 52.39%，RSS 三次 29268 KiB，队列 44→44→0，峰值 214，34 个相位及频偏样本均零，提交 3480 个数据报，1 个超期未提交。mpv 3202751 解出 PT96 H.264 1920×1080 和 PT97 LATM 44100 Hz 双声道，报告 30 次 missed，最大 161 包。lo MTU 65536，接收丢包基线未知，不能将全部缺口归因于发送超期。观测后 CLI SIGINT 返回 0，PCM closed，video11 空闲，三个 PID 均已退出。

### 69　HDMI 1080p60 → H.264 CBR 8 Mbps + AAC CBR 128 kbps → 裸 RTP 收发对照

2026-12-16，daabd0a4，.229，/dev/shm/hdmi.0F7e2x。

```bash
cd /home/tang/MediaTranscode; source /opt/mt-tools/mtenv.sh; mtenv on; source /etc/profile.d/ffenv.sh; ffenv on; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; grep '^Udp:' /proc/net/snmp; tcpdump -i lo -s 54 -c 8000 -w "$d/rtp.pcap" 'udp dst port 62152 or udp dst port 62154' >"$d/cap.log" 2>&1 & cap=$!; echo cap=$cap; sleep 1; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 62152 --sdp "$d/output.sdp" --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; date +%s; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"; mpv --no-config --vo=null --ao=null '--demuxer-lavf-o=protocol_whitelist=[file,udp,rtp]' "$d/output.sdp" >"$d/mpv.log" 2>&1 & player=$!; echo player=$player; sleep 2; head -c 360 "$d/mpv.log"
date +%s; ps -p $p,$player,$cap -o pid,pcpu,rss,comm; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-65; grep -oE "filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+" "$d/cli.log" | tail -1; tail -c 280 "$d/mpv.log"; du -sh "$d"; ss -unamp | grep -A1 -E ':6215[24] '; grep '^Udp:' /proc/net/snmp
echo "$d"; ps -p $p -o pid,rss,etimes; grep -Ei ':(F2C8|F2CA) ' /proc/net/udp; grep '^Udp:' /proc/net/snmp; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-65
ps -p $p -o pid,pcpu,rss; date +%s; if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep 'final runtime report' "$d/cli.log" | cut -c1-600; grep 'scheduled_datagram_sender stage=finished' "$d/cli.log" | cut -c1-380; grep -oE "filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+" "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; echo busy=$?; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; tail -2 "$d/cli.log" | cut -c1-160; grep 'HDMI capture dequeued' "$d/cli.log"; sleep 1; if [ "$(readlink /proc/$cap/exe)" = /usr/sbin/tcpdump ]; then kill -INT "$cap"; fi; if [ "$(readlink /proc/$player/exe)" = /usr/bin/mpv ]; then kill -TERM "$player"; fi; wait "$cap"; wait "$player"; cat "$d/cap.log";  tr '\r' '\n' <"$d/mpv.log" | grep -E 'missed|^AV:' | tail -5; ls "$d"
python3 -c 'import sys,struct; f=open(sys.argv[1],"rb"); h=f.read(24); assert h[:4]==bytes.fromhex("d4c3b2a1"); b=f.read(); assert len(b)%70==0; r=[struct.unpack_from("!HH",b,i+58) for i in range(0,len(b),70)]; print([(pt,len(q),sum((y-x)%65536!=1 for x,y in zip(q,q[1:]))) for pt in (96,97) for q in [[n for k,n in r if (k&127)==pt]]])' "$d/rtp.pcap"; ps -p $p,$player,$cap
```

CLI 3210238 采集 27.283588 s 共 1638 帧无断点，缓冲峰值 1/4。单核平均 53.48%，RSS 三次 29156 KiB，队列 44→45→0，峰值 205，28 个相位样本 22676 ns、频偏零。提交 2903 数据报，超期与阻塞均零。tcpdump 3210212 共 2889 个 RTP 包，内核抓包丢失零。初次解析偏移 60 仅识别 44 包，已废弃。按记录头 16 + Ethernet 14 + IPv4 20 + UDP 8 从偏移 58 读取，PT96 1737 包、PT97 1152 包，两轨各自序号连续。mpv 3210329 的 62152 视频套接字 drops 在第 18 至 28 秒从 237 增至 259，62154 音频始终为 0，同期系统 RcvbufErrors 1526→1548。确认本轮回环接收队列丢包。未验证局域网 VLC。观测后 CLI SIGINT 返回 0，三个 PID 已退出，video11 空闲、PCM closed。

### 70　HDMI 1080p60 → H.264 CBR 8 Mbps + AAC Auto 128 kbps → RTSP/TCP 断连

2026-12-16，daabd0a4，.229 ffenv on bfe755c0，接收器 1080p60，audio_present=1、44100 Hz。指定视频由 .175 临时复制到 .174 内存目录，桌面输出直连板载接收器。

```sh
scp -3 -P 10022 root@192.168.130.175:/home/tang/Video_weapon_skin_shuishanhunyu.mp4 root@192.168.130.174:/dev/shm/hdmi.5ChhZN.mp4
ssh -T -o ExitOnForwardFailure=yes -L 127.0.0.1:45386:127.0.0.1:8554 root@192.168.130.229 'bash -s'
cd /home/tang/MediaTranscode; source /opt/mt-tools/mtenv.sh; mtenv on; source /etc/profile.d/ffenv.sh; ffenv on; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; m=/home/tang/mediamtx-hdmi-v1.22.1; sed -e '1iwriteQueueSize: 1024' -e 's/^rtspAddress: :8554$/rtspAddress: 127.0.0.1:8554/' "$m/hdmi.yml" >"$d/mtx.yml"; grep -qx 'rtspAddress: 127.0.0.1:8554' "$d/mtx.yml" || exit; "$m/mediamtx" "$d/mtx.yml" >"$d/mtx.log" 2>&1 & srv=$!; echo $srv; sleep 1; tail -3 "$d/mtx.log"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac >"$d/cli.log" 2>&1 & p=$!; echo $p; date +%s; sleep 3; tail -2 "$d/cli.log" | cut -c1-160
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-lan70- --snapshot-format=jpg --rtsp-tcp rtsp://127.0.0.1:45386/hdmi
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /dev/shm/hdmi.5ChhZN.mp4 & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv
ps -p $p,$srv -o pid,pcpu,rss,etimes; grep audio_plan "$d/cli.log" | head -1; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-63; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1; tail -2 "$d/mtx.log"
date +%s.%N; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; for i in {1..50}; do kill -0 "$p" 2>/dev/null || break; sleep .1; done; date +%s.%N; if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo cli_rc=$?; fi; tail -4 "$d/cli.log" | cut -c1-240; grep 'final runtime report' "$d/cli.log" | cut -c1-620; grep 'HDMI capture dequeued' "$d/cli.log"; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -3; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ss -lnt | grep 8554; ls "$d"
```

SSH 5076，MediaMTX 3224674，CLI 3224700，VLC 27048，runuser/mpv 2984053/2984062 播放 14 s 正常结束。VLC 两张原生快照相隔 4.94 s，人物动作和场景有变化，显示 982→1274→2796，音频缓冲 823→1032→2126，丢图 0、丢音频缓冲 1。MediaMTX TCP 双轨，AAC 44100 Hz 双声道协商 128 kbps。采集跨度 61.933891 s 共 3717 帧，序号连续，缓冲峰值 1/4。单核平均 54.65%，RSS 28696→29736 KiB，工作集峰值 31268864 B，队列 49→49→0、峰值 208。47 个滤波相位样本 22676 ns、频偏零。SIGINT 只发给服务器，约 254 ms 内 CLI 自退 1，输出 retired，av_interleaved_write_frame (rtsp, media delivery) failed: Broken pipe (native=-32)。video11 空闲，PCM closed，8554 无监听。

### 71　HDMI 1080p60 → H.264 CBR 8 Mbps + AAC Auto 128 kbps → RTSP/TCP 断连后重新发布

2026-12-16，daabd0a4，.229，同一设备标识和 URL，重新启动服务及 CLI，桌面持续输出。

```sh
ssh -T -o ExitOnForwardFailure=yes -L 127.0.0.1:45386:127.0.0.1:8554 root@192.168.130.229 'bash -s'
cd /home/tang/MediaTranscode; source /opt/mt-tools/mtenv.sh; mtenv on; source /etc/profile.d/ffenv.sh; ffenv on; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; m=/home/tang/mediamtx-hdmi-v1.22.1; sed -e '1iwriteQueueSize: 1024' -e 's/^rtspAddress: :8554$/rtspAddress: 127.0.0.1:8554/' "$m/hdmi.yml" >"$d/mtx.yml"; grep -qx 'rtspAddress: 127.0.0.1:8554' "$d/mtx.yml" || exit; "$m/mediamtx" "$d/mtx.yml" >"$d/mtx.log" 2>&1 & srv=$!; echo $srv; sleep 1; tail -3 "$d/mtx.log"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac >"$d/cli.log" 2>&1 & p=$!; echo $p; date +%s; sleep 3; tail -2 "$d/cli.log" | cut -c1-160
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-lan71- --snapshot-format=jpg --rtsp-tcp rtsp://127.0.0.1:45386/hdmi
ps -p $p,$srv -o pid,pcpu,rss,etimes; grep audio_plan "$d/cli.log" | head -1; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-63; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1; tail -2 "$d/mtx.log"
date +%s.%N; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; for i in {1..50}; do kill -0 "$p" 2>/dev/null || break; sleep .1; done; date +%s.%N; if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo cli_rc=$?; fi; tail -4 "$d/cli.log" | cut -c1-240; grep 'final runtime report' "$d/cli.log" | cut -c1-620; grep 'HDMI capture dequeued' "$d/cli.log"; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -3; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ss -lnt | grep 8554; ls "$d"
```

SSH 34704，MediaMTX 3234026，CLI 3234054，VLC 5552。服务器确认 H.264 与 AAC 双轨，44100 Hz 双声道 128 kbps。VLC 显示 690→1272，音频缓冲 582→1000，采样丢图与丢音频缓冲均 0。采集跨度 34.816975 s 共 2090 帧无断点，缓冲峰值 1/4，单核平均 54.04%，RSS 28500→29028 KiB，队列 49→49→0，峰值 211。27 个滤波相位样本 22676 ns、频偏零。再次停服约 343 ms 内 CLI 自退 1，输出 retired，av_interleaved_write_frame (rtsp, media delivery) failed: Broken pipe (native=-32)。video11 空闲，PCM closed，8554 无监听。验证调用方重开，不代表自动重连。

### 72　Windows MPEG-TS/UDP → RTSP/TCP 运行断连

```powershell
D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win72.exe D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win72.yml
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win-hdmi-reg --input-type mpegts-udp --input udp://127.0.0.1:45384 --open-timeout-ms 30000 --read-timeout-ms 3000 --analyze-duration-us 5000000 --probe-size 5000000 --mpegts-max-pcr-gap-ms 100 --egress-capacity-bps 1000000000 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -vf scale=1920:1080,fps=60 -c:v libx264 -preset ultrafast -b:v 8M -maxrate 8M -bufsize 8M -g 60 -bf 0 -c:a aac -ar 44100 -ac 2 -b:a 128k -pcr_period 20 -f mpegts udp://127.0.0.1:45384?pkt_size=1316
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win72- --snapshot-format=jpg --rtsp-tcp rtsp://127.0.0.1:8554/hdmi
$p=Get-Process -Id 31604; if($p.Path -eq 'D:\Code\MyCode\MediaTranscode\out\acceptance\hdmi-win72.exe'){Get-Date -Format o; Stop-Process -Id 31604}
```

2026-12-16，daabd0a4，MediaMTX v1.22.1 与第 52 轮同 SHA-256、同回环配置。第一次 CLI 未取得 PID 即预检失败，Could not detect TS packet size, defaulting to non-FEC/DVHS，failed to probe MPEG-TS input (native=-5)，未进入发布。FFmpeg 36616 保持发送，重复同一条 CLI 命令，PID 4860。13:25:26 双轨发布至 MediaMTX 31604，RTP 1472→1452 重分包，VLC 33812 于 13:25:38 拉流，显示 87→869，音频缓冲 153→714，丢图 6 未增长。输入 H.264 1080p60 8 Mbps CBR + AAC 44.1 kHz 双声道 128 kbps，输出同规格视频，AAC Auto 规划 133 kbps。

13:26:00.393 停服，13:26:00.681 输出 retired，av_interleaved_write_frame (rtsp, media delivery) failed: Broken pipe (native=-32)，CLI 自退 1。此时 FFmpeg 仍运行，随后完整播放 120 秒返回 0。全机平均 CPU 0.692%，峰值 3.342%，工作集 224628736→225361920→225370112 B，队列峰值 189 末值 0，申请归还各 38111，14 个滤波相位样本均为 20408 ns。仅验证运行断连，未覆盖完整时长拉流。

### 73　Windows MPEG-TS/UDP → H.264 1080p60 CBR 8 Mbps + AAC Auto 135 kbps → RTSP/TCP 拒绝发布

2026-12-16，daabd0a4，MediaMTX 1.22.1 同第 52 轮 SHA-256 与回环配置，仅配置 hdmi 路径。

```powershell
D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win73.exe D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win73.yml
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -vf scale=1920:1080,fps=60 -c:v libx264 -preset ultrafast -b:v 8M -maxrate 8M -bufsize 8M -g 60 -bf 0 -c:a aac -ar 44100 -ac 2 -b:a 128k -pcr_period 20 -f mpegts udp://127.0.0.1:45384?pkt_size=1316
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win-hdmi-reg --input-type mpegts-udp --input udp://127.0.0.1:45384 --open-timeout-ms 30000 --read-timeout-ms 3000 --analyze-duration-us 5000000 --probe-size 5000000 --mpegts-max-pcr-gap-ms 100 --egress-capacity-bps 1000000000 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/denied --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac
```

MediaMTX 36536 记录 path 'denied' is not configured。FFmpeg 31440 完整播放 120 秒返回 0。CLI 10920 规划 AAC 44100 Hz 双声道 135 kbps，13:30:12.362 输出 retired，avformat_write_header (rtsp, session setup) failed: Server returned 400 Bad Request (native=-808465656)，自退 1。只有一个 CPU 样本，工作集峰值 81022976 B，队列峰值 26 末值 0，载荷申请归还各 13。未进入媒体交付，无 VLC 或持续漂移数据。与第 72 轮均显示输出 stage=3，靠操作名、原因和原生错误码区分。

### 74　Windows MPEG-TS/UDP 回归

```powershell
D:/Wireshark/dumpcap.exe -i "\Device\NPF_Loopback" -f "udp and (dst port 45387 or dst port 45389)" -s 96 -a duration:205 -a filesize:128 -w D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win74.pcapng -q
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win-hdmi-reg --input-type mpegts-udp --input udp://127.0.0.1:45384 --open-timeout-ms 30000 --read-timeout-ms 35000 --analyze-duration-us 5000000 --probe-size 5000000 --mpegts-max-pcr-gap-ms 100 --egress-capacity-bps 1000000000 --output-layout separate --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 45386 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win74.sdp --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -vf scale=1920:1080,fps=60 -c:v libx264 -preset ultrafast -b:v 8M -maxrate 8M -bufsize 8M -g 60 -bf 0 -c:a aac -ar 44100 -ac 2 -b:a 128k -pcr_period 20 -f mpegts udp://127.0.0.1:45384?pkt_size=1316
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win74- --snapshot-format=jpg D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win74.sdp
D:/Wireshark/tshark.exe -n -r D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win74.pcapng -d udp.port==45387,rtcp -d udp.port==45389,rtcp -T fields -e frame.time_relative -e udp.dstport -e rtcp.pt -e rtcp.sender.packetcount
```

2026-12-16，daabd0a4，dumpcap 8640，FFmpeg 32644，CLI 35276，VLC 36932。指定 120 秒源完整返回 0，读超时 35 秒用于诊断空闲期。VLC 首开未绑定 UDP，经 HTTP /requests/status.json?command=in_play&input=file%3A%2F%2F%2FD%3A%2FCode%2FMyCode%2FMediaTranscode%2Fout%2Facceptance%2Fhdmi-win74.sdp 重开，采样显示 427 帧、播放 402 音频缓冲、丢 1 帧。CLI 全机平均 CPU 0.906%，峰值 3.552%，工作集 229416960→230850560→231538688→232812544 B，队列峰值 244 末值 0，载荷申请归还各 97640，114 个相位样本均为 20408 ns。提交 76527 数据报，超期零。断源超时后报 MPEG-TS av_read_frame lost its input source: I/O error (native=-5) 自退 1。

抓到 108 个控制包，抓包丢失 0。相对时间 115.292 至 147.555 s 视频计数 71461，115.319 至 147.988 s 音频计数 4989，多次报告计数不变仍为 PT 200 + 202。第 125.262 s 收端发出 RR + BYE，之后仍有上述 SR。复现 [RFC 3550 §6.4](https://www.rfc-editor.org/rfc/rfc3550#section-6.4) 空闲报告类型问题，未通过。

### 75　Windows MPEG-TS/UDP → H.264 1080p60 CBR 8 Mbps + AAC CBR 128 kbps → 裸 RTP 空闲复核

```powershell
D:/Wireshark/dumpcap.exe -i "\Device\NPF_Loopback" -f "udp and (dst port 45387 or dst port 45389)" -s 96 -a duration:205 -a filesize:128 -w D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win75.pcapng -q
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win-hdmi-reg --input-type mpegts-udp --input udp://127.0.0.1:45384 --open-timeout-ms 30000 --read-timeout-ms 35000 --analyze-duration-us 5000000 --probe-size 5000000 --mpegts-max-pcr-gap-ms 100 --egress-capacity-bps 1000000000 --output-layout separate --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 45386 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win75.sdp --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -vf scale=1920:1080,fps=60 -c:v libx264 -preset ultrafast -b:v 8M -maxrate 8M -bufsize 8M -g 60 -bf 0 -c:a aac -ar 44100 -ac 2 -b:a 128k -pcr_period 20 -f mpegts udp://127.0.0.1:45384?pkt_size=1316
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win75- --snapshot-format=jpg D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win75.sdp
D:/Wireshark/tshark.exe -n -r D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win75.pcapng -d udp.port==45387,rtcp -d udp.port==45389,rtcp -T fields -e frame.time_relative -e udp.dstport -e rtcp.pt -e rtcp.sender.packetcount -e rtcp.senderssrc -e rtcp.padding -e _ws.expert.message
```

2026-12-16，5566fb62，修正 [RFC 3550 §6.4](https://www.rfc-editor.org/rfc/rfc3550#section-6.4) 空闲报告。Windows out/build/x64-release 全量重建成功。.229 在 /home/tang/MediaTranscode 接收本机 Git 差异，分段传输 SHA-256 一致，使用 mtenv on、ffenv on（/home/tang/ffmpeg-rkmpp-bfe755c0）在 out/build/rk-release 八核重编 media_transcode_realtime_video_cli，29/29 成功。

FFmpeg 33004 完整播放 120 秒退出 0，CLI 7628，VLC 19376 首开无绑定，经 HTTP /requests/status.json?command=in_play&input=file%3A%2F%2F%2FD%3A%2FCode%2FMyCode%2FMediaTranscode%2Fout%2Facceptance%2Fhdmi-win75.sdp 重开后显示 481→1588→3165→4827，音频缓冲 401→1195→2327→3485，采样丢图 0。整机 CPU 平均 0.889%，峰值 3.896%，工作集 229257216→230166528→231284736→231739392→232595456 B，队列峰值 246 末值 0，载荷申请归还各 98422，115 个滤波相位样本均 20409 ns。提交 77082 数据报，无超期或阻塞。读超时后 CLI 自退 1，MPEG-TS av_read_frame lost its input source: I/O error (native=-5)。

dumpcap 35080 捕获 115 包，丢失零。按 SDP 核对发送端 SSRC，视频 0x0ed7d5c1 在 119.979 和 123.457 s 均为 SR 71973 包，127.476 s 起 RR；音频 0x2225f724 在 118.386 和 123.837 s 均为 SR 5032 包，126.148 s 起 RR。两者持续至末次采样，PT 201 + 202，只有 SDES 置填充位。未见 Malformed。仅验证空闲切换，未覆盖恢复发送和终止 BYE。
### 76　Windows MPEG-TS/UDP → H.264 1080p60 CBR 8 Mbps + AAC CBR 128 kbps → 裸 RTP 首次打开 SDP

```powershell
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win-hdmi-reg --input-type mpegts-udp --input udp://127.0.0.1:45384 --open-timeout-ms 30000 --read-timeout-ms 35000 --analyze-duration-us 5000000 --probe-size 5000000 --mpegts-max-pcr-gap-ms 100 --egress-capacity-bps 1000000000 --output-layout separate --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 45386 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win76.sdp --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -vf scale=1920:1080,fps=60 -c:v libx264 -preset ultrafast -b:v 8M -maxrate 8M -bufsize 8M -g 60 -bf 0 -c:a aac -ar 44100 -ac 2 -b:a 128k -pcr_period 20 -f mpegts udp://127.0.0.1:45384?pkt_size=1316
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win76- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win76.sdp
```

2026-12-16，5566fb62。FFmpeg 2736 完整播放指定 120 秒源退出 0。CLI 36780 生成 578 字节 SDP 后，VLC 30456 用 file URI 首次启动即绑定 UDP 45386–45389，未调用 in_play。PT96 H264/90000、PT97 MP4A-LATM/44100/2。两张原生快照间隔 18.647 秒，动作不同。显示 170→698→1813→2218→4593→5740，音频缓冲 198→577→1378→1669→3374→4161，末次丢图 3、丢音频缓冲 0。仅证明本轮 URI 首开成功，未覆盖加入前画面。

CLI 累计 CPU 采样 6.12→13.78→23.45 秒，工作集 229433344→230932480→231931904 B。114 个滤波相位样本均为 20408 ns，提交 76229 个数据报，无超期或阻塞，载荷申请归还各 97555。断源超时后自退 1，MPEG-TS av_read_frame lost its input source: I/O error (native=-5)。执行环境重置，未保留队列峰值，未计为完整链路验收。

### 77　设备扩展边界与 Windows x64 公共布局核对

2026-12-16，master 4fcdc2fd 与功能分支 180cef02，两个工作树的头文件均无未提交修改。分别对两个工作树的绝对路径执行以下命令，均返回 0，无对象文件。

```powershell
D:/VisualStudio2026/VC/Tools/MSVC/14.51.36231/bin/Hostx64/x64/cl.exe /nologo /Zs /TP /d1reportAllClassLayout /I"D:/VisualStudio2026/VC/Tools/MSVC/14.51.36231/include" /I"C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/ucrt" <工作树>/include/media_transcode_beta/realtime.h
```

MSVC C++ 模式报告的 18 个原有 Beta 布局中，仅输入联合体新增偏移 0 的 hdmi 成员。去除新增类型和成员后两份报告逐字一致。联合体 32 B，输入 40 B，会话配置 144 B，input、output、deployment 偏移依次为 8、48、128 B。头文件差异只在原输入和输出枚举末尾各加值 4，旧值不变。此项未验证其他编译器或目标 ABI。

从 RealtimeInputOptions 和 MediaRealtimeBetaRequestMapper 追踪至 MediaPreparedRealtimeInput::openCapture，设备标识透传，硬件帧选择读取适配器能力及输出尺寸。RK 接收器识别、V4L2 和 ALSA 配对局限于 runtime/capture，编码和网络层未见接收器型号分支。Linux 当前在 MediaCaptureInput::open 直接选择唯一适配器。第二种同契约设备需在此入口增加识别和注册，未实测多设备选择。运行时仅音频变化及末帧归还错误仍待验证。

### 78　RK3588 AArch64 C11 公共布局对照

2026-12-16，在 .229 的 /home/tang/MediaTranscode 启用 mtenv on、ffenv on。使用 aarch64-unknown-linux-gnu GCC 12.4.0，FFmpeg 前缀 /home/tang/ffmpeg-rkmpp-bfe755c0。将板端 realtime.h 统一为 LF 后，git hash-object --stdin 得到 2e715dca；在内存中反向应用 HDMI 和 RTSP 声明差异后得到 24d35271。完整哈希分别匹配 41e06381 和 master 4fcdc2fd 的头文件。两版均以 gcc -std=c11 -Wall -Wextra -Werror -x c -S -o - - 从标准输入编译布局常量，未建立构建目录，汇编仅输出到内存。

23 项常量的汇编一致。输入、配置、视频输出结构分别为 40、144、80 B，均按 8 B 对齐。输入联合体 32 B，三个原有成员相对输入结构的偏移均为 8 B。配置中的 input、output、deployment 偏移为 8、48、128 B。输出中的 protocol、destination_address、destination_port 偏移为 0、8、16 B。原输入及输出协议枚举各为 1、2、3。此项只验证所列 ABI 事实。

同次检查 v4l2-ctl -d /dev/video11 --query-dv-timings 为 1920×1080p60，接收器 audio_present=1、audio_rate=44100，未满足纯视频条件。

### 79　Windows MPEG-TS/UDP → H.264 1080p60 CBR 8 Mbps + AAC CBR 128 kbps → MPEG-TS/RTP 断源观察

2026-12-16，5566fb62。专项复核指出 TS 无协议批次时节点直接等待，需核对断源是否等同无 RTP。

```powershell
D:/Wireshark/dumpcap.exe -i "\Device\NPF_Loopback" -f "udp and (dst port 45387 or dst port 45386)" -s 44 -a duration:205 -a filesize:10000 -w D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win79.pcapng -q
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win-hdmi-reg --input-type mpegts-udp --input udp://127.0.0.1:45384 --open-timeout-ms 30000 --read-timeout-ms 35000 --analyze-duration-us 5000000 --probe-size 5000000 --mpegts-max-pcr-gap-ms 100 --egress-capacity-bps 1000000000 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 45386 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win79.sdp --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -vf scale=1920:1080,fps=60 -c:v libx264 -preset ultrafast -b:v 8M -maxrate 8M -bufsize 8M -g 60 -bf 0 -c:a aac -ar 44100 -ac 2 -b:a 128k -pcr_period 20 -f mpegts udp://127.0.0.1:45384?pkt_size=1316
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win79- --snapshot-format=jpg rtp://@127.0.0.1:45386
D:/Wireshark/tshark.exe -n -r D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win79.pcapng -Y "udp.dstport==45387" -T fields -e frame.time_relative -e udp.payload
D:/Wireshark/tshark.exe -n -r D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win79.pcapng -Y "frame.time_relative>=120 && udp.dstport==45386" -T fields -e frame.time_relative -e udp.payload
```

dumpcap 33160、VLC 32388 先启动，FFmpeg 38408 完整播放 120 秒返回 0，CLI 24832 读超时后自行退出 1，MPEG-TS av_read_frame lost its input source: I/O error (native=-5)。VLC HTTP 统计为零，但两张原生快照间隔 19.951 秒、画面不同，音频播放及丢失数未知。整机 CPU 平均 1.036%，峰值 3.896%，工作集 229945344→229871616→230076416→230756352 B。队列峰值 257、末值 0，载荷申请归还各 99139，116 个相位样本均 20409 ns。

提交和捕获均为 84181 个数据报，无超期、阻塞或抓包丢失。SSRC 0x21ebaf29 在相对时间 120.084 至 151.916 秒仍有 1021 个 PT33 RTP 包，最大间隔约 94.1 ms，序号 0xa95a 至 0xad56。120.402 至 151.165 秒有 8 个同源 SR。44 字节截断仅能确认包头，无法确定 TS 内部填充类型。此场景存在发送活动，持续 SR 合理。未覆盖完全无协议批次时的调度，也未覆盖 HDMI 至局域网 VLC。

### 80　Windows MPEG-TS/UDP → H.264 1080p60 CBR 8 Mbps + AAC CBR 128 kbps → MPEG-TS/RTP 断源维护流量

2026-12-16，5566fb62。第 79 轮仅见 RTP 包头，本轮扩至 56 字节。

```powershell
D:/Wireshark/dumpcap.exe -i "\Device\NPF_Loopback" -f "udp and (dst port 45387 or dst port 45386)" -s 56 -a duration:205 -a filesize:10000 -w D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win80.pcapng -q
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win-hdmi-reg --input-type mpegts-udp --input udp://127.0.0.1:45384 --open-timeout-ms 30000 --read-timeout-ms 35000 --analyze-duration-us 5000000 --probe-size 5000000 --mpegts-max-pcr-gap-ms 100 --egress-capacity-bps 1000000000 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 45386 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win80.sdp --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -vf scale=1920:1080,fps=60 -c:v libx264 -preset ultrafast -b:v 8M -maxrate 8M -bufsize 8M -g 60 -bf 0 -c:a aac -ar 44100 -ac 2 -b:a 128k -pcr_period 20 -f mpegts udp://127.0.0.1:45384?pkt_size=1316
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win80- --snapshot-format=jpg rtp://@127.0.0.1:45386
D:/Wireshark/tshark.exe -n -r D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win80.pcapng -Y "frame.time_relative >= 125" -T fields -e frame.time_relative -e udp.dstport -e udp.length -e udp.payload
```

dumpcap 4084、VLC 29168，FFmpeg 30668 完整播放 120 秒返回 0，CLI 29532 读超时后自退 1，MPEG-TS av_read_frame lost its input source: I/O error (native=-5)。VLC 原生快照间隔 21.830 秒，画面变化，HTTP 统计为零，不能据此判定音频和丢帧。整机 CPU 平均 1.185%，峰值 3.867%，工作集 228114432→229822464→230215680→231350272 B，队列峰值 261 末值 0，载荷申请归还各 99081，116 个滤波相位样本均 20409 ns。

发送和捕获各 84122 包，无超期、阻塞或抓包丢失。相对时间 125.081 至 151.915 秒，SSRC 0x21ebaf29 的 861 个 RTP 包均为 UDP 长度 208，每包一个 TS。PID 257 共 323 个仅含适配字段的包（长度 183，PCR 标志置位），PID 0 和 256 各 269 个带起始标志的包，符合 PAT/PMT 维护特征。另有 6 个同源 SR。未采集表体。ProjectMpegTsMuxSessionAdapter::poll 所在路径按传输期限唤醒，MediaTsMuxSession 生成 PCR/PSI。断源期间仍有实际 RTP 发送，因此不应仅按上游断源改发 RR。完全无协议批次时的行为未实测。

### 81　HDMI 1080p60 转 H264 CBR 8Mbps AAC CBR 128kbps MPEG-TS RTP 切换 720p 失锁诊断

```sh
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win81- --snapshot-format=jpg rtp://@:45386
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
for i in {1..12}; do date +%T; v4l2-ctl -d /dev/video11 --query-dv-timings 2>&1 | grep -E 'Active|Pixelclock|failed' | xargs; sleep 2; done
( xr() { runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 "$@"; }; trap 'xr --mode 1920x1080 --rate 60' EXIT; xr --mode 1280x720 --rate 60 && sleep 12 ); runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --query | head -3
if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-400; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"
```

2026-12-16，5566fb62，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。CLI 3514049，VLC 3016。输入 1080p60，audio_present=1、44100 Hz。SDP PT33 MP2T/90000。VLC 原生快照确认桌面，HTTP 计数零，未证明声音。采集 36.150315 秒共 2170 帧，无序号断点，槽位峰值 1/4。整机平均 CPU 8.24%，RSS 两次 29728 KiB，队列 44→44→0，峰值 198，37 个相位样本 22676 ns、频偏零。提交 14979 包，无阻塞与超期。.174 HDMI-1 切换时 CLI 于 14:30:18 报 HardwareUnavailable: HDMI VIDIOC_QUERY_DV_TIMINGS: receiver cannot lock to the input signal (native=37)，自退 1，video11 空闲、PCM closed。14:30:19 至 29 六次读到 1280×720、74252000 Hz，14:30:31 起恢复 1080p60，桌面查询也确认恢复。覆盖切换期间失锁，未命中稳定时序差异分支。

### 82　HDMI 1080p60 纯视频转 H264 CBR 8Mbps MPEG-TS RTP 自动选轨及音频恢复漏报

```sh
( xr() { runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi "$1"; }; trap 'xr auto' EXIT; xr force_dvi && sleep 180 ) & guard=$!; echo guard=$guard; sleep 5; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -m1 output_hdmi_dvi
v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win82- --snapshot-format=jpg rtp://@:45386
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"
runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xclock -digital -update 1 -geometry 650x120+200+250 -fn 12x24 & clk=$!; echo $clk; sleep 1; pgrep -a -P "$clk"
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
if [ "$(ps -p 3409398 -o ppid= | xargs)" = "$clk" ] && [ "$(readlink /proc/3409398/exe)" = /usr/bin/xclock ]; then kill -TERM 3409398; fi; wait "$clk"; if [ "$(ps -p 3405178 -o ppid= | xargs)" = "$guard" ] && [ "$(ps -p 3405178 -o comm=)" = sleep ]; then kill -TERM 3405178; fi; wait "$guard"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -E 'HDMI-1 connected|output_hdmi_dvi'; ps -p 3409398,3409394,3405178,3405169
if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-400; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"
if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-400; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"
```

2026-12-16，5566fb62，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。守护进程 3405169、sleep 3405178，runuser/xclock 3409394/3409398。接收器 1080p60、audio_present=0、audio_rate=44100。CLI 3529561 仍传 AAC 参数，选择 realtime.video_only，PCM closed。VLC 34188 仅识别 H264 1920×1080 60 fps DX11 PID 257，HTTP 计数为零，两次原生快照间隔 13.313 s，桌面时钟变化。采集 87.084052 秒 5224 帧无断点，槽位峰值 1/4，整机 CPU 平均 3.601%，RSS 三次 24552 KiB，队列 0→0→0，峰值 31。31495 个数据报，超期和阻塞均零，纯视频无 A/V 漂移。恢复 auto 后两次读到 audio_present=1、44100 Hz、视频时序不变，CLI 仍运行纯视频，未报告音频变化。观测结束 SIGINT 返回 0，视频空闲、PCM closed。桌面已恢复，时钟与守护进程均退出。

### 83　HDMI 1080p60 转 H264 CBR 8Mbps AAC CBR 128kbps MPEG-TS RTP 切换 DVI 时序查询错误

```sh
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win83- --snapshot-format=jpg rtp://@:45386
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"
( xr() { runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi "$1"; }; trap 'xr auto' EXIT; xr force_dvi && sleep 180 ) & guard=$!; echo guard=$guard; sleep 5; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -m1 output_hdmi_dvi
v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-400; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"
```

2026-12-16，2b388de1，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。从本机 Git 同步 RK 适配器修订至 .229，/home/tang/ffmpeg-rkmpp-bfe755c0，原 out/build/rk-release 八核重编 media_transcode_realtime_video_cli 成功。CLI 3541747，VLC 17420 识别 PID257 H264 1080p60、PID258 ADTS 44100 Hz 立体声。采集 14.883454 秒共 894 帧无断点，槽位峰值 1/4，CPU 整机平均 7.623%，工作集 27660288→30232576 B，队列 48→46→0 峰值 201，16 个相位频偏样本均零。6257 包无超期。.174 守护 3429364、sleep 3429373 切换 force_dvi，接收器确认无音频。CLI 先报 IoFailure: HDMI VIDIOC_QUERY_DV_TIMINGS (native=22) 自退 1，设备释放。未命中音频消失分支。下一轮在同一切换窗口重开。

### 84　HDMI 纯视频 1080p60 转 H264 CBR 8Mbps MPEG-TS RTP 至 VLC 验证音频恢复退出

```sh
v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win84- --snapshot-format=jpg rtp://@:45386
runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xclock -digital -update 1 -geometry 650x120+200+250 -fn 12x24 & clk=$!; echo $clk; sleep 1; pgrep -a -P "$clk"
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
if [ "$(ps -p 3444416 -o ppid= | xargs)" = "$clk" ] && [ "$(readlink /proc/3444416/exe)" = /usr/bin/xclock ]; then kill -TERM 3444416; fi; wait "$clk"; if [ "$(ps -p 3429373 -o ppid= | xargs)" = "$guard" ] && [ "$(ps -p 3429373 -o comm=)" = sleep ]; then kill -TERM 3429373; fi; wait "$guard"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -E 'HDMI-1 connected|output_hdmi_dvi'; ps -p 3444416,3444412,3429373,3429364
if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-400; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"
```

2026-12-16，2b388de1，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。沿用第 83 轮 DVI 窗口。CLI 3551344，.174 runuser 3444412、xclock 3444416，VLC 28632 仅 PID257 H264 1080p60，VLC snapshot 两帧桌面时钟前进 4 秒。audio_present=0，漂移不适用。25.283533 秒 1516 帧无断点，槽位峰值 1/4，CPU 整机平均占比 3.741%，工作集 22962176→24899584 B，队列 0→1→0 峰值 29，9321 包无超期。守护自动恢复 auto 1080p60，audio_present=1 44100 Hz，CLI 报 HardwareUnavailable: HDMI audio appeared; reopen capture 自退 1，视频无人占用，PCM closed。第 82 轮缺陷复测通过。

### 85　记录 HDMI 纯视频 1080p60 转 H264 CBR 8Mbps MPEG-TS UDP 至 VLC 动态播放及丢帧

```sh
( xr() { runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi "$1"; }; trap 'xr auto' EXIT; xr force_dvi && sleep 180 ) & guard=$!; echo guard=$guard; sleep 5; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -m1 output_hdmi_dvi
runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xclock -digital -update 1 -geometry 650x120+200+250 -fn 12x24 & clk=$!; echo $clk; sleep 1; pgrep -a -P "$clk"
v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win85- --snapshot-format=jpg udp://@:45386
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
if [ "$(ps -p 3457421 -o ppid= | xargs)" = "$clk" ] && [ "$(readlink /proc/3457421/exe)" = /usr/bin/xclock ]; then kill -TERM 3457421; fi; wait "$clk"; if [ "$(ps -p 3456171 -o ppid= | xargs)" = "$guard" ] && [ "$(ps -p 3456171 -o comm=)" = sleep ]; then kill -TERM 3456171; fi; wait "$guard"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -E 'HDMI-1 connected|output_hdmi_dvi'; ps -p 3457421,3457417,3456171,3456158
if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-400; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"; grep 'final runtime report' "$d/cli.log" | grep -oEi '[a-z]*workingset[a-z]*=[0-9]+'
```

2026-12-16，2b388de1，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。守护 3456158、sleep 3456171、runuser 3457417、xclock 3457421。audio_present=0，漂移不适用。CLI 3559459，VLC 29232 仅 PID257 H264 1080p60，snapshot 时钟前进约 12 秒，显示 327→1012，丢帧 5→5，原因未定。25.216864 秒 1512 帧无断点，槽位峰值 1/4，CPU 整机平均占比 3.783%，工作集 22499328→24821760 B，队列 0→1→0 峰值 28，9339 包无超期。恢复 auto 1080p60，CLI 报 HardwareUnavailable: HDMI audio appeared; reopen capture 自退 1，视频无人占用，PCM closed。

### 86　HDMI 1080p60 转 H264 CBR 8Mbps AAC CBR 128kbps 裸 RTP 首屏延迟与发送超期

```sh
runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xclock -digital -update 1 -geometry 650x120+200+250 -fn 12x24 & clk=$!; echo $clk; sleep 1; pgrep -a -P "$clk"
v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"
scp root@192.168.130.229:/dev/shm/hdmi.hyGumd/output.sdp D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win86.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win86- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win86.sdp
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
D:/Wireshark/tshark.exe -i 7 -f "src host 192.168.130.229 and udp dst port 45386" -a duration:5 -s 96 -d udp.port==45386,rtp -T fields -e rtp.seq -e rtp.timestamp -e rtp.marker -e rtp.payload
( xr() { runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi "$1"; }; trap 'xr auto' EXIT; xr force_dvi && sleep 180 ) & guard=$!; echo guard=$guard; sleep 5; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -m1 output_hdmi_dvi
if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-400; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"; grep 'final runtime report' "$d/cli.log" | grep -oEi '[a-z]*workingset[a-z]*=[0-9]+'
```

2026-12-16，2b388de1，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。桌面 runuser 3469866、xclock 3469870 连用至下一轮。CLI 3566034，VLC 17432，先有 AAC 44100 Hz 立体声播放 644→1040 而 H264 无图，后显示 2845→3767，音频 3385→4057，丢音频 1。两次快照时钟前进约 16 秒。两次 5 秒采样均有序号缺口，第二次 5 个 IDR 起片但无对应 marker。134.000532 秒 8041 帧无断点，槽位峰值 1/4，CPU 整机平均占比 6.965%，工作集 27734016→30085120 B，队列 44→44→0 峰值 203，134 个相位频偏样本为零。发送 43082，deadline_misses=1000，909 超期未发，882 次预留阶段过期（激活前 133、激活后无阻塞 749），91 迟发。积压峰值 225 包 336287 线字节，最长驻留 17567508 ns。未通过。守护 3482204、sleep 3482215 切 DVI，CLI 失锁 native=37 自退 1，设备释放。

### 87　HDMI 纯视频 1080p60 转 H264 CBR 8Mbps 裸 RTP 复现发送超期和 VLC 无图

```sh
v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"
scp root@192.168.130.229:/dev/shm/hdmi.bI7lsD/output.sdp D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win87.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win87- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win87.sdp
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
D:/Wireshark/tshark.exe -i 7 -f "src host 192.168.130.229 and udp dst port 45386" -a duration:5 -s 96 -d udp.port==45386,rtp -T fields -e rtp.seq -e rtp.timestamp -e rtp.marker -e rtp.payload
if [ "$(ps -p 3469870 -o ppid= | xargs)" = "$clk" ] && [ "$(readlink /proc/3469870/exe)" = /usr/bin/xclock ]; then kill -TERM 3469870; fi; wait "$clk"; if [ "$(ps -p 3482215 -o ppid= | xargs)" = "$guard" ] && [ "$(ps -p 3482215 -o comm=)" = sleep ]; then kill -TERM 3482215; fi; wait "$guard"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -E 'HDMI-1 connected|output_hdmi_dvi'; ps -p 3469870,3469866,3482215,3482204
if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-550; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"; grep 'final runtime report' "$d/cli.log" | grep -oEi '[a-z]*workingset[a-z]*=[0-9]+'
```

2026-12-16，2b388de1，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。沿用第 86 轮时钟和 DVI 窗口。audio_present=0，漂移不适用。CLI 3579147，VLC 34424 仅 H264，三次快照无图、显示为零，5 秒采样 1568 包 5 个序号缺口。81.483323 秒 4888 帧无断点，槽位峰值 1/4，CPU 整机平均占比 2.941%，工作集 23027712→24784896 B，队列采样 0→0→0 峰值 20。发送 23130，deadline_misses=1203，1146 超期未发，1131 预留超期，激活前 576。序号 546 位于批次 9/10，激活开始 1318724764 ns，最晚起点 1319086127 ns，采样 1319105684 ns，无 WouldBlock。未通过。恢复 auto，CLI 报 HDMI audio appeared 自退 1，设备释放。

### 88　Windows MPEG-TS UDP 转 H264 1080p60 CBR 8Mbps AAC CBR 128kbps 裸 RTP 至 VLC 共享队列回归

```sh
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win-hdmi-reg --input-type mpegts-udp --input udp://127.0.0.1:45384 --open-timeout-ms 30000 --read-timeout-ms 35000 --analyze-duration-us 5000000 --probe-size 5000000 --mpegts-max-pcr-gap-ms 100 --egress-capacity-bps 1000000000 --output-layout separate --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 45386 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win88.sdp --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 *> D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win88.log
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -vf scale=1920:1080,fps=60 -c:v libx264 -preset ultrafast -b:v 8M -maxrate 8M -bufsize 8M -g 60 -bf 0 -c:a aac -ar 44100 -ac 2 -b:a 128k -pcr_period 20 -f mpegts udp://127.0.0.1:45384?pkt_size=1316
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win88- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win88.sdp
```

2026-12-16，4dcab78f，Windows VS2026 Release 全量构建成功。FFmpeg 35872 完整播放 120 秒源并退出 0。CLI 8356，VLC 20520 通过本轮 SDP 识别 H264 1080p60 与 AAC 44100 Hz 双声道，四次快照确认场景变化。显示 406→2348→3470→4920→5650，音频 359→1752→2558→3599→4087，最后采样均零丢失。队列 50→47→50→43→0，峰值 251。CLI 平均占整机 0.823%，播放期间工作集 230604800→231260160→232353792 B。116 个相位样本均 20409 ns，频偏 0 ppm。77604 包无超期和阻塞。停止源后 CLI 超时自退 1，MPEG-TS av_read_frame lost its input source: I/O error (native=-5)，最终 stalledIntervals=6。此项仅覆盖 Windows 网络输入。

### 89　HDMI 1080p60 转 H264 CBR 8Mbps AAC CBR 128kbps 裸 RTP 排空目标修订后仍有超期

```sh
runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xclock -digital -update 1 -geometry 650x120+200+250 -fn 12x24 & clk=$!; echo $clk; sleep 1; pgrep -a -P "$clk"
v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"
base64 -w 64 "$d/output.sdp"; sha256sum "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win89- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win89.sdp
D:/Wireshark/tshark.exe -i 7 -f "src host 192.168.130.229 and udp dst port 45386" -a duration:5 -s 96 -d udp.port==45386,rtp -T fields -e rtp.seq -e rtp.timestamp -e rtp.marker -e rtp.payload
D:/Wireshark/tshark.exe -i 7 -f "src host 192.168.130.229 and udp dst port 45386" -a duration:10 -s 64 -d udp.port==45386,rtp -T fields -e rtp.seq -e rtp.timestamp -e rtp.marker -e rtp.payload
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1; grep -E 'target_residence|maximum_residence|datagram_expiry_trace|preceding_expiry' "$d/cli.log" | head -4 | cut -c1-780
( xr() { runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi "$1"; }; trap 'xr auto' EXIT; xr force_dvi && sleep 180 ) & guard=$!; echo guard=$guard; sleep 5; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -m1 output_hdmi_dvi
if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-580; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"; grep 'final runtime report' "$d/cli.log" | grep -oEi '[a-z]*workingset[a-z]*=[0-9]+'
```

2026-12-16，4dcab78f，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。本机 Git 4dcab78f 同步共享队列目标修订，/home/tang/ffmpeg-rkmpp-bfe755c0，原 out/build/rk-release 八核重编 media_transcode_realtime_video_cli 成功。runuser 3568282、xclock 3568295 连用到下一轮。CLI 3621471，SDP 经 SSH 还原并核对 SHA256，VLC 30388 时钟快照前进 15 秒，显示 290→1174→3479→4969，音频 528→1173→2833→3909，丢图 9→22，丢音频 1。两次采样均有序号缺口。133.600542 秒 8017 帧无断点，槽位峰值 1/4，CPU 整机平均占比 6.536%，工作集 28819456→31436800 B，队列 45→47→46→0 峰值 203，134 个相位样本 1 ns、频偏 0 ppm。43600 包已发，317 超期，其中 279 未发，270 预留超期（激活前 58、激活后无阻塞 212）。序号 9481 提交间隔 2915542 ns，9488 激活时已超期。相对第 86 轮超期减少，未通过。守护 3581234、sleep 3581312 切 DVI，CLI 时序查询 native=22 自退 1，设备释放。

### 90　HDMI 纯视频 1080p60 转 H264 CBR 8Mbps 裸 RTP 排空目标修订后 VLC 出画仍有超期

```sh
v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"
base64 -w 64 "$d/output.sdp"; sha256sum "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win90- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win90.sdp
D:/Wireshark/tshark.exe -i 7 -f "src host 192.168.130.229 and udp dst port 45386" -a duration:5 -s 96 -d udp.port==45386,rtp -T fields -e rtp.seq -e rtp.timestamp -e rtp.marker -e rtp.payload
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
if [ "$(ps -p 3568295 -o ppid= | xargs)" = "$clk" ] && [ "$(readlink /proc/3568295/exe)" = /usr/bin/xclock ]; then kill -TERM 3568295; fi; wait "$clk"; if [ "$(ps -p 3581312 -o ppid= | xargs)" = "$guard" ] && [ "$(ps -p 3581312 -o comm=)" = sleep ]; then kill -TERM 3581312; fi; wait "$guard"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -E 'HDMI-1 connected|output_hdmi_dvi'; ps -p 3568295,3568282,3581312,3581234
if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-580; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"; grep 'final runtime report' "$d/cli.log" | grep -oEi '[a-z]*workingset[a-z]*=[0-9]+'
```

2026-12-16，4dcab78f，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。沿用第 89 轮时钟及 DVI 窗口。audio_present=0，漂移不适用。CLI 3632649，SDP 经 SSH 还原并核对 SHA256。VLC 17992 仅 H264 1080p60，三张快照可见时钟变化，显示 418→1573→2364→3171，丢图 41→82→82→82。5 秒采样 4 处序号缺口。86.383749 秒 5182 帧无断点，槽位峰值 1/4，CPU 整机平均占比 2.952%，工作集 24023040→26271744 B，队列 0→0→0 峰值 20，28198 包已发，933 超期，890 未发，874 预留超期（激活前 510、激活后无阻塞 364），20 个恢复请求。序号 888、897 同一截止时间，分属不同批次，前者批内超期，后者激活前超期。恢复 auto 1080p60，CLI 报 HDMI audio appeared 自退 1，设备释放。已出画，未通过。

### 91　HDMI 纯视频 1080p60 转 H264 CBR 8Mbps RTSP TCP 至 VLC 验证音频恢复与会话释放

```sh
ssh -T -o ExitOnForwardFailure=yes -L 127.0.0.1:45386:127.0.0.1:8554 root@192.168.130.229 'bash -s'
( xr() { runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi "$1"; }; trap 'xr auto' EXIT; xr force_dvi && sleep 180 ) & guard=$!; echo guard=$guard; sleep 5; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -m1 output_hdmi_dvi
runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xclock -digital -update 1 -geometry 650x120+200+250 -fn 12x24 & clk=$!; echo $clk; sleep 1; pgrep -a -P "$clk"
v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done
cd /home/tang/MediaTranscode; source /opt/mt-tools/mtenv.sh; mtenv on; source /etc/profile.d/ffenv.sh; ffenv on; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; m=/home/tang/mediamtx-hdmi-v1.22.1; sed -e '1iwriteQueueSize: 1024' -e 's/^rtspAddress: :8554$/rtspAddress: 127.0.0.1:8554/' "$m/hdmi.yml" >"$d/mtx.yml"; grep -qx 'rtspAddress: 127.0.0.1:8554' "$d/mtx.yml" || exit; "$m/mediamtx" "$d/mtx.yml" >"$d/mtx.log" 2>&1 & srv=$!; echo $srv; sleep 1; tail -3 "$d/mtx.log"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac >"$d/cli.log" 2>&1 & p=$!; echo $p; date +%s; sleep 3; tail -2 "$d/cli.log" | cut -c1-160
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win91- --snapshot-format=jpg --rtsp-tcp rtsp://127.0.0.1:45386/hdmi
ps -p $p,$srv -o pid,pcpu,rss,etimes; grep audio_plan "$d/cli.log" | head -1; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-63; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1; tail -2 "$d/mtx.log"
if [ "$(ps -p 3609388 -o ppid= | xargs)" = "$clk" ] && [ "$(readlink /proc/3609388/exe)" = /usr/bin/xclock ]; then kill -TERM 3609388; fi; wait "$clk"; if [ "$(ps -p 3608178 -o ppid= | xargs)" = "$guard" ] && [ "$(ps -p 3608178 -o comm=)" = sleep ]; then kill -TERM 3608178; fi; wait "$guard"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -E 'HDMI-1 connected|output_hdmi_dvi'; ps -p 3609388,3609384,3608178,3608169
if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-580; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"; grep 'final runtime report' "$d/cli.log" | grep -oEi '[a-z]*workingset[a-z]*=[0-9]+'; grep -E 'destroyed|publishing|unpublish|closed' "$d/mtx.log" | head -6; v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done
if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server=$?; ss -lnt | grep 8554
```

2026-12-16，4dcab78f，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。SSH 12300，守护 3608169、sleep 3608178、runuser 3609384、xclock 3609388。audio_present=0，漂移不适用。MediaMTX 3646876，CLI 3646923，VLC 32576 和服务器仅识别 TCP 单轨 H264 1080p60，两次原生快照可见桌面时钟变化。显示 132→594→1547，丢图 0→1→1，音频缓冲为零。47.100253 秒 2825 帧无断点，槽位峰值 1/4，CPU 整机平均占比 2.184%，工作集 22626304→24096768 B，播放期间 RSS 三次 23320 KiB，队列 0→1→0→0 峰值 11。恢复 auto 1080p60，audio_present=1 44100 Hz，CLI 报 HDMI audio appeared 自退 1，设备释放，同秒服务器销毁发布 88fef366 与读取 58533147 两会话。停服和隧道退出码均 0，8554 无监听。单轨播放及音频恢复终止已验证，VLC 单帧损失原因未定。

### 裸 RTP 批次交接预算

第 89、90 轮同一帧的相邻批次既有批内超期，也有下一批激活前超期。参考 [WebRTC 队列排空](https://webrtc.googlesource.com/src/+/refs/heads/main/modules/pacing/pacing_controller.cc) 与 [RFC 2212 第 3 节](https://www.rfc-editor.org/rfc/rfc2212.html) 的服务时间和附加时延分账。WebRTC 使用队列平均等待时间，未直接建模本项目一帧分多批交接的代价。RFC 的保证需要实际服务界限，当前用户态调度没有该保证。

0f410597 沿用 TS 的分批交接预算模型。裸 RTP 一次发布一个访问单元，按实际封包字节、端点头部和分批游标计算。每次交接从排空目标中扣除已有的最大释放抖动估计，再复用逐包取整的速率计算。保留原峰值、截止时间和发送端超期计数。TS 仍由原前缀规划决定速率。没有新增线程、队列、载荷副本或对外输入。预算只用于规划，实际结果以同规格链路为准。

### 92　Windows MPEG-TS UDP 转 H264 1080p60 CBR 8Mbps AAC CBR 128kbps 裸 RTP 批次交接修订后仲裁前超期一包

```sh
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win-hdmi-reg --input-type mpegts-udp --input udp://127.0.0.1:45384 --open-timeout-ms 30000 --read-timeout-ms 35000 --analyze-duration-us 5000000 --probe-size 5000000 --mpegts-max-pcr-gap-ms 100 --egress-capacity-bps 1000000000 --output-layout separate --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 45386 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win92.sdp --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 *> D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win92.log
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -vf scale=1920:1080,fps=60 -c:v libx264 -preset ultrafast -b:v 8M -maxrate 8M -bufsize 8M -g 60 -bf 0 -c:a aac -ar 44100 -ac 2 -b:a 128k -pcr_period 20 -f mpegts udp://127.0.0.1:45384?pkt_size=1316
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win92- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win92.sdp
```

2026-12-16，0f410597，Windows VS2026 Release 全量构建成功。FFmpeg 23888 完整播放 120 秒源退出 0。CLI 27508，VLC 27712 经 SDP 解码 H264 1080p60 和 AAC 44100 Hz 双声道，两张快照场景不同。显示采样 572→1326→2124→4319，音频 516→1093→1666→3241，丢图 5→10→10→10，音频无丢失。队列 49→40→50→45→0 峰值 253，平均 CPU 整机占比 1.016%，工作集 230400000→231157760→231731200 B，116 个相位样本均 20409 ns、频偏零。发送 78011，仲裁前超期未发 1，预留超期 0，最大提交迟到 16767165 ns，未证明与丢图有因果关系。断源后 CLI 自退 1，MPEG-TS av_read_frame lost its input source: I/O error (native=-5)。未达到第 88 轮零超期结果。

### 93　HDMI 纯视频 1080p60 转 H264 CBR 8Mbps 裸 RTP 按分批规划后仍有 87 包超期未发

```sh
( xr() { runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi "$1"; }; trap 'xr auto' EXIT; xr force_dvi && sleep 180 ) & guard=$!; echo guard=$guard; sleep 5; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -m1 output_hdmi_dvi
runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xclock -digital -update 1 -geometry 650x120+200+250 -fn 12x24 & clk=$!; echo $clk; sleep 1; pgrep -a -P "$clk"
v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"
base64 -w 64 "$d/output.sdp"; sha256sum "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win93- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win93.sdp
D:/Wireshark/tshark.exe -i 7 -f "src host 192.168.130.229 and udp dst port 45386" -a duration:5 -s 96 -d udp.port==45386,rtp -T fields -e rtp.seq -e rtp.timestamp -e rtp.marker -e rtp.payload
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1; grep -E 'target_residence|maximum_residence|datagram_expiry_trace|preceding_expiry' "$d/cli.log" | head -4 | cut -c1-780
ps -L -p "$p" -o tid,psr,cls,pri,pcpu,comm | head -20; cat /proc/"$p"/cgroup; cat /sys/fs/cgroup/cpu.max 2>/dev/null; grep Cpus_allowed_list /proc/"$p"/status
if [ "$(ps -p 3703127 -o ppid= | xargs)" = "$clk" ] && [ "$(readlink /proc/3703127/exe)" = /usr/bin/xclock ]; then kill -TERM 3703127; fi; wait "$clk"; if [ "$(ps -p 3701894 -o ppid= | xargs)" = "$guard" ] && [ "$(ps -p 3701894 -o comm=)" = sleep ]; then kill -TERM 3701894; fi; wait "$guard"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -E 'HDMI-1 connected|output_hdmi_dvi'; ps -p 3703127,3703123,3701894,3701885
if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-580; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"; grep 'final runtime report' "$d/cli.log" | grep -oEi '[a-z]*workingset[a-z]*=[0-9]+'
```

2026-12-16，0f410597，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。本机 Git 0f410597 同步至原目录，/home/tang/ffmpeg-rkmpp-bfe755c0，out/build/rk-release 八核重编 media_transcode_realtime_video_cli。SSH 重连后确认原进程完成链接，复核构建退出 0。守护 3701885、sleep 3701894、runuser 3703123、xclock 3703127。audio_present=0，漂移不适用。CLI 3706510，VLC 30692 仅 H264 1080p60，SDP 已核对 SHA256。两张时钟快照有变化，显示 458→1858→2887，丢图 2→10→10，5 秒采样序号缺 77 包。85.151317 秒 5108 帧无断点，槽位峰值 1/4，CPU 整机平均占比 2.933%，工作集 24420352→26337280 B，队列采样均 0 峰值 21。已发 25347，90 超期，87 未发，85 预留超期（激活前 57、激活后无阻塞 28），4 次恢复请求。12093 提交 40424121009 ns，12094 激活 40434108225 ns，间隔 9.987216 ms。线程允许 0–7 核，单次 PSR 采样全部在 0–3 核，不能归因。恢复 auto 后 CLI 报 HDMI audio appeared 自退 1，设备释放。相较第 90 轮超期减少，未通过。

### 94　HDMI 1080p60 转 H264 CBR 8Mbps AAC CBR 128kbps 裸 RTP 发送超期和线程唤醒观测

```sh
runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xclock -digital -update 1 -geometry 650x120+200+250 -fn 12x24 & clk=$!; echo $clk; sleep 1; pgrep -a -P "$clk"
v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"
base64 -w 64 "$d/output.sdp"; sha256sum "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win94- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win94.sdp
tid=3717491; tr=/sys/kernel/tracing/instances/hdmi-$tid; if [ "$(cat /proc/$p/task/$tid/comm)" = mt-n29 ] && mkdir "$tr"; then echo 0 >"$tr/tracing_on" && echo 256 >"$tr/buffer_size_kb" && echo mono >"$tr/trace_clock" && echo "prev_pid == $tid || next_pid == $tid" >"$tr/events/sched/sched_switch/filter" && echo "pid == $tid" >"$tr/events/sched/sched_wakeup/filter" && echo 1 >"$tr/events/sched/sched_switch/enable" && echo 1 >"$tr/events/sched/sched_wakeup/enable" && echo 1 >"$tr/tracing_on"; cat "$tr/tracing_on" "$tr/buffer_size_kb"; fi
D:/Wireshark/tshark.exe -i 7 -f "src host 192.168.130.229 and udp dst port 45386" -a duration:5 -s 96 -d udp.port==45386,rtp -T fields -e rtp.seq -e rtp.timestamp -e rtp.marker -e rtp.payload
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
awk -v tid="$tid" '!/^#/ {t=$4+0;if(!first)first=t;if(/sched_wakeup:/){r=t;w++}else if(index($0,"next_pid="tid)){if(r && t-r>mx){mx=t-r;at=t}r=0;on=t;n++}else if(index($0,"prev_pid="tid)){if(on && t-on>run){run=t-on;rt=t}on=0;if(/prev_state=R/)r=t}}END{printf "span %.6f..%.6f wakeups=%d activations=%d max_runnable=%.6f at %.6f longest_run=%.6f at %.6f\n",first,t,w,n,mx,at,run,rt}' "$tr/trace"; grep datagram_expiry_trace "$d/cli.log" | tail -2
python3 -c 'import time;print(time.time()-time.monotonic())'; awk '$4+0>=594642.69 && $4+0<=594642.713 {print $4,$5,$9,$10}' "$tr/trace" | tail -15; grep 'preceding_expiry' "$d/cli.log" | tail -1 | cut -c1-560
awk '$4+0>=594642.713 && $4+0<=594642.724 {print $4,$1,$5,$9,$11}' "$tr/trace" | tail -30
if [ "$tr" = /sys/kernel/tracing/instances/hdmi-3717491 ]; then echo 0 >"$tr/tracing_on"; echo 0 >"$tr/events/sched/sched_switch/enable"; echo 0 >"$tr/events/sched/sched_wakeup/enable"; rmdir "$tr"; test ! -e "$tr"; echo trace_clean=$?; fi
if [ "$(ps -p 3724466 -o ppid= | xargs)" = "$clk" ] && [ "$(readlink /proc/3724466/exe)" = /usr/bin/xclock ]; then kill -TERM 3724466; fi; wait "$clk"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi; sleep 5; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi auto; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -E "HDMI-1 connected|output_hdmi_dvi"; ps -p 3724462,3724466
if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-580; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"; grep 'final runtime report' "$d/cli.log" | grep -oEi '[a-z]*workingset[a-z]*=[0-9]+'
```

2026-12-16，0f410597，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。桌面 runuser 3724462、xclock 3724466。CLI 3717459，VLC 32484 解码 H264 1080p60 与 AAC 44100 Hz 双声道，时钟快照更新，显示 987→1667→3918→5589，音频 833→1324→2945→4149，丢图 32、丢音频 1。5 秒采样缺 27 包。125.601683 秒 7537 帧无断点，槽位峰值 1/4，CPU 整机平均占比 6.936%，工作集 28733440→31223808 B，队列 46→45→46→0 峰值 202，126 个相位样本 22676 ns、频偏零。已发 41123，165 超期，148 未发，144 预留超期（激活前 30、激活后无阻塞 114）。19310 提交到 19311 激活相隔 1.955088 ms，激活时已超期。CLI 注册节点 29 为发送器，TID 3717491。按日志毫秒时间和时钟偏移定位，附近 mono 594642.718474 唤醒，594642.720062 切回，相差 1.588 ms，支持迟醒参与，不能逐包归因。独立跟踪实例已删除。DVI 切换时 CLI 报时序查询 native=22 自退 1，设备释放。恢复 auto 1080p60 有音频。未通过。

### 95　诊断 HDMI 1080p60 转 H264 CBR 8Mbps AAC CBR 128kbps 裸 RTP 大核对照与出口等待超时

```sh
runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xclock -digital -update 1 -geometry 650x120+200+250 -fn 12x24 & clk=$!; echo $clk; sleep 1; pgrep -a -P "$clk"
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; taskset -c 4-7 ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"
base64 -w 64 "$d/output.sdp"; sha256sum "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win95- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win95.sdp
tid=3729074; tr=/sys/kernel/tracing/instances/hdmi-$tid; if [ "$(cat /proc/$p/task/$tid/comm)" = mt-n29 ] && mkdir "$tr"; then echo 0 >"$tr/tracing_on" && echo 256 >"$tr/buffer_size_kb" && echo mono >"$tr/trace_clock" && echo "prev_pid == $tid || next_pid == $tid" >"$tr/events/sched/sched_switch/filter" && echo "pid == $tid" >"$tr/events/sched/sched_wakeup/filter" && echo 1 >"$tr/events/sched/sched_switch/enable" && echo 1 >"$tr/events/sched/sched_wakeup/enable" && echo 1 >"$tr/tracing_on"; cat "$tr/tracing_on" "$tr/buffer_size_kb"; fi
D:/Wireshark/tshark.exe -i 7 -f "src host 192.168.130.229 and udp dst port 45386" -a duration:5 -s 96 -d udp.port==45386,rtp -T fields -e rtp.seq -e rtp.timestamp -e rtp.marker -e rtp.payload
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
awk -v tid="$tid" '!/^#/ {t=$4+0;if(!first)first=t;if(/sched_wakeup:/){r=t;w++}else if(index($0,"next_pid="tid)){if(r && t-r>mx){mx=t-r;at=t}r=0;on=t;n++}else if(index($0,"prev_pid="tid)){if(on && t-on>run){run=t-on;rt=t}on=0;if(/prev_state=R/)r=t}}END{printf "span %.6f..%.6f wakeups=%d activations=%d max_runnable=%.6f at %.6f longest_run=%.6f at %.6f\n",first,t,w,n,mx,at,run,rt}' "$tr/trace"; grep datagram_expiry_trace "$d/cli.log" | tail -2
awk '$4+0>=594853.359 && $4+0<=594853.376 {print $4,$1,$5,$9,$11}' "$tr/trace" | tail -12; grep 'preceding_expiry' "$d/cli.log" | head -1 | cut -c1-510
if [ "$tr" = /sys/kernel/tracing/instances/hdmi-3729074 ]; then echo 0 >"$tr/tracing_on"; echo 0 >"$tr/events/sched/sched_switch/enable"; echo 0 >"$tr/events/sched/sched_wakeup/enable"; rmdir "$tr"; test ! -e "$tr"; echo trace_clean=$?; fi
if [ "$(ps -p 3743115 -o ppid= | xargs)" = "$clk" ] && [ "$(readlink /proc/3743115/exe)" = /usr/bin/xclock ]; then kill -TERM 3743115; fi; wait "$clk"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi; sleep 5; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi auto; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -E "HDMI-1 connected|output_hdmi_dvi"; ps -p 3743111,3743115
if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-580; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"; grep 'final runtime report' "$d/cli.log" | grep -oEi '[a-z]*workingset[a-z]*=[0-9]+'
grep 'preceding_expiry' "$d/cli.log" | head -1 | tr ' ' '\n' | grep -E '^scope_worst_wait_|^scope_wait_target|^scope_wait_call'
```

2026-12-16，0f410597，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。仅限诊断，CLI 3728970 亲和力 4–7，发送线程 3729074，runuser 3743111、xclock 3743115，VLC 31860 H264 1080p60 AAC 44100 Hz 双声道，时钟快照更新。显示 768→2026→3712→5590，音频 599→1503→2713→4061，丢图 2，音频无丢失。两次 5 秒采样分别缺 0、1 包。126.168190 秒 7571 帧无断点，槽位峰值 1/4，CPU 整机平均占比 3.926%，工作集 28729344→31363072 B，队列 44→45→44→0 峰值 204，126 个相位样本 1 ns、频偏零。已发 41197，128 超期，127 未发，126 预留超期（激活前 105、激活后无阻塞 21）。24083 共享出口等待请求 5583 ns，调用耗时 4275343 ns，超过目标 4273843 ns。随后同一截止时间的 24104 批内超期、24125 激活前超期。绑核未消除超期，跟踪实例已删除，切 DVI 后时序查询 native=22 自退 1，设备释放，恢复 auto。

### 96　Windows MPEG-TS UDP 转 H264 1080p60 CBR 8Mbps AAC CBR 128kbps 裸 RTP 至 VLC 共享出口短等待回归

```sh
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win-hdmi-reg --input-type mpegts-udp --input udp://127.0.0.1:45384 --open-timeout-ms 30000 --read-timeout-ms 35000 --analyze-duration-us 5000000 --probe-size 5000000 --mpegts-max-pcr-gap-ms 100 --egress-capacity-bps 1000000000 --output-layout separate --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 45386 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win96.sdp --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 *> D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win96.log
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -vf scale=1920:1080,fps=60 -c:v libx264 -preset ultrafast -b:v 8M -maxrate 8M -bufsize 8M -g 60 -bf 0 -c:a aac -ar 44100 -ac 2 -b:a 128k -pcr_period 20 -f mpegts udp://127.0.0.1:45384?pkt_size=1316
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win96- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win96.sdp
```

2026-12-16，097ea881，Windows VS2026 Release 全量构建成功。FFmpeg 30600 完整播放 120 秒源退出 0。CLI 26048，VLC 15436 通过 SDP 解码 H264 1080p60 和 AAC 44100 Hz 双声道。两次快照场景和动作不同。显示 430→2202→4412→6251，音频 381→1653→3238→4533，均零丢失。队列 55→48→50→44→0 峰值 258，平均 CPU 整机占比 0.988%，播放时工作集 229171200→231071744→232267776 B，116 个相位样本均 20409 ns，频偏零。发送 77937，短等待 2 次，零超期，零阻塞。断源后 CLI 自退 1，MPEG-TS av_read_frame lost its input source: I/O error (native=-5)，stalledIntervals=6，droppedBuffers=0，graphPayloadCurrentBytes=0。本次网络源回归通过，短等待样本少，不能单独证明改善。

### 共享出口短等待

第 95 轮序号 24083 的出口等待目标为 5583 ns，实际调用耗时 4275343 ns。第 94 轮还有跨批次线程迟醒，两者不能混同。097ea881 参照 [DPDK 的短等待](https://github.com/DPDK/dpdk/blob/main/lib/eal/common/eal_common_timer.c)，使用单调时钟与处理器暂停指令。使用共享出口现有的峰值服务时长作为单包主动等待的累计请求上限，无独立阈值。此上限不保证操作系统实际调度时延。长等待、普通节奏及背压仍阻塞。等待中检查中断与通知，唤醒后重新核时和仲裁。原发送线程执行，不持有出口许可，不引入队列或媒体拷贝。

第 96 轮 Windows 仅触发两次，不能据此判定 RK3588 改善。还需评估低出口容量或高利用率下主动等待的 CPU 成本。

### 97　HDMI 1080p60 转 H264 CBR 8Mbps AAC CBR 128kbps 裸 RTP 共享出口短等待未改善超期

```sh
v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done
runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xclock -digital -update 1 -geometry 650x120+200+250 -fn 12x24 & clk=$!; echo $clk; sleep 1; pgrep -a -P "$clk"
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"
grep ScheduledDatagramSender "$d/cli.log" | head -1; ps -L -p "$p" -o tid,pcpu,comm | grep mt-n29; taskset -pc "$p"
base64 -w 64 "$d/output.sdp"; sha256sum "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win97- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win97.sdp
tid=3791003; tr=/sys/kernel/tracing/instances/hdmi-$tid; if [ "$(cat /proc/$p/task/$tid/comm)" = mt-n29 ] && mkdir "$tr"; then echo 0 >"$tr/tracing_on" && echo 256 >"$tr/buffer_size_kb" && echo mono >"$tr/trace_clock" && echo "prev_pid == $tid || next_pid == $tid" >"$tr/events/sched/sched_switch/filter" && echo "pid == $tid" >"$tr/events/sched/sched_wakeup/filter" && echo 1 >"$tr/events/sched/sched_switch/enable" && echo 1 >"$tr/events/sched/sched_wakeup/enable" && echo 1 >"$tr/tracing_on"; cat "$tr/tracing_on" "$tr/buffer_size_kb"; fi
D:/Wireshark/tshark.exe -i 7 -f "src host 192.168.130.229 and udp dst port 45386" -a duration:5 -s 96 -d udp.port==45386,rtp -T fields -e rtp.seq -e rtp.timestamp -e rtp.marker -e rtp.payload
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
awk -v tid="$tid" '!/^#/ {t=$4+0;if(!first)first=t;if(/sched_wakeup:/){r=t;w++}else if(index($0,"next_pid="tid)){if(r && t-r>mx){mx=t-r;at=t}r=0;on=t;n++}else if(index($0,"prev_pid="tid)){if(on && t-on>run){run=t-on;rt=t}on=0;if(/prev_state=R/)r=t}}END{printf "span %.6f..%.6f wakeups=%d activations=%d max_runnable=%.6f at %.6f longest_run=%.6f at %.6f\n",first,t,w,n,mx,at,run,rt}' "$tr/trace"; grep datagram_expiry_trace "$d/cli.log" | tail -2
grep 'preceding_expiry' "$d/cli.log" | tr ' ' '\n' | grep -E '^(scope_)?(wait_call_count|wait_target_lateness_max_ns|worst_wait_timeout_ns)|^maximum_start_lateness_ns|^maximum_submit_interval_ns'
if [ "$tr" = /sys/kernel/tracing/instances/hdmi-3791003 ]; then echo 0 >"$tr/tracing_on"; echo 0 >"$tr/events/sched/sched_switch/enable"; echo 0 >"$tr/events/sched/sched_wakeup/enable"; rmdir "$tr"; test ! -e "$tr"; echo trace_clean=$?; fi
if [ "$(ps -p 3849297 -o ppid= | xargs)" = "$clk" ] && [ "$(readlink /proc/3849297/exe)" = /usr/bin/xclock ]; then kill -TERM 3849297; fi; wait "$clk"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi; sleep 5; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi auto; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -E "HDMI-1 connected|output_hdmi_dvi"; ps -p 3849285,3849297
if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-700; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"; grep 'final runtime report' "$d/cli.log" | grep -oEi '[a-z]*workingset[a-z]*=[0-9]+'
```

2026-12-16，097ea881，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。本机 Git 097ea881 同步至 .229，/home/tang/ffmpeg-rkmpp-bfe755c0，原 out/build/rk-release 八核重编 media_transcode_realtime_video_cli 成功。runuser 3849285、xclock 3849297。CLI 3790965 默认 0–7 核，发送线程 3791003。VLC 25532 H264 1080p60 AAC 44100 Hz 双声道，三次快照时钟可见变化和局部缺字。显示 811→2038→2690→4195，音频 825→1710→2181→3265，丢图 24、丢音频 60。两次 5 秒采样分别缺 6、10 包，结束附近另一次未抓到包。113.584213 秒 6816 帧无断点，槽位峰值 1/4，CPU 整机平均占比 7.141%，工作集 27299840→30236672 B，队列 44→46→44→0 峰值 206，114 个相位样本 22676 ns、频偏零。已发 37203，主动短等待 1261 次，225 超期，209 未发，203 预留超期（激活前 89、激活后无阻塞 114）。4997 前一批共享等待最大迟到 1417 ns，仍未避免超期。独立跟踪已清理，时序查询 native=22 自退 1，设备释放，恢复 auto。相比第 94 轮未发比例和平均 CPU 均未见改善，不支持保留主动等待。

### 98　Windows MPEG-TS UDP 转 H264 1080p60 CBR 8Mbps AAC CBR 128kbps MPEG-TS RTP 至 VLC 回退后回归

```sh
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win98- --snapshot-format=jpg rtp://@127.0.0.1:45386
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win-hdmi-reg --input-type mpegts-udp --input udp://127.0.0.1:45384 --open-timeout-ms 30000 --read-timeout-ms 35000 --analyze-duration-us 5000000 --probe-size 5000000 --mpegts-max-pcr-gap-ms 100 --egress-capacity-bps 1000000000 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 45386 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win98.sdp --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 *> D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win98.log
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -vf scale=1920:1080,fps=60 -c:v libx264 -preset ultrafast -b:v 8M -maxrate 8M -bufsize 8M -g 60 -bf 0 -c:a aac -ar 44100 -ac 2 -b:a 128k -pcr_period 20 -f mpegts udp://127.0.0.1:45384?pkt_size=1316
```

2026-12-16，e2a470a9，Windows VS2026 Release 全量构建成功。回退 097ea881 后源码与 0f410597 一致。FFmpeg 30704 完整播放 120 秒源退出 0。CLI 7344，VLC 30700 PID257 H264 1080p60、PID258 ADTS 44100 Hz 双声道，原生快照三次，场景有变化。HTTP 显示帧和音频缓冲计数始终为零，不据此判断丢图或可听性。队列 45→59→49→52→55→0 峰值 258，平均 CPU 整机占比 0.861%，工作集 227794944→229056512→230088704 B，116 个相位样本 20409 ns，频偏零。已发 84120 数据报，无超期和阻塞。断源后 CLI 自退 1，MPEG-TS av_read_frame lost its input source: I/O error (native=-5)，stalledIntervals=6，droppedBuffers=0，graphPayloadCurrentBytes=0。

### 99　记录 HDMI 1080p60 转 H264 CBR 8Mbps AAC CBR 128kbps MPEG-TS/RTP 到 VLC 的画面异常

```sh
runuser -u firefly -- mktemp --suffix=.mp4 /dev/shm/hdmi.XXXXXX
scp -3 -o ConnectTimeout=10 -o ConnectionAttempts=1 -P 10022 root@192.168.130.175:/home/tang/Video_weapon_skin_shuishanhunyu.mp4 root@192.168.130.174:/dev/shm/hdmi.xNqoUX.mp4
v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win99- --snapshot-format=jpg rtp://@:45386
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /dev/shm/hdmi.xNqoUX.mp4 & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv
runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi; sleep 5; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi auto; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -E "HDMI-1 connected|output_hdmi_dvi"
if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-580; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"; grep 'final runtime report' "$d/cli.log" | grep -oEi '[a-z]*workingset[a-z]*=[0-9]+'
```

2026-12-16，e2a470a9，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。本机 Git e2a470a9 同步回退版至 .229，/home/tang/ffmpeg-rkmpp-bfe755c0，原 out/build/rk-release 八核重编 media_transcode_realtime_video_cli 成功。SCP 首次中止，板间直传主机验证失败，经本机重试成功。桌面 .174 runuser 3967421、mpv 3967426 自然结束 0。CLI 3853541（/dev/shm/hdmi.sbfVFl）输入 1080p60 PCM 44100，42.684 s 共 2561 帧，序号连续，池峰 1/4。队列 46→44→0 峰 200，单核均 65.50%，工作集 27.44→30.88 MB 峰 32.80，44 次相位及 ppm 均零。发送 22772 报文，无过期、超期或阻塞。VLC 29140 识别 PID 257 H264 1080p60、258 ADTS 44.1 kHz 双声道，HTTP 计数均零不可据此判定无损。16:10:17.852 原生快照指定视频下半幅竖条，16:10:22.317 恢复，未证明听感同步或损坏位置。切换 HDMI-1 后 QUERY_DV_TIMINGS native=22 自行退出 1，视频释放、PCM closed，恢复 auto 1080p60 后首次复查 audio_present=0。未通过。

### 100　定位 HDMI 1080p60 转 H264 CBR 8Mbps AAC CBR 128kbps MPEG-TS/RTP 至 VLC 的板端序号缺口

```sh
runuser -u firefly -- mktemp --suffix=.mp4 /dev/shm/hdmi.XXXXXX
scp -3 -o ConnectTimeout=10 -o ConnectionAttempts=1 -P 10022 root@192.168.130.175:/home/tang/Video_weapon_skin_shuishanhunyu.mp4 root@192.168.130.174:/dev/shm/hdmi.L6D9X6.mp4
runuser -u firefly -- env XDG_RUNTIME_DIR=/run/user/1000 timeout 150 paplay --raw --rate=44100 --channels=2 /dev/zero & sil=$!; echo $sil; sleep 1; pstree -p $sil
v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win100- --snapshot-format=jpg rtp://@:45386
D:/Wireshark/dumpcap.exe -i 7 -s 80 -f "src host 192.168.130.229 and udp dst port 45386" -a duration:48 -a filesize:4096 -w D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win100.pcapng -q
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; timeout 48 tcpdump -i eth0 -s 80 -c 40000 -w "$d/out.pcap" "dst host 192.168.96.122 and udp dst port 45386" & cap=$!; echo $cap; sleep 1; pgrep -P $cap; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /dev/shm/hdmi.L6D9X6.mp4 & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv
if [ "$(ps -p 3986613 -o ppid= | xargs)" = 3986612 ] && [ "$(cat /proc/3986613/comm)" = paplay ]; then kill -TERM 3986613; fi; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi; sleep 5; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi auto; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -E "HDMI-1 connected|output_hdmi_dvi"
python3 -c 'import struct,sys; f=open(sys.argv[1],"rb"); f.read(24); a=[int.from_bytes(f.read(struct.unpack("<IIII",h)[2])[44:46],"big") for h in iter(lambda:f.read(16),b"")]; print(len(a),a[:1],a[-1:],sum((y-x)%65536!=1 for x,y in zip(a,a[1:])))' "$d/out.pcap"
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win100.pcapng -d udp.port==45386,rtp -q -z rtp,streams
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win100.pcapng -d udp.port==45386,rtp -Y "rtp.seq==15033 || rtp.seq==15385 || (rtp.seq>15033 && rtp.seq<15385)" -T fields -e frame.number -e frame.time -e rtp.seq -e rtp.timestamp
if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-580; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"; grep 'final runtime report' "$d/cli.log" | grep -oEi '[a-z]*workingset[a-z]*=[0-9]+'
```

2026-12-16，e2a470a9，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。桌面 .174 静音 PCM 3986608/3986612/3986613 使接收器 audio_present 0→1，44100 Hz。mpv 3990206/3990210 正常播完。CLI 3872495（hdmi.pcAjYg）47.700 s 共 2861 帧无断序，池峰 1/4，队列 44→47→0 峰 200，单核均 62.42%，工作集 27.50→32.48 MB 峰 32.98，49 次相位与 ppm 均零。VLC 25992 识别 H264 1080p60 和双声道 ADTS，三次快照画面更新，HTTP 计数不可用。发送器提交 25604 报文，过期、阻塞、超期均零。板端 tcpdump 3872397/3872399 抓 24461 包，4905 至 29716 唯一跳号 15033→15385；本机 dumpcap 33680 抓 25240 包，16:14:00.849 帧 10129→10130 同一缺口 351（1.4%），两端抓包窗口不同，均报告零抓包丢失。缺口在板端出口已存在，80 B 截取不足以检查完整 TS 连续计数，不能据此确定上一轮花屏原因。HDMI-1 切换后 QUERY_DV_TIMINGS native=22 自行退出 1，视频释放、PCM closed，已恢复 auto 1080p。未通过。

### 101　记录 HDMI 1080p60 转 H264 CBR 8Mbps AAC CBR 128kbps MPEG-TS/RTP 至 VLC 激活前过期 34 包

```sh
runuser -u firefly -- mktemp --suffix=.mp4 /dev/shm/hdmi.XXXXXX
scp -3 -o ConnectTimeout=10 -o ConnectionAttempts=1 -P 10022 root@192.168.130.175:/home/tang/Video_weapon_skin_shuishanhunyu.mp4 root@192.168.130.174:/dev/shm/hdmi.FwpYhU.mp4
date +%s.%N; tc -s qdisc show dev eth0 | grep dropped; grep ^Udp: /proc/net/snmp | tail -1
v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win101- --snapshot-format=jpg rtp://@:45386
D:/Wireshark/dumpcap.exe -i 7 -s 80 -f "src host 192.168.130.229 and udp dst port 45386" -a duration:62 -a filesize:4096 -w D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win101.pcapng -q
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; timeout 62 tcpdump -i eth0 -s 80 -c 40000 -w "$d/out.pcap" "dst host 192.168.96.122 and udp dst port 45386" & cap=$!; echo $cap; sleep 1; pgrep -P $cap; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
for i in {1..15}; do date +%s.%N; tc -s qdisc show dev eth0 | awk '/dropped/{printf "%s ",$7}'; awk '/^Udp: [0-9]/{print $7}' /proc/net/snmp; sleep 1; done
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /dev/shm/hdmi.FwpYhU.mp4 & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv
runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi; sleep 5; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi auto; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -E "HDMI-1 connected|output_hdmi_dvi"
python3 -c 'import struct,sys; f=open(sys.argv[1],"rb"); f.read(24); a=[int.from_bytes(f.read(struct.unpack("<IIII",h)[2])[44:46],"big") for h in iter(lambda:f.read(16),b"")]; print(len(a),a[:1],a[-1:],[(x,y) for x,y in zip(a,a[1:]) if y!=x+1])' "$d/out.pcap"; grep 'scheduled_datagram_sender stage=finished' "$d/cli.log" | tr " " "\n" | grep -Ei 'expir|residence|reservation|activation' | grep -v '=0$' | head -38
grep 'datagram_expiry_trace' "$d/cli.log" | cut -c1-1320
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win101.pcapng -d udp.port==45386,rtp -q -z rtp,streams
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win101.pcapng -d udp.port==45386,rtp -Y "rtp.seq==15747 || rtp.seq==15782 || (rtp.seq>15747 && rtp.seq<15782)" -T fields -e frame.number -e frame.time -e rtp.seq -e rtp.timestamp
if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-580; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"; grep 'final runtime report' "$d/cli.log" | grep -oEi '[a-z]*workingset[a-z]*=[0-9]+'
```

2026-12-16，e2a470a9，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。桌面 .174 runuser 4014546/mpv 4014553 正常播完。CLI 3885842（hdmi.rUNwpo）1080p60 44100 Hz，44.350 s 2661 帧无断序，池峰 1/4，队列 45→0 峰 204，单核均 67.43%，工作集 27.41→31.58 MB 峰 31.58，45 次相位与 ppm 均零。VLC 37840 识别 PID257 H264 1080p60 和 258 ADTS 44.1 kHz 双声道，三次快照从桌面切到指定视频，动作更新，HTTP 计数不可用。开流前、播放中 15 次及结束后 qdisc 丢弃 1052（701+351）、UDP SndbufErrors 1142 均未变。tcpdump 3885672/3885674 共 23978 包，本机 dumpcap 31640 共 23077 包，窗口不同、抓包丢弃均零。两端唯一缺口 15747→15782，本机帧 9942/9943 同 RTP 时间戳 3104778651。发送器提交 23991，阻塞 0，激活前过期 34。全局 10851，协议区间 [884,918)，release 至 deadline 40.334084 ms，物化后距最晚起发 310877 ns，激活耗时距物化 418841 ns，迟 107964 ns。与 #100 零过期时缺 351 包区别处理。HDMI-1 切换后 QUERY_DV_TIMINGS native=22 自行退出 1，视频释放、PCM closed，已恢复 auto 1080p。未通过。

### 102　复测 HDMI 1080p60 转 H264 CBR 8Mbps AAC CBR 128kbps MPEG-TS/RTP 至 VLC 分批预算

```sh
runuser -u firefly -- mktemp --suffix=.mp4 /dev/shm/hdmi.XXXXXX
scp -3 -o ConnectTimeout=10 -o ConnectionAttempts=1 -P 10022 root@192.168.130.175:/home/tang/Video_weapon_skin_shuishanhunyu.mp4 root@192.168.130.174:/dev/shm/hdmi.HxdNBp.mp4
date +%s.%N; tc -s qdisc show dev eth0 | grep dropped; grep ^Udp: /proc/net/snmp | tail -1
runuser -u firefly -- env XDG_RUNTIME_DIR=/run/user/1000 timeout 150 paplay --raw --rate=44100 --channels=2 /dev/zero & sil=$!; echo $sil; sleep 1; pstree -p $sil
v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win102- --snapshot-format=jpg rtp://@:45386
D:/Wireshark/dumpcap.exe -i 7 -s 80 -f "src host 192.168.130.229 and udp dst port 45386" -a duration:62 -a filesize:4096 -w D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win102.pcapng -q
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; timeout 62 tcpdump -i eth0 -s 80 -c 40000 -w "$d/out.pcap" "dst host 192.168.96.122 and udp dst port 45386" & cap=$!; echo $cap; sleep 1; pgrep -P $cap; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
for i in {1..15}; do date +%s.%N; tc -s qdisc show dev eth0 | awk '/dropped/{printf "%s ",$7}'; awk '/^Udp: [0-9]/{print $7}' /proc/net/snmp; sleep 1; done
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /dev/shm/hdmi.HxdNBp.mp4 & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv
if [ "$(ps -p 4050319 -o ppid= | xargs)" = 4050315 ] && [ "$(cat /proc/4050319/comm)" = paplay ]; then kill -TERM 4050319; fi; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi; sleep 5; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi auto; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -E "HDMI-1 connected|output_hdmi_dvi"
python3 -c 'import struct,sys; f=open(sys.argv[1],"rb"); f.read(24); a=[int.from_bytes(f.read(struct.unpack("<IIII",h)[2])[44:46],"big") for h in iter(lambda:f.read(16),b"")]; print(len(a),a[:1],a[-1:],sum((y-x)%65536!=1 for x,y in zip(a,a[1:])))' "$d/out.pcap"
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win102.pcapng -d udp.port==45386,rtp -q -z rtp,streams
if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-580; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"; grep 'final runtime report' "$d/cli.log" | grep -oEi '[a-z]*workingset[a-z]*=[0-9]+'
```

2026-12-16，a2bb2a73，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。本机 Git a2bb2a73 源码差异同步至 .229，/home/tang/ffmpeg-rkmpp-bfe755c0，原 out/build/rk-release 八核重编 media_transcode_realtime_video_cli 成功。按 RFC 2212 固定延迟与排队延迟分离原则，在原剩余时间排空模型内扣除后续完整分批的部署交接预算，保留截止时间和峰值。桌面 .174 静音 PCM 4050308/4050315/4050319 使 audio_present 0→1，mpv 4054469/4054474 正常播完。CLI 3908027（hdmi.pJmFc6）1080p60 44100 Hz，49.667 s 2981 帧无断序，池峰 1/4，队列 45→47→0 峰 203，单核均 64.51%，工作集 27.86→31.31 MB 峰 31.49，51 次相位 1 ns、0 ppm。VLC 35704 识别 PID257 H264 1080p60 和 258 ADTS 44.1 kHz 双声道，两张动作不同的指定视频快照后恢复桌面。HTTP 计数不可用，未确认听感同步。开流前、播放中及结束后 qdisc 丢弃 1052、UDP SndbufErrors 1142 均未变。tcpdump 3907977/3907979 共 25975 包（4905 至 30879），本机 dumpcap 30732 共 24674 包（46.774 s），窗口不同，均无序号缺口和抓包丢弃。发送器提交 25989，阻塞和过期均零。HDMI-1 切换后 layout does not match the locked signal 自行退出 1，视频释放、PCM closed，已恢复 auto 1080p。单次未复现 #100/#101，不作整体验收结论。

### 103　Windows MPEG-TS/UDP H264 AAC 转 MPEG-TS/RTP H264 1080p60 CBR 8Mbps AAC CBR 128kbps 至 VLC 分批预算回归

```sh
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win103- --snapshot-format=jpg rtp://@127.0.0.1:45386
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win-hdmi-reg --input-type mpegts-udp --input udp://127.0.0.1:45384 --open-timeout-ms 30000 --read-timeout-ms 35000 --analyze-duration-us 5000000 --probe-size 5000000 --mpegts-max-pcr-gap-ms 100 --egress-capacity-bps 1000000000 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 45386 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win103.sdp --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 *> D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win103.log
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -vf scale=1920:1080,fps=60 -c:v libx264 -preset ultrafast -b:v 8M -maxrate 8M -bufsize 8M -g 60 -bf 0 -c:a aac -ar 44100 -ac 2 -b:a 128k -pcr_period 20 -f mpegts udp://127.0.0.1:45384?pkt_size=1316
```

2026-12-16，a2bb2a73，Windows VS2026 Release 全量构建成功。FFmpeg 16496 读完 120 秒源退出 0。CLI 26040，VLC 37460 识别 PID257 H264 1080p60、PID258 ADTS 44100 Hz 双声道，三次原生快照场景不同。HTTP 图像与音频计数均零，无法判断听感。队列 50→60→53→74→0 峰 255，CPU 平均整机占比 1.300%，工作集 227659776→229732352→230748160→230981632 B。116 次相位 20410 ns，频偏 0 ppm。发送 84149 报文，无过期、超期或阻塞。断源后 CLI 自退 1，MPEG-TS av_read_frame lost its input source: I/O error (native=-5)，stalledIntervals=6，droppedBuffers=0，graphPayloadCurrentBytes=0。仅覆盖 Windows 网络源回归。

### 104　记录 HDMI 桌面 1080p60 转 H264 CBR 8Mbps AAC CBR 128kbps 裸 RTP 至 VLC 动态画面过期

```sh
runuser -u firefly -- mktemp --suffix=.mp4 /dev/shm/hdmi.XXXXXX
scp -3 -o ConnectTimeout=10 -o ConnectionAttempts=1 -P 10022 root@192.168.130.175:/home/tang/Video_weapon_skin_shuishanhunyu.mp4 root@192.168.130.174:/dev/shm/hdmi.55XCK1.mp4
date +%s.%N; tc -s qdisc show dev eth0 | grep dropped; grep ^Udp: /proc/net/snmp | tail -1
v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; timeout 90 tcpdump -i eth0 -s 80 -c 40000 -w "$d/out.pcap" "dst host 192.168.96.122 and udp dst port 45386" & cap=$!; echo $cap; sleep 1; pgrep -P $cap; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win104- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win104.sdp
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
for i in {1..15}; do date +%s.%N; tc -s qdisc show dev eth0 | awk '/dropped/{printf "%s ",$7}'; awk '/^Udp: [0-9]/{print $7}' /proc/net/snmp; sleep 1; done
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /dev/shm/hdmi.55XCK1.mp4 & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv
runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi; sleep 5; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi auto; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -E "HDMI-1 connected|output_hdmi_dvi"
grep 'datagram_expiry_trace' "$d/cli.log" | cut -c1-1320
if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-580; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"; grep 'final runtime report' "$d/cli.log" | grep -oEi '[a-z]*workingset[a-z]*=[0-9]+'
python3 -c 'import struct,sys,itertools; f=open(sys.argv[1],"rb");f.read(24); a=[struct.unpack("!HI",f.read(struct.unpack("<IIII",h)[2])[44:50]) for h in iter(lambda:f.read(16),b"")]; g=[((y-x-1)%65536,x,y,t==u) for (x,t),(y,u) in zip(a,a[1:]) if (y-x)%65536!=1]; print("video",len(a),"frames",len(set(t for x,t in a)),"gaps",len(g),"missing",sum(r[0] for r in g),"largest",sorted(g,reverse=True)[:6],"maxReceivedPerFrame",max(len(list(v)) for k,v in itertools.groupby(a,key=lambda p:p[1])))' "$d/out.pcap"
```

2026-12-16，a2bb2a73，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。桌面 .174 runuser 4105450/mpv 4105454 播放指定视频后正常退出。CLI 3942044（hdmi.ZTEeid）1080p60 PCM 44100 Hz，48.450538 s 2908 帧无断序，池峰 1/4，队列 46→44→0 峰 201，单核均 57.95%，工作集 27.42→34.38 MB，49 次相位 22676 ns、频偏零。SDP SHA256 一致。VLC 22564 解码 H264 1080p60 和 AAC 44100 Hz 双声道，显示 387→639→889、音频 383→572→770，丢图 2→15→40，丢音频 1。快照从桌面转为残破画面。tcpdump 3941580/3941582 捕获 17723 视频包，2876 个时间戳，单时间戳最多实收 282 包，10 处缺 2002 包，最大缺口 8863→9575。qdisc 1052、SndbufErrors 1142 未增。发送提交 19809，阻塞 0，超期 2008，未发 2002，激活前 1863，恢复请求 0。序号 32 激活晚 39393 ns，10049 批内第 6 包预留采样晚 3515 ns。切换 HDMI-1 后 QUERY_DV_TIMINGS native=22 自退 1，视频释放、PCM closed，恢复 auto 1080p。未通过。

### 105　记录 HDMI 桌面 1080p60 转 H264 CBR 8Mbps AAC CBR 128kbps 裸 RTP 至 VLC 恢复请求交付与残影

```sh
runuser -u firefly -- mktemp --suffix=.mp4 /dev/shm/hdmi.XXXXXX
scp -3 -o ConnectTimeout=10 -o ConnectionAttempts=1 -P 10022 root@192.168.130.175:/home/tang/Video_weapon_skin_shuishanhunyu.mp4 root@192.168.130.174:/dev/shm/hdmi.IaqWII.mp4
date +%s.%N; tc -s qdisc show dev eth0 | grep dropped; grep ^Udp: /proc/net/snmp | tail -1
runuser -u firefly -- env XDG_RUNTIME_DIR=/run/user/1000 timeout 150 paplay --raw --rate=44100 --channels=2 /dev/zero & sil=$!; echo $sil; sleep 1; pstree -p $sil
v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; timeout 90 tcpdump -i eth0 -s 80 -c 40000 -w "$d/out.pcap" "dst host 192.168.96.122 and udp dst port 45386" & cap=$!; echo $cap; sleep 1; pgrep -P $cap; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win105- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win105.sdp
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
for i in {1..15}; do date +%s.%N; tc -s qdisc show dev eth0 | awk '/dropped/{printf "%s ",$7}'; awk '/^Udp: [0-9]/{print $7}' /proc/net/snmp; sleep 1; done
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /dev/shm/hdmi.IaqWII.mp4 & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv
grep -c 'output recovery requested intra' "$d/cli.log"; grep 'output recovery requested intra' "$d/cli.log" | head -3
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /dev/shm/hdmi.IaqWII.mp4 & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv
if [ "$(ps -p 4138714 -o ppid= | xargs)" = 4138713 ] && [ "$(cat /proc/4138714/comm)" = paplay ]; then kill -TERM 4138714; fi; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi; sleep 5; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi auto; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -E "HDMI-1 connected|output_hdmi_dvi"
if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-580; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"; grep 'final runtime report' "$d/cli.log" | grep -oEi '[a-z]*workingset[a-z]*=[0-9]+'
python3 -c 'import struct,sys,itertools; f=open(sys.argv[1],"rb");f.read(24); a=[struct.unpack("!HI",f.read(struct.unpack("<IIII",h)[2])[44:50]) for h in iter(lambda:f.read(16),b"")]; g=[((y-x-1)%65536,x,y,t==u) for (x,t),(y,u) in zip(a,a[1:]) if (y-x)%65536!=1]; print("video",len(a),"frames",len(set(t for x,t in a)),"gaps",len(g),"missing",sum(r[0] for r in g),"largest",sorted(g,reverse=True)[:6],"maxReceivedPerFrame",max(len(list(v)) for k,v in itertools.groupby(a,key=lambda p:p[1])))' "$d/out.pcap"
python3 -c 'import struct,sys,itertools; f=open(sys.argv[1],"rb");f.read(24); headers=iter(lambda: f.read(16),b""); a=[(s*1000000+u,*struct.unpack("!HI",f.read(n)[44:50])) for s,u,n,z in map(lambda h:struct.unpack("<IIII",h),headers)]; b=[list(v) for k,v in itertools.groupby(a,key=lambda p:p[2])]; print(sorted([((y[0][1]-x[0][1])%65536,len(x),x[-1][0]-x[0][0],x[0][1],x[-1][1],y[0][1]) for x,y in zip(b,b[1:])],reverse=True)[:8])' "$d/out.pcap"
```

2026-12-16，6ffbc1be，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。本机 Git 6ffbc1be 同步，/home/tang/ffmpeg-rkmpp-bfe755c0，原 out/build/rk-release 八核重编 media_transcode_realtime_video_cli 成功，VS2026 Release 全量构建成功。固定数据报复用发送器丢包合并和编码请求机制，参考 RFC 4585 §6.3.1、RFC 6184 §8.5，内部反馈不等同于收到 PLI 或已交付完整 IDR。桌面 .174 静音 PCM 4138700/4138713/4138714，audio_present 0→1，指定视频先后独立播放两次 4143047/4143051、4149758/4149762，均正常结束。CLI 3965463（hdmi.9lb3Tb）1080p60 PCM 44100，109.534438 s 6573 帧无断序，池峰 1/4，队列 44→45→44→0 峰 196，单核均 58.84%，工作集 27.40→35.12 MB，110 次相位 22676 ns、频偏零。SDP SHA256 一致，VLC 18520 H264 1080p60、AAC 44100 Hz 双声道，显示 1857→4113，音频 1411→3034，丢图 24、丢音频 0，快照仍有桌面残影和花屏。tcpdump 3965459/3965461 限 90 秒 30940 视频包，13 处缺 3128 包，31588 至 31848 用时 12.660 ms，下一包 32540。qdisc 1052、SndbufErrors 1142 未增。全程提交 45132、阻塞 0、超期 3528、未发 3519，激活前 3276。恢复请求 6，编码器收到 6，未证明恢复完整图像。切换 HDMI-1 后 QUERY_DV_TIMINGS native=22 自退 1，视频释放、PCM closed，恢复 auto 1080p。未通过。

### 106　复测 HDMI 1080p60 转 H264 CBR 8Mbps AAC CBR 128kbps 裸 RTP 至 VLC 完整大帧发送

```sh
runuser -u firefly -- mktemp --suffix=.mp4 /dev/shm/hdmi.XXXXXX
scp -3 -o ConnectTimeout=10 -o ConnectionAttempts=1 -P 10022 root@192.168.130.175:/home/tang/Video_weapon_skin_shuishanhunyu.mp4 root@192.168.130.174:/dev/shm/hdmi.N0ppar.mp4
date +%s.%N; tc -s qdisc show dev eth0 | grep dropped; grep ^Udp: /proc/net/snmp | tail -1
v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; timeout 90 tcpdump -i eth0 -s 80 -c 40000 -w "$d/out.pcap" "dst host 192.168.96.122 and udp dst port 45386" & cap=$!; echo $cap; sleep 1; pgrep -P $cap; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win106- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win106.sdp
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /dev/shm/hdmi.N0ppar.mp4 & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv
grep 'datagram_expiry_trace' "$d/cli.log" | cut -c1-1320
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /dev/shm/hdmi.N0ppar.mp4 & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv
runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi; sleep 5; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi auto; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -E "HDMI-1 connected|output_hdmi_dvi"
if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-580; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"; grep 'final runtime report' "$d/cli.log" | grep -oEi '[a-z]*workingset[a-z]*=[0-9]+'
grep 'scheduled_datagram_sender stage=finished' "$d/cli.log" | tr ' ' '\n' | grep -E 'backlog_max_residence|backlog_high_water|maximum_submit_lateness'; grep -oE '(maximum_residence_ns|maximum_wire_residence_ns|sender_transport_lead_ns|target_residence_ns)=[0-9]+' "$d/cli.log" | sort -u | head
python3 -c 'import struct,sys,itertools; f=open(sys.argv[1],"rb");f.read(24); a=[struct.unpack("!HI",f.read(struct.unpack("<IIII",h)[2])[44:50]) for h in iter(lambda:f.read(16),b"")]; g=[((y-x-1)%65536,x,y,t==u) for (x,t),(y,u) in zip(a,a[1:]) if (y-x)%65536!=1]; print("video",len(a),"frames",len(set(t for x,t in a)),"gaps",len(g),"missing",sum(r[0] for r in g),"largest",sorted(g,reverse=True)[:6],"maxReceivedPerFrame",max(len(list(v)) for k,v in itertools.groupby(a,key=lambda p:p[1])))' "$d/out.pcap"
python3 -c 'import struct,sys,itertools; f=open(sys.argv[1],"rb");f.read(24); headers=iter(lambda: f.read(16),b""); a=[(s*1000000+u,*struct.unpack("!HI",f.read(n)[44:50])) for s,u,n,z in map(lambda h:struct.unpack("<IIII",h),headers)]; b=[list(v) for k,v in itertools.groupby(a,key=lambda p:p[2])]; print(sorted([((y[0][1]-x[0][1])%65536,len(x),x[-1][0]-x[0][0],x[0][1],x[-1][1],y[0][1]) for x,y in zip(b,b[1:])],reverse=True)[:8])' "$d/out.pcap"
python3 -c 'import struct,sys,itertools; f=open(sys.argv[1],"rb");f.read(24); headers=iter(lambda: f.read(16),b""); a=[(s*1000000+u,*struct.unpack("!HI",f.read(n)[44:50])) for s,u,n,z in map(lambda h:struct.unpack("<IIII",h),headers)]; b=[list(v) for k,v in itertools.groupby(a,key=lambda p:p[2])]; x=max(b,key=len);print(x[0],x[-1],sorted([(j[0]-i[0],i[1]) for i,j in zip(x,x[1:])],reverse=True)[:8]);print([v[0]-x[0][0] for v in x[::60]])' "$d/out.pcap"
```

2026-12-16，a639d256，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。本机 Git a639d256 同步，/home/tang/ffmpeg-rkmpp-bfe755c0，原 out/build/rk-release 八核重编 media_transcode_realtime_video_cli 成功。按 RFC 2212 区分串行服务和交接开销，沿用 WebRTC 排空目标，裸 RTP 一次发布完整访问单元，自动驻留上界按准入单元服务需求增大，显式时限未改。桌面 .174 两次独立播放指定视频 4186015/4186024、4191364/4191368，均正常结束。CLI 3989482（hdmi.ddjQss）1080p60 PCM 44100，93.967587 s 5638 帧无断序，池峰 1/4，队列采样 46→46→46→0 峰 259，单核均 56.83%，工作集 27.40→30.59→33.83 MB，94 次相位和频偏均零。SDP SHA256 一致，VLC 30048 H264 1080p60、AAC 44100 Hz 双声道，显示 340→632→2913→3310，音频 457→696→2351→2636，丢图 11→23→25→25，丢音频 1。快照从桌面切换到指定视频，动作变化，未见上轮残影。tcpdump 3989471/3989473 限 90 秒 36581 视频包无跳号，最大时间戳组 816 包（25771 至 26586），跨度 156.868 ms，最大相邻间隔 29.731 ms。qdisc 1052、SndbufErrors 1142 未增。全程提交 42491，阻塞、超期、恢复均零。发送积压峰 816 包 1223088 B，最大驻留 44.363 ms，和出口抓包跨度口径不同。HDMI-1 切换后 layout does not match the locked signal 自退 1，视频释放、PCM closed，恢复 auto 1080p。与 #105 输入动作时点及 PCM 启动状态不同，不能归因全部差异，接收丢图与可听同步仍需核对。

### 107　记录 HDMI 纯视频转 H264 1080p60 CBR 8Mbps 裸 RTP 至 VLC 网卡队列丢弃 148 包

```sh
runuser -u firefly -- mktemp --suffix=.mp4 /dev/shm/hdmi.XXXXXX
scp -3 -o ConnectTimeout=10 -o ConnectionAttempts=1 -P 10022 root@192.168.130.175:/home/tang/Video_weapon_skin_shuishanhunyu.mp4 root@192.168.130.174:/dev/shm/hdmi.w3sV5k.mp4
date +%s.%N; tc -s qdisc show dev eth0 | grep dropped; grep ^Udp: /proc/net/snmp | tail -1
( xr() { runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi "$1"; }; trap 'xr auto' EXIT; xr force_dvi && sleep 180 ) & guard=$!; echo guard=$guard; sleep 5; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -m1 output_hdmi_dvi; pgrep -a -P "$guard"
v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; timeout 90 tcpdump -i eth0 -s 80 -c 40000 -w "$d/out.pcap" "dst host 192.168.96.122 and udp dst port 45386" & cap=$!; echo $cap; sleep 1; pgrep -P $cap; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win107- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win107.sdp
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /dev/shm/hdmi.w3sV5k.mp4 & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /dev/shm/hdmi.w3sV5k.mp4 & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv
if [ "$(ps -p 17192 -o ppid= | xargs)" = 17175 ] && [ "$(cat /proc/17192/comm)" = sleep ]; then kill -TERM 17192; fi; wait "$guard"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -E "HDMI-1 connected|output_hdmi_dvi"
python3 -c 'import struct,sys,itertools; f=open(sys.argv[1],"rb");f.read(24); a=[struct.unpack("!HI",f.read(struct.unpack("<IIII",h)[2])[44:50]) for h in iter(lambda:f.read(16),b"")]; g=[((y-x-1)%65536,x,y,t==u) for (x,t),(y,u) in zip(a,a[1:]) if (y-x)%65536!=1]; print("video",len(a),"frames",len(set(t for x,t in a)),"gaps",len(g),"missing",sum(r[0] for r in g),"largest",sorted(g,reverse=True)[:6],"maxReceivedPerFrame",max(len(list(v)) for k,v in itertools.groupby(a,key=lambda p:p[1])))' "$d/out.pcap"
python3 -c 'import struct,sys,itertools; f=open(sys.argv[1],"rb");f.read(24); headers=iter(lambda: f.read(16),b""); a=[(s*1000000+u,*struct.unpack("!HI",f.read(n)[44:50])) for s,u,n,z in map(lambda h:struct.unpack("<IIII",h),headers)]; b=[list(v) for k,v in itertools.groupby(a,key=lambda p:p[2])]; x=max(b,key=len);print(x[0],x[-1],sorted([(j[0]-i[0],i[1]) for i,j in zip(x,x[1:])],reverse=True)[:8]);print([v[0]-x[0][0] for v in x[::60]])' "$d/out.pcap"
runuser -u firefly -- env XDG_RUNTIME_DIR=/run/user/1000 timeout 8 paplay --raw --rate=44100 --channels=2 /dev/zero & sil=$!; echo $sil; sleep 1; pstree -p $sil; wait $sil; echo rc=$?
if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-580; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"; grep 'final runtime report' "$d/cli.log" | grep -oEi '[a-z]*workingset[a-z]*=[0-9]+'
grep 'scheduled_datagram_sender stage=finished' "$d/cli.log" | tr ' ' '\n' | grep -E 'backlog_max_residence|backlog_high_water|maximum_submit_lateness'; grep -oE '(maximum_residence_ns|maximum_wire_residence_ns|sender_transport_lead_ns|target_residence_ns)=[0-9]+' "$d/cli.log" | sort -u | head
```

2026-12-16，a639d256，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。HDMI-1 守护 17175/17192，开流和播放中 audio_present=0，漂移不适用。桌面 .174 两次独立播放指定视频 21197/21201、26024/26035，均正常结束。CLI 4004548（hdmi.36f9uz）1080p60，120.367828 s 7221 帧无断序，池峰 1/4，队列采样均 0 峰 29，单核均 25.34%，工作集 22.99→28.42→29.50 MB。SDP SHA256 一致，VLC 31564 仅 H264 1080p60，显示 546→763→3024→3288，音频 0，丢图 8→11→11→11。快照含指定视频多个动作及桌面。tcpdump 4004542/4004544 限 90 秒共 35347 视频包，捕获丢弃零，唯一缺口 24587→24736 缺 148 包。第二次播放前后 qdisc 总丢弃 1052→1200，子队列 701→849，UDP SndbufErrors 1142→1290，均增 148，为接口与系统级计数。全程提交 45521，阻塞、超期、恢复均零，积压峰 656 包 983377 B，最大驻留 45.462 ms。恢复 auto 1080p 后一度仍无音频，静音 PCM 32944/32951/32953 限时 8 秒退出 124，CLI 报 HDMI audio appeared; reopen capture 自退 1，视频释放、PCM closed。内核丢弃未反映在提交计数，未通过。

### 108　记录 HDMI 纯视频转 H264 1080p60 CBR 8Mbps 裸 RTP 至 VLC 发送缓冲背压与过期

```sh
runuser -u firefly -- mktemp --suffix=.mp4 /dev/shm/hdmi.XXXXXX
scp -3 -o ConnectTimeout=10 -o ConnectionAttempts=1 -P 10022 root@192.168.130.175:/home/tang/Video_weapon_skin_shuishanhunyu.mp4 root@192.168.130.174:/dev/shm/hdmi.GMJ0ue.mp4
( xr() { runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi "$1"; }; trap 'xr auto' EXIT; xr force_dvi && sleep 180 ) & guard=$!; echo guard=$guard; sleep 5; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -m1 output_hdmi_dvi; pgrep -a -P "$guard"
v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done
date +%s.%N; tc -s qdisc show dev eth0 | grep dropped; grep ^Udp: /proc/net/snmp | tail -1
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; timeout 90 tcpdump -i eth0 -s 80 -c 40000 -w "$d/out.pcap" "dst host 192.168.96.122 and udp dst port 45386" & cap=$!; echo $cap; sleep 1; pgrep -P $cap; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win108- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win108.sdp
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
ss -u -a -n -m -p | grep -A1 "pid=$p,"
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /dev/shm/hdmi.GMJ0ue.mp4 & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv
grep 'datagram_expiry_trace' "$d/cli.log" | cut -c1-1320
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /dev/shm/hdmi.GMJ0ue.mp4 & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv
if [ "$(ps -p 55320 -o ppid= | xargs)" = 55311 ] && [ "$(cat /proc/55320/comm)" = sleep ]; then kill -TERM 55320; fi; wait "$guard"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -E "HDMI-1 connected|output_hdmi_dvi"
runuser -u firefly -- env XDG_RUNTIME_DIR=/run/user/1000 timeout 8 paplay --raw --rate=44100 --channels=2 /dev/zero & sil=$!; echo $sil; sleep 1; pstree -p $sil; wait $sil; echo rc=$?
if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-580; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"; grep 'final runtime report' "$d/cli.log" | grep -oEi '[a-z]*workingset[a-z]*=[0-9]+'
python3 -c 'import struct,sys,itertools; f=open(sys.argv[1],"rb");f.read(24); a=[struct.unpack("!HI",f.read(struct.unpack("<IIII",h)[2])[44:50]) for h in iter(lambda:f.read(16),b"")]; g=[((y-x-1)%65536,x,y,t==u) for (x,t),(y,u) in zip(a,a[1:]) if (y-x)%65536!=1]; print("video",len(a),"frames",len(set(t for x,t in a)),"gaps",len(g),"missing",sum(r[0] for r in g),"largest",sorted(g,reverse=True)[:6],"maxReceivedPerFrame",max(len(list(v)) for k,v in itertools.groupby(a,key=lambda p:p[1])))' "$d/out.pcap"
grep 'scheduled_datagram_sender stage=finished' "$d/cli.log" | tr ' ' '\n' | grep -E 'backlog_max_residence|backlog_high_water|maximum_submit_lateness'; grep -oE '(maximum_residence_ns|maximum_wire_residence_ns|sender_transport_lead_ns|target_residence_ns)=[0-9]+' "$d/cli.log" | sort -u | head
```

2026-12-16，08bb8a7d，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。本机 Git 08bb8a7d 同步至原工程，/home/tang/ffmpeg-rkmpp-bfe755c0，out/build/rk-release 八核重编 media_transcode_realtime_video_cli 成功。试验 Linux v5.10 include/net/sock.h 的 sock_writeable 半容量门限，保留驻留加突发最低要求，额外留存限一个窗口。ss 仅报告端口和队列，未给出缓冲上限。HDMI-1 守护 55311/55320，开流及播放中 audio_present=0，漂移不适用。桌面 .174 两次独立播放 58277/58281、62067/62071 正常结束。CLI 4026070（hdmi.vTyqjN）1080p60，88.700849 s 5321 帧无断序，池峰 1/4，队列采样均 0 峰 33，单核均 24.89%，工作集 22.99→30.04 MB。SDP SHA256 一致，VLC 27144 仅 H264 1080p60，显示 807→1022→2570→2819，丢图 19 未增，音频 0，快照可辨多个动作和桌面。tcpdump 4026062/4026064 共 33748 视频包，唯一缺口 9518→9607 缺 88 包，捕获丢弃零。qdisc 1200 未增，SndbufErrors 1290→1294。发送提交 34061，阻塞及等可写各 4 次，恢复 1 次，88 包超期未发，预留激活前 78、阻塞后 9，最大驻留 125.112 ms，峰 943 包。恢复 auto 1080p 后静音 PCM 65450/65454/65455 退出 124，CLI 报 HDMI audio appeared 自退 1，视频释放、PCM closed。两轮帧大小不同，不能推定缓冲缩小解决丢包。未通过。

2026-12-16，c1911525 撤销第 108 轮缓冲限制，Git 源码与 c1d711e2 一致。同步至 .229 /home/tang/MediaTranscode，mtenv on、ffenv on，基础库 /home/tang/ffmpeg-rkmpp-bfe755c0，在 out/build/rk-release 八核重编同目录 media_transcode_realtime_video_cli 成功。未将回退构建计作验收。

### 109　核对 HDMI 纯视频转 H264 1080p60 CBR 8Mbps 裸 RTP 至 VLC 的 PAUSE 计数与出口停顿

```sh
runuser -u firefly -- mktemp --suffix=.mp4 /dev/shm/hdmi.XXXXXX
scp -3 -o ConnectTimeout=10 -o ConnectionAttempts=1 -P 10022 root@192.168.130.175:/home/tang/Video_weapon_skin_shuishanhunyu.mp4 root@192.168.130.174:/dev/shm/hdmi.IjEpj0.mp4
( xr() { runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi "$1"; }; trap 'xr auto' EXIT; xr force_dvi && sleep 180 ) & guard=$!; echo guard=$guard; sleep 5; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -m1 output_hdmi_dvi; pgrep -a -P "$guard"
v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done
date +%s.%N; ethtool -S eth0 | grep mmc_rx_pause_frames; tc -s qdisc show dev eth0 | grep dropped; grep ^Udp: /proc/net/snmp | tail -1
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; python3 -u -c 'import time,subprocess,os
print(os.getpid())
end=time.monotonic()+92
prev=None
while time.monotonic()<end:
 data=subprocess.check_output(["ethtool","-S","eth0"]).splitlines()
 cur=int(next(line for line in data if b"mmc_rx_pause_frames:" in line).split()[-1])
 if cur!=prev: print(time.time_ns()//1000,cur);prev=cur
 time.sleep(.02)' >"$d/pause.log" & watch=$!; echo watch=$watch; timeout 90 tcpdump -i eth0 -s 80 -c 40000 -w "$d/out.pcap" "dst host 192.168.96.122 and udp dst port 45386" & cap=$!; echo $cap; sleep 1; pgrep -P $cap; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 1000000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win109- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win109.sdp
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /dev/shm/hdmi.IjEpj0.mp4 & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /dev/shm/hdmi.IjEpj0.mp4 & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv
if [ "$(ps -p 82042 -o ppid= | xargs)" = 82033 ] && [ "$(cat /proc/82042/comm)" = sleep ]; then kill -TERM 82042; fi; wait "$guard"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -E "HDMI-1 connected|output_hdmi_dvi"
runuser -u firefly -- env XDG_RUNTIME_DIR=/run/user/1000 timeout 8 paplay --raw --rate=44100 --channels=2 /dev/zero & sil=$!; echo $sil; sleep 1; pstree -p $sil; wait $sil; echo rc=$?
if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-580; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"; grep 'final runtime report' "$d/cli.log" | grep -oEi '[a-z]*workingset[a-z]*=[0-9]+'
python3 -c 'import struct,sys,itertools; f=open(sys.argv[1],"rb");f.read(24); a=[struct.unpack("!HI",f.read(struct.unpack("<IIII",h)[2])[44:50]) for h in iter(lambda:f.read(16),b"")]; g=[((y-x-1)%65536,x,y,t==u) for (x,t),(y,u) in zip(a,a[1:]) if (y-x)%65536!=1]; print("video",len(a),"frames",len(set(t for x,t in a)),"gaps",len(g),"missing",sum(r[0] for r in g),"largest",sorted(g,reverse=True)[:6],"maxReceivedPerFrame",max(len(list(v)) for k,v in itertools.groupby(a,key=lambda p:p[1])))' "$d/out.pcap"
python3 -c 'import struct,sys,itertools; f=open(sys.argv[1],"rb");f.read(24); headers=iter(lambda: f.read(16),b""); a=[(s*1000000+u,*struct.unpack("!HI",f.read(n)[44:50])) for s,u,n,z in map(lambda h:struct.unpack("<IIII",h),headers)]; b=[list(v) for k,v in itertools.groupby(a,key=lambda p:p[2])]; p=[int(l.split()[0]) for l in open(sys.argv[2]).readlines()[2:]]; g=[(x[0],y[0],x[1]) for x,y in zip(a,a[1:]) if x[2]==y[2] and y[0]-x[0]>=20000];print("pauses",len(p),"gaps20ms",len(g),"overlap",sum(any(i<=t<=j for t in p) for i,j,k in g));print(sorted([(j-i,k,min((t-i for t in p),key=abs,default=None)) for i,j,k in g],reverse=True)[:8]);print("size,span_us,pauses",sorted([(len(v),v[-1][0]-v[0][0],sum(v[0][0]<=t<=v[-1][0] for t in p)) for v in b],reverse=True)[:8])' "$d/out.pcap" "$d/pause.log"
python3 -c 'import struct,sys,itertools; f=open(sys.argv[1],"rb");f.read(24); headers=iter(lambda: f.read(16),b""); a=[(s*1000000+u,*struct.unpack("!HI",f.read(n)[44:50])) for s,u,n,z in map(lambda h:struct.unpack("<IIII",h),headers)]; b=[list(v) for k,v in itertools.groupby(a,key=lambda p:p[2])]; p=[int(l.split()[0]) for l in open(sys.argv[2]).readlines()[2:]];print([(v[0][1],v[-1][1],v[0][0],v[-1][0],len(v),sum(v[0][0]<=t<=v[-1][0] for t in p)) for v in b if 18500<v[-1][1]<20900 and len(v)>40]);print([(x,y) for x,y in zip(a,a[1:]) if (y[1]-x[1])%65536!=1])' "$d/out.pcap" "$d/pause.log"; head -2 "$d/pause.log"; tail -2 "$d/pause.log"
```

2026-12-16，c1911525，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。HDMI-1 守护 82033/82042，接收器全程观测无音频，漂移不适用。桌面 .174 两次指定视频 86017/86021、88903/88907 正常结束。CLI 4046153（hdmi.plHOmx）1080p60，83.449894 s 5006 帧无断序，池峰 1/4，队列 0→1→0 峰 31，单核均 26.32%，工作集 23.00→28.69→29.77 MB。SDP SHA256 一致，VLC 16268 仅 H264 1080p60，显示 574→807→2065→2267，丢图 14 未增，四图动作有变化。提交 33318，无超期或阻塞，积压峰 956 包，最大驻留 70.940 ms。tcpdump 4046109/4046111 共 33012 包，抓包丢弃零。第二次播放时 18322–19277 同时间戳 956 包跨 191.406 ms，随后 19284–19939 同时间戳 656 包跨 142.175 ms，下一包 20226（间隔 5 µs），唯一缺口 286。qdisc 1200→1486、UDP SndbufErrors 1294→1580。ethtool 采样进程 4046108，间隔至少 20 ms，mmc_rx_pause_frames 1126→1193 共 65 次观测到增长。26 处同帧间隔 ≥20 ms，其中 23 处包含计数增长采样，最长 33.795 ms，上述两组各 5、4 次。接口级相关性，未读取 PAUSE 时长字段，不能断定单包原因。恢复 auto 1080p 后静音 PCM 92743/92747/92748 退出 124，CLI 报 HDMI audio appeared 自退 1，视频释放、PCM closed。未通过。

### 110　按接收网卡 100Mbps 上限对照 HDMI 纯视频转 H264 1080p60 CBR 8Mbps 裸 RTP 至 VLC

```sh
Get-NetAdapter -Name '以太网' | Select-Object Name,InterfaceDescription,Status,LinkSpeed,ReceiveLinkSpeed,TransmitLinkSpeed
ip route get 192.168.96.122; ethtool eth0 | grep -E 'Speed|Duplex|Link detected'
runuser -u firefly -- mktemp --suffix=.mp4 /dev/shm/hdmi.XXXXXX
scp -3 -o ConnectTimeout=10 -o ConnectionAttempts=1 -P 10022 root@192.168.130.175:/home/tang/Video_weapon_skin_shuishanhunyu.mp4 root@192.168.130.174:/dev/shm/hdmi.PgirlH.mp4
( xr() { runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi "$1"; }; trap 'xr auto' EXIT; xr force_dvi && sleep 180 ) & guard=$!; echo guard=$guard; sleep 5; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -m1 output_hdmi_dvi; pgrep -a -P "$guard"
v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done
date +%s.%N; ethtool -S eth0 | grep mmc_rx_pause_frames; tc -s qdisc show dev eth0 | grep dropped; grep ^Udp: /proc/net/snmp | tail -1
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; python3 -u -c 'import time,subprocess,os
print(os.getpid())
end=time.monotonic()+92
prev=None
while time.monotonic()<end:
 data=subprocess.check_output(["ethtool","-S","eth0"]).splitlines()
 cur=int(next(line for line in data if b"mmc_rx_pause_frames:" in line).split()[-1])
 if cur!=prev: print(time.time_ns()//1000,cur);prev=cur
 time.sleep(.02)' >"$d/pause.log" & watch=$!; echo watch=$watch; timeout 90 tcpdump -i eth0 -s 80 -c 40000 -w "$d/out.pcap" "dst host 192.168.96.122 and udp dst port 45386" & cap=$!; echo $cap; sleep 1; pgrep -P $cap; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win110- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win110.sdp
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /dev/shm/hdmi.PgirlH.mp4 & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /dev/shm/hdmi.PgirlH.mp4 & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv
if [ "$(ps -p 104167 -o ppid= | xargs)" = 104158 ] && [ "$(cat /proc/104167/comm)" = sleep ]; then kill -TERM 104167; fi; wait "$guard"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -E "HDMI-1 connected|output_hdmi_dvi"
runuser -u firefly -- env XDG_RUNTIME_DIR=/run/user/1000 timeout 8 paplay --raw --rate=44100 --channels=2 /dev/zero & sil=$!; echo $sil; sleep 1; pstree -p $sil; wait $sil; echo rc=$?
if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-580; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"; grep 'final runtime report' "$d/cli.log" | grep -oEi '[a-z]*workingset[a-z]*=[0-9]+'
python3 -c 'import struct,sys,itertools; f=open(sys.argv[1],"rb");f.read(24); a=[struct.unpack("!HI",f.read(struct.unpack("<IIII",h)[2])[44:50]) for h in iter(lambda:f.read(16),b"")]; g=[((y-x-1)%65536,x,y,t==u) for (x,t),(y,u) in zip(a,a[1:]) if (y-x)%65536!=1]; print("video",len(a),"frames",len(set(t for x,t in a)),"gaps",len(g),"missing",sum(r[0] for r in g),"largest",sorted(g,reverse=True)[:6],"maxReceivedPerFrame",max(len(list(v)) for k,v in itertools.groupby(a,key=lambda p:p[1])))' "$d/out.pcap"
python3 -c 'import struct,sys,itertools; f=open(sys.argv[1],"rb");f.read(24); headers=iter(lambda: f.read(16),b""); a=[(s*1000000+u,*struct.unpack("!HI",f.read(n)[44:50])) for s,u,n,z in map(lambda h:struct.unpack("<IIII",h),headers)]; b=[list(v) for k,v in itertools.groupby(a,key=lambda p:p[2])]; p=[int(l.split()[0]) for l in open(sys.argv[2]).readlines()[2:]]; g=[(x[0],y[0],x[1]) for x,y in zip(a,a[1:]) if x[2]==y[2] and y[0]-x[0]>=20000];print("pauses",len(p),"gaps20ms",len(g),"overlap",sum(any(i<=t<=j for t in p) for i,j,k in g));print(sorted([(j-i,k,min((t-i for t in p),key=abs,default=None)) for i,j,k in g],reverse=True)[:8]);print("size,span_us,pauses",sorted([(len(v),v[-1][0]-v[0][0],sum(v[0][0]<=t<=v[-1][0] for t in p)) for v in b],reverse=True)[:8])' "$d/out.pcap" "$d/pause.log"
```

2026-12-16，c1911525，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。对照第 109 轮，.229 eth0 1000 Mbps 经 192.168.130.254 至 .122，VLC 收包接口 ASIX USB to Gigabit Ethernet 实际协商 100 Mbps。仅以接收端链路上限作出口预算对照，不能保证端到端可用带宽。HDMI-1 守护 104158/104167，接收器无音频，漂移不适用。桌面 .174 两次播放 107223/107227、110145/110153 正常结束。CLI 4064609（hdmi.bv3K80）1080p60，77.850188 s 4670 帧无断序，池峰 1/4，队列 4→0→0 峰 57，单核均 28.32%，工作集 23.28→27.93→29.55 MB。SDP SHA256 一致，VLC 24628 仅 H264 1080p60，显示 504→725→1883→2116，丢图 9→10→10→10，四图动作有变化。提交 33334，无超期或阻塞，积压峰 778 包，最大驻留 184.356 ms。tcpdump 4064564/4064566 共 33316 视频包无跳号，最大帧 778 包跨 179.264 ms，未见 ≥20 ms 同帧间隔。采样进程 4064563，PAUSE 1193、qdisc 1486、SndbufErrors 1580 均未增。恢复 auto 1080p 后静音 PCM 113926/113930/113931 退出 124，CLI 报 HDMI audio appeared 自退 1，设备释放。两次帧大小和时点不同，不能据此排除间歇丢包或宣称千兆配置通过。

### 111　按 100Mbps 出口复测 HDMI 1080p60 转 H264 CBR 8Mbps AAC CBR 128kbps 双轨裸 RTP 至 VLC

```sh
runuser -u firefly -- mktemp --suffix=.mp4 /dev/shm/hdmi.XXXXXX
scp -3 -o ConnectTimeout=10 -o ConnectionAttempts=1 -P 10022 root@192.168.130.175:/home/tang/Video_weapon_skin_shuishanhunyu.mp4 root@192.168.130.174:/dev/shm/hdmi.LUuK7G.mp4
v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done
date +%s.%N; ethtool -S eth0 | grep mmc_rx_pause_frames; tc -s qdisc show dev eth0 | grep dropped; grep ^Udp: /proc/net/snmp | tail -1
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; python3 -u -c 'import time,subprocess,os
print(os.getpid())
end=time.monotonic()+92
prev=None
while time.monotonic()<end:
 data=subprocess.check_output(["ethtool","-S","eth0"]).splitlines()
 cur=int(next(line for line in data if b"mmc_rx_pause_frames:" in line).split()[-1])
 if cur!=prev: print(time.time_ns()//1000,cur);prev=cur
 time.sleep(.02)' >"$d/pause.log" & watch=$!; echo watch=$watch; timeout 90 tcpdump -i eth0 -s 80 -c 40000 -w "$d/out.pcap" "dst host 192.168.96.122 and udp dst port 45386" & cap=$!; echo $cap; sleep 1; pgrep -P $cap; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win111- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win111.sdp
D:/Wireshark/dumpcap.exe -i "\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}" -s 80 -f "src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)" -a duration:80 -a filesize:5120 -w D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win111.pcapng -q
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /dev/shm/hdmi.LUuK7G.mp4 & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /dev/shm/hdmi.LUuK7G.mp4 & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv
runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi; sleep 5; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi auto; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -E "HDMI-1 connected|output_hdmi_dvi"
if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-580; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"; grep 'final runtime report' "$d/cli.log" | grep -oEi '[a-z]*workingset[a-z]*=[0-9]+'
python3 -c 'import struct,sys,itertools; f=open(sys.argv[1],"rb");f.read(24); a=[struct.unpack("!HI",f.read(struct.unpack("<IIII",h)[2])[44:50]) for h in iter(lambda:f.read(16),b"")]; g=[((y-x-1)%65536,x,y,t==u) for (x,t),(y,u) in zip(a,a[1:]) if (y-x)%65536!=1]; print("video",len(a),"frames",len(set(t for x,t in a)),"gaps",len(g),"missing",sum(r[0] for r in g),"largest",sorted(g,reverse=True)[:6],"maxReceivedPerFrame",max(len(list(v)) for k,v in itertools.groupby(a,key=lambda p:p[1])))' "$d/out.pcap"
python3 -c 'import struct,sys,itertools; f=open(sys.argv[1],"rb");f.read(24); headers=iter(lambda: f.read(16),b""); a=[(s*1000000+u,*struct.unpack("!HI",f.read(n)[44:50])) for s,u,n,z in map(lambda h:struct.unpack("<IIII",h),headers)]; b=[list(v) for k,v in itertools.groupby(a,key=lambda p:p[2])]; p=[int(l.split()[0]) for l in open(sys.argv[2]).readlines()[2:]]; g=[(x[0],y[0],x[1]) for x,y in zip(a,a[1:]) if x[2]==y[2] and y[0]-x[0]>=20000];print("pauses",len(p),"gaps20ms",len(g),"overlap",sum(any(i<=t<=j for t in p) for i,j,k in g));print(sorted([(j-i,k,min((t-i for t in p),key=abs,default=None)) for i,j,k in g],reverse=True)[:8]);print("size,span_us,pauses",sorted([(len(v),v[-1][0]-v[0][0],sum(v[0][0]<=t<=v[-1][0] for t in p)) for v in b],reverse=True)[:8])' "$d/out.pcap" "$d/pause.log"
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win111.pcapng -d udp.port==45386,rtp -d udp.port==45388,rtp -q -z rtp,streams
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win111.pcapng -d udp.port==45386,rtp -d udp.port==45388,rtp -Y "udp.dstport==45388 || rtp.marker==1" -T fields -e frame.time_relative -e udp.dstport -e rtp.timestamp
```

2026-12-16，c1911525，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。接收网卡仍为 100 Mbps。桌面 .174 两次播放 127397/127401、130719/130723 正常结束。CLI 4081631（hdmi.ZPnIgN）1080p60 PCM 44100 Hz，77.650352 s 4660 帧无断序，池峰 1/4，队列 49→50→49→0 峰 388，单核均 61.88%，工作集 27.46→33.12→35.82 MB。61 次相位 1 ns、频偏 0 ppm。SDP SHA256 一致，VLC 9404 H264 1080p60、AAC 44100 Hz 双声道，显示 905→1197→2409→2659，音频 754→963→1834→2013，丢图 7→9→10→10，丢音频 0。快照显示桌面和指定视频不同动作。提交 36310，无超期或阻塞，最大驻留 181.006 ms。板端 tcpdump 4081584/4081586 共 32952 视频包无跳号，最大帧 955 包跨 173.807 ms，未见 ≥20 ms 同帧间隔。采样 4081583，PAUSE 1193、qdisc 1486、SndbufErrors 1580 未增。本机 dumpcap 33476 接收约 66.97 s，视频 29521、音频 2885，均无序号缺失。4019 个视频帧末标记与音频时间戳首尾跨度分别 66.966667、66.966349 s。帧末标记、音频到达间隔超过 100 ms 分别 10、9 次，最大 203.545、189.974 ms。两个时间基的增量接近，不能证明播放同步或确定丢图原因。HDMI-1 切换后 QUERY_DV_TIMINGS native=22 自退 1，视频释放、PCM closed，恢复 auto 1080p。

### 112　记录 Windows MPEG-TS/UDP 转 H264 1080p60 CBR 8Mbps AAC CBR 128kbps 裸 RTP 100Mbps 预检失败

```sh
D:/Wireshark/dumpcap.exe -i "\Device\NPF_Loopback" -s 48 -f "src host 127.0.0.1 and (udp dst port 45386 or udp dst port 45388)" -a duration:152 -a filesize:8192 -w D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win112.pcapng -q
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win-hdmi-reg --input-type mpegts-udp --input udp://127.0.0.1:45384 --open-timeout-ms 30000 --read-timeout-ms 35000 --analyze-duration-us 5000000 --probe-size 5000000 --mpegts-max-pcr-gap-ms 100 --egress-capacity-bps 100000000 --output-layout separate --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 45386 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win112.sdp --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 *> D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win112.log
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -vf scale=1920:1080,fps=60 -c:v libx264 -preset ultrafast -b:v 8M -maxrate 8M -bufsize 8M -g 60 -bf 0 -c:a aac -ar 44100 -ac 2 -b:a 128k -pcr_period 20 -f mpegts udp://127.0.0.1:45384?pkt_size=1316
```

2026-12-16，a639d256，Windows VS2026 Release 全量构建成功。CLI 17:15:36 预检 InvalidArgument，maximumGap 683477468 ns ≥ preroll 500000000 ns。未生成 SDP，未启动 VLC，无输出及稳态指标。CLI、FFmpeg、dumpcap 会话 39165、22394、29968 已结束，未取得系统 PID。

### 113　复测 Windows MPEG-TS/UDP 转 H264 1080p60 CBR 8Mbps AAC CBR 128kbps 裸 RTP 百兆启动与断源

```sh
D:/Wireshark/dumpcap.exe -i "\Device\NPF_Loopback" -s 48 -f "src host 127.0.0.1 and (udp dst port 45386 or udp dst port 45388)" -a duration:152 -a filesize:8192 -w D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win113.pcapng -q
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win-hdmi-reg --input-type mpegts-udp --input udp://127.0.0.1:45384 --open-timeout-ms 30000 --read-timeout-ms 35000 --analyze-duration-us 5000000 --probe-size 5000000 --mpegts-max-pcr-gap-ms 100 --egress-capacity-bps 100000000 --output-layout separate --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 45386 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win113.sdp --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 *> D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win113.log
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -vf scale=1920:1080,fps=60 -c:v libx264 -preset ultrafast -b:v 8M -maxrate 8M -bufsize 8M -g 60 -bf 0 -c:a aac -ar 44100 -ac 2 -b:a 128k -pcr_period 20 -f mpegts udp://127.0.0.1:45384?pkt_size=1316
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win113- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win113.sdp
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win113.pcapng -d udp.port==45386,rtp -d udp.port==45388,rtp -q -z rtp,streams
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win113.pcapng -d udp.port==45386,rtp -d udp.port==45388,rtp -Y "udp.dstport==45388 || rtp.marker==1" -T fields -e frame.time_relative -e udp.dstport -e rtp.timestamp
```

2026-12-16，3837bc4d，Windows VS2026 Release 全量构建成功。同日将本机 c1911525 至 3837bc4d 源码差异同步到 .229 /home/tang/MediaTranscode，修复发送驻留影响启动间隔后 mtenv on、ffenv on（/home/tang/ffmpeg-rkmpp-bfe755c0），8 核复用 out/build/rk-release 构建 media_transcode_realtime_video_cli 成功。Windows CLI 31560 通过第 112 轮失败的预检。FFmpeg 12492 连续 120 s 退出 0。VLC 38476 识别 1080p60、44100 Hz 双声道，四张抓图动作不同，显示 570→1790→3418→5277，丢图保持 5，播放音频 516→1391→2560→3894，丢音频 0。dumpcap 37116 抓取无丢弃，视频 72791、音频 5075 均零跳号，帧末与音频时间戳跨度 117.816656/117.818027 s，最大到达间隔 36.001/37.476 ms。20 次相位 20409 ns、频偏 0 ppm。平均整机 CPU 占比 1.064%，工作集 229281792→232001536 B，队列 61→55→62→0，峰值 370，stalledIntervals=6，图负载归零。提交 77943，阻塞、过期、超期和 droppedBuffers 均 0。断源后 CLI 自退 1，MPEG-TS av_read_frame lost its input source: I/O error (native=-5)。仅证明 Windows 回环，不代替板端同步验收。

### 114　记录 HDMI 1080p60 转 H264 CBR 8Mbps AAC CBR 128kbps 裸 RTP 的 VLC 声画偏差及 DTS 乱序

```sh
runuser -u firefly -- env XDG_RUNTIME_DIR=/run/user/1000 timeout 150 paplay --raw --rate=44100 --channels=2 /dev/zero & sil=$!; echo $sil; sleep 1; pstree -p $sil
v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win114- --snapshot-format=jpg --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win114.ts}}" file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win114.sdp
runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 ffplay -hide_banner -loglevel warning -nostats -autoexit -fs -f lavfi "color=black:s=1920x1080:r=60:d=14,drawbox=x=640:y=220:w=640:h=640:color=white:t=fill:enable='lt(mod(t+1,2),0.15)'[out0];aevalsrc='0.08*sin(2*PI*880*t)*lt(mod(t+1,2),0.15)':s=44100:d=14[out1]" & p=$!; echo $p; sleep 1; pgrep -P $p; wait $p; echo rc=$?
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
if [ "$(ps -p 193122 -o comm=)" = paplay ] && [ "$(ps -p 193122 -o ppid= | tr -d " ")" = 193121 ]; then kill -TERM 193122; fi; wait 193117; ps -p 193117,193121,193122
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -i D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win114.ts -vf "crop=320:320,blackdetect=d=0.3:pix_th=0.1" -af "silencedetect=n=-42dB:d=0.3" -f null -
runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi; sleep 5; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi auto; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -E "HDMI-1 connected|output_hdmi_dvi"
```

2026-12-16，3837bc4d，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。正式 CLI 4144723，runuser/timeout/paplay 193117/193121/193122，接收器音频 0→1，44100 Hz。VLC 39180 校验 SDP 后播放，duplicate 统计全零、无快照，pl_stop 后离线读取 31.12 s TS。runuser/FFplay 195098/195102 返回 0，libGL rockchip 驱动及 EOF 时间戳警告。FFmpeg 返回 0 但 DTS 乱序和非单调，七组白块减短音起点（ms）为 -153.128、-74.286、-126.048、-107.561、-91.136、-130.345、-107.726。该值包含 VLC 重封装，尚不能定位偏差，未通过同步验收。73.001 s 采集 4379 帧无跳号，占用峰值 1/4，单核平均 54.31%，RSS 29956→30220 KiB，队列 49→48→0 峰值 351，58 次相位 22676 ns、0 ppm。发送 22332 数据报，零超期和阻塞，最大驻留 58.905 ms。停止 paplay 后仍有音频，切换 HDMI-1 后 QUERY_DV_TIMINGS native=22 自退 1，video11 空闲、PCM closed，恢复 auto 1080p60、audio_present=0。

### 115　核对 HDMI 1080p60 转 H264 CBR 8Mbps AAC CBR 128kbps 裸 RTP 的双轨 RTCP 标记时间

```sh
runuser -u firefly -- env XDG_RUNTIME_DIR=/run/user/1000 timeout 150 paplay --raw --rate=44100 --channels=2 /dev/zero & sil=$!; echo $sil; sleep 1; pstree -p $sil
v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done; if [ "$(cat /sys/class/hdmirx/hdmirx/audio_present)" = 1 ]; then d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"; fi
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win115- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win115.sdp
D:/Wireshark/dumpcap.exe -i "\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}" -s 80 -f "src host 192.168.130.229 and (udp dst portrange 45386-45389)" -a duration:48 -a filesize:5120 -w D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win115.pcapng -q
runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 ffplay -hide_banner -loglevel warning -nostats -autoexit -fs -f lavfi "color=black:s=1920x1080:r=60:d=14,drawbox=x=640:y=220:w=640:h=640:color=white:t=fill:enable='lt(mod(t+1,2),0.15)'[out0];aevalsrc='0.08*sin(2*PI*880*t)*lt(mod(t+1,2),0.15)':s=44100:d=14[out1]" & p=$!; echo $p; sleep 1; pgrep -P $p; wait $p; echo rc=$?
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
if [ "$(ps -p 204569 -o comm=)" = paplay ] && [ "$(ps -p 204569 -o ppid= | tr -d " ")" = 204568 ]; then kill -TERM 204569; fi; wait 204564; ps -p 204564,204568,204569; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi; sleep 5; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi auto; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -E "HDMI-1 connected|output_hdmi_dvi"
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win115.pcapng -d udp.port==45386,rtp -d udp.port==45388,rtp -d udp.port==45387,rtcp -d udp.port==45389,rtcp -T fields -e frame.time_relative -e udp.dstport -e rtp.timestamp -e udp.length -e rtp.seq -e rtcp.timestamp.ntp.msw -e rtcp.timestamp.ntp.lsw -e rtcp.timestamp.rtp
```

2026-12-16，3837bc4d，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。CLI 4154243，1080p60、44100 Hz 有音频，52.067 s 采集 3125 帧无跳号，缓冲峰值 1/4。runuser/timeout/paplay 204564/204568/204569，runuser/FFplay 207022/207026 返回 0，有 libGL 及 EOF 时戳警告。VLC 15492 快照黑场后返回桌面，显示 576→760→1734、丢图 18→18→20，播放音频 588→719→1420、丢音频保持 1。CLI 单核平均 57.03%，RSS 29980→30244 KiB，队列 51→49→0 峰值 347，42 次相位 1 ns、0 ppm。提交 15024，零超期和阻塞。切换后失锁 native=37 自退 1，video11 空闲、PCM closed，恢复 auto 1080p。dumpcap 38764 抓取 9800 包无丢弃，视频 8166、音频 1616 无跳号，各 9 个 SR。按 RFC 3550 §6.4.1 用 SR 的 NTP 加 RTP 差值除以轨道时钟频率，首包跨报告映射差小于 0.02 ms。以 NTP 秒 4006402244 为原点，16 至 28 秒每两秒标记前 0.3 秒起，同时间戳累计 UDP 长度首次超过 100 B（黑场 90、静音 27），视频减音频估算 -47.7、-94.6、-124.9、-88.5、-85.4、-82.3、-102.4 ms。包长仅供诊断，未解码，无法定责，未通过同步验收。

### 116　同场对照 HDMI 1080p60 转 H264 CBR 8Mbps AAC CBR 128kbps 裸 RTP 的采集与发送时戳

```sh
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"
cat >"$d/m.cpp" <<'EOF'
#include "internal/graph/runtime/capture/V4l2VideoFrameAdapter.h"
#include "internal/graph/runtime/buffer/FFmpegFrameBuffer.h"
#include <cstdio>
using namespace media::ffmpeg::graph;
using V=std::unique_ptr<V4l2CapturedFrame>;
using R=media::Result<media::ffmpeg::FramePtr>;
extern "C" R __real__ZN5media6ffmpeg5graph24wrapV4l2PackedVideoFrameESt10unique_ptrINS1_17V4l2CapturedFrameESt14default_deleteIS3_EE(V);
extern "C" R __wrap__ZN5media6ffmpeg5graph24wrapV4l2PackedVideoFrameESt10unique_ptrINS1_17V4l2CapturedFrameESt14default_deleteIS3_EE(V c){
 auto r=__real__ZN5media6ffmpeg5graph24wrapV4l2PackedVideoFrameESt10unique_ptrINS1_17V4l2CapturedFrameESt14default_deleteIS3_EE(std::move(c));
 if(r&&r.value()->format==AV_PIX_FMT_BGR24){
 auto f=r.value().get(); auto p=f->data[0]+f->height/2*f->linesize[0]+3*(f->width/2);
 static bool last=false; bool w=p[0]>220&&p[1]>220&&p[2]>220;
 if(w&&!last)fprintf(stderr,"MARKV %ld\n",long(f->pts)); last=w;}
 return r;}
extern "C" media::Status __real__ZN5media6ffmpeg5graph17FFmpegFrameBuffer16bindCaptureClockEm(FFmpegFrameBuffer*,uint64_t);
extern "C" media::Status __wrap__ZN5media6ffmpeg5graph17FFmpegFrameBuffer16bindCaptureClockEm(FFmpegFrameBuffer*b,uint64_t g){
 auto r=__real__ZN5media6ffmpeg5graph17FFmpegFrameBuffer16bindCaptureClockEm(b,g);auto f=b->frame();
 if(r&&f&&f->nb_samples&&f->format==AV_SAMPLE_FMT_S16){
 static long last=0;
 for(int i=0;i<f->nb_samples;i++)if(abs(((int16_t*)f->data[0])[i*f->ch_layout.nb_channels])>260){
 long t=av_rescale_q(f->pts,f->time_base,AV_TIME_BASE_Q)+av_rescale(i,1000000,f->sample_rate);
 if(t-last>300000)fprintf(stderr,"MARKA %ld\n",t); last=t;}}
 return r;}
EOF
(cd out/build/rk-release && g++ -std=gnu++20 -O3 -DNDEBUG -I../../../src -I../../../include -I../../../3rds/include -I/home/tang/ffmpeg-rkmpp-bfe755c0/include "$d/m.cpp" CMakeFiles/media_transcode_realtime_video_cli.dir/tools/realtime_video_cli/*.o -Wl,--wrap=_ZN5media6ffmpeg5graph24wrapV4l2PackedVideoFrameESt10unique_ptrINS1_17V4l2CapturedFrameESt14default_deleteIS3_EE,--wrap=_ZN5media6ffmpeg5graph17FFmpegFrameBuffer16bindCaptureClockEm libmedia_transcode_realtime_application.a libmedia_transcode_core.a /usr/lib/aarch64-linux-gnu/libasound.so.2 /usr/local/lib/aarch64-linux-gnu/librga.so /home/tang/ffmpeg-rkmpp-bfe755c0/lib/lib{avfilter,avcodec,avformat,avutil,swscale,swresample}.so -lpthread -ldl -o "$d/observe"); echo build=$?; ls -l "$d"
"$d/observe" --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win116- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win116.sdp
timeout 23 tcpdump -i eth0 -s 0 -c 11000 -w "$d/out.pcap" "dst host 192.168.96.122 and udp dst portrange 45386-45389" & cap=$!; echo $cap; sleep 1; pgrep -P $cap
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 ffplay -hide_banner -loglevel warning -nostats -autoexit -fs -f lavfi "color=black:s=1920x1080:r=60:d=14,drawbox=x=640:y=220:w=640:h=640:color=white:t=fill:enable='lt(mod(t+1,2),0.15)'[out0];aevalsrc='0.08*sin(2*PI*880*t)*lt(mod(t+1,2),0.15)':s=44100:d=14[out1]" & p=$!; echo $p; sleep 1; pgrep -P $p; wait $p; echo rc=$?
runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi; sleep 5; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi auto; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -E "HDMI-1 connected|output_hdmi_dvi"
python3 - "$d/out.pcap" <<'PY'
import struct,sys,subprocess
f=open(sys.argv[1],'rb');f.read(24)
tracks={96:{},97:{}};sr={96:[],97:[]};last={}
ends=set()
while h:=f.read(16):
 b=f.read(struct.unpack('<4I',h)[2]);port=int.from_bytes(b[36:38],'big');p=b[42:]
 if port in [45387,45389]:
  if p[1]==200:
   hi,lo,t=struct.unpack('!III',p[8:20]);sr[96+(port-45387)//2].append((hi+lo/2**32,t))
  continue
 k=p[1]&127;n,t=struct.unpack('!HI',p[2:8])
 if k in last and n!=(last[k]+1)%65536:print('gap',k,n)
 if k==96 and p[1]&128:ends.add(t)
 last[k]=n;tracks[k].setdefault(t,[]).append(p[12:])
def clock(k,t):
 u,r=sr[k][-1];return u+((t-r+2**31)%2**32-2**31)/(90000 if k==96 else 44100)
def decode(data,fmt,args):
 cmd=['ffmpeg','-xerror','-v','error','-f',fmt,'-i','pipe:0']+args.split()+['pipe:1']
 s=subprocess.Popen(cmd,stdin=subprocess.PIPE,stdout=subprocess.PIPE);print('PID',s.pid,cmd)
 out=s.communicate(data)[0];assert s.returncode==0;return out
import os
print("pid",os.getpid())
print('SR',sr[96][:1],sr[97][:1])
video=bytearray();vt=[];start=b'\0\0\0\1'
import base64,re
sdp=open(sys.argv[1].replace("out.pcap","output.sdp")).read()
params=re.search("sprop-parameter-sets=([^;\\s]+)",sdp)[1].split(",")
for t,ps in tracks[96].items():
 if t not in ends:print("incomplete",t, t==list(tracks[96])[-1]);continue
 if not video:
  if not any(p[0]&31==5 or (p[0]&31==28 and p[1]&159==133) for p in ps):continue
  for z in params:video+=start+base64.b64decode(z)
 for p in ps:
  if p[0]&31==28:
   if p[1]&128:video+=start+bytes([(p[0]&224)|(p[1]&31)])
   video+=p[2:]
  else:
   assert p[0]&31<24,p[:4];video+=start+p
 vt.append(clock(96,t))
y=decode(video,'h264','-vf crop=2:2,format=gray -fps_mode passthrough -f rawvideo')[::4]
print('frames',len(vt),len(y));assert len(vt)==len(y)
v=[vt[i] for i,x in enumerate(y) if x>220 and i and y[i-1]<=220]
audio=bytearray();at=[]
for t,ps in tracks[97].items():
 b=b''.join(ps);n=0
 while b[n]==255:n+=1
 size=n*255+b[n];assert size==len(b)-n-1
 l=size+7;audio+=bytes([255,241,80,128|(l>>11),(l>>3)&255,((l&7)<<5)|31,252])+b[n+1:];at.append(clock(97,t))
s=memoryview(decode(audio,'aac','-f s16le')).cast('h')[::2]
print('audio',len(s),len(at));assert len(s)==1024*len(at)
a=[];last=-20000
for i,x in enumerate(s):
 if abs(x)>260:
  if i-last>13230:a.append(at[i//1024]+(i%1024)/44100)
  last=i
print('video',v);print('audio',a);print('ms',[round(1000*(min(v,key=lambda z:abs(z-t))-t),3) for t in a])
PY
```

2026-12-16，3837bc4d，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。本机 3837bc4d 源码，.229 复用 /home/tang/MediaTranscode/out/build/rk-release 对象、/home/tang/ffmpeg-rkmpp-bfe755c0，临时链接 /dev/shm/hdmi.8iJPFB/observe 作同场对照，未替换正式 CLI。CLI 4176391 HDMI 1080p60、44100 Hz 双声道，53.901 s 采集 3235 帧无跳号，槽位峰值 1/4。单核平均 57.51%，RSS 30392→30656 KiB，队列 49→48→0 峰值 356，43 次相位与频偏均 0，提交 15702，零阻塞、超期。VLC 38804 显示 793→1021→2266，丢图保持 3，播放音频 689→853→1746，丢音频保持 1。快照见黑场、白块、桌面。runuser/FFplay 225896/225900 返回 0，有 libGL 与 EOF 时间戳警告。HDMI-1 切换后 QUERY_DV_TIMINGS native=22 自退 1，video11 空闲，PCM closed，恢复 auto 1080p。

timeout/tcpdump 4177652/4177654 捕获 4702 包，过滤器收到 4822，内核丢弃 0。离线 FFmpeg 4180706 未加载 SDP 参数集时无流。补入参数集后 4182150/4182197 用首个 SR 解码，末尾报 MB 错误。前两次内联 Python 未记录 PID。复核 4183201 只发现抓包最后时间戳 3106720472 缺帧尾。以下命令用末个 SR 映射，剔除该末帧后 FFmpeg 4183204/4183625 均返回 0，仍提示 mpp client 12 driver is not ready。1320 帧及 982 个 AAC 单元共 1005568 样本，首尾 SR 两次映射七组结果相差至多 0.001 ms。

| 视频减音频（ms） | 1 | 2 | 3 | 4 | 5 | 6 | 7 |
|---|---:|---:|---:|---:|---:|---:|---:|
| 采集 |55.345|88.701|88.722|55.416|72.105|38.791|55.479|
| 板端 RTP |39.074|72.408|72.407|39.074|55.741|22.408|39.074|
| 差值 |−16.271|−16.293|−16.315|−16.342|−16.364|−16.383|−16.405|

本轮发送端相对驱动帧末时间提前约一帧，按 DAG 输入时间修正见第 117 轮，未复现第 115 轮按包长估计的负偏差。两轮桌面音频状态不同，需要同条件复测。该观测版不替代正式验收。

### 117　HDMI 1080p60 转 H264 CBR 8Mbps AAC CBR 128kbps 裸 RTP 的时戳基准更正

2026-12-16 在 .229 复用第 116 轮相同源码、工具链、前缀、构建目录和链接命令，输出 /dev/shm/hdmi.ID9H1g/observe。另计视频帧序号，以 --wrap=avcodec_send_frame 和 --wrap=avcodec_receive_packet 在成功后记录媒体类型、PTS、时基、初始填充或包长。第 116 轮 CLI、FFplay、tcpdump、VLC 原命令复用，VLC 文件前缀及 SDP 改为 hdmi-win117。先执行第 115 轮 paplay 命令（241305/241309/241310）。会话中断，FFplay、抓包、VLC PID 与播放统计未取得，不能计为验收通过。

CLI 4190666 采集 895.308 s，53718 帧无跳号，槽位峰值 1/4，单核平均 56.93%，工作集 28172288→31408128 B，队列峰值 345、末值 0。690 次相位和频偏为零，提交 303592 数据报，无阻塞、超期。17:54:12 日志报 VIDIOC_QUERY_DV_TIMINGS native=22，未取得退出码。12 月 17 日复核进程已结束、video11 空闲、PCM closed。按第 116 轮末次解码命令复核（Python 3335806，FFmpeg 3335822/3335943），末帧不完整，解码 1320 帧、973 个 AAC 单元，有 mpp client 12 driver is not ready 提示。

第 116、117 轮 MARKV 均在 wrapV4l2PackedVideoFrame 返回时读取驱动帧末时间。RkHdmiCaptureAdapter.cpp 随后减去有效扫描时间，按 ((1080−1)×2200+1920−1)/148500000 得 15998 µs。第 117 轮首帧 MARKV 602469634386 µs，release PTS 602469618388 µs，差值吻合。视频编码器首个正式输入与输出均为 36148177/60 s。音频首输入 0、初始填充 1024、首输出 −1024/44100 s。

| 视频减音频（ms） | 1 | 2 | 3 | 4 | 5 | 6 | 7 |
|---|---:|---:|---:|---:|---:|---:|---:|
| DAG 输入 |−106.208|−139.522|−89.507|−106.156|−139.468|−122.778|−89.428|
| RTP 解码 |−106.458|−139.791|−89.791|−106.458|−139.791|−123.125|−89.791|
| 变化 |−0.250|−0.269|−0.284|−0.302|−0.323|−0.347|−0.363|

同法修正第 116 轮，变化为 −0.273 至 −0.407 ms。两次均无转码新增整帧偏移证据。第 117 轮视频提前在 DAG 输入已存在，尚未区分桌面播放与接收器授时，不能据此在编码或网络层加固定补偿。

### 118　记录 HDMI 1080p60 转 H264 CBR 8Mbps AAC CBR 128kbps MPEG-TS/RTP 终端挂起后的启动超时

```sh
runuser -u firefly -- mktemp --suffix=.mp4 /dev/shm/hdmi.XXXXXX
scp -3 -o ConnectTimeout=10 -o ConnectionAttempts=1 -P 10022 root@192.168.130.175:/home/tang/Video_weapon_skin_shuishanhunyu.mp4 root@192.168.130.174:/dev/shm/hdmi.PBb2ze.mp4
date +%s.%N; tc -s qdisc show dev eth0 | grep dropped; grep ^Udp: /proc/net/snmp | tail -1
v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win118- --snapshot-format=jpg rtp://@:45386
D:/Wireshark/dumpcap.exe -i "\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}" -s 80 -f "src host 192.168.130.229 and udp dst port 45386" -a duration:62 -a filesize:4096 -w D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win118.pcapng -q
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; timeout 62 tcpdump -i eth0 -s 80 -c 40000 -w "$d/out.pcap" "dst host 192.168.96.122 and udp dst port 45386" & cap=$!; echo $cap; sleep 1; pgrep -P $cap; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"
fg %2
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /dev/shm/hdmi.PBb2ze.mp4 & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv
runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi; sleep 5; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi auto; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -E "HDMI-1 connected|output_hdmi_dvi"
python3 -c 'import struct,sys; f=open(sys.argv[1],"rb"); f.read(24); a=[int.from_bytes(f.read(struct.unpack("<IIII",h)[2])[44:46],"big") for h in iter(lambda:f.read(16),b"")]; print(len(a),a[:1],a[-1:],sum((y-x)%65536!=1 for x,y in zip(a,a[1:])))' "$d/out.pcap"
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win118.pcapng -d udp.port==45386,rtp -q -z rtp,streams
if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-580; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"; grep 'final runtime report' "$d/cli.log" | grep -oEi '[a-z]*workingset[a-z]*=[0-9]+'
```

2026-12-17，3837bc4d，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。CLI 3347455 被 SSH 后台作业控制挂起，前台恢复。runuser/mpv 4177492/4177496 返回 0。VLC 31468 显示指定视频两帧不同动作，PID 257 H264 1080p60、258 ADTS 44100 Hz 双声道。板端 timeout/tcpdump 3347447/3347449 采样 21498 包，本机 dumpcap 6364 采样 38.422 s 21845 包，均无跳号。qdisc 1486、SndbufErrors 1580 未增。采集跨度 60.850 s 含挂起，2339 帧、槽位峰值 1/4，40 次相位 22676 ns、0 ppm，队列峰值 242 末值 0，发送 21857 无阻塞超期。最终 NotInitialized: realtime runtime produced no encoded output before startup deadline，cpuSamples=0，工作集 28233728 B 无有效趋势。wait 127 非 CLI 退出码。video11 空闲、PCM closed，恢复 auto 1080p，未通过。

### 119　复测 HDMI 1080p60 转 H264 CBR 8Mbps AAC CBR 128kbps MPEG-TS/RTP 启动与画面变化

```sh
runuser -u firefly -- mktemp --suffix=.mp4 /dev/shm/hdmi.XXXXXX
scp -3 -o ConnectTimeout=10 -o ConnectionAttempts=1 -P 10022 root@192.168.130.175:/home/tang/Video_weapon_skin_shuishanhunyu.mp4 root@192.168.130.174:/dev/shm/hdmi.t87ljM.mp4
date +%s.%N; tc -s qdisc show dev eth0 | grep dropped; grep ^Udp: /proc/net/snmp | tail -1
runuser -u firefly -- env XDG_RUNTIME_DIR=/run/user/1000 timeout 150 paplay --raw --rate=44100 --channels=2 /dev/zero & sil=$!; echo $sil; sleep 1; pstree -p $sil
v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win119- --snapshot-format=jpg rtp://@:45386
D:/Wireshark/dumpcap.exe -i "\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}" -s 80 -f "src host 192.168.130.229 and udp dst port 45386" -a duration:62 -a filesize:4096 -w D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win119.pcapng -q
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; timeout 62 tcpdump -i eth0 -s 80 -c 40000 -w "$d/out.pcap" "dst host 192.168.96.122 and udp dst port 45386" & cap=$!; echo $cap; sleep 1; pgrep -P $cap; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --no-terminal /dev/shm/hdmi.t87ljM.mp4 & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x mpv
if [ "$(ps -p 4194077 -o ppid= | xargs)" = 4194076 ] && [ "$(cat /proc/4194077/comm)" = paplay ]; then kill -TERM 4194077; fi; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi; sleep 5; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi auto; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -E "HDMI-1 connected|output_hdmi_dvi"
python3 -c 'import struct,sys; f=open(sys.argv[1],"rb"); f.read(24); a=[int.from_bytes(f.read(struct.unpack("<IIII",h)[2])[44:46],"big") for h in iter(lambda:f.read(16),b"")]; print(len(a),a[:1],a[-1:],sum((y-x)%65536!=1 for x,y in zip(a,a[1:])))' "$d/out.pcap"
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win119.pcapng -d udp.port==45386,rtp -q -z rtp,streams
if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-580; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"; grep 'final runtime report' "$d/cli.log" | grep -oEi '[a-z]*workingset[a-z]*=[0-9]+'
```

2026-12-17，3837bc4d，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。静音 PCM 4194072/4194076/4194077，audio_present 0→1，44100 Hz。CLI 3364823 重定向 stdin 后无挂起。mpv 3698/3702 返回 0。VLC 6648 识别 H264 1080p60、ADTS 44100 Hz 双声道。两次原生快照间隔 4.696 s，缩略图相似，每隔 8 像素采样 32400 点，绿通道变化超过 20 的点为 0，未确认动态播放。板端 3364601/3364603 采样 26189 包，本机 15612 采样 47.09 s 25289 包，各自无跳号。qdisc 1486、SndbufErrors 1580 未增。49.067 s 采集 2945 帧无跳号，峰值 1/4，单核平均 65.98%，RSS 29784→29784 KiB，工作集峰值 32804864 B，队列 50→49→0 峰值 249。50 次相位 22676 ns、频偏 0 ppm，提交 26202，零超期、阻塞。退出 1，QUERY_DV_TIMINGS native=22，video11 空闲，PCM closed，HDMI-1 恢复 auto 1080p。

### 120　验证 HDMI 1080p60 转 H264 CBR 8Mbps AAC CBR 128kbps MPEG-TS/RTP 至 VLC 动态画面与双轨解码

```sh
date +%s.%N; tc -s qdisc show dev eth0 | grep dropped; grep ^Udp: /proc/net/snmp | tail -1
runuser -u firefly -- env XDG_RUNTIME_DIR=/run/user/1000 timeout 150 paplay --raw --rate=44100 --channels=2 /dev/zero & sil=$!; echo $sil; sleep 1; pstree -p $sil
v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win120- --snapshot-format=jpg rtp://@:45386
D:/Wireshark/dumpcap.exe -i "\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}" -s 80 -f "src host 192.168.130.229 and udp dst port 45386" -a duration:62 -a filesize:4096 -w D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win120.pcapng -q
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; timeout 62 tcpdump -i eth0 -s 80 -c 40000 -w "$d/out.pcap" "dst host 192.168.96.122 and udp dst port 45386" & cap=$!; echo $cap; sleep 1; pgrep -P $cap; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 ffplay -hide_banner -loglevel warning -nostats -autoexit -fs -f lavfi "color=black:s=1920x1080:r=60:d=32[bg];color=white:s=160x900:r=60:d=32[bar];[bg][bar]overlay=x='mod(t*200,1760)':y=90[out0];aevalsrc='0.08*sin(2*PI*880*t)*lt(mod(t+1,2),0.15)':s=44100:d=32[out1]" & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x ffplay
if [ "$(ps -p 14518 -o ppid= | xargs)" = 14517 ] && [ "$(cat /proc/14518/comm)" = paplay ]; then kill -TERM 14518; fi; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi; sleep 5; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi auto; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -E "HDMI-1 connected|output_hdmi_dvi"
python3 -c 'import struct,sys; f=open(sys.argv[1],"rb"); f.read(24); a=[int.from_bytes(f.read(struct.unpack("<IIII",h)[2])[44:46],"big") for h in iter(lambda:f.read(16),b"")]; print(len(a),a[:1],a[-1:],sum((y-x)%65536!=1 for x,y in zip(a,a[1:])))' "$d/out.pcap"
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win120.pcapng -d udp.port==45386,rtp -q -z rtp,streams
if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-580; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"; grep 'final runtime report' "$d/cli.log" | grep -oEi '[a-z]*workingset[a-z]*=[0-9]+'
```

2026-12-17，3837bc4d，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。静音 PCM 14510/14517/14518，接收器 1080p60、audio_present=1、44100 Hz。CLI 3376436 采集 66.467 s 共 3989 帧无跳号，槽位峰值 1/4。FFplay 17484/17488 返回 0，libGL、色彩转换加速及 EOF 时戳警告。VLC 34380 识别 PID 257 H264 1080p60、258 ADTS 44100 Hz 双声道，三张快照白条由左至中至右。板端 3376426/3376428 采样 16614 包，本机 34112 采样 61.749 s 共 16846 包，各自无跳号，qdisc 1486、SndbufErrors 1580 未增。单核平均 62.80%，RSS 3/20/57 s 均 30184 KiB，队列 49→51→53→0 峰值 230。67 次相位与频偏均零，提交 18815 无超期和阻塞。切换 HDMI-1 后 QUERY_DV_TIMINGS native=22 自退 1，video11 空闲、PCM closed，恢复 auto 1080p。确认动态画面与双轨解码，未测扬声器同步，不替代第 119 轮指定视频。

### 121　定位 HDMI 1080p60 转 H264 CBR 8Mbps AAC CBR 128kbps MPEG-TS/RTP 的桌面 mpv 丢帧

```sh
runuser -u firefly -- mktemp --suffix=.mp4 /dev/shm/hdmi.XXXXXX
scp -3 -o ConnectTimeout=10 -o ConnectionAttempts=1 -P 10022 root@192.168.130.175:/home/tang/Video_weapon_skin_shuishanhunyu.mp4 root@192.168.130.174:/dev/shm/hdmi.MBK8A9.mp4
date +%s.%N; tc -s qdisc show dev eth0 | grep dropped; grep ^Udp: /proc/net/snmp | tail -1
v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win121- --snapshot-format=jpg rtp://@:45386
D:/Wireshark/dumpcap.exe -i "\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}" -s 80 -f "src host 192.168.130.229 and udp dst port 45386" -a duration:62 -a filesize:4096 -w D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win121.pcapng -q
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; timeout 62 tcpdump -i eth0 -s 80 -c 40000 -w "$d/out.pcap" "dst host 192.168.96.122 and udp dst port 45386" & cap=$!; echo $cap; sleep 1; pgrep -P $cap; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=x11 --no-input-terminal --term-status-msg='time=${time-pos} dropped=${frame-drop-count}' /dev/shm/hdmi.MBK8A9.mp4 2>&1 | tr '\r' '\n' | awk '/time=/{if(++i%50==1)print}' & p=$!; echo $p; jobs -l; sleep 2; pgrep -a -x mpv; wait $p; echo rc=$?; date +%s; pgrep -x mpv
runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi; sleep 5; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi auto; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -E "HDMI-1 connected|output_hdmi_dvi"
python3 -c 'import struct,sys; f=open(sys.argv[1],"rb"); f.read(24); a=[int.from_bytes(f.read(struct.unpack("<IIII",h)[2])[44:46],"big") for h in iter(lambda:f.read(16),b"")]; print(len(a),a[:1],a[-1:],sum((y-x)%65536!=1 for x,y in zip(a,a[1:])))' "$d/out.pcap"
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win121.pcapng -d udp.port==45386,rtp -q -z rtp,streams
if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-580; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"; grep 'final runtime report' "$d/cli.log" | grep -oEi '[a-z]*workingset[a-z]*=[0-9]+'
ffprobe -v error -show_entries stream=codec_name,width,height,r_frame_rate,duration,nb_frames /dev/shm/hdmi.MBK8A9.mp4
```

2026-12-17，3837bc4d，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。源文件 H264 2560×1440 60 fps、AAC，6.567 s 共 394 帧。runuser/tr/awk 34400/34401/34402，mpv 34406，管道返回 0。源端 time-pos 0→5 s，frame-drop-count 0→49→99→148→197→247。VLC 15352 识别 H264 1080p60、ADTS 44100 Hz 双声道，快照为桌面及两处不同视频动作。CLI 3387944 采集 45.567 s 共 2735 帧无跳号，槽位峰值 1/4，单核平均 67.29%，工作集 27930624→33087488 B 峰值 33189888，队列 49→50→0 峰值 256。47 次相位 22676 ns、频偏 0 ppm。发送 24376，无阻塞超期。板端 3387938/3387940、本机 33620 各 24363 包无跳号，qdisc 1486、SndbufErrors 1580 未增。QUERY_DV_TIMINGS native=22 自退 1，video11 空闲，PCM closed，恢复 auto 1080p。源端丢帧，不能确认流畅播放。

### 122　记录 XVideo 桌面 HDMI 1080p60 转 H264 CBR 8Mbps AAC CBR 128kbps MPEG-TS/RTP 播放对照

```sh
runuser -u firefly -- mktemp --suffix=.mp4 /dev/shm/hdmi.XXXXXX
scp -3 -o ConnectTimeout=10 -o ConnectionAttempts=1 -P 10022 root@192.168.130.175:/home/tang/Video_weapon_skin_shuishanhunyu.mp4 root@192.168.130.174:/dev/shm/hdmi.qKpNGr.mp4
date +%s.%N; tc -s qdisc show dev eth0 | grep dropped; grep ^Udp: /proc/net/snmp | tail -1
runuser -u firefly -- env XDG_RUNTIME_DIR=/run/user/1000 timeout 150 paplay --raw --rate=44100 --channels=2 /dev/zero & sil=$!; echo $sil; sleep 1; pstree -p $sil
v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win122- --snapshot-format=jpg rtp://@:45386
D:/Wireshark/dumpcap.exe -i "\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}" -s 80 -f "src host 192.168.130.229 and udp dst port 45386" -a duration:62 -a filesize:4096 -w D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win122.pcapng -q
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; timeout 62 tcpdump -i eth0 -s 80 -c 40000 -w "$d/out.pcap" "dst host 192.168.96.122 and udp dst port 45386" & cap=$!; echo $cap; sleep 1; pgrep -P $cap; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-config --no-resume-playback --fullscreen --vo=xv --no-input-terminal --term-status-msg='time=${time-pos} dropped=${frame-drop-count}' /dev/shm/hdmi.qKpNGr.mp4 2>&1 | tr '\r' '\n' | awk '/time=/{if(++i%50==1)print}' & p=$!; echo $p; jobs -l; sleep 2; pgrep -a -x mpv; wait $p; echo rc=$?; date +%s; pgrep -x mpv
if [ "$(ps -p 49910 -o ppid= | xargs)" = 49909 ] && [ "$(cat /proc/49910/comm)" = paplay ]; then kill -TERM 49910; fi; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi; sleep 5; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi auto; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -E "HDMI-1 connected|output_hdmi_dvi"
python3 -c 'import struct,sys; f=open(sys.argv[1],"rb"); f.read(24); a=[int.from_bytes(f.read(struct.unpack("<IIII",h)[2])[44:46],"big") for h in iter(lambda:f.read(16),b"")]; print(len(a),a[:1],a[-1:],sum((y-x)%65536!=1 for x,y in zip(a,a[1:])))' "$d/out.pcap"
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win122.pcapng -d udp.port==45386,rtp -q -z rtp,streams
if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-580; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"; grep 'final runtime report' "$d/cli.log" | grep -oEi '[a-z]*workingset[a-z]*=[0-9]+'
```

2026-12-17，3837bc4d，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。静音 PCM 49905/49909/49910 后接收器 44100 Hz 有音频。runuser/tr/awk 53146/53147/53148，mpv 53153 使用 XVideo，管道返回 0，仅取得首个 time=0 dropped=0，无法判定源端是否改善。VLC 31092 双轨 H264 1080p60、ADTS 44100 Hz 双声道，前两帧近似，第三帧为不同动作。CLI 3399943 采集 49.700 s 共 2983 帧无跳号，槽位峰值 1/4，单核平均 67.58%，RSS 29752→32348 KiB，队列 50→50→0 峰值 252。51 次相位和频偏均 0。发送 26272 无阻塞超期。板端 3399939/3399941 采样 26258 包，本机 22800 采样 25998 包，各自无跳号，qdisc 1486、SndbufErrors 1580 未增。QUERY_DV_TIMINGS native=22 自退 1，video11 空闲，PCM closed，恢复 auto 1080p。

### 123　验证 HDMI 1080p60 无音频转 H264 CBR 8Mbps MPEG-TS/RTP 至 VLC 单轨动态播放

```sh
( xr() { runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi "$1"; }; trap 'xr auto' EXIT; xr force_dvi && sleep 180 ) & guard=$!; echo guard=$guard; sleep 5; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -m1 output_hdmi_dvi; pgrep -a -P "$guard"
v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done
date +%s.%N; tc -s qdisc show dev eth0 | grep dropped; grep ^Udp: /proc/net/snmp | tail -1
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win123- --snapshot-format=jpg rtp://@:45386
D:/Wireshark/dumpcap.exe -i "\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}" -s 80 -f "src host 192.168.130.229 and udp dst port 45386" -a duration:62 -a filesize:4096 -w D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win123.pcapng -q
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; timeout 62 tcpdump -i eth0 -s 80 -c 40000 -w "$d/out.pcap" "dst host 192.168.96.122 and udp dst port 45386" & cap=$!; echo $cap; sleep 1; pgrep -P $cap; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; cat "$d/output.sdp"
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 ffplay -hide_banner -loglevel warning -nostats -autoexit -fs -f lavfi "color=black:s=1920x1080:r=60:d=32[bg];color=white:s=160x900:r=60:d=32[bar];[bg][bar]overlay=x='mod(t*200,1760)':y=90" & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x ffplay
if [ "$(ps -p 64694 -o ppid= | xargs)" = "$guard" ] && [ "$(ps -p 64694 -o comm=)" = sleep ]; then kill -TERM 64694; fi; wait "$guard"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -E "HDMI-1 connected|output_hdmi_dvi"; ( xr() { runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi "$1"; }; trap 'xr auto' EXIT; xr force_dvi && sleep 180 ) & guard=$!; echo guard=$guard; sleep 5; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -m1 output_hdmi_dvi; pgrep -a -P "$guard" & q=$!; echo $q; sleep 1; pstree -p $q; wait $q
if [ "$(ps -p 73002 -o ppid= | xargs)" = "$guard" ] && [ "$(ps -p 73002 -o comm=)" = sleep ]; then kill -TERM 73002; fi; wait "$guard"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -E "HDMI-1 connected|output_hdmi_dvi"
python3 -c 'import struct,sys; f=open(sys.argv[1],"rb"); f.read(24); a=[int.from_bytes(f.read(struct.unpack("<IIII",h)[2])[44:46],"big") for h in iter(lambda:f.read(16),b"")]; print(len(a),a[:1],a[-1:],sum((y-x)%65536!=1 for x,y in zip(a,a[1:])))' "$d/out.pcap"
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win123.pcapng -d udp.port==45386,rtp -q -z rtp,streams
if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-580; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"; grep 'final runtime report' "$d/cli.log" | grep -oEi '[a-z]*workingset[a-z]*=[0-9]+'
```

2026-12-17，3837bc4d，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。HDMI-1 force_dvi 64685/64694，接收器 audio_present=0。CLI 3409840 保留音频参数，VLC 13936 仅 PID 257 H264 1080p60，三张快照从桌面到白条向右移动。FFplay 69328/69332 返回 0，libGL、色彩转换加速和 EOF 时间戳警告。72.367 s 共 4341 帧无跳号，槽位峰值 1/4，单核平均 30.80%，RSS 24232→25020→25020 KiB，队列采样均 0 峰值 33，无音轨不计漂移。发送 18785 无超期阻塞，板端 3409672/3409679 采样 14082 包，本机 5396 采样 60.593 s 共 14087 包，均无跳号，qdisc 1486、SndbufErrors 1580 未增。恢复命令误重复 force_dvi（72974/73002，pgrep 74084），已停止并确认 auto 1080p。CLI QUERY_DV_TIMINGS native=22 自退 1，workerErrors=4，video11 空闲、PCM closed。只确认纯视频播放及切换退出，未单独验证音频重现。

### 124　验证 HDMI 1080p60 转 H264 CBR 8Mbps AAC CBR 128kbps MPEG-TS/UDP 至 VLC 双轨动态播放

```sh
runuser -u firefly -- env XDG_RUNTIME_DIR=/run/user/1000 timeout 150 paplay --raw --rate=44100 --channels=2 /dev/zero & sil=$!; echo $sil; sleep 1; pstree -p $sil
v4l2-ctl -d /dev/video11 --query-dv-timings | head -7; for f in /sys/class/hdmirx/*/audio*; do echo "$f=$(cat "$f")"; done
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win124- --snapshot-format=jpg udp://@:45386
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 ffplay -hide_banner -loglevel warning -nostats -autoexit -fs -f lavfi "color=black:s=1920x1080:r=60:d=32[bg];color=white:s=160x900:r=60:d=32[bar];[bg][bar]overlay=x='mod(t*200,1760)':y=90[out0];aevalsrc='0.08*sin(2*PI*880*t)*lt(mod(t+1,2),0.15)':s=44100:d=32[out1]" & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x ffplay
if [ "$(ps -p 85232 -o ppid= | xargs)" = 85230 ] && [ "$(cat /proc/85232/comm)" = paplay ]; then kill -TERM 85232; fi; wait 85226; ps -p 85226,85230,85232
runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi; sleep 5; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --output HDMI-1 --set output_hdmi_dvi auto; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 xrandr --prop | grep -E "HDMI-1 connected|output_hdmi_dvi"
if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; ps -p "$p"; grep -E 'runtime failed|HDMI capture dequeued|scheduled_datagram_sender stage=finished|final runtime report' "$d/cli.log" | cut -c1-580; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | tail -4; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status; ls "$d"; grep 'final runtime report' "$d/cli.log" | grep -oEi '[a-z]*workingset[a-z]*=[0-9]+'
```

2026-12-17，3837bc4d，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。PCM 85226/85230/85232 唤醒后 audio_present=1、44100 Hz。FFplay 87135/87143 返回 0，有 libGL、颜色转换加速及 EOF 时戳警告。正式 CLI 3422500 采集 96.668 s、5801 帧无跳号，槽位峰值 1/4。VLC 19240 识别 PID 257 H264 1080p60 和 258 ADTS 44100 Hz 双声道，快照白条移动后恢复桌面。显示 1665→1908→3572，丢图保持 22，播放音频 1264→1439→2633，丢音频 0。单核平均 60.79%，RSS 29840→30104→30368 KiB，队列 50→48→57→49→0 峰值 231，97 次相位和频偏均零。发送 31477，无阻塞超期。停止 PCM 后桌面音频设备均 SUSPENDED，接收器仍报告有音频。切换 HDMI-1 后 QUERY_DV_TIMINGS native=22 自退 1，video11 空闲、PCM closed，恢复 auto 1080p。不能据此验证仅音频消失。

### 125　诊断 HDMI 1080p60 转 H264 CBR 8Mbps UDP 回环末帧归还与停止竞争

```sh
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"
cat >"$d/f.cpp" <<'EOF'
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <cstdio>
#include <cerrno>
#include <csignal>
#include <unistd.h>
extern "C" int __real_ioctl(int,unsigned long,...);
extern "C" int __wrap_ioctl(int fd,unsigned long op,void *arg){
 static int count;
 if(op==VIDIOC_QBUF && ++count==604){
  fprintf(stderr,"INJECT QBUF EIO count=%d\n",count);
  kill(getpid(),SIGINT);usleep(200000);errno=EIO;return -1;
 }
 int r=__real_ioctl(fd,op,arg);
 if(op==VIDIOC_STREAMOFF)fprintf(stderr,"STREAMOFF rc=%d\n",r);
 return r;
}
EOF
(cd out/build/rk-release && g++ -std=gnu++20 -O3 -DNDEBUG "$d/f.cpp" CMakeFiles/media_transcode_realtime_video_cli.dir/tools/realtime_video_cli/*.o -Wl,--wrap=ioctl libmedia_transcode_realtime_application.a libmedia_transcode_core.a /usr/lib/aarch64-linux-gnu/libasound.so.2 /usr/local/lib/aarch64-linux-gnu/librga.so /home/tang/ffmpeg-rkmpp-bfe755c0/lib/lib{avfilter,avcodec,avformat,avutil,swscale,swresample}.so -lpthread -ldl -o "$d/observe"); echo build=$?
"$d/observe" --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://127.0.0.1:45386 --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1; wait "$p"; echo rc=$?; grep -Ei 'INJECT|STREAMOFF|returning V4L2|QBUF|runtime failed|final runtime report|HDMI capture dequeued|cleanup failed' "$d/cli.log" | tail -9 | cut -c1-600; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status
```

2026-12-17，3837bc4d，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。源自 .229 out/build/rk-release 已构建对象，FFmpeg /home/tang/ffmpeg-rkmpp-bfe755c0，临时链接 /dev/shm/hdmi.WgZZkb/observe 复核末帧错误。PID 3448465，回环诊断无 VLC，纯视频 600 帧无跳号，峰值 1/4，单核均值 27.47%，工作集 23453696→25321472 B，队列峰值 28 末值 0。模拟第 604 次 QBUF EIO 并发 SIGINT 后仍有下一次 dequeue，节点报 returning V4L2 frame to driver native=5，STREAMOFF 返回 0。CLI 退出 1 最终报 Cancelled: graph payload credit waiters were cancelled。未证明无后续 dequeue 的清理路径，video11 空闲、PCM closed。

### 126　复核 HDMI 1080p60 转 H264 CBR 8Mbps UDP 回环缓冲归还与停流双错误

```sh
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"
cat >"$d/f.cpp" <<'EOF'
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <cstdio>
#include <cerrno>
#include <csignal>
#include <unistd.h>
extern "C" int __real_ioctl(int,unsigned long,...);
extern "C" int __wrap_ioctl(int fd,unsigned long op,void *arg){
 static int count;
 if(op==VIDIOC_QBUF && ++count==604){
  fprintf(stderr,"INJECT QBUF EIO count=%d\n",count);
  kill(getpid(),SIGINT);usleep(200000);errno=EIO;return -1;
 }
 static bool failed=false;
 if(op==VIDIOC_STREAMOFF&&!failed){failed=true;fprintf(stderr,"INJECT STREAMOFF EBUSY\n");errno=EBUSY;return -1;}
 int r=__real_ioctl(fd,op,arg);
 if(op==VIDIOC_STREAMOFF)fprintf(stderr,"STREAMOFF rc=%d\n",r);
 return r;
}
EOF
(cd out/build/rk-release && g++ -std=gnu++20 -O3 -DNDEBUG "$d/f.cpp" CMakeFiles/media_transcode_realtime_video_cli.dir/tools/realtime_video_cli/*.o -Wl,--wrap=ioctl libmedia_transcode_realtime_application.a libmedia_transcode_core.a /usr/lib/aarch64-linux-gnu/libasound.so.2 /usr/local/lib/aarch64-linux-gnu/librga.so /home/tang/ffmpeg-rkmpp-bfe755c0/lib/lib{avfilter,avcodec,avformat,avutil,swscale,swresample}.so -lpthread -ldl -o "$d/observe"); echo build=$?
"$d/observe" --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://127.0.0.1:45386 --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1; wait "$p"; echo rc=$?; grep -Ei 'INJECT|STREAMOFF|returning V4L2|QBUF|runtime failed|final runtime report|HDMI capture dequeued|cleanup failed' "$d/cli.log" | tail -9 | cut -c1-600; fuser /dev/video11; cat /proc/asound/rockchiphdmiin/pcm0c/sub0/status
```

2026-12-17，03d7e1da，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。从本机同步 3837bc4d 至 03d7e1da 源码差异修复缓冲归还错误，复用 out/build/rk-release、/home/tang/ffmpeg-rkmpp-bfe755c0，满核重编 media_transcode_realtime_video_cli 成功。以该目录对象临时链接 /dev/shm/hdmi.BNAOLh/observe。PID 3456856 纯视频回环诊断，无 VLC。600 帧无跳号，峰值 1/4，单核均值 27.68%，工作集 23580672→25473024 B，队列峰值 28 末值 0。模拟 QBUF EIO 与首次 STREAMOFF EBUSY，清理日志同时保留 native=5 和 native=16，真实 STREAMOFF 重试成功，video11 空闲、PCM closed。节点仍执行了一次出队检查，SIGINT 竞争下 CLI 退出 1 最终仍为 Cancelled，不能证明主错误在上层保留。

### 127　复现 HDMI 1080p60 转 H264 CBR 8Mbps RTSP 断连后 C API 同进程套接字增长

```sh
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"
cat >"$d/f.cpp" <<'EOF'
#include <media_transcode_beta/realtime.h>
#include <unistd.h>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <sys/resource.h>
using namespace std;
void report(int i){
 int count=0;
 for(auto& e:filesystem::directory_iterator("/proc/self/fd")){
  error_code ec;auto s=filesystem::read_symlink(e,ec).string();
  if(s.starts_with("socket:"))++count;
 }
 string line;ifstream f("/proc/self/status");while(getline(f,line)&&!line.starts_with("VmRSS:")){}
 fprintf(stderr,"OBS round=%d sockets=%d %s\n",i,count,line.c_str());
}
int main(){
 mt_beta_realtime_config c{};c.media_id="hdmi-beta";c.input.kind=MT_BETA_INPUT_HDMI;c.input.source.hdmi.device_id="/dev/video11";
 c.deployment.provisioned_egress_capacity_bps=100000000;
 auto&o=c.output;o.protocol=MT_BETA_OUTPUT_RTSP_PUBLISH;o.destination_address="rtsp://127.0.0.1:8554/hdmi";o.codec=MT_BETA_VIDEO_CODEC_H264;
 o.width=1920;o.height=1080;o.frame_rate_num=60;o.frame_rate_den=1;o.gop_frames=60;o.rate_control_mode=MT_BETA_RATE_CONTROL_CBR;o.rate_control.cbr.bitrate_bps=8000000;
 report(0);
 for(int i=1;i<=3;++i){
  while(!filesystem::exists("go"+to_string(i)))usleep(50000);
  mt_beta_realtime_session*s=nullptr;mt_beta_realtime_callbacks cb{};
  auto r=mt_beta_realtime_start(&c,&cb,&s);fprintf(stderr,"OBS start=%d\n",r);if(!s)return 2;
  sleep(6);mt_beta_realtime_snapshot snap{};mt_beta_realtime_get_snapshot(s,&snap);fprintf(stderr,"OBS state=%d\n",snap.state);
  mt_beta_realtime_request_stop(s);mt_beta_realtime_release(&s);report(i);
 }
}
EOF
(cd out/build/rk-release && g++ -std=gnu++20 -O3 -DNDEBUG "$d/f.cpp" -I../../../include libmedia_transcode_beta.a libmedia_transcode_realtime_application.a libmedia_transcode_core.a /usr/lib/aarch64-linux-gnu/libasound.so.2 /usr/local/lib/aarch64-linux-gnu/librga.so /home/tang/ffmpeg-rkmpp-bfe755c0/lib/lib{avfilter,avcodec,avformat,avutil,swscale,swresample}.so -lpthread -ldl -o "$d/observe"); echo build=$?
sed -i 's/mt_beta_realtime_callbacks cb{};/mt_beta_realtime_callbacks cb{};cb.on_event=[](void*,const mt_beta_realtime_event*e){fprintf(stderr,"EVENT %d %d\\n",e->type,e->state);};/' "$d/f.cpp"; rm -- "$d/go1"; (cd out/build/rk-release && g++ -std=gnu++20 -O3 -DNDEBUG "$d/f.cpp" -I../../../include libmedia_transcode_beta.a libmedia_transcode_realtime_application.a libmedia_transcode_core.a /usr/lib/aarch64-linux-gnu/libasound.so.2 /usr/local/lib/aarch64-linux-gnu/librga.so /home/tang/ffmpeg-rkmpp-bfe755c0/lib/lib{avfilter,avcodec,avformat,avutil,swscale,swresample}.so -lpthread -ldl -o "$d/observe"); echo build=$?
m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/^rtspAddress: :8554$/rtspAddress: 127.0.0.1:8554/' "$m/hdmi.yml" >"$d/mtx.yml"
(cd "$d" && exec ./observe) >"$d/api.log" 2>&1 & p=$!; echo api=$p
for i in 1 2 3; do "$m/mediamtx" "$d/mtx.yml" >"$d/mtx.log" 2>&1 & srv=$!; echo srv=$srv; sleep 1; touch "$d/go$i"; sleep 3; tail -2 "$d/mtx.log"; ps -p $p -o pid,pcpu,rss; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; sleep 4; grep OBS "$d/api.log" | tail -3; kill -0 "$p" 2>/dev/null || break; done; if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; fuser /dev/video11; ls "$d"
```

2026-12-17，03d7e1da，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。复用 out/build/rk-release 满核重编 libmedia_transcode_beta.a，依赖 /home/tang/ffmpeg-rkmpp-bfe755c0，临时调用程序 /dev/shm/hdmi.jEsXqe/observe。首次执行 apiRun 为空回调，3467331 start=1，服务器 3467332，按上述命令补事件回调重编重跑。3470716 在同一进程发布三次，MediaMTX 3470723/3471132/3471658 均确认发布并提示 RTP 1472>1452 重封装。停止服务器后均 state=5。释放后套接字 1→2→3→4，RSS 9200→23040→23904→24700 KiB，单核 CPU 13.2→8.7→7.2%。进程返回 0，video11 空闲。跨会话持续泄漏，非播放验收，无 VLC 和漂移统计。

### 128　验证 HDMI 1080p60 转 H264 CBR 8Mbps RTSP 三次断连后 C API 套接字归零增量

```sh
# 复用第 127 轮补入事件回调后的调用程序，重新链接。
m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/^rtspAddress: :8554$/rtspAddress: 127.0.0.1:8554/' "$m/hdmi.yml" >"$d/mtx.yml"
(cd "$d" && exec ./observe) >"$d/api.log" 2>&1 & p=$!; echo api=$p
for i in 1 2 3; do "$m/mediamtx" "$d/mtx.yml" >"$d/mtx.log" 2>&1 & srv=$!; echo srv=$srv; sleep 1; touch "$d/go$i"; sleep 3; tail -2 "$d/mtx.log"; ps -p $p -o pid,pcpu,rss; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; sleep 4; grep OBS "$d/api.log" | tail -3; kill -0 "$p" 2>/dev/null || break; done; if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; fi; fuser /dev/video11; ls "$d"
```

2026-12-17，cacb9b0c，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。从本机同步 03d7e1da 至 cacb9b0c 的差异以修复 RTSP 异常释放。复用 out/build/rk-release，FFmpeg /home/tang/ffmpeg-rkmpp-bfe755c0，满核重编 media_transcode_realtime_video_cli 并用新核心静态库重链 /dev/shm/hdmi.JCa8VV/observe。C API 3477179，MediaMTX 3477180/3477722/3478208 均确认发布并提示 RTP 1472>1452 重封装。三次 start=0，断连 state=5。释放后套接字 1→1→1→1，修复前为 1→2→3→4。RSS 9200→22968→23520→24248 KiB，单核 CPU 14.5→9.2→8.3%。进程返回 0，video11 空闲。证实本轮未累积套接字，不能证明长期内存稳定，未覆盖服务器沉默，无 VLC 和漂移统计。

### 129　复现 HDMI 1080p60 转 H264 CBR 8Mbps RTSP 服务器沉默阻塞停止

```sh
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; python3 -u -c 'import socket,time; s=socket.socket();s.settimeout(12);s.bind(("127.0.0.1",8554));s.listen();c,_=s.accept();print("accepted",time.time(),c.recv(1024)[:7]);time.sleep(18);print("closing",time.time());c.close()' & srv=$!; echo server=$srv; sleep 1; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 4; tail -2 "$d/cli.log" | cut -c1-160; ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1; date +%s.%N; if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo cli=$?; date +%s.%N; wait "$srv"; tail -4 "$d/cli.log" | cut -c1-240; fuser /dev/video11
```

2026-12-17，cacb9b0c，.229 /home/tang/MediaTranscode，mtenv on、ffenv on。回环沉默服务器 3482323，CLI 3482494。服务器在 1797472942.216 收到 OPTIONS，CLI 第 4 秒请求停止，直到服务器 18 s 后关闭才退出 1（1797472960.246），avformat_write_header native=-1094995529。单核 CPU 15.22%，工作集 22261760→23416832 B，队列 4→0 峰值 15，video11 空闲。纯视频握手故障，未进入播放。

### 130　复测 HDMI 1080p60 转 H264 CBR 8Mbps RTSP 沉默握手停止 130

2026-12-17，c312b24c，.229 从本机同步源码，mtenv on、ffenv on，/home/tang/ffmpeg-rkmpp-bfe755c0，满核复用 /home/tang/MediaTranscode/out/build/rk-release 构建 media_transcode_realtime_video_cli 复核停止中断。命令同第 129 轮。服务器 4189342 收到 OPTIONS，CLI 4189346 在 1797484437.104 请求停止，4437.431 退出 1，服务器 4451.108 才关闭。等待降至约 327 ms，但仍误报 Invalid data native=-1094995529。单核 CPU 15.19%，工作集 22147072→23359488 B，队列 4→0 峰值 16，video11 空闲，纯视频无漂移。

### 131　复测 HDMI 1080p60 转 H264 CBR 8Mbps RTSP 沉默握手停止 131

2026-12-17，fed03a29，.229 从本机同步源码，mtenv on、ffenv on，/home/tang/ffmpeg-rkmpp-bfe755c0，满核复用 /home/tang/MediaTranscode/out/build/rk-release 构建 media_transcode_realtime_video_cli 复核停止中断。命令同第 129 轮。服务器 2542，CLI 2697。1797484566.680 请求停止，4567.039 退出 1，服务器 4580.715 关闭。约 359 ms 即释放，Cancelled: RTSP session setup interrupted，保留 native=-1094995529，workerErrors=0，CLI 仍将取消作为失败。单核 CPU 14.34%，工作集 22142976→23359488 B，队列 4→0 峰值 16，video11 空闲，纯视频无漂移。

### 132　复测 HDMI 1080p60 转 H264 CBR 8Mbps RTSP 沉默握手停止 132

2026-12-17，f7b278ff，.229 从本机同步源码，mtenv on、ffenv on，/home/tang/ffmpeg-rkmpp-bfe755c0，满核复用 /home/tang/MediaTranscode/out/build/rk-release 构建 media_transcode_realtime_video_cli 复核停止中断。命令同第 129 轮。服务器 PID 7658，CLI PID 7667，end_reason=caller_stop，stopped successfully，queued=0，峰值 15，整机平均 CPU 1.83%，工作集 21921792→23154688 B。两进程已退出，video11 无占用。本轮未取回退出码、停止耗时及漂移读数，不作播放验收。

### 133　复测 HDMI 1080p60 转 H264 CBR 8Mbps RTSP 双协议协商 133

2026-12-17，f7b278ff，.229 从本机同步源码，mtenv on、ffenv on，/home/tang/ffmpeg-rkmpp-bfe755c0，满核复用 /home/tang/MediaTranscode/out/build/rk-release 构建 media_transcode_realtime_video_cli 。CLI 同第 129 轮，服务器改为 ../mediamtx-hdmi-v1.22.1/mediamtx $d/server.yml（hdmi.yml 开 debug，RTSP/RTP/RTCP 绑定 127.0.0.1 的 8554/8000/8001，rtspTransports 为 udp 和 tcp）。服务器 15715，CLI 15733，4s CPU 17.2%，RSS 22636 KiB，队列 0/峰值 11，无漂移读数。SETUP RTP/AVP/UDP client_port=18030-18031，发布成功，未使用已验证的 TCP 写入路径。SIGINT 后 242ms caller_stop 退出 0，video11 释放。仅诊断。

### 134　复测 HDMI 1080p60 转 H264 CBR 8Mbps RTSP 双协议协商 134

2026-12-17，4e62d582，.229 从本机同步源码，mtenv on、ffenv on，/home/tang/ffmpeg-rkmpp-bfe755c0，满核复用 /home/tang/MediaTranscode/out/build/rk-release 构建 media_transcode_realtime_video_cli 。CLI 同第 129 轮，服务器改为 ../mediamtx-hdmi-v1.22.1/mediamtx $d/server.yml（hdmi.yml 开 debug，RTSP/RTP/RTCP 绑定 127.0.0.1 的 8554/8000/8001，rtspTransports 为 udp 和 tcp）。服务器 45345，CLI 45361，4s CPU 16.2%，RSS 23080 KiB，队列 0/峰值 11，无漂移读数。SETUP RTP/AVP/TCP interleaved=0-1，发布成功，SIGINT 后 255ms caller_stop 退出 0，video11 释放。仅协议验证。

### 135　复测 HDMI 1080p60 转 H264 CBR 8Mbps RTSP 双协议协商 135

2026-12-17，4e62d582，.229 从本机同步源码，mtenv on、ffenv on，/home/tang/ffmpeg-rkmpp-bfe755c0，满核复用 /home/tang/MediaTranscode/out/build/rk-release 构建 media_transcode_realtime_video_cli 。CLI 同第 129 轮，服务器改为 ../mediamtx-hdmi-v1.22.1/mediamtx $d/server.yml（hdmi.yml 开 debug，RTSP/RTP/RTCP 绑定 127.0.0.1 的 8554/8000/8001，rtspTransports 为 udp 和 tcp）。服务器 47392，CLI 47411。发布 4s 后 kill -STOP 47392，ss -nt dst 127.0.0.1:8554 发送积压 656460→2690157 B 后停滞，6–15s CPU 15–16.8%，RSS 22652→23708 KiB，队列 4/峰值 14，无漂移读数。kill -INT 47411 后 2s 内进程已退出 0 caller_stop，队列归零，再 kill -CONT 47392 并关闭服务器，video11 释放。证明阻塞可取消，未证明自动超时。

### 136　记录 Windows MPEG-TS/UDP 转 RTSP 双轨发布预检失败

```powershell
D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win136.exe D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win136.yml
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win-hdmi-reg --input-type mpegts-udp --input udp://127.0.0.1:45384 --open-timeout-ms 30000 --read-timeout-ms 3000 --analyze-duration-us 5000000 --probe-size 5000000 --mpegts-max-pcr-gap-ms 100 --egress-capacity-bps 1000000000 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -vf scale=1920:1080,fps=60 -c:v libx264 -preset ultrafast -b:v 8M -maxrate 8M -bufsize 8M -g 60 -bf 0 -c:a aac -ar 44100 -ac 2 -b:a 128k -pcr_period 20 -f mpegts udp://127.0.0.1:45384?pkt_size=1316
```

2026-12-17，4e62d582 Windows Release，双协议回环 MediaMTX 18576，CLI 14696 在 2.5s 内退出 1，出现 non-existing PPS 0 referenced、no frame!，最终 InvalidArgument: RTSP scheduling requires the admitted mux residence and URL。双轨计划缺少传输选择，未进入运行期，无 CPU、内存、漂移及队列趋势，未启动 VLC。按路径核对后 Stop-Process -Id 4724,18576 清理 FFmpeg 和服务器。

### 137　验证 Windows MPEG-TS/UDP H264 1080p60 8Mbps CBR AAC 128kbps 转 RTSP/TCP H264 1080p60 8Mbps CBR AAC Auto 132kbps 至 VLC

```powershell
D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win137.exe D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win137.yml
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win-hdmi-reg --input-type mpegts-udp --input udp://127.0.0.1:45384 --open-timeout-ms 30000 --read-timeout-ms 3000 --analyze-duration-us 5000000 --probe-size 5000000 --mpegts-max-pcr-gap-ms 100 --egress-capacity-bps 1000000000 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -vf scale=1920:1080,fps=60 -c:v libx264 -preset ultrafast -b:v 8M -maxrate 8M -bufsize 8M -g 60 -bf 0 -c:a aac -ar 44100 -ac 2 -b:a 128k -pcr_period 20 -f mpegts udp://127.0.0.1:45384?pkt_size=1316
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win137- --snapshot-format=jpg --rtsp-tcp rtsp://127.0.0.1:8554/hdmi
```

2026-12-17，781a54ac，VS2026 Release。MediaMTX 26952 双协议回环，CLI 564，FFmpeg 23424，VLC 32340。启动有 PPS/no frame 警告，13:40:23 发布，两次 SETUP 均为 RTP/AVP/TCP mode=record，interleaved=0-1、2-3。13:40:48 VLC 经 TCP 读取 MPEG-4 Audio + H264，显示 857→1869→2850→4428，音频缓冲 701→1427→2131→3264，丢图 12、丢音频 21 未再增加。13:41:05 和 13:41:22 原生快照中人物动作不同。平均单核 15.98%，工作集 226324480→226680832→227598336→228249600 B，峰值 228442112 B，队列 56→52→44→0 峰值 264。13:40:25–13:42:20 共 45 次滤波相位 20408 ns，频偏 0 ppm。120s 源正常退出 0，CLI 失源自退 1，MPEG-TS av_read_frame lost its input source: I/O error (native=-5)。按路径核对后 Stop-Process -Id 26952,32340。本轮验证双轨发布和断源，不证明长时内存稳定。

### 138　记录 HDMI 转 RTSP 双轨 VLC 拉流期间时序查询失败

```sh
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 ffplay -hide_banner -loglevel warning -nostats -autoexit -fs -f lavfi "color=black:s=1920x1080:r=60:d=100[bg];color=white:s=160x900:r=60:d=100[bar];[bg][bar]overlay=x='mod(t*200,1760)':y=90[out0];aevalsrc='0.08*sin(2*PI*880*t)*lt(mod(t+1,2),0.15)':s=44100:d=100[out1]" & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x ffplay
ssh -tt -o ExitOnForwardFailure=yes -L 127.0.0.1:45386:127.0.0.1:8554 root@192.168.130.229
../mediamtx-hdmi-v1.22.1/mediamtx "$d/server.yml"
./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win138- --snapshot-format=jpg --rtsp-tcp rtsp://127.0.0.1:45386/hdmi
```

2026-12-17，781a54ac，本机源码同步至 .229，mtenv on、ffenv on，/home/tang/ffmpeg-rkmpp-bfe755c0，满核重编 /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli 复测双轨。原 SSH 重置，.ninja_log 最后一项和产物均为 13:41:22。MediaMTX 配置同 133。桌面 1409936/1409940 有 libGL、色彩转换及 EOF 警告，退出 0。1080p60 audio_present=1 44100 Hz，服务器 96654，CLI 96668，VLC 20608。13:44:28 TCP 0-1、2-3 发布，13:44:41 双轨读取。VLC 白条快照，显示 689 音频 518 均无丢失。13:44:53 VIDIOC_QUERY_DV_TIMINGS native=22 自退 1，复查 1080p60，未确认失锁原因。平均单核 53.34%，工作集 26595328→27774976 B，队列 49→0 峰值 211，20 次相位 1 ns、0 ppm。kill -INT 96654，Stop-Process -Id 20608，video11 空闲，未通过持续播放。

### 139　验证 HDMI 1080p60 PCM 44100Hz 转 RTSP/TCP H264 1080p60 CBR 8Mbps AAC CBR 128kbps 至 VLC 双轨重开与断连

```sh
date +%s; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 ffplay -hide_banner -loglevel warning -nostats -autoexit -fs -f lavfi "color=black:s=1920x1080:r=60:d=100[bg];color=white:s=160x900:r=60:d=100[bar];[bg][bar]overlay=x='mod(t*200,1760)':y=90[out0];aevalsrc='0.08*sin(2*PI*880*t)*lt(mod(t+1,2),0.15)':s=44100:d=100[out1]" & p=$!; echo $p; sleep 2; pgrep -a -P $p; wait $p; echo rc=$?; date +%s; pgrep -x ffplay
ssh -tt -o ExitOnForwardFailure=yes -L 127.0.0.1:45386:127.0.0.1:8554 root@192.168.130.229
../mediamtx-hdmi-v1.22.1/mediamtx "$d/server.yml"
./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win139- --snapshot-format=jpg --rtsp-tcp rtsp://127.0.0.1:45386/hdmi
```

2026-12-17，781a54ac，.174 HDMI-1 桌面 runuser 1425179，子进程 PID 输出被截断，libGL 与 EOF 警告，FFplay 返回 0，pgrep 无残留。.229 同第 138 轮设备、构建和双协议服务器配置，1080p60，audio_present=1 44100 Hz。MediaMTX 105211，CLI 105262，VLC 9196。13:47:04 两个 SETUP 均 RTP/AVP/TCP mode=record interleaved=0-1、2-3。13:47:18 VLC 经 TCP 读取 MPEG-4 Audio 与 H264，显示 1228→1932→3343，音频 946→1452→2464，丢图保持 1，丢音频 0。13:47:40 和 13:47:52 原生快照白条右移。采集 109.301s 共 6559 帧无跳号，槽峰 1/4，单核平均 53.26%，RSS 27248→27248→27248→28880 KiB，队列 49→47→49→48→49→0 峰值 211。81 次滤波相位 22676 ns、频偏 0 ppm，不能据此证明长期物理同步。FFplay 结束后桌面仍输出音视频，kill -INT 105211 模拟断连，13:48:53 CLI 自退 1，av_interleaved_write_frame (rtsp, media delivery) failed: Broken pipe (native=-32)。video11 空闲、PCM closed，Stop-Process -Id 9196。

### 140　复测 HDMI 1080p60 PCM 44100Hz 转裸 RTP H264 1080p60 CBR 8Mbps AAC CBR 128kbps 至 VLC 的音画偏差

```sh
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; base64 -w 60 "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win140- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win140.sdp
timeout 78 tcpdump -i eth0 -s 0 -c 48000 -w "$d/out.pcap" "dst host 192.168.96.122 and udp dst portrange 45386-45389" & cap=$!; echo $cap; sleep 1; pgrep -P $cap
runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 ffplay -hide_banner -loglevel warning -nostats -autoexit -fs -f lavfi "color=black:s=1920x1080:r=60:d=60,drawbox=x=640:y=220:w=640:h=640:color=white:t=fill:enable='lt(mod(t+1,2),0.15)'[out0];aevalsrc='0.08*sin(2*PI*880*t)*lt(mod(t+1,2),0.15)':s=44100:d=60[out1]" & p=$!; echo $p; sleep 1; pgrep -P $p; wait $p; echo rc=$?
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
```

2026-12-17，合并版 1ffdcfe2 与 781a54ac 的生产源码相同，复用 .229 13:41:22 正式 CLI，ffenv on。/dev/shm/hdmi.OGJnzV，CLI 591519，VLC 26132，timeout/tcpdump 594528/594530，.174 runuser/FFplay 2158993/2158997。HDMI 1080p60，PCM 44100 Hz。FFplay 有 libGL、EOF 警告，退出 0，桌面仍在输出。采集 163.601s，9817 帧无跳号，槽峰 1/4，单核平均 56.37%，RSS 30116→30052→30316 KiB，队列 49→48→49→0 峰值 342，未发超期 0，127 次相位 22676 ns、0 ppm。VLC 显示 2268→2983→3819→6768，丢图 2 不变，音频 1721→2234→2835→4952，无丢音，快照见黑场及桌面。观测结束 kill -INT 591519，caller_stop 退出 0，video11 空闲、PCM closed，Stop-Process -Id 26132。

78s 抓包 7.7 MiB，12527 包，内核丢弃 0，timeout 124。沿用第 116 轮离线 Python、FFmpeg 命令，仅末尾打印改为统计。两次 Python/视频/音频 PID 为 601527/601528/602028 和 603037/603038/603251。MPP client 12 driver is not ready 提示，解码退出 0。剔除不完整末帧，4620 帧、3331 AAC 单元，视频/音频 SR 17/20，映射残差各小于 0.006/0.019 ms。30 次短音与前 30 次闪白一一匹配，额外亮边在最后一次短音后 1.193s，未配对。视频减音频均值 +48.643 ms，中位 +42.532 ms，标准差 16.657 ms，范围 +25.865 至 +75.866 ms。每十组均值 +40.865、+55.865、+49.199 ms。声音先到，未见单向累积；仅测发送内容，不能推定 VLC 物理呈现或归因转码。

### 141　对照 HDMI 1080p60 PCM 44100Hz 转裸 RTP H264 1080p60 CBR 8Mbps AAC CBR 128kbps 至 VLC 的入口与输出同步

```sh
"$d/observe" --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160; base64 -w 60 "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win141- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win141.sdp
timeout 78 tcpdump -i eth0 -s 0 -c 48000 -w "$d/out.pcap" "dst host 192.168.96.122 and udp dst portrange 45386-45389" & cap=$!; echo $cap; sleep 1; pgrep -P $cap
runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 ffplay -hide_banner -loglevel warning -nostats -autoexit -fs -f lavfi "color=black:s=1920x1080:r=60:d=60,drawbox=x=640:y=220:w=640:h=640:color=white:t=fill:enable='lt(mod(t+1,2),0.15)'[out0];aevalsrc='0.08*sin(2*PI*880*t)*lt(mod(t+1,2),0.15)':s=44100:d=60[out1]" & p=$!; echo $p; sleep 1; pgrep -P $p; wait $p; echo rc=$?
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
```

2026-12-17，合并版 1ffdcfe2，.229 在 /home/tang/MediaTranscode/out/build/rk-release 复用 781a54ac Release 对象（生产源码相同）、mtenv on、ffenv on、/home/tang/ffmpeg-rkmpp-bfe755c0。按第 116 轮 m.cpp 及链接命令临时生成 /dev/shm/hdmi.IUlxbB/observe 做同场对照，未覆盖正式 CLI。CLI 608730，VLC 20792，timeout/tcpdump 611142/611144，.174 runuser/FFplay 2182772/2182776。FFplay 有 libGL、EOF 警告，退出 0。VLC 显示 1966→2773→3429→5501，丢图保持 2，音频 1534→2114→2585→4072，无丢音，前三张快照黑场。采集 121.567s，7295 帧无跳号，槽峰 1/4，平均单核 57.10%，42–116s RSS 30344 KiB，队列 49→50→49→0 峰值 329，95 次相位 22676 ns、频偏 0 ppm。桌面继续输出，观测结束 kill -INT 608730，caller_stop 退出 0，video11 空闲，Stop-Process -Id 20792。

抓包 12597 包，内核丢弃 0，timeout 124。第 116 轮离线命令，Python 616512，FFmpeg 616553/616743 提示 MPP client 12 driver is not ready，均退出 0。剔除不完整末帧，4620 帧、3343 AAC 单元、视频/音频 SR 17/21。入口按第 117 轮将 MARKV 减 15998 µs。入口 32 和输出 31 个亮边，各以 30 次短音为基准独立取最近亮边，按顺序比较 30 对，首尾相隔 58s。正值表示声音领先。

| 视频减音频（ms） | 均值 | 中位数 | 范围 | 前、中、后各十组均值 |
|---|---:|---:|---|---|
| 采集入口 | 49.670 | 44.258 | 27.315 至 93.942 | 55.644、49.113、44.252 |
| RTP 解码 | 49.200 | 43.642 | 26.986 至 93.641 | 55.309、48.645、43.646 |
| 输出减入口 | −0.470 | −0.464 | −0.673 至 −0.274 | −0.334、−0.469、−0.606 |

第 140、141 轮均观察到约 49 ms 的声音领先。第 141 轮该偏差进入转码前已存在。逐对变化从 −0.274 到 −0.673 ms，58s 变化约 −0.399 ms，不能因内部 0 ppm 就判定无漂移，也不能外推长期趋势。未区分桌面播放和接收器授时，未测 VLC 显示器与扬声器的物理偏差。

### 142　记录游戏 MP4 桌面 HDMI 经 MPEG-TS UDP 到 VLC 的音画交替停顿

```sh
mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf /dev/shm/game.mp4
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; timeout 20 tcpdump -i eth0 -s 0 -c 18000 -w "$d/out.pcap" "dst host 192.168.96.122 and udp dst port 45386" & cap=$!; echo $cap; sleep 1; pgrep -P $cap; ps -p 637683 -o pid,etimes,pcpu,rss; readlink /proc/637683/fd/1
python3 - "$d" <<'PY'
import sys,os,struct
print(os.getpid())
with open(sys.argv[1]+"/out.pcap","rb") as f, open(sys.argv[1]+"/out.ts","wb") as g:
 f.read(24)
 while h:=f.read(16):
  b=f.read(struct.unpack("<4I",h)[2])[42:]
  assert len(b)%188==0 and b[0]==71
  g.write(b)
PY
ffprobe -v fatal -show_entries stream=index,width,height,sample_rate,start_time,duration -of compact "$d/out.ts" | tail -3
python3 - /dev/shm/game.mp4 <<'PY'
import sys,os,subprocess as sp,re,math,struct,base64
print("PID",os.getpid())
src=sys.argv[1]; ref=src.endswith("mp4")
for video in (True,False):
 vf=("crop=1280:720:48:134," if not ref else "")+"scale=4:3:flags=area,format=gray,showinfo"
 args=["-an","-vf",vf,"-vsync","0","-f","rawvideo"] if video else ["-vn","-af","aformat=channel_layouts=mono,ashowinfo","-f","s16le"]
 p=sp.Popen(["ffmpeg","-nostdin","-hide_banner","-nostats","-copyts","-threads","4","-i",src]+args+["pipe:1"],stdout=sp.PIPE,stderr=sp.PIPE)
 b,e=p.communicate()
 ts=[int(i) for i in re.findall(rb'showinfo[^\n]*?\bn:\s*\d+\s+pts:\s*(-?\d+)',e)]
 print("PROC",p.pid,p.returncode,len(ts),len(b),ts[:2],ts[-2:],flush=True)
 if not ts:print(e[-400:]);continue
 if video:
  assert len(b)==12*len(ts)
  z=b
 else:
  sig=memoryview(b).cast('h')
  z=bytes(round(10*math.log(1+sum(x*x for x in sig[i:i+441])/441)) for i in range(0,len(sig)-440,441))
 for j in range(0,len(z),36):print("F%d%04d"%(video,j//36)+base64.b64encode(z[j:j+36]).decode())
 print("END",video,len(z),max(z),min(z))
PY
```

2026-12-17，用户运行的 .229 CLI 637683 参数同 124，VLC udp://@:45386。只读观察，未停止用户进程。源 MP4 2560×1440 60 fps 和 AAC 44100 Hz 均从 0 开始，时长 6.566667s。mpv 2256107 后重启为 2271860，窗口左上 48,134。PulseAudio 默认 all-outputs 同时送两路 DP 及两路 HDMI，pactl list sinks 显示该设备在新进程 14s 和 49s 延迟 4.78s 和 17.04s，物理 HDMI 各约 60ms。报告值不是实测延迟。CLI 612→631s 单核 60.7→61.0%，RSS 32148 KiB，输出到用户终端，未取得队列和漂移。timeout/tcpdump 671576/671578 退出 124，14702 包、内核丢弃 0。解包 Python 674085，ffprobe 674088。原片 Python/FFmpeg 2281029/2281038/2281499，板端将上述 Python 首行文件名换为 "$d/out.ts"，676553/676556/676607，视频 1143 帧，音频 855 帧。以音频首 PTS 为零，视频首帧晚 0.818s；低分辨率亮度每格连续帧变化不超过 1 的段落有 0.835–6.351s、12.701–16.701s，音频包络为零的段落 6.36–12.74s。源无此长静音。匹配方法为 1.5s 窗内逐帧亮度或每 10ms 对数能量与循环原片做归一化相关，1–4s 音频相关大于 0.99，7–10s 视频相关大于 0.99。输出存在交替停顿，尚未归因。

### 143　验证游戏 HDMI 1080p60 直出音频转 MPEG-TS UDP H264 1080p60 CBR 8Mbps AAC CBR 128kbps 至 VLC

```sh
t=$(runuser -u firefly -- mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback --input-ipc-server="$t/mpv.sock" /dev/shm/game.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; pgrep -P $m; desk xwininfo -root -tree | grep Naraka | head; pa list short sink-inputs; tail -c 360 "$t/mpv.log"
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160
timeout 20 tcpdump -i eth0 -s 0 -c 18000 -w "$d/out.pcap" "dst host 192.168.96.122 and udp dst port 45386" & cap=$!; echo $cap; sleep 1; pgrep -P $cap
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win143- --snapshot-format=jpg udp://@:45386
ps -p $p -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1
```

2026-12-17，沿用第 142 轮同一桌面和游戏源，循环仅复现用户现场。仅为本进程指定 HDMI0，系统默认仍为 all-outputs。runuser/mpv 2293926/2293930，PulseAudio 输入 315 直达 sink 2，35s、48s 延迟 59.9、56.5ms，mpv A-V 0.000，有 Dropped 6。CLI 686105 采集 73.101s 4387 帧无跳号，槽峰 1/4，单核平均 79.07%，RSS 29840→30104 KiB，队列 49→51→50，观测峰值 228，74 次相位、频偏均零。VLC 6204 显示 1342→2052 丢图保持 10，音频 1049→1560 无丢音，快照动作变化，用户确认目视同步。kill -INT 2293930 后 mpv 退出 4，桌面继续输出，kill -INT 686105 退出 0，Stop-Process -Id 6204。

timeout/tcpdump 686150/686152 捕获 17291 包内核丢失 0。第 142 轮离线命令改 crop 起点 72:182（xwininfo 读取），解包及探测 690130/690131，MPP client 12 driver is not ready 提示。Python/视频/音频 690846/690865/691147，1151 帧、852 音频帧。对齐首解码视频与音频 PTS 后，每秒取 1.5s，17 个窗口对 394 帧和 657 个音频能量采样穷举循环归一化相关，取两轨最匹配位置对应的源时间差，按 6.566667s 折回半周期内。视频相关 ≥0.993，音频 ≥0.934，估计声音领先 11–44ms，中位约 17ms。分辨率受 16.7ms 帧、10ms 音频块与循环边界影响。无整段静音，不能代替物理声画测量。

### 144　定位 HDMI 1080p60 转 MPEG-TS UDP H264 8Mbps CBR AAC 128kbps CBR 至 VLC 的源端合并音频异常

```sh
t=$(runuser -u firefly -- mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --input-ipc-server="$t/mpv.sock" /dev/shm/game.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; pgrep -P $m; desk xwininfo -root -tree | grep Naraka | head; pa list short sink-inputs; tail -c 360 "$t/mpv.log"
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 3; tail -2 "$d/cli.log" | cut -c1-160
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45388 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win144- --snapshot-format=jpg udp://@:45386
timeout 20 tcpdump -i eth0 -s 0 -c 18000 -w "$d/out.pcap" "dst host 192.168.96.122 and udp dst port 45386" & cap=$!; echo $cap; sleep 1; pgrep -P $cap
if [ "$(readlink /proc/2309274/exe)" = /usr/bin/mpv ] && pa list short sink-inputs | grep -q '^320[[:space:]]'; then pa move-sink-input 320 alsa_output.platform-hdmi0-sound.stereo-fallback; fi; sleep 2; pa list short sink-inputs; pa list sinks | grep Latency; tail -c 140 "$t/mpv.log"
timeout 20 tcpdump -i eth0 -s 0 -c 18000 -w "$d/direct.pcap" "dst host 192.168.96.122 and udp dst port 45386" & cap=$!; echo $cap; sleep 1; pgrep -P $cap
timeout 20 tcpdump -i eth0 -s 0 -c 18000 -w "$d/steady.pcap" "dst host 192.168.96.122 and udp dst port 45386" & cap=$!; echo $cap; sleep 1; pgrep -P $cap
if [ "$(readlink /proc/2309274/exe)" = /usr/bin/mpv ] && pa list short sink-inputs | grep -q '^320[[:space:]]'; then pa move-sink-input 320 all-outputs; pa list short sink-inputs | grep '^320'; fi; if [ "$(readlink /proc/2309274/exe)" = /usr/bin/mpv ] && [ "$(ps -p 2309274 -o ppid= | xargs)" = "$m" ]; then kill -INT 2309274; fi; wait "$m"; echo rc=$?; ls -la "$t"; pa info | grep "Default Sink"
```

2026-12-17，第 143 轮反向对照。runuser/mpv 2309260/2309274，CLI 695402，VLC 4916 均不重启，窗口 96:230。仅切换 mpv 输入 320。默认 all-outputs 走两路 DP、两路 HDMI，启动 35s、50s 后分别报告延迟 10.46s、20.53s，50s 两个 DP 分支各报告缓冲 48.19s，HDMI 各约 60ms，用户确认明显不同步。此时 mpv 自报 A-V 0.000。运行中切 HDMI0 后输入缓冲仍为 16.864s，随后降至 87.8ms。三段采样沿用第 142 轮提取命令（按文件名、窗口位置替换）与第 143 轮匹配方法，timeout 均退出 124，内核丢弃均为 0，ffprobe 仍有 MPP client 12 提示。

| 音频路由 | timeout/tcpdump | 包数 | 解包/探测 | Python/视频/音频 | 实际内容 |
|---|---|---:|---|---|---|
| all-outputs | 695664/695666 | 16943 | 697662/697665 | 700157/700158/700677 | 7.51–10.18s 静音，10.127–19.593s 画面近静止，5、6s 窗循环相位差约 2.5s |
| 切换初期 | 699528/699530 | 14444 | 701690/701691 | 702708/702709/703223 | 开头静音约 14.98s，后 3 个窗口内容匹配恢复 |
| HDMI0 稳态 | 702554/702556 | 17271 | 解包 PID 输出截断/704706 | 705424/705453/706502 | 无长静音，17 个窗口声音领先估值 16 个约 30ms、1 个约 44ms，音频相关最低 0.798 |

CLI 207.635s 12459 帧无跳号，槽峰 1/4，平均单核 73.14%，RSS 30844→31632→31896 KiB，队列 49→48→0 峰值 235。207 次相位 22676 ns，频偏 0 ppm，无法检出源端内容停顿。VLC 显示 999→9043 丢图保持 5，音频 792→6565 无丢音。确认输入 320 恢复 sink 4，系统默认仍 all-outputs。mpv SIGINT 后退出 4，桌面继续输出，kill -INT 695402 退出 0，Stop-Process -Id 4916。该现场秒级异常随源端合并输出复现，未发现需要转码库补偿的证据。建议退出原 mpv，按第 143 轮指定 HDMI0 启动。仅适用于已核实的 .174 接线，不推断 DP 驱动内部原因。

### 145　验证游戏桌面 HDMI 1080p60 PCM 44100Hz 转 RTSP TCP H264 1080p60 CBR 8Mbps AAC CBR 128kbps 至局域网 VLC

```sh
runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /dev/shm/game.mp4
cd /home/tang/MediaTranscode; source /opt/mt-tools/mtenv.sh; mtenv on; source /etc/profile.d/ffenv.sh; ffenv on
m=/home/tang/mediamtx-hdmi-v1.22.1; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo $srv; sleep 1; tail -3 "$d/server.log"
./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!
ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1; tail -4 "$d/server.log"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win145- --snapshot-format=jpg --rtsp-tcp rtsp://192.168.130.229:8554/hdmi
```

2026-12-18，复用 master 1ffdcfe2 同生产源码的板端 12 月 17 日 13:41:22 Release CLI，ffenv 前缀 /home/tang/ffmpeg-rkmpp-bfe755c0。.174 runuser/mpv 3451426/3451437 循环复现用户游戏场景，音频直达 sink 2，mpv 有 Dropped 3。接收器 1080p60，audio_present=1，44100 Hz。.229 MediaMTX 1.22.1 PID 835446，仅允许本机发布和 192.168.96.122 读取。CLI 836151 于 11:54:07 双轨发布，服务器 1472→1452 重分包。VLC 25040 于 11:54:25 经 LAN 直接 TCP 读取 MPEG-4 Audio、H264，无 SSH 转发。原生快照人物动作不同，显示 1173→1892→3371，音频 962→1479→2540，丢图及丢音频均保持 1。采集 96.034s，5763 帧无跳号，槽峰 1/4，单核平均 63.45%，RSS 30184→30712→31240→31504 KiB，队列 51→50→0 峰值 212，72 次相位 22676 ns、频偏 0 ppm，不代表物理播放偏差。kill -INT 3451437 后 mpv 退出 4，桌面仍在输出，kill -INT 835446 后 11:55:44 CLI 因 Broken pipe native=-32 自退 1，video11 空闲、PCM closed。Stop-Process -Id 25040。

### 146　复现 HDMI 1080p60 转 RTSP 720p60 H264 CBR 8Mbps 采集时间戳失败

```sh
m=/home/tang/mediamtx-hdmi-v1.22.1; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo $srv; sleep 1; tail -3 "$d/server.log"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1; tail -4 "$d/server.log"; grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
```

2026-12-18，同第 145 轮板端环境及 CLI，保持桌面现状，输入 1080p60 audio_present=1 44100 Hz。MediaMTX 1155261，CLI 1155276。scale+h264_rkmpp，13:21:34 双轨发布，13:21:38 采集节点 query capture timestamp: Broken pipe native=32 自退 1，无 VLC。211 帧未跳号，平均单核 66.50%，工作集 28049408→346345472→707874816→1137438720→1319829504 B，队列峰值 19 最终 0，无漂移读数。kill -INT 1155261，video11 空闲。

### 147　对照 HDMI 1080p60 转 RTSP 同尺寸 H264 CBR 8Mbps 启动与内存

```sh
m=/home/tang/mediamtx-hdmi-v1.22.1; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo $srv; sleep 1; tail -3 "$d/server.log"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; for i in 1 2 3 4 5; do sleep 1; ps -p $p -o pid,etimes,pcpu,rss || break; grep -Eh 'state:|avail |delay ' /proc/asound/*/pcm*c/sub0/status | head -4; done; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1; tail -4 "$d/server.log"; if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; kill -INT "$srv"; wait "$srv"; grep -E 'HDMI capture dequeued|failed:|end_reason' "$d/cli.log" | tail -3 | cut -c1-165
```

2026-12-18，第 146 轮同环境，服务器 1160302，CLI 1160317。运行约 6s，320 帧无跳号，单核 32.3–51%，RSS 28864→29656 KiB，队列 49 峰 210，相位及频偏采样为零。双轨发布后观测结束 SIGINT，caller_stop 0。未拉流，仅定位对照。

### 148　定位 HDMI 1080p60 转 720p60 RTSP 启动协调器未释放帧

```sh
m=/home/tang/mediamtx-hdmi-v1.22.1; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo $srv; sleep 1; tail -3 "$d/server.log"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; for i in 1 2; do sleep 1; ps -p $p -o pid,etimes,pcpu,rss || break; grep -Eh 'state:|avail |delay ' /proc/asound/*/pcm*c/sub0/status | head -4; done; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1; tail -4 "$d/server.log"; if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; kill -INT "$srv"; wait "$srv"; grep -E 'HDMI capture dequeued|failed:|end_reason' "$d/cli.log" | tail -3 | cut -c1-165
```

2026-12-18，同第 146 轮。服务器 1170815，CLI 1170831，1s 单核 61%，RSS 290768 KiB，约 2s 停止工作集 682749952 B。采集 115 帧无跳号，totalPushed=totalPopped=766，末队列 0。coordinator_key 已观察到，协调器 381 次调用，释放提取器和硬件传输各 1 次，forwarded=0，无漂移。SIGINT caller_stop 0。无 VLC，仅诊断。

### 149　对照 HDMI 转 RTSP 720p60 启动窗口与 PCM 采集积压

```sh
d=$(mktemp -d /dev/shm/hdmi.XXXXXX)
cat >"$d/m.cpp" <<'EOF'
#include "internal/graph/sync/startup/MediaAvStartupWindowSelector.h"
#include <cstdio>
using namespace media::ffmpeg::graph;
using I=MediaAvStartupReadinessIndex;
using R=media::Result<std::optional<MediaAvStartupWindow>>;
extern "C" R __real__ZN5media6ffmpeg5graph28MediaAvStartupWindowSelector6selectERKNS1_28MediaAvStartupReadinessIndexEPS4_RKNS1_20MediaAvStartupConfigERNS1_27MediaAvStartupSelectionWorkE(const I&,const I*,const MediaAvStartupConfig&,MediaAvStartupSelectionWork&);
extern "C" R __wrap__ZN5media6ffmpeg5graph28MediaAvStartupWindowSelector6selectERKNS1_28MediaAvStartupReadinessIndexEPS4_RKNS1_20MediaAvStartupConfigERNS1_27MediaAvStartupSelectionWorkE(const I&v,const I*a,const MediaAvStartupConfig&c,MediaAvStartupSelectionWork&w){
auto r=__real__ZN5media6ffmpeg5graph28MediaAvStartupWindowSelector6selectERKNS1_28MediaAvStartupReadinessIndexEPS4_RKNS1_20MediaAvStartupConfigERNS1_27MediaAvStartupSelectionWorkE(v,a,c,w);
static int i=0;
if(++i%25==1||(r&&r.value())){
fprintf(stderr,"SELECT %d %d %ld %ld\n",i,int(r&&r.value()),long(c.preroll.nanoseconds()),long(c.maximumGap.nanoseconds()));
for(auto x:{&v,a})if(x&&!x->units().empty()){
auto z=x->units();
fprintf(stderr,"WINDOW %zu %ld %ld %ld\n",z.size(),long(z.front().unit->presentationTime->nanoseconds()),long(z.back().unit->presentationTime->nanoseconds()),long(std::get<MediaAvStartupIntervalFrontier>(z.front().readiness).end.nanoseconds()));
}}
return r;}
EOF
(cd out/build/rk-release && g++ -std=gnu++20 -O3 -DNDEBUG -I../../../src -I../../../include -I../../../3rds/include -I/home/tang/ffmpeg-rkmpp-bfe755c0/include "$d/m.cpp" CMakeFiles/media_transcode_realtime_video_cli.dir/tools/realtime_video_cli/*.o -Wl,--wrap=_ZN5media6ffmpeg5graph28MediaAvStartupWindowSelector6selectERKNS1_28MediaAvStartupReadinessIndexEPS4_RKNS1_20MediaAvStartupConfigERNS1_27MediaAvStartupSelectionWorkE libmedia_transcode_realtime_application.a libmedia_transcode_core.a /usr/lib/aarch64-linux-gnu/libasound.so.2 /usr/local/lib/aarch64-linux-gnu/librga.so /home/tang/ffmpeg-rkmpp-bfe755c0/lib/lib{avfilter,avcodec,avformat,avutil,swscale,swresample}.so -lpthread -ldl -o "$d/observe"); echo build=$?; ls -l "$d"
m=/home/tang/mediamtx-hdmi-v1.22.1; echo "$d"; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo $srv; sleep 1; tail -3 "$d/server.log"; "$d/observe" --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; for i in 1 2; do sleep 1; ps -p $p -o pid,etimes,pcpu,rss || break; grep -Eh 'state:|avail |delay ' /proc/asound/*/pcm*c/sub0/status | head -4; done; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1; tail -4 "$d/server.log"; if [ "$(readlink /proc/$p/exe)" = "$d/observe" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; kill -INT "$srv"; wait "$srv"; grep -E 'HDMI capture dequeued|failed:|end_reason' "$d/cli.log" | tail -3 | cut -c1-165; grep -E '^SELECT|^WINDOW' "$d/cli.log" | tail -12; grep 'final runtime' "$d/cli.log"|cut -c310-565
```

2026-12-18，板端 master 1ffdcfe2 对应生产对象与第 145 轮同源，复用 /home/tang/MediaTranscode/out/build/rk-release 和 /home/tang/ffmpeg-rkmpp-bfe755c0，仅临时链接 /dev/shm/hdmi.IIFmHO/observe。服务器 1177386，CLI 1177522。105 帧耗时 2.050s，序号无跳号；读取 832308µs、复制 1230637µs，12 次租约超过一帧。ALSA 可读 25832→58856 样本，选择第 201 次仍未释放，101 帧视频跨度 1.983s、101 块 PCM 覆盖约 0.586s，首视频连续覆盖仅约 50ms。平均单核 64.77%，工作集 28028928→608026624 B，峰队列 19，无漂移。SIGINT caller_stop，未启 VLC。

### 150　HDMI 1080p60 PCM44100 → RTSP H.264 720p60 CBR 8Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /dev/shm/game.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
m=/home/tang/mediamtx-hdmi-v1.22.1; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo $srv; sleep 1; tail -3 "$d/server.log"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1; tail -4 "$d/server.log"; grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win150- --snapshot-format=jpg --rtsp-tcp rtsp://192.168.130.229:8554/hdmi
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"
if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; wait "$srv"; fi; grep -E 'HDMI capture dequeued|end_reason|video_filter.summary|failed:|final runtime report' "$d/cli.log" |tail -6 | cut -c1-220,310-565; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | sort | uniq -c | head; fuser /dev/video11
```

2026-12-18，源码从 Windows 97c24a17 同步至 .229 /home/tang/MediaTranscode，修复缩放时硬件帧规划，mtenv on、ffenv on（/home/tang/ffmpeg-rkmpp-bfe755c0）满核重编 out/build/rk-release/media_transcode_realtime_video_cli。Windows VS2026 Release 全量构建通过。桌面 mpv 7228/7232，MediaMTX 1203333，CLI 1203363，VLC 30604。接收器有音频，scale_rkrga async_depth=0，h264_rkmpp DRM CBR 8000000，60/1。179 秒采集 10743 帧，序号连续，104/128/137/179 秒 CPU 64.2/64.3/64.5/64.0%，RSS 32020/32020/32020/32284 KiB，队列 52→49→51，峰 212。132 次相位 22676 ns、频偏 0 ppm（内部时钟，未量化内容偏移）。VLC TCP 1280×720p60 H264、AAC 44100 双声道，两张快照挥刀动作变化，显示 844→1370、音频 693→1070，丢失 2/1 未增加。停 mpv 后 HDMI 桌面仍在，按 PID 清场 caller_stop，队列归零，errors=0，设备释放。

### 151　HDMI 1080p60 PCM44100 → RTSP H.265 720p60 VBR 4/8/12Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /dev/shm/game.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
m=/home/tang/mediamtx-hdmi-v1.22.1; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo $srv; sleep 1; tail -3 "$d/server.log"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1; tail -4 "$d/server.log"; grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win151- --snapshot-format=jpg --rtsp-tcp rtsp://192.168.130.229:8554/hdmi
```

2026-12-18，mpv 40164/40170，MediaMTX 1217395，CLI 1217413，VLC 38628。约 49 秒 2916 帧，序号连续。hevc_rkmpp DRM VBR 4/8/12 Mbps，60/1。5/25/37 秒 CPU 72.2/66.6/67.3%，RSS 31128/31392/31656 KiB，队列 50/50/51 峰 210，37 次相位 0 ns、频偏 0 ppm。VLC TCP HEVC 1280×720p60 AAC 44100 双声道，快照动作变化，显示 670→1425、音频 570→1112，丢失 3/1 未增长。停止桌面 mpv 后仍有 HDMI，按第 150 项命令清场，caller_stop，队列归零，设备释放。

### 152　记录 HDMI → RTSP H.265 720p60 CBR 8Mbps 时序查询 EINVAL 失败

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /dev/shm/game.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
m=/home/tang/mediamtx-hdmi-v1.22.1; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo $srv; sleep 1; tail -3 "$d/server.log"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1; tail -4 "$d/server.log"; grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win152- --snapshot-format=jpg --rtsp-tcp rtsp://192.168.130.229:8554/hdmi
v4l2-ctl -d /dev/video11 --query-dv-timings
```

2026-12-18，mpv 53664/53673，MediaMTX 1222975，CLI 1223007，VLC 30616。hevc_rkmpp CBR 8000000，约 28 秒 1666 帧，序号连续。5/22 秒 CPU 71/67.6%，RSS 30636/31164 KiB，队列 51/51 峰 221，22 次相位和频偏为零。VLC HEVC 1280×720p60 AAC 44100 双声道，快照动作变化，显示 679→898、音频 571→697。CLI 自行退出 1，IoFailure: HDMI VIDIOC_QUERY_DV_TIMINGS (native=22)，队列归零，设备释放。内核日志仅见收帧与停流，事后查询为 1080p60，尚无证据归因于码控。

### 153　HDMI 1080p60 PCM44100 → RTSP H.264 720p60 VBR 4/8/12Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /dev/shm/game.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
m=/home/tang/mediamtx-hdmi-v1.22.1; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo $srv; sleep 1; tail -3 "$d/server.log"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 60 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1; tail -4 "$d/server.log"; grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win153- --snapshot-format=jpg --rtsp-tcp rtsp://192.168.130.229:8554/hdmi
```

2026-12-18，mpv 66756/66760，MediaMTX 1228543，CLI 1228557，VLC 25252。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=2811 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/63.8/30348/50/211 → 22/65.1/30876/50/211 → 34/66.8/30876/49/211，36 filtered_phase_ns=22676 filtered_frequency_ppm=0。VLC TCP 720p60 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 635/3/543/1 → 1439/3/1121/1。停止桌面 mpv 后仍有 HDMI，按第 150 项命令清场，caller_stop，队列归零，设备释放。

### 154　HDMI 1080p60 PCM44100 → RTSP H.265 720p60 CBR 8Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /dev/shm/game.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
m=/home/tang/mediamtx-hdmi-v1.22.1; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo $srv; sleep 1; tail -3 "$d/server.log"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1; tail -4 "$d/server.log"; grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win154- --snapshot-format=jpg --rtsp-tcp rtsp://192.168.130.229:8554/hdmi
```

2026-12-18，mpv 77636/77640，MediaMTX 1233112，CLI 1233126，VLC 33272。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=2856 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/67.8/30592/51/213 → 22/66.8/31120/50/213 → 34/64.8/31120/50/213，36 filtered_phase_ns=0 filtered_frequency_ppm=0。VLC TCP 720p60 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 712/5/601/1 → 1417/5/1107/1。停止桌面 mpv 后仍有 HDMI，按第 150 项命令清场，caller_stop，队列归零，设备释放。

### 155　HDMI 1080p60 PCM44100 → RTSP H.264 720p30 CBR 8Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /dev/shm/game.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
m=/home/tang/mediamtx-hdmi-v1.22.1; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo $srv; sleep 1; tail -3 "$d/server.log"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1; tail -4 "$d/server.log"; grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win155- --snapshot-format=jpg --rtsp-tcp rtsp://192.168.130.229:8554/hdmi
```

2026-12-18，mpv 89307/89311，MediaMTX 1237729，CLI 1237930，VLC 2536。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=2887 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/71.4/30504/34/199 → 22/63.2/31032/35/199 → 35/63.1/31296/37/199，49 filtered_phase_ns=22676 filtered_frequency_ppm=0。VLC TCP 720p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 345/0/697/0 → 706/0/1216/0。停止桌面 mpv 后仍有 HDMI，按第 150 项命令清场，caller_stop，队列归零，设备释放。

### 156　HDMI 1080p60 PCM44100 → RTSP H.264 720p30 VBR 4/8/12Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /dev/shm/game.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
m=/home/tang/mediamtx-hdmi-v1.22.1; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo $srv; sleep 1; tail -3 "$d/server.log"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1; tail -4 "$d/server.log"; grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win156- --snapshot-format=jpg --rtsp-tcp rtsp://192.168.130.229:8554/hdmi
```

2026-12-18，mpv 100599/100603，MediaMTX 1242716，CLI 1242730，VLC 37844。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=3021 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/64.0/30636/34/192 → 22/62.1/30636/32/193 → 36/60.6/30636/33/193，51 filtered_phase_ns=22676 filtered_frequency_ppm=0。VLC TCP 720p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 346/0/673/0 → 712/0/1204/0。停止桌面 mpv 后仍有 HDMI，按第 150 项命令清场，caller_stop，队列归零，设备释放。

### 157　HDMI 1080p60 PCM44100 → RTSP H.265 720p30 CBR 8Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /dev/shm/game.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
m=/home/tang/mediamtx-hdmi-v1.22.1; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo $srv; sleep 1; tail -3 "$d/server.log"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1; tail -4 "$d/server.log"; grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win157- --snapshot-format=jpg --rtsp-tcp rtsp://192.168.130.229:8554/hdmi
```

2026-12-18，mpv 112332/112344，MediaMTX 1247472，CLI 1247652，VLC 33520。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=2750 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/73.2/30368/33/198 → 21/64.7/30632/34/198 → 33/62.6/30632/35/198，46 filtered_phase_ns=22676 filtered_frequency_ppm=0。VLC TCP 720p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 341/0/610/1 → 668/0/1078/1。停止桌面 mpv 后仍有 HDMI，按第 150 项命令清场，caller_stop，队列归零，设备释放。

### 158　HDMI 1080p60 PCM44100 → RTSP H.265 720p30 VBR 4/8/12Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /dev/shm/game.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
m=/home/tang/mediamtx-hdmi-v1.22.1; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo $srv; sleep 1; tail -3 "$d/server.log"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1; tail -4 "$d/server.log"; grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win158- --snapshot-format=jpg --rtsp-tcp rtsp://192.168.130.229:8554/hdmi
```

2026-12-18，mpv 123338/123342，MediaMTX 1251966，CLI 1252131，VLC 37276。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=2826 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/72.0/30720/34/199 → 22/63.5/31248/36/199 → 34/62.6/31248/35/199，48 filtered_phase_ns=1 filtered_frequency_ppm=0。VLC TCP 720p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 326/1/635/0 → 669/1/1126/0。停止桌面 mpv 后仍有 HDMI，按第 150 项命令清场，caller_stop，队列归零，设备释放。

### 159　HDMI 1080p60 PCM44100 → RTSP H.264 1080p60 CBR 8Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /dev/shm/game.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
m=/home/tang/mediamtx-hdmi-v1.22.1; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo $srv; sleep 1; tail -3 "$d/server.log"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1; tail -4 "$d/server.log"; grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win159- --snapshot-format=jpg --rtsp-tcp rtsp://192.168.130.229:8554/hdmi
```

2026-12-18，mpv 134773/134788，MediaMTX 1256902，CLI 1256921，VLC 37912。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=2721 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/74.6/30288/49/210 → 21/66.3/30816/49/210 → 33/65.1/30816/49/210，35 filtered_phase_ns=22676 filtered_frequency_ppm=0。VLC TCP 1080p60 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 710/0/629/0 → 1430/0/1146/0。停止桌面 mpv 后仍有 HDMI，按第 150 项命令清场，caller_stop，队列归零，设备释放。

### 160　HDMI 1080p60 PCM44100 → RTSP H.264 1080p60 VBR 4/8/12Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /dev/shm/game.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
m=/home/tang/mediamtx-hdmi-v1.22.1; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo $srv; sleep 1; tail -3 "$d/server.log"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1; tail -4 "$d/server.log"; grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win160- --snapshot-format=jpg --rtsp-tcp rtsp://192.168.130.229:8554/hdmi
```

2026-12-18，mpv 145361/145367，MediaMTX 1260993，CLI 1261082，VLC 24756。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=2691 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/58.8/30292/49/206 → 21/62.4/30556/49/207 → 34/62.0/30820/50/207，34 filtered_phase_ns=22676 filtered_frequency_ppm=0。VLC TCP 1080p60 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 756/1/664/0 → 1418/1/1140/0。停止桌面 mpv 后仍有 HDMI，按第 150 项命令清场，caller_stop，队列归零，设备释放。

### 161　HDMI 1080p60 PCM44100 → RTSP H.265 1080p60 CBR 8Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /dev/shm/game.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
m=/home/tang/mediamtx-hdmi-v1.22.1; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo $srv; sleep 1; tail -3 "$d/server.log"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1; tail -4 "$d/server.log"; grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win161- --snapshot-format=jpg --rtsp-tcp rtsp://192.168.130.229:8554/hdmi
```

2026-12-18，mpv 156143/156154，MediaMTX 1265519，CLI 1265539，VLC 12804。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=2751 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/58.4/30200/50/211 → 21/64.0/30992/50/212 → 33/62.1/30992/49/212，35 filtered_phase_ns=22676 filtered_frequency_ppm=0。VLC TCP 1080p60 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 654/3/592/1 → 1406/3/1132/1。停止桌面 mpv 后仍有 HDMI，按第 150 项命令清场，caller_stop，队列归零，设备释放。

### 162　HDMI 1080p60 PCM44100 → RTSP H.265 1080p60 VBR 4/8/12Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /dev/shm/game.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
m=/home/tang/mediamtx-hdmi-v1.22.1; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo $srv; sleep 1; tail -3 "$d/server.log"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 60 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1; tail -4 "$d/server.log"; grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win162- --snapshot-format=jpg --rtsp-tcp rtsp://192.168.130.229:8554/hdmi
```

2026-12-18，mpv 166487/166496，MediaMTX 1269805，CLI 1270002，VLC 38164。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=3187 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/77.0/30684/52/213 → 25/64.8/31212/51/213 → 37/62.8/31212/51/213，40 filtered_phase_ns=0 filtered_frequency_ppm=0。VLC TCP 1080p60 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 791/1/655/1 → 1501/1/1163/1。停止桌面 mpv 后仍有 HDMI，按第 150 项命令清场，caller_stop，队列归零，设备释放。

### 163　HDMI 1080p60 PCM44100 → RTSP H.264 1080p30 CBR 8Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /dev/shm/game.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
m=/home/tang/mediamtx-hdmi-v1.22.1; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo $srv; sleep 1; tail -3 "$d/server.log"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1; tail -4 "$d/server.log"; grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win163- --snapshot-format=jpg --rtsp-tcp rtsp://192.168.130.229:8554/hdmi
```

2026-12-18，mpv 179093/179097，MediaMTX 1275093，CLI 1275152，VLC 36980。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=2872 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/60.8/30208/35/195 → 24/59.5/30472/35/198 → 36/60.0/30472/34/198，48 filtered_phase_ns=22676 filtered_frequency_ppm=0。VLC TCP 1080p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 389/0/677/0 → 760/0/1209/0。停止桌面 mpv 后仍有 HDMI，按第 150 项命令清场，caller_stop，队列归零，设备释放。

### 164　HDMI 1080p60 PCM44100 → RTSP H.264 1080p30 VBR 4/8/12Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /dev/shm/game.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
m=/home/tang/mediamtx-hdmi-v1.22.1; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo $srv; sleep 1; tail -3 "$d/server.log"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1; tail -4 "$d/server.log"; grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win164- --snapshot-format=jpg --rtsp-tcp rtsp://192.168.130.229:8554/hdmi
```

2026-12-18，mpv 190315/190319，MediaMTX 1284521，CLI 1284546，VLC 9692。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=2795 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/56.8/30236/37/189 → 23/58.0/30500/34/190 → 35/57.6/30500/35/190，47 filtered_phase_ns=22676 filtered_frequency_ppm=0。VLC TCP 1080p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 326/0/587/1 → 697/0/1118/1。停止桌面 mpv 后仍有 HDMI，按第 150 项命令清场，caller_stop，队列归零，设备释放。

### 165　记录 HDMI → RTSP 1080p30 | H.265 | CBR | AV 失败

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /dev/shm/game.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
m=/home/tang/mediamtx-hdmi-v1.22.1; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo $srv; sleep 1; tail -3 "$d/server.log"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1; tail -4 "$d/server.log"; grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win165- --snapshot-format=jpg --rtsp-tcp rtsp://192.168.130.229:8554/hdmi
```

2026-12-18，mpv 201382/201386，MediaMTX 1291075，CLI 1291087，VLC 39864。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=2353 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/69.0/30028/35/195 → 25/61.0/30292/35/196 → 39/59.3/30292/35/196，40 filtered_phase_ns=22676 filtered_frequency_ppm=0。VLC TCP 1080p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 285/5/641/0 → 626/5/1117/0。约 39 秒 CLI 失败，IoFailure: HDMI VIDIOC_QUERY_DV_TIMINGS (native=22)，事后 v4l2-ctl -d /dev/video11 --query-dv-timings 返回 1080p60。

### 166　核对 HDMI 非流式时序查询耗时与返回值

```sh
python3 - <<'PY'
import os,fcntl,struct,time,collections
fd=os.open('/dev/video11',os.O_RDWR|os.O_NONBLOCK)
print('pid',os.getpid(),flush=True)
t=time.monotonic()
def read():
    buf=bytearray(132)
    try:
        fcntl.ioctl(fd,0x80845663,buf)
        return struct.unpack_from('=II8xQ',buf,4)
    except OSError as e:
        return e.errno
counts=collections.Counter()
for i in range(60000):
    x=read()
    if type(x)==int:
        if i==0 and x!=22: raise RuntimeError(x)
        x=(x,read())
    counts[x]+=1
print(time.monotonic()-t,counts.most_common(6))
os.close(fd)
PY
```

2026-12-18，板端 PID 1297729，内核 5.10.110-g1cf46ce40714-dirty，独立查询 60000 次耗时 475.692 秒，平均 7.93 ms，全部 1920×1080、148500000 Hz。/proc/1297729/stack 见 hdmirx_query_dv_timings → tx_5v_power_present。无采集、编码与输出，无法排除流式采集时的无效时序。进程正常结束，无临时文件。

### 167　HDMI 1080p60 PCM44100 → RTSP H.265 1080p30 CBR 8Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /dev/shm/game.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
m=/home/tang/mediamtx-hdmi-v1.22.1; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo $srv; sleep 1; tail -3 "$d/server.log"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1; tail -4 "$d/server.log"; grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win167- --snapshot-format=jpg --rtsp-tcp rtsp://192.168.130.229:8554/hdmi
```

2026-12-18，mpv 286128/286132，MediaMTX 1329181，CLI 1329193，VLC 29348。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=2796 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/66.2/30200/34/194 → 22/62.1/30464/34/194 → 34/59.9/30464/36/194，47 filtered_phase_ns=0 filtered_frequency_ppm=0。VLC TCP 1080p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 274/5/570/1 → 645/5/1101/1。停止桌面 mpv 后仍有 HDMI，按第 150 项命令清场，caller_stop，队列归零，设备释放。

### 168　HDMI 1080p60 PCM44100 → RTSP H.265 1080p30 VBR 4/8/12Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /dev/shm/game.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
m=/home/tang/mediamtx-hdmi-v1.22.1; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo $srv; sleep 1; tail -3 "$d/server.log"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1; tail -4 "$d/server.log"; grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win168- --snapshot-format=jpg --rtsp-tcp rtsp://192.168.130.229:8554/hdmi
```

2026-12-18，mpv 296565/296573，MediaMTX 1333769，CLI 1333802，VLC 40020。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=3336 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/72.4/30712/33/194 → 26/60.5/31348/33/195 → 41/60.0/31612/34/195，56 filtered_phase_ns=0 filtered_frequency_ppm=0。VLC TCP 1080p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 489/0/822/1 → 857/0/1352/1。停止桌面 mpv 后仍有 HDMI，按第 150 项命令清场，caller_stop，队列归零，设备释放。

### 169　HDMI 1080p60 PCM44100 → TS/UDP H.264 720p60 CBR 8Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /dev/shm/game.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win169- --snapshot-format=jpg udp://@:45386
```

2026-12-18，55.83 秒，mpv 315330/315334，CLI 1341855，VLC 6832。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=3351 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/87.0/30524/44/208 → 28/79.5/31052/45/209 → 41/79.6/31052/44/210，57 filtered_phase_ns=22676 filtered_frequency_ppm=0。VLC UDP 720p60 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 923/5/706/0 → 1771/5/1315/0。停止桌面 mpv 后仍有 HDMI，按第 150 项方式按 PID 清场（无服务器），caller_stop，队列归零，设备释放。

### 170　HDMI 1080p60 PCM44100 → TS/UDP H.264 720p60 VBR 4/8/12Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /dev/shm/game.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 60 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win170- --snapshot-format=jpg udp://@:45386
```

2026-12-18，49.08 秒，mpv 328145/328149，CLI 1347168，VLC 40168。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=2946 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/75.8/30196/46/217 → 24/80.2/30460/46/218 → 37/79.8/30460/45/219，50 filtered_phase_ns=0 filtered_frequency_ppm=0。VLC UDP 720p60 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 768/5/615/0 → 1569/5/1190/0。停止桌面 mpv 后仍有 HDMI，按第 150 项方式按 PID 清场（无服务器），caller_stop，队列归零，设备释放。

### 171　记录 HDMI → TS/UDP 720p60 | H.265 | CBR | AV 失败

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /dev/shm/game.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win171- --snapshot-format=jpg udp://@:45386
```

2026-12-18，35.45 秒，mpv 341685/341689，CLI 1355388，VLC 40276。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=2128 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/77.8/30464/46/211 → 24/75.9/30992/44/212，37 filtered_phase_ns=22676 filtered_frequency_ppm=0。VLC UDP 720p60 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 830/5/660/0 → 1315/5/1008/0。CLI 自行退出 1，IoFailure: HDMI VIDIOC_QUERY_DV_TIMINGS (native=22)，最终队列峰 213、退出归零。事后 v4l2-ctl -d /dev/video11 --query-dv-timings 为 1080p60，dmesg -T 只见收帧与停流。

### 172　诊断 HDMI → TS/UDP H.265 720p60 CBR 8Mbps 并发时序查询期间 PCM 失败

```sh
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"
cat > "$d/m.cpp" <<'EOF'
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <poll.h>
#include <cstdio>
#include <cerrno>
#include <chrono>
extern "C" int __real_ioctl(int,unsigned long,void*);
extern "C" int __wrap_ioctl(int fd,unsigned long req,void* arg){
 if(req!=VIDIOC_QUERY_DV_TIMINGS)return __real_ioctl(fd,req,arg);
 using namespace std::chrono;
 auto start=steady_clock::now();
 int r=__real_ioctl(fd,req,arg), e=errno;
 static unsigned count;
 if(++count%100==1)fprintf(stderr,"PROBES %u\n",count);
 if(r<0&&e==EINVAL){
  auto mid=steady_clock::now();
  pollfd p{fd,POLLIN|POLLPRI,0};
  poll(&p,1,0);
  v4l2_dv_timings t{};
  int rr=__real_ioctl(fd,req,&t),ee=errno;
  auto end=steady_clock::now();
  fprintf(stderr,"INVALID %u us=%ld poll=%d check=%d errno=%d\n",count,long(duration_cast<microseconds>(mid-start).count()),p.revents,rr,rr?ee:0);
  fprintf(stderr,"TIMING %ux%u %llu us=%ld\n",t.bt.width,t.bt.height,t.bt.pixelclock,long(duration_cast<microseconds>(end-mid).count()));
 }
 errno=e;return r;
}
EOF
(cd out/build/rk-release && g++ -std=gnu++20 -O3 -DNDEBUG -I../../../src -I../../../include -I../../../3rds/include -I/home/tang/ffmpeg-rkmpp-bfe755c0/include "$d/m.cpp" CMakeFiles/media_transcode_realtime_video_cli.dir/tools/realtime_video_cli/*.o -Wl,--wrap=ioctl libmedia_transcode_realtime_application.a libmedia_transcode_core.a /usr/lib/aarch64-linux-gnu/libasound.so.2 /usr/local/lib/aarch64-linux-gnu/librga.so /home/tang/ffmpeg-rkmpp-bfe755c0/lib/lib{avfilter,avcodec,avformat,avutil,swscale,swresample}.so -lpthread -ldl -o "$d/observe"); echo build=$?; ls -l "$d"
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo "board=$d"; "$d/observe" --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win172- --snapshot-format=jpg udp://@:45386
python3 - <<'PY'
import os,fcntl,struct,time,collections
fd=os.open('/dev/video11',os.O_RDWR|os.O_NONBLOCK)
print('pid',os.getpid(),flush=True)
t=time.monotonic()
def read():
    buf=bytearray(132)
    try:
        fcntl.ioctl(fd,0x80845663,buf)
        return struct.unpack_from('=II8xQ',buf,4)
    except OSError as e:
        return e.errno
counts=collections.Counter()
for i in range(1500):
    x=read()
    if type(x)==int:
        x=(x,read())
    counts[x]+=1
print(time.monotonic()-t,counts.most_common(6))
os.close(fd)
PY
```

2026-12-21，Windows 9b12e52e 同步最新 master 网络规划到 .229 /home/tang/MediaTranscode，忽略换行差异核对 2072 个文件一致。mtenv on、ffenv on（/home/tang/ffmpeg-rkmpp-bfe755c0），8 核重编 out/build/rk-release/media_transcode_realtime_video_cli。仅诊断用 /dev/shm/hdmi.e5VAnH/observe。mpv 289162/289166，CLI 3177022，VLC 32612。HEVC CBR 8Mbps 720p60 AAC 44.1kHz 双声道。5/37/61/91 秒 CPU 85.6/79.8/81.3/80.9%，RSS 30628/30892/30892/31156 KiB，队列 45/45/43/45。两次快照动作变化，显示 2203→3804，音频 1691→2840，丢失 16/54 未增加。另开 PID 3183042 查询 1500 次均为 1080p60，耗时 11.93 秒，期间 CLI 退出 1，query capture timestamp: Broken pipe (native=32)。总计 110.23 秒 6540 帧，序号连续，108 次相位与频偏均零，峰队列 284，结束归零，设备释放。未见 EINVAL，并发查询存在干扰，不能作为正式链路通过依据。

### 173　HDMI 1080p60 PCM44100 → TS/UDP H.265 720p60 CBR 8Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win173- --snapshot-format=jpg udp://@:45386
```

2026-12-21，9b12e52e，61.33 秒，mpv 316972/316976，CLI 3197331，VLC 6272。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=3681 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/82.6/30296/44/209 → 20/82.2/30824/44/211 → 41/80.3/30824/45/211，62 filtered_phase_ns=1 filtered_frequency_ppm=0。VLC UDP 720p60 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 1066/5/896/44 → 2202/5/1711/44。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 174　HDMI 1080p60 PCM44100 → TS/UDP H.265 720p60 VBR 4/8/12Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win174- --snapshot-format=jpg udp://@:45386
```

2026-12-21，9b12e52e，55.33 秒，mpv 330358/330362，CLI 3203507，VLC 34604。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=3321 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 6/64.0/30224/48/215 → 20/77.8/30752/46/219 → 37/81.4/30752/46/219，56 filtered_phase_ns=0 filtered_frequency_ppm=0。VLC UDP 720p60 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 1137/5/877/0 → 2381/5/1769/0。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 175　HDMI 1080p60 PCM44100 → TS/UDP H.264 720p30 CBR 8Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win175- --snapshot-format=jpg udp://@:45386
```

2026-12-21，9b12e52e，58.30 秒，mpv 342772/342784，CLI 3209178，VLC 35620。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=3499 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/71.6/30560/33/213 → 19/71.8/30824/33/214 → 37/74.2/30824/34/215，59 filtered_phase_ns=0 filtered_frequency_ppm=0。VLC UDP 720p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 596/1/921/0 → 1232/1/1834/0。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 176　HDMI 1080p60 PCM44100 → TS/UDP H.264 720p30 VBR 4/8/12Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win176- --snapshot-format=jpg udp://@:45386
```

2026-12-21，9b12e52e，49.83 秒，mpv 354993/354997，CLI 3214989，VLC 2380。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=2991 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/78.8/30864/36/219 → 15/75.2/31440/35/222 → 32/75.0/31440/37/222，51 filtered_phase_ns=22676 filtered_frequency_ppm=0。VLC UDP 720p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 559/1/828/0 → 1109/1/1619/0。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 177　HDMI 1080p60 PCM44100 → TS/UDP H.265 720p30 CBR 8Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win177- --snapshot-format=jpg udp://@:45386
```

2026-12-21，9b12e52e，40.85 秒，mpv 365898/365902，CLI 3220023，VLC 13436。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=2452 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/71.6/30904/33/212 → 13/74.4/30904/34/213 → 25/74.8/31168/34/214，42 filtered_phase_ns=22676 filtered_frequency_ppm=0。VLC UDP 720p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 376/0/625/0 → 797/0/1230/0。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 178　HDMI 1080p60 PCM44100 → TS/UDP H.265 720p30 VBR 4/8/12Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win178- --snapshot-format=jpg udp://@:45386
```

2026-12-21，9b12e52e，50.83 秒，mpv 375830/375834，CLI 3224550，VLC 32400。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=3051 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/73.6/30344/35/213 → 21/71.8/30872/35/217 → 37/73.0/30872/35/217，52 filtered_phase_ns=0 filtered_frequency_ppm=0。VLC UDP 720p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 521/1/777/0 → 935/1/1371/0。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 179　HDMI 1080p60 PCM44100 → TS/UDP H.264 1080p60 CBR 8Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win179- --snapshot-format=jpg udp://@:45386
```

2026-12-21，9b12e52e，53.33 秒，mpv 387145/387149，CLI 3229611，VLC 32972。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=3201 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/83.0/30348/50/221 → 18/77.2/30876/50/224 → 34/78.4/30876/51/225，54 filtered_phase_ns=0 filtered_frequency_ppm=0。VLC UDP 1080p60 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 962/5/751/0 → 2007/5/1501/0。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 180　HDMI 1080p60 PCM44100 → TS/UDP H.264 1080p60 VBR 4/8/12Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win180- --snapshot-format=jpg udp://@:45386
```

2026-12-21，9b12e52e，49.30 秒，mpv 399069/399080，CLI 3234914，VLC 28888。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=2959 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/79.8/30352/52/232 → 17/78.1/30880/53/235 → 34/77.5/30880/52/235，50 filtered_phase_ns=22676 filtered_frequency_ppm=0。VLC UDP 1080p60 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 1041/5/812/0 → 2070/5/1551/0。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 181　HDMI 1080p60 PCM44100 → TS/UDP H.265 1080p60 CBR 8Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win181- --snapshot-format=jpg udp://@:45386
```

2026-12-21，9b12e52e，53.60 秒，mpv 409973/409977，CLI 3239707，VLC 35188。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=3217 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/67.0/30124/51/222 → 17/76.0/30124/51/223 → 37/79.2/30652/50/224，54 filtered_phase_ns=22676 filtered_frequency_ppm=0。VLC UDP 1080p60 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 1194/4/943/0 → 2241/4/1695/0。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 182　HDMI 1080p60 PCM44100 → TS/UDP H.265 1080p60 VBR 4/8/12Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 60 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win182- --snapshot-format=jpg udp://@:45386
```

2026-12-21，9b12e52e，51.33 秒，mpv 420727/420731，CLI 3244802，VLC 31428。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=3081 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/78.6/30796/53/238 → 13/81.0/30796/52/238 → 36/78.9/31060/52/242，52 filtered_phase_ns=22676 filtered_frequency_ppm=0。VLC UDP 1080p60 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 1262/5/984/0 → 2295/5/1725/0。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 183　HDMI 1080p60 PCM44100 → TS/UDP H.264 1080p30 CBR 8Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win183- --snapshot-format=jpg udp://@:45386
```

2026-12-21，9b12e52e，65.83 秒，mpv 432833/432837，CLI 3250290，VLC 29844。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=3951 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/69.8/30480/35/211 → 26/68.9/31320/35/216 → 40/72.3/31320/33/216，67 filtered_phase_ns=22676 filtered_frequency_ppm=0。VLC UDP 1080p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 446/0/736/0 → 1066/0/1626/0。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 184　HDMI 1080p60 PCM44100 → TS/UDP H.264 1080p30 VBR 4/8/12Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win184- --snapshot-format=jpg udp://@:45386
```

2026-12-21，9b12e52e，44.33 秒，mpv 445938/445942，CLI 3256314，VLC 13240。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=2661 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/66.0/30868/37/222 → 15/72.1/31180/37/226 → 34/71.6/31180/37/227，45 filtered_phase_ns=22676 filtered_frequency_ppm=0。VLC UDP 1080p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 473/0/770/0 → 909/0/1396/0。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 185　HDMI 1080p60 PCM44100 → TS/UDP H.265 1080p30 CBR 8Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win185- --snapshot-format=jpg udp://@:45386
```

2026-12-21，9b12e52e，47.33 秒，mpv 456818/456824，CLI 3266208，VLC 18712。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=2841 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/62.2/30096/37/214 → 18/68.3/31152/35/216 → 33/68.9/31152/36/217，48 filtered_phase_ns=22676 filtered_frequency_ppm=0。VLC UDP 1080p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 469/1/710/0 → 906/1/1337/0。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 186　HDMI 1080p60 PCM44100 → TS/UDP H.265 1080p30 VBR 4/8/12Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win186- --snapshot-format=jpg udp://@:45386
```

2026-12-21，9b12e52e，50.10 秒，mpv 468294/468298，CLI 3273688，VLC 23296。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=3007 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/74.0/30616/37/215 → 19/71.7/30928/38/219 → 38/71.9/31720/35/219，51 filtered_phase_ns=0 filtered_frequency_ppm=0。VLC UDP 1080p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 472/0/778/0 → 970/0/1492/0。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 187　记录 HDMI → TS/RTP H.264 720p60 CBR 8Mbps VLC 统计缺失

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win187- --snapshot-format=jpg rtp://@:45386
```

2026-12-21，9b12e52e，52.10 秒，mpv 485754/485758，CLI 3281774，VLC 30940。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=3127 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/84.8/30608/47/219 → 17/82.2/31136/44/219 → 37/81.7/31400/45/220，53 filtered_phase_ns=22676 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 720p60 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 0/0/0/0 → 0/0/0/0。VLC HTTP 计数全零不可用，不能推断丢失。板端 drm_prime=3115，音频提交 2242，发送 43941，未提交超期 0。caller_stop，设备释放。补测接收侧 PID 后再计入矩阵。

### 188　HDMI 1080p60 PCM44100 → TS/RTP H.264 720p60 CBR 8Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win188- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:12 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
```

2026-12-21，9b12e52e，56.33 秒，mpv 503387/503391，CLI 3290313，VLC 36812。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=3381 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/77.8/31200/46/214 → 20/79.8/31464/48/216 → 40/81.1/31464/46/217，57 filtered_phase_ns=22676 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 720p60 AAC 44100 双声道，快照动作变化。VLC HTTP 全零不可用，不能据此判断丢失。接收端按 4 秒区间统计含视频/音频 PID 的包 3283/172 → 3373/172 → 3331/172。板端发送/超期未提交/逾期提交/DRM 帧/音频提交 47942/0/0/3368/2424。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 189　HDMI 1080p60 PCM44100 → TS/RTP H.264 720p60 VBR 4/8/12Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 60 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win189- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:12 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
```

2026-12-21，9b12e52e，57.08 秒，mpv 516642/516652，CLI 3296660，VLC 35064。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=3426 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/91.2/31172/48/222 → 19/85.5/31172/47/224 → 40/85.0/31804/48/226，58 filtered_phase_ns=0 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 720p60 AAC 44100 双声道，快照动作变化。VLC HTTP 全零不可用，不能据此判断丢失。接收端按 4 秒区间（末段可不足 4 秒）统计含视频/音频 PID 的包 3785/172 → 3646/173 → 3891/173 → 72/3。板端发送/超期未提交/逾期提交/DRM 帧/音频提交 54834/0/0/3412/2457。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 190　HDMI 1080p60 PCM44100 → TS/RTP H.265 720p60 CBR 8Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win190- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:12 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
```

2026-12-21，9b12e52e，50.80 秒，mpv 529789/529802，CLI 3303176，VLC 35804。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=3049 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/73.6/30180/45/212 → 19/77.2/30708/47/212 → 36/79.0/30708/44/213，52 filtered_phase_ns=0 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 720p60 AAC 44100 双声道，快照动作变化。采样总长 12.003328 秒。VLC HTTP 全零不可用，不能据此判断丢失。接收端按 4 秒区间（末段可不足 4 秒）统计含视频/音频 PID 的包 3290/172 → 3257/172 → 3237/173 → 7/0。板端发送/超期未提交/逾期提交/DRM 帧/音频提交 42530/0/0/3036/2186。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 191　HDMI 1080p60 PCM44100 → TS/RTP H.265 720p60 VBR 4/8/12Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win191- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:12 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
```

2026-12-21，9b12e52e，48.08 秒，mpv 541584/541594，CLI 3309758，VLC 34340。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=2886 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/78.0/31108/48/226 → 14/81.2/31372/46/227 → 36/80.4/31372/47/229，49 filtered_phase_ns=0 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 720p60 AAC 44100 双声道，快照动作变化。采样总长 12.049982 秒。VLC HTTP 全零不可用，不能据此判断丢失。接收端按 4 秒区间（末段可不足 4 秒）统计含视频/音频 PID 的包 3779/173 → 3706/173 → 3966/172 → 43/2。板端发送/超期未提交/逾期提交/DRM 帧/音频提交 45882/0/0/2872/2069。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 192　HDMI 1080p60 PCM44100 → TS/RTP H.264 720p30 CBR 8Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win192- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:12 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
```

2026-12-21，9b12e52e，42.82 秒，mpv 551967/551971，CLI 3315638，VLC 36156。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=2570 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/70.8/31428/33/215 → 14/73.5/31692/35/216 → 32/73.2/31956/35/217，44 filtered_phase_ns=0 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 720p30 AAC 44100 双声道，快照动作变化。采样总长 11.972371 秒。VLC HTTP 全零不可用，不能据此判断丢失。接收端按 4 秒区间（末段可不足 4 秒）统计含视频/音频 PID 的包 3314/174 → 3113/172 → 3282/171。板端发送/超期未提交/逾期提交/DRM 帧/音频提交 35539/0/0/1284/1843。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 193　HDMI 1080p60 PCM44100 → TS/RTP H.264 720p30 VBR 4/8/12Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win193- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:12 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
```

2026-12-21，9b12e52e，47.62 秒，mpv 562502/562506，CLI 3321874，VLC 33992。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=2858 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/82.4/31768/35/225 → 17/77.1/32032/34/228 → 34/77.9/32032/34/229，49 filtered_phase_ns=22676 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 720p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 0/0/73/0 → 0/0/73/0。采样总长 12.092921 秒。VLC HTTP 计数停滞，不能据此判断丢失。接收端按 4 秒区间（末段可不足 4 秒）统计含视频/音频 PID 的包 3877/172 → 3703/174 → 3529/172 → 55/4。板端发送/超期未提交/逾期提交/DRM 帧/音频提交 43524/0/0/1427/2049。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 194　记录 HDMI → TS/RTP H.265 720p30 CBR 8Mbps 时序查询 EINVAL 失败

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win194- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:12 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
```

2026-12-21，9b12e52e，39.62 秒，mpv 572688/572692，CLI 3327353，VLC 7140。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=2378 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/79.0/31536/33/214 → 20/77.8/31536/33/216，41 filtered_phase_ns=0 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 720p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 0/0/77/0 → 0/0/77/0。VLC HTTP 计数不可用，接收端视频/音频 PID 分段包数 3347/173 → 3069/173 → 3237/172 → 43/1。运行时 IoFailure: HDMI VIDIOC_QUERY_DV_TIMINGS (native=22)，队列峰 217，退出归零，设备释放。发送 33963，超期 0，编码器执行 1189 次，音频提交 1705 次。事后 v4l2-ctl -d /dev/video11 --query-dv-timings 为 1080p60，内核日志无失锁。

### 195　诊断 HDMI → TS/RTP H.265 720p30 CBR 8Mbps 时序查询次数

```sh
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"
cat > "$d/m.cpp" <<'EOF'
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <poll.h>
#include <cstdio>
#include <cerrno>
#include <chrono>
extern "C" int __real_ioctl(int,unsigned long,void*);
extern "C" int __wrap_ioctl(int fd,unsigned long req,void* arg){
 if(req!=VIDIOC_QUERY_DV_TIMINGS)return __real_ioctl(fd,req,arg);
 using namespace std::chrono;
 auto start=steady_clock::now();
 int r=__real_ioctl(fd,req,arg), e=errno;
 static unsigned count;
 if(++count)fprintf(stderr,"PROBES %u us=%ld\n",count,long(duration_cast<microseconds>(steady_clock::now()-start).count()));
 if(r<0&&e==EINVAL){
  auto mid=steady_clock::now();
  pollfd p{fd,POLLIN|POLLPRI,0};
  poll(&p,1,0);
  v4l2_dv_timings t{};
  int rr=__real_ioctl(fd,req,&t),ee=errno;
  auto end=steady_clock::now();
  fprintf(stderr,"INVALID %u us=%ld poll=%d check=%d errno=%d\n",count,long(duration_cast<microseconds>(mid-start).count()),p.revents,rr,rr?ee:0);
  fprintf(stderr,"TIMING %ux%u %llu us=%ld\n",t.bt.width,t.bt.height,t.bt.pixelclock,long(duration_cast<microseconds>(end-mid).count()));
 }
 errno=e;return r;
}
EOF
(cd out/build/rk-release && g++ -std=gnu++20 -O3 -DNDEBUG -I../../../src -I../../../include -I../../../3rds/include -I/home/tang/ffmpeg-rkmpp-bfe755c0/include "$d/m.cpp" CMakeFiles/media_transcode_realtime_video_cli.dir/tools/realtime_video_cli/*.o -Wl,--wrap=ioctl libmedia_transcode_realtime_application.a libmedia_transcode_core.a /usr/lib/aarch64-linux-gnu/libasound.so.2 /usr/local/lib/aarch64-linux-gnu/librga.so /home/tang/ffmpeg-rkmpp-bfe755c0/lib/lib{avfilter,avcodec,avformat,avutil,swscale,swresample}.so -lpthread -ldl -o "$d/observe"); echo build=$?; ls -l "$d"
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo "board=$d"; "$d/observe" --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win195- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:12 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
```

2026-12-21，9b12e52e，152.87 秒，mpv 588982/588986，CLI 3334927，VLC 32348。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=9173 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/90.8/30596/33/216 → 15/84.7/31228/32/217 → 42/79.7/31492/33/220 → 52/79.0/31492/32/220 → 62/78.5/31492/33/220 → 72/78.3/31756/32/220 → 102/71.8/32284/31/224 → 112/70.3/32284/33/224 → 123/68.4/32284/32/224 → 133/67.4/32548/36/224 → 143/66.5/32548/37/224 → 153/65.7/32548/35/224 → 153/65.8/32548/35/224，153 filtered_phase_ns=22676 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 720p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 0/0/0/0 → 0/0/0/0。VLC HTTP 计数不可用，接收端视频/音频 PID 分段包数 3351/173 → 3216/173 → 3222/173 → 32/1。临时链接程序 /dev/shm/hdmi.PmKXpD/observe 仅观测到 7 次查询，未复现 EINVAL。桌面 mpv 和 VLC 在采集结束前停止，后段仅板端采集，发送 86380，超期 0。caller_stop，设备空闲。不计正式验收。

### 196　HDMI 1080p60 PCM44100 → TS/RTP H.265 720p30 CBR 8Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win196- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:12 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
```

2026-12-21，9b12e52e，59.08 秒，mpv 611267/611271，CLI 3345575，VLC 37128。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=3546 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/64.0/31664/33/212 → 16/74.1/31928/32/213 → 43/73.9/31928/32/213，60 filtered_phase_ns=0 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 720p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 0/0/60/0 → 0/0/60/0。采样总长 12.056104 秒。VLC HTTP 计数停滞，不能据此判断丢失。接收端按 4 秒区间（末段可不足 4 秒）统计含视频/音频 PID 的包 3237/173 → 3242/172 → 3230/174 → 32/2。板端发送/超期未提交/逾期提交/DRM 帧/音频提交 46048/0/0/1772/2544。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 197　HDMI 1080p60 PCM44100 → TS/RTP H.265 720p30 VBR 4/8/12Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win197- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:12 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
```

2026-12-21，9b12e52e，45.82 秒，mpv 622913/622920，CLI 3351217，VLC 28568。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=2750 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/73.8/31384/33/218 → 16/71.3/31384/34/221 → 33/75.5/31912/34/223，47 filtered_phase_ns=22676 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 720p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 0/0/0/0 → 0/0/0/0。采样总长 11.999520 秒。VLC HTTP 计数停滞，不能据此判断丢失。接收端按 4 秒区间（末段可不足 4 秒）统计含视频/音频 PID 的包 3659/173 → 3759/173 → 3762/172。板端发送/超期未提交/逾期提交/DRM 帧/音频提交 41871/0/0/1373/1972。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 198　HDMI 1080p60 PCM44100 → TS/RTP H.264 1080p60 CBR 8Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win198- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:12 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
```

2026-12-21，9b12e52e，47.57 秒，mpv 633411/633415，CLI 3355843，VLC 32944。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=2855 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/71.4/30172/50/228 → 14/76.6/30172/50/229 → 35/78.5/30700/50/231，49 filtered_phase_ns=1 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 1080p60 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 0/0/0/0 → 0/0/0/0。采样总长 12.021463 秒。VLC HTTP 计数停滞，不能据此判断丢失。接收端按 4 秒区间（末段可不足 4 秒）统计含视频/音频 PID 的包 3352/173 → 3256/173 → 3291/172 → 12/1。板端发送/超期未提交/逾期提交/DRM 帧/音频提交 41563/0/0/2855/2048。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 199　HDMI 1080p60 PCM44100 → TS/RTP H.264 1080p60 VBR 4/8/12Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win199- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:12 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
```

2026-12-21，9b12e52e，50.57 秒，mpv 643611/643615，CLI 3360662，VLC 6844。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=3035 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/76.0/30964/50/233 → 16/75.1/31492/53/235 → 39/77.8/31860/51/235，52 filtered_phase_ns=22676 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 1080p60 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 0/0/0/0 → 0/0/0/0。采样总长 11.991551 秒。VLC HTTP 计数停滞，不能据此判断丢失。接收端按 4 秒区间（末段可不足 4 秒）统计含视频/音频 PID 的包 3845/172 → 3648/173 → 3864/172。板端发送/超期未提交/逾期提交/DRM 帧/音频提交 49363/0/0/3034/2176。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 200　HDMI 1080p60 PCM44100 → TS/RTP H.265 1080p60 CBR 8Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win200- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:12 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
```

2026-12-21，9b12e52e，46.33 秒，mpv 654062/654071，CLI 3365542，VLC 28652。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=2781 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/79.2/30632/49/224 → 14/82.3/30632/49/227 → 34/78.0/30632/50/228，47 filtered_phase_ns=1 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 1080p60 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 0/0/0/0 → 0/0/0/0。采样总长 12.071251 秒。VLC HTTP 计数停滞，不能据此判断丢失。接收端按 4 秒区间（末段可不足 4 秒）统计含视频/音频 PID 的包 3287/173 → 3331/173 → 3309/172 → 55/3。板端发送/超期未提交/逾期提交/DRM 帧/音频提交 40472/0/0/2780/1993。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 201　HDMI 1080p60 PCM44100 → TS/RTP H.265 1080p60 VBR 4/8/12Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 60 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win201- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:12 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
```

2026-12-21，9b12e52e，48.80 秒，mpv 664399/664403，CLI 3370152，VLC 31428。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=2929 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/70.4/30992/52/238 → 17/79.0/31256/53/240 → 36/78.1/31624/52/240，50 filtered_phase_ns=1 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 1080p60 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 0/0/0/0 → 0/0/0/0。采样总长 12.031131 秒。VLC HTTP 计数停滞，不能据此判断丢失。接收端按 4 秒区间（末段可不足 4 秒）统计含视频/音频 PID 的包 3807/172 → 3674/173 → 3717/172 → 53/1。板端发送/超期未提交/逾期提交/DRM 帧/音频提交 47934/0/0/2929/2101。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 202　HDMI 1080p60 PCM44100 → TS/RTP H.264 1080p30 CBR 8Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win202- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:12 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
```

2026-12-21，9b12e52e，46.35 秒，mpv 674985/674989，CLI 3375217，VLC 37608。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=2782 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/89.4/30620/35/207 → 16/77.8/30988/37/209 → 34/75.5/31780/37/209，47 filtered_phase_ns=22676 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 1080p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 0/0/66/0 → 0/0/66/0。采样总长 12.064314 秒。VLC HTTP 计数停滞，不能据此判断丢失。接收端按 4 秒区间（末段可不足 4 秒）统计含视频/音频 PID 的包 3304/173 → 3127/172 → 3196/173 → 50/3。板端发送/超期未提交/逾期提交/DRM 帧/音频提交 38871/0/0/1391/1995。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 203　HDMI 1080p60 PCM44100 → TS/RTP H.264 1080p30 VBR 4/8/12Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win203- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:12 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
```

2026-12-21，9b12e52e，49.58 秒，mpv 684965/684969，CLI 3379789，VLC 30028。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=2976 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/74.2/31228/37/227 → 15/77.0/31492/35/229 → 35/75.0/31756/37/230，51 filtered_phase_ns=22676 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 1080p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 0/0/67/0 → 0/0/67/0。采样总长 11.997073 秒。VLC HTTP 计数停滞，不能据此判断丢失。接收端按 4 秒区间（末段可不足 4 秒）统计含视频/音频 PID 的包 3712/174 → 3554/172 → 3790/172。板端发送/超期未提交/逾期提交/DRM 帧/音频提交 46066/0/0/1488/2133。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 204　HDMI 1080p60 PCM44100 → TS/RTP H.265 1080p30 CBR 8Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win204- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:12 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
```

2026-12-21，9b12e52e，52.33 秒，mpv 695688/695692，CLI 3384425，VLC 35868。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=3141 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/64.2/30432/36/219 → 17/74.2/31592/38/221 → 41/73.2/31592/35/221，53 filtered_phase_ns=0 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 1080p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 0/0/71/0 → 0/0/71/0。采样总长 12.063293 秒。VLC HTTP 计数停滞，不能据此判断丢失。接收端按 4 秒区间（末段可不足 4 秒）统计含视频/音频 PID 的包 3266/172 → 3218/172 → 3236/173 → 38/3。板端发送/超期未提交/逾期提交/DRM 帧/音频提交 43916/0/0/1570/2252。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 205　记录 HDMI → TS/RTP H.265 1080p30 VBR 4/8/12Mbps 时序查询 EINVAL

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win205- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:12 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
```

2026-12-21，9b12e52e，33.55 秒，mpv 707006/707010，CLI 3389546，VLC 37804。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=2014 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/67.2/31864/35/224 → 16/71.4/31864/35/224，35 filtered_phase_ns=1 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 1080p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 0/0/0/0 → 0/0/0/0。VLC HTTP 计数不可用，接收端视频/音频 PID 分段包数 3657/174 → 3613/172 → 3848/172 → 40/2。CLI 自行退出 1，IoFailure: HDMI VIDIOC_QUERY_DV_TIMINGS (native=22)，编码器执行 1007 次，发送 32187，超期 0，队列峰 225，退出归零，设备空闲。事后 v4l2-ctl -d /dev/video11 --query-dv-timings 返回 1080p60。错误不限于 CBR。

### 206　核对 HDMI → TS/RTP H.265 1080p30 VBR 4/8/12Mbps 时序查询耗时

```sh
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"
cat > "$d/m.cpp" <<'EOF'
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <poll.h>
#include <cstdio>
#include <cerrno>
#include <chrono>
extern "C" int __real_ioctl(int,unsigned long,void*);
extern "C" int __wrap_ioctl(int fd,unsigned long req,void* arg){
 if(req!=VIDIOC_QUERY_DV_TIMINGS)return __real_ioctl(fd,req,arg);
 using namespace std::chrono;
 auto start=steady_clock::now();
 int r=__real_ioctl(fd,req,arg), e=errno;
 static unsigned count;
 if(++count)fprintf(stderr,"PROBES %u us=%ld\n",count,long(duration_cast<microseconds>(steady_clock::now()-start).count()));
 if(r<0&&e==EINVAL){
  auto mid=steady_clock::now();
  pollfd p{fd,POLLIN|POLLPRI,0};
  poll(&p,1,0);
  v4l2_dv_timings t{};
  int rr=__real_ioctl(fd,req,&t),ee=errno;
  auto end=steady_clock::now();
  fprintf(stderr,"INVALID %u us=%ld poll=%d check=%d errno=%d\n",count,long(duration_cast<microseconds>(mid-start).count()),p.revents,rr,rr?ee:0);
  fprintf(stderr,"TIMING %ux%u %llu us=%ld\n",t.bt.width,t.bt.height,t.bt.pixelclock,long(duration_cast<microseconds>(end-mid).count()));
 }
 errno=e;return r;
}
EOF
(cd out/build/rk-release && g++ -std=gnu++20 -O3 -DNDEBUG -I../../../src -I../../../include -I../../../3rds/include -I/home/tang/ffmpeg-rkmpp-bfe755c0/include "$d/m.cpp" CMakeFiles/media_transcode_realtime_video_cli.dir/tools/realtime_video_cli/*.o -Wl,--wrap=ioctl libmedia_transcode_realtime_application.a libmedia_transcode_core.a /usr/lib/aarch64-linux-gnu/libasound.so.2 /usr/local/lib/aarch64-linux-gnu/librga.so /home/tang/ffmpeg-rkmpp-bfe755c0/lib/lib{avfilter,avcodec,avformat,avutil,swscale,swresample}.so -lpthread -ldl -o "$d/observe"); echo build=$?; ls -l "$d"
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo "board=$d"; "$d/observe" --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win206- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:12 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
```

2026-12-21，9b12e52e，51.83 秒，mpv 722485/722489，CLI 3397156，VLC 31220。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=3111 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/63.6/31196/35/218 → 15/71.9/31724/36/220 → 35/72.6/31988/35/223，53 filtered_phase_ns=0 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 1080p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 0/0/72/0 → 0/0/72/0。VLC HTTP 计数不可用，接收端视频/音频 PID 分段包数 3701/172 → 3868/172 → 3788/174 → 39/1。临时链接 /dev/shm/hdmi.ARXKZp/observe 记录 7 次时序查询，7773 至 7978 µs，未出现 EINVAL。caller_stop，设备空闲。仅作诊断。

### 207　HDMI 1080p60 PCM44100 → TS/RTP H.265 1080p30 VBR 4/8/12Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win207- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:12 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
```

2026-12-21，9b12e52e，48.58 秒，mpv 734726/734730，CLI 3402752，VLC 2524。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=2916 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/77.6/31200/37/224 → 17/80.3/31464/37/227 → 36/75.9/31464/35/229，50 filtered_phase_ns=22676 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 1080p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 0/0/0/0 → 0/0/0/0。采样总长 12.077256 秒。VLC HTTP 计数停滞，不能据此判断丢失。接收端按 4 秒区间（末段可不足 4 秒）统计含视频/音频 PID 的包 3686/174 → 3548/172 → 3964/172 → 71/3。板端发送/超期未提交/逾期提交/DRM 帧/音频提交 44592/0/0/1458/2092。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 208　HDMI 1080p60 PCM44100 → 裸 RTP H.264 720p60 CBR 8Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
# Windows 原样读取 SSH 返回的 base64 SDP，保存为 hdmi-win208.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win208- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win208.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -a duration:12 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388'
```

2026-12-21，9b12e52e，52.32 秒，mpv 753302/753306，CLI 3416103，VLC 19056。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=3139 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/70.8/30552/48/251 → 25/70.6/31072/48/256 → 41/71.5/31072/48/256，53 filtered_phase_ns=22676 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 96，m=audio 45388 RTP/AVP 97，VLC 裸 RTP 720p60 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 760/9/650/0 → 1774/9/1378/0。采样总长 12.019408 秒。接收端按 4 秒区间（末段可不足 4 秒）统计视频/音频端口收包 2971/173 → 2967/172 → 2842/172 → 15/1。板端发送/超期未提交/逾期提交/DRM 帧/音频提交 38462/0/0/3129/2252。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 209　HDMI 1080p60 PCM44100 → 裸 RTP H.264 720p60 VBR 4/8/12Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 60 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
# Windows 原样读取 SSH 返回的 base64 SDP，保存为 hdmi-win209.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win209- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win209.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -a duration:12 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388'
```

2026-12-21，9b12e52e，54.08 秒，mpv 764101/764105，CLI 3423749，VLC 32916。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=3246 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/75.6/31208/51/262 → 26/74.3/31472/49/266 → 43/73.3/31472/49/266，55 filtered_phase_ns=0 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 96，m=audio 45388 RTP/AVP 97，VLC 裸 RTP 720p60 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 735/0/684/0 → 1841/0/1476/0。采样总长 12.001874 秒。接收端按 4 秒区间（末段可不足 4 秒）统计视频/音频端口收包 3212/172 → 3259/173 → 3193/172 → 4/0。板端发送/超期未提交/逾期提交/DRM 帧/音频提交 44995/0/0/3234/2328。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 210　HDMI 1080p60 PCM44100 → 裸 RTP H.265 720p60 CBR 8Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
# Windows 原样读取 SSH 返回的 base64 SDP，保存为 hdmi-win210.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win210- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win210.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -a duration:12 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388'
```

2026-12-21，9b12e52e，53.57 秒，mpv 774904/774908，CLI 3428846，VLC 31192。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=3215 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/72.0/30372/49/266 → 24/70.0/30892/49/268 → 41/71.9/30892/49/269，54 filtered_phase_ns=22676 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 96，m=audio 45388 RTP/AVP 97，VLC 裸 RTP 720p60 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 688/16/605/0 → 1777/16/1388/0。采样总长 11.985377 秒。接收端按 4 秒区间（末段可不足 4 秒）统计视频/音频端口收包 2974/172 → 2831/173 → 2874/171。板端发送/超期未提交/逾期提交/DRM 帧/音频提交 38890/0/0/3203/2305。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 211　HDMI 1080p60 PCM44100 → 裸 RTP H.265 720p60 VBR 4/8/12Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
# Windows 原样读取 SSH 返回的 base64 SDP，保存为 hdmi-win211.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win211- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win211.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -a duration:12 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388'
```

2026-12-21，9b12e52e，53.32 秒，mpv 787242/787246，CLI 3433979，VLC 15444。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=3200 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/70.4/31108/49/268 → 23/72.4/31372/48/272 → 40/74.2/31372/50/272，54 filtered_phase_ns=0 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 96，m=audio 45388 RTP/AVP 97，VLC 裸 RTP 720p60 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 762/13/642/0 → 1871/13/1438/0。采样总长 12.045011 秒。接收端按 4 秒区间（末段可不足 4 秒）统计视频/音频端口收包 3351/172 → 3361/172 → 3292/173 → 27/2。板端发送/超期未提交/逾期提交/DRM 帧/音频提交 44227/0/0/3189/2295。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 212　HDMI 1080p60 PCM44100 → 裸 RTP H.264 720p30 CBR 8Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
# Windows 原样读取 SSH 返回的 base64 SDP，保存为 hdmi-win212.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win212- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win212.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -a duration:12 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388'
```

2026-12-21，9b12e52e，57.35 秒，mpv 798914/798921，CLI 3438971，VLC 28644。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=3442 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/67.6/30868/33/242 → 24/69.8/31388/33/250 → 42/68.9/31652/32/250，58 filtered_phase_ns=22676 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 96，m=audio 45388 RTP/AVP 97，VLC 裸 RTP 720p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 386/5/618/0 → 929/5/1397/0。采样总长 12.079397 秒。接收端按 4 秒区间（末段可不足 4 秒）统计视频/音频端口收包 2806/172 → 2845/173 → 2801/172 → 73/3。板端发送/超期未提交/逾期提交/DRM 帧/音频提交 38534/0/0/1721/2468。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 213　记录 HDMI → 裸 RTP H.264 720p30 VBR 4/8/12Mbps VLC 丢帧增长

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win213- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win213.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -a duration:12 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388'
```

2026-12-21，9b12e52e，55.07 秒，mpv 811158/811162，CLI 3444145，VLC 34832。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=3305 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/67.8/31104/35/253 → 23/68.6/31632/34/258 → 41/69.2/31632/35/262，56 filtered_phase_ns=22676 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 96，m=audio 45388 RTP/AVP 97，VLC 裸 RTP 720p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 406/8/684/0 → 944/13/1509/0。接收端视频/音频端口 分段包数 3275/173 → 3070/172 → 3433/172 → 132/1。发送器提交 44117，未提交超期及逾期提交 0，caller_stop，释放设备。VLC 丢帧增长 5，需复核 RTP 序号。

### 214　HDMI 1080p60 PCM44100 → 裸 RTP H.264 720p30 VBR 4/8/12Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
# Windows 原样读取 SSH 返回的 base64 SDP，保存为 hdmi-win214.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win214- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win214.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -d udp.port==45386,rtp -d udp.port==45388,rtp -a duration:20 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388' -z rtp,streams
```

2026-12-21，9b12e52e，62.83 秒，mpv 826987/826993，CLI 3450752，VLC 9172。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=3771 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/66.8/31304/35/252 → 23/68.7/31832/33/253 → 51/68.0/31832/33/254，64 filtered_phase_ns=1 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 96，m=audio 45388 RTP/AVP 97，VLC 裸 RTP 720p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 351/7/633/0 → 1142/7/1770/0。PT/包数/序号丢失 96/16348/0、97/862/0。采样总长 20.033307 秒。接收端按 4 秒区间（末段可不足 4 秒）统计视频/音频端口收包 3382/172 → 3070/172 → 3464/172 → 3391/173 → 3024/172 → 17/1。板端发送/超期未提交/逾期提交/DRM 帧/音频提交 51187/0/0/1885/2704。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 215　HDMI 1080p60 PCM44100 → 裸 RTP H.265 720p30 CBR 8Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
# Windows 原样读取 SSH 返回的 base64 SDP，保存为 hdmi-win215.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win215- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win215.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -d udp.port==45386,rtp -d udp.port==45388,rtp -a duration:20 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388' -z rtp,streams
```

2026-12-21，9b12e52e，67.07 秒，mpv 840778/840782，CLI 3456860，VLC 23008。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4025 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/79.4/30888/32/245 → 27/69.1/31152/34/250 → 53/69.3/31800/32/250，68 filtered_phase_ns=22676 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 96，m=audio 45388 RTP/AVP 97，VLC 裸 RTP 720p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 366/0/639/0 → 1150/0/1765/0。PT/包数/序号丢失 96/14127/0、97/864/0。采样总长 20.060506 秒。接收端按 4 秒区间（末段可不足 4 秒）统计视频/音频端口收包 2790/173 → 2802/171 → 2887/173 → 2898/173 → 2720/172 → 30/2。板端发送/超期未提交/逾期提交/DRM 帧/音频提交 47367/0/0/2012/2887。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 216　HDMI 1080p60 PCM44100 → 裸 RTP H.265 720p30 VBR 4/8/12Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
# Windows 原样读取 SSH 返回的 base64 SDP，保存为 hdmi-win216.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win216- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win216.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -d udp.port==45386,rtp -d udp.port==45388,rtp -a duration:20 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388' -z rtp,streams
```

2026-12-21，9b12e52e，60.82 秒，mpv 854956/854960，CLI 3462501，VLC 31864。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=3650 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/67.6/31344/33/250 → 26/68.7/31872/35/251 → 50/67.8/31872/35/255，62 filtered_phase_ns=0 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 96，m=audio 45388 RTP/AVP 97，VLC 裸 RTP 720p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 351/0/608/0 → 1103/0/1688/0。PT/包数/序号丢失 96/16479/0、97/862/0。采样总长 20.025107 秒。接收端按 4 秒区间（末段可不足 4 秒）统计视频/音频端口收包 3555/173 → 3259/172 → 3120/172 → 3360/173 → 3160/172 → 25/0。板端发送/超期未提交/逾期提交/DRM 帧/音频提交 49529/0/0/1825/2618。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 217　HDMI 1080p60 PCM44100 → 裸 RTP H.264 1080p60 CBR 8Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
# Windows 原样读取 SSH 返回的 base64 SDP，保存为 hdmi-win217.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win217- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win217.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -d udp.port==45386,rtp -d udp.port==45388,rtp -a duration:20 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388' -z rtp,streams
```

2026-12-21，9b12e52e，62.33 秒，mpv 868640/868644，CLI 3468374，VLC 6272。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=3741 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/65.0/30928/51/341 → 26/70.3/30928/47/345 → 52/68.6/31456/51/346，49 filtered_phase_ns=1 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 96，m=audio 45388 RTP/AVP 97，VLC 裸 RTP 1080p60 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 904/18/763/0 → 2335/18/1824/0。PT/包数/序号丢失 96/14451/0、97/864/0。采样总长 20.066034 秒。接收端按 4 秒区间（末段可不足 4 秒）统计视频/音频端口收包 2865/172 → 2898/173 → 2902/172 → 2889/172 → 2852/172 → 45/3。板端发送/超期未提交/逾期提交/DRM 帧/音频提交 47000/0/0/3739/2683。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 218　HDMI 1080p60 PCM44100 → 裸 RTP H.264 1080p60 VBR 4/8/12Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
# Windows 原样读取 SSH 返回的 base64 SDP，保存为 hdmi-win218.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win218- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win218.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -d udp.port==45386,rtp -d udp.port==45388,rtp -a duration:20 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388' -z rtp,streams
```

2026-12-21，9b12e52e，62.30 秒，mpv 882048/882052，CLI 3473909，VLC 29516。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=3739 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/69.8/30736/48/314 → 24/72.3/31264/48/318 → 50/71.1/31264/48/319，52 filtered_phase_ns=22676 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 96，m=audio 45388 RTP/AVP 97，VLC 裸 RTP 1080p60 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 776/18/641/0 → 2356/18/1776/0。PT/包数/序号丢失 96/16444/0、97/862/0。采样总长 20.001464 秒。接收端按 4 秒区间（末段可不足 4 秒）统计视频/音频端口收包 3275/173 → 3239/172 → 3369/172 → 3283/173 → 3275/172 → 3/0。板端发送/超期未提交/逾期提交/DRM 帧/音频提交 52903/0/0/3737/2682。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 219　HDMI 1080p60 PCM44100 → 裸 RTP H.265 1080p60 CBR 8Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
# Windows 原样读取 SSH 返回的 base64 SDP，保存为 hdmi-win219.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win219- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win219.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -d udp.port==45386,rtp -d udp.port==45388,rtp -a duration:20 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388' -z rtp,streams
```

2026-12-21，9b12e52e，65.32 秒，mpv 894861/894865，CLI 3479285，VLC 36192。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=3920 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/63.4/30952/48/320 → 23/69.9/30952/47/322 → 53/69.3/31480/48/324，52 filtered_phase_ns=0 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 96，m=audio 45388 RTP/AVP 97，VLC 裸 RTP 1080p60 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 755/21/665/0 → 2440/21/1876/0。PT/包数/序号丢失 96/14729/0、97/866/0。采样总长 20.095970 秒。接收端按 4 秒区间（末段可不足 4 秒）统计视频/音频端口收包 2937/172 → 2924/172 → 2836/173 → 2927/172 → 2923/172 → 182/5。板端发送/超期未提交/逾期提交/DRM 帧/音频提交 49553/0/0/3919/2812。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 220　HDMI 1080p60 PCM44100 → 裸 RTP H.265 1080p60 VBR 4/8/12Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 60 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
# Windows 原样读取 SSH 返回的 base64 SDP，保存为 hdmi-win220.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win220- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win220.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -d udp.port==45386,rtp -d udp.port==45388,rtp -a duration:20 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388' -z rtp,streams
```

2026-12-21，9b12e52e，60.82 秒，mpv 908203/908207，CLI 3484875，VLC 25504。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=3650 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/64.8/31188/48/330 → 23/66.5/31452/48/332 → 51/67.0/31452/49/334，51 filtered_phase_ns=22676 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 96，m=audio 45388 RTP/AVP 97，VLC 裸 RTP 1080p60 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 744/17/649/0 → 2282/17/1754/0。PT/包数/序号丢失 96/16651/0、97/865/0。采样总长 20.086905 秒。接收端按 4 秒区间（末段可不足 4 秒）统计视频/音频端口收包 3357/172 → 3304/172 → 3211/173 → 3338/172 → 3377/172 → 64/4。板端发送/超期未提交/逾期提交/DRM 帧/音频提交 52069/0/0/3648/2618。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 221　HDMI 1080p60 PCM44100 → 裸 RTP H.264 1080p30 CBR 8Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
# Windows 原样读取 SSH 返回的 base64 SDP，保存为 hdmi-win221.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win221- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win221.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -d udp.port==45386,rtp -d udp.port==45388,rtp -a duration:20 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388' -z rtp,streams
```

2026-12-21，9b12e52e，65.58 秒，mpv 921240/921246，CLI 3497275，VLC 17572。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=3936 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/62.0/31312/35/316 → 29/65.2/31312/36/318 → 53/65.7/31576/35/318，66 filtered_phase_ns=22676 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 96，m=audio 45388 RTP/AVP 97，VLC 裸 RTP 1080p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 349/0/679/0 → 1139/0/1814/0。PT/包数/序号丢失 96/14261/0、97/864/0。采样总长 20.069195 秒。接收端按 4 秒区间（末段可不足 4 秒）统计视频/音频端口收包 2846/172 → 2776/172 → 2911/173 → 2797/172 → 2866/172 → 65/3。板端发送/超期未提交/逾期提交/DRM 帧/音频提交 47386/0/0/1968/2823。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 222　HDMI 1080p60 PCM44100 → 裸 RTP H.264 1080p30 VBR 4/8/12Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
# Windows 原样读取 SSH 返回的 base64 SDP，保存为 hdmi-win222.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win222- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win222.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -d udp.port==45386,rtp -d udp.port==45388,rtp -a duration:20 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388' -z rtp,streams
```

2026-12-21，9b12e52e，63.35 秒，mpv 935389/935393，CLI 3503426，VLC 13220。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=3802 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/70.4/31672/35/281 → 23/70.2/31672/34/284 → 48/68.7/31672/34/285，64 filtered_phase_ns=0 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 96，m=audio 45388 RTP/AVP 97，VLC 裸 RTP 1080p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 386/12/686/0 → 1105/12/1721/0。PT/包数/序号丢失 96/16143/0、97/863/0。采样总长 20.038409 秒。接收端按 4 秒区间（末段可不足 4 秒）统计视频/音频端口收包 3135/172 → 3230/172 → 3212/173 → 3170/172 → 3363/172 → 33/2。板端发送/超期未提交/逾期提交/DRM 帧/音频提交 52033/0/0/1901/2727。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 223　HDMI 1080p60 PCM44100 → 裸 RTP H.265 1080p30 CBR 8Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
# Windows 原样读取 SSH 返回的 base64 SDP，保存为 hdmi-win223.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win223- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win223.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -d udp.port==45386,rtp -d udp.port==45388,rtp -a duration:20 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388' -z rtp,streams
```

2026-12-21，9b12e52e，65.83 秒，mpv 948580/948596，CLI 3509036，VLC 17496。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=3951 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/73.8/31340/34/297 → 26/67.1/31340/33/298 → 52/67.4/31340/35/298，67 filtered_phase_ns=0 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 96，m=audio 45388 RTP/AVP 97，VLC 裸 RTP 1080p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 393/0/627/0 → 1209/0/1799/0。PT/包数/序号丢失 96/14014/0、97/861/0。采样总长 20.002121 秒。接收端按 4 秒区间（末段可不足 4 秒）统计视频/音频端口收包 2866/173 → 2817/172 → 2774/172 → 2740/172 → 2812/172 → 5/0。板端发送/超期未提交/逾期提交/DRM 帧/音频提交 47523/0/0/1976/2834。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 224　记录 HDMI → 裸 RTP H.265 1080p30 VBR 4/8/12Mbps VLC 运行中新增丢帧

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win224- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win224.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -d udp.port==45386,rtp -d udp.port==45388,rtp -a duration:20 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388' -z rtp,streams
```

2026-12-21，9b12e52e，60.33 秒，mpv 961645/961649，CLI 3514851，VLC 31796。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=3621 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/71.8/31304/35/295 → 24/65.7/31568/35/299 → 49/67.9/31832/34/299，61 filtered_phase_ns=22676 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 96，m=audio 45388 RTP/AVP 97，VLC 裸 RTP 1080p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 363/11/628/0 → 1076/16/1709/0。接收端视频/音频端口 分段包数 3205/173 → 3140/172 → 3428/172 → 3218/172 → 3256/171。发送 49250，超期 0，caller_stop，设备释放。RTP 视频 16247 包、音频 860 包，在约 20 秒采样内无序号丢失。VLC 丢帧增长 5，窗口未覆盖完整播放。

### 225　HDMI 1080p60 PCM44100 → 裸 RTP H.265 1080p30 VBR 4/8/12Mbps AAC CBR 128kbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
# Windows 原样读取 SSH 返回的 base64 SDP，保存为 hdmi-win225.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win225.log --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win225- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win225.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -d udp.port==45386,rtp -d udp.port==45388,rtp -a duration:20 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388' -z rtp,streams
```

2026-12-21，9b12e52e，60.57 秒，mpv 974135/974139，CLI 3520741，VLC 16448。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=3635 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/63.6/31216/34/275 → 24/67.2/31480/34/277 → 49/67.8/31480/35/286，61 filtered_phase_ns=22676 filtered_frequency_ppm=0。SDP m=video 45386 RTP/AVP 96，m=audio 45388 RTP/AVP 97，VLC 裸 RTP 1080p30 AAC 44100 双声道，快照动作变化，显示/丢帧/音频/丢音 358/9/621/0 → 1126/9/1724/0。VLC 日志出现 buffer deadlock prevented、playback way too late (299701): flushing buffers 以及 9 次 picture is too late（143–243 ms）；首次采样已丢 9 帧，后续未增长。无法回溯确定第 224 项丢帧原因。PT/包数/序号丢失 96/16071/0、97/862/0。采样总长 20.014941 秒。接收端按 4 秒区间（末段可不足 4 秒）统计视频/音频端口收包 3257/173 → 2985/172 → 3380/172 → 3090/173 → 3344/172 → 15/0。板端发送/超期未提交/逾期提交/DRM 帧/音频提交 49479/0/0/1818/2607。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 226　HDMI 1080p60 无音频 → 裸 RTP H.264 720p60 CBR 8Mbps VLC

```sh
trap 'desk xrandr --output HDMI-1 --set output_hdmi_dvi auto' EXIT HUP; desk xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi && sleep 3; desk xrandr --prop | grep output_hdmi_dvi | head -1; t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
# Windows 原样读取 SSH 返回的 base64 SDP，保存为 hdmi-win226.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win226- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win226.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -d udp.port==45386,rtp -d udp.port==45388,rtp -a duration:20 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388' -z rtp,streams
desk xrandr --output HDMI-1 --set output_hdmi_dvi auto; trap - EXIT HUP; desk xrandr --prop|grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，67.07 秒，mpv 995814/995822，CLI 3532124，VLC 37192。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4025 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/31.2/24436/0/27 → 24/30.5/24696/1/28 → 52/31.0/24960/0/28，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 96，VLC 裸 RTP 720p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 1304/8/0/0 → 2407/8/0/0。PT/包数/序号丢失 96/14408/0。采样总长 20.066950 秒。接收端按 4 秒区间（末段可不足 4 秒）统计视频/音频端口收包 2857/0 → 2813/0 → 2950/0 → 2875/0 → 2873/0 → 40/0。板端发送/超期未提交/逾期提交/DRM 帧 45836/0/0/3956。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 227　HDMI 1080p60 无音频 → 裸 RTP H.264 720p60 VBR 4/8/12Mbps VLC

```sh
trap 'desk xrandr --output HDMI-1 --set output_hdmi_dvi auto' EXIT HUP; desk xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi && sleep 3; desk xrandr --prop | grep output_hdmi_dvi | head -1; t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 60 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
# Windows 原样读取 SSH 返回的 base64 SDP，保存为 hdmi-win227.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win227- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win227.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -d udp.port==45386,rtp -d udp.port==45388,rtp -a duration:20 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388' -z rtp,streams
desk xrandr --output HDMI-1 --set output_hdmi_dvi auto; trap - EXIT HUP; desk xrandr --prop|grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，66.83 秒，mpv 1015874/1015886，CLI 3541480，VLC 36300。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=4011 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/32.4/25052/1/23 → 24/32.8/25316/1/26 → 50/32.9/25316/0/26，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 96，VLC 裸 RTP 720p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 920/0/0/0 → 2331/0/0/0。PT/包数/序号丢失 96/16622/0。采样总长 20.076337 秒。接收端按 4 秒区间（末段可不足 4 秒）统计视频/音频端口收包 3336/0 → 3151/0 → 3398/0 → 3411/0 → 3274/0 → 52/0。板端发送/超期未提交/逾期提交/DRM 帧 50933/0/0/3943。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 228　HDMI 1080p60 无音频 → 裸 RTP H.265 720p60 CBR 8Mbps VLC

```sh
trap 'desk xrandr --output HDMI-1 --set output_hdmi_dvi auto' EXIT HUP; desk xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi && sleep 3; desk xrandr --prop | grep output_hdmi_dvi | head -1; t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
# Windows 原样读取 SSH 返回的 base64 SDP，保存为 hdmi-win228.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win228- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win228.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -d udp.port==45386,rtp -d udp.port==45388,rtp -a duration:20 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388' -z rtp,streams
desk xrandr --output HDMI-1 --set output_hdmi_dvi auto; trap - EXIT HUP; desk xrandr --prop|grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，72.33 秒，mpv 1030160/1030164，CLI 3548475，VLC 23028。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4341 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/31.6/24976/0/24 → 25/32.2/24976/0/26 → 53/31.4/25240/0/27，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 96，VLC 裸 RTP 720p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 849/0/0/0 → 2752/0/0/0。最终队列峰 36、droppedBuffers=0，发送器结束 11:45:33.094，采集汇总 11:45:34.072，采集与编码相差 67 帧，停止阶段可能影响统计。PT/包数/序号丢失 96/14545/0。采样总长 20.023657 秒。接收端按 4 秒区间（末段可不足 4 秒）统计视频/音频端口收包 2923/0 → 2922/0 → 2898/0 → 2888/0 → 2896/0 → 18/0。板端发送/超期未提交/逾期提交/DRM 帧 49528/0/0/4274。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 229　HDMI 1080p60 无音频 → 裸 RTP H.265 720p60 VBR 4/8/12Mbps VLC

```sh
trap 'desk xrandr --output HDMI-1 --set output_hdmi_dvi auto' EXIT HUP; desk xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi && sleep 3; desk xrandr --prop | grep output_hdmi_dvi | head -1; t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
# Windows 原样读取 SSH 返回的 base64 SDP，保存为 hdmi-win229.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win229- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win229.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -d udp.port==45386,rtp -d udp.port==45388,rtp -a duration:20 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388' -z rtp,streams
desk xrandr --output HDMI-1 --set output_hdmi_dvi auto; trap - EXIT HUP; desk xrandr --prop|grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，70.60 秒，mpv 1048548/1048559，CLI 3557685，VLC 35372。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=4237 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/32.6/25392/1/25 → 31/31.5/25392/0/26 → 58/31.5/25656/0/28，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 96，VLC 裸 RTP 720p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 1230/7/0/0 → 2574/7/0/0。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=34 droppedBuffers=0 11:48:13.739 11:48:14.715。PT/包数/序号丢失 96/16569/0。采样总长 20.000264 秒。接收端按 4 秒区间（末段可不足 4 秒）统计视频/音频端口收包 3306/0 → 3282/0 → 3255/0 → 3316/0 → 3409/0 → 1/0。板端发送/超期未提交/逾期提交/DRM 帧 55479/0/0/4169。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 230　HDMI 1080p60 无音频 → 裸 RTP H.264 720p30 CBR 8Mbps VLC

```sh
trap 'desk xrandr --output HDMI-1 --set output_hdmi_dvi auto' EXIT HUP; desk xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi && sleep 3; desk xrandr --prop | grep output_hdmi_dvi | head -1; t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
# Windows 原样读取 SSH 返回的 base64 SDP，保存为 hdmi-win230.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win230- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win230.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -d udp.port==45386,rtp -d udp.port==45388,rtp -a duration:20 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388' -z rtp,streams
desk xrandr --output HDMI-1 --set output_hdmi_dvi auto; trap - EXIT HUP; desk xrandr --prop|grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，69.83 秒，mpv 1063856/1063860，CLI 3565285，VLC 35676。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4191 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/27.6/24728/0/23 → 26/26.2/24988/0/24 → 51/26.2/24988/0/24，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 96，VLC 裸 RTP 720p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 420/2/0/0 → 1245/2/0/0。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=28 droppedBuffers=0 11:50:27.807 11:50:28.774。PT/包数/序号丢失 96/14066/0。采样总长 20.073933 秒。接收端按 4 秒区间（末段可不足 4 秒）统计视频/音频端口收包 2847/0 → 2669/0 → 2836/0 → 2839/0 → 2813/0 → 62/0。板端发送/超期未提交/逾期提交/DRM 帧 45394/0/0/2062。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 231　HDMI 1080p60 无音频 → 裸 RTP H.264 720p30 VBR 4/8/12Mbps VLC

```sh
trap 'desk xrandr --output HDMI-1 --set output_hdmi_dvi auto' EXIT HUP; desk xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi && sleep 3; desk xrandr --prop | grep output_hdmi_dvi | head -1; t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
# Windows 原样读取 SSH 返回的 base64 SDP，保存为 hdmi-win231.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win231- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win231.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -d udp.port==45386,rtp -d udp.port==45388,rtp -a duration:20 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388' -z rtp,streams
desk xrandr --output HDMI-1 --set output_hdmi_dvi auto; trap - EXIT HUP; desk xrandr --prop|grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，66.33 秒，mpv 1078633/1078637，CLI 3572415，VLC 34184。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=3981 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/25.4/24768/0/22 → 24/25.8/25024/1/22 → 53/26.5/25288/1/25，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 96，VLC 裸 RTP 720p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 485/7/0/0 → 1256/7/0/0。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=28 droppedBuffers=0 11:52:32.228 11:52:33.175。PT/包数/序号丢失 96/16298/0。采样总长 20.096136 秒。接收端按 4 秒区间（末段可不足 4 秒）统计视频/音频端口收包 3066/0 → 3502/0 → 3228/0 → 3066/0 → 3374/0 → 62/0。板端发送/超期未提交/逾期提交/DRM 帧 50198/0/0/1958。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 232　HDMI 1080p60 无音频 → 裸 RTP H.265 720p30 CBR 8Mbps VLC

```sh
trap 'desk xrandr --output HDMI-1 --set output_hdmi_dvi auto' EXIT HUP; desk xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi && sleep 3; desk xrandr --prop | grep output_hdmi_dvi | head -1; t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
# Windows 原样读取 SSH 返回的 base64 SDP，保存为 hdmi-win232.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win232- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win232.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -d udp.port==45386,rtp -d udp.port==45388,rtp -a duration:20 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388' -z rtp,streams
desk xrandr --output HDMI-1 --set output_hdmi_dvi auto; trap - EXIT HUP; desk xrandr --prop|grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，66.58 秒，mpv 1092603/1092607，CLI 3579314，VLC 35708。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=3995 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/26.4/24924/0/22 → 24/26.9/25180/0/23 → 52/26.2/25180/0/23，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 96，VLC 裸 RTP 720p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 392/0/0/0 → 1224/0/0/0。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=27 droppedBuffers=0 11:54:33.951 11:54:34.918。PT/包数/序号丢失 96/14106/0。采样总长 20.039738 秒。接收端按 4 秒区间（末段可不足 4 秒）统计视频/音频端口收包 2854/0 → 2742/0 → 2838/0 → 2816/0 → 2822/0 → 34/0。板端发送/超期未提交/逾期提交/DRM 帧 43938/0/0/1965。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 233　HDMI 1080p60 无音频 → 裸 RTP H.265 720p30 VBR 4/8/12Mbps VLC

```sh
trap 'desk xrandr --output HDMI-1 --set output_hdmi_dvi auto' EXIT HUP; desk xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi && sleep 3; desk xrandr --prop | grep output_hdmi_dvi | head -1; t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
# Windows 原样读取 SSH 返回的 base64 SDP，保存为 hdmi-win233.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win233- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win233.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -d udp.port==45386,rtp -d udp.port==45388,rtp -a duration:20 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388' -z rtp,streams
desk xrandr --output HDMI-1 --set output_hdmi_dvi auto; trap - EXIT HUP; desk xrandr --prop|grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，62.33 秒，mpv 1106652/1106656，CLI 3586163，VLC 4124。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=3741 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/25.4/25004/1/22 → 25/26.2/25264/0/22 → 50/26.5/25264/0/22，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 96，VLC 裸 RTP 720p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 414/5/0/0 → 1181/5/0/0。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=25 droppedBuffers=0 11:56:32.008 11:56:32.968。PT/包数/序号丢失 96/16332/0。采样总长 20.065116 秒。接收端按 4 秒区间（末段可不足 4 秒）统计视频/音频端口收包 3156/0 → 3339/0 → 3250/0 → 3134/0 → 3404/0 → 49/0。板端发送/超期未提交/逾期提交/DRM 帧 46893/0/0/1837。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 234　HDMI 1080p60 无音频 → 裸 RTP H.264 1080p60 CBR 8Mbps VLC

```sh
trap 'desk xrandr --output HDMI-1 --set output_hdmi_dvi auto' EXIT HUP; desk xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi && sleep 3; desk xrandr --prop | grep output_hdmi_dvi | head -1; t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
# Windows 原样读取 SSH 返回的 base64 SDP，保存为 hdmi-win234.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win234- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win234.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -d udp.port==45386,rtp -d udp.port==45388,rtp -a duration:20 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388' -z rtp,streams
desk xrandr --output HDMI-1 --set output_hdmi_dvi auto; trap - EXIT HUP; desk xrandr --prop|grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，62.83 秒，mpv 1120681/1120698，CLI 3593251，VLC 34052。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=3771 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/29.8/25172/0/26 → 23/29.1/25172/0/26 → 49/28.7/25436/0/26，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 96，VLC 裸 RTP 1080p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 833/19/0/0 → 2290/19/0/0。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=43 droppedBuffers=0 11:58:35.698 11:58:36.694。PT/包数/序号丢失 96/14462/0。采样总长 20.016158 秒。接收端按 4 秒区间（末段可不足 4 秒）统计视频/音频端口收包 2967/0 → 2863/0 → 2861/0 → 2795/0 → 2963/0 → 13/0。板端发送/超期未提交/逾期提交/DRM 帧 44682/0/0/3702。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 235　HDMI 1080p60 无音频 → 裸 RTP H.264 1080p60 VBR 4/8/12Mbps VLC

```sh
trap 'desk xrandr --output HDMI-1 --set output_hdmi_dvi auto' EXIT HUP; desk xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi && sleep 3; desk xrandr --prop | grep output_hdmi_dvi | head -1; t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
# Windows 原样读取 SSH 返回的 base64 SDP，保存为 hdmi-win235.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win235- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win235.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -d udp.port==45386,rtp -d udp.port==45388,rtp -a duration:20 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388' -z rtp,streams
desk xrandr --output HDMI-1 --set output_hdmi_dvi auto; trap - EXIT HUP; desk xrandr --prop|grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，64.32 秒，mpv 1134041/1134046，CLI 3599835，VLC 16224。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=3860 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/29.0/25128/0/24 → 23/29.5/25392/1/24 → 50/29.4/25392/0/25，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 96，VLC 裸 RTP 1080p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 810/19/0/0 → 2311/19/0/0。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=44 droppedBuffers=0 12:00:33.973 12:00:34.938。PT/包数/序号丢失 96/16565/0。采样总长 20.071111 秒。接收端按 4 秒区间（末段可不足 4 秒）统计视频/音频端口收包 3308/0 → 3176/0 → 3364/0 → 3274/0 → 3385/0 → 58/0。板端发送/超期未提交/逾期提交/DRM 帧 51957/0/0/3792。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 236　HDMI 1080p60 无音频 → 裸 RTP H.265 1080p60 CBR 8Mbps VLC

```sh
trap 'desk xrandr --output HDMI-1 --set output_hdmi_dvi auto' EXIT HUP; desk xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi && sleep 3; desk xrandr --prop | grep output_hdmi_dvi | head -1; t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
# Windows 原样读取 SSH 返回的 base64 SDP，保存为 hdmi-win236.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win236- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win236.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -d udp.port==45386,rtp -d udp.port==45388,rtp -a duration:20 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388' -z rtp,streams
desk xrandr --output HDMI-1 --set output_hdmi_dvi auto; trap - EXIT HUP; desk xrandr --prop|grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，68.33 秒，mpv 1147472/1147476，CLI 3606459，VLC 29216。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4101 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/28.8/24428/0/23 → 23/29.0/24952/0/26 → 52/28.7/24952/1/26，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 96，VLC 裸 RTP 1080p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 821/26/0/0 → 2653/26/0/0。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=49 droppedBuffers=0 12:02:34.992 12:02:35.980。PT/包数/序号丢失 96/14475/0。采样总长 20.070767 秒。接收端按 4 秒区间（末段可不足 4 秒）统计视频/音频端口收包 2932/0 → 2914/0 → 2903/0 → 2891/0 → 2800/0 → 35/0。板端发送/超期未提交/逾期提交/DRM 帧 49078/0/0/4032。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 237　HDMI 1080p60 无音频 → 裸 RTP H.265 1080p60 VBR 4/8/12Mbps VLC

```sh
trap 'desk xrandr --output HDMI-1 --set output_hdmi_dvi auto' EXIT HUP; desk xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi && sleep 3; desk xrandr --prop | grep output_hdmi_dvi | head -1; t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 60 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
# Windows 原样读取 SSH 返回的 base64 SDP，保存为 hdmi-win237.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win237- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win237.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -d udp.port==45386,rtp -d udp.port==45388,rtp -a duration:20 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388' -z rtp,streams
desk xrandr --output HDMI-1 --set output_hdmi_dvi auto; trap - EXIT HUP; desk xrandr --prop|grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，62.82 秒，mpv 1161542/1161546，CLI 3613431，VLC 30212。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=3770 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/29.4/24904/0/22 → 24/29.0/25168/0/24 → 49/29.7/25168/0/24，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 96，VLC 裸 RTP 1080p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 762/23/0/0 → 2324/23/0/0。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=42 droppedBuffers=0 12:04:31.439 12:04:32.423。PT/包数/序号丢失 96/16459/0。采样总长 19.998611 秒。接收端按 4 秒区间（末段可不足 4 秒）统计视频/音频端口收包 3200/0 → 3491/0 → 3285/0 → 3248/0 → 3235/0。板端发送/超期未提交/逾期提交/DRM 帧 50184/0/0/3702。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 238　HDMI 1080p60 无音频 → 裸 RTP H.264 1080p30 CBR 8Mbps VLC

```sh
trap 'desk xrandr --output HDMI-1 --set output_hdmi_dvi auto' EXIT HUP; desk xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi && sleep 3; desk xrandr --prop | grep output_hdmi_dvi | head -1; t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
# Windows 原样读取 SSH 返回的 base64 SDP，保存为 hdmi-win238.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win238- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win238.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -d udp.port==45386,rtp -d udp.port==45388,rtp -a duration:20 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388' -z rtp,streams
desk xrandr --output HDMI-1 --set output_hdmi_dvi auto; trap - EXIT HUP; desk xrandr --prop|grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，66.32 秒，mpv 1175571/1175575，CLI 3620190，VLC 30108。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=3980 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/23.6/24996/0/21 → 25/24.3/24996/0/22 → 53/24.2/24996/0/22，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 96，VLC 裸 RTP 1080p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 452/0/0/0 → 1261/0/0/0。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=31 droppedBuffers=0 12:06:38.216 12:06:39.191。PT/包数/序号丢失 96/14145/0。采样总长 20.073642 秒。接收端按 4 秒区间（末段可不足 4 秒）统计视频/音频端口收包 2809/0 → 2776/0 → 2739/0 → 2863/0 → 2770/0 → 188/0。板端发送/超期未提交/逾期提交/DRM 帧 45080/0/0/1957。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 239　记录 HDMI 无音频 → 裸 RTP H.264 1080p30 VBR 4/8/12Mbps 新增丢帧

```sh
trap 'desk xrandr --output HDMI-1 --set output_hdmi_dvi auto' EXIT HUP; desk xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi && sleep 3; desk xrandr --prop | grep output_hdmi_dvi | head -1; t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win239- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win239.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -d udp.port==45386,rtp -d udp.port==45388,rtp -a duration:20 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388' -z rtp,streams
desk xrandr --output HDMI-1 --set output_hdmi_dvi auto; trap - EXIT HUP; desk xrandr --prop|grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，65.07 秒，mpv 1189671/1189675，CLI 3627510，VLC 23716。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=3905 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/25.6/25020/0/20 → 23/25.8/25020/0/21 → 53/25.3/25284/1/22，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 96，VLC 裸 RTP 1080p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 441/12/0/0 → 1212/17/0/0。接收端视频/音频端口 分段包数 3215/0 → 3142/0 → 3408/0 → 3319/0 → 3118/0 → 41/0。VLC 新增丢帧 5，约 20 秒采样 16243 包，无序号缺口。发送 49916，超期 0，caller_stop，设备释放，恢复 auto。

### 240　HDMI 1080p60 无音频 → 裸 RTP H.264 1080p30 VBR 4/8/12Mbps VLC

```sh
trap 'desk xrandr --output HDMI-1 --set output_hdmi_dvi auto' EXIT HUP; desk xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi && sleep 3; desk xrandr --prop | grep output_hdmi_dvi | head -1; t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
# Windows 原样读取 SSH 返回的 base64 SDP，保存为 hdmi-win240.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win240.log --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win240- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win240.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -d udp.port==45386,rtp -d udp.port==45388,rtp -a duration:20 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388' -z rtp,streams
desk xrandr --output HDMI-1 --set output_hdmi_dvi auto; trap - EXIT HUP; desk xrandr --prop|grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，68.58 秒，mpv 1203779/1203783，CLI 3640600，VLC 15340。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=4116 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/24.6/25392/1/20 → 24/24.3/25392/0/22 → 52/24.4/25392/0/22，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 96，VLC 裸 RTP 1080p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 443/17/0/0 → 1217/17/0/0。VLC 3.0.24 在首次快照之前记录 live555 lost 15039 bytes、increasing buffer size to 500000，随后 5 帧迟到 980–988 ms；17 次迟到均在首次采样前。两次快照转换均先记录 Failed to create video converter，之后成功保存。窗口内序号连续不排除接收端重组截断。。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=33 droppedBuffers=0 12:10:46.699 12:10:47.684。PT/包数/序号丢失 96/15926/0。采样总长 19.975520 秒。接收端按 4 秒区间（末段可不足 4 秒）统计视频/音频端口收包 3306/0 → 2997/0 → 3328/0 → 3144/0 → 3151/0。板端发送/超期未提交/逾期提交/DRM 帧 51194/0/0/2024。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 241　诊断 HDMI 无音频 → 裸 RTP H.264 1080p30 VBR 4/8/12Mbps VLC 默认缓冲截断

```sh
trap 'desk xrandr --output HDMI-1 --set output_hdmi_dvi auto' EXIT HUP; desk xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi && sleep 3; desk xrandr --prop | grep output_hdmi_dvi | head -1; t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win241.log --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win241- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win241.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -s 60 -d udp.port==45386,rtp -a duration:40 -T fields -e rtp.seq -e udp.length -e rtp.payload -e udp.payload
desk xrandr --output HDMI-1 --set output_hdmi_dvi auto; trap - EXIT HUP; desk xrandr --prop|grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，75.08 秒，mpv 1224222/1224226，CLI 3651518，VLC 2436。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=4506 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/24.8/26028/0/22 → 26/25.4/26028/1/22 → 55/25.5/26028/0/22，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 96，VLC 裸 RTP 1080p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 333/0/0/0 → 1327/0/0/0。按 UDP 长度减 8（UDP）、12（无扩展 RTP）、2（FU-A）后逐分片累加并恢复 1 字节 NAL 头，遇序号不连续丢弃未完成单元。解析 24116 个包，序列不连续 1 处，完整 FU-A 单元 895 个，超过 250000 字节 13 个，最大 357104 字节。仅统计工具返回的记录，不据此断言网络丢包。VLC 3.0.24 首次快照前 live555 lost 26581 bytes，扩至 500000。包头重组见 276581 字节，正好比默认值多 26581。第二张快照后 lost 137071 bytes，扩至 1000000，后者未取得同步包头证据。VLC 计数为零丢帧也存在截断。[VLC 源码](https://github.com/videolan/vlc/blob/3.0.x/modules/access/live555.cpp#L1917-L1935)。caller_stop，设备已释放，HDMI-1 恢复 auto。

### 242　诊断 HDMI 无音频 → 裸 RTP H.264 1080p30 VBR 4/8/12Mbps VLC 接收缓冲对照

```sh
trap 'desk xrandr --output HDMI-1 --set output_hdmi_dvi auto' EXIT HUP; desk xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi && sleep 3; desk xrandr --prop | grep output_hdmi_dvi | head -1; t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --rtsp-frame-buffer-size=1000000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win242.log --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win242- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win242.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -s 60 -d udp.port==45386,rtp -a duration:40 -T fields -e rtp.seq -e udp.length -e rtp.payload -e rtp.ext -e rtp.cc -e rtp.padding
desk xrandr --output HDMI-1 --set output_hdmi_dvi auto; trap - EXIT HUP; desk xrandr --prop|grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，69.08 秒，mpv 1243439/1243443，CLI 3661500，VLC 32204。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=4146 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/25.8/25796/0/22 → 26/24.8/25796/0/22 → 55/24.8/25796/0/22，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 96，VLC 裸 RTP 1080p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 449/7/0/0 → 1278/7/0/0。按 UDP 长度减 8（UDP）、12（无扩展 RTP）、2（FU-A）后逐分片累加并恢复 1 字节 NAL 头，遇序号不连续丢弃未完成单元。解析 32517 个包，序列不连续 0 处，完整 FU-A 单元 1198 个，超过 250000 字节 11 个，最大 350213 字节。仅统计工具返回的记录，不据此断言网络丢包。VLC 3.0.24 本轮初始缓冲设为 1000000 字节，日志无 live555 截断和扩容。首次快照前仍有 7 帧迟到 41–229 ms，快照转换有 Failed to create video converter 但两张均保存。两轮为同规格桌面输入，非逐包重放，无法将所有晚到归因于缓冲。未修改发送端。caller_stop，设备已释放，HDMI-1 恢复 auto。

### 243　HDMI 1080p60 无音频 → 裸 RTP H.265 1080p30 CBR 8Mbps VLC

```sh
trap 'desk xrandr --output HDMI-1 --set output_hdmi_dvi auto' EXIT HUP; desk xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi && sleep 3; desk xrandr --prop | grep output_hdmi_dvi | head -1; t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
# Windows 原样读取 SSH 返回的 base64 SDP，保存为 hdmi-win243.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win243- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win243.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -d udp.port==45386,rtp -d udp.port==45388,rtp -a duration:20 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388' -z rtp,streams
desk xrandr --output HDMI-1 --set output_hdmi_dvi auto; trap - EXIT HUP; desk xrandr --prop|grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，68.37 秒，mpv 1258462/1258466，CLI 3668831，VLC 35072。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4102 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/24.8/25044/0/21 → 28/24.1/25044/0/22 → 51/24.1/25044/0/23，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 96，VLC 裸 RTP 1080p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 414/7/0/0 → 1227/7/0/0。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=33 droppedBuffers=0 12:18:48.914 12:18:49.880。PT/包数/序号丢失 96/14141/0。采样总长 20.073330 秒。接收端按 4 秒区间（末段可不足 4 秒）统计视频/音频端口收包 2855/0 → 2760/0 → 2790/0 → 2817/0 → 2849/0 → 70/0。板端发送/超期未提交/逾期提交/DRM 帧 45952/0/0/2018。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 244　HDMI 1080p60 无音频 → 裸 RTP H.265 1080p30 VBR 4/8/12Mbps VLC

```sh
trap 'desk xrandr --output HDMI-1 --set output_hdmi_dvi auto' EXIT HUP; desk xrandr --output HDMI-1 --set output_hdmi_dvi force_dvi && sleep 3; desk xrandr --prop | grep output_hdmi_dvi | head -1; t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; echo SDP_BEGIN; base64 -w60 "$d/output.sdp"; echo SDP_END; grep -E '^(m=|a=rtpmap:|c=)' "$d/output.sdp"
# Windows 原样读取 SSH 返回的 base64 SDP，保存为 hdmi-win244.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win244- --snapshot-format=jpg file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win244.sdp
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and (udp dst port 45386 or udp dst port 45388)' -d udp.port==45386,rtp -d udp.port==45388,rtp -a duration:20 -q -z 'io,stat,4,udp.dstport==45386,udp.dstport==45388' -z rtp,streams
desk xrandr --output HDMI-1 --set output_hdmi_dvi auto; trap - EXIT HUP; desk xrandr --prop|grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，72.85 秒，mpv 1273408/1273412，CLI 3676235，VLC 34820。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=4372 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/24.0/24796/0/20 → 26/24.6/25316/1/21 → 61/24.8/25316/0/21，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 96，VLC 裸 RTP 1080p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 375/5/0/0 → 1338/5/0/0。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=28 droppedBuffers=0 12:21:06.903 12:21:07.872。PT/包数/序号丢失 96/16104/0。采样总长 19.997893 秒。接收端按 4 秒区间（末段可不足 4 秒）统计视频/音频端口收包 3111/0 → 3265/0 → 3174/0 → 3338/0 → 3216/0。板端发送/超期未提交/逾期提交/DRM 帧 56125/0/0/2152。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 245　HDMI 1080p60 无音频 → TS/RTP H.264 720p60 CBR 8Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win245- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258' -z rtp,streams
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，68.12 秒，mpv 1296466/1296475，CLI 3687601，VLC 37636。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4088 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/35.4/24460/0/32 → 26/36.9/25240/0/32 → 54/38.5/25272/0/36，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 720p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 0/0/0/0 → 0/0/0/0。TS/RTP 的 VLC HTTP 计数可能停滞，不能用作丢帧判断。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=38 droppedBuffers=0 12:24:19.883 12:24:20.883。PT/包数/序号丢失 33/16838/0。采样总长 20.037273 秒。接收端按 4 秒区间（末段可不足 4 秒）统计含视频 PID 257/音频 PID 258 的包 3370/0 → 3292/0 → 3238/0 → 3216/0 → 3291/0 → 29/0。板端发送/超期未提交/逾期提交/DRM 帧 54235/0/0/4020。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 246　HDMI 1080p60 无音频 → TS/RTP H.264 720p60 VBR 4/8/12Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 60 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win246- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258' -z rtp,streams
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，66.32 秒，mpv 1308210/1308214，CLI 3693605，VLC 31572。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=3980 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/39.6/25068/1/30 → 23/38.5/25372/1/32 → 51/38.1/25636/1/32，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 720p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 0/0/0/0 → 0/0/0/0。TS/RTP 的 VLC HTTP 计数可能停滞，不能用作丢帧判断。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=34 droppedBuffers=0 12:25:59.270 12:26:00.250。PT/包数/序号丢失 33/19303/0。采样总长 20.006080 秒。接收端按 4 秒区间（末段可不足 4 秒）统计含视频 PID 257/音频 PID 258 的包 3714/0 → 3724/0 → 3810/0 → 3804/0 → 3838/0 → 13/0。板端发送/超期未提交/逾期提交/DRM 帧 61002/0/0/3912。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 247　HDMI 1080p60 无音频 → TS/RTP H.265 720p60 CBR 8Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win247- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258' -z rtp,streams
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，63.85 秒，mpv 1319847/1319852，CLI 3699151，VLC 17552。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=3832 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/39.6/24968/0/31 → 29/40.6/25488/1/32 → 48/40.2/25748/0/32，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 720p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 0/0/0/0 → 0/0/0/0。TS/RTP 的 VLC HTTP 计数可能停滞，不能用作丢帧判断。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=36 droppedBuffers=0 12:27:35.274 12:27:36.259。PT/包数/序号丢失 33/16896/0。采样总长 20.068783 秒。接收端按 4 秒区间（末段可不足 4 秒）统计含视频 PID 257/音频 PID 258 的包 3318/0 → 3210/0 → 3290/0 → 3287/0 → 3333/0 → 56/0。板端发送/超期未提交/逾期提交/DRM 帧 51254/0/0/3763。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 248　HDMI 1080p60 无音频 → TS/RTP H.265 720p60 VBR 4/8/12Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win248- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258' -z rtp,streams
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，66.10 秒，mpv 1331568/1331572，CLI 3704890，VLC 34020。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=3967 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/37.4/25120/1/31 → 27/40.2/25844/1/32 → 53/39.7/25844/1/32，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 720p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 0/0/0/0 → 0/0/0/0。TS/RTP 的 VLC HTTP 计数可能停滞，不能用作丢帧判断。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=34 droppedBuffers=0 12:29:19.934 12:29:20.918。PT/包数/序号丢失 33/19286/0。采样总长 19.999168 秒。接收端按 4 秒区间（末段可不足 4 秒）统计含视频 PID 257/音频 PID 258 的包 3702/0 → 3907/0 → 3767/0 → 3777/0 → 3733/0。板端发送/超期未提交/逾期提交/DRM 帧 59679/0/0/3898。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 249　HDMI 1080p60 无音频 → TS/RTP H.264 720p30 CBR 8Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win249- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258' -z rtp,streams
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，63.35 秒，mpv 1353956/1353965，CLI 3722840，VLC 1076。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=3801 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/30.8/25348/0/30 → 27/31.0/26172/1/30 → 49/31.2/26172/1/30，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 720p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 0/0/0/0 → 0/0/0/0。TS/RTP 的 VLC HTTP 计数可能停滞，不能用作丢帧判断。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=32 droppedBuffers=0 12:32:36.225 12:32:37.178。PT/包数/序号丢失 33/16852/0。采样总长 20.077147 秒。接收端按 4 秒区间（末段可不足 4 秒）统计含视频 PID 257/音频 PID 258 的包 3268/0 → 3295/0 → 3080/0 → 3334/0 → 3262/0 → 211/0。板端发送/超期未提交/逾期提交/DRM 帧 49041/0/0/1868。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 250　HDMI 1080p60 无音频 → TS/RTP H.264 720p30 VBR 4/8/12Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win250- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258' -z rtp,streams
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，65.58 秒，mpv 1365107/1365111，CLI 3728420，VLC 4048。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=3936 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/31.6/25724/1/31 → 25/32.6/26260/0/31 → 52/32.2/26260/1/31，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 720p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 0/0/0/0 → 0/0/0/0。TS/RTP 的 VLC HTTP 计数可能停滞，不能用作丢帧判断。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=32 droppedBuffers=0 12:34:14.981 12:34:15.938。PT/包数/序号丢失 33/19177/0。采样总长 20.065597 秒。接收端按 4 秒区间（末段可不足 4 秒）统计含视频 PID 257/音频 PID 258 的包 3808/0 → 3795/0 → 3496/0 → 3963/0 → 3653/0 → 60/0。板端发送/超期未提交/逾期提交/DRM 帧 58043/0/0/1935。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 251　HDMI 1080p60 无音频 → TS/RTP H.265 720p30 CBR 8Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win251- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258' -z rtp,streams
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，67.85 秒，mpv 1376774/1376781，CLI 3734036，VLC 33140。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4072 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/30.8/24824/0/29 → 26/32.1/25712/1/30 → 51/33.0/25712/0/33，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 720p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 0/0/0/0 → 0/0/0/0。TS/RTP 的 VLC HTTP 计数可能停滞，不能用作丢帧判断。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=34 droppedBuffers=0 12:36:00.034 12:36:01.023。PT/包数/序号丢失 33/16630/0。采样总长 20.037180 秒。接收端按 4 秒区间（末段可不足 4 秒）统计含视频 PID 257/音频 PID 258 的包 3248/0 → 3265/0 → 3259/0 → 3132/0 → 3286/0 → 40/0。板端发送/超期未提交/逾期提交/DRM 帧 51783/0/0/2003。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 252　HDMI 1080p60 无音频 → TS/RTP H.265 720p30 VBR 4/8/12Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win252- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258' -z rtp,streams
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，64.33 秒，mpv 1388449/1388453，CLI 3739696，VLC 32444。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=3861 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/30.8/25252/1/30 → 24/33.1/25768/1/33 → 49/33.4/25868/2/33，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 720p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 0/0/0/0 → 0/0/0/0。TS/RTP 的 VLC HTTP 计数可能停滞，不能用作丢帧判断。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=34 droppedBuffers=0 12:37:35.708 12:37:36.674。PT/包数/序号丢失 33/19172/0。采样总长 20.014305 秒。接收端按 4 秒区间（末段可不足 4 秒）统计含视频 PID 257/音频 PID 258 的包 3954/0 → 3739/0 → 3741/0 → 3667/0 → 3653/0 → 18/0。板端发送/超期未提交/逾期提交/DRM 帧 56629/0/0/1897。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 253　HDMI 1080p60 无音频 → TS/RTP H.264 1080p60 CBR 8Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win253- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258' -z rtp,streams
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，64.60 秒，mpv 1403437/1403442，CLI 3747807，VLC 25996。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=3877 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/33.4/24224/0/28 → 23/34.2/25120/0/30 → 49/34.6/25384/0/31，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 1080p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 0/0/0/0 → 0/0/0/0。TS/RTP 的 VLC HTTP 计数可能停滞，不能用作丢帧判断。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=37 droppedBuffers=0 12:39:49.570 12:39:50.558。PT/包数/序号丢失 33/16833/0。采样总长 20.012996 秒。接收端按 4 秒区间（末段可不足 4 秒）统计含视频 PID 257/音频 PID 258 的包 3257/0 → 3259/0 → 3196/0 → 3329/0 → 3390/0 → 2/0。板端发送/超期未提交/逾期提交/DRM 帧 53485/0/0/3808。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 254　HDMI 1080p60 无音频 → TS/RTP H.264 1080p60 VBR 4/8/12Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win254- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258' -z rtp,streams
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，65.37 秒，mpv 1415063/1415067，CLI 3753408，VLC 20888。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=3923 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/34.0/24740/0/28 → 26/36.0/25080/0/29 → 50/37.0/25812/0/29，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 1080p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 0/0/0/0 → 0/0/0/0。TS/RTP 的 VLC HTTP 计数可能停滞，不能用作丢帧判断。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=38 droppedBuffers=0 12:41:28.478 12:41:29.467。PT/包数/序号丢失 33/19050/0。采样总长 20.019323 秒。接收端按 4 秒区间（末段可不足 4 秒）统计含视频 PID 257/音频 PID 258 的包 3835/0 → 3758/0 → 3659/0 → 3723/0 → 3663/0 → 12/0。板端发送/超期未提交/逾期提交/DRM 帧 61041/0/0/3854。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 255　HDMI 1080p60 无音频 → TS/RTP H.265 1080p60 CBR 8Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win255- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258' -z rtp,streams
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，62.10 秒，mpv 1426822/1426828，CLI 3759427，VLC 33408。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=3727 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/37.4/24580/0/29 → 25/35.7/25112/0/30 → 49/35.4/25112/0/31，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 1080p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 0/0/0/0 → 0/0/0/0。TS/RTP 的 VLC HTTP 计数可能停滞，不能用作丢帧判断。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=38 droppedBuffers=0 12:43:07.118 12:43:08.094。PT/包数/序号丢失 33/16793/0。采样总长 20.049850 秒。接收端按 4 秒区间（末段可不足 4 秒）统计含视频 PID 257/音频 PID 258 的包 3346/0 → 3226/0 → 3308/0 → 3184/0 → 3289/0 → 38/0。板端发送/超期未提交/逾期提交/DRM 帧 51083/0/0/3659。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 256　HDMI 1080p60 无音频 → TS/RTP H.265 1080p60 VBR 4/8/12Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 60 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win256- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258' -z rtp,streams
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，68.60 秒，mpv 1438638/1438642，CLI 3765122，VLC 17772。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=4117 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/34.2/24924/1/29 → 23/38.4/24976/1/30 → 51/38.7/25344/2/30，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 1080p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 0/0/0/0 → 0/0/0/0。TS/RTP 的 VLC HTTP 计数可能停滞，不能用作丢帧判断。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=39 droppedBuffers=0 12:44:58.006 12:44:58.986。PT/包数/序号丢失 33/19224/0。采样总长 19.983686 秒。接收端按 4 秒区间（末段可不足 4 秒）统计含视频 PID 257/音频 PID 258 的包 3730/0 → 3944/0 → 3666/0 → 3786/0 → 3698/0。板端发送/超期未提交/逾期提交/DRM 帧 64158/0/0/4048。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 257　HDMI 1080p60 无音频 → TS/RTP H.264 1080p30 CBR 8Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win257- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258' -z rtp,streams
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，67.37 秒，mpv 1450883/1450887，CLI 3771086，VLC 36908。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4042 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/33.6/24824/1/28 → 26/30.2/25212/0/29 → 53/30.0/25744/0/30，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 1080p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 0/0/0/0 → 0/0/0/0。TS/RTP 的 VLC HTTP 计数可能停滞，不能用作丢帧判断。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=34 droppedBuffers=0 12:46:38.230 12:46:39.220。PT/包数/序号丢失 33/16817/0。采样总长 19.988003 秒。接收端按 4 秒区间（末段可不足 4 秒）统计含视频 PID 257/音频 PID 258 的包 3325/0 → 3296/0 → 3232/0 → 3254/0 → 3310/0。板端发送/超期未提交/逾期提交/DRM 帧 54481/0/0/1987。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 258　HDMI 1080p60 无音频 → TS/RTP H.264 1080p30 VBR 4/8/12Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win258- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258' -z rtp,streams
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，65.58 秒，mpv 1462565/1462573，CLI 3776765，VLC 23220。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=3936 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/31.2/24868/1/28 → 24/31.0/25820/0/30 → 49/30.8/26048/1/30，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 1080p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 0/0/0/0 → 0/0/0/0。TS/RTP 的 VLC HTTP 计数可能停滞，不能用作丢帧判断。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=34 droppedBuffers=0 12:48:17.190 12:48:18.138。PT/包数/序号丢失 33/18827/0。采样总长 20.061693 秒。接收端按 4 秒区间（末段可不足 4 秒）统计含视频 PID 257/音频 PID 258 的包 3791/0 → 3448/0 → 3887/0 → 3710/0 → 3564/0 → 27/0。板端发送/超期未提交/逾期提交/DRM 帧 59215/0/0/1935。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 259　HDMI 1080p60 无音频 → TS/RTP H.265 1080p30 CBR 8Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win259- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258' -z rtp,streams
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，65.85 秒，mpv 1473623/1473627，CLI 3782295，VLC 36948。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=3952 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/30.8/24736/1/30 → 23/29.3/24804/1/32 → 52/29.5/25732/0/34，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 1080p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 0/0/0/0 → 0/0/0/0。TS/RTP 的 VLC HTTP 计数可能停滞，不能用作丢帧判断。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=38 droppedBuffers=0 12:49:53.943 12:49:54.914。PT/包数/序号丢失 33/16540/0。采样总长 20.002672 秒。接收端按 4 秒区间（末段可不足 4 秒）统计含视频 PID 257/音频 PID 258 的包 3206/0 → 3235/0 → 3243/0 → 3223/0 → 3225/0 → 8/0。板端发送/超期未提交/逾期提交/DRM 帧 52094/0/0/1942。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 260　HDMI 1080p60 无音频 → TS/RTP H.265 1080p30 VBR 4/8/12Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 45386 --sdp "$d/output.sdp" --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300; cat "$d/output.sdp"
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win260- --snapshot-format=jpg rtp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,rtp -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258' -z rtp,streams
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，65.85 秒，mpv 1485380/1485384，CLI 3787970，VLC 31880。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=3952 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/29.0/25176/1/28 → 24/30.5/25576/1/31 → 52/31.0/25576/2/31，单轨 A/V 漂移不适用，audio_present 0→0→0→0。SDP m=video 45386 RTP/AVP 33，VLC TS/RTP 1080p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 0/0/0/0 → 0/0/0/0。TS/RTP 的 VLC HTTP 计数可能停滞，不能用作丢帧判断。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=35 droppedBuffers=0 12:51:36.491 12:51:37.432。PT/包数/序号丢失 33/19108/0。采样总长 20.002052 秒。接收端按 4 秒区间（末段可不足 4 秒）统计含视频 PID 257/音频 PID 258 的包 3677/0 → 3839/0 → 3736/0 → 3622/0 → 3830/0 → 4/0。板端发送/超期未提交/逾期提交/DRM 帧 59571/0/0/1943。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 261　HDMI 1080p60 无音频 → TS/UDP H.264 720p60 CBR 8Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win261- --snapshot-format=jpg udp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,mp2t -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，66.58 秒，mpv 1501638/1501642，CLI 3796010，VLC 31796。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=3996 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/38.2/24444/0/29 → 24/36.3/24964/1/31 → 53/37.1/25224/1/32，单轨 A/V 漂移不适用，audio_present 0→0→0→0。VLC TS/UDP 720p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 1251/5/0/0 → 2595/5/0/0。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=35 droppedBuffers=0 12:53:57.782 12:53:58.783。采样总长 20.021803 秒。接收端按 4 秒区间（末段可不足 4 秒）统计含视频 PID 257/音频 PID 258 的包 3319/0 → 3356/0 → 3290/0 → 3175/0 → 3189/0 → 17/0。板端发送/超期未提交/逾期提交/DRM 帧 53935/0/0/3927。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 262　HDMI 1080p60 无音频 → TS/UDP H.264 720p60 VBR 4/8/12Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 60 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win262- --snapshot-format=jpg udp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,mp2t -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，67.87 秒，mpv 1512861/1512865，CLI 3801639，VLC 2436。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=4073 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/38.6/25172/0/30 → 25/38.8/25612/1/31 → 50/38.3/25912/1/31，单轨 A/V 漂移不适用，audio_present 0→0→0→0。VLC TS/UDP 720p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 818/5/0/0 → 2485/5/0/0。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=33 droppedBuffers=0 12:55:38.070 12:55:39.058。采样总长 20.005754 秒。接收端按 4 秒区间（末段可不足 4 秒）统计含视频 PID 257/音频 PID 258 的包 3950/0 → 3722/0 → 3837/0 → 3730/0 → 3739/0 → 12/0。板端发送/超期未提交/逾期提交/DRM 帧 60645/0/0/4004。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 263　记录 HDMI TS/UDP H.265 720p60 CBR 快照证据不足

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win263- --snapshot-format=jpg udp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,mp2t -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，64.10 秒，mpv 1526067/1526071，CLI 3807929，VLC 8452。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=3846 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/36.0/24796/2/30 → 24/37.4/25308/1/32 → 50/37.2/25308/0/33，单轨 A/V 漂移不适用，audio_present 0→0→0→0。VLC TS/UDP 720p60 单视频轨，两张快照动作接近，显示/丢帧/音频/丢音 779/5/0/0 → 2370/5/0/0。接收端视频/音频 PID 分段包数 3334/0 → 3248/0 → 3174/0 → 3268/0 → 3319/0 → 50/0。快照不能清楚证明动作变化，重测。peakQueued=37 droppedBuffers=0 12:57:29.874 12:57:30.876，caller_stop，设备释放。

### 264　HDMI 1080p60 无音频 → TS/UDP H.265 720p60 CBR 8Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win264- --snapshot-format=jpg udp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,mp2t -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，72.60 秒，mpv 1539328/1539333，CLI 3814574，VLC 35140。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4356 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/36.8/24776/0/30 → 26/37.8/25556/0/31 → 39/37.3/25556/1/32 → 56/37.4/25556/1/32，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC TS/UDP 720p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 810/5/0/0 → 1732/5/0/0 → 2675/5/0/0。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=36 droppedBuffers=0 12:59:35.472 12:59:36.453。采样总长 20.000869 秒。接收端按 4 秒区间（末段可不足 4 秒）统计含视频 PID 257/音频 PID 258 的包 3229/0 → 3394/0 → 3374/0 → 3216/0 → 3309/0 → 3/0。板端发送/超期未提交/逾期提交/DRM 帧 57926/0/0/4288。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 265　HDMI 1080p60 无音频 → TS/UDP H.265 720p60 VBR 4/8/12Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win265- --snapshot-format=jpg udp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,mp2t -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，69.85 秒，mpv 1551779/1551783，CLI 3820495，VLC 29860。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=4192 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/36.0/25000/0/29 → 22/40.1/25312/1/30 → 37/40.0/25312/1/30 → 56/39.4/25440/2/31，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC TS/UDP 720p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 868/5/0/0 → 1689/5/0/0 → 2798/5/0/0。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=33 droppedBuffers=0 13:01:18.143 13:01:19.120。采样总长 20.092605 秒。接收端按 4 秒区间（末段可不足 4 秒）统计含视频 PID 257/音频 PID 258 的包 3836/0 → 3768/0 → 3834/0 → 3775/0 → 3735/0 → 91/0。板端发送/超期未提交/逾期提交/DRM 帧 63473/0/0/4123。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 266　HDMI 1080p60 无音频 → TS/UDP H.264 720p30 CBR 8Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win266- --snapshot-format=jpg udp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,mp2t -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，70.10 秒，mpv 1567075/1567084，CLI 3828132，VLC 14580。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4207 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/31.2/24128/0/29 → 24/31.6/25172/0/29 → 38/32.8/25172/0/29 → 54/32.6/25240/0/29，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC TS/UDP 720p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 403/0/0/0 → 873/0/0/0 → 1383/0/0/0。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=30 droppedBuffers=0 13:03:31.303 13:03:32.271。采样总长 20.090801 秒。接收端按 4 秒区间（末段可不足 4 秒）统计含视频 PID 257/音频 PID 258 的包 3272/0 → 3186/0 → 3273/0 → 3228/0 → 3329/0 → 62/0。板端发送/超期未提交/逾期提交/DRM 帧 54345/0/0/2070。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 267　HDMI 1080p60 无音频 → TS/UDP H.264 720p30 VBR 4/8/12Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win267- --snapshot-format=jpg udp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,mp2t -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，70.37 秒，mpv 1579023/1579027，CLI 3834101，VLC 33960。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=4223 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/31.2/24856/0/31 → 23/31.0/25776/0/31 → 41/31.4/26040/0/31 → 56/31.3/26040/1/31，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC TS/UDP 720p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 474/0/0/0 → 919/0/0/0 → 1391/0/0/0。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=32 droppedBuffers=0 13:05:15.602 13:05:16.563。采样总长 20.003502 秒。接收端按 4 秒区间（末段可不足 4 秒）统计含视频 PID 257/音频 PID 258 的包 3824/0 → 3796/0 → 3472/0 → 3994/0 → 3655/0 → 8/0。板端发送/超期未提交/逾期提交/DRM 帧 61942/0/0/2078。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 268　HDMI 1080p60 无音频 → TS/UDP H.265 720p30 CBR 8Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win268- --snapshot-format=jpg udp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,mp2t -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，69.07 秒，mpv 1591122/1591129，CLI 3839959，VLC 15228。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4145 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/31.2/25064/0/28 → 23/32.3/25320/0/29 → 37/32.5/25320/0/29 → 55/32.6/25632/0/29，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC TS/UDP 720p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 400/0/0/0 → 884/0/0/0 → 1345/0/0/0。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=30 droppedBuffers=0 13:07:00.806 13:07:01.797。采样总长 20.073125 秒。接收端按 4 秒区间（末段可不足 4 秒）统计含视频 PID 257/音频 PID 258 的包 3323/0 → 3232/0 → 3128/0 → 3259/0 → 3201/0 → 97/0。板端发送/超期未提交/逾期提交/DRM 帧 53526/0/0/2040。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 269　HDMI 1080p60 无音频 → TS/UDP H.265 720p30 VBR 4/8/12Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win269- --snapshot-format=jpg udp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,mp2t -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，71.35 秒，mpv 1603606/1603610，CLI 3845953，VLC 17004。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=4282 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/30.2/24752/1/29 → 23/31.9/25804/1/32 → 37/31.3/26068/1/32 → 54/31.8/26068/1/32，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC TS/UDP 720p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 425/1/0/0 → 935/1/0/0 → 1397/1/0/0。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=33 droppedBuffers=0 13:08:47.033 13:08:48.007。采样总长 19.985943 秒。接收端按 4 秒区间（末段可不足 4 秒）统计含视频 PID 257/音频 PID 258 的包 3848/0 → 3483/0 → 3870/0 → 3798/0 → 3848/0。板端发送/超期未提交/逾期提交/DRM 帧 64044/0/0/2107。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 270　HDMI 1080p60 无音频 → TS/UDP H.264 1080p60 CBR 8Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win270- --snapshot-format=jpg udp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,mp2t -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，80.10 秒，mpv 1616272/1616276，CLI 3852055，VLC 2820。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4807 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/33.6/24356/0/28 → 24/33.7/25024/0/28 → 48/33.2/25080/0/29 → 66/33.7/25096/0/30，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC TS/UDP 1080p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 1422/5/0/0 → 2266/5/0/0 → 3277/5/0/0。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=35 droppedBuffers=0 13:10:46.249 13:10:47.241。采样总长 20.068998 秒。接收端按 4 秒区间（末段可不足 4 秒）统计含视频 PID 257/音频 PID 258 的包 3239/0 → 3289/0 → 3307/0 → 3330/0 → 3283/0 → 59/0。板端发送/超期未提交/逾期提交/DRM 帧 66243/0/0/4740。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 271　HDMI 1080p60 无音频 → TS/UDP H.264 1080p60 VBR 4/8/12Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win271- --snapshot-format=jpg udp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,mp2t -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，71.87 秒，mpv 1629073/1629087，CLI 3865468，VLC 35696。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=4313 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/36.4/24560/1/27 → 22/36.9/25268/1/29 → 43/36.8/25268/0/29 → 59/36.3/25268/1/29，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC TS/UDP 1080p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 1155/5/0/0 → 2175/5/0/0 → 2966/5/0/0。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=35 droppedBuffers=0 13:12:28.826 13:12:29.808。采样总长 20.029197 秒。接收端按 4 秒区间（末段可不足 4 秒）统计含视频 PID 257/音频 PID 258 的包 3685/0 → 3825/0 → 3635/0 → 3770/0 → 3629/0 → 24/0。板端发送/超期未提交/逾期提交/DRM 帧 67121/0/0/4244。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 272　记录 HDMI 无音频 TS/UDP H.265 1080p60 CBR 8Mbps 时序查询 EINVAL

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win272- --snapshot-format=jpg udp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,mp2t -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，67.78 秒，mpv 1641381/1641385，CLI 3871204，VLC 10888。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4068 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/33.4/24364/0/29 → 24/33.6/24912/0/29 → 37/34.8/24764/0/29 → 56/34.3/24764/0/29，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC TS/UDP 1080p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 780/5/0/0 → 1677/5/0/0 → 2777/5/0/0。接收端视频/音频 PID 分段包数 3378/0 → 3223/0 → 3293/0 → 3343/0 → 3290/0 → 37/0。13:14:11.052 附近采集失败，CLI 自行退出 1，IoFailure: HDMI VIDIOC_QUERY_DV_TIMINGS (native=22)。发送 57009，超期未提交/逾期提交 0/0，peakQueued=32 droppedBuffers=0 13:14:11.053 13:14:11.059。设备已释放。dmesg -T | grep -i hdmirx 最后一组仅见 rcv frames、stream start stopping、stream stopping finished。13:14:26 前 v4l2-ctl -d /dev/video11 --query-dv-timings 显示 1920×1080p60 148500000 Hz，无法证明失败瞬间信号稳定。纯视频亦可复现，未通过。

### 273　HDMI 1080p60 无音频 → TS/UDP H.265 1080p60 CBR 8Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win273- --snapshot-format=jpg udp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,mp2t -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，72.10 秒，mpv 1655542/1655546，CLI 3878340，VLC 37500。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4327 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/35.2/24148/0/28 → 26/34.8/24852/0/28 → 40/35.3/24876/0/29 → 55/35.1/24876/0/29，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC TS/UDP 1080p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 805/5/0/0 → 1645/5/0/0 → 2670/5/0/0。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=34 droppedBuffers=0 13:16:20.534 13:16:21.527。采样总长 19.983695 秒。接收端按 4 秒区间（末段可不足 4 秒）统计含视频 PID 257/音频 PID 258 的包 3319/0 → 3272/0 → 3136/0 → 3290/0 → 3347/0。板端发送/超期未提交/逾期提交/DRM 帧 59366/0/0/4258。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 274　HDMI 1080p60 无音频 → TS/UDP H.265 1080p60 VBR 4/8/12Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 60 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win274- --snapshot-format=jpg udp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,mp2t -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，71.85 秒，mpv 1668495/1668499，CLI 3884593，VLC 17004。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=4312 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/34.4/24388/1/27 → 22/36.0/25180/1/29 → 40/34.9/25180/1/29 → 55/35.1/25180/2/29，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC TS/UDP 1080p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 804/5/0/0 → 1731/5/0/0 → 2798/5/0/0。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=38 droppedBuffers=0 13:18:09.367 13:18:10.344。采样总长 20.086103 秒。接收端按 4 秒区间（末段可不足 4 秒）统计含视频 PID 257/音频 PID 258 的包 3698/0 → 3624/0 → 3876/0 → 3838/0 → 3667/0 → 187/0。板端发送/超期未提交/逾期提交/DRM 帧 66855/0/0/4243。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 275　HDMI 1080p60 无音频 → TS/UDP H.264 1080p30 CBR 8Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win275- --snapshot-format=jpg udp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,mp2t -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，68.10 秒，mpv 1680634/1680638，CLI 3890520，VLC 35408。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4087 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/28.4/24056/0/26 → 24/31.5/24964/2/28 → 36/30.9/24964/0/28 → 55/31.1/24964/0/28，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC TS/UDP 1080p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 391/1/0/0 → 890/1/0/0 → 1357/1/0/0。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=32 droppedBuffers=0 13:19:52.774 13:19:53.745。采样总长 20.007126 秒。接收端按 4 秒区间（末段可不足 4 秒）统计含视频 PID 257/音频 PID 258 的包 3373/0 → 3282/0 → 3247/0 → 3227/0 → 3073/0 → 21/0。板端发送/超期未提交/逾期提交/DRM 帧 54871/0/0/2010。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 276　HDMI 1080p60 无音频 → TS/UDP H.264 1080p30 VBR 4/8/12Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win276- --snapshot-format=jpg udp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,mp2t -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，68.12 秒，mpv 1692626/1692633，CLI 3896549，VLC 35516。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=4086 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/31.2/24232/0/28 → 25/29.8/25680/0/29 → 36/30.1/25680/2/29 → 53/30.0/25680/1/29，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC TS/UDP 1080p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 407/0/0/0 → 835/0/0/0 → 1342/0/0/0。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=32 droppedBuffers=0 13:21:34.774 13:21:35.737。采样总长 20.078671 秒。接收端按 4 秒区间（末段可不足 4 秒）统计含视频 PID 257/音频 PID 258 的包 3622/0 → 3815/0 → 3711/0 → 3606/0 → 3878/0 → 73/0。板端发送/超期未提交/逾期提交/DRM 帧 61838/0/0/2010。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 277　HDMI 1080p60 无音频 → TS/UDP H.265 1080p30 CBR 8Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win277- --snapshot-format=jpg udp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,mp2t -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，72.37 秒，mpv 1704727/1704731，CLI 3902193，VLC 32504。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4343 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/29.8/24724/0/27 → 24/30.4/24860/0/29 → 37/30.9/24860/0/29 → 61/30.6/24860/0/29，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC TS/UDP 1080p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 419/0/0/0 → 846/0/0/0 → 1493/0/0/0。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=32 droppedBuffers=0 13:23:20.525 13:23:21.530。采样总长 19.999590 秒。接收端按 4 秒区间（末段可不足 4 秒）统计含视频 PID 257/音频 PID 258 的包 3198/0 → 3222/0 → 3249/0 → 3336/0 → 3244/0。板端发送/超期未提交/逾期提交/DRM 帧 57918/0/0/2138。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 278　HDMI 1080p60 无音频 → TS/UDP H.265 1080p30 VBR 4/8/12Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:45386 --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win278- --snapshot-format=jpg udp://@:45386
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and udp dst port 45386' -d udp.port==45386,mp2t -a duration:20 -q -z 'io,stat,4,mp2t.pid==257,mp2t.pid==258'
desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，67.60 秒，mpv 1718599/1718603，CLI 3908796，VLC 28040。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=4057 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/28.6/24672/1/28 → 22/30.5/25620/1/29 → 36/30.4/25620/1/31 → 55/30.1/25616/1/31，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC TS/UDP 1080p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 376/0/0/0 → 864/0/0/0 → 1320/0/0/0。最终峰值、丢弃及发送结束/采集汇总时间 peakQueued=35 droppedBuffers=0 13:25:14.251 13:25:15.214。采样总长 20.006439 秒。接收端按 4 秒区间（末段可不足 4 秒）统计含视频 PID 257/音频 PID 258 的包 3681/0 → 3858/0 → 3768/0 → 3510/0 → 3892/0 → 13/0。板端发送/超期未提交/逾期提交/DRM 帧 60974/0/0/1995。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 279　HDMI 1080p60 无音频 → RTSP H.264 720p60 CBR 8Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log"; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win279- --snapshot-format=jpg --rtsp-tcp --rtsp-frame-buffer-size=1000000 rtsp://192.168.130.229:8554/hdmi
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?
```

2026-12-21，9b12e52e，69.60 秒，mpv 1736521/1736526，CLI 3917920，VLC 14100。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4175 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/21.2/23348/0/14 → 25/20.5/23268/0/14 → 37/20.8/23268/0/15 → 57/20.4/23528/0/15，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 720p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 860/7/0/0 → 1790/7/0/0 → 2732/7/0/0。MediaMTX PID 3917900，发布及 TCP 读取单轨 H264，DRM 帧 4174，软件帧 0，最终队列峰值 15，丢弃 0，服务退出 0，8554 已释放。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 280　HDMI 1080p60 无音频 → RTSP H.264 720p60 VBR 4/8/12Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log"; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 60 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win280- --snapshot-format=jpg --rtsp-tcp --rtsp-frame-buffer-size=1000000 rtsp://192.168.130.229:8554/hdmi
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?
```

2026-12-21，9b12e52e，68.58 秒，mpv 1750541/1750545，CLI 3924598，VLC 21020。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=4116 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/20.6/23168/0/13 → 24/21.3/23424/0/15 → 37/21.0/23336/0/15 → 55/20.7/23336/0/15，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 720p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 797/1/0/0 → 1652/1/0/0 → 2628/1/0/0。MediaMTX PID 3924537，发布及 TCP 读取单轨 H264，DRM 帧 4115，软件帧 0，最终队列峰值 15，丢弃 0，服务退出 0，8554 已释放。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 281　HDMI 1080p60 无音频 → RTSP H.265 720p60 CBR 8Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log"; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win281- --snapshot-format=jpg --rtsp-tcp --rtsp-frame-buffer-size=1000000 rtsp://192.168.130.229:8554/hdmi
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?
```

2026-12-21，9b12e52e，76.85 秒，mpv 1767762/1767769，CLI 3939221，VLC 24204。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4612 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/21.2/23260/0/13 → 24/21.3/23260/0/13 → 41/21.3/23260/0/13 → 64/21.4/23260/0/13，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 720p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 1034/4/0/0 → 2018/4/0/0 → 3019/4/0/0。MediaMTX PID 3939027，发布及 TCP 读取单轨 H265，DRM 帧 4611，软件帧 0，最终队列峰值 13，丢弃 0，服务退出 0，8554 已释放。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 282　记录 HDMI 无音频 RTSP H.265 720p60 VBR 4/8/12Mbps VLC 丢帧增长

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log"; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win282- --snapshot-format=jpg --rtsp-tcp --rtsp-frame-buffer-size=1000000 rtsp://192.168.130.229:8554/hdmi
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?
```

2026-12-21，9b12e52e，68.33 秒，mpv 1781898/1781912，CLI 3945672，VLC 17468。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=4101 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/21.2/23300/0/13 → 26/21.3/23556/0/15 → 38/21.2/23556/0/15 → 54/21.4/23556/0/15，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 720p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 647/21/0/0 → 1458/42/0/0 → 2318/51/0/0。MediaMTX PID 3945658，发布及 TCP 读取单轨 H265，DRM 帧 4101，软件帧 0，最终队列峰值 15，丢弃 0，服务退出 0，8554 已释放。caller_stop，采集设备释放。VLC 丢帧累计 21→42→51，观测中新增 30 帧，未通过，原因待查。

### 283　HDMI 1080p60 无音频 → RTSP H.265 720p60 VBR 4/8/12Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log"; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win283- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win283.log --rtsp-tcp --rtsp-frame-buffer-size=1000000 rtsp://192.168.130.229:8554/hdmi
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?
```

2026-12-21，9b12e52e，78.85 秒，mpv 1796767/1796772，CLI 3952780，VLC 29364。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=4732 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/22.0/23392/0/13 → 25/20.6/23392/0/13 → 45/20.9/23392/0/13 → 62/20.9/23392/0/13，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 720p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 1219/23/0/0 → 1968/23/0/0 → 3217/23/0/0。VLC D3D11VA RTX 4060，1000 ms 缓冲，日志可见 buffer deadlock prevented 和 23 条 picture is too late，末行截断。首次采样已丢 23 帧，后续未增长，未复现第 282 轮持续增长，不能据此解释上一轮原因。MediaMTX PID 3952674，发布及 TCP 读取单轨 H265，DRM 帧 4731，软件帧 0，最终队列峰值 13，丢弃 0，服务退出 0，8554 已释放。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 284　记录 HDMI RTSP H.264 720p30 CBR 快照不足和一次迟到

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log"; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win284- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win284.log --rtsp-tcp --rtsp-frame-buffer-size=1000000 rtsp://192.168.130.229:8554/hdmi
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?
```

2026-12-21，9b12e52e，68.10 秒，mpv 1819559/1819563，CLI 3962930，VLC 36444。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4086 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/17.6/23468/0/13 → 25/16.7/23468/0/13 → 39/16.4/23468/0/13 → 56/16.6/23612/0/13，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 720p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 402/0/0/0 → 779/1/0/0 → 1138/1/0/0。MediaMTX PID 3962900，发布及 TCP 读取单轨 H264，DRM 帧 2044，软件帧 0，最终队列峰值 13，丢弃 0，服务退出 0，8554 已释放。caller_stop，采集设备释放。VLC D3D11VA，日志 picture is too late 1 条，计数 0→1→1。三个采样点仅两张快照落盘，本轮不填入矩阵。

### 285　记录 HDMI RTSP H.264 720p30 CBR VLC 播放时钟重置

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log"; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win285- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win285.log --rtsp-tcp --rtsp-frame-buffer-size=1000000 rtsp://192.168.130.229:8554/hdmi
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?
```

2026-12-21，9b12e52e，74.60 秒，mpv 1835070/1835074，CLI 3969658，VLC 33960。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4477 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/17.2/23308/0/13 → 27/16.8/23308/0/14 → 42/16.8/23308/0/14 → 61/16.7/23308/0/14，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 720p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 425/3/0/0 → 865/3/0/0 → 1330/3/0/0。MediaMTX PID 3969567，发布及 TCP 读取单轨 H264，DRM 帧 2239，软件帧 0，最终队列峰值 14，丢弃 0，服务退出 0，8554 已释放。caller_stop，采集设备释放。D3D11VA，3 次 picture is too late。日志 279 行首次缓冲 1012 ms，360–364 行 PCR too late、ES_OUT_RESET_PCR、no reference clock、Could not convert timestamp，394–396 行二次缓冲 1033 ms、buffer deadlock prevented。存在播放时钟重置，不计通过。

### 286　记录 HDMI RTSP H.264 720p30 CBR VLC 迟到最高 460ms

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log"; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win286- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win286.log --rtsp-tcp --rtsp-frame-buffer-size=1000000 rtsp://192.168.130.229:8554/hdmi
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?
```

2026-12-21，9b12e52e，73.58 秒，mpv 1851680/1851684，CLI 3977227，VLC 4388。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4414 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/16.8/23280/0/13 → 25/16.9/23280/0/13 → 42/16.8/23280/0/13 → 58/16.8/23280/0/13，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 720p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 407/1/0/0 → 864/19/0/0 → 1400/19/0/0。MediaMTX PID 3977205，发布及 TCP 读取单轨 H264，DRM 帧 2208，软件帧 0，最终队列峰值 13，丢弃 0，服务退出 0，8554 已释放。caller_stop，采集设备释放。VLC D3D11VA，buffer deadlock prevented，19 次 picture is too late，含连续 364→331→298→264→231→198 ms 与 460→426→393→360→326 ms。采样新增丢帧 18，未通过。

### 287　记录 HDMI RTSP H.264 720p30 CBR 接收间隔与迟到帧

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log"; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win287- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win287.log --rtsp-tcp --rtsp-frame-buffer-size=1000000 rtsp://192.168.130.229:8554/hdmi
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and tcp src port 8554 and dst host 192.168.96.122' -a duration:44 -q -z 'io,stat,0,MAX(frame.time_delta)frame.time_delta,tcp.analysis.retransmission,tcp.analysis.lost_segment,tcp.len>0'
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?
```

2026-12-21，9b12e52e，78.57 秒，mpv 1868282/1868300，CLI 3984576，VLC 12012。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4715 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/16.8/23420/0/13 → 27/16.5/23420/0/13 → 45/16.6/23420/0/13 → 64/16.5/23420/0/13，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 720p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 424/6/0/0 → 859/27/0/0 → 1412/27/0/0。MediaMTX PID 3984396，发布及 TCP 读取单轨 H264，DRM 帧 2358，软件帧 0，最终队列峰值 13，丢弃 0，服务退出 0，8554 已释放。caller_stop，采集设备释放。VLC D3D11VA，buffer deadlock prevented，27 条 picture is too late，含 725 ms，首张快照局部块状异常。单向捕获 42.6 秒 27601 包，最大相邻间隔 83.006 ms，重传标记 6，lost_segment 0，含载荷 27588 包。不能排除 TCP 队头阻塞或本机显示停顿。未通过。

### 288　诊断 HDMI RTSP H.264 720p30 CBR 不触发快照仍丢帧

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log"; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win288- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win288.log --rtsp-tcp --rtsp-frame-buffer-size=1000000 rtsp://192.168.130.229:8554/hdmi
& 'D:/Wireshark/tshark.exe' -i 7 -f 'src host 192.168.130.229 and tcp src port 8554 and dst host 192.168.96.122' -a duration:44 -q -z 'io,stat,0,MAX(frame.time_delta)frame.time_delta,tcp.analysis.retransmission,tcp.analysis.lost_segment,tcp.len>0'
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?
```

2026-12-21，9b12e52e，74.85 秒，mpv 1885405/1885413，CLI 3992072，VLC 11708。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4492 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/17.0/23044/0/13 → 24/16.5/23300/0/13 → 42/16.4/23216/0/13 → 59/16.4/23216/0/13，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 720p30 单视频轨，未请求快照，显示/丢帧/音频/丢音 482/0/0/0 → 870/18/0/0 → 1368/45/0/0。MediaMTX PID 3991980，发布及 TCP 读取单轨 H264，DRM 帧 2246，软件帧 0，最终队列峰值 13，丢弃 0，服务退出 0，8554 已释放。caller_stop，采集设备释放。仅 GET /requests/status.json，未发送 snapshot。D3D11VA，28 条 picture is too late，PCR too late、再次缓冲 1033 ms，buffer deadlock prevented。单向捕获 43.1 秒最大相邻间隔 83.725 ms，重传及 lost_segment 标记均 0，含载荷 28849 包。无快照仍新增 45 帧丢失，诊断不计通过。

### 289　记录 HDMI RTSP H.264 720p30 CBR 8Mbps 发布和接收时戳及采集 EINVAL

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log";
python3 -u - >"$d/probe.log" 2>&1 <<'PY' &
import subprocess,struct,collections,signal,os
p=subprocess.Popen(['tcpdump','-U','-n','-i','lo','-s','0','-w','-','tcp dst port 8554 and dst host 127.0.0.1'],stdout=subprocess.PIPE)
print('tcpdump_pid',p.pid)
signal.signal(signal.SIGTERM,lambda *_:p.send_signal(signal.SIGINT))
s=p.stdout
assert len(s.read(24))==24
buf=b''
seq=None
marks=[]
errors=0
while True:
 h=s.read(16)
 if len(h)!=16:break
 sec,us,n,_=struct.unpack('<IIII',h)
 ip=s.read(n)[14:]
 tcp=ip[(ip[0]&15)*4:]
 data=tcp[(tcp[12]>>4)*4:]
 if not data:continue
 q=int.from_bytes(tcp[4:8],'big')
 if seq!=None and q!=seq:errors+=1
 seq=(q+len(data))%2**32
 buf+=data
 while len(buf)>=4:
  if buf[0]!=36:
   if b'\r\n\r\n' not in buf:break
   head,rest=buf.split(b'\r\n\r\n',1)
   size=next((int(x.split(b':')[1]) for x in head.lower().splitlines() if x.startswith(b'content-length:')),0)
   if len(rest)<size:break
   buf=rest[size:]
   continue
  size=int.from_bytes(buf[2:4],'big')
  if len(buf)<4+size:break
  if buf[1]==0 and buf[5]&128:marks.append((sec*1000000+us,int.from_bytes(buf[8:12],'big')))
  buf=buf[4+size:]
print('tcp_rc',p.wait(),'seq_errors',errors,'markers',len(marks))
if len(marks)>1:
 dt=[((b[1]-a[1])%2**32,b[0]-a[0]) for a,b in zip(marks,marks[1:])]
 print('ticks',collections.Counter(x for x,y in dt).most_common(6))
 print('first_last',marks[0][1],marks[-1][1],'max_gap_us',max(y for x,y in dt))
PY
probe=$!; sleep 1; echo probe=$probe; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win289- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win289.log --rtsp-tcp --rtsp-frame-buffer-size=1000000 rtsp://192.168.130.229:8554/hdmi
& 'D:/Wireshark/tshark.exe' -i 7 -f 'host 192.168.130.229 and tcp port 8554' -d tcp.port==8554,rtsp -a duration:44 -Y 'rtp.marker==1' -T fields -e frame.time_relative -e rtp.timestamp -e rtp.marker
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?; if [ "$(ps -p "$probe" -o ppid=|xargs)" = "$$" ] && [ "$(ps -p "$probe" -o comm=)" = python3 ]; then kill -TERM "$probe"; fi; wait "$probe"; cat "$d/probe.log"
```

2026-12-21，9b12e52e，50.28 秒，mpv 1908520/1908524，CLI 4002662，VLC 2816。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=3018 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/17.8/23104/0/13 → 26/17.7/23360/0/13 → 42/17.5/23360/0/13，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 720p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 447/0/0/0 → 884/0/0/0。MediaMTX 4002635 单轨 H264，probe 4002652、tcpdump 4002658。发布回环 TCP 序号无缺口，内核丢弃 0，1510 个帧标记 2050956807 至 2055483807，1509 个步长全为 3000，最大间隔 78.303 ms。Windows 1063 个 True 标记 2052291807 至 2055483807，最大间隔 257.102 ms，两个步长为 6000，其余 3000，未排除解析遗漏。VLC 两次采样未见丢帧，日志 buffer deadlock prevented。CLI 自行退出 1，IoFailure: HDMI VIDIOC_QUERY_DV_TIMINGS (native=22)，最终 errors=1，队列峰值 13、丢弃 0，采集设备、服务及探针均释放。未通过。

### 290　记录 HDMI RTSP H.264 720p30 CBR 出口抓取证据不足

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log";
python3 -u - >"$d/probe.log" 2>&1 <<'PY' &
import subprocess,struct,collections,signal,os
p=subprocess.Popen(['tcpdump','-U','-n','-i','lo','-s','0','-w','-','tcp dst port 8554 and dst host 127.0.0.1'],stdout=subprocess.PIPE)
print('tcpdump_pid',p.pid)
signal.signal(signal.SIGTERM,lambda *_:p.send_signal(signal.SIGINT))
s=p.stdout
assert len(s.read(24))==24
buf=b''
seq=None
marks=[]
errors=0
while True:
 h=s.read(16)
 if len(h)!=16:break
 sec,us,n,_=struct.unpack('<IIII',h)
 ip=s.read(n)[14:]
 tcp=ip[(ip[0]&15)*4:]
 data=tcp[(tcp[12]>>4)*4:]
 if not data:continue
 q=int.from_bytes(tcp[4:8],'big')
 if seq!=None and q!=seq:errors+=1
 seq=(q+len(data))%2**32
 buf+=data
 while len(buf)>=4:
  if buf[0]!=36:
   if b'\r\n\r\n' not in buf:break
   head,rest=buf.split(b'\r\n\r\n',1)
   size=next((int(x.split(b':')[1]) for x in head.lower().splitlines() if x.startswith(b'content-length:')),0)
   if len(rest)<size:break
   buf=rest[size:]
   continue
  size=int.from_bytes(buf[2:4],'big')
  if len(buf)<4+size:break
  if buf[1]==0 and buf[5]&128:marks.append((sec*1000000+us,int.from_bytes(buf[8:12],'big')))
  buf=buf[4+size:]
print('tcp_rc',p.wait(),'seq_errors',errors,'markers',len(marks))
if len(marks)>1:
 dt=[((b[1]-a[1])%2**32,b[0]-a[0]) for a,b in zip(marks,marks[1:])]
 print('ticks',collections.Counter(x for x,y in dt).most_common(6))
 print('first_last',marks[0][1],marks[-1][1],'max_gap_us',max(y for x,y in dt))
PY
probe=$!
python3 -u - >"$d/egress.log" 2>&1 <<'PY' &
import subprocess,struct,collections,signal,os
p=subprocess.Popen(['tcpdump','-U','-n','-i','eth0','-s','0','-w','-','tcp src port 8554 and dst host 192.168.96.122'],stdout=subprocess.PIPE)
print('tcpdump_pid',p.pid)
signal.signal(signal.SIGTERM,lambda *_:p.send_signal(signal.SIGINT))
s=p.stdout
assert len(s.read(24))==24
buf=b''
seq=None
marks=[]
errors=0
while True:
 h=s.read(16)
 if len(h)!=16:break
 sec,us,n,_=struct.unpack('<IIII',h)
 ip=s.read(n)[14:]
 tcp=ip[(ip[0]&15)*4:]
 data=tcp[(tcp[12]>>4)*4:]
 if not data:continue
 q=int.from_bytes(tcp[4:8],'big')
 if seq!=None and q!=seq:errors+=1
 seq=(q+len(data))%2**32
 buf+=data
 while len(buf)>=4:
  if buf[0]!=36:
   if b'\r\n\r\n' not in buf:break
   head,rest=buf.split(b'\r\n\r\n',1)
   size=next((int(x.split(b':')[1]) for x in head.lower().splitlines() if x.startswith(b'content-length:')),0)
   if len(rest)<size:break
   buf=rest[size:]
   continue
  size=int.from_bytes(buf[2:4],'big')
  if len(buf)<4+size:break
  if buf[1]==0 and buf[5]&128:marks.append((sec*1000000+us,int.from_bytes(buf[8:12],'big')))
  buf=buf[4+size:]
print('tcp_rc',p.wait(),'seq_errors',errors,'markers',len(marks))
if len(marks)>1:
 dt=[((b[1]-a[1])%2**32,b[0]-a[0]) for a,b in zip(marks,marks[1:])]
 print('ticks',collections.Counter(x for x,y in dt).most_common(6))
 print('first_last',marks[0][1],marks[-1][1],'max_gap_us',max(y for x,y in dt))
PY
egress=$!; sleep 1; echo probe=$probe egress=$egress; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win290- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win290.log --rtsp-tcp --rtsp-frame-buffer-size=1000000 rtsp://192.168.130.229:8554/hdmi
& 'D:/Wireshark/tshark.exe' -i 7 -f 'host 192.168.130.229 and tcp port 8554' -d tcp.port==8554,rtsp -a duration:44 -Y 'rtp.marker==1' -T fields -e frame.time_relative -e rtp.timestamp -e rtp.marker
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?; if [ "$(ps -p "$probe" -o ppid=|xargs)" = "$$" ] && [ "$(ps -p "$probe" -o comm=)" = python3 ]; then kill -TERM "$probe"; fi; wait "$probe"; cat "$d/probe.log"; if [ "$(ps -p "$egress" -o ppid=|xargs)" = "$$" ] && [ "$(ps -p "$egress" -o comm=)" = python3 ]; then kill -TERM "$egress"; fi; wait "$egress"; cat "$d/egress.log"
```

2026-12-21，9b12e52e，70.82 秒，mpv 1930645/1930649，CLI 4012819，VLC 33032。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4250 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/18.2/23344/0/13 → 24/16.2/23604/0/15 → 38/14.3/23604/0/15 → 57/13.3/23604/0/15，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 720p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 359/16/0/0 → 795/16/0/0 → 1329/16/0/0。MediaMTX PID 4012773，发布及 TCP 读取单轨 H264，DRM 帧 2126，软件帧 0，最终队列峰值 15，丢弃 0，服务退出 0，8554 已释放。caller_stop，采集设备释放。探针 4012801/4012802，tcpdump 4012804/4012805。回环 2120 个帧标记 2077401583 至 2083758583，全部步长 3000，最大间隔 79.032 ms。出口探针 TCP 序号异常 69，内核抓取丢包 4810，仅解析 107 个标记；Windows 筛选结果为空。首张快照有块状异常，VLC D3D11VA 16 条迟到、buffer deadlock prevented。诊断无完整对照，不计通过。

### 291　定位 HDMI RTSP H.264 720p30 CBR 8Mbps 发布连续但 MediaMTX 慢读丢弃

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log";
python3 -u - >"$d/probe.log" 2>&1 <<'PY' &
import subprocess,struct,collections,signal,os
p=subprocess.Popen(['tcpdump','-B','4096','-n','-i','lo','-s','0','-w','-','tcp dst port 8554 and dst host 127.0.0.1'],stdout=subprocess.PIPE)
print('tcpdump_pid',p.pid)
signal.signal(signal.SIGTERM,lambda *_:p.send_signal(signal.SIGINT))
s=p.stdout
assert len(s.read(24))==24
buf=b''
seq=None
marks=[]
errors=0
while True:
 h=s.read(16)
 if len(h)!=16:break
 sec,us,n,_=struct.unpack('<IIII',h)
 ip=s.read(n)[14:]
 tcp=ip[(ip[0]&15)*4:]
 data=tcp[(tcp[12]>>4)*4:]
 if not data:continue
 q=int.from_bytes(tcp[4:8],'big')
 if errors<0:continue
 if seq!=None and q!=seq:
  if q>seq:
   errors=-1
   continue
  errors+=1
  if q+len(data)<=seq:continue
  data=data[seq-q:]
  q=seq
 if len(buf)>131072:
  errors=-2
  continue
 seq=(q+len(data))%2**32
 buf+=data
 while len(buf)>=4:
  if buf[0]!=36:
   if b'\r\n\r\n' not in buf:break
   head,rest=buf.split(b'\r\n\r\n',1)
   size=next((int(x.split(b':')[1]) for x in head.lower().splitlines() if x.startswith(b'content-length:')),0)
   if len(rest)<size:break
   buf=rest[size:]
   continue
  size=int.from_bytes(buf[2:4],'big')
  if len(buf)<4+size:break
  if buf[1]==0 and buf[5]&128:marks.append((sec*1000000+us,int.from_bytes(buf[8:12],'big')))
  buf=buf[4+size:]
print('tcp_rc',p.wait(),'seq_errors',errors,'markers',len(marks))
if len(marks)>1:
 dt=[((b[1]-a[1])%2**32,b[0]-a[0]) for a,b in zip(marks,marks[1:])]
 print('ticks',collections.Counter(x for x,y in dt).most_common(6))
 print('first_last',marks[0][1],marks[-1][1],'max_gap_us',max(y for x,y in dt))
PY
probe=$!
python3 -u - >"$d/egress.log" 2>&1 <<'PY' &
import subprocess,struct,collections,signal,os
p=subprocess.Popen(['tcpdump','-B','4096','-n','-i','eth0','-s','0','-w','-','tcp src port 8554 and dst host 192.168.96.122'],stdout=subprocess.PIPE)
print('tcpdump_pid',p.pid)
signal.signal(signal.SIGTERM,lambda *_:p.send_signal(signal.SIGINT))
s=p.stdout
assert len(s.read(24))==24
buf=b''
seq=None
marks=[]
errors=0
while True:
 h=s.read(16)
 if len(h)!=16:break
 sec,us,n,_=struct.unpack('<IIII',h)
 ip=s.read(n)[14:]
 tcp=ip[(ip[0]&15)*4:]
 data=tcp[(tcp[12]>>4)*4:]
 if not data:continue
 q=int.from_bytes(tcp[4:8],'big')
 if errors<0:continue
 if seq!=None and q!=seq:
  if q>seq:
   errors=-1
   continue
  errors+=1
  if q+len(data)<=seq:continue
  data=data[seq-q:]
  q=seq
 if len(buf)>131072:
  errors=-2
  continue
 seq=(q+len(data))%2**32
 buf+=data
 while len(buf)>=4:
  if buf[0]!=36:
   if b'\r\n\r\n' not in buf:break
   head,rest=buf.split(b'\r\n\r\n',1)
   size=next((int(x.split(b':')[1]) for x in head.lower().splitlines() if x.startswith(b'content-length:')),0)
   if len(rest)<size:break
   buf=rest[size:]
   continue
  size=int.from_bytes(buf[2:4],'big')
  if len(buf)<4+size:break
  if buf[1]==0 and buf[5]&128:marks.append((sec*1000000+us,int.from_bytes(buf[8:12],'big')))
  buf=buf[4+size:]
print('tcp_rc',p.wait(),'seq_errors',errors,'markers',len(marks))
if len(marks)>1:
 dt=[((b[1]-a[1])%2**32,b[0]-a[0]) for a,b in zip(marks,marks[1:])]
 print('ticks',collections.Counter(x for x,y in dt).most_common(6))
 print('first_last',marks[0][1],marks[-1][1],'max_gap_us',max(y for x,y in dt))
PY
egress=$!; sleep 1; echo probe=$probe egress=$egress; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win291- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win291.log --rtsp-tcp --rtsp-frame-buffer-size=1000000 rtsp://192.168.130.229:8554/hdmi
& 'D:/Wireshark/tshark.exe' -i 7 -f 'host 192.168.130.229 and tcp port 8554' -d tcp.port==8554,rtsp -a duration:44 -Y 'rtp.marker==1' -T fields -e frame.time_relative -e rtp.timestamp -e rtp.marker
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?; if [ "$(ps -p "$probe" -o ppid=|xargs)" = "$$" ] && [ "$(ps -p "$probe" -o comm=)" = python3 ]; then kill -TERM "$probe"; fi; wait "$probe"; cat "$d/probe.log"; if [ "$(ps -p "$egress" -o ppid=|xargs)" = "$$" ] && [ "$(ps -p "$egress" -o comm=)" = python3 ]; then kill -TERM "$egress"; fi; wait "$egress"; cat "$d/egress.log"
```

2026-12-21，9b12e52e，105.88 秒，mpv 1948493/1948504，CLI 4020939，VLC 33280。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=6354 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/17.2/23500/0/13 → 31/17.0/23500/0/13 → 49/17.1/23416/0/13 → 89/17.1/23676/0/13，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 720p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 500/0/0/0 → 1098/0/0/0 → 2022/37/0/0。MediaMTX PID 4020911，发布及 TCP 读取单轨 H264，DRM 帧 3177，软件帧 0，最终队列峰值 13，丢弃 0，服务退出 0，8554 已释放。caller_stop，采集设备释放。探针 4020926/4020928，tcpdump 4020932/4020933，内核抓取丢弃均 0。发布 TCP 无缺口，3177 标记 157995680 至 167523680，3176 步均 3000，最大间隔 86.793 ms。出口扣除 1 次 TCP 重叠，159768680 至 167523680 应有 2586 标记，实得 2502，缺 84，最大间隔 566.542 ms。grep -Ei "discard|slow" "$d/server.log" 显示 MediaMTX 读取会话 342513e2 在 13:56:19–22、38–41 连续 reader is too slow，discarding 分别为 121/65/401/293/183/282/71/233，不能等同视频帧数。Windows 仅覆盖前段 159768680 至 163080680，1104 个标记，1 次步长 6000。VLC D3D11VA，50 条画面迟到，PCR too late 后二次缓冲，未通过。

### 292　记录 HDMI RTSP H.264 720p30 CBR 接收采样后慢读丢弃

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log"; (while kill -0 "$srv" 2>/dev/null; do date +%T.%3N; ss -tin '( sport = :8554 )' |grep -A1 '192.168.96.122:'; sleep 0.5; done) >"$d/ss.log" & watcher=$!; echo watcher=$watcher; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win292- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win292.log --rtsp-tcp --rtsp-frame-buffer-size=1000000 rtsp://192.168.130.229:8554/hdmi
& 'D:/Wireshark/tshark.exe' -i 7 -f 'host 192.168.130.229 and tcp port 8554' -a duration:68 -q -z 'io,stat,5,tcp.analysis.zero_window,tcp.analysis.window_full,tcp.analysis.retransmission,tcp.analysis.lost_segment'
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?; wait "$watcher"; grep -i 'discard' "$d/server.log" |tail -5
grep 'discard' "$d/server.log"|head -8; awk '/^[0-9][0-9]:/{t=$1} /192.168.96.122:/{n++; if($3+0>max){max=$3;tm=t;getline;line=$0}} END{print n,max,tm,line}' "$d/ss.log"; grep 'rwnd_limited' "$d/ss.log"|tail -1
```

2026-12-21，9b12e52e，99.62 秒，mpv 1971939/1971943，CLI 4031568，VLC 29084。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=5978 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/17.0/23504/0/13 → 29/16.3/23504/0/13 → 43/16.4/23504/0/15 → 60/16.3/23504/0/15，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 720p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 406/4/0/0 → 945/4/0/0 → 1347/4/0/0。MediaMTX PID 4031549，发布及 TCP 读取单轨 H264，DRM 帧 2989，软件帧 0，最终队列峰值 15，丢弃 0，服务退出 0，8554 已释放。caller_stop，采集设备释放。watcher 4031566 仅记录 159 个时间点，地址筛选未命中。Windows 62.407 秒 66944 包，重传标记 4，零窗口/窗口满/lost_segment 均 0，未覆盖 13:59:35–38 的 MediaMTX 慢读丢弃 182/305/209/288。VLC D3D11VA，4 条迟到、buffer deadlock prevented、PCR too late 和 no reference clock，未通过。

### 293　记录 HDMI RTSP H.264 720p30 CBR 8Mbps TCP 发送队列积压后慢读丢弃

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log"; (while kill -0 "$srv" 2>/dev/null; do date +%T.%3N; ss -tin '( sport = :8554 )'; sleep 0.5; done) >"$d/ss.log" & watcher=$!; echo watcher=$watcher; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win293- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win293.log --rtsp-tcp --rtsp-frame-buffer-size=1000000 rtsp://192.168.130.229:8554/hdmi
& 'D:/Wireshark/tshark.exe' -i 7 -f 'host 192.168.130.229 and tcp port 8554' -a duration:84 -q -z 'io,stat,5,tcp.analysis.zero_window,tcp.analysis.window_full,tcp.analysis.retransmission,tcp.analysis.lost_segment'
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?; wait "$watcher"; grep -i 'discard' "$d/server.log" |tail -5
grep 'discard' "$d/server.log"|head -8; grep 'ESTAB' "$d/ss.log"|head -3; awk '/^[0-9][0-9]:/{t=$1} /ESTAB/&&!/::1\]|127.0.0.1/{n++; if($3+0>max){max=$3;tm=t;getline;line=$0}} END{print n,max,tm,line}' "$d/ss.log"; grep 'rwnd_limited' "$d/ss.log"|tail -1; awk '/^[0-9][0-9]:/{t=$1} /192.168.96.122/&&t>="14:01:47"&&t<="14:01:54"{print t,$3,substr($0,72)}' "$d/ss.log"; grep reading "$d/server.log"
```

2026-12-21，9b12e52e，81.60 秒，mpv 1994596/1994600，CLI 4042757，VLC 20948。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4897 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/16.8/23296/0/13 → 34/16.2/23460/0/13 → 49/16.6/23460/0/13 → 67/16.4/23460/0/13，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 720p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 430/19/0/0 → 856/39/0/0 → 1372/39/0/0。MediaMTX PID 4042665，发布及 TCP 读取单轨 H264，DRM 帧 2449，软件帧 0，最终队列峰值 13，丢弃 0，服务退出 0，8554 已释放。caller_stop，采集设备释放。watcher 4042756，.122:50924 在 14:01:31 开始读取，95 次 ss 采样，14:01:47.967–49.865 Send-Q 22069→208351→512737→724160 B，cwnd 22→16→14→20。14:01:50–52 MediaMTX 报慢读丢弃 47/112/225，52.466 队列降至 14274 B。Windows 双向统计 60.489 秒 60534 包，零窗口、窗口满和 lost_segment 标记均 0，重传标记 2。VLC D3D11VA，39 条迟到、buffer deadlock prevented。确认转发端积压，未证明瓶颈位置。未通过。

### 294　记录 HDMI RTSP H.264 720p30 CBR 采样后服务丢弃及 TCP_INFO 不可用

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log";
python3 -u - "$srv" >"$d/ss.log" 2>&1 <<'PY' &
import socket,struct,time,os,sys
s=socket.socket(socket.AF_NETLINK,socket.SOCK_RAW,4)
s.settimeout(1)
req=struct.pack('=IHHIIBBBBI',72,20,769,1,0,10,6,2,0,2)+struct.pack('!H',8554)+bytes(46)
def sample():
 s.sendto(req,(0,0))
 while True:
  b=s.recv(65536)
  while b:
   n,k=struct.unpack_from('=IH',b)
   if k==3:return
   assert k==20 and n>=88
   m,b=b[16:n],b[(n+3)&~3:]
   if m[4:6]!=req[24:26] or m[36:40]!=socket.inet_aton('192.168.96.122'):continue
   a=m[72:]
   while a:
    l,t=struct.unpack_from('=HH',a)
    assert l>=4
    v,a=a[4:l],a[(l+3)&~3:]
    if t==2:
     print(time.strftime('%T')+'.%03d'%(time.time()*1000%1000),len(v),struct.unpack_from('I',m,60)[0],*[struct.unpack_from(fmt,v,i)[0] if len(v)>=i+struct.calcsize(fmt) else -1 for fmt,i in [('I',68),('I',80),('I',100),('Q',120),('I',144),('Q',176),('Q',184),('I',228)]])
for _ in range(900):
 if not os.path.exists('/proc/'+sys.argv[1]):break
 sample()
 time.sleep(.2)
PY
watcher=$!; echo watcher=$watcher; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win294- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win294.log --rtsp-tcp --rtsp-frame-buffer-size=1000000 rtsp://192.168.130.229:8554/hdmi
& 'D:/Wireshark/tshark.exe' -i 7 -f 'host 192.168.130.229 and tcp port 8554' -a duration:84 -q -z 'io,stat,5,tcp.analysis.zero_window,tcp.analysis.window_full,tcp.analysis.retransmission,tcp.analysis.lost_segment'
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?; wait "$watcher"; grep -i 'discard' "$d/server.log" |tail -5
grep -Ei 'discard|reading' "$d/server.log" |head -10; head -2 "$d/ss.log"; tail -2 "$d/ss.log"; awk '$3>max{max=$3;idx=NR} END{print NR,max,idx}' "$d/ss.log"; sort -nrk3 "$d/ss.log"|head -3
```

2026-12-21，9b12e52e，80.08 秒，mpv 2020994/2020998，CLI 4056063，VLC 37668。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4806 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/17.2/23536/0/13 → 30/16.9/23536/0/13 → 46/17.0/23536/0/13 → 63/17.0/23536/0/13，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 720p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 470/0/0/0 → 909/0/0/0 → 1436/0/0/0。MediaMTX PID 4055982，发布及 TCP 读取单轨 H264，DRM 帧 2403，软件帧 0，最终队列峰值 13，丢弃 0，服务退出 0，8554 已释放。caller_stop，采集设备释放。探针 4056062 的 SOCK_DIAG_BY_FAMILY 返回 NLMSG_ERROR -2，未取得 TCP_INFO。VLC D3D11VA 日志 buffer deadlock prevented，三次采样无丢失，但 MediaMTX 14:06:04–08 慢读丢弃 44/328/249/122。Windows 重传标记 3，未见零窗口或窗口满标记。未通过。

### 295　记录 HDMI RTSP H.264 720p30 CBR 8Mbps 无慢读时 HDMI 时序查询失败

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log";
(while kill -0 "$srv" 2>/dev/null; do date +%T.%3N; ss -tin '( sport = :8554 )'; sleep 0.5; done) >"$d/ss.log" & watcher=$!; echo watcher=$watcher; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win295- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win295.log --rtsp-tcp --rtsp-frame-buffer-size=1000000 rtsp://192.168.130.229:8554/hdmi
& 'D:/Wireshark/tshark.exe' -i 7 -f 'host 192.168.130.229 and tcp port 8554' -a duration:84 -q -z 'io,stat,1,MIN(tcp.window_size)tcp.srcport==8554 and tcp.window_size,MIN(tcp.window_size)tcp.dstport==8554 and tcp.window_size,SUM(tcp.len)tcp.srcport==8554 and tcp.len,tcp.analysis.zero_window,tcp.analysis.window_full,tcp.analysis.retransmission,tcp.analysis.lost_segment'
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?; wait "$watcher"; grep -i 'discard' "$d/server.log" |tail -5
grep -Ei 'discard|reading' "$d/server.log" |head -10; awk '/^[0-9][0-9]:/{t=$1} /192.168.96.122/{n++;if($3>max){max=$3;tm=t;line=$0}}END{print n,max,tm,line}' "$d/ss.log"
```

2026-12-21，9b12e52e，65.18 秒，mpv 2040265/2040273，CLI 4065629，VLC 11660。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=3912 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/16.4/23196/0/13 → 34/16.3/23452/0/13 → 51/16.4/23452/0/13，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 720p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 450/0/0/0 → 950/0/0/0 → 1347/0/0/0。MediaMTX 4065610、watcher 4065628，74 次 ss 采样 Send-Q 最大 96638 B，未见慢读告警，Windows 46.838 秒，12–13 秒载荷 757799 字节，最小通告窗口 64000 B。VLC 日志 5 次迟到、buffer deadlock prevented、SetThumbNailClip failed。CLI 自行退出 IoFailure: HDMI VIDIOC_QUERY_DV_TIMINGS (native=22)，设备和 8554 释放，未通过。

### 296　诊断 HDMI RTSP H.264 720p30 CBR 8Mbps 137秒未触发时序异常

```sh
d=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$d"
cat > "$d/m.cpp" <<'EOF'
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <poll.h>
#include <cstdio>
#include <cerrno>
#include <chrono>
extern "C" int __real_ioctl(int,unsigned long,void*);
extern "C" int __wrap_ioctl(int fd,unsigned long req,void* arg){
 if(req!=VIDIOC_QUERY_DV_TIMINGS)return __real_ioctl(fd,req,arg);
 using namespace std::chrono;
 pollfd pre{fd,POLLIN|POLLPRI,0}; poll(&pre,1,0);
 auto start=steady_clock::now();
 int r=__real_ioctl(fd,req,arg), e=errno;
 static unsigned count;
 if(++count)fprintf(stderr,"PROBES %u pre=%d us=%ld\n",count,pre.revents,long(duration_cast<microseconds>(steady_clock::now()-start).count()));
 if(r<0&&e==EINVAL){
  auto mid=steady_clock::now();
  pollfd p{fd,POLLIN|POLLPRI,0};
  poll(&p,1,0);
  v4l2_dv_timings t{};
  int rr=__real_ioctl(fd,req,&t),ee=errno;
  auto end=steady_clock::now();
  fprintf(stderr,"INVALID %u us=%ld poll=%d check=%d errno=%d\n",count,long(duration_cast<microseconds>(mid-start).count()),p.revents,rr,rr?ee:0);
  fprintf(stderr,"TIMING %ux%u %llu us=%ld\n",t.bt.width,t.bt.height,t.bt.pixelclock,long(duration_cast<microseconds>(end-mid).count()));
 }
 errno=e;return r;
}
EOF
(cd out/build/rk-release && g++ -std=gnu++20 -O3 -DNDEBUG -I../../../src -I../../../include -I../../../3rds/include -I/home/tang/ffmpeg-rkmpp-bfe755c0/include "$d/m.cpp" CMakeFiles/media_transcode_realtime_video_cli.dir/tools/realtime_video_cli/*.o -Wl,--wrap=ioctl libmedia_transcode_realtime_application.a libmedia_transcode_core.a /usr/lib/aarch64-linux-gnu/libasound.so.2 /usr/local/lib/aarch64-linux-gnu/librga.so /home/tang/ffmpeg-rkmpp-bfe755c0/lib/lib{avfilter,avcodec,avformat,avutil,swscale,swresample}.so -lpthread -ldl -o "$d/observe"); echo build=$?; ls -l "$d"
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log";
(while kill -0 "$srv" 2>/dev/null; do date +%T.%3N; ss -tin '( sport = :8554 )'; sleep 0.5; done) >"$d/ss.log" & watcher=$!; echo watcher=$watcher; echo "board=$d"; "$d/observe" --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win296- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win296.log --rtsp-tcp --rtsp-frame-buffer-size=1000000 rtsp://192.168.130.229:8554/hdmi
& 'D:/Wireshark/tshark.exe' -i 7 -f 'host 192.168.130.229 and tcp port 8554' -a duration:84 -q -z 'io,stat,1,MIN(tcp.window_size)tcp.srcport==8554 and tcp.window_size,MIN(tcp.window_size)tcp.dstport==8554 and tcp.window_size,SUM(tcp.len)tcp.srcport==8554 and tcp.len,tcp.analysis.zero_window,tcp.analysis.window_full,tcp.analysis.retransmission,tcp.analysis.lost_segment'
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$d/observe" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?; wait "$watcher"; grep -i 'discard' "$d/server.log" |tail -5
grep -Ei 'discard|reading' "$d/server.log" |head -10; awk '/^[0-9][0-9]:/{t=$1} /192.168.96.122/{n++;if($3>max){max=$3;tm=t;line=$0}}END{print n,max,tm,line}' "$d/ss.log"; grep -E '^PROBES|^TIMING|^INVALID|failed:' "$d/cli.log"|tail -14
```

2026-12-21，9b12e52e，137.87 秒，mpv 2060692/2060696，CLI 4076947，VLC 23236。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=8273 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/17.4/23668/0/13 → 30/15.5/23584/0/13 → 49/15.3/23584/0/15 → 120/15.6/23584/0/15，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 720p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 514/0/0/0 → 964/1/0/0 → 3221/1/0/0。MediaMTX PID 4076904，发布及 TCP 读取单轨 H264，DRM 帧 4137，软件帧 0，最终队列峰值 15，丢弃 0，服务退出 0，8554 已释放。caller_stop，采集设备释放。使用 /home/tang/MediaTranscode/out/build/rk-release 现有 9b12e52e 对象与 /home/tang/ffmpeg-rkmpp-bfe755c0 临时链接 /dev/shm/hdmi.TPOzGJ/observe 观察 ioctl，watcher 4076946。仅四次 QUERY，pre 8/0/0/0，耗时 7787/7842/7785/8023 μs，无 EINVAL。191 次 ss 采样峰值 156003 B，无服务丢弃。VLC D3D11VA 一次迟到。诊断不计验收。

### 297　定位 HDMI RTSP H.264 720p30 CBR 8Mbps TCP 吞吐下降时接收窗口仍充足

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log";
(while kill -0 "$srv" 2>/dev/null; do date +%T.%3N; ss -tin '( sport = :8554 )'; sleep 0.5; done) >"$d/ss.log" & watcher=$!; echo watcher=$watcher; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win297- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win297.log --rtsp-tcp --rtsp-frame-buffer-size=1000000 rtsp://192.168.130.229:8554/hdmi
& 'D:/Wireshark/tshark.exe' -i 7 -f 'host 192.168.130.229 and tcp port 8554' -a duration:84 -q -z 'io,stat,1,MIN(tcp.window_size)tcp.srcport==8554 and tcp.window_size,MIN(tcp.window_size)tcp.dstport==8554 and tcp.window_size,SUM(tcp.len)tcp.srcport==8554 and tcp.len,tcp.analysis.zero_window,tcp.analysis.window_full,tcp.analysis.retransmission,tcp.analysis.lost_segment'
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?; wait "$watcher"; grep -i 'discard' "$d/server.log" |tail -5
grep -Ei 'discard|reading' "$d/server.log" |head -10; awk '/^[0-9][0-9]:/{t=$1} /192.168.96.122/{n++;if($3>max){max=$3;tm=t;line=$0}}END{print n,max,tm,line}' "$d/ss.log"; awk '/^[0-9][0-9]:/{t=$1} /192.168.96.122/&&t>="14:15:01"&&t<="14:15:08"{print t,$3,$8}' "$d/ss.log"
```

2026-12-21，9b12e52e，77.10 秒，mpv 2084084/2084098，CLI 4096551，VLC 10708。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4627 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/17.2/23492/0/13 → 27/17.2/23632/0/13 → 44/17.0/23632/0/13 → 62/16.9/23632/0/13，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 720p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 429/0/0/0 → 884/0/0/0 → 1316/21/0/0。MediaMTX PID 4096531，发布及 TCP 读取单轨 H264，DRM 帧 2314，软件帧 0，最终队列峰值 13，丢弃 0，服务退出 0，8554 已释放。caller_stop，采集设备释放。watcher 4096550，14:14:31 开读，96 次 ss 采样。14:15:01.577–05.929 cwnd 12–14 段，Send-Q 峰值 481800 B。14:15:04–07 MediaMTX 慢读丢弃 229/346/315/173。Windows 相对 30–35 秒各秒最小通告窗口均 524032 B，载荷 621960/551880/563560/651160/575240 B，重传标记均 0。35–37 秒回升 1185520/1580680 B。该时段吞吐不足，未见接收窗口耗尽，不能仅凭此确定具体网络节点。VLC D3D11VA 21 次迟到、PCR too late、no reference clock、二次缓冲。未通过。

### 298　记录 HDMI RTSP 720p30 H.264 VBR 播放异常

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log";
(while kill -0 "$srv" 2>/dev/null; do date +%T.%3N; ss -tin '( sport = :8554 )'; sleep 0.5; done) >"$d/ss.log" & watcher=$!; echo watcher=$watcher; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win298- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win298.log --rtsp-tcp --rtsp-frame-buffer-size=1000000 rtsp://192.168.130.229:8554/hdmi
& 'D:/Wireshark/tshark.exe' -i 7 -f 'host 192.168.130.229 and tcp port 8554' -a duration:84 -q -z 'io,stat,1,MIN(tcp.window_size)tcp.srcport==8554 and tcp.window_size,MIN(tcp.window_size)tcp.dstport==8554 and tcp.window_size,SUM(tcp.len)tcp.srcport==8554 and tcp.len,tcp.analysis.zero_window,tcp.analysis.window_full,tcp.analysis.retransmission,tcp.analysis.lost_segment'
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?; wait "$watcher"; grep -i 'discard' "$d/server.log" |tail -5
grep -Ei 'discard|reading' "$d/server.log" |head -10; awk '/^[0-9][0-9]:/{t=$1} /192.168.96.122/{n++;if($3>max){max=$3;tm=t;line=$0}}END{print n,max,tm,line}' "$d/ss.log"
```

2026-12-21，9b12e52e，105.85 秒，mpv 2105762/2105766，CLI 4108135，VLC 37204。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=6352 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/17.0/23316/0/13 → 31/16.4/23484/0/13 → 75/16.5/23484/0/14 → 93/16.5/23484/0/14，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 720p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 1266/0/0/0 → 1742/0/0/0 → 1944/4/0/0。MediaMTX PID 4107949，发布及 TCP 读取单轨 H264，DRM 帧 3176，软件帧 0，最终队列峰值 14，丢弃 0，服务退出 0，8554 已释放。caller_stop，采集设备释放。watcher=4108133，ss 138 次，Send-Q 峰值 890600 B（14:18:52.609）。TShark 70 <> 71 秒载荷 440920 B，最小接收窗口 524032 B。MediaMTX 慢读丢弃记录 297/362/335/637/315/544/428/339。VLC 日志中 picture is too late 4 条，D3D11VA，PCR too late、二次缓冲和 buffer deadlock prevented，未通过。

### 299　HDMI 1080p60 无音频 → RTSP H.265 720p30 CBR 8Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log";
(while kill -0 "$srv" 2>/dev/null; do date +%T.%3N; ss -tin '( sport = :8554 )'; sleep 0.5; done) >"$d/ss.log" & watcher=$!; echo watcher=$watcher; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win299- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win299.log --rtsp-tcp --rtsp-frame-buffer-size=1000000 rtsp://192.168.130.229:8554/hdmi
& 'D:/Wireshark/tshark.exe' -i 7 -f 'host 192.168.130.229 and tcp port 8554' -a duration:84 -q -z 'io,stat,1,MIN(tcp.window_size)tcp.srcport==8554 and tcp.window_size,MIN(tcp.window_size)tcp.dstport==8554 and tcp.window_size,SUM(tcp.len)tcp.srcport==8554 and tcp.len,tcp.analysis.zero_window,tcp.analysis.window_full,tcp.analysis.retransmission,tcp.analysis.lost_segment'
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?; wait "$watcher"; grep -i 'discard' "$d/server.log" |tail -5
grep -Ei 'discard|reading' "$d/server.log" |head -10; awk '/^[0-9][0-9]:/{t=$1} /192.168.96.122/{n++;if($3>max){max=$3;tm=t;line=$0}}END{print n,max,tm,line}' "$d/ss.log"
```

2026-12-21，9b12e52e，75.58 秒，mpv 2123700/2123704，CLI 4118297，VLC 35340。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4536 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/18.2/23216/0/14 → 28/16.9/23388/0/14 → 42/16.5/23388/0/14 → 61/16.5/23388/0/14，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 720p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 379/0/0/0 → 844/0/0/0 → 1367/0/0/0。watcher=4118296，ss 94 次，Send-Q 峰值 99278 B（14:20:44.721）。TShark 56 <> 57 秒载荷 46660 B，最小接收窗口 64000 B。MediaMTX 未见慢读丢弃。VLC 日志中 picture is too late 0 条，D3D11VA，初始缓冲后有 buffer deadlock prevented，显示计数持续增长，未见时钟重置。MediaMTX PID 4118236，发布及 TCP 读取单轨 H265，DRM 帧 2269，软件帧 0，最终队列峰值 14，丢弃 0，服务退出 0，8554 已释放。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 300　HDMI 1080p60 无音频 → RTSP H.265 720p30 VBR 4/8/12Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log";
(while kill -0 "$srv" 2>/dev/null; do date +%T.%3N; ss -tin '( sport = :8554 )'; sleep 0.5; done) >"$d/ss.log" & watcher=$!; echo watcher=$watcher; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win300- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win300.log --rtsp-tcp --rtsp-frame-buffer-size=1000000 rtsp://192.168.130.229:8554/hdmi
& 'D:/Wireshark/tshark.exe' -i 7 -f 'host 192.168.130.229 and tcp port 8554' -a duration:84 -q -z 'io,stat,1,MIN(tcp.window_size)tcp.srcport==8554 and tcp.window_size,MIN(tcp.window_size)tcp.dstport==8554 and tcp.window_size,SUM(tcp.len)tcp.srcport==8554 and tcp.len,tcp.analysis.zero_window,tcp.analysis.window_full,tcp.analysis.retransmission,tcp.analysis.lost_segment'
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?; wait "$watcher"; grep -i 'discard' "$d/server.log" |tail -5
grep -Ei 'discard|reading' "$d/server.log" |head -10; awk '/^[0-9][0-9]:/{t=$1} /192.168.96.122/{n++;if($3>max){max=$3;tm=t;line=$0}}END{print n,max,tm,line}' "$d/ss.log"
```

2026-12-21，9b12e52e，79.82 秒，mpv 2140341/2140353，CLI 4126737，VLC 8556。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=4790 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/17.0/23236/0/13 → 31/16.4/23704/1/13 → 46/16.5/23704/0/14 → 63/16.5/23704/0/14，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 720p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 425/7/0/0 → 859/7/0/0 → 1399/7/0/0。watcher=4126736，ss 96 次，Send-Q 峰值 241341 B（14:22:55.430）。TShark 57 <> 58 秒载荷 3460 B，最小接收窗口 260608 B。MediaMTX 未见慢读丢弃。VLC 日志中 picture is too late 8 条，D3D11VA，buffer deadlock prevented，三次采样丢帧均为 7，日志共 8 条迟到，未见时钟重置。MediaMTX PID 4126562，发布及 TCP 读取单轨 H265，DRM 帧 2395，软件帧 0，最终队列峰值 14，丢弃 0，服务退出 0，8554 已释放。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 301　HDMI 1080p60 无音频 → RTSP H.264 1080p60 CBR 8Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log";
(while kill -0 "$srv" 2>/dev/null; do date +%T.%3N; ss -tin '( sport = :8554 )'; sleep 0.5; done) >"$d/ss.log" & watcher=$!; echo watcher=$watcher; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win301- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win301.log --rtsp-tcp --rtsp-frame-buffer-size=1000000 rtsp://192.168.130.229:8554/hdmi
& 'D:/Wireshark/tshark.exe' -i 7 -f 'host 192.168.130.229 and tcp port 8554' -a duration:84 -q -z 'io,stat,1,MIN(tcp.window_size)tcp.srcport==8554 and tcp.window_size,MIN(tcp.window_size)tcp.dstport==8554 and tcp.window_size,SUM(tcp.len)tcp.srcport==8554 and tcp.len,tcp.analysis.zero_window,tcp.analysis.window_full,tcp.analysis.retransmission,tcp.analysis.lost_segment'
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?; wait "$watcher"; grep -i 'discard' "$d/server.log" |tail -5
grep -Ei 'discard|reading' "$d/server.log" |head -10; awk '/^[0-9][0-9]:/{t=$1} /192.168.96.122/{n++;if($3>max){max=$3;tm=t;line=$0}}END{print n,max,tm,line}' "$d/ss.log"
```

2026-12-21，9b12e52e，73.10 秒，mpv 2156869/2156873，CLI 4135814，VLC 28976。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4387 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/17.8/23148/0/11 → 29/18.3/23288/0/11 → 45/18.0/23288/0/12 → 61/17.7/23288/0/12，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 1080p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 773/3/0/0 → 1671/3/0/0 → 2632/3/0/0。watcher=4135812，ss 88 次，Send-Q 峰值 49409 B（14:25:40.435）。TShark 19 <> 20 秒载荷 906869 B，最小接收窗口 64000 B。MediaMTX 未见慢读丢弃。VLC 日志中 picture is too late 3 条，D3D11VA，三次 Failed to create video converter，日志另见 d3d11_filters 和 swscale，三张快照已核验，丢帧计数稳定。MediaMTX PID 4135797，发布及 TCP 读取单轨 H264，DRM 帧 4387，软件帧 0，最终队列峰值 12，丢弃 0，服务退出 0，8554 已释放。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 302　HDMI 1080p60 无音频 → RTSP H.264 1080p60 VBR 4/8/12Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log";
(while kill -0 "$srv" 2>/dev/null; do date +%T.%3N; ss -tin '( sport = :8554 )'; sleep 0.5; done) >"$d/ss.log" & watcher=$!; echo watcher=$watcher; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 60 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win302- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win302.log --rtsp-tcp --rtsp-frame-buffer-size=1000000 rtsp://192.168.130.229:8554/hdmi
& 'D:/Wireshark/tshark.exe' -i 7 -f 'host 192.168.130.229 and tcp port 8554' -a duration:84 -q -z 'io,stat,1,MIN(tcp.window_size)tcp.srcport==8554 and tcp.window_size,MIN(tcp.window_size)tcp.dstport==8554 and tcp.window_size,SUM(tcp.len)tcp.srcport==8554 and tcp.len,tcp.analysis.zero_window,tcp.analysis.window_full,tcp.analysis.retransmission,tcp.analysis.lost_segment'
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?; wait "$watcher"; grep -i 'discard' "$d/server.log" |tail -5
grep -Ei 'discard|reading' "$d/server.log" |head -10; awk '/^[0-9][0-9]:/{t=$1} /192.168.96.122/{n++;if($3>max){max=$3;tm=t;line=$0}}END{print n,max,tm,line}' "$d/ss.log"
```

2026-12-21，9b12e52e，76.35 秒，mpv 2173893/2173897，CLI 4145015，VLC 35700。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=4582 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/18.4/23248/0/11 → 28/17.8/23424/0/11 → 43/17.6/23424/0/11 → 60/17.4/23424/0/11，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 1080p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 821/11/0/0 → 1723/11/0/0 → 2725/11/0/0。watcher=4145014，ss 93 次，Send-Q 峰值 40601 B（14:28:04.440）。TShark 52 <> 53 秒载荷 965966 B，最小接收窗口 64000 B。MediaMTX 未见慢读丢弃。VLC 日志中 picture is too late 11 条，D3D11VA，两次 Failed to create video converter，三张快照成功，丢帧计数保持 11。MediaMTX PID 4144987，发布及 TCP 读取单轨 H264，DRM 帧 4581，软件帧 0，最终队列峰值 11，丢弃 0，服务退出 0，8554 已释放。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 303　HDMI 1080p60 无音频 → RTSP H.265 1080p60 CBR 8Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log";
(while kill -0 "$srv" 2>/dev/null; do date +%T.%3N; ss -tin '( sport = :8554 )'; sleep 0.5; done) >"$d/ss.log" & watcher=$!; echo watcher=$watcher; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win303- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win303.log --rtsp-tcp --rtsp-frame-buffer-size=1000000 rtsp://192.168.130.229:8554/hdmi
& 'D:/Wireshark/tshark.exe' -i 7 -f 'host 192.168.130.229 and tcp port 8554' -a duration:84 -q -z 'io,stat,1,MIN(tcp.window_size)tcp.srcport==8554 and tcp.window_size,MIN(tcp.window_size)tcp.dstport==8554 and tcp.window_size,SUM(tcp.len)tcp.srcport==8554 and tcp.len,tcp.analysis.zero_window,tcp.analysis.window_full,tcp.analysis.retransmission,tcp.analysis.lost_segment'
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?; wait "$watcher"; grep -i 'discard' "$d/server.log" |tail -5
grep -Ei 'discard|reading' "$d/server.log" |head -10; awk '/^[0-9][0-9]:/{t=$1} /192.168.96.122/{n++;if($3>max){max=$3;tm=t;line=$0}}END{print n,max,tm,line}' "$d/ss.log"
```

2026-12-21，9b12e52e，73.60 秒，mpv 2188946/2188950，CLI 4153224，VLC 2376。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4417 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/18.8/23328/0/11 → 32/17.7/23500/0/11 → 46/17.7/23500/0/11 → 59/17.8/23500/0/11，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 1080p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 759/7/0/0 → 1734/7/0/0 → 2665/7/0/0。watcher=4153223，ss 91 次，Send-Q 峰值 248200 B（14:30:49.275）。TShark 4 <> 5 秒载荷 864166 B，最小接收窗口 64000 B。MediaMTX 未见慢读丢弃。VLC 日志中 picture is too late 7 条，D3D11VA，buffer deadlock prevented，三次丢帧计数保持 7。MediaMTX PID 4153204，发布及 TCP 读取单轨 H265，DRM 帧 4416，软件帧 0，最终队列峰值 11，丢弃 0，服务退出 0，8554 已释放。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 304　HDMI 1080p60 无音频 → RTSP H.265 1080p60 VBR 4/8/12Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log";
(while kill -0 "$srv" 2>/dev/null; do date +%T.%3N; ss -tin '( sport = :8554 )'; sleep 0.5; done) >"$d/ss.log" & watcher=$!; echo watcher=$watcher; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 60 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win304- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win304.log --rtsp-tcp --rtsp-frame-buffer-size=1000000 rtsp://192.168.130.229:8554/hdmi
& 'D:/Wireshark/tshark.exe' -i 7 -f 'host 192.168.130.229 and tcp port 8554' -a duration:84 -q -z 'io,stat,1,MIN(tcp.window_size)tcp.srcport==8554 and tcp.window_size,MIN(tcp.window_size)tcp.dstport==8554 and tcp.window_size,SUM(tcp.len)tcp.srcport==8554 and tcp.len,tcp.analysis.zero_window,tcp.analysis.window_full,tcp.analysis.retransmission,tcp.analysis.lost_segment'
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?; wait "$watcher"; grep -i 'discard' "$d/server.log" |tail -5
grep -Ei 'discard|reading' "$d/server.log" |head -10; awk '/^[0-9][0-9]:/{t=$1} /192.168.96.122/{n++;if($3>max){max=$3;tm=t;line=$0}}END{print n,max,tm,line}' "$d/ss.log"
```

2026-12-21，9b12e52e，79.10 秒，mpv 2203887/2203891，CLI 4167430，VLC 13260。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=4747 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/17.4/23304/0/11 → 31/17.5/23532/1/12 → 44/17.4/23532/0/12 → 61/17.4/23532/0/14，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 1080p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 827/1/0/0 → 1639/3/0/0 → 2736/3/0/0。watcher=4167429，ss 95 次，Send-Q 峰值 190917 B（14:32:46.314）。TShark 54 <> 55 秒载荷 505495 B，最小接收窗口 64000 B。MediaMTX 未见慢读丢弃。VLC 日志中 picture is too late 4 条，D3D11VA，SetThumbNailClip failed，迟到 10/26/9/8 ms，采样新增丢帧 2 后稳定，动态画面正常，无 PCR 重置，非零丢帧。MediaMTX PID 4167036，发布及 TCP 读取单轨 H265，DRM 帧 4746，软件帧 0，最终队列峰值 14，丢弃 0，服务退出 0，8554 已释放。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 305　记录 HDMI RTSP 1080p30 H.264 CBR 播放异常

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log";
(while kill -0 "$srv" 2>/dev/null; do date +%T.%3N; ss -tin '( sport = :8554 )'; sleep 0.5; done) >"$d/ss.log" & watcher=$!; echo watcher=$watcher; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win305- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win305.log --rtsp-tcp --rtsp-frame-buffer-size=1000000 rtsp://192.168.130.229:8554/hdmi
& 'D:/Wireshark/tshark.exe' -i 7 -f 'host 192.168.130.229 and tcp port 8554' -a duration:84 -q -z 'io,stat,1,MIN(tcp.window_size)tcp.srcport==8554 and tcp.window_size,MIN(tcp.window_size)tcp.dstport==8554 and tcp.window_size,SUM(tcp.len)tcp.srcport==8554 and tcp.len,tcp.analysis.zero_window,tcp.analysis.window_full,tcp.analysis.retransmission,tcp.analysis.lost_segment'
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?; wait "$watcher"; grep -i 'discard' "$d/server.log" |tail -5
grep -Ei 'discard|reading' "$d/server.log" |head -10; awk '/^[0-9][0-9]:/{t=$1} /192.168.96.122/{n++;if($3>max){max=$3;tm=t;line=$0}}END{print n,max,tm,line}' "$d/ss.log"
```

2026-12-21，9b12e52e，76.85 秒，mpv 2220190/2220194，CLI 4177078，VLC 12452。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4612 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/16.4/23412/0/11 → 30/15.1/23412/0/11 → 45/15.2/23412/0/11 → 61/15.2/23412/0/11，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 1080p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 379/0/0/0 → 869/0/0/0 → 1342/0/0/0。MediaMTX PID 4177052，发布及 TCP 读取单轨 H264，DRM 帧 2306，软件帧 0，最终队列峰值 11，丢弃 0，服务退出 0，8554 已释放。caller_stop，采集设备释放。watcher=4177077，ss 93 次，Send-Q 峰值 41771 B（14:34:50.367）。TShark 56 <> 57 秒载荷 469606 B，最小接收窗口 64000 B。MediaMTX 未见慢读丢弃。VLC 日志中 picture is too late 0 条，D3D11VA，buffer deadlock prevented、视频转换器创建失败、SetThumbNailClip failed。尽管显示丢帧 0，live555 lost 94774 bytes 后 increasing buffer size to 2000000，未通过。

### 306　记录 HDMI RTSP 1080p30 H.264 CBR 播放异常

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log";
(while kill -0 "$srv" 2>/dev/null; do date +%T.%3N; ss -tin '( sport = :8554 )'; sleep 0.5; done) >"$d/ss.log" & watcher=$!; echo watcher=$watcher; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win306- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win306.log --rtsp-tcp --rtsp-frame-buffer-size=2000000 rtsp://192.168.130.229:8554/hdmi
& 'D:/Wireshark/tshark.exe' -i 7 -f 'host 192.168.130.229 and tcp port 8554' -a duration:84 -q -z 'io,stat,1,MIN(tcp.window_size)tcp.srcport==8554 and tcp.window_size,MIN(tcp.window_size)tcp.dstport==8554 and tcp.window_size,SUM(tcp.len)tcp.srcport==8554 and tcp.len,tcp.analysis.zero_window,tcp.analysis.window_full,tcp.analysis.retransmission,tcp.analysis.lost_segment'
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?; wait "$watcher"; grep -i 'discard' "$d/server.log" |tail -5
grep -Ei 'discard|reading' "$d/server.log" |head -10; awk '/^[0-9][0-9]:/{t=$1} /192.168.96.122/{n++;if($3>max){max=$3;tm=t;line=$0}}END{print n,max,tm,line}' "$d/ss.log"
```

2026-12-21，9b12e52e，73.37 秒，mpv 2236591/2236595，CLI 4185793，VLC 35800。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4403 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/16.4/23268/0/11 → 29/14.8/23480/0/11 → 44/14.7/23480/0/11 → 61/14.7/23480/0/11，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 1080p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 418/0/0/0 → 850/0/0/0 → 1342/0/0/0。MediaMTX PID 4185767，发布及 TCP 读取单轨 H264，DRM 帧 2202，软件帧 0，最终队列峰值 11，丢弃 0，服务退出 0，8554 已释放。caller_stop，采集设备释放。watcher=4185791，ss 89 次，Send-Q 峰值 81536 B（14:37:15.306）。TShark 54 <> 55 秒载荷 300288 B，最小接收窗口 64000 B。MediaMTX 慢读丢弃记录 8。VLC 日志中 picture is too late 0 条，D3D11VA，buffer deadlock prevented、转换器创建失败。VLC 2000000 字节未见截断，14:37:49 慢读丢弃发生在 14:37:50 发布结束前，未通过。

### 307　HDMI 1080p60 无音频 → RTSP H.264 1080p30 VBR 4/8/12Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log";
(while kill -0 "$srv" 2>/dev/null; do date +%T.%3N; ss -tin '( sport = :8554 )'; sleep 0.5; done) >"$d/ss.log" & watcher=$!; echo watcher=$watcher; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win307- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win307.log --rtsp-tcp --rtsp-frame-buffer-size=2000000 rtsp://192.168.130.229:8554/hdmi
& 'D:/Wireshark/tshark.exe' -i 7 -f 'host 192.168.130.229 and tcp port 8554' -a duration:84 -q -z 'io,stat,1,MIN(tcp.window_size)tcp.srcport==8554 and tcp.window_size,MIN(tcp.window_size)tcp.dstport==8554 and tcp.window_size,SUM(tcp.len)tcp.srcport==8554 and tcp.len,tcp.analysis.zero_window,tcp.analysis.window_full,tcp.analysis.retransmission,tcp.analysis.lost_segment'
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?; wait "$watcher"; grep -i 'discard' "$d/server.log" |tail -5
grep -Ei 'discard|reading' "$d/server.log" |head -10; awk '/^[0-9][0-9]:/{t=$1} /192.168.96.122/{n++;if($3>max){max=$3;tm=t;line=$0}}END{print n,max,tm,line}' "$d/ss.log"
```

2026-12-21，9b12e52e，72.60 秒，mpv 2252310/2252314，CLI 4194107，VLC 22356。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=4357 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/15.4/23088/0/11 → 28/14.7/23352/0/11 → 44/14.9/23352/0/13 → 60/15.0/23352/0/13，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 1080p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 450/0/0/0 → 865/0/0/0 → 1385/0/0/0。watcher=4194106，ss 90 次，Send-Q 峰值 192027 B（14:39:23.837）。TShark 52 <> 53 秒载荷 738704 B，最小接收窗口 64000 B。MediaMTX 未见慢读丢弃。VLC 日志中 picture is too late 0 条，D3D11VA，转换器创建失败及 SetThumbNailClip failed，三张快照有效，未见截断或显示丢帧。MediaMTX PID 4194020，发布及 TCP 读取单轨 H264，DRM 帧 2179，软件帧 0，最终队列峰值 13，丢弃 0，服务退出 0，8554 已释放。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 308　HDMI 1080p60 无音频 → RTSP H.265 1080p30 CBR 8Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log";
(while kill -0 "$srv" 2>/dev/null; do date +%T.%3N; ss -tin '( sport = :8554 )'; sleep 0.5; done) >"$d/ss.log" & watcher=$!; echo watcher=$watcher; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win308- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win308.log --rtsp-tcp --rtsp-frame-buffer-size=2000000 rtsp://192.168.130.229:8554/hdmi
& 'D:/Wireshark/tshark.exe' -i 7 -f 'host 192.168.130.229 and tcp port 8554' -a duration:84 -q -z 'io,stat,1,MIN(tcp.window_size)tcp.srcport==8554 and tcp.window_size,MIN(tcp.window_size)tcp.dstport==8554 and tcp.window_size,SUM(tcp.len)tcp.srcport==8554 and tcp.len,tcp.analysis.zero_window,tcp.analysis.window_full,tcp.analysis.retransmission,tcp.analysis.lost_segment'
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?; wait "$watcher"; grep -i 'discard' "$d/server.log" |tail -5
grep -Ei 'discard|reading' "$d/server.log" |head -10; awk '/^[0-9][0-9]:/{t=$1} /192.168.96.122/{n++;if($3>max){max=$3;tm=t;line=$0}}END{print n,max,tm,line}' "$d/ss.log"
```

2026-12-21，9b12e52e，79.58 秒，mpv 2267876/2267882，CLI 8991，VLC 608。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4776 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/16.0/23740/0/11 → 29/14.6/23924/1/12 → 45/14.8/23924/0/13 → 61/14.6/23924/0/13，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 1080p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 418/0/0/0 → 914/0/0/0 → 1507/0/0/0。watcher=8990，ss 100 次，Send-Q 峰值 24123 B（14:41:53.781）。TShark 60 <> 61 秒载荷 121657 B，最小接收窗口 64000 B。MediaMTX 未见慢读丢弃。VLC 日志中 picture is too late 0 条，D3D11VA，buffer deadlock prevented，三次采样均无显示丢帧。MediaMTX PID 8975，发布及 TCP 读取单轨 H265，DRM 帧 2389，软件帧 0，最终队列峰值 13，丢弃 0，服务退出 0，8554 已释放。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 309　HDMI 1080p60 无音频 → RTSP H.265 1080p30 VBR 4/8/12Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log";
(while kill -0 "$srv" 2>/dev/null; do date +%T.%3N; ss -tin '( sport = :8554 )'; sleep 0.5; done) >"$d/ss.log" & watcher=$!; echo watcher=$watcher; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec hevc --width 1920 --height 1080 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win309- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win309.log --rtsp-tcp --rtsp-frame-buffer-size=2000000 rtsp://192.168.130.229:8554/hdmi
& 'D:/Wireshark/tshark.exe' -i 7 -f 'host 192.168.130.229 and tcp port 8554' -a duration:84 -q -z 'io,stat,1,MIN(tcp.window_size)tcp.srcport==8554 and tcp.window_size,MIN(tcp.window_size)tcp.dstport==8554 and tcp.window_size,SUM(tcp.len)tcp.srcport==8554 and tcp.len,tcp.analysis.zero_window,tcp.analysis.window_full,tcp.analysis.retransmission,tcp.analysis.lost_segment'
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?; wait "$watcher"; grep -i 'discard' "$d/server.log" |tail -5
grep -Ei 'discard|reading' "$d/server.log" |head -10; awk '/^[0-9][0-9]:/{t=$1} /192.168.96.122/{n++;if($3>max){max=$3;tm=t;line=$0}}END{print n,max,tm,line}' "$d/ss.log"
```

2026-12-21，9b12e52e，76.60 秒，mpv 2283526/2283530，CLI 17262，VLC 35172。hevc_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=4597 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/14.8/23520/0/11 → 30/14.9/23648/0/11 → 48/15.1/23648/0/11 → 64/15.0/23648/0/11，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 1080p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 417/0/0/0 → 904/0/0/0 → 1358/0/0/0。watcher=17261，ss 92 次，Send-Q 峰值 147844 B（14:43:52.974）。TShark 56 <> 57 秒载荷 5250 B，最小接收窗口 64000 B。MediaMTX 未见慢读丢弃。VLC 日志中 picture is too late 0 条，D3D11VA，buffer deadlock prevented，三次采样均无显示丢帧。MediaMTX PID 17244，发布及 TCP 读取单轨 H265，DRM 帧 2299，软件帧 0，最终队列峰值 11，丢弃 0，服务退出 0，8554 已释放。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 310　HDMI 1080p60 无音频 → RTSP H.264 1080p30 CBR 8Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log";
(while kill -0 "$srv" 2>/dev/null; do date +%T.%3N; ss -tin '( sport = :8554 )'; sleep 0.5; done) >"$d/ss.log" & watcher=$!; echo watcher=$watcher; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1920 --height 1080 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win310- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win310.log --rtsp-tcp --rtsp-frame-buffer-size=2000000 rtsp://192.168.130.229:8554/hdmi
& 'D:/Wireshark/tshark.exe' -i 7 -f 'host 192.168.130.229 and tcp port 8554' -a duration:84 -q -z 'io,stat,1,MIN(tcp.window_size)tcp.srcport==8554 and tcp.window_size,MIN(tcp.window_size)tcp.dstport==8554 and tcp.window_size,SUM(tcp.len)tcp.srcport==8554 and tcp.len,tcp.analysis.zero_window,tcp.analysis.window_full,tcp.analysis.retransmission,tcp.analysis.lost_segment'
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?; wait "$watcher"; grep -i 'discard' "$d/server.log" |tail -5
grep -Ei 'discard|reading' "$d/server.log" |head -10; awk '/^[0-9][0-9]:/{t=$1} /192.168.96.122/{n++;if($3>max){max=$3;tm=t;line=$0}}END{print n,max,tm,line}' "$d/ss.log"
```

2026-12-21，9b12e52e，75.10 秒，mpv 2299171/2299175，CLI 25975，VLC 30744。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4507 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/16.0/23248/0/11 → 28/14.5/23384/0/11 → 43/14.9/23384/0/11 → 62/14.8/23384/0/11，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 1080p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 445/0/0/0 → 868/0/0/0 → 1437/0/0/0。watcher=25974，ss 94 次，Send-Q 峰值 110413 B（14:46:28.347）。TShark 57 <> 58 秒载荷 532180 B，最小接收窗口 64000 B。MediaMTX 未见慢读丢弃。VLC 日志中 picture is too late 0 条，D3D11VA，三次转换器创建失败，快照均有效，2000000 字节帧缓冲未见截断，三次采样无显示丢帧，先前 305、306 异常保留。MediaMTX PID 25784，发布及 TCP 读取单轨 H264，DRM 帧 2254，软件帧 0，最终队列峰值 11，丢弃 0，服务退出 0，8554 已释放。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 311　HDMI 1080p60 无音频 → RTSP H.264 720p30 CBR 8Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log";
(while kill -0 "$srv" 2>/dev/null; do date +%T.%3N; ss -tin '( sport = :8554 )'; sleep 0.5; done) >"$d/ss.log" & watcher=$!; echo watcher=$watcher; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win311- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win311.log --rtsp-tcp --rtsp-frame-buffer-size=2000000 rtsp://192.168.130.229:8554/hdmi
& 'D:/Wireshark/tshark.exe' -i 7 -f 'host 192.168.130.229 and tcp port 8554' -a duration:84 -q -z 'io,stat,1,MIN(tcp.window_size)tcp.srcport==8554 and tcp.window_size,MIN(tcp.window_size)tcp.dstport==8554 and tcp.window_size,SUM(tcp.len)tcp.srcport==8554 and tcp.len,tcp.analysis.zero_window,tcp.analysis.window_full,tcp.analysis.retransmission,tcp.analysis.lost_segment'
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?; wait "$watcher"; grep -i 'discard' "$d/server.log" |tail -5
grep -Ei 'discard|reading' "$d/server.log" |head -10; awk '/^[0-9][0-9]:/{t=$1} /192.168.96.122/{n++;if($3>max){max=$3;tm=t;line=$0}}END{print n,max,tm,line}' "$d/ss.log"
```

2026-12-21，9b12e52e，74.83 秒，mpv 2314670/2314674，CLI 34204，VLC 34892。h264_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4491 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/17.2/23584/0/13 → 30/15.8/23724/0/13 → 44/16.1/23724/0/13 → 62/16.0/23724/0/13，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 720p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 423/0/0/0 → 847/0/0/0 → 1376/0/0/0。watcher=34203，ss 90 次，Send-Q 峰值 32930 B（14:49:12.048）。TShark 55 <> 56 秒载荷 1595 B，最小接收窗口 64000 B。MediaMTX 未见慢读丢弃。VLC 日志中 picture is too late 0 条，D3D11VA，2000000 字节帧缓冲，未见截断、时钟重置或丢帧。本次成功不否定历史慢读和采集 EINVAL。MediaMTX PID 34178，发布及 TCP 读取单轨 H264，DRM 帧 2245，软件帧 0，最终队列峰值 13，丢弃 0，服务退出 0，8554 已释放。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 312　HDMI 1080p60 无音频 → RTSP H.264 720p30 VBR 4/8/12Mbps VLC

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log";
(while kill -0 "$srv" 2>/dev/null; do date +%T.%3N; ss -tin '( sport = :8554 )'; sleep 0.5; done) >"$d/ss.log" & watcher=$!; echo watcher=$watcher; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win312- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win312.log --rtsp-tcp --rtsp-frame-buffer-size=2000000 rtsp://192.168.130.229:8554/hdmi
& 'D:/Wireshark/tshark.exe' -i 7 -f 'host 192.168.130.229 and tcp port 8554' -a duration:84 -q -z 'io,stat,1,MIN(tcp.window_size)tcp.srcport==8554 and tcp.window_size,MIN(tcp.window_size)tcp.dstport==8554 and tcp.window_size,SUM(tcp.len)tcp.srcport==8554 and tcp.len,tcp.analysis.zero_window,tcp.analysis.window_full,tcp.analysis.retransmission,tcp.analysis.lost_segment'
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WARN' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?; wait "$watcher"; grep -i 'discard' "$d/server.log" |tail -5
grep -Ei 'discard|reading' "$d/server.log" |head -10; awk '/^[0-9][0-9]:/{t=$1} /192.168.96.122/{n++;if($3>max){max=$3;tm=t;line=$0}}END{print n,max,tm,line}' "$d/ss.log"
```

2026-12-21，9b12e52e，81.60 秒，mpv 2330340/2330344，CLI 42477，VLC 4624。h264_rkmpp pix_fmt=drm_prime rate_control=vbr bitrate=8000000 min_bitrate=4000000 max_bitrate=12000000，dequeued=4897 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/16.8/23500/0/13 → 32/16.7/23676/0/13 → 47/16.8/23676/0/13 → 67/16.7/23676/0/13，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 720p30 单视频轨，快照动作变化，显示/丢帧/音频/丢音 407/0/0/0 → 863/0/0/0 → 1498/0/0/0。watcher=42476，ss 97 次，Send-Q 峰值 40354 B（14:51:04.872）。TShark 58 <> 59 秒载荷 384377 B，最小接收窗口 64000 B。MediaMTX 未见慢读丢弃。VLC 日志中 picture is too late 0 条，D3D11VA，buffer deadlock prevented，2000000 字节帧缓冲未见截断或显示丢帧，保留第 298 轮慢读异常。MediaMTX PID 42458，发布及 TCP 读取单轨 H264，DRM 帧 2448，软件帧 0，最终队列峰值 13，丢弃 0，服务退出 0，8554 已释放。停 mpv 后桌面仍输出，按 PID 清场，caller_stop，队列归零，设备释放。

### 313　验证 HDMI 1080p60 无音频 → RTSP H.265 720p60 CBR 8Mbps 发布拒绝 401

```sh
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed -e '/action: publish/{n;s/path: hdmi/path: denied/;}' -e 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log"; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 0.5; ps -p "$p" -o pid,etimes,pcpu,rss; sleep 6; if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo cli_rc=$?; fi; grep -Ei 'runtime report|rejected|unauthorized|failed:|401|403|capture dequeued' "$d/cli.log"|tail -7|cut -c1-190; tail -5 "$d/server.log"; fuser /dev/video11; echo device=$?; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; wait "$srv"; echo server_rc=$?; fi; ss -lnt|grep 8554; echo free=$?
```

2026-12-21，9b12e52e，板端 HDMI 桌面 1080p60，audio_present=0。临时 MediaMTX 57169 限制发布权限，CLI 57309 的 ANNOUNCE 收到 401 Unauthorized，原始错误 FFmpegFailure: avformat_write_header (rtsp, session setup) failed，native=-825242872。output_id=1 failed→retired，最终队列 0，峰值 7。CLI 自行退出 1，0.5 秒采样前已退出，CPU/RSS 无样本。未建立媒体会话，VLC、漂移不适用。fuser 无占用，服务退出 0，8554 释放。

### 314　验证 HDMI 1080p60 无音频 → RTSP H.265 720p60 CBR 8Mbps VLC 运行中断连

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log"; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win314- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win314.log --rtsp-tcp --rtsp-frame-buffer-size=2000000 rtsp://192.168.130.229:8554/hdmi
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); date +%T.%3N; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ] && grep -q 'is reading' "$d/server.log"; then kill -INT "$srv"; wait "$srv"; echo server_rc=$?; fi; for i in {1..50}; do kill -0 "$p" 2>/dev/null || break; sleep .1; done; if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo rc=$?; else echo still_live; fi; date +%T.%3N; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; grep -E 'publishing|reading|discard|shutting down' "$d/server.log" |tail -6; ss -lnt|grep 8554; echo port_free=$?
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
```

2026-12-21，9b12e52e，75.03 秒，mpv 2363852/2363856，CLI 60774，VLC 34792。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4503 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/21.6/23580/0/13 → 24/20.8/23580/0/15 → 48/20.8/23580/0/15 → 65/20.7/23580/0/15，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 720p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 1433/2/0/0 → 2410/2/0/0 → 3388/2/0/0。MediaMTX 60600 发布和读取单轨 H265，VLC D3D11VA 日志 7 条迟到。14:56:41.419 起只停止服务，14:56:41.566 确认服务退出 0、CLI 自行退出 1。FFmpegFailure: av_interleaved_write_frame (rtsp, media delivery) failed: Broken pipe (native=-32)。最终队列 0，峰值 15，丢弃 0，errors=1。设备和 8554 释放。

### 315　验证 HDMI 1080p60 无音频 → RTSP H.265 720p60 CBR 8Mbps VLC 断连后同址重开

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log"; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win315- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win315.log --rtsp-tcp --rtsp-frame-buffer-size=2000000 rtsp://192.168.130.229:8554/hdmi
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WAR' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?
```

2026-12-21，9b12e52e，76.10 秒，mpv 2379550/2379554，CLI 68494，VLC 34684。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4567 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/20.8/23300/0/13 → 25/20.3/23300/0/13 → 45/20.2/23300/0/15 → 61/20.3/23300/0/16，单轨 A/V 漂移不适用，audio_present 0→0→0→0→0。VLC RTSP/TCP 720p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 952/0/0/0 → 1980/0/0/0 → 3069/0/0/0。MediaMTX PID 68423，发布及 TCP 读取单轨 H265，DRM 帧 4566，软件帧 0，最终队列峰值 16，丢弃 0，服务退出 0，8554 已释放。VLC D3D11VA 无迟到或显示丢帧。同一 /dev/video11 和 URL 由调用方重新开流，停 mpv 后桌面持续输出，按 PID 结束，caller_stop，errors=0，队列归零，设备释放。

### 316　验证 HDMI 1080p60 切 720p → RTSP H.265 720p60 CBR 8Mbps VLC 失锁退出

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --no-audio /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log"; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win316- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win316.log --rtsp-tcp --rtsp-frame-buffer-size=2000000 rtsp://192.168.130.229:8554/hdmi
(trap 'desk xrandr --output HDMI-1 --mode 1920x1080 --rate 60 --pos 0x0' EXIT; date +%T.%3N; desk xrandr --output HDMI-1 --mode 1280x720 --rate 60 --pos 0x0 && desk xrandr --current|grep '^HDMI-1'; sleep 15); desk xrandr --current|grep '^HDMI-'
date +%T.%3N; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo natural_exit=$?; v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; fi; fuser /dev/video11; echo device_before_cleanup=$?; grep -E 'source changed|signal|failed:|timing changed' "$d/cli.log" |tail -4|cut -c1-180
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WAR' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?
v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; cat /sys/class/hdmirx/hdmirx/audio_{present,rate}; arecord -l |grep -i hdmi; fuser /dev/video11; ss -lnt|grep 8554
```

2026-12-21，9b12e52e，72.42 秒，mpv 2400805/2400809，CLI 78163，VLC 35092。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4346 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/21.4/23548/0/14 → 27/20.7/23548/0/14 → 43/20.8/23804/0/15 → 60/20.7/23804/0/15，单轨 A/V 漂移不适用，audio_present 0→0→0→0→1。VLC RTSP/TCP 720p60 单视频轨，快照动作变化，显示/丢帧/音频/丢音 1000/10/0/0 → 1902/10/0/0 → 2905/10/0/0。MediaMTX 78144。切换 .174 HDMI-1，15:01:47.973 板端报告 HardwareUnavailable: HDMI VIDIOC_QUERY_DV_TIMINGS: receiver cannot lock to the input signal (native=37)，CLI 自行退出 1，清理前 fuser 无占用。5 秒后板端确认 1280×720，74248000 Hz，60.07 fps。检测到的是换模期间失锁，未验证保持锁定时的格式变化分支。15 秒后自动恢复，复核两路输出原位置和板端 1920×1080p60、音频存在 44100 Hz。队列峰值 15、丢弃 0，服务退出 0、8554 释放。VLC 日志 buffer deadlock prevented。

### 317　验证 HDMI 1080p60 PCM44100 → RTSP H.265 720p60 CBR 8Mbps AAC CBR 128kbps 音频独占预检

```sh
echo present=$(cat /sys/class/hdmirx/hdmirx/audio_present) rate=$(cat /sys/class/hdmirx/hdmirx/audio_rate); arecord -D hw:CARD=rockchiphdmiin,DEV=0 -t raw -f S16_LE -r 44100 -c 2 -d 20 >/dev/null & holder=$!; echo holder=$holder; sleep 1; cat /proc/asound/card3/pcm0c/sub0/status|head -3; echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log"; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 2; ps -p "$p" -o pid,etimes,pcpu,rss; if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo cli_rc=$?; fi; tail -5 "$d/cli.log"|cut -c1-210; fuser /dev/video11; echo device=$?; if [ "$(readlink /proc/$holder/exe)" = /usr/bin/arecord ]; then kill -INT "$holder"; fi; wait "$holder"; cat /proc/asound/card3/pcm0c/sub0/status; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; wait "$srv"; echo server_rc=$?; fi; ss -lnt|grep 8554; echo free=$?
```

2026-12-21，9b12e52e，HDMI 1920×1080p60、audio_present=1、44100 Hz，arecord 88304 的 owner_pid 和 RUNNING 已确认。MediaMTX 88318，CLI 88334 在图预检报 IoFailure: open HDMI capture PCM hw:3,0: Device or resource busy (native=16)，自行退出 1，未降级纯视频。2 秒时进程已退出，无 CPU/RSS 样本，未建立 DAG 和媒体会话，队列、漂移和 VLC 不适用。fuser 视频无占用，PCM 恢复 closed，服务退出 0、8554 释放。

### 318　验证 HDMI 1080p60 PCM44100 切 720p → RTSP H.265 720p60 CBR 8Mbps AAC CBR 128kbps VLC 双轨失锁退出

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log"; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win318- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win318.log --rtsp-tcp --rtsp-frame-buffer-size=2000000 rtsp://192.168.130.229:8554/hdmi
(trap 'desk xrandr --output HDMI-1 --mode 1920x1080 --rate 60 --pos 0x0' EXIT; date +%T.%3N; desk xrandr --output HDMI-1 --mode 1280x720 --rate 60 --pos 0x0 && desk xrandr --current|grep '^HDMI-1'; sleep 15); desk xrandr --current|grep '^HDMI-'
date +%T.%3N; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; if ! kill -0 "$p" 2>/dev/null; then wait "$p"; echo natural_exit=$?; v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; fi; fuser /dev/video11; echo device_before_cleanup=$?; grep -E 'source changed|signal|failed:|timing changed' "$d/cli.log" |tail -4|cut -c1-180
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WAR' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?
head -6 /sys/kernel/debug/hdmirx/status; dmesg -T|grep -i hdmirx|tail -13; cat /proc/asound/card3/pcm0c/sub0/status; grep -E 'cannot lock|source changed' "$d/cli.log"|head -2|cut -c1-185
```

2026-12-21，9b12e52e，68.75 秒，mpv 2432256/2432260，CLI 92370，VLC 31700。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4126 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/66.0/30048/52/215 → 26/64.0/30576/50/215 → 39/64.5/30576/52/215 → 59/63.2/30576/52/215，audio_present 1→1→1→1→1。VLC RTSP/TCP 720p60 音视频双轨，快照动作变化，显示/丢帧/音频/丢音 850/2/695/0 → 1848/2/1411/0 → 2865/2/2142/0。MediaMTX 92357 TCP MPEG-4 Audio/H265，VLC AAC 44100 Hz 双声道，日志 7 条迟到、buffer deadlock prevented、SetThumbNailClip failed。52 次内部相位 0 ns、频偏 0 ppm，未量化内容同步。此轮沿用换模命令，15:05:57.504 采集节点报告 receiver cannot lock (native=37)，CLI 自行退出 1，队列峰值 215、丢弃 0，设备及 8554 释放。内核记录 1280×720 后恢复 1920×1080p60，PCM closed。仅验证双轨换模。

### 319　验证 HDMI 1080p60 PCM44100 → RTSP H.265 720p60 CBR 8Mbps AAC CBR 128kbps VLC 换模和独占释放后重开

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log"; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win319- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win319.log --rtsp-tcp --rtsp-frame-buffer-size=2000000 rtsp://192.168.130.229:8554/hdmi
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WAR' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?
```

2026-12-21，9b12e52e，72.83 秒，mpv 2454416/2454423，CLI 102002，VLC 29708。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4371 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/70.0/30504/50/211 → 27/67.7/31032/49/212 → 41/65.7/31032/51/212 → 59/65.4/31032/52/212，audio_present 1→1→1→1→1。VLC RTSP/TCP 720p60 音视频双轨，快照动作变化，显示/丢帧/音频/丢音 819/5/667/0 → 1778/5/1356/0 → 2687/5/2008/0。MediaMTX 101986 TCP 双轨 MPEG-4 Audio/H265，VLC AAC 44100 Hz 双声道，5 条迟到。55 次内部相位 0 ns、频偏 0 ppm，未量化内容偏移。DRM 4370，软件帧 0。停 mpv 后 HDMI 桌面仍在，按 PID 清场 caller_stop，最终队列 0，峰值 212、丢弃 0、errors=0，设备和 8554 释放。

### 320　Windows TS/UDP H.264 1080p60 8Mbps → RTSP H.264 720p60 CBR 8Mbps AAC CBR 128kbps VLC

```powershell
D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win320.exe D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win320.yml
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win-hdmi-reg --input-type mpegts-udp --input udp://127.0.0.1:45384 --open-timeout-ms 30000 --read-timeout-ms 3000 --analyze-duration-us 5000000 --probe-size 5000000 --mpegts-max-pcr-gap-ms 100 --egress-capacity-bps 1000000000 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --video-codec h264 --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -vf scale=1920:1080,fps=60 -c:v libx264 -preset ultrafast -b:v 8M -maxrate 8M -bufsize 8M -g 60 -bf 0 -c:a aac -ar 44100 -ac 2 -b:a 128k -pcr_period 20 -f mpegts udp://127.0.0.1:45384?pkt_size=1316
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win320- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win320.log --rtsp-tcp --rtsp-frame-buffer-size=2000000 rtsp://127.0.0.1:8554/hdmi
```

2026-12-21，8fa551d6，VS2026 x64 Release 在 out/build/x64-release 全量重建成功。官方 MediaMTX v1.22.1 与第 52 轮同 SHA256，回环 TCP、writeQueueSize 1024，PID 31284。首次 CLI 11388 在 FFmpeg 启动前预检失败 failed to probe MPEG-TS input (native=-5)，退出 1。并行启动相同命令 CLI 6148 和 FFmpeg 312，启动有 PPS/no frame 警告。scale_cuda 1280:720、h264_nvenc CUDA CBR 8000000，60/1 GOP60。MediaMTX 1472→1452 重分包。VLC 14308 D3D11VA 确认 H264 720p60、AAC 44100 双声道，快照动作变化。显示 791→1757→2645→3458→4347→5404，音频 616→1309→1947→2530→3168→3927，采样丢图丢音 0，VLC 日志另有 5 条迟到。CLI 14.6→41.4→53.1→68.1→82.2→97.4→114.9 秒工作集 211304448→213204992→213966848→214470656→214532096→215687168→215683072 B，峰值 217251840 B，末次累计 CPU 20.953 秒（约单核 18.2%）。队列 41→47→51→46→40→53→50→0，峰值 260。42 次内部相位 20408 ns、频偏 0 ppm，未量化内容偏移。120 秒源退出 0，CLI 自行退出 1，MPEG-TS av_read_frame lost its input source: I/O error (native=-5)，errors=1。按 PID、路径及端口核对清理 VLC 和服务端。

### 321　Windows TS/UDP H.264 1080p60 8Mbps → RTSP H.265 720p30 VBR 4/8/12Mbps AAC CBR 128kbps VLC

```powershell
D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win321.exe D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win321.yml
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win-hdmi-reg --input-type mpegts-udp --input udp://127.0.0.1:45384 --open-timeout-ms 30000 --read-timeout-ms 3000 --analyze-duration-us 5000000 --probe-size 5000000 --mpegts-max-pcr-gap-ms 100 --egress-capacity-bps 1000000000 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --video-codec hevc --width 1280 --height 720 --fps 30 --rc vbr --min-bitrate 4000 --bitrate 8000 --max-bitrate 12000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -loglevel error -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -vf scale=1920:1080,fps=60 -c:v libx264 -preset ultrafast -b:v 8M -maxrate 8M -bufsize 8M -g 60 -bf 0 -c:a aac -ar 44100 -ac 2 -b:a 128k -pcr_period 20 -f mpegts udp://127.0.0.1:45384?pkt_size=1316
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win321- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win321.log --rtsp-tcp --rtsp-frame-buffer-size=2000000 rtsp://127.0.0.1:8554/hdmi
```

2026-12-21，78deb871，复用第 320 轮 VS2026 Release，同一生产代码。官方 MediaMTX 1.22.1 同第 52 轮校验，回环 TCP、writeQueueSize 1024，PID 28316。CLI 38812、FFmpeg 35676、VLC 32576。启动 PPS/no frame 警告。scale_cuda 1280:720、hevc_nvenc CUDA VBR 4000000/8000000/12000000，30/1 GOP60。服务器双轨发布，1472→1452 重分包。VLC D3D11VA H265 720p30、AAC 44100 双声道，原生快照动作变化。显示 329→709→1127→1670→2012→2431，音频 565→1110→1712→2491→2981→3583，采样丢图丢音 0。日志另见一次迟到、buffer deadlock prevented、转换器创建失败，六张快照均已生成。CLI 13.6→37.7→52.3→62.9→81.3→92.5→108.2 秒工作集 211058688→212545536→213147648→213098496→213671936→213848064→215195648 B，峰值 215420928 B，累计 CPU 16.6875 秒约单核 15.4%。队列 29→34→35→27→31→24→37→0，峰值 246，56 次内部相位 20408 ns、频偏 0 ppm，未量化内容偏移。120 秒源退出 0，CLI 自行退出 1，MPEG-TS av_read_frame lost its input source: I/O error (native=-5)，errors=1。按 PID、路径及端口核对清理 VLC 和服务端。

### 322　记录 HDMI 1080p60 PCM44100 → RTSP H.265 720p60 CBR 8Mbps AAC 128kbps VLC 拔线首报音频消失

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log"; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win322- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win322.log --rtsp-tcp --rtsp-frame-buffer-size=2000000 rtsp://192.168.130.229:8554/hdmi
for i in {1..25}; do [ "$(cat /sys/class/hdmirx/hdmirx/status)" = connected ] || break; sleep 1; done; date +%T.%3N; cat /sys/class/hdmirx/hdmirx/status; ps -p "$p" -o pid,etimes,pcpu,rss; grep -E 'runtime report|runtime failed:' "$d/cli.log"|tail -2|cut -c1-160; fuser /dev/video11
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WAR' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?
```

2026-12-21，9b12e52e，75.87 秒，mpv 2633666/2633672，CLI 190560，VLC 32616。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=4553 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/74.0/30420/51/210 → 24/66.7/30948/49/210 → 33/64.3/30948/49/210，audio_present 1→1→1→0。VLC RTSP/TCP 720p60 音视频双轨，快照动作变化，显示/丢帧/音频/丢音 834/3/650/0 → 1278/3/969/0。MediaMTX 190354 TCP 双轨 H265/AAC 44100 双声道。57 次内部相位 0 ns、频偏 0 ppm。VLC 日志 8 次迟到。用户物理拔线后 sysfs disconnected，CLI 自行退出 1，首报 HardwareUnavailable: HDMI audio disappeared; reopen capture。此错误指向音频消失，未明确区分整线失锁。最终队列 0、峰值 211、丢弃 0，视频设备释放。保留服务做第 323 轮后按 PID 清场，服务退出 0，8554 释放。

### 323　验证 HDMI 无信号启动 → RTSP H.265 720p60 CBR 8Mbps AAC CBR 128kbps 预检拒绝

```sh
cat /sys/class/hdmirx/hdmirx/status; v4l2-ctl -d /dev/video11 --query-dv-timings; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/nosig.log" 2>&1 & np=$!; echo $np; sleep 1; if ! kill -0 "$np" 2>/dev/null; then wait "$np"; echo nosig_rc=$?; fi; tail -4 "$d/nosig.log"; fuser /dev/video11; echo device=$?; cat /proc/asound/card3/pcm0c/sub0/status
```

2026-12-21，9b12e52e，沿用第 322 轮目录和 MediaMTX 190354，用户保持拔线。sysfs disconnected，v4l2-ctl 返回 Link has been severed。CLI 203300 自行退出 1，预检 HardwareUnavailable: HDMI input has no source power，1 秒检查时已退出，无 CPU/RSS 样本。未建立媒体会话，队列、漂移及 VLC 不适用。fuser 无占用，PCM closed。

### 324　验证 HDMI 1080p60 PCM44100 → RTSP H.265 720p60 CBR 8Mbps AAC CBR 128kbps VLC 物理拔插后重开

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log"; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win324- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win324.log --rtsp-tcp --rtsp-frame-buffer-size=2000000 rtsp://192.168.130.229:8554/hdmi
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WAR' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?
```

2026-12-21，9b12e52e，83.82 秒，mpv 2663115/2663119，CLI 210363，VLC 35268。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=5030 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/63.4/30492/50/209 → 27/64.5/30756/50/210 → 51/65.7/31020/49/211 → 61/65.1/31020/51/211，audio_present 1→1→1→1→1。VLC RTSP/TCP 720p60 音视频双轨，快照动作变化，显示/丢帧/音频/丢音 1077/2/826/0 → 2014/2/1499/0 → 3244/2/2380/0。用户插回，复核 1920×1080p60、44100 Hz 后使用相同设备和 URL 重新开流。MediaMTX 210187 发布并读取 H265/AAC 双轨，VLC 44100 Hz 双声道，2 条画面迟到。63 次内部相位 1 ns、频偏 0 ppm，未量化内容偏移。DRM 帧 5030，软件帧 0，停 mpv 后桌面仍在，按 PID 清理 caller_stop，队列归零，峰值 211、丢弃 0、errors=0，设备释放，服务退出 0、8554 释放。

### 325　RK HDMI 断链原因复核与板端构建

2026-12-21，Windows 功能分支 cedc230f 同步两处 Linux 采集实现至 .229 /home/tang/MediaTranscode，修改前后分别比对两端文件 SHA-256 一致。第 322 轮最后一帧可晚于音频消失到达，现仅在已有音轨消失时调用原会话 verifySignal。依照 [V4L2](https://docs.kernel.org/userspace-api/media/v4l/vidioc-query-dv-timings.html) 与 [Rockchip 5.10](https://github.com/rockchip-linux/kernel/blob/develop-5.10/drivers/media/platform/rockchip/hdmirx/rk_hdmirx.c#L1030-L1060) 区分无链路 ENOLINK 和未锁定 ENOLCK，保留原生错误。设备电源缺失仍由既有控制查询报告。EINVAL 继续失败，未将其解释为断链。复核在采集线程内进行，退出时帧租约按 RAII 归还，不增加线程、批次、缓冲或队列。两处均在 __linux__ 内，Windows 无此 RK V4L2 接收器，不变更公共入口、planner、DAG、编码和网络路径。

复用 out/build/rk-release、mtenv GCC 12.4 和 ffenv /home/tang/ffmpeg-rkmpp-bfe755c0，8 核重编并链接 out/build/rk-release/media_transcode_realtime_video_cli，退出 0。第 150–324 轮为改动前证据，不能据此确认修订后拔线原因。

### 326　验证 HDMI 1080p60 PCM44100 → RTSP H.265 720p60 CBR 8Mbps AAC CBR 128kbps VLC 拔线首报断链

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log"; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win326- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win326.log --rtsp-tcp --rtsp-frame-buffer-size=2000000 rtsp://192.168.130.229:8554/hdmi
for i in {1..25}; do [ "$(cat /sys/class/hdmirx/hdmirx/status)" = connected ] || break; sleep 1; done; date +%T.%3N; cat /sys/class/hdmirx/hdmirx/status; ps -p "$p" -o pid,etimes,pcpu,rss; grep -E 'runtime report|runtime failed:' "$d/cli.log"|tail -2|cut -c1-160; fuser /dev/video11
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WAR' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?
```

2026-12-21，cedc230f，353.02 秒，mpv 2708680/2708684，CLI 230228，VLC 16276。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=21182 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/69.2/30380/50/210 → 26/67.3/30380/49/211 → 37/66.3/30644/50/211，audio_present 1→1→1→0。VLC RTSP/TCP 720p60 音视频双轨，快照动作变化，显示/丢帧/音频/丢音 1028/2/790/0 → 1872/2/1396/0。352 秒 CPU 64.4%，RSS 31700 KiB，队列 49。MediaMTX 230214 TCP 双轨 H265/AAC。259 次内部相位 0 ns、频偏 0 ppm。VLC 日志 7 次迟到。物理拔线后 sysfs disconnected，CLI 自行退出 1，首报 HardwareUnavailable: HDMI VIDIOC_QUERY_DV_TIMINGS: no input signal (native=67)。最终队列 0、峰值 211、丢弃 0，errors=1，视频设备释放。保留服务做第 327 轮后按 PID 清场，服务退出 0，8554 释放。

### 327　验证 HDMI 无信号启动 → RTSP H.265 720p60 CBR 8Mbps AAC CBR 128kbps 预检拒绝

```sh
cat /sys/class/hdmirx/hdmirx/status; v4l2-ctl -d /dev/video11 --query-dv-timings; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/nosig.log" 2>&1 & np=$!; echo $np; sleep 1; if ! kill -0 "$np" 2>/dev/null; then wait "$np"; echo nosig_rc=$?; fi; tail -4 "$d/nosig.log"; fuser /dev/video11; echo device=$?; cat /proc/asound/card3/pcm0c/sub0/status
```

2026-12-21，cedc230f，沿用第 326 轮目录和 MediaMTX 230214，用户保持拔线。sysfs disconnected，v4l2-ctl 返回 Link has been severed。CLI 251489 自行退出 1，预检 HardwareUnavailable: HDMI input has no source power，1 秒检查时已退出，无 CPU/RSS 样本。未建立媒体会话，队列、漂移及 VLC 不适用。fuser 无占用，PCM closed。

### 328　验证 HDMI 1080p60 PCM44100 → RTSP H.265 720p60 CBR 8Mbps AAC CBR 128kbps VLC 物理拔插后重开

```sh
t=$(mktemp -d /dev/shm/hdmi.XXXXXX); echo "$t"; runuser -u firefly -- env DISPLAY=:0 XAUTHORITY=/home/firefly/.Xauthority XDG_RUNTIME_DIR=/run/user/1000 mpv --no-fs --geometry=1280x720 --hwdec=auto --loop-file=inf --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishanhunyu.mp4 </dev/null >"$t/mpv.log" 2>&1 & m=$!; echo $m; sleep 3; child=$(pgrep -P "$m" -x mpv); echo child=$child; tail -c 145 "$t/mpv.log"; desk pactl list short sink-inputs
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); v4l2-ctl -d /dev/video11 --query-dv-timings|head -7; d=$(mktemp -d /dev/shm/hdmi.XXXXXX); m=/home/tang/mediamtx-hdmi-v1.22.1; sed 's/ips: \[\]/ips: [192.168.96.122]/' "$m/hdmi.yml" > "$d/server.yml"; grep ips "$d/server.yml"; "$m/mediamtx" "$d/server.yml" </dev/null >"$d/server.log" 2>&1 & srv=$!; echo server=$srv; sleep 1; tail -3 "$d/server.log"; echo "board=$d"; ./out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-desktop --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --egress-capacity-bps 100000000 --video-codec hevc --width 1280 --height 720 --fps 60 --rc cbr --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 128 </dev/null >"$d/cli.log" 2>&1 & p=$!; echo $p; sleep 5; ps -p "$p" -o pid,etimes,pcpu,rss; grep 'runtime report' "$d/cli.log" | tail -1 | cut -c1-70; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log" | tail -1;  grep -Ei 'error|failed|invalid' "$d/cli.log" | grep -v 'runtime report' | tail -6 | cut -c1-300
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --extraintf=http --http-host=127.0.0.1 --http-port=45488 --http-password=<临时口令> --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=hdmi-win328- --snapshot-format=jpg --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-win328.log --rtsp-tcp --rtsp-frame-buffer-size=2000000 rtsp://192.168.130.229:8554/hdmi
if [ "$(ps -p "$child" -o ppid= | xargs)" = "$m" ] && [ "$(readlink /proc/$child/exe)" = /usr/bin/mpv ]; then kill -INT "$child"; fi; wait "$m"; echo rc=$?; ps -p "$m,$child"; desk xrandr --prop | grep output_hdmi_dvi | head -1
echo audio_present=$(cat /sys/class/hdmirx/hdmirx/audio_present); if [ "$(readlink /proc/$p/exe)" = "$PWD/out/build/rk-release/media_transcode_realtime_video_cli" ]; then kill -INT "$p"; fi; wait "$p"; echo rc=$?; grep -E 'HDMI capture dequeued|end_reason|failed:|final runtime report|^INVALID|^TIMING|^PROBES|video_encode.bind_encoder' "$d/cli.log"|tail -9|cut -c1-230; grep -oE 'filtered_phase_ns=[^ ]+ filtered_frequency_ppm=[^ ]+' "$d/cli.log"|sort|uniq -c|head; fuser /dev/video11; echo device=$?; grep 'video_encode.zero_copy_summary' "$d/cli.log"|grep -oE 'drm_prime=[0-9]+ software_frame=[0-9]+'; grep 'final runtime report' "$d/cli.log"|grep -oE 'peakQueued=[0-9]+|droppedBuffers=[0-9]+'; grep -E 'scheduled_datagram_sender stage=finished|HDMI capture dequeued' "$d/cli.log" |cut -c13-24; if [ "$(readlink /proc/$srv/exe)" = "$m/mediamtx" ]; then kill -INT "$srv"; fi; wait "$srv"; echo server_rc=$?; grep -E 'publishing|reading|ERR|WAR' "$d/server.log"|tail -6; ss -lnt|grep 8554; echo port_free=$?
```

2026-12-21，cedc230f，91.32 秒，mpv 2771469/2771475，CLI 258596，VLC 38560。hevc_rkmpp pix_fmt=drm_prime rate_control=cbr bitrate=8000000 min_bitrate=7500000 max_bitrate=8500000，dequeued=5480 pool_slots=4 peak_leased_slots=1 v4l2_sequence_discontinuities=0。秒/CPU%/RSS KiB/队列/峰值 5/73.0/30772/51/216 → 33/65.7/31036/54/216 → 52/64.7/31564/51/216 → 68/65.0/31564/51/216，audio_present 1→1→1→1→1。VLC RTSP/TCP 720p60 音视频双轨，快照动作变化，显示/丢帧/音频/丢音 1156/7/890/0 → 2247/7/1671/0 → 3447/7/2535/0。复核 1920×1080p60、44100 Hz 后使用相同设备和 URL 重新开流。MediaMTX 258573 发布并读取 H265/AAC 双轨，VLC 44100 Hz 双声道，7 条画面迟到。68 次内部相位 0 ns、频偏 0 ppm，未量化内容偏移。DRM 帧 5479，软件帧 0，停 mpv 后桌面仍在，按 PID 清理 caller_stop，队列归零，峰值 216、丢弃 0、errors=0，设备释放，服务退出 0、8554 释放。第 326 轮清场时 .174 查询显示属性的 xrandr 2760075 段错误，产生独立转储，mpv 父子进程均已退出。
