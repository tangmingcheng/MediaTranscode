# HDMI OUT 实施与验收

[已批准设计](https://chatgpt.com/space/page_9a25e9e325a08191b5d172147ef68fe6) · [逐项矩阵](hdmi-out-matrix.md)

## 如何填写 port_id

在实际输出视频的 Linux 主机上执行以下命令。

```bash
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_hdmi_devices
```

找到目标接口所在行。复制 port_id= 之后、下一个空格之前的完整字符串。state=connected 表示已接屏。多个端口同时连接时，先核对物理接线。该字符串标识本机接口，无需打开对应文件。不要填 connector 数字、显卡设备、采集设备、显示器型号或 IP。换主机、换口或驱动拓扑变化后重新枚举。

Linux 枚举中的 refresh_hz 是驱动报告的整数刷新率。timing_hz 按像素时钟、行场总数和扫描方式计算，时序不全时显示 unknown。它描述显示模式，实际提交帧率须另看运行统计。

RKMPP 实时 CLI 支持 HDMI IN、RTP、TS/UDP 和 RTSP 的视频直显，也可与硬件视频转码并行。每个显示口分别写一次 `--hdmi-out`，同一物理口不能重复。下例在 .229 指定 A-2，最后一行示例同时使用两个端口。示例择一追加。仅直显时使用 `--no-audio`。单源并行网络硬件转码时可为网络输出保留音频，HDMI 分支当前只显示视频。D6 已在 TS/UDP 输入、两口断开时验证网络音视频运行，双屏实际显示仍待验。SDK 已支持设备查询，HDMI 输出配置尚未接入 SDK 和 JSON。

Linux 专用屏需要可用的 DRM master 权限与匹配的 NV12 平面。已知接口断开时仍保留跨进程独占，日志中按 port_id 查看 wait_reason、skipped_waiting、completed_commits。停流期间显示线程继续探测端口。空闲重接时 wait_reason=media 表示等待下一帧激活，尚未实际出图。无活动路由时可按驱动声明的首选逐行模式规划空闲控制器，双口冷接入仍待实屏验证。

```text
--hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
--hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-1 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
```

2026-12-23 用 ae659536 的 tools/hdmi_devices/main.cpp 同步至 .229 原工程，沿用前述环境、前缀及构建目录，重编 media_transcode_hdmi_devices 核对字段。上述命令退出 0，HDMI-A-2 连接 Samsung U28E590，当前 3840×2160p30，HDMI-A-1 未连接。HDMI IN 为 /dev/video11，1920×1080p60。.111 的 4K 电视待接入，届时在该主机独立确认端口。

### Windows 桌面接口查询

在已登录桌面运行 `D:\Code\MyCode\MediaTranscode\out\build\x64-release\media_transcode_hdmi_devices.exe`。已接入使用 CUDA 和 D3D11 的桌面全屏直显代码，需活动的独立桌面、匹配的适配器和已验证的媒体格式。Windows 并行网络输出尚未打通。本轮只编译 RKMPP，双口改动未在 Windows 编译或验收。

复制 `port_id=win-hdmi-...` 等号右侧完整值，保留所有 `~` 转义。前段数字是 HDMI 实例，余下是显卡设备路径。不能只填接口序号。按 [Microsoft 接口实例定义](https://learn.microsoft.com/en-us/windows/win32/api/wingdi/ns-wingdi-displayconfig_target_device_name)，同类接口仅一个时实例可为 0。显卡、驱动或拓扑变化后需重新枚举。

`state=connected` 表示驱动报告目标可用，`desktop=active` 表示该路径正在输出。刷新率以分数表示。工具按 [QueryDisplayConfig](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-querydisplayconfig) 枚举候选路径，按显卡和目标去重，优先活动路径。与 [Chromium](https://github.com/chromium/chromium/blob/main/ui/display/win/display_config_helper.cc) 相同，拓扑变化导致缓冲不足时重新查询。仅列出明确标识为 HDMI 的目标。未列出接口不能证明机器没有物理插座，驱动可能只在接屏后提供目标。标识冲突时不输出有歧义的端口。

## Beta SDK 查询 HDMI 设备

包含 `media_transcode_beta/realtime.h`，无需启动 Session。查询同步执行，返回的字符串和数组由各自快照持有。调用方需先结束所有读取，再释放原指针。后续绑定前请复制完整 port_id。

```c
const mt_beta_hdmi_inventory *info = NULL;
mt_beta_status status = mt_beta_hdmi_enumerate(&info);
if (status == MT_BETA_STATUS_OK) {
    for (size_t i = 0; i < info->error_count; ++i)
        fprintf(stderr, "%s\n", info->errors[i]);
    for (size_t i = 0; i < info->port_count; ++i)
        printf("%s\n", info->ports[i].port_id);
    mt_beta_hdmi_inventory_release(&info);
}
```

OK 仅表示快照构造成功。error_count 非零时列表可能不完整，不可据此判断接口不存在。active 为空表示未报告活动模式。Linux 提供驱动候选时序，重复时序可能对应不同模式，不能据此承诺可扫描输出。Windows 目前仅提供活动时序，modes_available 为 0。refresh_num 和 refresh_den 同为 0 表示时序未知。

## 顺序与边界

1. M1 先 Linux RKMPP 专用屏，再 Windows 登录桌面全屏。统一 Session 和 planner 契约，复用解码或采集帧分支，硬件像素禁止经 CPU。先直显再并行网络编码。硬件及资源证据不足时显式报告。
2. M2 增加 Linux 桌面全屏、设备枚举和事件、机器级映射、跨进程端口独占及异常恢复。等待设备时保留绑定。
3. M3 验证可选 PCM、共享与独占、多声道及同步，音频失联时视频继续。
4. M4 统一异构输入时间轴、文件暂停与循环、共享资源预算、背压和恢复 FIFO。
5. M5 逐输出验证画布、裁剪、适配、硬件 HDR 转 SDR 和失源补黑。
6. M6 验证独立混音、平滑过渡、音轨缺失补静音。
7. M7 验证完整 DAG 事务、按依赖判冲突、取消、超时及原子回滚。SDK 和两个 CLI 共用配置与控制路径。
8. M8 复核全链路、长稳和五组外测。仅外测因现场条件可延期，其余门禁保持。

## 验收证据

指定 test-continuous-120s.mp4 用于基础矩阵。同编码也需硬解硬编。先确认屏幕与 VLC，逐条提示拔出 HDMI OUT 和原口复接，分别等待确认。检查发送时间线、VLC、显示恢复、CPU、内存、队列、漂移及退出原因。独立电脑向 HDMI IN 供源，输入断开另测。逐项记录命令、规格、RC、原始错误和结果。未实测不得计通过。

独立画面矩阵用至少 120 秒的原生连续素材，覆盖等尺寸、缩放及不同刷新率。内部按源记录接收至提交的延迟分布和超限丢弃。平台反馈单列。外测为 RKMPP 采集直显及两平台网络直显、并行编码各一组，现场不便拍摄，暂待验。

## RKMPP 基线

2026-12-23，本地 160aa7d9。目标工程无 Git 元数据，仅确认 RealtimeVideoOutputOptions.h 哈希一致。启用 mtenv 和 ffenv 后运行 /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --help，退出 0，仅列出 udp、rtp、rtsp 输出，另报 mpp_platform: client 12 driver is not ready!。这不是媒体链路验收。

card0 的 HDMI-A-1 未连接，HDMI-A-2 为 3840×2160p30，Xorg 持有 DRM master。参考 [kmssink](https://gstreamer.freedesktop.org/documentation/kms/index.html) 和 [DRM UAPI](https://docs.kernel.org/gpu/drm-uapi.html)，先枚举连接器、CRTC 和 plane，再验证模式及帧格式。不得抢占桌面。采集端 RgaCaptureFrames 已生成 DRM PRIME NV12，实际导入与扫描输出仍待验证。

## 2026-12-23 接口探测记录

本地 c3f39e24 的 CMakeLists.txt 和三个探测源文件同步到 /home/tang/MediaTranscode，逐文件 SHA256 与本地工作树一致。复用 out/build/rk-release，启用 mtenv 和 ffenv，FFmpeg 前缀 /home/tang/ffmpeg-rkmpp-bfe755c0，探测工具使用系统 libdrm 2.4.101。首次构建用于比对接口和显示时序，第二次重编用于核对内核过滤的宽高比标记。

执行 `/home/tang/MediaTranscode/out/build/rk-release/media_transcode_hdmi_devices`，两次退出 0。初版 HDMI-A-2 仅列出 15 项，sysfs 有 19 项。请求宽高比和立体模式元数据后得到 19 项，其中四组相同时序的 flags 分别为 5 和 1048581。当前与首选均为 3840×2160p30，未列出 2160p60。HDMI-A-1 未连接，0 项。Xorg PID 1007 仍持有 card0 master。采集设备为 /dev/video11（stream_hdmirx）。端口路径仅作现场识别，尚未证明跨重启稳定性。未执行画面呈现或媒体验收。

## 实时入口阻断与接入边界

2026-12-23，v4l2-ctl -d /dev/video11 --query-dv-timings 读到 1920×1080p60。现有目标机 Release CLI 负向检查命令如下。

```bash
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-probe --input-type hdmi --input /dev/video11 --output-layout separate --output-transport hdmi --rc cbr --bitrate 8000 --gop 60
```

退出 2。原始输出为 mpp_platform: client 12 driver is not ready! 和 [CLI] fatal exception: unsupported --output-transport: hdmi。拒绝发生在参数解析，未建立生产 DAG，无媒体指标。此命令仅用于复现现有入口限制。

RealtimeVideoOutputOptions.h 在解析网络 transport 前强制要求码率和 GOP。应将显示请求独立于网络编码请求，由 planner 编排。同一源的显示分支应从 VideoOutputFanoutNode 订阅编码前帧，并校验源代次。MediaVideoFrameReadiness 标记生产完成，不能据此释放仍在扫描输出的帧。显示端应在替代帧翻转完成或停用确认后归还旧帧，独立处理设备等待，禁止阻塞网络分支。上述接入尚未实现。

## 2026-12-23 专用屏幕环境核查

712f20d8 的两份 DRM 文件和设备工具入口同步至 .229 原工程，沿用前述环境、前缀、目录和设备工具产物。重编用于检查 CRTC 和 plane 的候选关系。执行 `/home/tang/MediaTranscode/out/build/rk-release/media_transcode_hdmi_devices`，桌面运行和停止时均退出 0。HDMI-A-2 对应 CRTC 88，平面 54、74、94、114 列出 NV12。该格式列表不能证明带实际布局和缩放的提交可用。

先用 systemd-run 设置 90 秒后启动 lightdm 的独立保护，确认计时器 active 后执行 systemctl stop lightdm。/sys/kernel/debug/dri/0/clients 无持有者，summary 仍为 3840×2160p30，平面 74 保持绑定。执行 systemctl start lightdm 后服务 active，Xorg 1176483 重新持有 master，屏幕模式不变，随后撤销定时器。v4l2-ctl -d /dev/video11 --query-dv-timings 检出 1080p60。未运行媒体链路。

## 2026-12-23 RKMPP 帧导入与原子预检

484d74f1 增加线性单对象帧缓冲导入，541e5e81 增加活动 CRTC 平面预检与提交。两次均从本地同步改动至 .229 原工程，复用上述环境和 Release 目录，产物 out/build/rk-release/libmedia_transcode_drm.a。参考 [Linux DRM UAPI](https://docs.kernel.org/gpu/drm-uapi.html)，私有描述符串行导入，创建 FB 后关闭导入的 GEM 句柄，保留 AVFrame 引用。

临时 C++ 探针由标准输入编译，不进入仓库。独立恢复定时器生效后临时停止 lightdm，执行 `/home/tang/MediaTranscode/out/build/rk-release/hdmi-check-541e5e81`。PID 1191794，退出 0，保留原警告 mpp_platform: client 12 driver is not ready!。RKMPP 硬件池分配 1920×1080 NV12，导入得 FB 314，对 HDMI-A-2 当前 3840×2160p30 的 CRTC 88 逐个检查 plane 54、74、94、114，DRM_MODE_ATOMIC_TEST_ONLY 均返回 0。没有实际显示该帧。重新启动 lightdm 后 Xorg 1191900 持有 master，显示模式不变，计时器已撤销。未经媒体验收，不能据此推断扫描输出成功或持续帧率。

## 2026-12-23 连接器独占

ba424d23 同步至 .229 原工程，使用前述环境与构建目录重编 libmedia_transcode_drm.a，核查连接器目录的非阻塞独占锁。参考 [flock](https://man7.org/linux/man-pages/man2/flock.2.html)。临时 C++ 探针 `/home/tang/MediaTranscode/out/build/rk-release/hdmi-lease-ba424d23` 返回 0。进程 1202367 持有未接屏的 HDMI-A-1。进程 1202368 再申请同口收到 WouldBlock，申请 HDMI-A-2 成功，数字 211 被拒绝。持有者直接退出后进程 1202365 重新申请成功。只验证遵守同一锁协议的进程，第三方和驱动重新注册不在本次实测内。

## 2026-12-23 直显 DAG 与桌面占用反例

.229 从本地分支同步源码至 /home/tang/MediaTranscode，沿用 /home/tang/ffmpeg-rkmpp-bfe755c0 和 libdrm 2.4.101。out/build/rk-release 中 c4cc856d 重编呈现器和 CLI、7afe3002 重编图节点及实时入口、2b2cc9e1 增量更新平面选择、统计和重连，均退出 0，产物 media_transcode_realtime_video_cli，最后同步重编 media_transcode_hdmi_devices。

```bash
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-direct --input-type hdmi --input /dev/video11 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
```

仅检查桌面占用，输入为 .174 桌面 1080p60，未播放测试片。PID 1309883 在 Xorg 1191900 持有 master 时仍提交 NV12，debugfs clients 显示 CLI master=n，summary 显示 Esmart2 活动。占用保护失败。约 50 秒采集 3018，序号无跳变，边丢弃 1508，平均单核 11.33%，RSS 19070976 B 不变，图负载峰值 14467584 B，纯视频无 A/V 漂移。kill -INT 1309883 后 caller_stop 退出 0。未作为成功链路。

## 2026-12-23 专用设备保护复测

607cb768 同步至 .229 原工程，沿用上述前缀和 Release 目录，显式申请 DRM master 后重编 media_transcode_realtime_video_cli。按上节相同命令复测，PID 1318093，启动采样 0% CPU、RSS 3196 KiB，预检返回 IoFailure: dedicated HDMI requires DRM master (native=16)，退出 1。未启动工作线程，不涉及音视频漂移。保留 mpp_platform: client 12 driver is not ready! 警告。

## 2026-12-23 .229 HDMI IN 1080p60 → Samsung HDMI OUT 2160p30 原始视频直显与热插拔

607cb768，纯视频，HDMI 输入 BGR3，经硬件 NV12 平面直显，无输出编码、码率和 RC。独立电脑播放指定 test-continuous-120s.mp4（H.264 720p30，约 8 Mbps，SHA256 6e0de760672a6b8386b59b22f824de442e2a5ef7594d7b872c6851b64cabca9b）。本项为物理 HDMI，无网络 FFmpeg/VLC 收发。设置 300 秒独立恢复计时器并停 lightdm 后先在 .229 启动 CLI，再在 .174 启动播放器。

```bash
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-direct --input-type hdmi --input /dev/video11 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
runuser -u firefly -- env DISPLAY=:0 mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --no-audio /tmp/mt-hdmi-source.iNGQBb6n/test-continuous-120s.mp4
```

CLI 1319076 持有 master，debugfs 显示 1920×1080 NV12 → 3840×2160p30。现场确认正常运动后拔 OUT。11:10:57.046 提交 1885 进入等待并释放 master，11:11:20.619 原进程线程 1319100 重新持有 master，提交 1887，现场确认运动画面恢复。23.573 秒为采样间隔跨度，含人工断开时间。最后采样 3611 次提交。runuser 2785939 / mpv 2785943 报 libvdpau_rockchip.so 缺失，未确认播放器解码后端，播放自然结束返回 0。HDMI 继续传桌面，核对身份后 kill -INT 1319076，caller_stop 退出 0。恢复 lightdm，Xorg 1327324 持有 master，2160p30，计时器撤销。

约 144 秒采集 8658，V4L2 序号跳变 0，边丢弃 3637（60 Hz 输入与 30 Hz 显示），未逐帧验证选帧。574 次 CPU 采样，平均单核 10.89%，峰值 48%，RSS 首尾及峰值 19636224 B。图负载峰值 14467584 B，13688 次预留与释放相等，队列峰值 2，工作线程错误 0，4 个停顿区间均在等待拔插期间。纯视频无 A/V 漂移。本次仅确认单路显示及一次物理恢复，不覆盖网络并行、外测延迟或完整矩阵。

## 2026-12-23 分支装配回归及新指定源

按用户指定，以发流或播放主机区分，均单次读取，不循环。ffprobe 实测如下。

- .229 /home/tang/Video_weapon_skin_lingxi.mp4，H.264 2560×1440p30 11034068 bps，双声道 MP3 44100 Hz，13.192 秒，SHA256 8f05a2d06306f129d0532f730e43aab15aee94443b683948fc54c0bfaa0f14b9。
- .174 /home/tang/Video_weapon_skin_shuishan.mp4，H.264 2560×1440p60 8111248 bps，双声道 AAC 44100 Hz，15.717 秒，SHA256 8c6487d7dc5b145ffff637b3f9b083b23e30865afdc16f70ba8803b1076e3316。

7bec9c2a 从本地同步至 .229 /home/tang/MediaTranscode，使用 /home/tang/ffmpeg-rkmpp-bfe755c0，复用 out/build/rk-release 重编 media_transcode_realtime_video_cli 验证提取显示分支，退出 0。参考 [GStreamer tee](https://gstreamer.freedesktop.org/documentation/coreelements/tee.html) 的分支隔离，呈现端复用独立工作线程与规划的有界 DropOldest 帧边，允许已消费格式的上游只交付帧。网络分支并行尚未实测。

```bash
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-direct --input-type hdmi --input /dev/video11 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
runuser -u firefly -- env DISPLAY=:0 mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --no-audio /home/tang/Video_weapon_skin_shuishan.mp4
```

.174 runuser 2830340 / mpv 2830344 报 libvdpau_rockchip.so 缺失，播放自然退出 0。.229 以 150 秒恢复定时器保护，停 lightdm 后 CLI 1363078 接收 HDMI IN 1080p60，NV12 直显 2160p30，无编码、码率、RC 和音频漂移。含桌面共采集 2806，序号无跳变，最后采样提交 1388，丢弃 1402，停顿和工作线程错误均 0。平均单核 11.51%，RSS 始终 19320832 B，图负载峰值 14467584 B，4289 次预留全部释放。播放结束后 HDMI 仍有信号，kill -INT 1363078，caller_stop 退出 0。已恢复 lightdm，Xorg 1365701 取得 master，撤销定时器。本轮未取得现场画面确认，仅作运行回归。

## 2026-12-23 HDMI IN 1080p60 → HDMI-A-1 离线启动，无编码、码率和 RC

a7cbc5b5 从本地同步至 .229 /home/tang/MediaTranscode，沿用 /home/tang/ffmpeg-rkmpp-bfe755c0，在 out/build/rk-release 重编 media_transcode_realtime_video_cli 验证显示分支持帧规划，退出 0。

```bash
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-direct --input-type hdmi --input /dev/video11 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-1
runuser -u firefly -- env DISPLAY=:0 mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --no-audio /home/tang/Video_weapon_skin_shuishan.mp4
```

.229 PID 1376411 在断开状态启动，40 秒后仍 waiting_device=1、提交 0，跨过默认首帧超时 30 秒。fd 17 指向 HDMI-A-1，/proc/locks 显示其独占 FLOCK，Xorg 1365701 保持 master。.174 runuser 2849977 / mpv 2849991 报 libvdpau_rockchip.so 缺失，单次播放退出 0。HDMI 仍传桌面，kill -INT 1376411 后 caller_stop 退出 0，锁释放。采集 2391，序号跳变、边丢弃、工作线程错误均 0，等待期计入 7 个停顿区间，平均单核 9.46%，RSS 19443712 B 不变，图负载峰值 8246784 B，7030 次预留全部释放。纯视频无 A/V 漂移。未接屏，无实际显示规格，仅验证离线等待。

## 2026-12-23 RTP H.264 2560×1440p30 → TS/RTP HEVC 2560×1440p30 CBR 12000 kbps 源预检回归

e0e7cb58 从本地同步至 .229 /home/tang/MediaTranscode，沿用 /home/tang/ffmpeg-rkmpp-bfe755c0，在 out/build/rk-release 重编 media_transcode_realtime_video_cli，退出 0。将独立 RTP 的连续接收、观测节奏、信令及流参数整理与输出 URL、编码规划分开，仍在规划期间持有原预检会话。

```text
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-e0e7-vlc.log rtp://@:62020
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --output-layout mpegts --output-transport rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --video-rtp-url rtp://127.0.0.1:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/hdmi-e0e7.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 30 --gop 60 --no-audio
/home/tang/ffmpeg-rkmpp-bfe755c0/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_lingxi.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61884?rtcpport=61885&pkt_size=1200'
```

VLC 15820 监听 UDP 62020，CLI 1401066 监听 127.0.0.1:61884 后 FFmpeg 1401077 单次发出 395 帧并退出 0。RKMPP 硬件候选 h264_rkmpp → scale_rkrga → hevc_rkmpp。VLC 日志收到首帧，HEVC Main 2560×1440，表面尺寸 2560×1536，关闭时另有 SetThumbNailClip failed: 0x800706F4。无逐帧画面证据。实时输入结束后继续等待，核对身份后 kill -INT 1401066，caller_stop 退出 0，关闭 VLC。含源停后等待期平均单核 12.32%，峰值 55.03%，RSS 27815936 → 32018432 B，队列峰值 44，停顿区间 8，工作线程错误及边丢弃 0，8190 次预留全部释放。保留 mpp_platform: client 12 driver is not ready! 与 mpp_buffer_service_deinit cleaning misc group。纯视频无 A/V 漂移。本轮没有接 HDMI 输出，不计入并行矩阵。

## 2026-12-23 原始 RTP 解码首帧诊断

5d99d515 提取共享解码器准备与资源预留，ba527cae 增加 RTP 直显源探测。两次均从本地同步至 .229 /home/tang/MediaTranscode，使用 /home/tang/ffmpeg-rkmpp-bfe755c0 在 out/build/rk-release 重编 media_transcode_realtime_video_cli，退出 0，仍有 AVCodec::pix_fmts 弃用警告。临时 C++ 探针从标准输入编译，仅调用 MediaRtpPresentationSource::prepare，视频 H.264 PT96 时钟 90000，打开 30000 ms、读取 2000 ms、分析 5000000 µs、探测 5000000 B，未运行完整 DAG、显示或 VLC。

```bash
/home/tang/MediaTranscode/out/build/rk-release/hdmi-probe-ba527cae
/home/tang/ffmpeg-rkmpp-bfe755c0/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_lingxi.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61884?rtcpport=61885&pkt_size=1200'
```

.229 探针 1429477 监听 127.0.0.1:61884，采样单核 1%，RSS 12244 KiB。InvalidArgument: Source planning requires matching dimensions, cadence and authoritative SAR，退出 1。FFmpeg 1429517 单次 395 帧，退出 0。ffprobe 对 lingxi 报 SAR/DAR=N/A，trace_headers 证实 aspect_ratio_info_present_flag=0，保留原始失败。纯视频无漂移。

### .174 → .229 跨机原始 RTP 首帧

```bash
/home/tang/MediaTranscode/out/build/rk-release/hdmi-probe-shuishan
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
```

同一临时诊断入口改为监听 192.168.130.229:61884。探针 1435356 启动采样单核 1%、RSS 12440 KiB，h264_rkmpp 实际打开，drm_prime，内部帧池，时基 1/90000。末次探测检查 804 个数据报，送入 5 个访问单元后取得 2560×1440 硬件帧，退出 0。计划隔离滤镜 scale_rkrga=w=2560:h=1440:format=nv12:async_depth=0，未执行滤镜和扫描输出。观察到多次解码器重开，需检查首帧准备成本。保留 client 12 driver is not ready! 警告。FFmpeg 2925183 发出 943 帧，退出 0。无持续内存、音视频同步及画面证据，不作完整验收。.229 原始码流按要求不补写 SAR。

## 2026-12-23 .229 切换到 qilin

后续 .229 使用 /home/tang/Video_weapon_skin_qilin.mp4，.174 继续使用 shuishan。lingxi 仅保留历史记录。qilin 的 SHA256 为 6302de76989f283e0dcd2317635ba942c8273f6539f193ab8e6b232df04515b2，H.264 2560×1440p30 8085874 bps，AAC 44100 Hz 双声道，15.433 秒。ffprobe 读到 SAR 1:1，trace_headers 确认 aspect_ratio_info_present_flag=1 和 aspect_ratio_idc=1，无需改写。

```bash
/home/tang/MediaTranscode/out/build/rk-release/hdmi-probe-qilin
/home/tang/ffmpeg-rkmpp-bfe755c0/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_qilin.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61884?rtcpport=61885&pkt_size=1200'
```

ba527cae 同一首帧诊断，.229 探针 1443070 启动采样单核 1%、RSS 12508 KiB，FFmpeg 1443125 发出 463 帧，双方退出 0。末次快照 2469 数据报、4 个访问单元，解出 h264_rkmpp 2560×1440 DRM PRIME。11:40:10.681 首开，11:40:13.836 末次重开，总计打开 171 次，其中重开 170 次。原片前两个关键帧 PTS 0、3.566667 秒。保留 client 12 driver is not ready! 警告。只测首帧，不含运行图、A/V 同步、显示和 VLC。

### qilin 首帧探测重开复测

287b99ec 从本地同步至 .229 /home/tang/MediaTranscode，在 out/build/rk-release 沿用 /home/tang/ffmpeg-rkmpp-bfe755c0 重编 media_transcode_realtime_video_cli 与上述临时探针，退出 0。依据 [FFmpeg 收发状态机](https://ffmpeg.org/doxygen/trunk/group__lavc__encdec.html)，在探测器尚未遇到随机访问点、未进入送包循环时复用原解码器及其额度。已送包的快照仍须重开才能重放。

与上节相同两条命令。探针 1452523、FFmpeg 1452585 均退出 0，发出 463 帧。末次快照检查 2504 数据报，提交 5 个访问单元，h264_rkmpp 解出 2560×1440 DRM PRIME。11:42:50.185 首开，11:42:53.307 和 11:42:53.381 重开，重开次数从 170 降为 2。首开到末次重开的时间仍约 3.2 秒。准备期 ps 单核采样 1.5%、18.6%、29.7%、35.2%，RSS 12420 → 20784 KiB，需进一步分析重复扫描快照开销，不能据此推断持续运行内存。保留 client 12 driver is not ready! 警告。纯视频无 A/V 漂移，仅验证准备阶段。

## 2026-12-23 RTP H.264 1440p30 → RKMPP → RGA NV12 1440p 预检交接

84cc5ff8 提取共享滤镜，6f927017 接入独立帧池验证和重放准备，从本地同步至 .229 /home/tang/MediaTranscode，沿用 /home/tang/ffmpeg-rkmpp-bfe755c0 在 out/build/rk-release 重编 media_transcode_realtime_video_cli，退出 0。

```bash
/home/tang/MediaTranscode/out/build/rk-release/hdmi-probe-qilin
/home/tang/ffmpeg-rkmpp-bfe755c0/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_qilin.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61884?rtcpport=61885&pkt_size=1200'
```

临时诊断在 prepare 后取出封存输入并检查有效性。探针 1466771 和 FFmpeg 1466781 均退出 0，发送 463 帧。实际执行 scale_rkrga=w=2560:h=1440:format=nv12:async_depth=0，输出与解码池分离，单帧分配读数 8908800 B，仅为观测值。解码器非空，封存输入有效。重开 4 次，包含最终重放准备。准备阶段单核采样 1%、26%、37.6%、43.5%，RSS 12208 → 20088 KiB。保留 client 12 driver is not ready!，探针销毁未启动的 RTP/RTCP 适配器时记录 aborted，receive_calls=0。未执行运行图、显示或 VLC，不计入矩阵，纯视频无 A/V 漂移。

### 2026-12-23 .174 RTP H.264 1440p60 → .229 RGA NV12 1440p 接收绑定

2e6eb547 从本地同步至 .229 /home/tang/MediaTranscode，沿用 /home/tang/ffmpeg-rkmpp-bfe755c0 在 out/build/rk-release 重编 media_transcode_realtime_video_cli 验证已封存接收通道与输入节点绑定，退出 0。

```bash
/home/tang/MediaTranscode/out/build/rk-release/hdmi-probe-shuishan
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
```

探针 1478398 监听 192.168.130.229:61884，启动采样单核 2%、RSS 12272 KiB。FFmpeg 2987078 单次发送 943 帧，双方退出 0。h264_rkmpp 与 scale_rkrga 实际输出 2560×1440 NV12，观测单帧 8908800 B，重开 3 次，解码器、输入与接收通道绑定均有效。5,000,000 B 探测参数对应的预留上限为 1,015,116,486 B，含数据报描述符、分配头和接收工作区，不能视为 RSS。保留 client 12 driver is not ready! 及销毁未启动接收适配器时的 aborted 记录。无持续内存趋势和 A/V 漂移证据，未启动运行图、显示或 VLC。

### 2026-12-23 qilin 原码流与直显滤镜时序复核

.229 从本地分支同步到 /home/tang/MediaTranscode，基础库 /home/tang/ffmpeg-rkmpp-bfe755c0，产物 out/build/rk-release/media_transcode_realtime_video_cli。11434131 重编包输入与关键帧门控成功。98687ecb 增量漏编 b393ae32 的构建器，强制重编发现 addSourceCopy 缺作用域限定。274538a1 修正后重编退出 0，nm 确认目标文件包含新定义。

```bash
/home/tang/MediaTranscode/out/build/rk-release/hdmi-probe-qilin
/home/tang/ffmpeg-rkmpp-bfe755c0/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_qilin.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61884?rtcpport=61885&pkt_size=1200'
```

探针 1513798 绑定后 FFmpeg 1513982 单次发出 463 帧，15.43 秒，双方退出 0。未补写 SAR。源帧时序契约有效，SAR 1:1，30 fps，h264_rkmpp → scale_rkrga 同步输出 2560×1440 NV12，实测单表面 8908800 B，预留 1015116486 B。启动采样 CPU 0.0%，RSS 12164 KiB。仍见 client 12 driver is not ready! 和未启动的 RTP/RTCP 适配器销毁时 aborted。仅验证准备阶段，无持续内存、音视频漂移或 HDMI 出画验收结论。

### 2026-12-23 shuishan 跨机 RTP 直显输入段建图

.229 将本地 98c22572、1f9ad222 和 58a60790 同步到 /home/tang/MediaTranscode，使用 /home/tang/ffmpeg-rkmpp-bfe755c0 在 out/build/rk-release 先后重编 media_transcode_realtime_video_cli，验证接收队列、源段和隔离帧契约，两次退出 0。

```bash
# .229
/home/tang/MediaTranscode/out/build/rk-release/hdmi-probe-shuishan
# .174
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
```

.229 探针 1530704 绑定后 .174 FFmpeg 3063624 发送 943 帧、15.70 秒，双方退出 0。启动采样 CPU 2.0%、RSS 12360 KiB。封存 843 个数据报，生产构建器 appendRtpSource 建立 5 节点，关键帧门控启用，单次发布上限 1 个访问单元，解码节点 3、隔离节点 5。源为 H.264 2560×1440 60 fps SAR 1:1，h264_rkmpp 与 scale_rkrga 首帧 NV12 表面 8908800 B。仍见 client 12 driver is not ready! 和未启动适配器销毁时 aborted。未运行图、未观察屏幕或持续内存，无音频漂移数据，不能按整链通过。

### 2026-12-23 shuishan RTP → HDMI OUT 首次运行，源停后误报失败

本地 72e0cadf 至 da90ca97 同步至 .229 /home/tang/MediaTranscode，沿用 /home/tang/ffmpeg-rkmpp-bfe755c0 和 out/build/rk-release，重编 media_transcode_realtime_video_cli 验证硬件内存计量成功。a1f87486 至 3c3d2b7c 接通运行图后联编发现准备控制声明顺序和 VideoFilterNode.h 缺前置声明，e01fd9cb 修正后重编退出 0。

```bash
# .229
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
# .174
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
```

CLI 1562189 绑定后 FFmpeg 3108180 单次发送 943 帧，15.70 秒退出 0。H.264 2560×1440p60 → RKMPP → RGA NV12 → Samsung 3840×2160p30，直显无编码 RC。DRM 读回 NV12，完成 453 次提交，边 6 丢弃 490 帧，不能据此判定网络零丢包。107 次采样含断流等待，单核 CPU 均值 14.63%、峰值 29.95%，工作集初值及峰值 26165248 B。图内高水位 150265167 B、13 对象，压力失败与 workerErrors 均 0。纯视频无 A/V 漂移。保留 client 12 driver is not ready!。源停后超过进度窗口报 HardwareUnavailable: no completed display commit within the run policy，CLI 退出 1，清理时 11326 次预留与释放相等。未做热插拔或目视验收。LightDM 恢复，Xorg 1565122 持有 DRM master，3840×2160p30。

### 2026-12-23 RTP 断流与新 SSRC 恢复复测

本地 7d75cffc 同步至 .229 /home/tang/MediaTranscode，沿用 /home/tang/ffmpeg-rkmpp-bfe755c0 和 out/build/rk-release，重编 media_transcode_realtime_video_cli 验证实时恢复判定，退出 0。沿用已有网络输出等待状态，参考 [GStreamer udpsrc](https://gstreamer.freedesktop.org/documentation/udp/udpsrc.html) 的超时消息和 [RFC 3550 §6.3.4](https://www.rfc-editor.org/rfc/rfc3550.html#section-6.3.4) 的成员离开语义。

```bash
# .229
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
# .174
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
```

CLI 1582199 仅启动一次。.174 按上述 FFmpeg 命令独立执行两次，3126795、3130196 各 943 帧、15.70 秒、退出 0。H.264 2560×1440p60 → RKMPP → RGA NV12 → Samsung 3840×2160p30，无重新编码和音频。首轮 452 次提交、边 6 丢 491 帧，12:19:43.971 进入 waiting_for_input。第二次 SSRC 从 4250351046 变为 4042782577，12:19:57.288 新时钟证据、57.778 完整关键帧、58.018 media_resumed。累计 910 次提交、边 6 丢 946 帧。差额 30 帧与关键帧等待窗口相符，未逐帧定位。12:20:25.106 再次等待输入。核对进程后 kill -INT 1582199，caller_stop 退出 0，非自然结束。LightDM 恢复，Xorg 1587420 为 DRM master，3840×2160p30。

319 个采样含断流，单核均值 10.39%、峰值 33.68%，工作集 26263552 → 26374144 B，峰值 26374144 B。图内 150265167 B、13 对象高水位，24189 次预留全部释放，workerErrors、压力失败均 0。仍见 client 12 driver is not ready!。未覆盖目视、物理热插拔、持续长测或 Windows，未判定整链验收通过。

### 2026-12-23 shuishan 新 SSRC 后的 30 帧差额

本地 5dc1cae8 同步至 .229 /home/tang/MediaTranscode，沿用 /home/tang/ffmpeg-rkmpp-bfe755c0 与 out/build/rk-release 重编 media_transcode_realtime_video_cli，验证接收阶段计数，退出 0。按 [RFC 6184 §5.1](https://www.rfc-editor.org/rfc/rfc6184.html#section-5.1) 区分 marker 和完整访问单元，保留 [GStreamer rtph264depay 等待关键帧](https://gstreamer.freedesktop.org/documentation/rtp/rtph264depay.html) 的恢复语义。

```bash
# .229
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
# .174
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
```

.174 执行 `/usr/bin/ffprobe -v error -select_streams v:0 -show_entries packet=pts_time,flags -of csv=p=0 /home/tang/Video_weapon_skin_shuishan.mp4 | grep K | head -5`，前五个关键帧 PTS 为 0、0.5、1、1.5、2 秒。CLI 1598635 绑定后 FFmpeg 3149854、3153246 分两次发送各 943 帧，均退出 0。原始 H.264 2560×1440p60 → RKMPP → RGA NV12 → Samsung 3840×2160p30，无编码 RC 和音频。第一段 453 次提交、490 帧显示队列丢弃。12:24:29.467 等待输入，12:24:43.644 收到完整关键帧，43.766 恢复。累计 clock_wait_packets=0、markers_without_unit=1、keyframe_wait_units=29、admitted_units=1856。1856 = 911 次提交 + 边 6 丢弃 945 帧。差额与 MediaRtpAccessUnitContinuity 对首个未证实时间戳的隔离及后续关键帧等待吻合，marker 计数不证明网络零丢包。

267 个采样含等待，单核均值 12.04%、峰值 33.86%，工作集初值和峰值均 25600000 B。图内高水位 150265167 B、13 个对象，22997 次预留与释放相等，workerErrors、压力失败均 0。仍见 client 12 driver is not ready!。核对进程后 kill -INT 1598635，caller_stop 退出 0，非自然结束。LightDM 已恢复，Xorg 1603282 持有 DRM master。未覆盖目视、物理拔插或 Windows，非整链验收。

### 2026-12-23 矩阵 7 初测，RTP H.264 1440p60 → HDMI 4K30 + TS/RTP HEVC 1440p60 CBR 12000 kbps

本地 b1fec766、b66be706 至 d59902ff、08591fc8 至 44c24d9f、3babc2b5 分次同步至 .229 /home/tang/MediaTranscode。沿用 /home/tang/ffmpeg-rkmpp-bfe755c0 和 out/build/rk-release 重编 media_transcode_realtime_video_cli，分别验证显示引用、图拆分、并行入口及提交采样，均退出 0。参考 [GStreamer tee](https://gstreamer.freedesktop.org/documentation/coreelements/tee.html) 的独立分支队列，在源隔离节点后单独排队显示。扫描帧不占用编码器输入池。

```bash
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-parallel-vlc.log rtp://@:62020
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --output-layout mpegts --output-transport rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/hdmi-parallel.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
```

VLC 30000 绑定 62020，CLI 1643236 绑定 61884，FFmpeg 3202959 单次 943 帧退出 0。h264_rkmpp → scale_rkrga → hevc_rkmpp，编码器 60/1、CBR 12000000 bps。共享源节点 10 到显示节点 12 的边 16 丢弃 485 帧，DRM 3840×2160p30 NV12、提交 458 次。输入准入 943，未成帧标记与等待关键帧计数均 0。图编码包推入/弹出均 3600，非网络收包数。VLC Received first picture，HEVC Main 2560×1440 SAR 1:1，解码表面 2560×1536 警告，关闭时 SetThumbNailClip failed: 0x800706F4，窗口关闭退出 0。

119 次采样含等待，单核均值 34.26%、峰值 78.26%，工作集 27004928 → 30535680 B，图高水位 155975641 B、28 对象，workerErrors、压力失败均 0。源停进入 waiting_for_input，核对后 kill -INT 1643236，caller_stop 退出 0，19191 次预留全部释放。保留 client 12 driver is not ready!、mpp_buffer_service_deinit cleaning misc group。LightDM 恢复，Xorg 1645887 为 DRM master。纯视频无 A/V 漂移，未做拔插、持续画面与链路丢包验收。

### 2026-12-23 矩阵 6 补充场景，RTP H.264 1440p60 → 离线 HDMI + TS/RTP H.264 1440p60 CBR 12000 kbps

沿用 3babc2b5 产物。HDMI-A-1 始终 disconnected，三星屏连接 HDMI-A-2，桌面保持运行。

```bash
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-parallel-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=hdmi-parallel-offline- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62020
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --output-layout mpegts --output-transport rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/hdmi-parallel.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-1
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
```

VLC 29972 监听 62020，CLI 1655569 监听 61884，FFmpeg 3220532 单次发出 943 帧后退出 0。h264_rkmpp → scale_rkrga → h264_rkmpp，输入准入 943，显示等待、提交 0，图内编码包推入/弹出均 3628，队列丢弃、工作线程错误、资源压力失败均 0。156 次采样含等待，单核均值 25.12%、峰值 72.34%，工作集 26902528 → 30724096 B，图内高水位 155938758 B、22 对象。源停进入 waiting_for_input，核对后 kill -INT 1655569，caller_stop 退出 0，19140 次预留全部释放。保留 client 12 driver is not ready! 和 mpp_buffer_service_deinit cleaning misc group。无音频漂移。

VLC 收到首帧，2560×1440 SAR 1:1。接收端 scene 的 7 张 384×216 缩略图序号为 1、181、361、541、721、901、1081。前六张中人物位置、动作及特效有变化。清理复核时发现的 1081 与 901 画面近似，序号已超过源帧数，不能当作独立解码帧数或源帧号。D3D11VA 提示 not enough decoding slices in the texture (6/24)，首帧后报告 5 次迟到（81、64、48、31、14 ms）。关闭时 orphaned video window、SetThumbNailClip failed: 0x800706F4，退出 0。不能据此认定持续流畅或网络零丢包。未进行在线显示和拔插，不计整链通过。

### 2026-12-23 矩阵 60 首次建图失败，HDMI IN 1080p60 → HDMI OUT + TS/RTP H.264 1080p60 CBR 12000 kbps

```bash
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-parallel-vlc.log rtp://@:62020
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/hdmi-parallel.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
# 未到达播放步骤
```

沿用 3babc2b5 产物。v4l2-ctl -d /dev/video11 --query-dv-timings 确认 1920×1080p60。VLC 26960 绑定 62020，CLI 1673903 选择 h264_rkmpp 编码，报 Unsupported: Display requires a shared hardware video source，退出 1。硬件采集直接供帧，没有解码器输出描述，现有并行规划错误要求解码器。保留 client 12 driver is not ready!、selected_chain backend=unknown zero_copy=false。未启动 mpv 或运行图，无运行期 CPU、RSS、A/V 或出画证据。VLC 关闭退出 0，已恢复 LightDM，Xorg 1674607 为 DRM master。

### 2026-12-23 矩阵 60 复测，HDMI IN 1080p60 → HDMI OUT 4K30 + TS/RTP H.264 1080p60 CBR 12000 kbps，网络失败

本地 444fef98 同步至 .229 /home/tang/MediaTranscode，沿用 /home/tang/ffmpeg-rkmpp-bfe755c0 和 out/build/rk-release 重编 media_transcode_realtime_video_cli 验证硬件采集直接供帧，退出 0。参考 [tee](https://gstreamer.freedesktop.org/documentation/coreelements/tee.html) 与 [kmssink](https://gstreamer.freedesktop.org/documentation/kms/index.html) 的独立队列和硬件表面输入。

```bash
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-parallel-vlc.log rtp://@:62020
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/hdmi-parallel.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
runuser -u firefly -- env DISPLAY=:0 mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --no-audio /home/tang/Video_weapon_skin_shuishan.mp4
```

VLC 31804、CLI 1685809、.174 runuser 3254412 / mpv 3254416。mpv 提示 libvdpau_rockchip.so 缺失，退出 0。图已启动。h264_rkmpp 接受 drm_prime、CBR 12000000 bps、60/1、GOP 120，planner 日志 backend=unknown zero_copy=false。网络分支在 mpv 播放前即因桌面采集关键帧失败，原始错误 TS accepted-work admission check exceeds original deadline stage=unmaterialized_PES generation=1 stream=video canonical_sequence=121 random_access=1 encoded_bytes=715692 framed_bytes=715796 carries_dts=0 release_ns=2370768137 deadline_ns=2470768137 minimum_ts_bytes=731508 minimum_media_datagrams=556 minimum_media_service_ns=120599680 transport_window_ns=100000000。输出 1 failed → retired，初始 120 AU 已发 1560 数据报。VLC 收到 1920×1080 首帧，告警 decoding slices 6/24、迟到 81/64/47/31/14 ms、orphaned video window、SetThumbNailClip failed: 0x800706F4，退出 0。

网络退出后 HDMI 仍推进至 1478 次提交，DRM NV12 3840×2160p30。采集 2986 帧，序号跳变 0，边 10 丢弃 1492。198 次采样含网络退出期，单核均值 13.85%、峰值 47.83%，工作集 26075136 → 29429760 B，workerErrors=1，6369 次预留全部释放。保留 client 12 driver is not ready! 和 mpp_buffer_service_deinit cleaning misc group。纯视频无 A/V 漂移。mpv 停止后仍有桌面信号，核对后 kill -INT 1685809，caller_stop 退出 0 不代表网络通过。LightDM 恢复，Xorg 1688783 为 DRM master，未拔插。

### 2026-12-23 采集活动复测（#60 仍失败）

本地 ab527ad1 同步至 .229 /home/tang/MediaTranscode，因修正采集活动记录在 out/build/rk-release 重编 media_transcode_realtime_video_cli，依赖 /home/tang/ffmpeg-rkmpp-bfe755c0。
```bash
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-parallel-vlc.log rtp://@:62020
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/hdmi-parallel.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
runuser -u firefly -- env DISPLAY=:0 mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --no-audio /home/tang/Video_weapon_skin_shuishan.mp4
```

VLC 30000 收到首图，迟到 5 次（10–77 ms），D3D11VA 切片警告，关闭时 orphaned window 和 SetThumbNailClip 0x800706F4，退出 0。CLI 1707857 在 .174 runuser 3283877 / mpv 3283881 播放前已于第 121 帧失败，TS accepted-work admission check exceeds original deadline，715670 B，最少 731508 B / 556 包 / 120599680 ns 超过 100 ms。mpv 缺 libvdpau_rockchip.so，退出 0。采集 1951 帧无序号中断，131 次到达时间从 1189980056221724 到 1190012456162813 ns 无回退，未报 realtime_recovery。4K30 NV12 至少提交 967 次，边 10 丢 974。单核平均 13.85%，工作集 25911296→29368320 B，无音频。MPP client 12 driver is not ready 和 cleaning misc group 仍见。HDMI 信号持续，SIGINT caller_stop 0，LightDM 与 Xorg master 已恢复。

### 2026-12-23 #60 先播影片再采集（失败）

沿用上节全部命令，顺序 VLC 27016 → runuser 3293894 / mpv 3293898 → CLI 1715130。两机各自时钟 .174 12:53:05–21，.229 12:53:10 开始，12:53:24.993 第 841 帧 TS accepted-work admission check exceeds original deadline，1047955 B，最少 1071036 B / 814 包 / 176575360 ns。未验证跨机时钟偏差，不能精确定位桌面切换帧。VLC 首图可见于日志，迟到 5 次（14–81 ms），其他警告及退出同上。1126 帧无采集序号中断，76 次到达时间无回退，未报等待，HDMI 至少提交 553 次，边 10 丢 561。平均单核 37.38%，工作集 25939968→29753344 B，无音频。SIGINT caller_stop 0，Xorg 已恢复。

### 2026-12-23 #61 HEVC 并行输出（失败）

```bash
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-parallel-vlc.log rtp://@:62020
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/hdmi-parallel.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
runuser -u firefly -- env DISPLAY=:0 mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --no-audio /home/tang/Video_weapon_skin_shuishan.mp4
```

启动顺序 VLC 29964 → runuser 3301189 / mpv 3301193 → CLI 1720048。第 614 帧 TS accepted-work admission check exceeds original deadline，850935 B，最少 869688 B / 661 包 / 143380480 ns。VLC 收首图，迟到 5 次（12–79 ms），RTP 报丢 73 包、PID 257 连续计数 0x8 而非 0xa，未定位丢包位置。D3D11VA 尺寸和切片警告，关闭时 orphaned window、SetThumbNailClip 0x800706F4。mpv 缺 libvdpau_rockchip.so，mpv、VLC 退出 0。采集 944 帧序号连续，64 次到达时间无回退，未报等待，4K30 NV12 至少提交 462 次，边 10 丢 471。单核平均 35.75%，工作集 25976832→28737536 B，无音频。MPP client 12 driver is not ready 和 cleaning misc group 仍见。SIGINT caller_stop 0，LightDM 与 Xorg 已恢复。

### 2026-12-23 .229 qilin 原码流直显诊断

```bash
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --video-rtp-url rtp://127.0.0.1:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/home/tang/ffmpeg-rkmpp-bfe755c0/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_qilin.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61884?rtcpport=61885&pkt_size=1200'
```

CLI 1723722 监听后 FFmpeg 1724730 发送 463 帧退出 0。H.264 2560×1440p30 8085 kb/s SAR 1:1，未改写、未循环。h264_rkmpp DRM PRIME，12:55:53.807、56.917 两次打开，显示提交 7、15 次时边 6 累计丢 91、116 帧，之后直到 347 次提交保持 116。无运行错误，stalledIntervals=2，单核平均 9.56%，工作集 28078080 B 不变。MPP client 12 driver is not ready。无音频，源结束后 CLI 保持运行，SIGINT caller_stop 0。恢复 Xorg master 4K30。无现场观察和拔插，未计完整通过。

### 2026-12-23 #6 在线诊断，RTP H.264 → HDMI 4K30 与 TS/RTP H.264 2560×1440p60 12 Mbps CBR

```bash
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-parallel-vlc.log rtp://@:62020
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --output-layout mpegts --output-transport rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/hdmi-parallel.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
```

VLC 28900 与 .229 CLI 1732033 先监听，.174 FFmpeg 3320086 单次发送 943 帧退出 0。planner 选择 h264_rkmpp → scale_rkrga → h264_rkmpp，zero_copy=true。NV12 显示首次非零采样提交 7 次，边 16 首次报告丢 32，最终提交 460、丢 483。编码包推入和取出均 3616，不能由此推断接收完整。VLC 记录 1440p 首图，迟到 5 次（11–78 ms），未检出丢包或连续性告警。D3D11VA 切片警告，关闭时 orphaned video window、SetThumbNailClip 0x800706F4，退出 0。MPP client 12 driver is not ready、cleaning misc group 仍见。CLI 单核均值 35.31%，工作集 27389952→30642176 B，errors=0，stalledIntervals=2，无音频。源结束后 12:58:36.634 waiting_for_input，SIGINT caller_stop 0。Xorg master 与 4K30 已恢复。尚缺现场观察与拔插。

### 2026-12-23 #4 RTP H.264 → HDMI 4K30 与 TS/UDP H.264 2560×1440p60 12 Mbps CBR（诊断）

```bash
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-parallel-vlc.log udp://@:62020
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --output-layout mpegts --output-transport udp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output udp://192.168.96.122:62020 --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
```

VLC 29892 与 CLI 1741382 监听后，FFmpeg 3333084 发送 943 帧退出 0。h264_rkmpp → scale_rkrga → h264_rkmpp，zero_copy=true。NV12 提交 459 次，边 16 丢 484，首次报告丢 34。单核平均 32.11%，工作集 26517504→30019584 B，无音频，errors=0，stalledIntervals=3。13:01:16.998 waiting_for_input。编码包入队连续 61 次采样为 3600，SIGINT 后最终入出均 3604，caller_stop 0。MPP client 12 driver is not ready、cleaning misc group。Xorg master 已恢复。

VLC 收 1440p 首图，orphaned video window 前迟到 9 次（8–124 ms），之后 5 次（17765–17823 ms），SetThumbNailClip 0x800706F4，退出 0。尚不能区分发送端排空和接收端积压，需比对线上尾包时间。待目视和拔插。

### 2026-12-23 #4 停源后发送端复核

复用上节全部命令。CLI 启动前在 .229 执行 `/usr/sbin/tcpdump -i eth0 -nn -s 96 -w out/mt-hdmi-restore-1798002169.log.pcap 'udp and dst host 192.168.96.122 and dst port 62020'`，CLI 退出后 SIGINT 停止抓包，tcpdump -nn -x -r 读取 TS 头。

FFmpeg 3343677 发 943 帧退出 0，CLI 1749208 提交 459 次，边 16 丢 484，单核平均 31.81%，工作集 26796032→30048256 B，errors=0，stalledIntervals=3，无音频。13:03:28.439 waiting_for_input，13:03:33.352 后 SIGINT，caller_stop 0，Xorg 已恢复。MPP 警告同上。编码包入队连续 69 次采样 3604，最终入出均 3608。

tcpdump 1749207 抓 18898 包，内核丢 0。出口 13:03:01.124144–33.435077，最大间隔 84.218 ms。从 13:03:17 起全部 528 个 UDP 载荷均为单个 188 B TS 包，PID 0、256 各 165 包，PID 257 为 198 个仅适配字段且携带 PCR 的包（b7 10），无视频负载。可见最终计数增加不能直接解释为停机时发送旧视频。VLC 18236 收到 1440p 首图，迟到 5 次（10–77 ms），D3D11VA 切片、orphaned video window 和 SetThumbNailClip 0x800706F4，退出 0。本次先停止 CLI 后关闭 VLC，未复现上轮长迟到，不能倒推上轮根因。

### 2026-12-23 #5 RTP H.264 → HDMI 4K30 与 TS/UDP HEVC 2560×1440p60 12 Mbps CBR（诊断）

```bash
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-parallel-vlc.log udp://@:62020
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --output-layout mpegts --output-transport udp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output udp://192.168.96.122:62020 --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
```

VLC 36416 和 CLI 1760098 监听后 FFmpeg 3359466 发 943 帧退出 0。h264_rkmpp → scale_rkrga → hevc_rkmpp，zero_copy=true。NV12 提交 459 次，边 16 丢 484，编码包入出各 3608。单核平均 33.42%，工作集 26841088→30105600 B，errors=0，stalledIntervals=2，无音频。13:06:41.744 waiting_for_input，SIGINT caller_stop 0。MPP client 12 driver is not ready、cleaning misc group。已恢复 Xorg master。VLC 识别 HEVC Main、1440p 首图，迟到 5 次（14–81 ms），D3D11VA 尺寸及切片警告，关闭时 orphaned video window、SetThumbNailClip 0x800706F4，退出 0。待目视与拔插。

### 2026-12-23 #2 RTP H.264 → HDMI 4K30 与裸 RTP H.264 2560×1440p60 12 Mbps CBR（断流恢复诊断）

```bash
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-fast-vlc.log file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-parallel.sdp
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --output-layout separate --output-transport rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/hdmi-parallel.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
```

CLI 1767908 启动后 FFmpeg 3370009 单发 943 帧退出 0，HDMI 提交 458，边 16 丢 485。复制板端 SDP 至上述路径并核对 SHA-256 一致。VLC 首次 31608 去掉 --no-media-library，用 D:/ 开头的路径及 hdmi-parallel-vlc.log，playlist is empty，关闭退出 0。35992 用同路径加 --no-media-library 和 hdmi-raw-vlc.log，未见绑定，进程消失且空日志，退出码未知。29848 改用文件 URI 和 hdmi-uri-vlc.log，live555 报 no data received in 10s, aborting，关闭退出 0。三次均未发第二路流。

按上方 VLC 命令确认 34156 已绑定 62020 后 FFmpeg 3385239 单发 943 帧退出 0。SSRC 2508600358 → 1531979848，13:11:30.830 complete_keyframe_received，13:11:31.047 media_resumed。两次总计 1886 帧，markers_without_unit=1、keyframe_wait_units=29、admitted_units=1856，对应提交 916 和边 16 丢 940。h264_rkmpp → scale_rkrga → h264_rkmpp，zero_copy=true。单核均值 8.60%（含长等待），工作集 26947584→30945280 B，编码包入出各 5442，errors=0，stalledIntervals=35，无音频。MPP client 12 driver is not ready、cleaning misc group。SIGINT caller_stop 0，Xorg master 已恢复。VLC 收到 1440p 首图，buffer deadlock prevented、D3D11VA 切片警告、8 次迟到（8–871 ms）和 SetThumbNailClip 0x800706F4，退出 0。待目视及拔插。

### 2026-12-23 #3 RTP H.264 → HDMI 4K30 与裸 RTP HEVC 2560×1440p60 12 Mbps CBR（恢复诊断）

```bash
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-fast-vlc.log file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-parallel.sdp
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --output-layout separate --output-transport rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/hdmi-parallel.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
```

CLI 1786287 监听，FFmpeg 3396482 单发后复制 CLI 的 H265/90000 PT 96 SDP，板端和本机散列一致。VLC 17816 绑定后 FFmpeg 3401723 再发，两次均 943 帧退出 0。SSRC 4180884404 → 119610809。13:14:16.600 waiting_for_input，13:14:51.847 complete_keyframe_received，13:14:52.044 media_resumed。markers_without_unit=1、keyframe_wait_units=29、admitted_units=1856，提交 458→916，边 16 丢 485→940。h264_rkmpp → scale_rkrga → hevc_rkmpp，zero_copy=true。单核平均 20.27%（含等待），工作集 26898432→30838784 B，编码包入出各 5442，errors=0，stalledIntervals=10，无音频。MPP client 12 driver is not ready、cleaning misc group。SIGINT caller_stop 0，已恢复 Xorg master。VLC 识别 H265 1440p，未见 Received first picture，buffer deadlock prevented、D3D11VA 尺寸和切片警告、7 次迟到（9–80 ms）及 SetThumbNailClip 0x800706F4，退出 0。未确认实际画面。

### 2026-12-23 #3 抽帧首轮失败

沿用上一节 CLI 和两次 FFmpeg 命令，VLC 使用以下命令。
```bash
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-fast-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=hdmi-hevc3- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-parallel.sdp
```

CLI 1795128，FFmpeg 3409265、3415153 各发 943 帧退出 0。VLC 32268 已绑定，live555 error: no data received in 10s, aborting，未产图，关闭退出 0。13:17:37.575 CLI media_resumed，准入 1856，提交 916，边 16 丢 940，编码包入出各 5439，单核平均 17.07%，工作集 26861568→30801920 B，errors=0，stalledIntervals=12。无音频，MPP 警告同上，SIGINT caller_stop 0，已恢复桌面。

### 2026-12-23 #3 裸 RTP HEVC 1440p60 12 Mbps CBR 接收画面复核

复用上节三条命令，第二次发流与 VLC 启动并行，重新获取当前 CLI 1811281 的 SDP 并核对散列。FFmpeg 3422241、3426209 各 943 帧退出 0。VLC 11936 识别 video/H265，Received first picture。检查 scene 序号 1、181、361、541、721 五张 384×216 缩略图，均可见草地和河岸，人物姿态、蓝色光效和视角有变化。仅证明接收端能解码不同画面，不能证明逐帧连续或 HDMI 现场效果。保留两次 buffer deadlock prevented、D3D11VA 尺寸及切片警告、一次迟到 12 ms 和 SetThumbNailClip 0x800706F4，VLC 退出 0。

13:19:33.005 waiting_for_input，13:19:50.573 media_resumed，准入 1856，提交 458→916，边 16 丢 485→940。编码包入出各 5439，平均单核 23.78%（含等待），工作集 26906624→30568448 B，errors=0，stalledIntervals=7，无音频。MPP 警告同上，SIGINT caller_stop 0，Xorg master 已恢复。待现场目视、拔插。

### 2026-12-23 #8 RTP H.264 → HDMI 与 RTSP Publish H.264 1440p60 12 Mbps CBR 构图失败

```bash
/home/tang/mediamtx-hdmi-v1.22.1/mediamtx /home/tang/mediamtx-hdmi-v1.22.1/hdmi.yml
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --output-layout separate --output-transport rtsp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output rtsp://127.0.0.1:8554/hdmi --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
```

MediaMTX 1823664 监听 8554，CLI 1823689 监听 61884，FFmpeg 3440206 发 15.70 秒退出 0。CLI 选择 RKMPP 后报 realtime video executable graph build failed: Unsupported: Display requires a shared video frame distributor，退出 1。MPP client 12 driver is not ready。采样前已退出，无 CPU、内存、显示提交或音频漂移数据。无发布，未启动 VLC。MediaMTX SIGINT 退出 0，Xorg master 已恢复。

### 2026-12-23 #8 发布后无编码包

本地 ac95ab13 同步至 .229 /home/tang/MediaTranscode，因共享帧规划变更，在 out/build/rk-release 重编 media_transcode_realtime_video_cli，依赖 /home/tang/ffmpeg-rkmpp-bfe755c0。沿用上节命令，追加
```bash
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --rtsp-tcp --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-rtsp-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=hdmi-rtsp8- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtsp://192.168.130.229:8554/hdmi
```
MediaMTX 1834011、CLI 1834047、FFmpeg 3454470、VLC 32996。FFmpeg 退出 0，CLI 解出 943 帧 DRM PRIME，软件帧 0，HDMI 提交 459、边 16 丢 484，编码包为零。13:25:39 发布，13:25:49 i/o timeout，VLC Failed to connect，未产图，关闭退出 0。CLI 自行退出 1，RTSP publication did not write a video key packet before the startup deadline。单核平均 13.97%，工作集 25812992→27889664 B，stalledIntervals=5，无音频。MPP client 12 driver is not ready。MediaMTX SIGINT 0，Xorg master 恢复。

### 2026-12-23 #8 静态共享源验证失败

本地 c0e6e1db 同步至 .229，同上述路径与依赖重编 CLI，分离静态共享帧和动态订阅。复用 #8 MediaMTX、CLI、FFmpeg 命令，PID 1846400、1846434、3471934。CLI 编译图时退出 1，Invalid VideoOnly runtime graph shape: shared source copy differs from its decoder frame contract。采样前退出，无 CPU、内存或 A/V 结果，MPP client 12 driver is not ready，未发布，未开 VLC。FFmpeg 和 MediaMTX 均退出 0，已恢复桌面。

### 2026-12-23 #8 RTP H.264 → HDMI 4K30 与 RTSP H.264 1440p60 12 Mbps CBR 在线复测

本地 91e836b9 同步到 .229 /home/tang/MediaTranscode，因静态共享源连线校验在 out/build/rk-release 重编 media_transcode_realtime_video_cli，依赖 /home/tang/ffmpeg-rkmpp-bfe755c0。沿用 #8 四条命令。MediaMTX 1854602、CLI 1854781、FFmpeg 3483362、VLC 19340。943 帧准入，解码、两级 RGA、编码各 943 DRM PRIME，软件帧 0。提交 461，边 15 丢 482，编码包入出各 943。平均单核 26.11%，工作集 25726976→29089792 B，errors=0，stalledIntervals=1，无音频。13:31:39 MediaMTX 确认 TCP 读 H264，提示 RTP 1472 > 1452 重新分包。VLC 抽帧 1、181 可辨认人物动作和光效变化，buffer deadlock prevented 两次、切片警告、orphaned video window、SetThumbNailClip 0x800706F4。MPP client 12 driver is not ready、cleaning misc group。FFmpeg 自然结束，CLI SIGINT caller_stop，关闭 VLC、MediaMTX，均退出 0，恢复 Xorg master。待现场目视和拔插。

### 2026-12-23 #9 RTP H.264 → HDMI 4K30 与 RTSP HEVC 1440p60 12 Mbps CBR 在线复测

沿用 #8 四条命令，仅将 --video-codec h264 改为 --video-codec hevc。MediaMTX 1860506、CLI 1860651、FFmpeg 3491376、VLC 29440。943 帧准入，解码、两级 RGA、编码各 943 DRM PRIME，软件帧 0。提交 459，边 15 丢 484，编码包入出各 943。平均单核 26.64%，工作集 25427968→28909568 B，errors=0，stalledIntervals=1，无音频。13:33:18 MediaMTX 确认 TCP 读 H265，提示 RTP 1472 > 1452 重新分包。VLC 两张抽帧人物姿态和光效变化，buffer deadlock prevented 两次、尺寸和切片警告、orphaned video window、SetThumbNailClip 0x800706F4。MPP client 12 driver is not ready、cleaning misc group。FFmpeg 自然结束，CLI SIGINT caller_stop，关闭 VLC、MediaMTX，均退出 0，恢复 Xorg master。待现场目视和拔插。

### 2026-12-23 #62 HDMI IN 1080p60 → HDMI 4K30 与 RTSP H.264 1080p60 12 Mbps CBR（诊断）

```bash
/home/tang/mediamtx-hdmi-v1.22.1/mediamtx /home/tang/mediamtx-hdmi-v1.22.1/hdmi.yml
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --progress-timeout-ms 12000 --output rtsp://127.0.0.1:8554/hdmi --video-codec h264 --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --rtsp-tcp --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-rtsp-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=hdmi-rtsp8- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtsp://192.168.130.229:8554/hdmi
runuser -u firefly -- env DISPLAY=:0 mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --no-audio /home/tang/Video_weapon_skin_shuishan.mp4
```

91e836b9。MediaMTX 1868040，CLI 1868349，VLC 20708，.174 runuser 3504214 / mpv 3504218。V4L2 采集 3420 帧序号连续，编码 DRM PRIME 3419、软件帧 0，planner zero_copy=false，编码包入出各 3419。显示提交至少 1705，边 9 丢 1708，单核均值 22.40%，工作集 24670208→27656192 B，errors=0，stalledIntervals=0，无音频。MediaMTX 提示 1472 > 1452 重新分包，播放前 13:35:29、33 报 reader is too slow，分别丢弃 66、78 frames（服务器口径）。VLC 共抽 12 张，721 至 1441 间五张可辨人物动作变化。两次 buffer deadlock prevented、切片警告、orphaned video window、SetThumbNailClip 0x800706F4。mpv 缺 libvdpau_rockchip.so，MPP client 12 driver is not ready 和 cleaning misc group。mpv 自然结束后仍有桌面信号，CLI SIGINT caller_stop，关闭 VLC、MediaMTX，均退出 0，已恢复 Xorg master。待目视及拔插。

### 2026-12-23 #63 HDMI IN 1080p60 → HDMI 4K30 与 RTSP HEVC 1080p60 12 Mbps CBR（诊断）

沿用 #62 命令，仅将 --video-codec h264 改为 --video-codec hevc。MediaMTX 1875324，CLI 1875348，VLC 9344，.174 runuser 3514977 / mpv 3514981。采集 3392 帧序号连续，编码 DRM PRIME 3391、软件帧 0，planner zero_copy=false，编码包入出各 3390。13:38:14.547 stop.begin 后，编码节点报 Cancelled: graph payload credit waiters were cancelled，采集节点报 Cancelled: FFmpegNodeRuntime output channel closed。计数差与停止时在途数据相符，未逐帧确认。提交至少 1682，边 9 丢 1694，单核均值 22.42%，工作集 24698880→27688960 B，errors=0，stalledIntervals=0，无音频。

MediaMTX 提示 1472 > 1452 重新分包，播放前 13:37:31 reader is too slow，丢弃 51 frames（服务器口径）。VLC 抽 13 张，721 至 1441 间五张可辨运动和光效变化。一次 buffer deadlock prevented、D3D11VA 尺寸和切片警告、orphaned video window、SetThumbNailClip 0x800706F4。mpv、MPP 警告同 #62。mpv 自然结束，CLI SIGINT caller_stop，关闭 VLC、MediaMTX，均退出 0，已恢复 Xorg master。待目视及拔插。

### 2026-12-23 #56 HDMI IN 1080p60 → HDMI 4K30 与裸 RTP H.264 1080p60 12 Mbps CBR（诊断）

```bash
runuser -u firefly -- env DISPLAY=:0 mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --no-audio /home/tang/Video_weapon_skin_shuishan.mp4
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --progress-timeout-ms 12000 --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/hdmi-parallel.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-uri-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=hdmi-hevc3- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance file:///D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-parallel.sdp
```

91e836b9，.174 runuser/mpv 3527013/3527017 先播，CLI 1885248 生成 SDP，核对 SHA-256 后启动 VLC 18996，再独立播放一次 3533027/3533040。采集 5281 帧序号连续，编码 DRM PRIME 5213、软件帧 0，planner zero_copy=false，编码包入出各 15642。网络 13:41:37.754 draining，38.255 retired，38.757 整图 stop.begin，采集和编码统计区间不同。显示至少提交 2608，边 10 丢 2639，平均单核 33.02%，工作集 26001408→33169408 B，errors=0，stalledIntervals=0，无音频。VLC 识别 H264，7 张中 181 至 901 五张人物动作变化。buffer deadlock prevented 两次、切片警告、迟到 3 次（10–26 ms）、SetThumbNailClip 0x800706F4。mpv 缺 libvdpau_rockchip.so，MPP client 12 driver is not ready、cleaning misc group。mpv 自然结束，CLI SIGINT caller_stop，关闭 VLC，均退出 0，Xorg 已恢复。待现场目视和拔插。

### 2026-12-23 #57 HDMI IN 1080p60 → HDMI 4K30 与裸 RTP HEVC 1080p60 12 Mbps CBR（诊断）

沿用 #56 三条命令，仅将 --video-codec h264 改为 --video-codec hevc。runuser/mpv 3541496/3541500，CLI 1894485，核对 H265/90000 SDP 散列后 VLC 12704，再播 3547506/3547510。采集 5132 帧序号连续，编码 DRM PRIME 5063、软件帧 0，planner zero_copy=false，编码包入出各 15192。显示至少提交 2534，边 10 丢 2564，平均单核 32.51%，工作集 26165248→32518144 B，errors=0，stalledIntervals=0，无音频。13:44:11.502 draining，12.004 retired，12.506 stop.begin，12.511 采集节点 Cancelled: FFmpegNodeRuntime output channel closed。VLC 识别 H265，8 张中 1 至 721 五张人物动作变化，一次 buffer deadlock prevented、D3D11VA 尺寸及切片警告、迟到 14 ms、SetThumbNailClip 0x800706F4。mpv、MPP 警告同 #56。mpv 自然结束，CLI SIGINT caller_stop，关闭 VLC，均退出 0，已恢复 Xorg master。待现场目视和拔插。

### 2026-12-23 #58 HDMI IN 1080p60 → HDMI 4K30 与 TS/UDP H.264 1080p60 12 Mbps CBR（失败）

```bash
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-parallel-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=hdmi-hevc3- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
runuser -u firefly -- env DISPLAY=:0 mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --no-audio /home/tang/Video_weapon_skin_shuishan.mp4
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --progress-timeout-ms 12000 --output udp://192.168.96.122:62020 --video-codec h264 --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
```

91e836b9。VLC 34300 监听，runuser/mpv 3560123/3560127 单播，CLI 1906380 于 13:46:32.522 第 841 帧报 TS accepted-work admission check exceeds original deadline，unmaterialized_PES，编码 621658 B，TS 至少 635440 B，483 包加 IP/UDP 开销至少 103834240 ns，超过 100 ms。VLC 首图，6 张抽帧中前 4 张动作变化，切片警告，迟到 5 次（11–78 ms），orphaned video window 后再报 5 次（6188–6255 ms）及 SetThumbNailClip 0x800706F4。13:46:37.568 显示仍提交至 584，边 10 丢 590。采集 1185 帧序号连续，编码包入出 3403/3400，单核均值 36.61%，工作集 25636864→28717056 B，errors=1，未误报输入等待，无音频。mpv 缺 libvdpau_rockchip.so，MPP client 12 driver is not ready、cleaning misc group。mpv 自然结束，CLI SIGINT caller_stop、VLC 关闭均退出 0，已恢复 Xorg master。网络分支失败保留。

### 2026-12-23 #59 HDMI IN 1080p60 → HDMI 4K30 与 TS/UDP HEVC 1080p60 12 Mbps CBR（失败）

沿用 #58 三条命令，仅将 --video-codec h264 改为 --video-codec hevc。VLC 15160 监听，runuser/mpv 3569098/3569102，CLI 1912329。13:48:13.646 第 841 帧 TS accepted-work admission check exceeds original deadline，unmaterialized_PES，编码 794518 B，TS 至少 811972 B，617 包计入 IP/UDP 后至少 132679680 ns，超过 100 ms。VLC 收首图，6 张抽帧中前 4 张动作变化，尺寸和切片警告，迟到 5 次（14–81 ms），orphaned video window 后再报 5 次（6729–6796 ms）及 SetThumbNailClip 0x800706F4。13:48:18.665 显示仍提交至 583，边 10 丢 591。采集 1184 帧序号连续，编码包入出 3403/3399，单核均值 36.65%，工作集 25735168→28598272 B，errors=1，未误报输入等待，无音频。mpv 和 MPP 警告同 #58，mpv 自然结束，CLI SIGINT caller_stop、VLC 关闭均退出 0，已恢复 Xorg master。网络分支失败保留。

### 2026-12-23 #40 TS/UDP H.264 → HDMI 与 TS/UDP H.264 1440p60 12 Mbps CBR（首次预检失败）

```bash
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-parallel-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=hdmi-hevc3- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --output-layout mpegts --output-transport udp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output udp://192.168.96.122:62020 --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
```

VLC 18992、CLI 1921484 确认监听后 FFmpeg 3584972 发 943 帧退出 0。CLI 报 MPP client 12 driver is not ready、Could not detect TS packet size, defaulting to non-FEC/DVHS 和 FFmpegFailure: failed to probe MPEG-TS input (native=-5)，自行退出 1。采样时已退出，无 CPU、内存、音频漂移及显示结果。VLC cannot peek，无抽帧，关闭退出 0。Xorg master 已恢复。未采首包时间。

### 2026-12-23 #40 中途接入 TS 失败

沿用上节命令，VLC 26992，FFmpeg 3595649，CLI 1930256。板端 `timeout 10 tcpdump -i eth0 -nn -c 1 'udp and dst port 61884'`（timeout 1930201，子进程在 ps 前退出，未取得独立 PID）。首包 13:53:05.574573，CLI 启动前时间 05.779293，05.934205 确认监听。预检选择 RKMPP，但 MpegTsDemuxNode locked PES provenance requires locked exact origin，CLI 自行退出 1，单样本单核 29.02%，工作集 28139520→38903808 B，errors=3，编码和显示均 0。MPP client 12 driver is not ready。FFmpeg 15.70 秒退出 0，VLC cannot peek，无图，关闭退出 0，无音频。Xorg 已恢复。

### 2026-12-23 #40 首包晚到复现

同 #40 命令，VLC 34684，CLI 1936119，FFmpeg 3604400。板端 tcpdump -i eth0 -nn -c 1 'udp and dst port 61884'（1936113）。13:54:47.486 确认监听，49.984 失败日志末次写入，50.566 才收到首个 1316 B 包。CLI 自行退出 1，Could not detect TS packet size，failed to probe MPEG-TS input (native=-5)，MPP client 12 driver is not ready。采样前已退出，无 CPU、内存、音频和显示数据。FFmpeg 完成 15.70 秒，VLC cannot peek 无图，均退出 0，已恢复桌面。

### 2026-12-23 #40 确认首包在监听后到达，仍复现 PES 错误

沿用 #40 原命令，FFmpeg 前加以下一次性启动同步命令，共用 PID，不落脚本。板端执行 `tcpdump -i eth0 -nn -c 1 'udp and dst port 61884'`，确认 CLI 监听后执行 `printf start > /dev/udp/192.168.130.174/61889`。
```bash
/usr/bin/python3 -c 'import os,socket,sys;s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);s.settimeout(60);s.bind(("192.168.130.174",61889));print("ready",flush=True);d,a=s.recvfrom(32);s.close();sys.exit(1) if (a[0],d)!=("192.168.130.229",b"start") else os.execv(sys.argv[1],sys.argv[1:])' /usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
```

VLC 36916、CLI 1942887、tcpdump 1942885、FFmpeg 3613169。13:56:46.856 确认监听，47.116 收首包。CLI 仍报 MpegTsDemuxNode locked PES provenance requires locked exact origin，自行退出 1，MPP client 12 driver is not ready，单样本单核 76.77%，工作集 28221440→62193664 B，errors=3，编码和显示均 0，无音频。FFmpeg 943 帧退出 0，VLC cannot peek，无图，关闭退出 0，Xorg 已恢复。


### 2026-12-23 第 40 项初始 PCR 等待复测（失败）

从 codex/hdmi-out d74debfe 同步解复用节点到 .229 /home/tang/MediaTranscode，在 out/build/rk-release 重编该目录的 media_transcode_realtime_video_cli，基础库 /home/tang/ffmpeg-rkmpp-bfe755c0。参考 [GStreamer tsdemux](https://raw.githubusercontent.com/GStreamer/gstreamer/main/subprojects/gst-plugins-bad/gst/mpegtsdemux/tsdemux.c) 等待时间戳，项目沿用有界保留和锁定后回放，仅接纳初始代、起点证据一致的已定位 PES。共享节点涉及 Windows，尚未同规格复验。

沿用上一轮监听触发与命令，VLC 16320、tcpdump 1957752、CLI 1957756、.174 FFmpeg 3634241。14:01:02.282 确认监听，02.542 首包，shuishan 943 帧发送退出 0。RKMPP 零拷贝，仍有 client 12 driver is not ready!。CLI 退出 1，错误变为 MPEG-TS initial acquiring packet retention capacity exhausted。机器 CPU 均值 0.798% 峰值 1.070%（仅两次），工作集 28196864 → 30326784 B，载荷峰值 5759637 B，预留/释放 12/12。纯视频无 A/V 漂移，编码和 HDMI 提交均 0，VLC 无图退出 0。LightDM 已恢复，Xorg 1959701 为 DRM master，3840×2160p30。


### 2026-12-23 第 40 项容量诊断（失败）

从 codex/hdmi-out 70eac51d 同步保留缓冲诊断至 .229 /home/tang/MediaTranscode，沿用上节构建目录、基础库和实时 CLI 产物路径重编。原样重复第 40 项监听触发、VLC、CLI、FFmpeg 命令。VLC 8612、tcpdump 1969129、CLI 1969153、.174 FFmpeg 3650146。14:04:18.977 监听，19.257 首包，943 帧发完退出 0。RKMPP 零拷贝，client 12 driver is not ready! 仍出现。CLI 退出 1，MPEG-TS initial acquiring packet retention capacity exhausted，已存 7/7 包、107157/39567360 B，待入包 15159/5652480 B，仅包数超限。机器 CPU 均值 0.814% 峰值 1.087%（两次），工作集 28303360 → 30433280 B，载荷峰值 5759637 B，预留/释放 12/12。纯视频无 A/V 漂移，编码和 HDMI 提交 0，VLC 退出 0。LightDM 已恢复，Xorg 1970810 为 DRM master，3840×2160p30。


### 2026-12-23 第 40 项发流端离线 PCR 对照

.174 的 /usr/bin/ffprobe -v error -select_streams v -show_entries stream=r_frame_rate,avg_frame_rate,time_base /home/tang/Video_weapon_skin_shuishan.mp4 返回 60/1、60/1、1/60000。[FFmpeg 4.2.2](https://raw.githubusercontent.com/FFmpeg/FFmpeg/n4.2.2/libavformat/mpegtsenc.c) 的 VBR 视频 PCR 按时间基计算帧间隔。原命令 PID 3662346/3662347，复测 PID 3666402/3666403 在 -an 后加 -r 60、打印条件改为 if len(pcr)<=3 and clock、jobs -l 后接 | head -2。两次退出 0。以下为离线管道，未接入实时链路。

```bash
/usr/bin/ffmpeg -v error -nostdin -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f mpegts pipe:1 | /usr/bin/python3 -c 'import sys,os
print("reader",os.getpid())
n=i=0
pcr=[]
while (b:=sys.stdin.buffer.read(188)):
 assert len(b)==188 and b[0]==71
 pid=(b[1]&31)*256+b[2]
 start=bool(b[1]&64)
 clock=bool(b[3]&32 and b[4]>=7 and b[5]&16)
 if start and pid==256:n+=1
 if clock:pcr.append((n,int.from_bytes(b[6:11],"big")>>7))
 if n<=15 and (start or clock):print(i,pid,n,clock,pcr[-1:] if clock else "")
 i+=188
print(i,n,len(pcr),max(b[1]-a[1] for a,b in zip(pcr,pcr[1:])))' & reader=$!; jobs -l; wait $reader; echo result=$?
```

943 个视频起点，原封装 32 个 PCR，最大基值差 45000（500 ms），超出 100 ms 契约。指定原帧率后 158 个 PCR，最大差 9000（100 ms），前 3 个在第 1、7、13 包。两组另将管道右侧换成 /usr/bin/ffmpeg -v error -i pipe:0 -map 0:v:0 -c:v copy -f hash -，PID 3667057/3667058 和 3667085/3667086，视频 SHA256 均为 6e7567118c8af309fefc255b2731456ac1d17bacd61943a3ac18af83a1cc6183。无需放宽接收约束，离线结果不代替实时验收。


### 2026-12-23 第 40 项 TS/UDP H.264 → HDMI + TS/UDP H.264 2560×1440p60 12 Mbps CBR（未通过）

沿用 70eac51d 和前述监听触发，命令如下。

```bash
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-parallel-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=hdmi-hevc3- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --output-layout mpegts --output-transport udp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output udp://192.168.96.122:62020 --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
```

VLC 30156、tcpdump 1984028、CLI 1984032、.174 FFmpeg 3671981。14:08:43.664 确认监听，43.934 收到首包。943 帧发完退出 0。RKMPP 零拷贝，保留 client 12 driver is not ready! 和 cleaning misc group 告警。DRM 3840×2160p30 NV12，HDMI 提交 371，edge 17 丢弃 477，未现场观察或拔插。网络提交 16963 个数据报，最差调度迟到 17.430 ms。VLC 首图正常，7 张截图中检查前 4 张可见运动变化，迟显 9–75 ms，D3D11VA 切片告警，VLC 退出 0。CLI 机器 CPU 均值 6.152% 峰值 10.383%（70 次），工作集 28180480 → 52551680 B，载荷峰值 11687282 B，预留/释放 13776/13776，纯视频无 A/V 漂移。停源后 14:09:02.250 MpegTsDemuxNode 报 IoFailure: MPEG-TS av_read_frame lost its input source: Input/output error (native=-5)，CLI 自行退出 1。LightDM 已恢复，Xorg 1986705 为 DRM master。


### 2026-12-23 第 40 项 TS/UDP 静默及重入（未通过）

从 codex/hdmi-out 98cb2e82 同步到 .229 /home/tang/MediaTranscode，因分离探测超时与运行期等待，在 out/build/rk-release 重编同目录 media_transcode_realtime_video_cli，基础库 /home/tang/ffmpeg-rkmpp-bfe755c0。Ninja 2001437 完成链接，复查无待编项目且返回 0。Windows 同版本 VS2026 Release 全量重建 0，out/build/x64-release 下缓存、Ninja 文件和两个 CLI 齐全，未实测 Windows 输入。依据 [FFmpeg AVIO](https://raw.githubusercontent.com/FFmpeg/FFmpeg/master/libavformat/avio.c) 的超时 EIO 和 [GStreamer udpsrc](https://gstreamer.freedesktop.org/documentation/udp/udpsrc.html) 静默通知，保留单读者和取消机制，不吞真实 I/O 错误。首数据前受打开期限限制，后续探测另有读取期限，运行期靠进度窗口报告静默。

逐字复用上一节三条媒体命令，首次沿用监听触发，停源进入等待后单独重启同一 FFmpeg 命令，日志追加。VLC 568、tcpdump 2033884、CLI 2033896、.174 FFmpeg 3727607、3731492 各 943 帧退出 0。14:20:06.437 确认监听，06.704 收包。4K30 NV12，14:20:34.580 waiting_for_input，427 次提交、workerErrors=0。重入报 Packet corrupt (stream = 0, dts = 1539000)，14:20:49.554 MpegTsDemuxNode 报 MPEG-TS PTS/DTS regression or unwrap failure，CLI 退出 1，最终 428 次提交，边 17 丢弃 424，网络提交 17839 个数据报。VLC 9 张中前 4 张画面变化，迟显 14–81 ms 及 25985 ms，切片告警，退出 0。机器 CPU 168 次均值 2.970% 峰值 9.896%，工作集 28139520→52502528 B，载荷峰值 11662020 B，18343 次预留全部释放。纯视频无 A/V 漂移。保留 MPP client 12 driver is not ready! 和 cleaning misc group。未目视及拔插，LightDM 恢复，Xorg 2037837 为 DRM master。


### 2026-12-23 第 40 项 TS/UDP H.264 → HDMI + TS/UDP H.264 2560×1440p60 12 Mbps CBR（重入分支失败）

从 codex/hdmi-out 17c57eef 同步至 .229 /home/tang/MediaTranscode，因分离失效 PES 和时钟边界，在 out/build/rk-release 重编同目录 media_transcode_realtime_video_cli，基础库 /home/tang/ffmpeg-rkmpp-bfe755c0。参考 [GStreamer tsdemux](https://raw.githubusercontent.com/GStreamer/gstreamer/main/subprojects/gst-plugins-bad/gst/mpegtsdemux/tsdemux.c) 中断处理，失效来源不进入新时钟回放队列。Windows VS2026 Release 全量重建返回 0，尚未同规格实测。

沿用第 40 项 -r 60 复测三条媒体命令及首发触发，静默后独立重启原 FFmpeg 命令三次。VLC 19672、tcpdump 2050236、CLI 2050238、FFmpeg 3749507/3754233/3756580/3761435 各 943 帧退出 0。14:24:56.022 监听，56.263 首包。三次 Packet corrupt (stream = 0, dts = 1539000)。RKMPP 零拷贝、DRM 3840×2160p30 NV12，三次等待后 media_resumed，HDMI 提交 441→911→1382→1852，边 17 丢弃 1855。未确认现场拔插，未见 waiting_device=1。14:25:27.554 首次重入网络分支 node 8 VideoFrameRateNode input pts moved backwards current=126000 last=1537500，output_id=1 failed，网络仅提交 18195 个数据报。VLC 共 16 张截图，前四张画面变化，不能证明重入后有网络输出。保留切片告警和迟显 72–156 ms，期间 Windows 构建，VLC 退出 0。

停源后静默中 kill -INT 2050238，caller_stop 0，workerErrors=1。机器 CPU 660 次均值 1.735% 峰值 10.417%，工作集 28295168→76783616 B，峰值 76898304 B，载荷峰值 11682485 B，57143 次预留全部释放，纯视频无 A/V 漂移。保留 MPP client 12 driver is not ready! 和 cleaning misc group。LightDM 恢复，Xorg 2059963 持有 DRM master。


### 2026-12-23 第 40 项 TS/UDP H.264 → HDMI 4K30 + TS/UDP H.264 2560×1440p60 12 Mbps CBR（已拔插，质量待查）

从 codex/hdmi-out dc465f33 同步至 .229 /home/tang/MediaTranscode，因纯视频重入时间轴变更在 out/build/rk-release 重编同目录 media_transcode_realtime_video_cli，基础库 /home/tang/ffmpeg-rkmpp-bfe755c0。VS2026 Release 全量重建 0，out/build/x64-release 两个 CLI、缓存、Ninja 文件均存在，Windows 未做同规格实测。参考 [GStreamer 分段运行时间](https://gstreamer.freedesktop.org/documentation/additional/design/synchronisation.html) 和 [FFmpeg 解复用时间戳调整](https://raw.githubusercontent.com/FFmpeg/FFmpeg/master/fftools/ffmpeg_demux.c)。纯视频按锁定代及原始读取间隔平移 PTS/DTS，保留帧率节点回退检查，复用 RTP 接收间隔换算。音视频绑定仍由同步链路处理。

```bash
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-parallel-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=hdmi-hevc3- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --output-layout mpegts --output-transport udp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output udp://192.168.96.122:62020 --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
```

首次沿用监听触发，随后四次独立启动同一 FFmpeg 命令。VLC 3136、tcpdump 2108767、CLI 2108820、FFmpeg 3826059/3830588/3836044/3839649/3842470 均完成发流，五次各 16885 KiB、15.70 s，退出 0。14:40:08.995 监听，09.221 首包。四次重入均有 Packet corrupt (stream = 0, dts = 1539000)，均恢复。RKMPP 零拷贝，DRM NV12 3840×2160p30，提交 426→896→1367→1367→1837。第三次现场确认运动并拔线，14:42:41 读到 disconnected，第四次发流 14:42:50.402 至 14:43:21.790 观测 waiting_device=1，邻近报告 encodedPacketsPushed 从 10996 增至 14660，VLC 4141/4321/4501 画面有变化。14:43:13 已读到 connected，第五次发流 waiting_device=0，现场确认运动恢复，VLC 5401/5581/5761 有变化。拔插跨独立发流，不能证明单次连续发流时零中断。

14:40:57.022–023 首次重入出现过期追踪 18334/18347，早于拔线。生成 99625 个数据报，提交 99573，52 个未提交过期（预约 51、范围不可行 1），would_block=0，恢复请求 1，最大调度迟到 17188262 ns。VLC 共 37 张，另抽查首四张及 1261/1441/1621/1801 有变化。保留切片告警、PID 257 连续性 0xe 而预期 0x4、36 次迟显 10–52526 ms，不能当作外测延迟。VLC 退出 0。源停后 kill -INT 2108820，caller_stop 0，workerErrors=0，边 17 丢弃 1850，编码队列 18432/18432。含等待 956 次机器 CPU 均值 2.788% 峰值 10.326%，工作集 28274688→53690368 B，载荷峰值 11800457 B，99645 次预留全部释放，纯视频无 A/V 漂移。保留 MPP client 12 driver is not ready! 和 cleaning misc group。LightDM 恢复，Xorg 2122660 为 DRM master。


### 2026-12-23 第 40 项 20 秒断流对照（修正前）

.229 从 codex/hdmi-out 22d0dc67 同步到 /home/tang/MediaTranscode，在 out/build/rk-release 重编同目录 media_transcode_realtime_video_cli 以记录重入间隔，基础库 /home/tang/ffmpeg-rkmpp-bfe755c0。沿用上一节三条命令和监听触发，.174 首次退出后 sleep 20 再独立执行相同 FFmpeg 命令，前后 date +%T.%N。VLC 14148、tcpdump 2138430、CLI 2138434、FFmpeg 3869765/3873465 各 943 帧退出 0。首包 14:48:49.956，首轮结束 14:49:05.737，二次启动 14:49:25.741。第二代接收间隔仅 22558028 ns，90 kHz 前高位 1537500，新 PTS/DTS 均由 126000 平移至 1539531。FFmpeg 报 Packet corrupt dts=1539000。VLC 13 张抽 1/361/1621/1981 有变化，14 次迟显 24–19702 ms，切片告警，退出 0。发送 38517 个数据报，无过期，最大提交迟到 13872787 ns。此次未复现此前 52 个过期，无法据此归因为同一问题。

RKMPP 零拷贝，4K30 NV12 提交 442→912，边 17 丢弃 911。停源后 kill -INT 2138434，caller_stop 0，workerErrors=0，281 次机器 CPU 均值 3.651% 峰值 11.579%，工作集 28270592→76058624 B，载荷峰值 11835233 B，38557 次预留全部释放。纯视频无 A/V 漂移，保留 MPP client 12 driver is not ready! 和 cleaning misc group。LightDM 已恢复，Xorg 2142647 为 DRM master。


### 2026-12-23 Windows TS/UDP H.264 → TS/UDP H.264 1440p60 12 Mbps CBR（共享节点诊断失败）

656feac0 在 out/build/x64-release 全量重建 0，VS2026 两个 CLI、缓存与 Ninja 文件齐全。仅覆盖共享路径，未接 Windows HDMI。

```bash
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-parallel-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=hdmi-hevc3- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type mpegts-udp --input udp://192.168.96.122:61884 --mpegts-max-pcr-gap-ms 100 --output-layout mpegts --output-transport udp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output udp://127.0.0.1:62020 --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.96.122:61884?pkt_size=1316'
```

VLC 35248。首个 CLI 39932 已绑定，.174 原 SSH 会话断开，未发流，探测超时 native=-138 退出 1，无运行期采样。重连后 CLI 39016 确认监听，.174 FFmpeg 3916985，退出后 sleep 20 再独立发流 3919924，均 943 帧退出 0。CUDA/NVENC 零拷贝，error while decoding MB 115 58, bytestream -8，Packet corrupt dts=1296000，首轮中途 MpegTsDemuxNode initial acquiring packet retention capacity exhausted，7/7 包，168942/77414400 B，待入 25752/11059200 B，CLI 退出 1，第二轮无接收端。提交 11313 数据报，deadline_misses=0。46 次机器 CPU 均值 0.676% 峰值 2.356%，工作集 97062912→258158592 B，峰值 273461248 B，载荷峰值 22420602 B，8338 次预留全部释放。纯视频无 A/V 漂移，VLC 7 张抽 1/361/541/901 有变化，10 次迟显 14–31733 ms，切片告警，退出 0。不同机器未校时，未确定损坏位置，未证明 Windows 重入。


### 2026-12-23 第 40 项 20 秒断流对照（修正后，质量未通过）

从 codex/hdmi-out 656feac0 同步至 .229 /home/tang/MediaTranscode，在 out/build/rk-release 重编同目录 media_transcode_realtime_video_cli，基础库 /home/tang/ffmpeg-rkmpp-bfe755c0。[FFmpeg TS 解复用](https://raw.githubusercontent.com/FFmpeg/FFmpeg/master/libavformat/mpegts.c) 可在下一起点才交出上一 PES。参照 [GStreamer packetizer](https://raw.githubusercontent.com/GStreamer/gstreamer/main/subprojects/gst-plugins-bad/gst/mpegtsdemux/mpegtspacketizer.c) 按输入缓冲区计时，在有界 PES 范围内携带识别起点的读取时间，失效时清除。此时间不是网卡硬件到达时间。

沿用“20 秒断流对照（修正前）”的三条媒体命令、监听触发及 sleep 20。VLC 39900、tcpdump 2182537、CLI 2182539、FFmpeg 3928017/3931123 各 943 帧退出 0。首包 15:00:32.582，首轮结束 15:00:48.371，二次启动 15:01:08.377。第二代 receiver_gap_ns=20216090912，上一高位 1537500，原 PTS/DTS 126000→3356949，帧率节点 skip_missing_interval，15:01:08.740 media_resumed。保留 Packet corrupt dts=1539000。RKMPP 零拷贝，4K30 NV12 提交 426→896，边 17 丢弃 897，编码队列 7102/7102。VLC 13 张抽 1/361/1621/1981 有变化，切片告警、PID 257 连续性两次异常，12 次迟显，其中 5 次 12–79 ms，7 次 19152–19458 ms，退出 0。未定位迟显帧所属代。

提交 36940 个数据报，过期 35（激活前 22、激活后 11、范围不可行 2），恢复请求 2，would_block=0，最大提交迟到 14858102 ns。15:01:08.888 序号 18035，批内索引 16/24，release=35786177031，deadline=35807553671，latest_start=35807338631，activation=35802441946，reservation=35807396572，planning_projected_available=35802313105，service_duration=215040（均为 ns）。预约采样晚于最迟启动 57941 ns。停源后 kill -INT 2182539，caller_stop 0，workerErrors=0，276 次机器 CPU 均值 3.686% 峰值 11.702%，工作集 28053504→53469184 B，载荷峰值 12016355 B，37915 次预留全部释放。纯视频无 A/V 漂移，MPP client 12 driver is not ready! 和 cleaning misc group 仍见。LightDM 已恢复，Xorg 2186768 为 DRM master。


### 2026-12-23 第 40 项发送侧 TS 时间戳实测（未通过）

沿用 656feac0、上一节全部媒体命令、监听触发及 20 秒间隔。VLC 33068、首包 tcpdump 2194978、CLI 2194983、.174 FFmpeg 3945628/3949062 各 943 帧退出 0。15:04:23.797 首发结束，15:04:43.802 再启动，receiver_gap_ns=20203202769，上一高位 1537500，126000→3355789，skip_missing_interval，Packet corrupt dts=1539000。RKMPP 零拷贝，4K30 NV12 提交 896，边 17 丢弃 897，编码队列 7096/7096。停源后 kill -INT 2194983，caller_stop 0，workerErrors=0，280 次机器 CPU 均值 3.700% 峰值 12.834%，工作集 28037120→53448704 B，载荷峰值 12016355 B，37830 次预留全部释放。纯视频无 A/V 漂移，保留 MPP client 12 driver is not ready! 和 cleaning misc group。LightDM 恢复，Xorg 2199183 为 DRM master。

发送 37009 个数据报，deadline_misses=56，未提交过期 55（预约激活前 36、激活后 19），would_block=0，恢复请求 1，最大提交迟到 20711544 ns。15:04:44.304 序号 18007，索引 22/41，规划可用 35780017430，激活 35780421104，最迟开始 35789348620，预约 35789391298，截止 35789563660，服务 215040（ns）。迟于最迟开始 42678 ns。VLC 13 张抽查 1/361/1621/1981 有变化，切片告警，15 次迟显中首 5 次 11–78 ms，随后 5 次 19130–19430 ms，另 5 次 22888–22949 ms 出现在停止请求和 EOF 后，退出 0。

.229 eth0 抓取 37009 包，内核丢弃 0，统计 PCR 基值及视频 PES 起始 PTS，均为 90 kHz。830 个 PCR，最大抓包间隔 99324 µs，1771 个 PTS，两者均无回退。数据报 16945→17611，抓包间隔 20114510 µs，PTS 1536000→3346306，差 1810306 ticks（20.114511 s）。PTS 与不晚于其抓包时刻的最近 PCR 基值差 3994–16500 ticks，未见负值。仅为发送口软件抓包，不能指认接收端迟显帧，也不能证明零丢包。

<details><summary>本轮抓包与内联离线读取命令</summary>

抓包 PID 2194157，cap=out/mt-hdmi-wire-1798009435.pcap。两次 python3 PID 2200659、2201354。第二次复用第一段读取部分，将从 for name,z 起的统计换成下列第二段。

```bash
cap=out/mt-hdmi-wire-$(date +%s).pcap; tcpdump -i eth0 -s 0 -w "$cap" 'udp and dst host 192.168.96.122 and dst port 62020' </dev/null & wire=$!; echo CAPTURE=$wire FILE=$cap; sleep 1; ps -p $wire
kill -INT "$wire"
wait "$wire"
python3 -c 'import sys,struct,os
print("PID",os.getpid())
f=open(sys.argv[1],"rb")
h=f.read(24)
assert h[:4]==bytes.fromhex("d4c3b2a1") and int.from_bytes(h[20:24],"little")==1
rows=[]
pcr=[]
udp=0
while (r:=f.read(16)):
 s,u,n,m=struct.unpack("<IIII",r)
 d=f.read(n)
 assert n==m
 t=s*1000000+u
 j=18 if d[12:14]==bytes.fromhex("8100") else 14
 b=d[j+4*(d[j]&15)+8:]
 assert len(b)%188==0
 udp+=1
 for a in range(0,len(b),188):
  q=b[a:a+188]
  assert q[0]==71
  pid=(q[1]&31)*256+q[2]
  if q[3]&32 and q[4]>=7 and q[5]&16:pcr.append((t,int.from_bytes(q[6:11],"big")>>7,pid))
  k=5+q[4] if q[3]&32 else 4
  v=q[k:]
  if q[1]&64 and v[:3]==bytes.fromhex("000001") and 224<=v[3]<=239 and v[7]&128:
   x=v[9:14]
   pts=(x[0]&14)<<29|x[1]<<22|(x[2]>>1)<<15|x[3]<<7|x[4]>>1
   rows.append((t,pts,udp,pid))
for name,z in (("PCR",pcr),("PTS",rows)):
 print(name,len(z),udp,"first,last",z[0],z[-1])
 for col in (0,1):
  i=max(range(1,len(z)),key=lambda i:z[i][col]-z[i-1][col])
  print("gap",col,i,z[i][0]-z[i-1][0],z[i][1]-z[i-1][1],z[i-1],z[i])
 if name=="PTS":
  g=max(range(1,len(z)),key=lambda i:z[i][0]-z[i-1][0])
  print("boundary",[(a-z[g][0],b,c) for a,b,c,p in z[g-2:g+11]])
  print("regress",sum(b[1]<a[1] for a,b in zip(z,z[1:])))' "$cap"
```

```python
from bisect import bisect_right
lead=[]
for t,v,c,p in rows:
 i=bisect_right(pcr,(t,1<<34,8192))-1
 assert i>=0
 lead.append(v-pcr[i][1])
print("lead90",min(lead),max(lead),sum(x<0 for x in lead),lead[834:851])
print("PCR regress",sum(b[1]<a[1] for a,b in zip(pcr,pcr[1:])))
print("step",sorted([(b[0]-a[0],b[1]-a[1],i) for i,(a,b) in enumerate(zip(rows,rows[1:]))],reverse=True)[:6])
```

</details>

### 2026-12-23 第 40 项 TS/UDP → HDMI + TS/UDP，H.264 → H.264 2560×1440p60 12 Mbps CBR 重获复测（未通过）

71bc1119 首编 capacity 重名，d7868aee 修正。同步该分支两份 planner 源文件至 .229 /home/tang/MediaTranscode，使用 /home/tang/ffmpeg-rkmpp-bfe755c0 在 out/build/rk-release 重编同目录 realtime CLI，Windows x64-release 全量重建成功。参照 [GStreamer 缓存待定时间戳](https://github.com/GStreamer/gstreamer/blob/main/subprojects/gst-plugins-bad/gst/mpegtsdemux/tsdemux.c)和 [FFmpeg PCR 采样](https://github.com/FFmpeg/FFmpeg/blob/master/libavformat/mpegts.c)，依据本项目时钟跟踪器从失锁到取得两个 PCR 的窗口，按流速率向上取整，60 包/秒 × 200 ms 得 12 包，当前提交单独计费。连续多次失锁仍受硬上限约束。

```bash
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-parallel-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=hdmi-hevc3- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --output-layout mpegts --output-transport udp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output udp://192.168.96.122:62020 --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
```

.174 两次独立执行同一 FFmpeg 命令，间隔 20 s，PID 4006879、4009839 各 943 帧退出 0。首发触发命令如下，.229 以 ss 核实 CLI 监听后执行 printf start > /dev/udp/192.168.130.174/61889。
```bash
/usr/bin/python3 -c 'import os,socket,sys;s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);s.settimeout(60);s.bind(("192.168.130.174",61889));print("ready",flush=True);d,a=s.recvfrom(32);s.close();sys.exit(1) if (a[0],d)!=("192.168.130.229",b"start") else os.execv(sys.argv[1],sys.argv[1:])' /usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
```
.229 tcpdump -i eth0 -nn -c 1 'udp and dst port 61884' PID 2244164 仅确认首包，捕获侧丢 186。CLI 2244168 RKMPP 零拷贝，NV12 2160p30 提交 426 → 896。保留 Packet corrupt dts=1539000、MPP client 12 driver is not ready、cleaning misc group。generation=2 间隔 20193194989 ns。单核平均/峰值 30.54/96.84%，工作集 27922432 → 53313536 B，图峰值 12016355 B / 22 对象，最终归零，workerErrors=0，边 17 丢 897，纯视频无 A/V 漂移。提交 36947 报，过期 23，恢复请求 1。VLC 30024 有不同场景，13 张截图抽查 4 张，迟显 10 次最大 19424 ms，D3D11VA slices 6/24。源结束后 CLI 仍等待，SIGINT caller_stop 退出 0，VLC 退出 0。lightdm active，Xorg 2248396 持有 DRM master。未重复物理拔插。

### 2026-12-23 Windows TS/UDP → TS/UDP H.264 → H.264 2560×1440p60 12 Mbps CBR，d7868aee（失败）

```bash
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-parallel-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=hdmi-hevc3- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type mpegts-udp --input udp://192.168.96.122:61884 --mpegts-max-pcr-gap-ms 100 --output-layout mpegts --output-transport udp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output udp://127.0.0.1:62020 --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.96.122:61884?pkt_size=1316'
```

.174 FFmpeg 4021522、4024504 各发 943 帧退出 0，间隔 20 s。Windows CUDA/NVENC CLI 39212 首段 Packet corrupt dts=126000、1296000，后者进入 generation=2，间隔 32463200 ns，继续处理。随后 dts=1521000、1539000 再报损坏。第二段 15:20:12.170 节点 2 报 MPEG-TS initial acquiring packet retention capacity exhausted，12/12 包，258011/132710400 B，incomingBytes=511，maximumPacketBytes=11059200，节点 6/13 随后取消，CLI 退出 1。单核平均/峰值 10.56/46.93%，工作集 97099776 → 258510848 B，峰值 273608704 B。图峰值 22322483 B / 15 对象，退出归零。发送 14006 报，deadline_misses=0。纯视频无 A/V 漂移。VLC 13716 退出 0，8 张截图抽查 4 张有不同画面，迟显 10 次最大 38346 ms，D3D11VA slices 6/24。未验证 Windows HDMI。两次 PCR 的窗口不能保证跨多次中断重获，仍需排查缓存所属时间段。

### 2026-12-23 第 40 项 TS/UDP → HDMI + TS/UDP，H.264 → H.264 2560×1440p60 12 Mbps CBR 再次重置（诊断未通过）

6e83a0d8 参照 [FFplay 用序列区分失效数据](https://github.com/FFmpeg/FFmpeg/blob/master/fftools/ffplay.c)，本项目未锁定期间共享代号，改按 PCR 重置位置释放已失效的待回放包。同分支六份源码同步 .229 /home/tang/MediaTranscode，以 /home/tang/ffmpeg-rkmpp-bfe755c0 在 out/build/rk-release 重编同目录 realtime CLI。Windows Release 全量重建通过。实际命令与上方 d7868aee 第 40 项完全相同（含首包 tcpdump、触发命令和两次 FFmpeg）。

.174 PID 4058956、4062507 各 943 帧退出 0，间隔 20 s。.229 首包探测 2294761，CLI 2294764，2160p30 NV12 提交 426 → 896，Packet corrupt dts=1539000，generation=2 间隔 20184907505 ns。末次运行快照单核平均/峰值 35.43/98.92%，工作集 28061696 → 53735424 B，图峰值 12015134 B / 21 对象，workerErrors=0，边 17 丢 897，纯视频无 A/V 漂移。过期轨迹两条，序号 18039、18050。VLC 17364 退出 0，14 张抽查 4 张有画面变化，迟显 15 次最大 25009 ms，D3D11VA slices 6/24。SSH 断开重连后 CLI 已不在，缺最终汇总和退出码，不能推断自然退出或过期总数。已恢复 lightdm，Xorg 2300472 为 DRM master。

### 2026-12-23 Windows TS/UDP → TS/UDP H.264 → H.264 2560×1440p60 12 Mbps CBR，6e83a0d8（诊断）

完整命令同上方 Windows d7868aee 记录。.174 FFmpeg 4079515、4082431 间隔 20 s，各 943 帧退出 0。Windows CUDA/NVENC CLI 16916 仍报 Packet corrupt dts=126000、1296000、1521000、1539000，第二段成功进入 generation=3（间隔 20404568900 ns），15:32:00.171 media_resumed，再次遇到 1296000、1521000，推进至 generation=4，15:32:27.735 waiting_for_input。未再复现 12 包耗尽。末次快照 workerErrors=0，droppedBuffers=0，编码队列进出 6808/6808，单核平均/峰值 8.66/50.38%，工作集 97177600 → 259334144 B，峰值 274386944 B，图峰值 22440152 B / 16 对象，无压力失败，纯视频无 A/V 漂移。源结束后 Ctrl+C 清理，PowerShell 返回 1，无最终汇总及 end_reason。VLC 33144 退出 0，14 张抽查 4 张画面变化，迟显 15 次最大 37198 ms，D3D11VA slices 6/24。未验证 Windows HDMI，未判整项通过。

### 2026-12-23 Windows TS/UDP → TS/UDP H.264 → H.264 2560×1440p60 12 Mbps CBR 双端抓包（6e83a0d8，诊断）

```bash
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-parallel-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=hdmi-hevc3- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type mpegts-udp --input udp://192.168.96.122:61884 --mpegts-max-pcr-gap-ms 100 --output-layout mpegts --output-transport udp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output udp://127.0.0.1:62020 --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.96.122:61884?pkt_size=1316'
D:/Wireshark/dumpcap.exe -i "\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}" -f "udp and src host 192.168.130.174 and dst host 192.168.96.122 and dst port 61884" -a duration:115 -w D:/Code/MyCode/MediaTranscode/out/acceptance/ts40-rx.pcapng -q
/usr/sbin/tcpdump -i vlan1-1 -s 0 -w /tmp/ts40-tx.pcap 'udp and src host 192.168.130.174 and dst host 192.168.96.122 and dst port 61884'
```

.174 FFmpeg 4100570、4103514 间隔 20 s，各 943 帧退出 0。tcpdump 4097078 在第二段结束后 SIGINT，过滤器收到 27082，落盘 26900，内核丢 0，第二段尾部不全。dumpcap 39484 收 26931 丢 0 退出 0。以 D:/Wireshark/tshark.exe -n -r 文件 -Y 'udp.srcport==34979' -T fields -e ip.id -e udp.payload 导出完整首段，用 git diff --no-index --unified=0 比对。发送 13541、接收 13469，缺发送序号 162–218、11253–11261、13456–13461（分别始于 0.002469、12.987227、15.493691 秒），其余逐字节同序。以 -d udp.port==61884,mp2t -Y mp2t.cc.drop 检查发送侧无跳变，接收侧两段均有跳变。缺口在接收抓包点已存在，无法精确定位丢包设备。.174 vlan1-1 1000 Mbps，Windows 以太网 100 Mbps。

CLI 32140 CUDA/NVENC 报 Packet corrupt dts=126000、1296000、1521000、1539000，generation=3 间隔 20403480900 ns，恢复后到 generation=4，回到 waiting_for_input 后 Ctrl+C，PowerShell 退出 1，无最终汇总。末次单核平均/峰值 8.74/53.08%，工作集 96976896 → 258805760 B，峰值 274235392 B，图峰值 22449164 B / 16 对象，workerErrors=0，droppedBuffers=0，纯视频无 A/V 漂移。VLC 30196 退出 0，14 张抽看 4 张有变化，迟显 11 次最大 19425 ms，D3D11VA slices 6/24。

### 2026-12-23 Windows TS/UDP → TS/UDP H.264 → H.264 2560×1440p60 12 Mbps CBR 发包节奏对照（6e83a0d8，诊断）

```bash
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-parallel-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=hdmi-hevc3- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type mpegts-udp --input udp://192.168.96.122:61884 --mpegts-max-pcr-gap-ms 100 --output-layout mpegts --output-transport udp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output udp://127.0.0.1:62020 --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.96.122:61884?pkt_size=1316&bitrate=50000000&burst_bits=10528'
D:/Wireshark/dumpcap.exe -i "\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}" -f "udp and src host 192.168.130.174 and dst host 192.168.96.122 and dst port 61884" -a duration:115 -w D:/Code/MyCode/MediaTranscode/out/acceptance/ts40-rx.pcapng -q
/usr/sbin/tcpdump -i vlan1-1 -s 0 -w /tmp/ts40-tx.pcap 'udp and src host 192.168.130.174 and dst host 192.168.96.122 and dst port 61884'
```

仅控制 .174 UDP 发送节奏，未改视频码流。FFmpeg 4124132、4127213 间隔 20 s 各 943 帧退出 0。结束后多等 2 s 再 SIGINT tcpdump 4120420，过滤器收到 27083，落盘 27082，内核丢 0。dumpcap 35524 收 27082 丢 0 退出 0。两端按上节 tshark 命令去掉源端口筛选，全部 ip.id 和 udp.payload 顺序导出 SHA256 均为 f18582acc01ec35327d6a463005a9fa9682d00fd3fe71ee03cda3bbc2c8d219d，接收端按 UDP 会话解析未见 mp2t.cc.drop。与突发相关的段内损坏未复现。独立发送器重启边界仍有 Packet corrupt dts=1539000，不能归因于这两处抓包点之间的丢包。

CUDA/NVENC CLI 30280 generation=2 间隔 20200012000 ns，15:41:00.034 media_resumed，15:41:27.841 waiting_for_input，Ctrl+C 后 PowerShell 返回 1，缺最终汇总。末次单核平均/峰值 8.75/53.23%，工作集 96931840 → 260059136 B，峰值 273924096 B，图峰值 22449917 B / 23 对象，workerErrors=0，droppedBuffers=0，编码队列进出均 7116，纯视频无 A/V 漂移。VLC 37916 退出 0，14 张抽查 4 张画面变化，D3D11VA slices 6/24，迟显前 5 次 11–78 ms，后 5 次 19095–19326 ms。输入逐报一致时仍有迟显，不能将其等同于外部显示延迟。

### 2026-12-23 Windows TS/UDP → TS/UDP H.264 → H.264 2560×1440p60 12 Mbps CBR 显式重启标记（6e83a0d8，首轮超时）

```bash
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-parallel-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=hdmi-hevc3- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type mpegts-udp --input udp://192.168.96.122:61884 --mpegts-max-pcr-gap-ms 100 --output-layout mpegts --output-transport udp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output udp://127.0.0.1:62020 --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.96.122:61884?pkt_size=1316&bitrate=50000000&burst_bits=10528'
sleep 20
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -mpegts_flags +initial_discontinuity -f mpegts 'udp://192.168.96.122:61884?pkt_size=1316&bitrate=50000000&burst_bits=10528'
D:/Wireshark/dumpcap.exe -i "\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}" -f "udp and src host 192.168.130.174 and dst host 192.168.96.122 and dst port 61884" -i "\Device\NPF_Loopback" -f "udp and src host 127.0.0.1 and dst host 127.0.0.1 and dst port 62020" -a duration:108 -w D:/Code/MyCode/MediaTranscode/out/acceptance/ts40-rx.pcapng -q
```

CLI 34108 已监听，在 15:45:13 报 Could not detect TS packet size 和 MPEG-TS input probe timed out (native=-138)，退出 1，未进入运行期，无 CPU、工作集或漂移数据。dumpcap 39376 退出 0，首包 15:45:14.162，输入 27082 报、回环 0 报，捕获无丢失。第 13542 报 mp2t.af.di=1,1,1,1。.174 FFmpeg 4148028、4151067 各 943 帧退出 0，VLC 568 无画面退出 0。

### 2026-12-23 Windows TS/UDP → TS/UDP H.264 → H.264 2560×1440p60 12 Mbps CBR 显式重启标记复测（6e83a0d8，诊断）

执行上节相同四条媒体命令及 dumpcap。启动后 netstat 沙箱视图为空，发流后通过 Get-NetUDPEndpoint 核实 CLI 38512。FFmpeg 4162243、4165316 各 943 帧退出 0。输入第 28129 报于 15:48:42.031693 携带四个中断标记。CLI 未报 Packet corrupt，符合 [FFmpeg 连续计数校验](https://github.com/FFmpeg/FFmpeg/blob/master/libavformat/mpegts.c#L3038-L3058)。15:48:42.152 generation=2，receiver_gap_ns=20207675600，42.160 跳过缺失区间，42.314 media_resumed。末次单核平均/峰值 11.65/67.87%，工作集 96903168 → 258981888 B，峰值 273608704 B，图峰值 22464265 B / 22 对象，workerErrors=0，droppedBuffers=0，纯视频无 A/V 漂移。再次 waiting_for_input 后 Ctrl+C，PowerShell 返回 1，无最终汇总。

dumpcap 9724 退出 0，输入 27082/0，回环 30513 报，结束刷新丢 1。tshark 按端口解析 mp2t，回环未见中断标记或 CC 跳变，空档仍发 PCR（恢复附近 35.852755、35.935841、36.019367、36.102440 s）。提取 udp.payload 中视频 PES，回环 27468 / 28357 / 28469 报的 90 kHz PTS 为 1536000 / 3345617 / 3367443。跨空档前两者 PTS 差 20.106856 s，发包间隔 20.106644 s。但 28357 在 15:48:42.060761 已发非 IDR (0x61)，早于新时间轴建立，随后 42.303314 才发 SPS (0x67)。尚未证明该帧的输入归属。VLC 37416 退出 0，14 张抽查 4 张有变化，D3D11VA slices 6/24，迟显前 5 次 15–82 ms，后 5 次 19113–19337 ms。上游显式重启消除了本次损坏报告，未消除迟显。

### 2026-12-23 第 40 项 TS/UDP → HDMI + TS/UDP H.264 → H.264 2560×1440p60 12 Mbps CBR 旧帧定位（6e83a0d8，未通过）

```bash
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-parallel-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=hdmi-hevc3- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --output-layout mpegts --output-transport udp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output udp://192.168.96.122:62020 --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/python3 -c 'import os,socket,sys;s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);s.settimeout(60);s.bind(("192.168.130.174",61889));print("ready",flush=True);d,a=s.recvfrom(32);s.close();sys.exit(1) if (a[0],d)!=("192.168.130.229",b"start") else os.execv(sys.argv[1],sys.argv[1:])' /usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316&bitrate=50000000&burst_bits=10528'
sleep 20
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -mpegts_flags +initial_discontinuity -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316&bitrate=50000000&burst_bits=10528'
```

.229 tcpdump -i eth0 -nn -c 1 'udp and dst port 61884' PID 2388908。ss 确认 CLI 2388910 后 printf start > /dev/udp/192.168.130.174/61889。.174 FFmpeg 4189102、4192630 各 943 帧退出 0。RKMPP 零拷贝，HDMI NV12 2160p30 提交 427 → 897，边 17 丢 896。时间轴 generation=2，旧高水位 1537500，新 PTS 3355115，接收间隔 20195718701 ns。调度器最长间隔前后序号 838/839，包 PTS 17066666666/17083333333 ns（即 1536000/1537500），编码完成 15235622726/35419245262 ns，调度完成 15297234671/35419482973 ns，映射 PTS 15427334774/35532822458 ns。旧段末帧跨约 20 秒后才编码并重新定时。发送 37018 报，过期 45，恢复请求 1，最大提交迟到 18345033 ns。VLC 27024 退出 0，13 张抽看 4 张有变化，迟显 21 次最大 19425 ms，PID 257 连续计数 0xe 预期 0x5，D3D11VA slices 6/24。

源停后 SIGINT，caller_stop 退出 0，单核平均/峰值 30.05/112.36%，工作集 28143616 → 53383168 B，图峰值 11918778 B / 22 对象，37843 次预留均释放，workerErrors=0，纯视频无 A/V 漂移。保留 MPP client 12 driver is not ready 和 cleaning misc group。lightdm 已恢复，Xorg 2393507 为 DRM master。

### 2026-12-23 第 40 项 TS/UDP → HDMI + TS/UDP H.264 → H.264 2560×1440p60 12 Mbps CBR 旧 PES 隔离（a24ec5e1，诊断）

为验证跨段迟返 PES，将分支 MediaTsInputSession.cpp 同步至 .229 /home/tang/MediaTranscode，使用 /home/tang/ffmpeg-rkmpp-bfe755c0 在 out/build/rk-release 重编同目录 realtime CLI。[FFmpeg TS 解复用](https://github.com/FFmpeg/FFmpeg/blob/master/libavformat/mpegts.c#L1176-L1185)可在下一起始包返回前一 PES，参考 [GStreamer TS 流清理](https://github.com/GStreamer/gstreamer/blob/main/subprojects/gst-plugins-bad/gst/mpegtsdemux/tsdemux.c)，按所选 PCR PID 实时边界与来源偏移裁定。已有单读者路径使用观察者互斥锁读取一个可选位置，丢弃时由包所有权和预留对象自动释放，不扩队列，不重置预读回放。

命令与上一节 6e83a0d8 旧帧定位完全相同。.174 FFmpeg 31513、35613 各 943 帧退出 0，.229 首包 tcpdump 2412043，CLI 2412146，RKMPP 零拷贝 HDMI 2160p30 NV12 提交 427 → 896。16:00:28.440 识别旧 PES 16422364 < PCR 边界 16448308，PTS 1537500。旧高水位 1536000，新段 PTS 3355902，接收间隔 20221129826 ns。调度序号 837/838 包 PTS 17066666666/37283333333 ns，映射 PTS 15439638718/35656305385 ns，均差 20216666667 ns。发送 38301 报，无过期或恢复请求，最大提交迟到 14173058 ns。VLC 2596 退出 0，14 张抽看 4 张有变化，14 次迟显 14–19279 ms，D3D11VA slices 6/24。

源停后 SIGINT，caller_stop 退出 0，workerErrors=0，边 17 丢 896，单核平均/峰值 26.71/84.21%，工作集 27983872 → 52633600 B，图峰值 11796384 B / 19 对象，38451 次预留均释放。纯视频无 A/V 漂移。保留 MPP client 12 driver is not ready 和 cleaning misc group。lightdm 恢复，Xorg 2417284 为 DRM master。未重复物理拔插，迟显未解决。

### 2026-12-23 Windows TS/UDP → TS/UDP H.264 → H.264 2560×1440p60 12 Mbps CBR 旧 PES 隔离（a24ec5e1，诊断）

Windows Release 全量重建成功。与 6e83a0d8 Windows 显式重启标记复测命令一致，.174 FFmpeg 54140、57070 各 943 帧退出 0。CLI 39020 16:04:50.603 丢弃 origin=16270836、pcr_boundary=16296780、PTS=1537500 的旧包，50.724 generation=2，旧高水位 1536000，新段 PTS 3355959。dumpcap 30684 退出 0，输入 27082/0，回环 30987 报，结束刷新丢 1。第 28160 报输入中断标记，回环未发现 CC 跳变。回环视频 PES 第 27487 报 PTS 1536000，第 28400 报 PTS 3356594 于 50.758584 发出，含 SPS 和 IDR (0000000165b8020157)，未再抢在新时间轴之前发送非 IDR。

16:05:18.567 回到 waiting_for_input 后 Ctrl+C，PowerShell 返回 1，无最终汇总。末次 workerErrors=0，droppedBuffers=0，单核平均/峰值 15.04/63.35%，工作集 96923648 → 259239936 B，峰值 273661952 B，图峰值 22464265 B / 18 对象，纯视频无 A/V 漂移。VLC 39400 退出 0，14 张抽查 4 张有变化，D3D11VA slices 6/24，6 个解码线程。迟显 6 次 12–79 ms、5 次 19229–19236 ms，另 5 次 35342–35409 ms 在 EOF 之后。未覆盖 Windows HDMI。

### 2026-12-23 Windows TS/UDP → TS/UDP H.264 → H.264 2560×1440p60 12 Mbps CBR 解码线程对照（a24ec5e1，未通过）

仅在上节 VLC 命令增加 --avcodec-threads=3，其余 CLI、FFmpeg、dumpcap 命令完全相同。[FFmpeg 帧线程延迟说明](https://github.com/FFmpeg/FFmpeg/blob/master/libavcodec/avcodec.h#L1514-L1516)提示可能存在解码等待，本对照未证明迟显帧数等于线程数减一。.174 FFmpeg 71899、74834 各 943 帧退出 0。CLI 13424 丢弃 PTS 1537500 旧包，16:08:31.463 generation=2，31.597 media_resumed。dumpcap 31536 退出 0，输入 27082/0，回环 31006 报，结束刷新丢 1，未见 CC 跳变。输入中断标记 31.342004，回环恢复首个视频 PES 28365 于 31.503099 携带 SPS 和 IDR。

16:08:59.428 回到 waiting_for_input 后 Ctrl+C，PowerShell 返回 1，无最终汇总。末次 workerErrors=0，droppedBuffers=0，单核平均/峰值 8.69/43.38%，工作集 96899072 → 259084288 B，峰值 273801216 B，图峰值 22464265 B / 17 对象，纯视频无 A/V 漂移。VLC 37084 确认 3 个帧线程和 RTX 4060 D3D11VA，切片警告 6/21，15 张抽查 4 张有变化，退出 0。短迟显 5 次 12–79 ms，长迟显 4 次 19183–19188 ms，EOF 后 3 次 36675–36698 ms。保留默认设置验收要求。

### 2026-12-23 第 37 项 TS/UDP H.264 → HDMI 仅显示（a24ec5e1，预检失败）

```bash
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-ts-direct --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
```

.229 CLI 2456636 解析 input_type=3 后在预检报 Unsupported: Direct display currently supports HDMI or raw RTP input，退出 1，保留 MPP client 12 driver is not ready。未打开收流端口，未启动 FFmpeg、VLC 或运行图，未采到画面、CPU、内存与漂移数据。进程已退出，未停桌面。目标源 .174 shuishan H.264 2560×1440p60，直出无编码码率及 RC。

### 2026-12-23 第 41 项 TS/UDP → HDMI + TS/UDP H.264 → HEVC 2560×1440p60 12 Mbps CBR（4c902a08，未完整验收）

为验证独立 TS 输入规划，分支五份 planner 文件同步至 .229 /home/tang/MediaTranscode，以 /home/tang/ffmpeg-rkmpp-bfe755c0 在 out/build/rk-release 重编同目录 realtime CLI。规划器沿用 [tsdemux](https://gstreamer.freedesktop.org/documentation/mpegtsdemux/tsdemux.html) 的独立节目解复用职责，预检和运行图共用探测、时钟和缓存契约。尚未接通仅显示路径。

```bash
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/hdmi-parallel-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=hdmi-hevc3- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --output-layout mpegts --output-transport udp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output udp://192.168.96.122:62020 --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
```

按第 40 项相同 Python 单次触发方式，ss 确认监听后 printf start > /dev/udp/192.168.130.174/61889，首发结束后 sleep 20 再次独立发流。.174 FFmpeg 113376、116939 各 943 帧退出 0。.229 tcpdump -i eth0 -nn -c 1 'udp and dst port 61884' PID 2475255 仅确认首包，捕获侧丢 64。CLI 2475260 选择 h264_rkmpp → scale_rkrga → hevc_rkmpp 零拷贝，HDMI 2160p30 NV12 提交 426 → 895。保留 Packet corrupt dts=1539000、MPP client 12 driver is not ready 和 cleaning misc group。隔离旧 PTS 1537500，generation=2 接收间隔 20228457201 ns。提交 37688 报，无过期或恢复请求，最大提交迟到 15817168 ns。VLC 10116 识别 HEVC，13 张抽查 4 张有变化，迟显 15 次 13–19371 ms（含 EOF 后 5 次），D3D11VA slices 6/28，退出 0。

源结束后 SIGINT，caller_stop 退出 0。单核平均/峰值 28.51/80.90%，工作集 28495872 → 53129216 B，图峰值 11775975 B / 18 对象，37208 次预留均释放，workerErrors=0，边 17 丢 897。纯视频无 A/V 漂移。lightdm 已恢复，Xorg 2479438 为 DRM master。待目视、拔插及迟显核查。

### 2026-12-23 第 37 项直出准备进度

本地 codex/hdmi-out 的 2f7fdd0e 将首帧硬件表面准备改为接收视频流事实与包时基，RTP 合成和直接显示沿用原时基选择。首次 SCP 连接关闭，校验未通过，未解包。重传四个变更文件并校验 SHA256 后，在 .229 的 /home/tang/MediaTranscode 使用 /home/tang/ffmpeg-rkmpp-bfe755c0 重编，产物 out/build/rk-release/media_transcode_realtime_video_cli 链接成功。Windows 4c902a08 和 2f7fdd0e 均在 out/build/x64-release 完成 VS2026 Release 全量重建。尚需接入 TS 首帧探测与回放、资源规划和显示 DAG，未作上屏验收。

### 2026-12-23 TS 预检回放与首帧检查

8ad5aa7b 为视频预检提供同步只读借用，沿用单次读取和原序回放，按 planner 给出的探测字节数、源包数、选中包数和原有读超时约束。170227ff 抽取解码保留量、首帧设备、SAR、色彩和表面分配检查。参考 [FFmpeg 探测缓存](https://ffmpeg.org/doxygen/trunk/demux_8c_source.html) 和 [解码收发状态机](https://ffmpeg.org/doxygen/trunk/group__lavc__encdec.html)。现有网络路径未传探测器，TS 显示仍需接入实际解码回调、上下文重开及 DAG。

本地 codex/hdmi-out 依次同步上述提交至 .229 /home/tang/MediaTranscode，基础库 /home/tang/ffmpeg-rkmpp-bfe755c0，产物 out/build/rk-release/media_transcode_realtime_video_cli。8ad5aa7b 构建返回 0。170227ff 首次增量构建返回 0 但 nm -C 同时检出新旧校验符号，归档时间早于旧对象。改用 tar -xmzf 更新解包时间，11 步重编后返回 0，仅保留 MediaVideoDecoderProbe 的 readRetention、validateFirstFrame、inspect。Windows 首次构建期间源码变化，退出 1，具体错误未保留。固定 170227ff 后 out/build/x64-release 全量重建返回 0。两端均未计为媒体验收。

### 2026-12-23 第 37 项 TS/UDP H.264 2560×1440p60 → HDMI 直出建图失败

本地 codex/hdmi-out 同步至 .229 /home/tang/MediaTranscode，基础库 /home/tang/ffmpeg-rkmpp-bfe755c0，产物 out/build/rk-release/media_transcode_realtime_video_cli。101d3b50 探测编译成功。0834bf59 接入 DAG 时输入类型未解包，编译失败。f49b7c0a 修正后构建成功。

```bash
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-ts-direct --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
```

沿用第 40 项 Python 单次触发和 20 秒间隔二次发流。tcpdump -i eth0 -nn -c 1 'udp and dst port 61884' PID 2594746，16:48:19.475 监听，19.713 首包，捕获 1、内核丢 0。.174 FFmpeg 269877、273703 各 943 帧 15.70 秒 16885 KiB，退出 0，无再编码及 RC。CLI 2594752 在 20.281 已销毁旧上下文并同设备重开 h264_rkmpp，packet_bytes=11059536 owner_bytes=1288。保留 client 12 driver is not ready 和 InvalidArgument: prepared-input ownership is valid only for raw RTP input。退出 1，早于首次 CPU/RSS 采样，未进入显示，无网络输出或 VLC，无 A/V 漂移。lightdm 已恢复，Xorg 2596811 为 DRM master。

### 2026-12-23 第 37 项 RKMPP TS/UDP H.264 2560×1440p60 → HDMI 2160p30 断流恢复诊断

本地 codex/hdmi-out b25113e9 取消 TS 误用的 RTP 标志，在 .229 /home/tang/MediaTranscode 使用 /home/tang/ffmpeg-rkmpp-bfe755c0 重编 out/build/rk-release/media_transcode_realtime_video_cli 成功。此前 f49b7c0a 的 Windows Release 全量重建成功。

```bash
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-ts-direct --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
```

第 40 项同一 Python 触发方式，间隔 20 秒再发。.174 FFmpeg 295420、298937 各 943 帧 15.70 秒 16885 KiB，TS 8810.4 kbit/s，退出 0。tcpdump -i eth0 -nn -c 1 'udp and dst port 61884' PID 2612158，捕获 1、内核丢 0。CLI 2612160 在 16:53:21.220 监听，21.486 首包，22.054 h264_rkmpp 同设备重开，23.006 关键帧门打开，23.160 首次观察到 4 次提交。DRM PRIME → scale_rkrga 2560×1440 NV12 → DRM 3840×2160p30。未编码、无 RC、VLC 或 A/V 漂移。

提交 427 → 896，49.514 等待，57.542 恢复，generation=2，接收间隔 20219218509 ns。保留 client 12 driver is not ready、Packet corrupt dts=1539000、隔离旧 PTS 1537500。16:54:25.385 再次等待，SIGINT 后 caller_stop 退出 0，停止时 MpegTsDemuxNode 报 Cancelled: FFmpegNodeRuntime output channel closed。单核平均/峰值 11.58/55.03%，工作集 28098560 → 56713216 B，图峰值 5797910 B / 10 对象，22816 次预留全部释放，workerErrors=0，边 7 丢 896，编码包 0。lightdm 已恢复，Xorg 2616514 为 DRM master。待目视及启动阶段帧数核查。

### 2026-12-24 第 37 项 TS/UDP H.264 2560×1440p60 → HDMI 2160p30 启动核查

本地 codex/hdmi-out 9883e603 同步 .229 /home/tang/MediaTranscode，核对变更文件 SHA256，沿用 /home/tang/ffmpeg-rkmpp-bfe755c0 重编 out/build/rk-release/media_transcode_realtime_video_cli 成功。前版 Windows 全量重建超时，重试中断且无 CLI，9883e603 在 out/build/x64-release 全量重建退出 0。

```bash
/usr/bin/ffprobe -v error -select_streams v:0 -show_packets -show_entries packet=pts_time,dts_time,flags -of csv=p=0 /home/tang/Video_weapon_skin_shuishan.mp4
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-ts-direct --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/python3 -c 'import os,socket,sys;s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);s.settimeout(90);s.bind(("192.168.130.174",61889));print("ready",flush=True);d,a=s.recvfrom(32);s.close();sys.exit(1) if (a[0],d)!=("192.168.130.229",b"start") else os.execv(sys.argv[1],sys.argv[1:])' /usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
```

前一日 .174 离线探测经 awk 汇总（管道末端 PID 317789，ffprobe PID 未留存），共 943 包，第 1 包起每 30 包一个关键帧。今日 .229 CLI 2044200 绑定 61884 后 printf start > /dev/udp/192.168.130.174/61889，.174 PID 298630 exec FFmpeg 原码流 943 帧 15.70 秒 8810.4 kbit/s，退出 0。纯视频直出无编码 RC、VLC 和 A/V 漂移。

09:55:45.086 回放 12 包 420421 B，首 PTS 157500，9 包后首关键帧 171000，末包 174000。46.045 开门，提交 93 → 426，边 7 丢 425。09:56:12.520 等待输入，SIGINT 后 caller_stop 退出 0。保留 client 12 driver is not ready 和停止时 MpegTsDemuxNode Cancelled: FFmpegNodeRuntime output channel closed。含等待期单核平均/峰值 4.28/41.88%，工作集 28061696 → 48418816 B，图峰值 5727628 B / 9 对象，15773 次预留全部释放，workerErrors=0。lightdm active，Xorg 2050752 为 DRM master。未目视。源包数与提交及丢弃缓冲合计相差 92，计量对象不同，仍需核对解复用、关键帧门和解码器。项目回放起点晚于 avformat_find_stream_info，[FFmpeg 源码](https://ffmpeg.org/doxygen/trunk/demux_8c_source.html) 显示 nobuffer 跳过探测包缓存，不能据此确定全部差额。

### 2026-12-24 第 37 项 TS/UDP H.264 2560×1440p60 8810.4 kbit/s → HDMI 2160p30 分段核查

本地 codex/hdmi-out 533da93f 同步 .229 /home/tang/MediaTranscode，核对变更文件 SHA256，/home/tang/ffmpeg-rkmpp-bfe755c0 重编 out/build/rk-release/media_transcode_realtime_video_cli 成功。沿用上节完整 CLI、Python 单次触发与 FFmpeg 命令，未运行 ffprobe。.174 PID 322637 发 943 帧、15.70 秒，退出 0。.229 CLI 2063624，10:01:28.663 预检 12 包 420421 B，首 PTS 157500，首关键帧前 9 包，10:01:29.620 门打开。边 4 解复用送出 880，边 5 门后 851，边 6 解码后 851，边 7 滤镜送出 851、显示提交 427、丢弃 424。预检与运行时并非同一会话，MediaTsPreparedInputBuffer::create 克隆快照后关闭预检会话，之前所述回放包没有交给运行时。源端与解复用相差 63，门跳过 29，尚不能把前 63 个全部归为探测消耗。

10:01:56.098 等待，SIGINT 后 caller_stop 退出 0，保留 client 12 driver is not ready 和 MpegTsDemuxNode Cancelled: FFmpegNodeRuntime output channel closed。单核平均/峰值 9.55/41.88%，工作集 28098560 → 48480256 B，图峰值 5727628 B / 9 对象，11480 次预留全部释放，workerErrors=0。纯视频无编码 RC、VLC 或 A/V 漂移。lightdm active，Xorg 2066727 为 DRM master。未目视。

### 2026-12-24 第 37 项 TS/UDP H.264 2560×1440p60 8810.4 kbit/s → HDMI 2160p30 会话交接复测

本地 codex/hdmi-out 56cb8990 将探测会话一次性交给显示图。同步 .229 /home/tang/MediaTranscode，核对归档 SHA256，/home/tang/ffmpeg-rkmpp-bfe755c0 重编 out/build/rk-release/media_transcode_realtime_video_cli 成功。533da93f、56cb8990 均在 out/build/x64-release 完成 Windows 全量重建，退出 0。Windows 未实测上屏。

```bash
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-ts-direct --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/python3 -c 'import os,socket,sys;s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);s.settimeout(90);s.bind(("192.168.130.174",61889));print("ready",flush=True);d,a=s.recvfrom(32);s.close();sys.exit(1) if (a[0],d)!=("192.168.130.229",b"start") else os.execv(sys.argv[1],sys.argv[1:])' /usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
sleep 20
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
```

.229 CLI 2104952 监听后 printf start > /dev/udp/192.168.130.174/61889。.174 PID 368265、371720 各 943 帧 15.70 秒，退出 0。10:12:20.885 同一 12 包预检，21.001 关键帧门打开，间隔 116 ms，上一轮为 957 ms。第一轮提交 453，48.348 等待，56.380 自动恢复，累计提交 922，10:13:24.269 再次等待。解复用送出 1861，门跳过 9 与预检吻合，解码和滤镜各 1852，显示边丢弃 930。源端与解复用计数仍差 25，未证明无损。保留 client 12 driver is not ready、Packet corrupt dts=1539000、旧 PES PTS 1537500 隔离和 SIGINT 时 MpegTsDemuxNode Cancelled: FFmpegNodeRuntime output channel closed。caller_stop 退出 0，单核平均/峰值 11.91/34.59%，工作集 29868032 → 33894400 B，峰值 38395904 B，图峰值 5797910 B / 12 对象，23452 次预留全部释放，workerErrors=0。纯视频无编码 RC、VLC 或 A/V 漂移。lightdm active，Xorg 2109407 为 DRM master。未目视，未做拔插。

### 2026-12-24 第 37 项 TS/UDP H.264 2560×1440p60 8810.4 kbit/s → HDMI 2160p30 收包核查

沿用上节 56cb8990 产物及三条完整命令（含 sleep 20），.229 先执行 `tcpdump -i eth0 -B 16384 -s 0 -w "$cap" 'udp and src host 192.168.130.174 and dst port 61884'`，cap=out/mt-restore-1798078523.pcap。tcpdump 2115572 捕获 27082，过滤器接收 27087，内核丢 0，退出 0。CLI 2115582 监听后 printf start > /dev/udp/192.168.130.174/61889，.174 FFmpeg 380017、384367 各 943 帧 15.70 秒，退出 0。原始码流，无编码 RC、VLC 或 A/V 漂移。

按 Ethernet/IPv4/UDP 逐 188 字节 TS 核对。源端口 37274、35636 各 17290360 B，PID 256 各 943 个视频 PES 起点，PTS 126000 至 1539000，步长均为 1500，带载荷包 CC 未见跳变。10:15:25.833 预检首 PTS 157500 对应第 22 包，前 21 包在回放范围外。首个回放关键帧 PTS 171000，25.927 开门。首轮 previous_high_water=1536000，末两包 1537500 被隔离、1539000 报 Packet corrupt。次轮 raw_pts=126000，接收间隔 20216237945 ns，10:16:01.323 恢复。解复用输出 1861，差 25，其中 21+2 有上述证据，余 2 与第二轮末尾未排空相符，尚无第二轮末包的直接证据。门后 1852、解码后 1852、滤镜后 1852，显示 453 → 922，显示边丢弃 930。未目视。

保留 client 12 driver is not ready 及 SIGINT 时 MpegTsDemuxNode Cancelled: FFmpegNodeRuntime output channel closed。caller_stop 退出 0，单核平均/峰值 11.97/34.59%，工作集 30019584 → 34050048 B，峰值 38113280 B，图峰值 5797910 B / 12 对象，23499 次预留全部释放，workerErrors=0。lightdm active，Xorg 2119727 为 DRM master。

本轮离线解析通过 python3 -c exec 传入，参数为上述抓包路径，未落盘脚本。

```python
import sys,struct
f=open(sys.argv[1],"rb")
assert f.read(4)==bytes.fromhex("d4c3b2a1")
f.read(20)
pts={};cc={};bad={};sizes={}
while True:
 h=f.read(16)
 if not h: break
 b=f.read(struct.unpack("<4I",h)[2])
 u=14+4*(b[14]&15)
 port=int.from_bytes(b[u:u+2],"big")
 d=b[u+8:u+int.from_bytes(b[u+4:u+6],"big")]
 assert len(d)%188==0
 sizes[port]=sizes.get(port,0)+len(d)
 for i in range(0,len(d),188):
  t=d[i:i+188]
  assert t[0]==71 and not t[1]&128
  if not t[3]&16:continue
  k=(port,(t[1]&31)*256+t[2])
  if k in cc and (cc[k]+1)%16!=t[3]%16:bad[k]=bad.get(k,0)+1
  cc[k]=t[3]%16
  if not t[1]&64:continue
  p=t[5+t[4] if t[3]&32 else 4:]
  if p[:3]!=bytes([0,0,1]) or p[3]>>4!=14:continue
  assert p[7]&128
  a,b,c,e,g=p[9:14]
  pts.setdefault(k,[]).append(((a&14)<<29)+(b<<22)+((c&254)<<14)+(e<<7)+(g>>1))
print(sizes,bad)
for k,v in pts.items():print(k,len(v),v[:2],v[21],v[-4:],set(y-x for x,y in zip(v,v[1:])))
```

### 2026-12-24 第 38 项 RKMPP TS/UDP H.264 → HDMI + RTP H.264 2560×1440p60 12 Mbit/s CBR 断流诊断

沿用 56cb8990 产物。实际命令如下。

```bash
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt38 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/mt38.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/python3 -c 'import os,socket,sys;s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);s.settimeout(90);s.bind(("192.168.130.174",61889));print("ready",flush=True);d,a=s.recvfrom(32);s.close();sys.exit(1) if (a[0],d)!=("192.168.130.229",b"start") else os.execv(sys.argv[1],sys.argv[1:])' /usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt38.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt38- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance file:///D:/Code/MyCode/MediaTranscode/out/acceptance/mt38.sdp
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt38b.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt38- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance file:///D:/Code/MyCode/MediaTranscode/out/acceptance/mt38.sdp
```

.229 CLI 2127533 监听后 printf start > /dev/udp/192.168.130.174/61889。两次独立执行相同 Python 触发 FFmpeg，.174 PID 395258、402113 各 943 帧 15.70 秒，退出 0。第一轮生成 SDP，SCP 复制到 VLC 端。VLC 33544 等流 10 秒超时退出 0。第二次 VLC 28780 确认绑定 62020，H264/90000 PT96，6 张截图抽查 181、721 有变化。保留 buffer deadlock prevented、迟显 16 ms、停流 10 秒 EOF 后 5 次迟显 9336–9402 ms、SetThumbNailClip failed 0x800706F4。关闭退出 0。

h264_rkmpp → scale_rkrga → h264_rkmpp 零拷贝。10:19:23.174 等待，10:20:36.997 恢复，HDMI 427 → 896。保留 client 12 driver is not ready、Packet corrupt dts=1539000、旧 PTS 1537500 隔离、cleaning misc group、SIGINT 时 MpegTsDemuxNode Cancelled: FFmpegNodeRuntime output output is closed。caller_stop 退出 0。发送 31635 报，超期、未提交过期及恢复请求均 0，最大提交迟到 13086616 ns。单核平均/峰值 12.39/76.19%，工作集 34160640 → 59539456 B，图峰值 11806573 B / 18 对象，41997 次预留全部释放，workerErrors=0，边 17 丢 896。纯视频无 A/V 漂移。lightdm active，Xorg 2136043 为 DRM master。待目视、物理拔插及迟显核查。

### 2026-12-24 第 39 项 RKMPP TS/UDP H.264 → HDMI + RTP HEVC 2560×1440p60 12 Mbit/s CBR 断流诊断

沿用 56cb8990 产物。实际命令如下。

```bash
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt39 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/mt39.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/python3 -c 'import os,socket,sys;s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);s.settimeout(90);s.bind(("192.168.130.174",61889));print("ready",flush=True);d,a=s.recvfrom(32);s.close();sys.exit(1) if (a[0],d)!=("192.168.130.229",b"start") else os.execv(sys.argv[1],sys.argv[1:])' /usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt39.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt39- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance file:///D:/Code/MyCode/MediaTranscode/out/acceptance/mt39.sdp
```

.229 CLI 2143739 监听后 printf start > /dev/udp/192.168.130.174/61889。两次独立执行相同 Python 触发 FFmpeg，.174 PID 414553、418474 各 943 帧 15.70 秒，退出 0。第一轮生成 SDP，SCP 复制到 VLC 端。VLC 24492 确认绑定 62020，H265/90000 PT96，6 张截图抽查 181、721 有变化。保留 buffer deadlock prevented、迟显 8 ms、停流 10 秒 EOF 后 5 次迟显 9373–9438 ms、SetThumbNailClip failed 0x800706F4。关闭退出 0。

h264_rkmpp → scale_rkrga → hevc_rkmpp 零拷贝。10:24:03.941 等待，10:24:38.840 恢复，HDMI 427 → 896。保留 client 12 driver is not ready、Packet corrupt dts=1539000、旧 PTS 1537500 隔离、cleaning misc group、SIGINT 时 MpegTsDemuxNode Cancelled: FFmpegNodeRuntime output output is closed。caller_stop 退出 0。发送 31530 报，超期、未提交过期及恢复请求均 0，最大提交迟到 18369723 ns。单核平均/峰值 16.82/70.72%，工作集 34152448 → 58953728 B，图峰值 11776058 B / 17 对象，39034 次预留全部释放，workerErrors=0，边 17 丢 896。纯视频无 A/V 漂移。lightdm active，Xorg 2149910 为 DRM master。待目视、物理拔插及迟显核查。

### 2026-12-24 RKMPP 第 42 项 TS/UDP H.264 到 HDMI + TS/RTP H.264 1440p60 12 Mbps CBR 断流诊断

沿用 56cb8990 产物，2560×1440。实际命令如下。

```bash
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt42.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt42- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62020
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt42 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/mt42.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/python3 -c 'import os,socket,sys;s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);s.settimeout(90);s.bind(("192.168.130.174",61889));print("ready",flush=True);d,a=s.recvfrom(32);s.close();sys.exit(1) if (a[0],d)!=("192.168.130.229",b"start") else os.execv(sys.argv[1],sys.argv[1:])' /usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
sleep 20
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
```

VLC 30752 绑定 62020。CLI 2157385 监听后 printf start > /dev/udp/192.168.130.174/61889，.174 FFmpeg 430662、433618 各 943 帧 15.70 秒退出 0。SDP MP2T/90000 PT33。14 张截图抽查 181、721、1801、2341 有变化，不能据此计算独立帧数。迟显 5 次 11–78 ms，另 5 次 19217–19302 ms。SetThumbNailClip failed 0x800706F4，关闭退出 0。

h264_rkmpp → scale_rkrga → h264_rkmpp 零拷贝。10:27:57.258 等待，10:28:05.546 恢复。HDMI 426 → 895。发送 37891 报，超期、未提交过期及恢复请求均 0，最大提交迟到 45610193 ns。单核平均/峰值 29.74/80.85%，工作集 29663232 → 54091776 B，图峰值 11801284 B / 19 对象，37582 次预留全部释放，workerErrors=0，边 17 丢 897。lightdm active，Xorg 2161568 为 DRM master。 保留 client 12 driver is not ready、Packet corrupt dts=1539000、旧 PTS 1537500 隔离、cleaning misc group、SIGINT 时 MpegTsDemuxNode Cancelled: FFmpegNodeRuntime output output is closed。caller_stop 退出 0。纯视频无 A/V 漂移。待目视、拔插和迟显核查。

### 2026-12-24 RKMPP 第 43 项 TS/UDP H.264 到 HDMI + TS/RTP HEVC 1440p60 12 Mbps CBR 断流诊断

沿用 56cb8990 产物，2560×1440。实际命令如下。

```bash
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt43.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt43- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62020
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt43 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/mt43.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/python3 -c 'import os,socket,sys;s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);s.settimeout(90);s.bind(("192.168.130.174",61889));print("ready",flush=True);d,a=s.recvfrom(32);s.close();sys.exit(1) if (a[0],d)!=("192.168.130.229",b"start") else os.execv(sys.argv[1],sys.argv[1:])' /usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
sleep 20
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
```

VLC 33412 绑定 62020。CLI 2167231 监听后 printf start > /dev/udp/192.168.130.174/61889，.174 FFmpeg 442466、445678 各 943 帧 15.70 秒退出 0。SDP MP2T/90000 PT33。18 张截图抽查 181、721、2521、3061，前两张不同，末两张近似，不能推断独立帧数。迟显 10 次，其中 5 次 11–78 ms，5 次 19316–19359 ms。SetThumbNailClip failed 0x800706F4，关闭退出 0。

h264_rkmpp → scale_rkrga → hevc_rkmpp 零拷贝。10:30:51.199 等待，10:30:59.488 恢复。HDMI 427 → 896。发送 37660 报，超期、未提交过期及恢复请求均 0，最大提交迟到 19171642 ns。单核平均/峰值 30.245438/80%，工作集 29532160 → 53710848 B，图峰值 11775975 B / 18 对象，37688 次预留全部释放，workerErrors=0，边 17 丢 896。lightdm active，Xorg 2171403 为 DRM master。 保留 client 12 driver is not ready、Packet corrupt dts=1539000、旧 PTS 1537500 隔离、cleaning misc group、SIGINT 时 MpegTsDemuxNode Cancelled: FFmpegNodeRuntime output output is closed。caller_stop 退出 0。纯视频无 A/V 漂移。待目视、拔插和迟显核查。

### 2026-12-24 RKMPP 第 44 项 TS/UDP H.264 → HDMI + RTSP H.264 2560×1440p60 12 Mbps CBR 断流失败

56cb8990。CLI 监听后由 .229 触发 .174，发布后启动 Windows VLC。

```bash
/home/tang/mediamtx-hdmi-v1.22.1/mediamtx /home/tang/mediamtx-hdmi-v1.22.1/hdmi.yml
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt44 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/python3 -c 'import os,socket,sys;s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);s.settimeout(90);s.bind(("192.168.130.174",61889));print("ready",flush=True);d,a=s.recvfrom(32);s.close();sys.exit(1) if (a[0],d)!=("192.168.130.229",b"start") else os.execv(sys.argv[1],sys.argv[1:])' /usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
printf start >/dev/udp/192.168.130.174/61889
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --rtsp-tcp --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt44.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt44- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtsp://192.168.130.229:8554/hdmi
sleep 20
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
```

MediaMTX 2181881 报 1472 > 1452 重分包，10:35:00 TCP 读 H264，10:35:18 发布端 i/o timeout，关闭读会话。CLI 2182667 在 10:35:20.957 waiting_for_input，10:35:29.139 FileMuxNode av_interleaved_write_frame (rtsp, media delivery) failed: Broken pipe (native=-32)，VideoFilterNode、VideoEncodeNode 等待取消，输出 failed → retired，CLI 退出 1。HDMI 426 → 427 后终止，未目视或拔插。Packet corrupt dts=1539000，ts_retired_pes pts=1537500，MPP client 12 driver is not ready、cleaning misc group。单核均峰 16.365397/58.638743%，工作集 27766784 → 51261440 B，图峰值 11615731 B / 15 对象，18115 次预留全部释放，workerErrors=1，边 16 丢 430，编码包入出各 852，纯视频无 A/V 漂移。

FFmpeg 461093、464032 各 943 帧 15.70 秒退出 0。VLC 20476 截图 1、181、361 动作不同，buffer deadlock prevented，live555 lost 15651 bytes，10 秒无数据 EOF，迟显 10–23 和 9505–9572 ms，SetThumbNailClip 0x800706F4。VLC 与 MediaMTX 关闭退出 0，lightdm active，Xorg 2185800 持有 DRM master。

### 2026-12-24 RKMPP 第 45 项 TS/UDP H.264 → HDMI + RTSP HEVC 2560×1440p60 12 Mbps CBR 断流失败

56cb8990。CLI 监听后由 .229 触发 .174，发布后启动 Windows VLC。

```bash
/home/tang/mediamtx-hdmi-v1.22.1/mediamtx /home/tang/mediamtx-hdmi-v1.22.1/hdmi.yml
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt45 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/python3 -c 'import os,socket,sys;s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);s.settimeout(90);s.bind(("192.168.130.174",61889));print("ready",flush=True);d,a=s.recvfrom(32);s.close();sys.exit(1) if (a[0],d)!=("192.168.130.229",b"start") else os.execv(sys.argv[1],sys.argv[1:])' /usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
printf start >/dev/udp/192.168.130.174/61889
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --rtsp-tcp --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt45.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt45- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtsp://192.168.130.229:8554/hdmi
sleep 20
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
```

MediaMTX 2189821 提示 1472 > 1452 重分包，10:37:20 TCP 读 H265，10:37:31 发布端 i/o timeout。CLI 2190507 在 10:37:33.755 waiting_for_input，10:37:41.942 FileMuxNode av_interleaved_write_frame (rtsp, media delivery) failed: Broken pipe (native=-32)，VideoEncodeNode 等待取消，CLI 退出 1。HDMI 442 → 443 后终止，未目视或拔插。Packet corrupt dts=1539000，ts_retired_pes pts=1537500，MPP client 12 driver is not ready、cleaning misc group。单核均峰 17.076486/84.210526%，工作集 27639808 → 74199040 B，图峰值 11601976 B / 15 对象，18591 次预留全部释放，workerErrors=1，边 16 丢 445，编码包入出各 882，纯视频无 A/V 漂移。

FFmpeg 469931、472897 各 943 帧 15.70 秒退出 0。VLC 31960 加入时首段接近结束，未取得截图，live555 lost 29252 bytes，10 秒无数据 EOF，buffer deadlock prevented。VLC 与 MediaMTX 关闭退出 0，lightdm active，Xorg 2193858 持有 DRM master。

### 2026-12-24 RTSP 发布中断隔离设计与实施

第 44、45 项均在服务器关闭 TCP 后由 FileMuxNode 上报 EPIPE，工作线程主失败触发整图停止。目标为保留同一输出 ID，其他输出继续工作。参考 [FFmpeg FIFO](https://ffmpeg.org/ffmpeg-formats.html#fifo) 的可恢复错误分类与关键帧重启、[RTSP muxer](https://ffmpeg.org/doxygen/trunk/rtspenc_8c_source.html) 的会话生命周期。沿用 DAG 已有复用线程和有界包边，避免额外 FIFO、线程及历史包重放。恢复按视频关键帧到达驱动，无输入时不主动重拨。

090e3cb8 提取输出上下文工厂。7e0228c3 由 planner 按 RTSP 包驻留预算限制恢复 I/O，图校验 TCP 与预算。2078d7e8 在首次写头前复制每轨编码参数和时基，连接错误关闭旧会话，等待时丢弃该分支音视频包。关键帧到达后重建上下文，成功写入才恢复。0220441b 将恢复等待与启动截止时间分开，复用现有输出事件。初始发布失败、非传输错误、收尾失败仍须报告。Windows 与 RKMPP 共享此路径。

仍需核实服务器长时间不可用、慢握手对上游背压的影响、A/V 恢复、重复断线资源趋势及两平台实测。中断依赖 FFmpeg 检查回调，尚无硬实时保证。

### 2026-12-24 RTSP 重连构建记录

Windows 本地 codex/hdmi-out 分别为 2078d7e8 重连和 0220441b 状态上报全量重建，VS2026 Release 871/871 均退出 0。工程依赖取自 3rds/ffmpeg，产物在 out/build/x64-release。未进行 Windows HDMI 实机测试。

RKMPP 从本地对应提交以 git archive 同步更改到 .229 /home/tang/MediaTranscode。沿用 out/build/rk-release、/home/tang/ffmpeg-rkmpp-bfe755c0，目标为该构建目录下的 media_transcode_realtime_video_cli。2078d7e8 的 cmake PID 2231839 最后观测到 159/269。0220441b 差异包已传输，解包与重编命令已排队，断线前未看到启动。以太网断开后 SSH 失联，两个版本均待检查构建日志、进程和真实产物。恢复连接后核对 out/rt2078.tar、out/rt022.tar、out/rt2078-build.log、out/rt022-build.log 并按项清理。未启动新媒体测试。

### 2026-12-24 RKMPP 第 44 项 TS/UDP H.264 → HDMI + RTSP H.264 2560×1440p60 12 Mbps CBR 重连诊断

复用本项原 MediaMTX、CLI、触发和两次 FFmpeg 命令，间隔 20 秒，两次各 943 帧 15.70 秒退出 0。前后两个独立接收端如下。

```bash
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --rtsp-tcp --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt44a.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt44a- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtsp://192.168.130.229:8554/hdmi
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --rtsp-tcp --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt44b.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt44b- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtsp://192.168.130.229:8554/hdmi
```

断线后复查 .229 两个构建日志均完成链接，复查构建退出 0。0220441b 归档校验一致，但应用层头时间 10:47:53 早于前次 2078d7e8 的控制器对象 10:52:53，第二轮仅重编两个 mux 文件。混合产物仅用于诊断。CLI 2272632，FFmpeg 557733、560759，MediaMTX 2271945 于 10:58:55 发布 9fae5a15 超时。10:59:06.176 等待关键帧，07.912 恢复到 513dbe6d，HDMI 426 → 461 → 476 → 896，业务层仅首次 waiting、running 和结束 retired。单核均峰 15.739677/54.166667%，工作集 28020736 → 52072448 B，图峰值 11615731 B / 15 对象，37217 次预留全部释放，workerErrors=0，编码包入出各 1792，边 16 丢 896。Xorg 2277257 恢复 master。

VLC 36232、29432 分别收 3、5 张截图，首尾动作均有变化。首段 lost 15651 bytes，两段均有 buffer deadlock prevented，10 秒无数据 EOF，迟显 10–18 和 9338–9541 ms，SetThumbNailClip 0x800706F4。MediaMTX 1472 > 1452 重新分包。

纯视频无 A/V 漂移。保留 MPP client 12 driver is not ready、cleaning misc group、Packet corrupt dts=1539000、隔离旧 PTS 1537500、RTSP EOF 与 Broken pipe -32。发流结束后对 CLI 发 SIGINT，MpegTsDemuxNode Cancelled: FFmpegNodeRuntime output output is closed，caller_stop 退出 0。VLC 与 MediaMTX 关闭退出 0。未目视或拔插。

### 2026-12-24 RKMPP 第 44 项 TS/UDP H.264 → HDMI + RTSP H.264 2560×1440p60 12 Mbps CBR 重连状态复验

复用本项原 MediaMTX、CLI、触发和两次 FFmpeg 命令，间隔 20 秒，两次各 943 帧 15.70 秒退出 0。前后两个独立接收端如下。

```bash
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --rtsp-tcp --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt44a.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt44a- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtsp://192.168.130.229:8554/hdmi
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --rtsp-tcp --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt44b.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt44b- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtsp://192.168.130.229:8554/hdmi
```

本地 0220441b 已同步到 .229 /home/tang/MediaTranscode，为消除时间戳影响在 out/build/rk-release 强制重编 FileMuxNode 和 MediaRealtimeVideoRunController，基础库 /home/tang/ffmpeg-rkmpp-bfe755c0。7/7 退出 0，media_transcode_realtime_video_cli SHA256 d99b151de5cbbbfb1929771f5a9a3d7a0464515d667561f75c865b1bb0b58f71。

CLI 2285987，FFmpeg 574526、577488，MediaMTX 2285429 发布 426ef560 于 11:02:51 超时。11:03:02.233 等待，03.456 关键帧恢复到 27ac2f56。output_id=1 于 02.347 waiting_for_random_access、03.601 running。等待期间 HDMI 提交 445、452、460、467、475，最终 910。单核均峰 18.462965/85.279188%，工作集 27475968 → 74354688 B，图峰值 11616047 B / 15 对象，37984 次预留全部释放，workerErrors=0，编码包入出各 1822，边 16 丢 912，Xorg 2290057 恢复 master。

VLC 26256、6708 各收 3、4 张截图，首尾均有变化，live555 分别报 lost 15490、1538 bytes，不能直接折算网络丢包。两段均有 buffer deadlock prevented、10 秒无数据 EOF、迟显 10–28 和 9348–9452 ms，第二段另有 862–870 ms，SetThumbNailClip 0x800706F4。MediaMTX 1472 > 1452 重新分包。

纯视频无 A/V 漂移。保留 MPP client 12 driver is not ready、cleaning misc group、Packet corrupt dts=1539000、隔离旧 PTS 1537500、RTSP EOF 与 Broken pipe -32。发流结束后对 CLI 发 SIGINT，MpegTsDemuxNode Cancelled: FFmpegNodeRuntime output output is closed，caller_stop 退出 0。VLC 与 MediaMTX 关闭退出 0。未目视或拔插。

### 2026-12-24 RKMPP 第 45 项 TS/UDP H.264 → HDMI + RTSP HEVC 2560×1440p60 12 Mbps CBR 重连诊断

复用本项原 MediaMTX、CLI、触发和两次 FFmpeg 命令，间隔 20 秒，两次各 943 帧 15.70 秒退出 0。前后两个独立接收端如下。

```bash
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --rtsp-tcp --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt45a.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt45a- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtsp://192.168.130.229:8554/hdmi
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --rtsp-tcp --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt45b.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt45b- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtsp://192.168.130.229:8554/hdmi
```

与第 44 项重连状态复验同一 0220441b 产物。CLI 2294703，FFmpeg 584667、587624，MediaMTX 2294097 发布 08b62b92 于 11:05:21 超时。11:05:31.395 等待，33.121 关键帧恢复到 6541fa22。output_id=1 于 31.518 waiting_for_random_access、33.276 running。等待期间 HDMI 提交 430、437、445、453、460、468、475，最终 895。单核均峰 18.549579/50.261780%，工作集 28012544 → 51871744 B，图峰值 11599143 B / 15 对象，36658 次预留全部释放，workerErrors=0，编码包入出各 1792，边 16 丢 897，Xorg 2298627 恢复 master。

VLC 35004、30492 各收 3、4 张截图，首尾均有变化，首段 live555 lost 9115 bytes。两段均有 buffer deadlock prevented、10 秒无数据 EOF、迟显 9375–9588 ms，第二段另有 11、17 ms，SetThumbNailClip 0x800706F4。MediaMTX 1472 > 1452 重新分包。

纯视频无 A/V 漂移。保留 MPP client 12 driver is not ready、cleaning misc group、Packet corrupt dts=1539000、隔离旧 PTS 1537500、RTSP EOF 与 Broken pipe -32。发流结束后对 CLI 发 SIGINT，MpegTsDemuxNode Cancelled: FFmpegNodeRuntime output output is closed，caller_stop 退出 0。VLC 与 MediaMTX 关闭退出 0。未目视或拔插。

### 2026-12-24 双平台 HDMI 设备枚举验证

6ba1d599 本地 VS2026 Release 全量重建退出 0，产物 out/build/x64-release。两次执行 `D:\Code\MyCode\MediaTranscode\out\build\x64-release\media_transcode_hdmi_devices.exe` 均退出 0，VEN_10DE / DEV_28E0 和 VEN_8086 / DEV_7D55 各报告实例 0，标识相互不同且两次一致，均 disconnected、inactive。WmiMonitorConnectionParams 的两个活动目标类型为 10、11，按 [Microsoft 定义](https://learn.microsoft.com/en-us/windows/win32/api/wingdi/ne-wingdi-displayconfig_video_output_technology) 分别为外接和内嵌 DisplayPort，未列作 HDMI。驱动报告的两个目标不能据此认定对应两个物理插座，待接屏核查。驱动 nvcuda.dll 导出 cuD3D11GetDevice、cuGraphicsD3D11RegisterResource、映射、解映射与注销接口，仍需验证 [CUDA 与 D3D11 资源互操作](https://docs.nvidia.com/cuda/cuda-driver-api/group__CUDA__D3D11.html) 的实际设备匹配和纹理格式。

为验证工具共用入口，本地同提交同步到 .229 /home/tang/MediaTranscode，复用 out/build/rk-release 和 /home/tang/ffmpeg-rkmpp-bfe755c0 重编设备工具退出 0。执行 `/home/tang/MediaTranscode/out/build/rk-release/media_transcode_hdmi_devices`，PID 2309938 退出 0。HDMI-A-1 断开，HDMI-A-2 已连接，19 个模式，当前 3840×2160p30，297000 kHz，CRTC 88，保留 client 12 driver is not ready。未播放媒体或切换模式。

### 2026-12-24 Windows HDMI 显卡匹配与采样能力

de00a1b7 复用 CUDA 驱动加载器，62cbed97 用 [EnumAdapterByLuid](https://learn.microsoft.com/en-us/windows/win32/api/dxgi1_4/nf-dxgi1_4-idxgifactory4-enumadapterbyluid) 将当前拓扑的目标映射到显卡，按 [D3D11CreateDevice](https://learn.microsoft.com/en-us/windows/win32/api/d3d11/nf-d3d11-d3d11createdevice) 显式指定适配器，复用 [CUDA D3D11](https://docs.nvidia.com/cuda/cuda-driver-api/group__CUDA__D3D11.html) 设备查询。LUID 只在当次快照使用，不能作为 port_id 持久化。

本地 VS2026 Release 全量重建退出 0。执行 `D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_hdmi_devices.exe` 退出 0。两个目标均 disconnected、inactive，D3D11 设备创建成功，R8_UNORM 和 R8G8_UNORM 均可作为二维纹理采样。NVIDIA 返回 cuda_device=0，Intel 返回 HardwareUnavailable: cuD3D11GetDevice (native=100)。这些事实尚不能证明纹理可注册或实际显示。禁止将默认显卡代入未匹配目标。

下一步沿用 MediaDecoderOutputAllocationAdapter 的独立解码表面判断和 MediaVideoFrameReadiness 事件，按实际帧尺寸验证两平面纹理映射、复制及解映射。显示线程消费已有有界帧边，GPU 工作完成前保留帧所有权。当前 MediaPresentationVideoPlanner 仍要求同步生产者，MediaPacketPresentationResourcePlanner 仍要求隔离滤镜，Windows 直显链路尚未接通。

同版本从本地同步到 .229 /home/tang/MediaTranscode，为复核条件编译在 out/build/rk-release 重编设备工具，基础库 /home/tang/ffmpeg-rkmpp-bfe755c0。执行 `/home/tang/MediaTranscode/out/build/rk-release/media_transcode_hdmi_devices`，PID 2361342 退出 0，HDMI-A-1 断开，HDMI-A-2 连接，19 个模式，3840×2160p30，CRTC 88。保留 client 12 driver is not ready。

### 2026-12-24 Windows NV12 纹理互操作与第 100 项预检

本地 d04546cb、735faf32 新增双平面传递及设备映射探测，VS2026 Release 全量重建退出 0。参考 [NVIDIA D3D11 示例](https://github.com/NVIDIA/cuda-samples/blob/master/cpp/5_Domain_Specific/simpleD3D11Texture/simpleD3D11Texture.cpp) 和 [CUDA 图形互操作同步规则](https://docs.nvidia.com/cuda/cuda-driver-api/group__CUDA__GRAPHICS.html)。按显卡与 CUDA 上下文匹配创建一对 R8、RG8 采样纹理。两平面一次映射，每次重新取得数组，独立流执行设备到数组复制，解映射并等待完成再归还输入帧。无 CPU 像素中转。显示节点尚未调用此传递方法。

```powershell
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_hdmi_devices.exe
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win-ts-hdmi --input-type mpegts-udp --input udp://192.168.96.122:61884 --mpegts-max-pcr-gap-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --no-audio --hdmi-out win-hdmi-0-~005C~005C~003F~005CPCI~0023VEN_10DE~0026DEV_28E0~0026SUBSYS_35F81043~0026REV_A1~00234~00266AD973D~00260~00260008~0023~007B5B45201D-F2F2-4F3B-85BB-30FF1F953599~007D
```

枚举退出 0。NVIDIA 目标断开、CUDA 设备 0，nv12_block_mapping=1，仅证明按 NV12 描述符确定的最小完整色度块可注册、映射、取得数组、解映射并注销。未复制真实像素。Intel 目标断开，cuD3D11GetDevice native=100，未进入映射。

实时 CLI 退出 1，原始错误 `Unsupported: No hardware packet display backend in this build`。MediaPacketPresentationSource 在打开输入前按 DRM 编译开关拒绝请求。进程在预检阶段退出，未采集 PID、CPU、内存，未启动 FFmpeg 或 VLC，无媒体帧或漂移数据。第 100 项未通过。

### 2026-12-24 第 37 项共享拓扑调整后 TS/UDP H.264 1440p60 → HDMI 4K30 回归中止

3710c816、2fddf7b5 依据解码分配和就绪证据规划可选隔离滤镜。本地 VS2026 Release 全量构建退出 0。为回归借用表面隔离路径，从本地 2fddf7b5 同步到 .229 /home/tang/MediaTranscode，复用 out/build/rk-release 和 /home/tang/ffmpeg-rkmpp-bfe755c0 重编 media_transcode_realtime_video_cli，6/6 退出 0。

```bash
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-ts-direct --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
```

.229 CLI 2430850，监听后触发 .174 发送。控制连接意外中断，FFmpeg PID 和双方退出码未取回，日志止于 305 帧 5.06 秒。HDMI 已提交 128，单核均峰 27.759709/34.408602%，工作集 29929472 → 33447936 B，峰值 38191104 B，workerErrors=0，MPP client 12 driver is not ready。直显无 VLC、音频或 A/V 漂移。重连后已核实进程结束，恢复 lightdm 和 Xorg 2436058 master。未计通过。

### 2026-12-24 第 37 项 TS/UDP H.264 2560×1440p60 → HDMI 3840×2160p30 断流复验

沿用上一节 2fddf7b5 产物与两条命令，.229 CLI 2439241 确认监听后，.174 执行 FFmpeg 两次，中间 sleep 20。PID 746370、748810，各 943 帧 15.70 秒、8810.4 kbit/s，退出 0。原码流直显无编码 RC、VLC 或 A/V 漂移。

第一段 HDMI 提交 454，11:44:40.737 waiting_for_input，11:44:48.600 隔离旧 PTS 1537500，11:44:48.773 media_resumed，最终提交 923，11:45:16.623 再次等待。保留 Packet corrupt dts=1539000、MPP client 12 driver is not ready，SIGINT 时 Cancelled: FFmpegNodeRuntime output channel closed，caller_stop 退出 0。单核均峰 12.096658/34.594595%，工作集 29863936 → 33890304 B，峰值 37961728 B，图峰值 5797910 B / 10 对象，23272 次预留全部释放，workerErrors、errors、压力失败均 0，stalledIntervals=6，边 7 丢 929。两次源端共 1886 帧，提交加丢弃 1852，差额 34 仍待核对。恢复 lightdm，Xorg 2443872 持有 DRM master。未目视或拔插，不计完整通过。

### 2026-12-24 Windows 直显设备规划

本地 codex/hdmi-out 9e7fe125 在 out/build/x64-release 使用 3rds/ffmpeg 全量重建，新增解码设备引用和按物理端口创建 NV12 纹理的规划代码，VS2026 Release 878/878 退出 0。设备引用按 [FFmpeg AVBuffer](https://ffmpeg.org/doxygen/trunk/group__lavu__buffer.html) 规则在解码器移交前持有，纹理通过已有互操作层验证 CUDA 与 D3D11 设备一致性。

运行 D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_hdmi_devices.exe 退出 0。两端口均 disconnected、desktop=inactive。NVIDIA cuda_device=0、nv12_block_mapping=1，Intel cuD3D11GetDevice native=100。仅验证设备枚举和最小块映射。新规划尚未接入呈现节点，实际尺寸纹理、真实帧传输、桌面显示与热插拔待验。

### 2026-12-24 Windows 物理端口独占

本地 codex/hdmi-out 75139005，源码来自当前工作树，依赖 3rds/ffmpeg。为验证 WindowsPortLease 在 out/build/x64-release 全量重建 Release，879/879 退出 0，产物位于同目录。

Linux 以 DRM 接口目录 flock 独占。Windows 采用 [全局对象命名空间](https://learn.microsoft.com/en-us/windows/win32/termserv/kernel-object-namespaces) 与 [CreateEventW](https://learn.microsoft.com/en-us/windows/win32/api/synchapi/nf-synchapi-createeventw)，完整 port_id 的 SHA-256 用于限制对象名长度。规划持有不可继承句柄，先释放纹理和设备再关闭句柄，不依赖线程归属。已有对象返回 WouldBlock，访问被拒保留系统错误。该机制仅协调遵循相同约定的进程。待 Windows 呈现节点接入后验证离线占用、并发争用、异常退出与重新申请。

### 2026-12-24 Windows 全屏窗口

本地 codex/hdmi-out 8b59e14f，工作树源码与 3rds/ffmpeg 依赖，因新增桌面区域探测和窗口线程在 out/build/x64-release 全量重建 Release，880/880 退出 0，产物位于同目录。依据 [DXGI 多线程注意事项](https://learn.microsoft.com/en-us/windows/win32/direct3ddxgi/d3d10-graphics-programming-guide-dxgi) 和 [DestroyWindow 线程约束](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-destroywindow)，每个窗口独立泵送消息，创建线程负责销毁。窗口不接收媒体队列。显示源镜像时拒绝单屏开窗，拓扑或 DPI 变化时隐藏，呈现端需在释放交换链后再释放窗口。

D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_hdmi_devices.exe 退出 0。两个 HDMI 仍离线，NVIDIA 最小块映射成功，Intel cuD3D11GetDevice native=100。未执行活动桌面路径，尚未接入交换链，窗口行为未实测。

### 2026-12-24 Windows DXGI 交换链

本地 codex/hdmi-out d1ea13d8，工作树源码与 3rds/ffmpeg 依赖，新增交换链与适配器重新枚举后在 out/build/x64-release 全量重建 Release，881/881 退出 0，产物位于同目录。按 [DXGI 翻转模型](https://learn.microsoft.com/en-us/windows/win32/direct3ddxgi/dxgi-flip-model) 规划双缓冲，按原适配器 LUID 获取新工厂快照并绑定目标桌面输出。[Present 标志](https://learn.microsoft.com/en-us/windows/win32/direct3ddxgi/dxgi-present) 限定目标屏幕并请求非阻塞提交，区分繁忙、遮挡、拓扑变化和失败。交换链必须先于窗口释放。

D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_hdmi_devices.exe 退出 0。两个 HDMI 离线，NVIDIA cuda_device=0、nv12_block_mapping=1，Intel native=100。未执行交换链创建、绘制或 Present，待接入实际视频节点验证。

### 2026-12-24 第 100 项 TS/UDP H.264 2560×1440p60 8111 kb/s 原码流 → Windows HDMI 离线启动失败

本地 codex/hdmi-out 工作树 2eb3e7bc 加入 NV12 着色器、90836aed 接入呈现节点，3rds/ffmpeg，out/build/x64-release 全量重建并输出 Release，分别 884/884 和 885/885 退出 0。

```
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id win-ts-hdmi --input-type mpegts-udp --input udp://192.168.96.122:61884 --mpegts-max-pcr-gap-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --no-audio --hdmi-out win-hdmi-0-~005C~005C~003F~005CPCI~0023VEN_10DE~0026DEV_28E0~0026SUBSYS_35F81043~0026REV_A1~00234~00266AD973D~00260~00260008~0023~007B5B45201D-F2F2-4F3B-85BB-30FF1F953599~007D
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.96.122:61884?pkt_size=1316'
```

Windows CLI 35176 绑定后累计 CPU 0.05 s，工作集 16588800 B，预检退出 1，来不及取得趋势。Packet corrupt dts=126000，error while decoding MB 55 58, bytestream -16，concealing 5114 DC, 5114 AC, 5114 MV errors in I frame。已打开 h264 hwaccel=cuda，12:23:27.541 报 Unsupported: Display decoder is not in the target frame domain。未到渲染阶段。.174 FFmpeg 906836 单次 943 帧 15.70 s 退出 0。纯视频直显无 VLC、编码 RC 或 A/V 漂移。两端进程均结束，无临时产物，未通过。

### 2026-12-24 第 100 项 TS/UDP H.264 2560×1440p60 8111 kb/s 原码流 → Windows HDMI 色彩预检失败

本地 codex/hdmi-out 757d2597 工作树消除等尺寸直显的缩放请求，3rds/ffmpeg，out/build/x64-release 全量重建并输出 Release，885/885 退出 0。CLI 和发流复用上节完整命令。

CLI 1244 初始累计 CPU 0.03 s、工作集 16568320 B，预检退出 1，未取得趋势。concealing 8894 DC, 8894 AC, 8894 MV errors in I frame。12:29:04.755 CUDA 重开 same_device=1，packet_bytes=5529768 owner_bytes=1364，TS 回放 10 包 379758 B，首 PTS 157500，首关键帧前 9 包，关键帧 PTS 171000。原帧域拒绝消失，现报 Unsupported: Desktop SDR shader requires explicit BT.709 colorimetry。.174 FFmpeg 929943 单次发送 943 帧 15.70 s 退出 0。双方 PID 均已退出，无临时产物。纯视频直显无 VLC、编码 RC 或 A/V 漂移。未验收通过。

```
/usr/bin/ffprobe -v error -select_streams v:0 -show_entries stream=color_range,color_space,color_transfer,color_primaries,chroma_location -of default=nw=1 /home/tang/Video_weapon_skin_shuishan.mp4
/usr/bin/ffmpeg -nostdin -hide_banner -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v copy -bsf:v trace_headers -f null - 2>&1 | grep -E 'video_signal_type_present_flag|colour_description_present_flag|video_full_range_flag|colour_primaries|matrix_coefficients|transfer_characteristics' | sort -u | head
```

原片 range、space、transfer、primaries 均 unknown，chroma_location=left，SPS video_signal_type_present_flag=0。未修改源或推断矩阵。

### 2026-12-24 RKMPP 第 37 项 TS/UDP H.264 2560×1440p60 8111 kb/s 原码流 → HDMI 终端干扰中止

本地 codex/hdmi-out 6f34c75a 相对 c36e9934 的 src、CMakeLists.txt 归档同步至 .229 /home/tang/MediaTranscode。因直显源规划、呈现计数变动在 out/build/rk-release 重编，基础库 /home/tang/ffmpeg-rkmpp-bfe755c0，29/29 退出 0，产物与命令如下。

```
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-ts-direct --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 >/tmp/mt-6f34c75a.run 2>&1 &
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316' & sp=$!; echo SRC=$sp; wait $sp; echo RC=$?
```

.229 CLI 2610006 监听后 .174 FFmpeg 947695 单次 943 帧退出 0。保留 MPP client 12 driver is not ready、filter range unknown → tv、Packet corrupt dts=250500、旧 PTS 249000。CLI 后台进入 T，fg 后主线程 n_tty_read，停止源后 SIGINT 并回车，caller_stop 退出 0，MpegTsDemuxNode Cancelled: FFmpegNodeRuntime output channel closed。最后观测提交 7，边 7 丢 65，进程抽样 CPU 2.8%，工作集 30031872 B，内部 cpuSamples=0 无趋势，图峰值 5785949 B，3125 次预留全部释放。纯视频直显无编码 RC、VLC 或音频漂移。重启 lightdm 确认 Xorg 2614763 为 master。未计通过。

### 2026-12-24 RKMPP 第 37 项 TS/UDP H.264 2560×1440p60 8111 kb/s 原码流 → HDMI 断流恢复诊断

沿用上节 6f34c75a 产物。先确认 .229 CLI 2617503 绑定，再于 .174 启动两次独立发送。

```
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-ts-direct --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null >/tmp/mt-6f34c75a-b.run 2>&1 &
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316' & sp=$!; echo SRC=$sp; wait $sp; echo RC=$?; sleep 20; /usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316' & sp=$!; echo SRC=$sp; wait $sp; echo RC=$?
/usr/bin/ffprobe -v error -select_streams v:0 -show_entries packet=pts,dts,flags -of csv=p=0 /home/tang/Video_weapon_skin_shuishan.mp4 | awk 'NR<=2 || NR==31 || NR>940 || $1!=(NR-1)*1000"" {if(NR<=2||NR==31||NR>940)print NR,$0}'
```

FFmpeg 956462、958902 各 943 帧 15.70 s 退出 0。首帧 drm_prime=1 software_frame=0。12:35:48.786 等待，12:35:56.813 media_resumed，generation=2 间隔 20200262434 ns，12:36:24.665 再次等待。先停止源，SIGINT 后 caller_stop 退出 0。单核均峰 11.980657/34.972678%，273 次采样，工作集 30756864 → 34885632 B，峰值 39350272 B，图峰值 5797910 B / 11 对象，23293 次预留全部释放，workerErrors、errors、压力失败均 0，stalledIntervals=6。保留 MPP client 12 driver is not ready、filter range unknown → tv、Packet corrupt dts=1539000、MpegTsDemuxNode Cancelled: FFmpegNodeRuntime output channel closed。Xorg 2622028 恢复 master。

首段提交 453、边 7 丢 458，共 911。累计提交 922、边 7 丢 930，skipped_connected=0，第二段增量 941。原片第 1、31 包关键帧 PTS 0、30000，末包 942000。按第二段起点 126000 和每帧 1500 个 90 kHz 时钟单位回推，第一段首回放 PTS 157500 前 21 帧，再有 9 包才到关键帧 171000，与首段起播差 30 帧吻合。首段 previous_high_water=1536000，旧 PES 1537500 被隔离，末包 1539000 报损坏。两个末尾各差 2 帧的具体归属尚需逐包核实，不能据此判定网络丢包。无编码 RC、VLC 或 A/V 漂移。未目视或拔插，不计完整通过。

### 2026-12-24 RKMPP 第 37 项 TS/UDP H.264 2560×1440p60 8111 kb/s 原码流 → HDMI 接收边界诊断

沿用 6f34c75a 产物。先在 .229 启动抓包和 CLI，核实绑定后在 .174 发送，源结束并再次等待后向本轮抓包和 CLI 发 SIGINT。

```bash
/usr/sbin/tcpdump -i eth0 -s 0 -w /tmp/mt37c.pcap 'udp and src host 192.168.130.174 and dst port 61884' </dev/null 2>/tmp/mt37c.cap &
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-ts-direct --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null >/tmp/mt37c.run 2>&1 &
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316' & sp=$!; echo SRC=$sp; wait $sp; echo RC=$?; sleep 20; /usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316' & sp=$!; echo SRC=$sp; wait $sp; echo RC=$?
```

.174 FFmpeg 969257、971701 各 943 帧 15.70 s 退出 0。.229 tcpdump 2628253 退出 0，捕获 27082、过滤器报告 27083、内核丢弃 0。源端口 35161、42274 各 17290360 B，重组 TS SHA256 均为 fe618aca811fc8f8a60882a035fca73f01b315b6af2cbf8a32be0ee0b0db9ff2。视频 PID 256 每段 943 个 PES，长度字段均 0，连续计数无跳变，PTS 126000 至 1539000 步长 1500。抓包不证明应用套接字零丢包。

CLI 2628258 首段提交 453、边 7 丢 458，12:38:58.624 等待，12:39:06.652 恢复，generation=2 间隔 20212635351 ns，12:39:34.253 再等待。累计提交 922、边 7 丢 930、skipped_connected=0。单核均峰 11.467342/34.594595%，286 样本，工作集 29958144 → 33718272 B，峰值 38281216 B，图峰值 5797910 B / 11 对象，23463 次预留全部释放，workerErrors、errors、压力失败均 0，stalledIntervals=7。保留 MPP client 12 driver is not ready、filter range unknown → tv、Packet corrupt dts=1539000 和 MpegTsDemuxNode Cancelled: FFmpegNodeRuntime output channel closed。caller_stop 退出 0，Xorg 2632762 恢复 master。视频直显无 VLC、编码 RC 或音频漂移，未目视或插拔，不计通过。

离线对照使用同前缀 ffprobe 2635487，退出 0。保持管道打开时第一段释放 941 包至 PTS 1536000。接入第二段再输出 943 包，前两包属于旧段 1537500（标记 C）、1539000，随后新段 126000 至 1536000。记录 Packet corrupt dts=1539000、DTS 126000 < 1539000 out of order。关闭管道才释放最后 2 包。符合 [FFmpeg MPEG-TS 解封装](https://ffmpeg.org/doxygen/trunk/mpegts_8c_source.html) 和 [H.264 分帧](https://ffmpeg.org/doxygen/trunk/h264__parser_8c_source.html) 的边界等待行为。

首段 943 − 起播前 21 − 回放首关键帧前 9 − 尾部 2 = 911，第二段 943 − 尾部 2 = 941，合计 1852 与提交加队列丢弃一致。生产日志证实第一段高水位 1536000、隔离 1537500、下一代首包 126000，未单独记录旧段 1539000 最终丢弃位置。离线 EOF 与实时 UDP 静默语义不同，不能把静默作为 EOF。

<details><summary>接收端离线解析命令（仅标准输入，未落盘脚本）</summary>

```bash
python3 - <<'PY'
import struct,hashlib
f=open('/tmp/mt37c.pcap','rb')
assert f.read(4)==bytes.fromhex('d4c3b2a1')
f.read(20)
streams={}
while True:
 h=f.read(16)
 if not h:break
 s,u,n,w=struct.unpack('<IIII',h)
 a=f.read(n)
 assert n==w and a[12:14]==b'\x08\x00'
 i=14+4*(a[14]&15)
 src,dst,size=struct.unpack_from('!HHH',a,i)
 b=a[i+8:i+size]
 assert len(b)==size-8 and len(b)%188==0
 streams.setdefault(src,bytearray()).extend(b)
for port,b in streams.items():
 pts=[];cc=[];lens=[]
 for i in range(0,len(b),188):
  t=b[i:i+188]
  assert t[0]==71 and not t[1]&128
  if (t[1]&31)*256+t[2]!=256 or not t[3]&16:continue
  cc.append(t[3]&15)
  if not t[1]&64:continue
  j=5+t[4] if t[3]&32 else 4
  assert t[j:j+3]==b'\0\0\1' and t[j+7]&128
  lens.append(int.from_bytes(t[j+4:j+6],'big'))
  a,c,d,e,g=t[j+9:j+14]
  pts.append(((a&14)<<29)+(c<<22)+((d&254)<<14)+(e<<7)+(g>>1))
 print(port,len(b),hashlib.sha256(b).hexdigest(),len(pts),pts[:2],pts[-3:],set(lens),sum((x+1)%16!=y for x,y in zip(cc,cc[1:])),sum(y-x!=1500 for x,y in zip(pts,pts[1:])))
PY
python3 - <<'PY'
import struct,hashlib
f=open('/tmp/mt37c.pcap','rb')
assert f.read(4)==bytes.fromhex('d4c3b2a1')
f.read(20)
streams={}
while True:
 h=f.read(16)
 if not h:break
 s,u,n,w=struct.unpack('<IIII',h)
 a=f.read(n)
 assert n==w and a[12:14]==b'\x08\x00'
 i=14+4*(a[14]&15)
 src,dst,size=struct.unpack_from('!HHH',a,i)
 b=a[i+8:i+size]
 assert len(b)==size-8 and len(b)%188==0
 streams.setdefault(src,bytearray()).extend(b)
import subprocess,os,select
p=subprocess.Popen(['/home/tang/ffmpeg-rkmpp-bfe755c0/bin/ffprobe','-v','warning','-f','mpegts','-select_streams','v:0','-show_entries','packet=pts,flags','-of','csv=p=0','pipe:0'],stdin=subprocess.PIPE,stdout=subprocess.PIPE)
print('probe',p.pid)
def drain():
 b=bytearray()
 while select.select([p.stdout],[],[],1)[0]:
  chunk=os.read(p.stdout.fileno(),65536)
  if not chunk:break
  b.extend(chunk)
 rows=[x for x in b.splitlines() if x[:1].isdigit()]
 print(len(rows),rows[:3],rows[-3:])
import threading
def send(data):
 p.stdin.write(data)
 p.stdin.flush()
for data in streams.values():
 t=threading.Thread(target=send,args=(data,))
 t.start()
 drain()
 t.join()
p.stdin.close()
drain()
print('exit',p.wait())
PY
```

</details>

### 2026-12-24 RKMPP 第 19 项 RTSP/TCP H.264 2560×1440p60 8111 kb/s 原码流 → HDMI 预检失败

.174 /home/tang/Video_weapon_skin_shuishan.mp4 临时复制到 .229，SHA256 均为 8c6487d7dc5b145ffff637b3f9b083b23e30865afdc16f70ba8803b1076e3316。使用 6f34c75a 产物。先发布再运行直显。

```
/home/tang/mediamtx-hdmi-v1.22.1/mediamtx /home/tang/mediamtx-hdmi-v1.22.1/hdmi.yml
/home/tang/ffmpeg-rkmpp-bfe755c0/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt19-shuishan.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://127.0.0.1:8554/hdmi
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtsp-direct --input-type url --input rtsp://127.0.0.1:8554/hdmi --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
```

MediaMTX 2661650 会话 c0c5295f 已发布单轨 H264，1472 > 1452 触发重分包。CLI 2662316 启动抽样 CPU 0%、RSS 3296 KiB，MPP client 12 driver is not ready，预检 Unsupported: Direct display currently supports HDMI, raw RTP or MPEG-TS/UDP input，退出 1。未发起读取会话、无运行趋势。FFmpeg 2662013 单次 943 帧 15.71 s 退出 0，服务端收到 EOF 后 SIGINT 退出 0。原码流无编码 RC、音频漂移或 VLC，桌面未停止。需扩展现有 URL 输入准备及 DAG 接线，未计通过。

### 2026-12-24 RKMPP 第 10 项 RTP HEVC 2560×1440p60 ABR 12000 kb/s → HDMI 预检失败

.174 从指定原片单次离线派生 HEVC 后实时复制，.229 使用 6f34c75a 产物，先确认 UDP 61884 监听。

```
/usr/bin/ffmpeg -hide_banner -nostdin -n -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -f mp4 /tmp/mt10-shuishan.mp4
/usr/bin/ffprobe -v error -select_streams v:0 -show_entries stream=codec_name,profile,width,height,sample_aspect_ratio,avg_frame_rate,bit_rate,nb_frames,time_base -of default=nw=1 /tmp/mt10-shuishan.mp4; /usr/bin/ffprobe -v error -select_streams v:0 -show_entries packet=pts,dts,flags -of csv=p=0 /tmp/mt10-shuishan.mp4 |awk -F, '$3~/K/{print NR,$0} {a[$1]++} END{print NR,length(a)}'
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-hevc --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null >/tmp/mt10.run 2>&1 &
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt10-shuishan.mp4 -map 0:v:0 -an -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
```

派生 PID 984978 退出 0，x265 无线程池，WPP 与 lookahead-slices 禁用，耗时 1427.30 s，I/P/B=4/186/753，Main SAR 1:1、60/1、实际 11539197 bps，943 个不同 PTS，关键包序号 1、247、497、747。临时文件 SHA256 5f5b21d470dc02ab31f247f80e2e13008fbed006021d949f7a9158f2a1211fec。FFmpeg 1092910 单次发送 943 帧 15.66 s 退出 0。

CLI 2745565 报 MPP client 12 driver is not ready，13:09:21.148 已开 hevc_rkmpp，13:09:24.421 capacity_stop 后退出 1。AllocationFailed: raw RTP capture exhausted shared storage while a probe snapshot was retained。保留 85777101 / 1015116486 B，4212 个数据报占用线上预算 4935170 / 5000000 B，剩余 64830 B 小于下次接收上限 65507 B，probe_active=1。不能推断物理内存不足。首次资源抽样前进程已退出，无 CPU、RSS 趋势、HDMI 提交或音频漂移，直显无 VLC。恢复 lightdm，Xorg 2747540 持有 master。未通过。

### 2026-12-24 RKMPP 第 10 项 RTP HEVC 2560×1440p60 ABR 12000 kb/s → HDMI 首帧边界诊断

本地 codex/hdmi-out 277dfbde 相对 6f34c75a 的改动同步 .229 /home/tang/MediaTranscode，因增加 RTP 快照诊断在 out/build/rk-release 重编 CLI，基础库 /home/tang/ffmpeg-rkmpp-bfe755c0，12/12 退出 0。两 HDMI 端口离线，桌面保持运行。沿用上节派生与发送命令，.174 派生 1105689 耗时 1428.58 s，输出 SHA256 与上轮相同，发送 1224087 共 943 帧，均退出 0。

```bash
f=/tmp/mt10d.run; /usr/sbin/tcpdump -i eth0 -s 0 -w /tmp/mt10d.pcap 'udp and src host 192.168.130.174 and dst portrange 61884-61885' </dev/null 2>/tmp/mt10d.cap & cap=$!; /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-hevc --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null >$f 2>&1 & cp=$!; (while ps -p $cp -o pid=,pcpu=,rss=; do sleep 0.25; done) >/tmp/mt10d.stats & mon=$!; echo CLI=$cp CAP=$cap MON=$mon; sleep 1; ss -lunp|grep 61884; tail -2 $f
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt10-shuishan.mp4 -map 0:v:0 -an -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
```

.229 tcpdump 2846463 收 19604、内核丢弃 0，SIGINT 退出 0。采样 2846465 共 33 次，CLI 2846464 进程累计 CPU 比例 0 → 28.2%，RSS 13732 → 25712 KiB。MPP client 12 driver is not ready。第 300 次探测快照 3921 报，discontinuities=0、skipped_before_key=192、key_timestamp=none、submitted_units=0。4212 报 4935170 B 触达同一边界，retained_bytes=85710933，probe_active=0，NotInitialized: raw RTP preflight capture ended before additional probe evidence，退出 1。与上轮持有快照时不同错误，均未到 HDMI。纯视频直显无 VLC 或音频漂移。

网卡抓到 19599 RTP，943 个 marker，序号无缺口。首包 1318 含 VPS、SPS、PPS，序号 1324 为同一时间戳 2865896496 的 IDR 类型 20。探测器初始模拟 SequenceGap，连续性保护跳过首时间戳。下个 IRAP 类型 21 在第 247 组，序号 6682，累计 6292136 B，超出 5000000 B 预算。未修改预算。

<details><summary>离线解析命令</summary>

```bash
python3 - <<'PY'
import struct
f=open('/tmp/mt10d.pcap','rb')
assert f.read(4)==bytes.fromhex('d4c3b2a1')
f.read(20)
total=0; markers=0; gaps=[]; last=None; keys=set(); count=0
while True:
 h=f.read(16)
 if not h:break
 _,_,n,w=struct.unpack('<IIII',h)
 a=f.read(n)
 assert n==w and a[12:14]==b'\x08\x00'
 i=14+4*(a[14]&15)
 src,dst,size=struct.unpack_from('!HHH',a,i)
 b=a[i+8:i+size]
 assert len(b)==size-8
 total+=len(b)
 if dst==61885:continue
 assert b[0]==128 and b[1]&127==96
 count+=1
 seq,ts=struct.unpack_from('!HI',b,2)
 if last is not None and (seq-last)%65536!=1:gaps.append((last,seq))
 last=seq
 p=b[12:]; typ=(p[0]>>1)&63
 types=[typ]
 if typ==49:types=[p[2]&63] if p[2]&128 else []
 if typ==48:
  types=[];j=2
  while j<len(p):
   types.append((p[j+2]>>1)&63)
   j+=2+int.from_bytes(p[j:j+2],'big')
  assert j==len(p)
 if any(16<=v<=21 for v in types) and ts not in keys:
  keys.add(ts);print('IRAP',markers+1,seq,ts,total,types)
 if b[1]&128:markers+=1
 if count==1:print('start',seq,ts,types)
print('rtp',count,'markers',markers,'gaps',len(gaps),gaps[:4],'wire',total)
PY
```

</details>

### 2026-12-24 RKMPP 第 1 项 RTP H.264 2560×1440p60 8111 kb/s 原码流 → HDMI 离线诊断

本地 codex/hdmi-out 4eb11cd4、a03baa99 分别同步到 .229 /home/tang/MediaTranscode。因 HEVC 首片边界证明及 RTP 受损时间戳处理，在 out/build/rk-release 两次重编并输出 CLI，依赖 /home/tang/ffmpeg-rkmpp-bfe755c0，均 6/6 退出 0。参照 [FFmpeg HEVC parser](https://ffmpeg.org/doxygen/trunk/hevc_2parser_8c_source.html) 的 first_slice_segment_in_pic_flag 与 [RFC 7798](https://www.rfc-editor.org/rfc/rfc7798.html) 的 FU、marker 边界。保留真实缺口保护和原探测预算。

```
f=/tmp/mt1d.run; /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-h264 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null >$f 2>&1 & cp=$!; (while ps -p $cp -o pid=,pcpu=,rss=; do sleep 0.25; done) >$f.stats & mon=$!; echo CLI=$cp MON=$mon; sleep 1; ss -lunp|grep 61884; tail -2 $f
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
```

.229 CLI 2873108，采样 2873109，.174 FFmpeg 1253056 单次 943 帧 15.70 s 退出 0，源机同时离线编码，不作性能验收。快照 24 共 804 报，跳过 29 个非关键单元，提交 5 个后首帧成立。运行时准入 943，clock_wait_packets、markers_without_unit、keyframe_wait_units 均 0，DRM PRIME 输出，未接屏 waiting_device=1、提交 0。停流后继续运行，SIGINT caller_stop 退出 0。MPP client 12 driver is not ready、filter range unknown → tv、Cancelled: RTP runtime receive was stopped。134 样本单核均峰 10.033236/30.107527%，工作集 27291648 B，图峰值 150265167 B / 10 对象，11253 次预留均释放，workerErrors、errors、droppedBuffers 均 0，stalledIntervals=6。纯视频无 VLC、音频漂移、输出编码 RC。未验证接屏和受损续片。

### 2026-12-24 RKMPP 第 10 项 RTP HEVC 2560×1440p60 ABR 12000 kb/s → HDMI 离线复测

使用 a03baa99 产物。派生 1236309 耗时 1429.75 s 退出 0，SHA256 5f5b21d470dc02ab31f247f80e2e13008fbed006021d949f7a9158f2a1211fec 与失败轮一致，实测 11539197 bps。

```
/usr/bin/ffmpeg -hide_banner -nostdin -n -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -f mp4 /tmp/mt10-shuishan.mp4
f=/tmp/mt10e.run; /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-hevc --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null >$f 2>&1 & cp=$!; (while ps -p $cp -o pid=,pcpu=,rss=; do sleep 0.25; done) >$f.stats & mon=$!; echo CLI=$cp MON=$mon; sleep 1; ss -lunp|grep 61884; tail -2 $f
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt10-shuishan.mp4 -map 0:v:0 -an -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
```

.229 CLI 2949134、采样 2949135，.174 FFmpeg 1356717 发 943 帧 15.66 s 退出 0。第 1 个快照 259 报，无中断，跳过 0 个非关键单元，提交 5 个取得首帧。DRM PRIME 输出、运行准入 943，clock_wait_packets、markers_without_unit、keyframe_wait_units 均 0。未接屏 waiting_device=1、提交 0。源停后保持运行，SIGINT caller_stop 退出 0。MPP client 12 driver is not ready、filter range unknown → tv、Cancelled: RTP runtime receive was stopped。113 样本单核均峰 11.888382/29.319372%，工作集 25530368 → 25587712 B，图峰值 9673379 B / 7 对象，9887 次预留均释放，workerErrors、errors、droppedBuffers 均 0，stalledIntervals=5。原 5000000 B 探测预算内完成。纯视频无 VLC、输出编码 RC 或音频漂移。未验收实屏及丢包恢复。

### 2026-12-24 第 19 项共用硬件首帧探测构建

本地 codex/hdmi-out 3de681b7 相对 a03baa99 的源文件同步至 .229 /home/tang/MediaTranscode。为复用 TS 首帧探测编译 out/build/rk-release，基础库 /home/tang/ffmpeg-rkmpp-bfe755c0，5/5 链接 media_transcode_realtime_video_cli，退出 0。仅构建，未验收 RTSP。

### 2026-12-24 第 19 项 RTSP 单视频流预读与 DAG 绑定

沿用 [FFmpeg 解封装](https://ffmpeg.org/doxygen/trunk/group__lavf__decoding.html) 的同会话读取。预检在调用线程使用截止时间和取消信号，按 probeSizeBytes 扣减回放包载荷、边数据、包头及填充；从关键包到首帧的原始包与后续序号一起移交 DemuxNode。运行图由 Demux 申请额度，StreamSplit 转发，直显独立丢弃过期画面。通用探测保留编码参数中的 SAR。

本地 codex/hdmi-out 同步 .229 /home/tang/MediaTranscode，out/build/rk-release，基础库 /home/tang/ffmpeg-rkmpp-bfe755c0。4d3db7f2 预读 180/180，03867206 与 a8262d59 接图和 URL 预检 14/14，3c305ed4 SAR 传递 3/3，重连后日志均到 media_transcode_realtime_video_cli 链接，未取得中断期间退出码。5f8f6ef9 单流绑定在 Windows out/build/x64-release 使用 3rds/ffmpeg 全量构建退出 0，两款 CLI 均存在，保留 WIN32_LEAN_AND_MEAN 重定义警告。尚未据此判定实机通过。

### 2026-12-24 第 19 项 RTSP/TCP H.264 2560×1440p60 8111 kb/s 原码流 → RKMPP HDMI-A-1 建图失败

本地 codex/hdmi-out 5f8f6ef9 同步 .229 /home/tang/MediaTranscode，单视频流绑定重编 out/build/rk-release，基础库 /home/tang/ffmpeg-rkmpp-bfe755c0，138/138 链接 media_transcode_realtime_video_cli 退出 0。三星 U28E590 在 HDMI-A-1，3840×2160p30。使用 .174 /home/tang/Video_weapon_skin_shuishan.mp4 的临时副本，SHA256 8c6487d7dc5b145ffff637b3f9b083b23e30865afdc16f70ba8803b1076e3316。

```bash
/home/tang/mediamtx-hdmi-v1.22.1/mediamtx /home/tang/mediamtx-hdmi-v1.22.1/hdmi.yml
/home/tang/ffmpeg-rkmpp-bfe755c0/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt19-shuishan.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://127.0.0.1:8554/hdmi
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtsp-direct --input-type url --input rtsp://127.0.0.1:8554/hdmi --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-1
```

MediaMTX 3062110 报告 1472 > 1452 重分包。FFmpeg 3063281 单次 943 帧退出 0。CLI 3063608，监控 3063609 每 250 ms 采样共 3 次，CPU 首尾 0%，RSS 16952 → 22280 KiB，样本不足判断趋势。h264_rkmpp 回放重开 same_device=1，packet_bytes=11059536，owner_bytes=1290。建图退出 1，InvalidArgument: prepared-input ownership is valid only for raw RTP input。纯视频直显无 VLC、编码 RC 和 A/V 漂移。MediaMTX 已停，LightDM 已恢复。

### 2026-12-24 第 19 项 RTSP/TCP H.264 2560×1440p60 8111 kb/s 原码流 → RKMPP HDMI-A-1 运行证据，待目视

本地 codex/hdmi-out deab0245 同步 .229 /home/tang/MediaTranscode，仅移除 RTSP 误设的裸 RTP 专用所有权选项。out/build/rk-release，基础库 /home/tang/ffmpeg-rkmpp-bfe755c0，3/3 链接 media_transcode_realtime_video_cli 退出 0。命令和原片同上。

MediaMTX 3070942 报告 1472 > 1452 重分包。FFmpeg 3070962 先发，943 帧退出 0。CLI 3071019 约两秒后加入，首帧 PTS 55500，h264_rkmpp DRM PRIME 763 帧，RGA 输入输出 763 帧，软件帧 0。源端帧数与加入后解码数不可直接相减判丢包。显示边 7 推入 764、取出 378、丢弃 386（含结束控制在内的边计数），上游边 2、5、6 零丢弃。4K30 屏最后采样 completed_commits=375，waiting_device=0，skipped_connected=0。源结束两次 Failed reading RTSP data: End of file，CLI 自然退出 0。

监控 3071020 采样 47 次。CLI 49 个 CPU 样本，整机口径平均 2.96%、峰值 3.78%，单核口径平均 23.69%。工作集 26062848 → 27152384 B，短时样本不能证明长期稳定。载荷额度 8216 次申请与释放，峰值 5727638 B，结束占用 0，压力失败、workerErrors、errors、stalledIntervals 均 0。纯视频直显无编码 RC、VLC 或 A/V 漂移。四个 PID 已退出，LightDM active，Xorg 3073138 恢复 DRM master。缺少现场目视，未判完整通过。

### 2026-12-24 14:43 第 19 项原命令 HDMI-A-1 重发

同 deab0245，命令及规格同上。MediaMTX 3077373 重分包 1472 > 1452，FFmpeg 3077396 943 帧退出 0，CLI 3077412 两次 RTSP EOF 后自然退出 0，监控 3077413 采样 47 次。763 帧 DRM PRIME/RGA，软件帧 0，边 7 丢弃 385，末次采样 376 次提交。整机口径 CPU 平均 2.94%，工作集 26107904 → 27156480 B，额度 8191 对，错误及停滞 0，纯视频无 A/V 漂移。现场反馈“现在没有”，未确认目视。四个 PID 已退出，LightDM 恢复。复查设备工具发现同一 U28E590 现为 HDMI-A-2，A-1 断开，不能据事后枚举推定切换时刻。

### 2026-12-24 第 19 项 RKMPP RTSP/TCP H.264 2560×1440p60 8111 kb/s 原码流 → HDMI-A-2 3840×2160p30，无编码 RC

.229 deab0245，原片同上，14:45:10 发布，CLI 约两秒后加入。现场确认三星屏全屏运动正常，播放中 /sys/kernel/debug/dri/0/summary 确认 Video Port1 ACTIVE，HDMI-A-2 3840×2160p30。

```bash
/home/tang/mediamtx-hdmi-v1.22.1/mediamtx /home/tang/mediamtx-hdmi-v1.22.1/hdmi.yml
/home/tang/ffmpeg-rkmpp-bfe755c0/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt19-shuishan.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://127.0.0.1:8554/hdmi
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtsp-direct --input-type url --input rtsp://127.0.0.1:8554/hdmi --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
```

MediaMTX 3090612 报告 1472 > 1452 重分包。FFmpeg 3090632 发 943 帧退出 0。CLI 3090789 解码和 RGA 各 763 帧 DRM PRIME，软件帧 0，显示边 7 推 764、取 377、丢弃 387，60 fps 输入与 30 Hz 显示不同，末次采样提交 375 次。源停两次 RTSP EOF 后 CLI 自然退出 0。监控 3090790 采样 47 次，CLI 49 个 CPU 样本整机口径平均 3.00%、峰值 3.76%，工作集 26349568 → 27377664 B。额度申请释放均 8225，错误、停滞和额度失败均 0。纯视频直显无 VLC、编码 RC 和 A/V 漂移。进程均已退出，LightDM active，Xorg 3092098 已取回 DRM master。仅确认指定原片单次直显，未证明长稳或外部延迟。

### 2026-12-24 第 20 项 RTSP H.264 → RKMPP HDMI-A-2 + RTP H.264 2560×1440p60 CBR 12000 kb/s 建图失败

.229 deab0245，.174 水扇原片临时副本与第 19 项 SHA256 相同。

```bash
/home/tang/mediamtx-hdmi-v1.22.1/mediamtx /home/tang/mediamtx-hdmi-v1.22.1/hdmi.yml
/home/tang/ffmpeg-rkmpp-bfe755c0/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt20-shuishan.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://127.0.0.1:8554/hdmi
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt20 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/hdmi --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/mt20.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
```

MediaMTX 3101810，FFmpeg 3101992 单次 943 帧退出 0。CLI 3102094 建图退出 1，Unsupported: producer registry lacks a prepared input allocation envelope。未生成 SDP，VLC 未启动。监控 3102095 采样 3 次，CPU 首尾 0%，RSS 17760 → 21912 KiB，不能判定趋势，纯视频无 A/V 漂移。四个 PID 已退出，LightDM active，Xorg 3102650 恢复 DRM master。

### 2026-12-24 第 20 项 HDMI 与 RTP 并发运行，VLC 未见首帧

本地 codex/hdmi-out b7f43523 同步 .229 /home/tang/MediaTranscode，为单视频 URL 选流和载荷容量重编 out/build/rk-release，基础库 /home/tang/ffmpeg-rkmpp-bfe755c0，7/7 链接 media_transcode_realtime_video_cli 退出 0。Windows 3rds/ffmpeg，out/build/x64-release 全量重编退出 0，保留 C4005 警告。选流沿用 [AVStream discard](https://ffmpeg.org/doxygen/trunk/structAVStream.html)，每次成功的 [av_read_frame](https://ffmpeg.org/doxygen/trunk/group__lavf__decoding.html) 只产生一个包，转码使用账本已准入的 videoUnitBytes，直显仍用表面上限。

与上节相同三条命令，按新生成的 SDP 启动接收。
```
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt20.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt20- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance file:///D:/Code/MyCode/MediaTranscode/out/acceptance/mt20.sdp
```

MediaMTX 3145031 重分包 1472 > 1452，FFmpeg 3145049 943 帧退出 0。CLI 3145237 两次 RTSP EOF 后自然退出 0，监控 3145238 采样 48 次。DRM PRIME 解码 762、编码 742，软件帧 0。显示末次 378，边 17 丢弃 384，编码包推弹各 2229。整机口径 CPU 均值 6.21%，工作集 35020800 → 38842368 B，额度 14245 对，错误与停滞 0，无 A/V 漂移。VLC 1116 缓冲 1016 ms 后报 buffer deadlock prevented，无首帧及截图，关窗退出。板端 PID 已退出，LightDM active，Xorg 3147224 取回 DRM master。未通过。

### 2026-12-24 第 20 项提前监听超时

同 b7f43523 和上节命令，先启动 VLC 25548 并确认绑定 62020。SDP 与本轮只差 o= 会话编号。live555 error: no data received in 10s, aborting，无首帧，关窗退出。MediaMTX 3152988 仍重分包，FFmpeg 3153007 943 帧退出 0，CLI 3153096 两次 RTSP EOF，收尾期间已发起恢复桌面，未主动终止 CLI，退出 0。监控 3153097。DRM PRIME 解码 763、编码 743，软件帧 0，显示末次 375，边 17 丢 385，编码包推弹各 2232。CPU 平均 6.26%，工作集 35037184 → 38801408 B，额度 14275 对，错误与停滞 0，无 A/V 漂移。四个 PID 已退出，Xorg 3154264 恢复 DRM master。未通过。

### 2026-12-24 第 20 项并发启动取得 VLC 画面

同 b7f43523 和上述四条命令，并发启动。VLC 6512 绑定 62020，SDP 的 SSRC、H.264 参数与本轮相同。场景图 1、181、361、541 人物动作与特效变化，2560×1440，迟显 22 次，含 877 ms，关窗 SetThumbNailClip failed: 0x800706F4。MediaMTX 3158480 重分包，FFmpeg 3158502 943 帧退出 0，CLI 3158522 两次 RTSP EOF 自然退出 0，监控 3158523 采样 49 次。DRM PRIME 解码 763、编码 743，软件帧 0，末次显示 378，边 17 丢 385，编码包推弹各 2232。CPU 平均 6.59%，工作集 29495296 → 33525760 B，额度 14360 对，错误与停滞 0，无 A/V 漂移。板端 PID 已退出，Xorg 3161180 恢复 DRM master。待拔插和迟显核查。

### 2026-12-24 第 20 项 RTSP H.264 → RKMPP HDMI-A-2 + RTP H.264 2560×1440p60 CBR 12000 kb/s 实物拔插

b7f43523，命令与第 20 项并发启动相同，沿用同参数 CLI SDP，核对本轮 fmtp、SSRC 和 CNAME 一致，o= 编号不同。MediaMTX 3165414 重分包 1472 > 1452，FFmpeg 3165443 943 帧退出 0，CLI 3165457 两次 RTSP EOF 后自然退出 0，监控 3165458 共 48 个样本。MPP 回读 CBR 12000000、60/1、GOP 120。DRM PRIME 解码 763、编码 742，软件帧 0。

15:04:48.291 至 15:04:54.061 采样 waiting_device=1，显示提交保持 30，图内编码包弹出 179 → 1213；54.311 已恢复到 35 次提交，末次 195。现场确认插回后运动恢复。边 17 丢 233，编码包推弹均 2229。CPU 整机口径均值 6.39%、峰值 10.22%，工作集 29405184 → 33476608 B，载荷额度 13804 对，错误、停滞与额度失败均 0。纯视频无 A/V 漂移。

VLC 35284 绑定 62020，Received first picture，2560×1440，场景图 1、181、361、541 动作与特效变化。live555 报 lost 12770 bytes 后扩至 500000，首次 RTCP 同步日志后出现 922 ms 迟显，共 9 次迟显，关窗 SetThumbNailClip failed: 0x800706F4。不能据此判定线路丢包或具体成因。四个板端 PID 已退出，LightDM active，Xorg 3167934 恢复 DRM master。确认物理恢复，接收异常仍待查。

### 2026-12-24 第 20 项双端抓包复现 VLC 截断

b7f43523，命令同第 20 项并发启动，原水扇和上次 CLI 的 SDP。另启动以下抓包。
```
/usr/sbin/tcpdump -ni eth0 -s 0 -w /tmp/mt20.pcap 'udp and dst host 192.168.96.122 and dst portrange 62020-62021'
D:/Wireshark/dumpcap.exe -i 6 -f "udp and src host 192.168.130.229 and dst portrange 62020-62021" -a duration:55 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt20.pcapng -q
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt20.pcapng -d udp.port==62020,rtp -q -z rtp,streams
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt20.pcapng -d udp.port==62020,rtp -T fields -e udp.payload | git hash-object --stdin
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt20.pcap -d udp.port==62020,rtp -T fields -e udp.payload | git hash-object --stdin
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt20.pcapng -d udp.port==62020,rtp -Y 'rtp.seq >=1954 && rtp.seq <=2134' -T fields -e udp.length
```

tcpdump 3179490 与 dumpcap 36792 各捕获 13118 包，捕获丢弃 0。两端有序 UDP 载荷文本 Git 哈希均 6de63dfd127c7240733e5a1b7c243be58d90a1fb，RTP 13114 包无序号缺口，另有 4 个 RTCP 复合包。按 [RFC 6184 FU-A](https://www.rfc-editor.org/rfc/rfc6184#section-5.8)，序号 1954–2134，时间戳 2047260413，起止 7c85/7c45，重组 IDR NAL 为 180×(1480−8−12−2)+(351−8−12−2)+1=262770 B。VLC 3.0.24 PID 7160 的 [live555 截断回调](https://raw.githubusercontent.com/videolan/vlc/3.0.x/modules/access/live555.cpp) 报 lost 12770 bytes，扩容至 500000。数值与原缓冲 250000 的差额完全相符，本次不归因于网络丢包。首个 SR 在 3.065 s，四次 SR 相邻 RTP 与 NTP 增量在 90 kHz 下相符。迟显 9 次最大 881 ms，原因未定。四张场景图动作有变化，关窗 SetThumbNailClip failed: 0x800706F4。

MediaMTX 3179982 报 1472 > 1452 重分包，FFmpeg 3180003 单次 943 帧退出 0。CLI 3180019 自然退出 0，监控 3180020 采样 49 次，CPU 平均 6.58%，工作集 29900800 → 33988608 B，显示提交 377，边 17 丢 386，编码包推弹各 2229，额度 14332 对，错误与停滞 0。纯视频无 A/V 漂移。板端任务退出，LightDM active，Xorg 3181186 取回 DRM master。

### 2026-12-24 第 21 项 RTSP H.264 → RKMPP HDMI-A-2 + RTP HEVC 2560×1440p60 CBR 12000 kb/s 首轮

.229 b7f43523，.174 水扇同一临时副本。

```bash
/home/tang/mediamtx-hdmi-v1.22.1/mediamtx /home/tang/mediamtx-hdmi-v1.22.1/hdmi.yml
/home/tang/ffmpeg-rkmpp-bfe755c0/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt20-shuishan.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://127.0.0.1:8554/hdmi
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt21 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/hdmi --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/mt21.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
```

MediaMTX 3188620 重分包 1472 > 1452。FFmpeg 3188801 单次 943 帧退出 0，CLI 3188970 两次 RTSP EOF 后自然退出 0，监控 3188971 采样 49 次。DRM PRIME 解码 763、编码 744，软件帧 0。显示末次 377，边 17 丢 386，编码包推弹各 2235。CPU 平均 6.80%，工作集 35090432 → 38592512 B，额度 13695 对，错误与停滞 0，无 A/V 漂移。首次检查时 SDP 尚未生成，未启动 VLC，结束后取得 H265/90000 PT 96 的 SDP 供下一轮。四个 PID 已退出，LightDM active，Xorg 3190382 恢复 DRM master。未通过。

### 2026-12-24 第 21 项 HEVC 接收画面复核

同上三条命令与版本，使用首轮生成的 SDP 并发启动接收，复核 VPS/SPS/PPS、SSRC 与 CNAME 一致。
```
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt21.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt21- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance file:///D:/Code/MyCode/MediaTranscode/out/acceptance/mt21.sdp
```

VLC 26940 绑定 62020，收到首帧，2560×1440，场景图 1、181、361、541 动作与特效变化。迟显两次各 12 ms，未见 lost bytes，关窗 SetThumbNailClip failed: 0x800706F4。MediaMTX 3193904 仍重分包，FFmpeg 3193923 发 943 帧退出 0，CLI 3193939 两次 RTSP EOF 自然退出 0，监控 3193940 采样 49 次。MPP 回读 60/1、CBR 12000000、GOP 120。DRM PRIME 解码 763、编码 742，软件帧 0，末次显示 377，边 17 丢 386，编码包推弹各 2229。CPU 平均 6.29%，工作集 29458432 → 33005568 B，额度 14369 对，错误与停滞 0，无 A/V 漂移。四个 PID 已退出，LightDM active，Xorg 3195112 恢复 DRM master。待现场拔插。

### 2026-12-24 第 22 项 RTSP H.264 → RKMPP HDMI-A-2 + TS/UDP H.264 2560×1440p60 CBR 12000 kb/s

.229 b7f43523，.174 水扇同一临时副本，并发启动。

```bash
/home/tang/mediamtx-hdmi-v1.22.1/mediamtx /home/tang/mediamtx-hdmi-v1.22.1/hdmi.yml
/home/tang/ffmpeg-rkmpp-bfe755c0/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt20-shuishan.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://127.0.0.1:8554/hdmi
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt22 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/hdmi --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:62020 --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt22.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt22- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
```

MediaMTX 3200504 重分包 1472 > 1452，FFmpeg 3200694 单次 943 帧退出 0，CLI 3200875 两次 RTSP EOF 自然退出 0，监控 3200876 采样 48 次。DRM PRIME 解码 763、编码 746，软件帧 0，显示末次 379，边 17 丢 384，编码包推弹各 2985。CPU 平均 7.37%，工作集 29102080 → 33087488 B，额度 13946 对，错误与停滞 0，无 A/V 漂移。板端 PID 已退出，LightDM active，Xorg 3201843 恢复 DRM master。

VLC 38352 绑定 62020，收到 2560×1440 首帧，1–721 的五张场景图动作与特效变化，播放迟显 81、64、48、31、14 ms。901 和 1081 在源停后生成，SHA256 相同。关窗后依次出现 stopping current input、Can't read TS packet at 19185400、EOF、26088 至 26025 ms 的五次迟显和 SetThumbNailClip failed: 0x800706F4。不能按直播延迟计算关窗记录。待现场拔插。

### 2026-12-24 第 23 项 RTSP H.264 → RKMPP HDMI-A-2 + TS/UDP HEVC 2560×1440p60 CBR 12000 kb/s

.229 b7f43523，.174 水扇同一临时副本，并发启动。

```bash
/home/tang/mediamtx-hdmi-v1.22.1/mediamtx /home/tang/mediamtx-hdmi-v1.22.1/hdmi.yml
/home/tang/ffmpeg-rkmpp-bfe755c0/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt20-shuishan.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://127.0.0.1:8554/hdmi
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt23 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/hdmi --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:62020 --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt23.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt23- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
```

MediaMTX 3206602 重分包 1472 > 1452，FFmpeg 3206777 单次 943 帧退出 0，CLI 3206847 两次 RTSP EOF 自然退出 0，监控 3206848 采样 48 次。DRM PRIME 解码 763、编码 744，软件帧 0，显示末次 379，边 17 丢 384，编码包推弹各 2980。CPU 平均 7.60%，工作集 29044736 → 32288768 B，额度 14323 对，错误与停滞 0，无 A/V 漂移。板端 PID 已退出，LightDM active，Xorg 3207930 恢复 DRM master。

VLC 33372 绑定 62020，出现 buffer deadlock prevented，随后 2560×1440 场景图 1 至 721 五张有动作与特效变化，721 和 901 哈希相同。关窗 EOF 后五次迟显 24617 至 24555 ms，SetThumbNailClip failed: 0x800706F4。待现场拔插及缓冲异常核查。

### 2026-12-24 第 24 项 RTSP H.264 → RKMPP HDMI-A-2 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s

.229 b7f43523，.174 水扇同一临时副本，并发启动。

```bash
/home/tang/mediamtx-hdmi-v1.22.1/mediamtx /home/tang/mediamtx-hdmi-v1.22.1/hdmi.yml
/home/tang/ffmpeg-rkmpp-bfe755c0/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt20-shuishan.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://127.0.0.1:8554/hdmi
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt24 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/hdmi --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/mt24.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt24.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt24- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62020
```

MediaMTX 3213337 重分包 1472 > 1452，FFmpeg 3213548 单次 943 帧退出 0，CLI 3213825 两次 RTSP EOF 自然退出 0，监控 3213826 采样 49 次。DRM PRIME 解码 763、编码 744，软件帧 0，显示末次 379，边 17 丢 384，编码包推弹各 2980。CPU 平均 7.69%，工作集 29569024 → 33427456 B，额度 14108 对，错误与停滞 0，无 A/V 漂移。板端 PID 已退出，LightDM active，Xorg 3214636 恢复 DRM master。SDP PT 33 MP2T/90000。VLC 38268 收到 2560×1440 首帧，场景图前六张动作变化，最后两张近似，迟显 80、63、46、30、13 ms，关窗 SetThumbNailClip failed: 0x800706F4。待现场拔插。

### 2026-12-24 第 25 项 RTSP H.264 → RKMPP HDMI-A-2 + TS/RTP HEVC 2560×1440p60 CBR 12000 kb/s

.229 b7f43523，.174 水扇同一临时副本，并发启动。

```bash
/home/tang/mediamtx-hdmi-v1.22.1/mediamtx /home/tang/mediamtx-hdmi-v1.22.1/hdmi.yml
/home/tang/ffmpeg-rkmpp-bfe755c0/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt20-shuishan.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://127.0.0.1:8554/hdmi
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt25 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/hdmi --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/mt25.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt25.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt25- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62020
```

MediaMTX 3219748 重分包 1472 > 1452，FFmpeg 3219775 单次 943 帧退出 0，CLI 3219793 两次 RTSP EOF 自然退出 0，监控 3219794 采样 49 次。DRM PRIME 解码 763、编码 743，软件帧 0，显示末次 378，边 17 丢 385，编码包推弹各 2976。CPU 平均 7.49%，工作集 29294592 → 32362496 B，额度 14537 对，错误与停滞 0，无 A/V 漂移。板端 PID 已退出，LightDM active，Xorg 3220962 恢复 DRM master。VLC 37836 收到 2560×1440 首帧，六张场景图动作变化，迟显 78、61、44、28、11 ms，关窗 SetThumbNailClip failed: 0x800706F4。待现场拔插。

### 2026-12-24 第 26 项 RTSP H.264 → RKMPP HDMI-A-2 + RTSP Publish H.264 2560×1440p60 CBR 12000 kb/s

.229 b7f43523，.174 /home/tang/Video_weapon_skin_shuishan.mp4 副本 SHA256 与第 19 项相同。临时配置沿用 hdmi.yml，仅允许本机发布及读取 source、本机发布 hdmi、192.168.96.122 读取 hdmi。

```bash
/home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mt-rtsp-pair.yml
/home/tang/ffmpeg-rkmpp-bfe755c0/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt26-shuishan.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://127.0.0.1:8554/source
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt26 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/source --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --rtsp-tcp --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt26.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt26- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtsp://192.168.130.229:8554/hdmi
```

MediaMTX 3232785 两路径均重分包 1472 > 1452，15:23:54 确认 Windows 读取 hdmi H.264。FFmpeg 3232806 发 943 帧退出 0，CLI 3232819 两次 RTSP EOF 自然退出 0，监控 3232820 采样 47 次。MPP 回读 CBR 12000000、60/1、GOP 120，DRM PRIME 解码和编码各 763，软件帧 0，末次 HDMI 提交 380，边 16 丢 383，编码包推弹各 764。整机 CPU 均值 4.64%，工作集 27545600 → 30146560 B，额度 14398 对，错误与停滞 0，纯视频无 A/V 漂移。四个板端 PID 已退出，LightDM active，Xorg 3233985 恢复 DRM master。VLC 36680 取得三张不同动作图，lost 334 bytes 后扩至 500000，buffer deadlock prevented，迟显 17、16、17 ms，10 秒无数据和 EOF 后另五次 9376 至 9310 ms，关窗 SetThumbNailClip failed: 0x800706F4。待拔插和接收异常核查。

### 2026-12-24 第 27 项 RTSP H.264 → RKMPP HDMI-A-2 + RTSP Publish HEVC 2560×1440p60 CBR 12000 kb/s

.229 b7f43523，.174 /home/tang/Video_weapon_skin_shuishan.mp4 副本 SHA256 与第 19 项相同。临时配置沿用 hdmi.yml，仅允许本机发布及读取 source、本机发布 hdmi、192.168.96.122 读取 hdmi。

```bash
/home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mt-rtsp-pair.yml
/home/tang/ffmpeg-rkmpp-bfe755c0/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt26-shuishan.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://127.0.0.1:8554/source
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt27 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/source --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --rtsp-tcp --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt27.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt27- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtsp://192.168.130.229:8554/hdmi
```

MediaMTX 3239194 两路径均重分包 1472 > 1452，15:25:36 确认 Windows 读取 hdmi H.265。FFmpeg 3239212 发 943 帧退出 0，CLI 3239235 两次 RTSP EOF 自然退出 0，监控 3239236 采样 46 次。MPP 回读 CBR 12000000、60/1、GOP 120，DRM PRIME 解码和编码各 763，软件帧 0，末次 HDMI 提交 379，边 16 丢 384，编码包推弹各 764。整机 CPU 均值 4.57%，工作集 27795456 → 30867456 B，额度 14401 对，错误与停滞 0，纯视频无 A/V 漂移。四个板端 PID 已退出，LightDM active，Xorg 3240392 恢复 DRM master。VLC 24800 收到首帧，四张场景图动作变化，lost 10121 bytes，播放迟显 9 次最高 935 ms，10 秒无数据和 EOF 后另五次 9444 至 9378 ms，关窗 SetThumbNailClip failed: 0x800706F4。待拔插和接收异常核查。

### 2026-12-24 第 28 项 RTSP HEVC → RKMPP HDMI-A-2 2560×1440p60 直显，无输出编码及 RC

.229 b7f43523，.174 水扇原片副本派生 HEVC，SAR 1:1，943 帧，15.716667 秒，两端 SHA256 e00954bcfdd77621b68e9c5fc24a33001426dcf1417acf1df6dbddbf5f2b4021。

```bash
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/mt26-shuishan.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -f mp4 D:/Code/MyCode/MediaTranscode/out/mt28-shuishan.mp4
/home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mt-rtsp-pair.yml
/home/tang/ffmpeg-rkmpp-bfe755c0/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt28-shuishan.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://127.0.0.1:8554/source
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt28 --input-type url --input rtsp://127.0.0.1:8554/source --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
```

MediaMTX 3252639 重分包 1472 > 1452。FFmpeg 3252702 发 943 帧退出 0，CLI 3252722 在发布约 2 秒后启动，两次 RTSP EOF 后自然退出 0。监控 3252723 采样 46 次。DRM PRIME 解码及 RGA 各 693，软件帧 0，显示提交采样从 7 到 338，边 7 丢 349。进程占整机 CPU 平均 3.19%，工作集 23752704 → 25022464 B，额度 6548 对，错误和停滞 0，纯视频无 A/V 漂移。四个进程退出，LightDM active，Xorg 3253924 重新持有 DRM master。仅直显，无 VLC 网络分支，待现场目视。

### 2026-12-24 第 28 项 RTSP HEVC → RKMPP HDMI-A-2 2560×1440p60 现场复核，无输出编码、码率及 RC

.229 b7f43523，.174 水扇原片和派生文件 SHA256 分别与第 19、28 项一致。

```bash
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/mt29-shuishan.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -f mp4 D:/Code/MyCode/MediaTranscode/out/mt29-hevc.mp4
/home/tang/mediamtx-hdmi-v1.22.1/mediamtx /home/tang/mediamtx-hdmi-v1.22.1/hdmi.yml
/home/tang/ffmpeg-rkmpp-bfe755c0/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt29-hevc.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://127.0.0.1:8554/hdmi
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt28 --input-type url --input rtsp://127.0.0.1:8554/hdmi --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
```

现场确认三星屏全屏运动正常。MediaMTX 3266738 重分包 1472 > 1452，FFmpeg 3266769 单次 943 帧退出 0，CLI 3266794 晚约 2 秒接入，RTSP EOF 两次后自然退出 0。监控 3266795 共 46 次，进程占整机 CPU 平均 3.09%，工作集 24055808 → 25284608 B，额度 6894 对，错误与停滞 0。DRM PRIME 解码、RGA 各 693，软件帧 0，显示提交采样 7 → 337，边 7 丢 349。仅视频，无 A/V 漂移及 VLC 分支。四个进程均退出，LightDM active，Xorg 3267929 恢复 DRM master。

### 2026-12-24 第29项 RTSP HEVC → RKMPP HDMI + RTP H.264 2560×1440p60 CBR 12000 kb/s 首轮

.229 b7f43523，原片和派生方式同第 28 项现场复核，VLC 读取本轮 CLI SDP。

```bash
/home/tang/mediamtx-hdmi-v1.22.1/mediamtx /home/tang/mediamtx-hdmi-v1.22.1/hdmi.yml
/home/tang/ffmpeg-rkmpp-bfe755c0/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt29-hevc.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://127.0.0.1:8554/hdmi
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt29 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/hdmi --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/mt29.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt29.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt29- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance file:///D:/Code/MyCode/MediaTranscode/out/acceptance/mt29.sdp
```

MediaMTX 3271180 重分包 1472 > 1452，FFmpeg 3271202 发送 943 帧退出 0，CLI 3271289 两次 RTSP EOF 后自然退出 0，监控 3271290 采样 48 次。MPP CBR 12000000、60/1、GOP 120，DRM PRIME 解码 693、编码 687，软件帧 0，边 17 丢 329。15:34:56.781 提交 321 后开始等待，至 57.534 编码包弹出从 1936 增至 2064，源停前仍在等待。现场插回未见运动恢复，事后接口 connected，需提前拔插重测。CPU 均值 5.95%，工作集 27725824 → 31711232 B，额度 12340 对，错误与停滞 0，纯视频无 A/V 漂移。四个进程退出，LightDM active，Xorg 3272892 恢复 DRM master。VLC 30064 启动 2 秒查询未找到端口，随后有首帧和一张图，迟显 9 ms，关闭时 SetThumbNailClip failed: 0x800706F4。保留 SDP 用于紧接着的同参数复核。

### 2026-12-24 第29项 RTSP HEVC → RKMPP HDMI + RTP H.264 2560×1440p60 CBR 12000 kb/s 现场拔插

同首轮命令，VLC 11140 先用首轮 SDP 绑定 62020，两轮 SDP 去掉 o= 行后 SHA256 一致。VLC 报 no data received in 10s，未获得画面。MediaMTX 3278024 重分包 1472 > 1452，FFmpeg 3278153 发送 943 帧退出 0，CLI 3278174 两次 RTSP EOF 后自然退出 0，监控 3278175 采样 48 次。MPP CBR 12000000、60/1、GOP 120，DRM PRIME 解码 693、编码 684，软件帧 0，边 17 丢 245。15:36:40.669 到 44.429 显示提交停在 44，等待时编码包弹出 267 → 945，44.680 恢复至 46，末次 220，编码包推弹各 2055。现场确认自动恢复运动。CPU 平均 5.89%，工作集 28299264 → 31834112 B，额度 12242 对，错误和停滞 0，纯视频无 A/V 漂移。四个进程退出，LightDM active，Xorg 3279342 恢复 DRM master。待同步启动 VLC 复核。

### 2026-12-24 第29项 RTSP HEVC → RKMPP HDMI + RTP H.264 2560×1440p60 CBR 12000 kb/s 同步启动复核

命令同首轮，VLC 36732 与板端同步启动，绑定 62020，SDP 除 o= 外与本轮一致。收到 2560×1440 首帧，1、181、361、541 四张场景图动作变化，迟显 16、13、13 ms，关窗 SetThumbNailClip failed: 0x800706F4。本轮未拔插，不能证明拔插期间接收连续。

MediaMTX 3282770 重分包 1472 > 1452，FFmpeg 3282940 发送 943 帧退出 0，CLI 3283116 两次 RTSP EOF 后自然退出 0，监控 3283117。MPP CBR 12000000、60/1、GOP 120，DRM PRIME 解码 693、编码 656，软件帧 0，末次显示 334，边 17 丢 359，编码包推弹各 1971。CPU 平均 5.95%，工作集 28291072 → 32636928 B，额度 11768 对，错误与停滞 0，纯视频无 A/V 漂移。四个进程退出，LightDM active，Xorg 3284309 恢复 DRM master。

### 2026-12-24 第29项 RTSP HEVC → RKMPP HDMI + RTP H.264 2560×1440p60 CBR 12000 kb/s 再次同步接收

同首轮命令同步启动，VLC 36856 绑定 62020，SDP 去掉 o= 行后一致，收到首帧及三张不同动作图。live555 lost 22627 bytes，迟显 8 次最高 896 ms，关闭时 SetThumbNailClip failed: 0x800706F4。无双端抓包，不能判定网络丢包。全程采样未见等待设备，不能计入同轮拔插。

MediaMTX 3289026 重分包 1472 > 1452，FFmpeg 3289049 发 943 帧退出 0，CLI 3289065 两次 RTSP EOF 后自然退出 0，监控 3289066。MPP CBR 12000000、60/1、GOP 120，DRM PRIME 解码 693、编码 686，软件帧 0，末次显示 346，边 17 丢 347，编码包推弹各 2061。CPU 平均 5.96%，工作集 28409856 → 31891456 B，额度 12124 对，错误和停滞 0，纯视频无 A/V 漂移。四个进程退出，LightDM active，Xorg 3290233 恢复 DRM master。

### 2026-12-24 第30项 RTSP HEVC → RKMPP HDMI + RTP HEVC 2560×1440p60 CBR 12000 kb/s 首轮

.229 b7f43523，.174 水扇原片与 HEVC 派生文件哈希同第 28 项，VLC 读取本轮 CLI SDP。

```bash
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/mt30-shuishan.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -f mp4 D:/Code/MyCode/MediaTranscode/out/mt30-hevc.mp4
/home/tang/mediamtx-hdmi-v1.22.1/mediamtx /home/tang/mediamtx-hdmi-v1.22.1/hdmi.yml
/home/tang/ffmpeg-rkmpp-bfe755c0/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt30-hevc.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://127.0.0.1:8554/hdmi
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt30 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/hdmi --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/mt30.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt30.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt30- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance file:///D:/Code/MyCode/MediaTranscode/out/acceptance/mt30.sdp
```

MediaMTX 3300071 重分包 1472 > 1452，FFmpeg 3300090 发 943 帧退出 0，CLI 3300277 两次 RTSP EOF 后自然退出 0，监控 3300278。MPP CBR 12000000、60/1、GOP 120，DRM PRIME 解码 693、编码 687，软件帧 0，末次显示 346，边 17 丢 347，编码包推弹各 2064。CPU 平均 5.95%，工作集 27672576 → 31584256 B，额度 12444 对，错误和停滞 0，纯视频无 A/V 漂移。四个进程退出，LightDM active，Xorg 3301508 恢复 DRM master。VLC 33420 绑定 62020，收到首帧，场景图 1、181 动作不同，buffer deadlock prevented，迟显 11 次最高 516 ms，关窗 SetThumbNailClip failed: 0x800706F4。保留本轮 SDP 供同步启动复核。

### 2026-12-24 第30项 RTSP HEVC → RKMPP HDMI + RTP HEVC 2560×1440p60 CBR 12000 kb/s 同步启动复核

同首轮命令同步启动，VLC 28800 绑定 62020，去除 o= 后两轮 SDP 哈希一致。收到首帧及三张不同动作图。EOF 前迟显 10、606、590、579、578、576 ms，未见 lost bytes 或 buffer deadlock prevented，关窗 SetThumbNailClip failed: 0x800706F4。未拔插。

MediaMTX 3305032 重分包 1472 > 1452，FFmpeg 3305048 发 943 帧退出 0，CLI 3305355 两次 RTSP EOF 后自然退出 0，监控 3305356。MPP CBR 12000000、60/1、GOP 120，DRM PRIME 解码 693、编码 657，软件帧 0，末次显示 334，边 17 丢 359，编码包推弹各 1974。CPU 平均 5.84%，工作集 28418048 → 32727040 B，额度 11802 对，错误和停滞 0，纯视频无 A/V 漂移。四个进程退出，LightDM active，Xorg 3306237 恢复 DRM master。

### 2026-12-24 第31项 RTSP HEVC → RKMPP HDMI + TS/UDP H.264 2560×1440p60 CBR 12000 kb/s 首轮

.229 b7f43523，.174 水扇原片和派生文件哈希同第 28 项。

```bash
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/mt31-shuishan.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -f mp4 D:/Code/MyCode/MediaTranscode/out/mt31-hevc.mp4
/home/tang/mediamtx-hdmi-v1.22.1/mediamtx /home/tang/mediamtx-hdmi-v1.22.1/hdmi.yml
/home/tang/ffmpeg-rkmpp-bfe755c0/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt31-hevc.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://127.0.0.1:8554/hdmi
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt31 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/hdmi --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:62020 --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt31.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt31- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
```

MediaMTX 3324323 重分包 1472 > 1452，FFmpeg 3324342 发 943 帧退出 0，CLI 3324358 两次 RTSP EOF 后自然退出 0，监控 3324359。MPP CBR 12000000、60/1、GOP 120，DRM PRIME 解码 693、编码 672，软件帧 0，末次显示 337，边 17 丢 356，编码包推弹 2693/2692，未见逐边终值，差 1 原因待核查。CPU 平均 6.38%，工作集 28319744 → 31141888 B，额度 12067 对，错误和停滞 0，纯视频无 A/V 漂移。四个进程退出，LightDM active，Xorg 3326180 恢复 DRM master。板端 15:47:55.133 发送结束，提交 13715 个数据报、17253512 B，过期及超期 0。VLC 24160 绑定 62020，日志创建时间为 Windows 15:48:02，未收到首帧，关闭后 cannot peek，跨机时差未校准。改为确认监听后再发。

### 2026-12-24 第31项 RTSP HEVC → RKMPP HDMI + TS/UDP H.264 2560×1440p60 CBR 12000 kb/s

.229 b7f43523，.174 水扇原片与 HEVC 派生文件哈希同第 28 项。

```bash
/home/tang/mediamtx-hdmi-v1.22.1/mediamtx /home/tang/mediamtx-hdmi-v1.22.1/hdmi.yml
/home/tang/ffmpeg-rkmpp-bfe755c0/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt31-hevc.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://127.0.0.1:8554/hdmi
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt31 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/hdmi --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:62020 --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt31.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt31- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
```

复测先确认 VLC 27060 绑定 62020，收到首帧，五张场景图动作变化。播放迟显 83、66、50、33、16 ms，关闭后 stopping current input、Can't read TS packet at 16549452、EOF 后另五次 16425 至 16360 ms，SetThumbNailClip failed: 0x800706F4。未拔插。

MediaMTX 3332306 重分包 1472 > 1452，FFmpeg 3332390 发 943 帧退出 0，CLI 3332729 两次 RTSP EOF 后自然退出 0，监控 3332730。MPP CBR 12000000、60/1、GOP 120，DRM PRIME 解码 693、编码 654，软件帧 0，末次显示 332，边 17 丢 361，编码包推弹各 2620，首轮差 1 未复现。CPU 平均 6.83%，工作集 28430336 → 31903744 B，额度 12007 对，错误和停滞 0，纯视频无 A/V 漂移。四个进程退出，LightDM active，Xorg 3333505 恢复 DRM master。

### 2026-12-24 第32项 RTSP HEVC → RKMPP HDMI + TS/UDP HEVC 2560×1440p60 CBR 12000 kb/s

.229 b7f43523，.174 水扇原片与 HEVC 派生文件哈希同第 28 项。

```bash
/home/tang/mediamtx-hdmi-v1.22.1/mediamtx /home/tang/mediamtx-hdmi-v1.22.1/hdmi.yml
/home/tang/ffmpeg-rkmpp-bfe755c0/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt31-hevc.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://127.0.0.1:8554/hdmi
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt32 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/hdmi --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:62020 --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt32.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt32- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
```

先确认 VLC 28952 绑定 62020，收到首帧，五张场景图动作变化。播放迟显 81、64、48、31、14 ms，关闭时 stopping current input、Can't read TS packet at 17365560、EOF 后另五次 14603 至 14537 ms，SetThumbNailClip failed: 0x800706F4。未拔插。

MediaMTX 3338077 重分包 1472 > 1452，FFmpeg 3338242 发 943 帧退出 0，CLI 3338265 两次 RTSP EOF 后自然退出 0，监控 3338266。MPP CBR 12000000、60/1、GOP 120，DRM PRIME 解码 693、编码 686，软件帧 0，末次显示 346，边 17 丢 347，编码包推弹各 2748。CPU 平均 6.90%，工作集 27885568 → 31506432 B，额度 12507 对，错误和停滞 0，纯视频无 A/V 漂移。四个进程退出，LightDM active，Xorg 3339414 恢复 DRM master。

### 2026-12-24 第33项 RTSP HEVC → RKMPP HDMI + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s

.229 b7f43523，.174 水扇原片与 HEVC 派生文件哈希同第 28 项。

```bash
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/mt33-shuishan.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -f mp4 D:/Code/MyCode/MediaTranscode/out/mt33-hevc.mp4
/home/tang/mediamtx-hdmi-v1.22.1/mediamtx /home/tang/mediamtx-hdmi-v1.22.1/hdmi.yml
/home/tang/ffmpeg-rkmpp-bfe755c0/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt33-hevc.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://127.0.0.1:8554/hdmi
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt33 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/hdmi --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/mt33.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt33.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt33- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62020
```

VLC 9912 先绑定 62020，收到首帧，1 至 721 五张图动作不同，721 与 901 哈希相同。迟显 86、69、52、36、19 ms，停止输入后 Can't read TS packet at 17353716，关窗 SetThumbNailClip failed: 0x800706F4。未拔插。

MediaMTX 3349785 重分包 1472 > 1452，FFmpeg 3349850 发 943 帧退出 0，CLI 3350210 两次 RTSP EOF 后自然退出 0，监控 3350211。MPP CBR 12000000、60/1、GOP 120，DRM PRIME 解码 693、编码 688，软件帧 0，末次显示 346，边 17 丢 347。编码包推弹 2757/2756，MediaRuntimeMetricsCollector::includeChannel 按 EncodedPacket 边汇总，差 1 未定位。SDP PT 33 MP2T/90000，预留和提交各 13807 个数据报，17519632 B，过期、取消和提交失败均 0。CPU 平均 7.17%，工作集 27914240 → 32083968 B，额度 12496 对，错误和停滞 0，纯视频无 A/V 漂移。四个进程退出，LightDM active，Xorg 3351012 恢复 DRM master。

### 2026-12-24 第34项 RTSP HEVC → RKMPP HDMI + TS/RTP HEVC 2560×1440p60 CBR 12000 kb/s

.229 b7f43523，.174 水扇原片与 HEVC 派生文件哈希同第 28 项。

```bash
/home/tang/mediamtx-hdmi-v1.22.1/mediamtx /home/tang/mediamtx-hdmi-v1.22.1/hdmi.yml
/home/tang/ffmpeg-rkmpp-bfe755c0/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt33-hevc.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://127.0.0.1:8554/hdmi
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt34 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/hdmi --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/mt34.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt34.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt34- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62020
```

VLC 17924 先绑定 62020，收到首帧，五张图动作不同。迟显 79、62、45、29、12 ms，停止输入后 Can't read TS packet at 16546068，关窗 SetThumbNailClip failed: 0x800706F4。未拔插。

MediaMTX 3357086 重分包 1472 > 1452，FFmpeg 3357251 发 943 帧退出 0，CLI 3357271 两次 RTSP EOF 后自然退出 0，监控 3357272。MPP CBR 12000000、60/1、GOP 120，DRM PRIME 解码 693、编码 656，软件帧 0，末次显示 333，边 17 丢 360。编码包推弹各 2628，SDP PT 33 MP2T/90000，提交 13151 个数据报，16704112 B，超期、过期未交和 would_block 均 0。CPU 平均 6.76%，工作集 28553216 → 32002048 B，额度 11808 对，错误和停滞 0，纯视频无 A/V 漂移。四个进程退出，LightDM active，Xorg 3358368 恢复 DRM master。

### 2026-12-24 第35项 RTSP HEVC → RKMPP HDMI + RTSP Publish H.264 2560×1440p60 CBR 12000 kb/s

.229 b7f43523，.174 水扇原片与 HEVC 派生文件哈希同第 28 项。

```bash
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/mt35-shuishan.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -f mp4 D:/Code/MyCode/MediaTranscode/out/mt35-hevc.mp4
/home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mt-rtsp-pair.yml
/home/tang/ffmpeg-rkmpp-bfe755c0/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt35-hevc.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://127.0.0.1:8554/source
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt35 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/source --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --rtsp-tcp --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt35.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt35- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtsp://192.168.130.229:8554/hdmi
```

临时 MediaMTX 配置从 hdmi.yml 派生，仅本机读写 source 和发布 hdmi，192.168.96.122 读取 hdmi。MediaMTX 3369281 两路重分包 1472 > 1452，16:00:30 确认 TCP 读 H.264。FFmpeg 3369296 发 943 帧退出 0，CLI 3369587 两次 RTSP EOF 后自然退出 0，监控 3369588。MPP CBR 12000000、60/1、GOP 120，DRM PRIME 解码和编码各 693，软件帧 0，末次显示 339，边 16 丢 354，编码包推弹各 694。CPU 平均 4.51%，工作集 25358336 → 28745728 B，额度 12134 对，错误和停滞 0，纯视频无 A/V 漂移。四个进程退出，LightDM active，Xorg 3370481 恢复 DRM master。

VLC 7984 四张场景图动作不同，buffer deadlock prevented，live555 lost 26716 bytes 后扩至 500000。播放迟显 7 次最高 872 ms，10 秒无数据和 EOF 后另五次 9344 至 9277 ms，关窗 SetThumbNailClip failed: 0x800706F4。未拔插。

### 2026-12-24 第36项 RTSP HEVC → RKMPP HDMI + RTSP Publish HEVC 2560×1440p60 CBR 12000 kb/s

.229 b7f43523，.174 水扇原片与 HEVC 派生文件哈希同第 28 项。

```bash
/home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mt-rtsp-pair.yml
/home/tang/ffmpeg-rkmpp-bfe755c0/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt35-hevc.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://127.0.0.1:8554/source
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt36 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/source --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --rtsp-tcp --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt36.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt36- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtsp://192.168.130.229:8554/hdmi
```

沿用第 35 项临时配置。MediaMTX 3374719 两路重分包 1472 > 1452，16:02:06 确认 TCP 读 H.265。FFmpeg 3374734 发 943 帧退出 0，CLI 3374982 两次 RTSP EOF 后自然退出 0，监控 3374983。MPP CBR 12000000、60/1、GOP 120，DRM PRIME 解码和编码各 693，软件帧 0，末次显示 324，边 16 丢 369，编码包推弹各 694。CPU 平均 4.40%，工作集 26107904 → 28979200 B，额度 11516 对，运行时错误计数和停滞 0，纯视频无 A/V 漂移。四个进程退出，LightDM active，Xorg 3376369 恢复 DRM master。

首帧前 MPP 报 pps: invalid pps id 0、nal: parse unit #0 failed ret -1004、H265d: current stream is no right skip it (nil)（跳过提示 68 次），随后 missing ref poc -11、-13、-16、-18。16:02:00.151 首帧 PTS 147000，00.185 首次显示。下列命令查得源关键包在 0、4.166667、8.333333、12.5 秒，CLI 在发布约 2 秒后接入。693 等于 943 减 250，与第二个关键包开始输出相符，仍需查明首帧前参数集和随机接入处理。

`D:/mabs/local64/bin-video/ffprobe.exe -v error -select_streams v:0 -show_entries packet=pts_time,flags -of csv=p=0 D:/Code/MyCode/MediaTranscode/out/mt35-hevc.mp4`

VLC 38352 两张场景图动作不同，buffer deadlock prevented，live555 lost 4576 bytes 后扩至 500000。播放迟显 34、17、22 ms，10 秒无数据和 EOF 后另五次 10941 至 10874 ms，关窗 SetThumbNailClip failed: 0x800706F4。未拔插。

### 2026-12-24 第 36 项 RTSP HEVC → RKMPP HDMI + RTSP Publish HEVC 2560×1440p60 CBR 12000 kb/s 接入复测

bade145d 由 Git 归档同步规划器至 .229 /home/tang/MediaTranscode，因 RTSP 中途接入首帧前 PPS 解析错误在 out/build/rk-release 重编，基础库 /home/tang/ffmpeg-rkmpp-bfe755c0，产物 out/build/rk-release/media_transcode_realtime_video_cli。Windows VS2026 x64 Release 全量构建成功，仍有 C4005，未做 Windows 实机验证。

参考 [GStreamer rtph265depay](https://gstreamer.freedesktop.org/documentation/rtp/rtph265depay.html) 丢包后等待关键帧的边界，单视频 RTSP 中途接入由 planner 复用 PacketStartGate，按 FFmpeg AV_PKT_FLAG_KEY 开门，逐包释放前置非关键包，不额外缓存媒体。原有同步音视频启动窗口保持不变。关键包标志不能排除开放 GOP 前导图像。

首次 SCP 重置，派生时 Permission denied。重传核对原片与派生哈希均一致后，按第 35 项派生命令、第 36 项原命令复测。MediaMTX 3413320 两路重分包 1472 > 1452，16:11:05 发布，07 秒接入，12 秒确认读取 hdmi。FFmpeg 3413379 发 943 帧退出 0，CLI 3413401 两次 RTSP EOF 后自然退出 0，监控 3413402。16:11:09.351 开门，09.372 首包与 09.396 首帧 PTS 均 151389。PPS、parse unit、skip it 均 0，仍报 missing ref poc -11、-13、-16、-18。离线检查第二处参数集后为 CRA 21、RASL 9/8/8/8，需继续检查随机接入时的前导图像处理。

`D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -i D:/Code/MyCode/MediaTranscode/out/mt35-hevc.mp4 -map 0:v:0 -an -c:v copy -bsf:v trace_headers -f null -`

MPP CBR 12000000、60/1、GOP 120，DRM PRIME 解码和编码各 693，软件帧 0，末次显示 345，边 17 丢 348，编码包推弹各 694。CPU 平均 4.36%，工作集 25452544 → 28602368 B，额度 12335 对，错误和停滞 0，纯视频无 A/V 漂移。四个进程退出，LightDM active，Xorg 3414561 恢复 DRM master。VLC 19384 三张不同动作图，live555 lost 4576 bytes，播放迟显 7 次最高 53 ms，10 秒无数据和 EOF 后另五次 10958 至 10892 ms，关窗 SetThumbNailClip failed: 0x800706F4。未拔插。

### 2026-12-24 Windows RTSP HEVC → RTSP Publish HEVC 2560×1440p60 CBR 12000 kb/s 共享路径复核

3a42efaf，VS2026 x64 Release 全量重建成功，C4005 仍在。仅验证共享接入逻辑，无 Windows HDMI。首次传输重置，重传后 .174 原片和第 35 项同命令派生文件哈希均与第 28 项一致。.229 MediaMTX 临时配置仅允许 192.168.96.122 发布及读取 source 和 hdmi。板端同时在编译，不用于性能验收。

```bash
/home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mt-win36.yml
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/mt35-hevc.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://192.168.130.229:8554/source
D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id mtwin36 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://192.168.130.229:8554/source --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout separate --output-transport rtsp --output rtsp://192.168.130.229:8554/hdmi --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --rtsp-tcp --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mtwin36.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtwin36- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtsp://192.168.130.229:8554/hdmi
```

MediaMTX 3450126 确认两路 TCP H.265，已退出。FFmpeg 29172 发 943 帧退出 0，CLI 13632 晚 2 秒启动，首包与 CUDA 首帧 PTS 58500，NVENC CBR 12000000、60/1、GOP 120，软件帧 0，编码包推弹各 694。滤镜提示 range unknown → tv，RTSP 两次 EOF 后自然退出 0。CPU 均值 0.66%，工作集 88965120 → 245940224 B，峰值 255590400 B，额度 8474 对，错误与停滞 0，纯视频无 A/V 漂移。VLC 6512 晚 6 秒启动，四张图动作不同，buffer deadlock prevented，10 秒无数据和 EOF 后迟显 9449 至 9382 ms 五次，关窗 SetThumbNailClip failed: 0x800706F4。

### 2026-12-24 第 36 项 RTSP HEVC → RKMPP HDMI + RTSP Publish HEVC 2560×1440p60 CBR 12000 kb/s 前导图像对照

3a42efaf Git 归档同步至 .229 /home/tang/MediaTranscode，验证首次 CRA 后按 [RFC 7798](https://www.rfc-editor.org/rfc/rfc7798.html) 排除 RASL 的效果。out/build/rk-release 重编成功，基础库 /home/tang/ffmpeg-rkmpp-bfe755c0，产物 out/build/rk-release/media_transcode_realtime_video_cli。第 35 项派生方式、第 36 项原命令和哈希不变。

MediaMTX 3456111 两路重分包 1472 > 1452，16:22:37 发布，39 秒接入，42 秒确认读取 hdmi。FFmpeg 3456125 发 943 帧退出 0，CLI 3456173 两次 RTSP EOF 自然退出 0，监控 3456174。41.149 开门，首包、首帧 PTS 145500。PPS 和跳过提示 0，四条 missing ref 仍在。MPP CBR 12000000、60/1、GOP 120，DRM PRIME 解码和编码各 693，软件帧 0，末次显示 344，边 17 丢 349，编码包推弹各 694。CPU 4.27%，工作集 25030656 → 28332032 B，额度 12174 对，错误与停滞 0，纯视频无 A/V 漂移。四个进程退出，LightDM active，Xorg 3457308 恢复 DRM master。VLC 38132 四张不同图，lost 4576 bytes，播放迟显 9 次最高 43 ms，10 秒无数据和 EOF 后另五次 10936 至 10870 ms，关窗 SetThumbNailClip failed: 0x800706F4。未拔插。

按前次 trace_headers 命令，第二处 CRA 的 POC LSB 250，日志 cur_frm -6，delta_poc_s0_minus1 为 4、1、2、1，依次减去 5、2、3、2 正好得到 -11、-13、-16、-18，四个 used_by_curr_pic_s0_flag 均为 0。.229 日志与 Git 对应 560734e83，mpp/codec/dec/h265/h265d_dpb.c:245、258、276、315、321 与[上游](https://github.com/rockchip-linux/mpp/blob/develop/mpp/codec/dec/h265/h265d_dpb.c)一致，ST_FOLL 也查找并记录缺失，仅 cur_used 为真才据此置 miss_ref_flag。不能据此判定当前 CRA 丢失所需参考。过滤无收益且整包丢弃可能影响附带参数集，撤回实验，保留关键帧门控。

### 2026-12-24 Windows RTSP HEVC → RTSP Publish HEVC 2560×1440p60 CBR 12000 kb/s 撤回过滤复测

29a0bc71，VS2026 x64 Release 全量重建成功，C4005 仍在。命令、临时配置和原片与 3a42efaf Windows 复核一致，.229 仍在编译，不计性能或 HDMI 验收。MediaMTX 3486991 确认两路 TCP H.265，已退出。FFmpeg 12020 发 943 帧退出 0，CLI 9504 晚 2 秒启动，首包与 CUDA 首帧 PTS 226500，NVENC CBR 12000000、60/1、GOP 120，编码包推弹各 694，图内丢弃 0。滤镜提示 range unknown → tv，RTSP 两次 EOF 后自然退出 0。CPU 均值 0.75%，工作集 89186304 → 254668800 B，峰值 255242240 B，额度 8605 对，错误与停滞 0，纯视频无 A/V 漂移。VLC 9924 晚 6 秒启动，四张图动作不同，buffer deadlock prevented，迟显 14 ms 和收尾五次 9434 至 9368 ms，关窗 SetThumbNailClip failed: 0x800706F4。

### 2026-12-24 第 36 项 RTSP HEVC → RKMPP HDMI + RTSP Publish HEVC 2560×1440p60 CBR 12000 kb/s 接收端抓包

29a0bc71 撤回前导图像过滤，src 与 bade145d 一致，保留关键帧门控。Git 归档同步 .229 /home/tang/MediaTranscode，四处恢复文件哈希与本机一致，删除两份实验源码。基础库 /home/tang/ffmpeg-rkmpp-bfe755c0，重编产物 out/build/rk-release/media_transcode_realtime_video_cli。使用第 36 项原命令及同一份水扇 HEVC 文件。Windows 增加以下抓包与解析命令。

```powershell
D:/Wireshark/dumpcap.exe -i "\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}" -f "host 192.168.130.229 and tcp port 8554" -a duration:55 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt36-live.pcapng -q
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt36-live.pcapng -d tcp.port==8554,rtsp -Y 'rtp && tcp.srcport == 8554' -T fields -e rtp.seq -e rtp.timestamp -e rtsp.length -e rtp.marker
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt36-live.pcapng -d tcp.port==8554,rtsp -Y 'rtp.timestamp == 2306357632' -T fields -e rtp.seq -e rtp.payload -e rtp.ext -e rtp.cc -e rtp.padding
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt36-live.pcapng -d tcp.port==8554,rtsp -Y "sdp" -V
```

MediaMTX 3498231 两路重分包 1472 > 1452，16:33:50 发布，52 秒接入，58 秒读取输出。FFmpeg 3498406 发 943 帧退出 0，CLI 3498452 两次 RTSP EOF 后自然退出 0，监控 3498453。54.491 开门，首包与首帧 PTS 148500，未见 PPS 及跳过错误。四条 missing ref 与前次 CRA 未使用的 ST_FOLL 项一致。MPP CBR 12000000、60/1、GOP 120，DRM PRIME 解码和编码各 693，软件帧 0，末次显示 345，边 17 丢 348，编码包推弹各 694。CPU 均值 4.51%，工作集 25473024 → 28237824 B，额度 12333 对，错误和停滞 0，纯视频无 A/V 漂移。四个进程退出，LightDM active，Xorg 3499534 恢复 DRM master。

dumpcap 32348 退出 0，接收侧 RTP 序号 8577–16148 共 7572 个连续。SDP H265/90000 PT 96，无 sprop-max-don-diff。时间戳 2306357632，14534 是聚合包，14535–14712 是同一 IDR_W_RADL 的 178 个 FU，起、中、尾 620193、620113、620153。按 [RFC 7798 §4.4.3](https://www.rfc-editor.org/rfc/rfc7798.html#section-4.4.3) 重组为 177×(1440−3)+(228−3)+2=254576 B。比 [VLC 3.0.24 live555 初始缓冲](https://github.com/videolan/vlc/blob/3.0.24/modules/access/live555.cpp) 多 4576 B，与 VLC 8080 的 lost 4576 bytes 后扩至 500000 吻合。该次截断发生在接收缓冲，不能推广到其他链路或证明无网络重传。三张图动作变化，buffer deadlock prevented，播放迟显 18、11 ms，10 秒无数据和 EOF 后另五次 10925 至 10858 ms，关窗 SetThumbNailClip failed: 0x800706F4。仍待实际拔插。

### RKMPP 46 首测失败（2026-12-24，29a0bc71）

```sh
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/mt46-shuishan.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -f mp4 D:/Code/MyCode/MediaTranscode/out/mt46-hevc.mp4
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt46 --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt46-hevc.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v hevc_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
```

.174 水扇原片派生 HEVC 2560×1440p60，x265 ABR 12000k，943 帧。TS/UDP → HDMI-A-2。CLI 3513908 监听后，.174 FFmpeg 2156967 发完 943 帧，12534.6 kb/s，退出 0。CLI 报 `MPEG-TS video probe replay payload exceeds admission`，另见 MPP client 12 driver is not ready，建图前退出 1。监控 3513909 共 51 次，CPU 峰值 2.9%，RSS 峰值/末值 32376/28628 KiB。间隔 20 秒再发 2160312 退出 0，监听已消失，不能验证恢复。纯视频直显，无 VLC 或音画漂移。已核对进程退出及 lightdm 恢复，Xorg 3516586。

### RKMPP 46 复测仍失败（2026-12-24）

按当前分支 Git 源码 5bca2844、b30a0e2c 依次重编 TS 回放筛选与时长证据。工程 /home/tang/MediaTranscode，基础库 /home/tang/ffmpeg-rkmpp-bfe755c0，构建目录 out/build/rk-release，产物 media_transcode_realtime_video_cli。两名审查者复审 b30a0e2c 均通过。依据 [FFmpeg 解复用关键帧筛选](https://ffmpeg.org/doxygen/trunk/demux_8c_source.html) 和 [逐包时长](https://ffmpeg.org/doxygen/trunk/structAVPacket.html)，原线程按首个保留包确定时长，前导包计入读取限额，释放其所有权，未扩大回放预算。

与首测同一 CLI 和 FFmpeg 命令，仅发一次。CLI 3561611、监控 3561612、FFmpeg 2218148。发送完成退出 0，12534.6 kb/s。跳过 225 包，回放 3 包 191066 字节，首末 PTS 504000、498000。MpegTsDemuxNode 随后报 `MPEG-TS PTS/DTS regression or unwrap failure`，CLI 退出 1，未验证显示与恢复。59 样本 CPU 峰值 2.8%，RSS 峰值/末值 30364/30004 KiB。纯视频无漂移项，无 VLC。lightdm active，Xorg 3564775 恢复 DRM master。

### RKMPP 46 时间戳修订后复测（2026-12-24，待目视和帧率复核）

同上构建路径及依赖，按功能分支 8a83b212、392a9489 重编，分别处理重排和 DTS 缺失。后者双人复审通过，Windows VS2026 Release 全量构建退出 0，有 WIN32_LEAN_AND_MEAN 重定义警告，未验证 Windows 实屏。依据 [FFmpeg 的 AVPacket 时间戳](https://ffmpeg.org/doxygen/trunk/structAVPacket.html) 与 [模差实现](https://ffmpeg.org/doxygen/trunk/mathematics_8c_source.html)，沿用每流每代时钟，只有 DTS 推进解码顺序，PTS 按最近周期对齐，映射失败不提交状态。无新增线程或队列。相邻有效 DTS 超过半周期的恢复未经验证。

392a9489 复用首测命令，TS/UDP HEVC 2560×1440p60，x265 ABR 12000k → HDMI-A-2，无再编码、VLC 或音画漂移。CLI 3588949 监听，监控 3588950。FFmpeg 2255382 和 2259329 各发一遍，均退出 0，12534.6 kb/s。首轮预读跳过 225 包，保留 3 包 191066 字节。16:56:29 已提交 345，16:56:39.229 media_resumed，最终 816。DRM PRIME 解码和 RGA 各 1632，软件帧 0。显示边 7 推入 1632、取出 816、丢弃 816，不能据此认定 60 fps 实屏通过。680 次 ps 采样 CPU 峰值 12.7%，RSS 峰值与末值 31108 KiB，图载荷峰值 5829933 字节，压力失败 0，预留与释放各 26229。源结束后仍监听，核实身份后 kill -INT 3588949，收尾出现 Cancelled: FFmpegNodeRuntime output channel closed，最终 errors=0，退出 0，非自然退出。进程已清，lightdm active，Xorg 3601315 恢复 DRM master。现场错过，待重放。

### RKMPP 47 物理恢复，VLC 首图异常（2026-12-25，392a9489）

.174 水扇原片与第 46 项同哈希，派生 943 帧。TS/UDP HEVC 2560×1440p60 → HDMI-A-2 + RTP H.264 同规格 CBR 12000k。纯视频无音画漂移。

```sh
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/mt47-shuishan.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -f mp4 D:/Code/MyCode/MediaTranscode/out/mt47-hevc.mp4
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt47 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/mt47.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt47-hevc.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v hevc_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
D:/VideoLAN/VLC/vlc.exe --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt47.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt47- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance file:///D:/Code/MyCode/MediaTranscode/out/acceptance/mt47.sdp
D:/VideoLAN/VLC/vlc.exe --intf dummy --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt47c.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt47- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance file:///D:/Code/MyCode/MediaTranscode/out/acceptance/mt47.sdp
```

CLI 3044964，监控 3044965。FFmpeg 2602334、2608189、2612585 分三次单发，均退出 0，12534.6 kb/s。首次生成 SDP，VLC 33044 未确认监听，33300 使用最后一条命令改 mt47b.log，曾监听但第二轮无图。第三轮 VLC 31076 监听 62020，首图 00001 花屏，00181、00361、00541、00721 正常变化。live555 lost 36845 bytes，buffer deadlock prevented，迟到最高 173 ms，未抓包，不能推定网络丢包或接收截断。

直显运行中 DRM 3840×2160@30。第二轮累计 817 次提交，第三轮第 957 次后 10 次 waiting_device=1，期间 encodedPacketsPopped 至少 5729 → 5957，插回现场确认运动恢复，最终 1207 次提交。解码 2575、编码 2573，软件帧 0，边 17 丢弃 1230。668 次 ps 样本 CPU 峰值 21.1%，RSS 峰值/末值 44840/44780 KiB，图载荷峰值 11923144 字节，54536 次预留释放平衡，压力失败 0。源结束仍监听，核实后 kill -INT 3044964 退出 0，errors=0，非自然退出。lightdm active，Xorg 3057291 恢复 DRM master。待抓包复核首图。

### 第 47 项首图复核（2026-12-25，392a9489）

复用上节派生、CLI、两次 FFmpeg 单发及最后一条 VLC 命令，日志改 mt47b.log。第二轮接收前执行以下抓包，按 UDP 长度和负载核查 RTP 头及 FU-A。

```powershell
D:/Wireshark/dumpcap.exe -i 6 -f "src host 192.168.130.229 and dst host 192.168.96.122 and udp dst port 62020" -a duration:45 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt47.pcapng
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt47.pcapng -d udp.port==62020,rtp -T fields -e udp.length -e udp.payload
```

CLI 3068949、监控 3068950、FFmpeg 2632341 和 2638141（均退出 0，12534.6 kb/s）、VLC 3.0.24 PID 32576。HDMI 提交 346 → 817，未拔线。解码 1632、编码 1628、软件帧 0，显示边丢弃 815。409 次 ps 采样 CPU 峰值 27.5%，RSS 峰值/末值 44692/44632 KiB，图载荷峰值 11809636 字节，34157 次预留释放平衡，压力失败 0，纯视频。停源后仍监听，核实后 kill -INT 3068949，退出 0，errors=0，非自然结束。lightdm active，Xorg 3076332 恢复 DRM master。

接收网卡抓到 16370 包，抓包丢弃 0，序号 11865–28234 连续。起始为非 IDR。首次 IDR 的 FU-A 序号 12135–12368，时间戳 0x91c6b933，首尾 7c85/7c45，中间 232 包均为 7c05。按 [RFC 6184 §5.8](https://www.rfc-editor.org/rfc/rfc6184#section-5.8) 重组，1 + Σ(UDP 长度 − 8 − 12 − 2) = 339775 字节。VLC 报 lost 89775 bytes 并扩至 500000，与 [live555 模块](https://github.com/videolan/vlc/blob/3.0.x/modules/access/live555.cpp) 初始容量 250000 的截断量完全一致。首图近黑，第 181 帧截图正常，不能排除非 IDR 起播的影响。前轮 36845 字节未抓包，不外推。保留接收端异常，不修改发送器参数。

### RKMPP 48 现场恢复，待同轮复核（2026-12-25，392a9489）

TS/UDP HEVC → HDMI-A-2 + RTP HEVC 2560×1440p60 CBR 12000k。水扇原片与派生哈希同 47。

```sh
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/mt48-shuishan.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -f mp4 D:/Code/MyCode/MediaTranscode/out/mt48-hevc.mp4
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt48 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/mt48.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt48-hevc.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v hevc_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
D:/VideoLAN/VLC/vlc.exe --intf dummy --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt48c.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt48- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance file:///D:/Code/MyCode/MediaTranscode/out/acceptance/mt48.sdp
D:/Wireshark/dumpcap.exe -i 6 -f "src host 192.168.130.229 and dst host 192.168.96.122 and udp dst port 62020" -a duration:45 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt48c.pcapng
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt48c.pcapng -d udp.port==62020,rtp -T fields -e udp.length -e udp.payload
```

CLI 3088585，监控 3088586，三次 FFmpeg 2660027、2672167、2677161 均完整单发退出 0，12534.6 kb/s。第一轮提交 346。VLC 34100 未确认监听（mt48b.log、mt48.pcapng 空抓），重启 30888 确认 62020 后第二轮抓得 16387 包，序号 11876–28262 连续。11929–12106 为 HEVC 类型 1 FU，178 个分片按 2 + Σ(UDP 长度 − 23) 重组 257919 字节，超过 VLC 250000 容量 7919 字节，与 lost 7919 一致。5 张截图，首张和 361 帧可见不同正常画面。现场报告未拔线，10:19:16 内核 vp1 停用，10:19:21 重启 3840×2160p30，原因未定。停源期间接口 connected，提交 730 等待，第三次发流 10:19:54.870 恢复 731。

第三轮现场拔插，内核 10:19:58 停用、10:20:00 重启。提交 830 后等待 2.508 秒，期间编码包弹出 5505 → 5910，恢复采样 837，最终 1125，现场确认运动恢复。第三轮无同步 VLC 截图及抓包。纯视频，解码 2575、编码 2571、软件帧 0，边 17 丢弃 1167。711 次 ps 采样 CPU 峰值 28.6%，RSS 峰值/末值 44996/44996 KiB，图载荷峰值 11789745 字节，55812 次预留释放平衡，压力失败 0。停源后仍运行，核实后 kill -INT 3088585，退出 0，errors=0，非自然退出。lightdm active，Xorg 3101512 恢复 DRM master。

### RKMPP 49 同轮拔插恢复（2026-12-25，392a9489）

TS/UDP HEVC → HDMI-A-2 + TS/UDP H.264 2560×1440p60 CBR 12000k。水扇原片与第 47 项派生哈希一致。

```sh
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/mt49-shuishan.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -f mp4 D:/Code/MyCode/MediaTranscode/out/mt49-hevc.mp4
D:/VideoLAN/VLC/vlc.exe --intf dummy --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt49.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt49- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt49 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:62020 --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt49-hevc.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v hevc_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
```

VLC 30016 先监听 62020，CLI 3115018 绑定 61884，监控 3115019，FFmpeg 2701476 单次发完 943 帧，12534.6 kb/s，退出 0。10:24:34.839 提交 115 等待，11 次采样中 encodedPacketsPopped 950 → 1554，10:24:37.598 恢复至 119，最终 260。现场再次明确确认拔插后运动恢复。VLC 同轮前 6 张截图均可辨认且动作变化，停源后另有 4 张截图（1081–1621）哈希相同，不计为运动证据，日志末尾不完整，截图编号不代表独立编码帧数，未证明零丢包。纯视频无音画漂移项。

DRM PRIME 解码 689、编码 688，软件帧 0。边 17 丢弃 289，编码包推入和弹出均 2756。159 次 ps 采样 CPU 峰值 30.8%，RSS 峰值/末值 44320/44320 KiB。图载荷峰值 11697392 字节，13786 次预留释放平衡，压力失败 0。源结束仍监听，核实后 kill -INT 3115018，退出 0，errors=0，非自然结束。lightdm active，Xorg 3118083 恢复 DRM master。尚未单独验证停源再发和长时延迟。

### RKMPP 50 同轮拔插及停源再发恢复（2026-12-25，392a9489）

TS/UDP HEVC → HDMI-A-2 + TS/UDP HEVC 2560×1440p60 CBR 12000k。水扇原片及派生哈希同 47。

```sh
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/mt50-shuishan.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -f mp4 D:/Code/MyCode/MediaTranscode/out/mt50-hevc.mp4
D:/VideoLAN/VLC/vlc.exe --intf dummy --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt50.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt50- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt50 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:62020 --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt50-hevc.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v hevc_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
```

VLC 7420 监听 62020，CLI 3129780 绑定 61884，监控 3129781。FFmpeg 2722344、2726725 两次独立发送，各 943 帧，12534.6 kb/s，均退出 0。首轮 HDMI 提交 346。确认原 CLI 和 VLC 仍监听后再发，10:29:34.074 media_resumed。10:29:38.341 提交 468 后进入等待，16 次采样 encodedPacketsPopped 3754 → 4656，10:29:42.355 恢复至 471，最终 693。现场确认插回后运动恢复。VLC 15 张截图有 11 种哈希，复核 10:29:39、10:29:42、10:29:48 画面变化，日志尾部不完整，未证明零丢包。纯视频无音画漂移项。

DRM PRIME 解码 1632、编码 1630，软件帧 0，边 17 丢弃 709。编码包推入弹出均 6491。288 次 ps 采样 CPU 峰值 32.4%，RSS 峰值/末值 45136/45136 KiB，图载荷峰值 11758979 字节，32308 次预留释放平衡，压力失败 0。停源后仍监听，核实后 kill -INT 3129780，退出 0，errors=0，非自然结束。lightdm active，Xorg 3135349 恢复 DRM master。

### RKMPP 51 同轮拔插及停源再发恢复（2026-12-25，392a9489）

TS/UDP HEVC → HDMI-A-2 + TS/RTP H.264 2560×1440p60 CBR 12000k。水扇原片及派生哈希同 47。

```sh
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/mt51-shuishan.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -f mp4 D:/Code/MyCode/MediaTranscode/out/mt51-hevc.mp4
D:/VideoLAN/VLC/vlc.exe --intf dummy --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt51.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt51- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62020
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt51 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/mt51.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt51-hevc.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v hevc_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
```

VLC 24120 监听 62020，SDP PT 33，CLI 3146063 绑定 61884，监控 3146064。FFmpeg 2745173、2748151 各单发 943 帧，12534.6 kb/s，均退出 0。10:33:24.994 提交 40 后等待，9 次采样 encodedPacketsPopped 349 → 829，10:33:27.252 恢复至 42，现场确认运动恢复。首轮累计 274。确认原 CLI 和 VLC 仍监听后再发，10:33:56.877 media_resumed，最终 745 次提交。VLC 12 张截图，复核两轮均有动作变化，日志尾部不完整，未证明零丢包。纯视频无音画漂移项。

DRM PRIME 解码 1632、编码 1631，软件帧 0，边 17 丢弃 764，编码包推入弹出均 6513。248 次 ps 采样 CPU 峰值 32.0%，RSS 峰值/末值 44888/44832 KiB，图载荷峰值 11783261 字节，31461 次预留释放平衡，压力失败 0。停源后核实进程再 kill -INT 3146063，退出 0，errors=0，非自然结束。lightdm active，Xorg 3150583 恢复 DRM master。

### RKMPP 52 同轮拔插及停源再发恢复（2026-12-25，392a9489）

TS/UDP HEVC → HDMI-A-2 + TS/RTP HEVC 2560×1440p60 CBR 12000k。水扇原片及派生哈希同 47。

```sh
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/mt52-shuishan.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -f mp4 D:/Code/MyCode/MediaTranscode/out/mt52-hevc.mp4
D:/VideoLAN/VLC/vlc.exe --intf dummy --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt52.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt52- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62020
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt52 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/mt52.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt52-hevc.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v hevc_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
```

VLC 29092 监听 62020，SDP PT 33，CLI 3160794 绑定 61884，监控 3160795。FFmpeg 2765871、2769255 各单发 943 帧，12534.6 kb/s，均退出 0。10:37:41.956 提交 106 后等待，14 次采样 encodedPacketsPopped 886 → 1666，10:37:45.469 恢复至 112，现场确认运动恢复。首轮累计 240。确认原 CLI 和 VLC 仍监听后再发，10:38:11.572 media_resumed，最终 711 次提交。VLC 12 张截图，复核两轮均有动作变化，日志尾部不完整，未证明零丢包。纯视频无音画漂移项。

DRM PRIME 解码 1632、编码 1631，软件帧 0，边 17 丢弃 736，编码包推入弹出均 6495。267 次 ps 采样 CPU 峰值 28.3%，RSS 峰值/末值 44888/44888 KiB，图载荷峰值 11842317 字节，31494 次预留释放平衡，压力失败 0。停源后核实进程再 kill -INT 3160794，退出 0，errors=0，非自然结束。lightdm active，Xorg 3165839 恢复 DRM master。

### RKMPP 53 同轮拔插及停源再发恢复（2026-12-25，392a9489）

TS/UDP HEVC → HDMI-A-2 + RTSP Publish H.264 2560×1440p60 CBR 12000k。水扇及派生哈希同 47。

```sh
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/mt53-shuishan.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -f mp4 D:/Code/MyCode/MediaTranscode/out/mt53-hevc.mp4
printf '%s\n' 'rtspTransports: [tcp]' 'rtmp: no' 'hls: no' 'webrtc: no' 'srt: no' 'moq: no' 'authInternalUsers:' '- user: any' '  ips: [127.0.0.1]' '  permissions: [{action: publish, path: hdmi}]' '- user: any' '  ips: [192.168.96.122]' '  permissions: [{action: read, path: hdmi}]' 'paths: {hdmi: {}}' >/tmp/mt53.yml; /home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mt53.yml </dev/null >/tmp/mt53.mtx 2>&1 & mp=$!; echo SERVER=$mp; sleep 1; tail -4 /tmp/mt53.mtx
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt53 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt53-hevc.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v hevc_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
D:/VideoLAN/VLC/vlc.exe --intf dummy --no-one-instance --no-media-library --rtsp-tcp --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt53.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt53- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtsp://192.168.130.229:8554/hdmi
```

MediaMTX 1.22.1 首次启动 3175891 默认开启 MoQ，发流前停止并按上方配置重启为 3176529。CLI 3177053，监控 3177054。FFmpeg 2788296、2791221 各单发 943 帧 12534.6 kb/s，退出 0。首轮建立发布 cfa78954，服务端报告 1472 > 1452 字节并重新分包，HDMI 提交 346。原 CLI 持续监听，10:42:41.380 media_resumed。第二轮 VLC 23216 通过 TCP 读取 b5b1dc86。10:42:49.412 提交 586 等待，8 次采样 encodedPacketsPopped 1187 → 1289，10:42:51.418 恢复至 587，最终 751。现场确认运动恢复。VLC 5 张截图，首中末画面变化，出现 buffer deadlock prevented、9–23 ms 迟显和 EOF 后排空时 9376 ms 迟显，未证明无丢包或端到端延迟。纯视频无音画漂移项。

DRM PRIME 解码编码均 1632，软件帧 0，边 16 丢弃 774。编码包推入弹出均 1632。257 次 ps 采样 CPU 峰值 20.7%，RSS 峰值/末值 41472 KiB，图载荷峰值 11623758 字节，31685 次预留释放平衡，压力失败 0。停源后核实身份，kill -INT 3177053、3176529 均退出 0，CLI errors=0，非自然结束。lightdm active，Xorg 3181630 恢复 DRM master。

### RKMPP 54 同轮拔插及停源再发恢复（2026-12-25，392a9489）

TS/UDP HEVC → HDMI-A-2 + RTSP Publish HEVC 2560×1440p60 CBR 12000k。水扇及派生哈希同 47。

```sh
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/mt54-shuishan.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -f mp4 D:/Code/MyCode/MediaTranscode/out/mt54-hevc.mp4
printf '%s\n' 'rtspTransports: [tcp]' 'rtmp: no' 'hls: no' 'webrtc: no' 'srt: no' 'moq: no' 'authInternalUsers:' '- user: any' '  ips: [127.0.0.1]' '  permissions: [{action: publish, path: hdmi}]' '- user: any' '  ips: [192.168.96.122]' '  permissions: [{action: read, path: hdmi}]' 'paths: {hdmi: {}}' >/tmp/mt54.yml; /home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mt54.yml </dev/null >/tmp/mt54.mtx 2>&1 & mp=$!; echo SERVER=$mp; sleep 1; tail -4 /tmp/mt54.mtx
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt54 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt54-hevc.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v hevc_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
D:/VideoLAN/VLC/vlc.exe --intf dummy --no-one-instance --no-media-library --rtsp-tcp --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt54.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt54- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtsp://192.168.130.229:8554/hdmi
```

MediaMTX 1.22.1 PID 3191797，CLI 3192325，监控 3192326。FFmpeg 2810057、2812410 各单发 943 帧 12534.6 kb/s，退出 0。首轮建立发布 b2e48dc7，服务端报告 1472 > 1452 字节并重新分包，HDMI 提交 346。原 CLI 10:46:58.720 media_resumed。第二轮 VLC 23224 通过 TCP 读取 40385b02。10:47:04.495 提交 519 等待，13 次采样 encodedPacketsPopped 1050 → 1232，10:47:07.758 恢复至 526，最终 714。现场确认运动恢复。VLC 4 张截图，抽查 3 张动作变化，出现 buffer deadlock prevented、播放期 64 ms 迟显及 EOF 后排空时 9488 ms 迟显，未证明无丢包或端到端延迟。纯视频无音画漂移项。

DRM PRIME 解码 1629、编码 1628，软件帧 0，边 16 丢弃 746。编码包推入弹出均 1628。217 次 ps 采样 CPU 峰值 20.9%，RSS 峰值/末值 40580 KiB，图载荷峰值 11624903 字节，30368 次预留释放平衡，压力失败 0。停源后核实身份，kill -INT 3192325、3191797 均退出 0，CLI errors=0，非自然结束。lightdm active，Xorg 3196307 恢复 DRM master。

### RKMPP 2 拔插复测（2026-12-25，392a9489）

RTP H.264 → HDMI-A-2 + RTP H.264 2560×1440p60 CBR 12000k。水扇原片直接发流。

```sh
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt02r --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/mt02r.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
scp root@192.168.130.229:/home/tang/MediaTranscode/out/mt02r.sdp D:/Code/MyCode/MediaTranscode/out/acceptance/mt02r.sdp
D:/VideoLAN/VLC/vlc.exe --intf dummy --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt02rb.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt02r- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance file:///D:/Code/MyCode/MediaTranscode/out/acceptance/mt02r.sdp
```

CLI 3202504、监控 3202505，FFmpeg 2824069、2829420 两次完整单发均退出 0，8220.4 kb/s。首轮 HDMI 提交 459，复制实际 SDP 后 VLC 18052 监听 62020。第二轮 10:50:24.174 media_resumed，10:50:31.450 提交 673 等待，20 次采样 encodedPacketsPopped 4020 → 4878，10:50:36.473 恢复至 676，最终 763，现场确认运动恢复。VLC 首图近黑，后 3 图正常变化，报 buffer deadlock prevented、迟显 20 ms、live555 lost 237 bytes 并扩至 500000，未抓包，首图原因待核实。纯视频无音画漂移项。

DRM PRIME 解码 1856、编码 1813，软件帧 0，边 16 丢弃 803，编码包推入弹出均 5442。357 次 ps 采样 CPU 峰值 34.7%，RSS 峰值/末值 31876 KiB，图载荷峰值 155889277 字节，39531 次预留释放平衡，压力失败 0。停源后核实身份，kill -INT 3202504 退出 0，errors=0，非自然结束。lightdm active，Xorg 3209220 恢复 DRM master。

### RKMPP 3 拔插复测（2026-12-25，392a9489）

RTP H.264 → HDMI-A-2 + RTP HEVC 2560×1440p60 CBR 12000k。水扇原片直接发流。

```sh
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt03r --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/mt03r.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
scp root@192.168.130.229:/home/tang/MediaTranscode/out/mt03r.sdp D:/Code/MyCode/MediaTranscode/out/acceptance/mt03r.sdp
D:/Wireshark/dumpcap.exe -i 6 -f "src host 192.168.130.229 and dst host 192.168.96.122 and udp dst port 62020" -a duration:45 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt03r.pcapng
D:/VideoLAN/VLC/vlc.exe --intf dummy --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt03rb.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt03r- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance file:///D:/Code/MyCode/MediaTranscode/out/acceptance/mt03r.sdp
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt03r.pcapng -d udp.port==62020,rtp -T fields -e frame.time_epoch -e rtp.seq
```

CLI 3215958、监控 3215959，FFmpeg 2842299、2848232 两次完整单发均退出 0，8220.4 kb/s。首轮 HDMI 提交 458，VLC 6880 按 SDP 监听 62020。第二轮 10:54:13.738 media_resumed，10:54:22.021 提交 708 等待，10 次采样 encodedPacketsPopped 4232 → 4640，10:54:24.531 恢复至 714，最终 840，现场确认运动恢复。接收侧 16436 包序号 15687–32122 连续，抓包丢弃 0。按两端时间戳对照，等待期间 2615 包（22478–25092），最大相邻间隔 14.934 ms，主机时钟误差未校准。VLC 5 张截图，首中末动作变化，报 buffer deadlock prevented、迟显 12 ms 和 EOF 后排空时迟显 9498 ms，未见 lost bytes。纯视频无音画漂移项。

DRM PRIME 解码 1856、编码 1812，软件帧 0，边 16 丢弃 893，编码包推入弹出均 5439。368 次 ps 采样 CPU 峰值 33.6%，RSS 峰值/末值 31436 KiB，图载荷峰值 155834043 字节，40059 次预留释放平衡，压力失败 0。停源后核实身份，kill -INT 3215958 退出 0，errors=0，非自然结束。lightdm active，Xorg 3222716 恢复 DRM master。

### RKMPP 4 停源再发复测，未捕获拔插（2026-12-25，392a9489）

RTP H.264 → HDMI-A-2 + TS/UDP H.264 2560×1440p60 CBR 12000k。水扇原片直接发流。

```sh
D:/VideoLAN/VLC/vlc.exe --intf dummy --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt04r.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt04r- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt04r --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:62020 --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
```

VLC 14476 监听 62020，CLI 3229904 绑定 61884，监控 3229905。FFmpeg 2861147、2864146 两次单发均退出 0，8220.4 kb/s。10:57:06.390 提交 459，10:57:29.739 采样 461，间隔 23.349 秒，10:57:29.740 media_resumed，最终 916。两轮均未采到 waiting_device=1。VLC 共 14 图，00901 与 01081 哈希相同，两轮各抽查两张动作变化。日志末次写入 10:57:31，尾部不完整，出现迟显 22332、22359、22343 ms，与停源间隔量级相近，不能归为关闭排空或证明端到端延迟，待抓包核对 PCR、PTS。纯视频无音画漂移项。

DRM PRIME 解码 1856、编码 1814，软件帧 0，边 16 丢弃 940，编码包推入弹出均 7260。286 次 ps 采样 CPU 峰值 40.9%，RSS 峰值/末值 31640/31112 KiB，图载荷峰值 156012846 字节，38798 次预留释放平衡，压力失败 0。停源后核实身份，kill -INT 3229904 退出 0，errors=0，非自然结束。lightdm active，Xorg 3235009 恢复 DRM master。

### RKMPP 4 物理恢复和跨断流抓包（2026-12-25，392a9489）

RTP H.264 → HDMI-A-2 + TS/UDP H.264 2560×1440p60 CBR 12000k。复用上节 VLC、CLI、FFmpeg 命令，发流两次，接收端先启动抓包。

```powershell
D:/Wireshark/dumpcap.exe -i 6 -f "src host 192.168.130.229 and dst host 192.168.96.122 and udp dst port 62020" -a duration:120 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt04r.pcapng
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt04r.pcapng -d udp.port==62020,mp2t -T fields -e frame.number -e frame.time_epoch -e mp2t.af.pcr -e mpeg-pes.pts -e mp2t.af.di
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt04r.pcapng -d udp.port==62020,mp2t -Y "frame.number >= 18200 && frame.number <= 19200 && udp contains 00:00:01:e0" -T fields -e frame.number -e frame.time_epoch -e udp.payload
```

VLC 30816，CLI 3242979，监控 3242980，FFmpeg 2879345、2882404 各单发原片，8220.4 kb/s，均退出 0。首轮 460 次提交，11:01:11.297 media_resumed。11:01:15.563 提交 582 等待，9 次采样编码包弹出 4626 → 5109，11:01:17.822 恢复至 589，最终 851。现场确认运动恢复。VLC 共 13 图，第二轮抽查 1261 和 1621 动作变化。按两端日志时间对照等待窗口收到 2825 个 UDP 包，未独立校准时钟。

dumpcap 38359 包，捕获丢弃 0。包 18350、19103 到达间隔 22.865976 秒，直接解析视频 PES 头 23cc49d6f1、23ccc7a511 的 PTS 分别为 21450.966667、21473.833333 秒，差 22.866667 秒。两包之间有 274 个 PCR 样本，包 19102 PCR 为 21473.683334 秒。两帧 PES 长度字段均为 0，TShark 在 19103 标注上一帧 PTS，19256 才标注 19103 的 PTS。不能据重组完成包断言发送时间戳停滞。VLC 再报迟显 21884、21911、21899 ms，日志末写 11:01:13，需核查断流前滞留的 PES 和解码队列，尚未定位。纯视频无音画漂移项。

DRM PRIME 解码 1856、编码 1815，软件帧 0，边 16 丢弃 895。编码包推入弹出均 7264。252 次 ps 样本 CPU 峰值 38.5%，RSS 峰值/末值 31568/31028 KiB，图载荷峰值 156127649 字节，38169 次预留释放平衡，压力失败 0。停源后核实身份，kill -INT 3242979 退出 0，errors=0，非自然结束。lightdm active，Xorg 3247738 恢复 DRM master。

### RKMPP 5 物理恢复和跨断流抓包（2026-12-25，392a9489）

RTP H.264 → HDMI-A-2 + TS/UDP HEVC 2560×1440p60 CBR 12000k。

```sh
D:/Wireshark/dumpcap.exe -i 6 -f "src host 192.168.130.229 and dst host 192.168.96.122 and udp dst port 62020" -a duration:120 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt05r.pcapng
D:/VideoLAN/VLC/vlc.exe --intf dummy --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt05r.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt05r- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt05r --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:62020 --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt05r.pcapng -d udp.port==62020,mp2t -T fields -e frame.number -e frame.time_epoch -e mp2t.af.pcr -e mpeg-pes.pts -e mp2t.af.di
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt05r.pcapng -d udp.port==62020,mp2t -Y "frame.number == 18200 || frame.number == 18712" -T fields -e frame.number -e udp.payload
```

VLC 24876，CLI 3263491，监控 3263492，FFmpeg 2901267、2903677 各单发原片，8220.4 kb/s，均退出 0。首轮提交 459，11:05:33.785 media_resumed。11:05:45.083 提交 793 等待，11 次采样编码包弹出 6313 → 6918，11:05:47.844 恢复至 802，最终 869。现场确认运动恢复。VLC 14 图，抽查两轮画面变化。按两端日志时间对照等待窗口收到 3282 个 UDP 包，未独立校准时钟。

dumpcap 38444 包，捕获丢弃 0。包 18200、18712 到达间隔 15.300155 秒，PES 头 23eec38b49、23ef179119 的 PTS 分别为 23057.583333、23072.883333 秒，推进 15.300000 秒。两包之间有 183 个 PCR 样本，末值 23072.716667 秒。与第 4 项相同，PES 长度为 0，TShark 在下一次重组时报告上一帧 PTS。VLC 日志末写 11:05:36，出现 14408 ms 迟显。尚不能断定迟显来自哪一级队列。纯视频无音画漂移项。

DRM PRIME 解码 1856、编码 1815，软件帧 0，边 16 丢弃 833。编码包推入弹出均 7264。287 次 ps 样本 CPU 峰值 38.0%，RSS 峰值/末值 31300 KiB，图载荷峰值 155956452 字节，38766 次预留释放平衡，压力失败 0。停源后核实身份，kill -INT 3263491 退出 0，errors=0，非自然结束。lightdm active，Xorg 3270856 恢复 DRM master。

### RKMPP 6 RTP H.264 → HDMI + TS/RTP H.264 2560×1440 60fps CBR 12Mbps

2026-12-25，.174 原片独立发送两次（PID 2927216、2930083，均退出 0），.229 CLI 3284024，监控 3284025，Windows VLC 24940。

```sh
D:/Wireshark/dumpcap.exe -i 6 -f "src host 192.168.130.229 and dst host 192.168.96.122 and udp dst port 62020" -a duration:120 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt06r.pcapng
D:/VideoLAN/VLC/vlc.exe --intf dummy --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt06r.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt06r- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62020
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt06r --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/mt06r.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt06r.pcapng -d udp.port==62020,rtp -T fields -e frame.time_epoch -e rtp.seq -Y "frame.number <= 19000"
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt06r.pcapng -d udp.port==62020,rtp -T fields -e frame.time_epoch -e rtp.seq -Y "frame.number > 19000"
```

现场确认拔插后恢复运动。11:11:00.036 至 11:11:01.792 显示提交 1340 → 1342，最终 1529。等待中 encodedPacketsPopped 5346 → 5707。按两机墙钟对应窗口收到 2174 包，未校准时差。全程 PT 33 抓包 38309，序号 61435 → 34207 跨回绕连续，抓包丢弃 0。VLC 13 张抽图，核看 00001、01441、01981 有不同画面，不能证明无卡顿。

248 次采样 ps 累计 CPU 最高 37.8%，RSS 峰值/末值 31552/31272 KiB。解码/编码 DRM PRIME 1856/1817，软件帧 0。载荷峰值 156032623 B，最终归零，errors=0，backpressureItems=12，droppedEdges=16:229，保留差异待查。无音频，漂移不适用。停源后 CLI 仍运行，SIGINT 清理退出 0，已恢复 LightDM。仅记录短片拔插证据。

### RKMPP 7 RTP H.264 → HDMI + TS/RTP HEVC 2560×1440 60fps CBR 12Mbps（待拔插）

2026-12-25，.174 水扇原片独立发送两次（2945491、2947856，均退出 0），.229 CLI 3297251，监控 3297252，Windows VLC 18560。

```sh
D:/Wireshark/dumpcap.exe -i 6 -f "src host 192.168.130.229 and dst host 192.168.96.122 and udp dst port 62020" -a duration:120 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt07r.pcapng
D:/VideoLAN/VLC/vlc.exe --intf dummy --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt07r.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt07r- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62020
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt07r --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/mt07r.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt07r.pcapng -d udp.port==62020,rtp -T fields -e frame.time_epoch -e rtp.seq -Y "frame.number <= 19000"
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt07r.pcapng -d udp.port==62020,rtp -T fields -e frame.time_epoch -e rtp.seq -Y "frame.number > 19000"
```

首轮提交 459，重发后 11:14:31.586 media_resumed，最终提交 917，未观察到设备等待。边 16 为节点 10 → 12 的 RawFrame，丢弃 939，与提交数相加等于解码 1856，须进一步核查显示节拍。编码 1814，软帧 0，backpressureItems=12，errors=0。370 次 ps 采样累计 CPU 最高 35.8%，RSS 峰值/结束 31700/31372 KiB，载荷峰值 155924487 B，结束归零，无音频，漂移不适用。

PT 33 共 38974 包，序号 58244 → 31681 跨回绕连续，抓包丢弃 0。VLC 15 张截图，00001 和 01621 画面不同。未证明连续流畅或物理恢复。停源后 CLI 仍在运行，SIGINT 清理退出 0，LightDM 已恢复。

### RKMPP 6、7 显示节拍复核

.229 执行 `journalctl -k --since '2026-12-25 11:08' --until '2026-12-25 11:16' --no-pager | grep -Ei 'vp1|hdmi-a-2|3840x2160'`。第 6 项 vp1 于 11:10:10 启用 1920×1080p60，11:10:59 停用，11:11:01 恢复为 3840×2160p30。此后至第 7 项结束未见再次切换。事后 `cat /sys/kernel/debug/dri/0/summary` 确认 HDMI-A-2 在 3840×2160p30，像素时钟 297 MHz。

MediaPresentationPlanner 将待显示队列设为 1，MediaRealtimeEdgePolicyPlanner 对 videoFrame 使用 DropOldest。DrmPresentationTarget 复用活动模式，DrmPlaneCommit 以 flags=0 同步提交。第 7 项 917/1856 ≈ 49.4%，符合 60fps 输入送至 30Hz 屏幕的节拍；边 16 是原始帧边，939 次丢弃不能解释成 RTP 丢包。第 6 项 1529 + 229 与解码 1856 仍差 98，不能按同一比例推断。复测需在播放中同步记录 vp1 模式、等待状态和累计提交，分段核实。

### RKMPP 7 离线诊断 RTP H.264 → HDMI-A-1 等待 + TS/RTP HEVC 2560×1440 60fps CBR 12Mbps

2026-12-25 将 codex/hdmi-out 389af04e 三个变更文件从 Git 归档同步至 .229 /home/tang/MediaTranscode，原文件归一换行后与上版一致。为区分等待跳过和队列丢弃，在 out/build/rk-release 重编该目录下的 realtime CLI，FFmpeg 前缀 /home/tang/ffmpeg-rkmpp-bfe755c0，退出 0。Windows VS2026 Release 全量构建退出 0，未做实屏验证。

参照 [GstBaseSink](https://gstreamer.freedesktop.org/documentation/base/gstbasesink.html#gst_base_sink_get_stats) 按处理结果计数。共享节点沿用原线程、队列与帧所有权，新增一个原子计数器，仅成功处理且未提交、目标等待时递增。错误和上游丢弃不计，多个字段独立采样，停源稳定后核对。Windows 交换链重建也可能进入等待，不能仅由计数推断拔线。两名独立审查者对 389af04e 均判定 PASS。

```sh
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_hdmi_devices
D:/VideoLAN/VLC/vlc.exe --intf dummy --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt07w.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt07w- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62020
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt07w --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/mt07w.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-1
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
```

枚举报 client 12 driver is not ready，HDMI-A-1 connector 197 disconnected，桌面保持运行。CLI 3335657，监控 3335658，.174 FFmpeg 2990967 单发 15.70 秒退出 0，VLC 25020 绑定 62020，8 张截图，00001 和 00721 画面不同。解码 943，skipped_waiting=943，skipped_connected=0，提交 0。编码 906，与解码相差 37，原因待核实。软件帧 0，编码包进出各 3628，backpressureItems=12，errors=0。175 次 ps 采样累计 CPU 最高 34.4%，RSS 峰值/末值 30976/30628 KiB，载荷峰值 155973315 B，最终归零，预留释放各 19271。无音频，漂移不适用。停源后仍监听，SIGINT 清理退出 0。仅验证离线等待统计和并行出图，不替代第 7 项拔插。

### RKMPP 7 重放 RTP H.264 → HDMI-A-2 + TS/RTP HEVC 2560×1440 60fps CBR 12Mbps

2026-12-25 389af04e 复用第 7 项 mt07r 的 dumpcap、VLC、CLI、FFmpeg 命令，原片只发一次。CLI 3344150，监控 3344151，FFmpeg 3003342 退出 0，VLC 4188。抓包分析执行 `D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt07r.pcapng -d udp.port==62020,rtp -T fields -e frame.time_epoch -e rtp.seq`。

现场确认拔插恢复运动。11:25:40.423 至 11:25:43.185 等待，提交 143 → 144，encodedPacketsPopped 1129 → 1728。按两机墙钟对应窗口收到 3214 包，未校准时差。全程 18646 包，抓包丢弃 0，序号 58244 → 11353 跨回绕连续。VLC 6 张截图，00001、00361、00721 呈现不同画面，不能证明无卡顿。

采样 /sys/kernel/debug/dri/0/summary 的 131 条有效模式均为 3840×2160p30。停源稳定后提交 371 + 等待跳过 153 + 连接跳过 0 + 边 16 丢弃 419 = 解码 943。仅本轮对账，不能回推第 6 项。编码 901，差 42 帧待查。软件帧 0，errors=0，backpressureItems=12，载荷峰值 155879347 B，最终归零。140 次 ps 采样累计 CPU 最高 32.8%，RSS 峰值/末值 31536/30964 KiB，无音频，漂移不适用。源结束后仍运行，SIGINT 清理退出 0，LightDM 已恢复。

### RKMPP 8 RTP H.264 → HDMI-A-2 + RTSP Publish H.264 2560×1440 60fps CBR 12Mbps

2026-12-25 389af04e，.229 MediaMTX 3355816，CLI 3356186，监控 3356187，.174 FFmpeg 3019904、3022414、3028124 各单发 15.70 秒退出 0。Windows VLC 首次 2760，第三次新开 27512。

```sh
printf '%s\n' 'rtspTransports: [tcp]' 'rtmp: no' 'hls: no' 'webrtc: no' 'srt: no' 'moq: no' 'authInternalUsers:' '- user: any' '  ips: [127.0.0.1]' '  permissions: [{action: publish, path: hdmi}]' '- user: any' '  ips: [192.168.96.122]' '  permissions: [{action: read, path: hdmi}]' 'paths: {hdmi: {}}' >/tmp/mt08r.yml; /home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mt08r.yml </dev/null >/tmp/mt08r.mtx 2>&1 & mp=$!; echo SERVER=$mp; sleep 1; tail -4 /tmp/mt08r.mtx
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt08r --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
D:/VideoLAN/VLC/vlc.exe --intf dummy --no-one-instance --no-media-library --rtsp-tcp --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt08r.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt08r- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtsp://192.168.130.229:8554/hdmi
D:/VideoLAN/VLC/vlc.exe --intf dummy --no-one-instance --no-media-library --rtsp-tcp --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt08c.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt08c- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtsp://192.168.130.229:8554/hdmi
```

两次停源后服务器读超时，首个 VLC 会话被关闭。CLI 保持同一进程，11:29:31.575 和 11:30:40.650 均报 av_interleaved_write_frame (rtsp, media delivery) failed: Broken pipe (native=-32)，分别于 11:29:31.864 和 11:30:41.718 报 resumed first_packet=video_key。第二轮无 VLC 接收证据。第三轮 11:30:47 新会话 82f199bc 读取 H264，11:31:05 停源后服务器超时终止会话。重发后恢复发布不代表原播放器自动重连。

第三轮现场确认拔插恢复运动。11:30:52.277 至 11:30:55.289 等待，提交 1260 → 1267，encodedPacketsPopped 2554 → 2720。VLC 末轮 11:30:52、55、58 三张截图内容不同。服务器提示 RTP packets are too big (1472 > 1452)，触发重分包。两轮 VLC 分别 13、8 条迟到，末轮有 buffer deadlock prevented、missing 9356 ms、SetThumbNailClip failed: 0x800706F4。未证明无卡顿或零丢包。

504 条有效显示模式均为 3840×2160p30。提交 1286 + 等待跳过 155 + 边 15 丢弃 1328 = 解码 2769，连接跳过 0，编码 2769，软件帧 0。513 次 ps 采样累计 CPU 最高 18.7%，RSS 峰值与末值 29412 KiB，载荷峰值 155699064 B，最终归零，预留释放各 58945，errors=0，backpressureItems=18，无音频，漂移不适用。停源后 CLI 仍运行，核实身份后 SIGINT 清理 CLI 与 MediaMTX，均退出 0，已恢复 LightDM。

### RKMPP 9 RTP H.264 → HDMI-A-2 + RTSP Publish HEVC 2560×1440 60fps CBR 12Mbps

2026-12-25 389af04e，.229 MediaMTX 3372585，CLI 3373092，监控 3373093，.174 FFmpeg 3042274、3044623 各单发 15.70 秒退出 0。Windows VLC 8888、27732。

```sh
printf '%s\n' 'rtspTransports: [tcp]' 'rtmp: no' 'hls: no' 'webrtc: no' 'srt: no' 'moq: no' 'authInternalUsers:' '- user: any' '  ips: [127.0.0.1]' '  permissions: [{action: publish, path: hdmi}]' '- user: any' '  ips: [192.168.96.122]' '  permissions: [{action: read, path: hdmi}]' 'paths: {hdmi: {}}' >/tmp/mt09r.yml; /home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mt09r.yml </dev/null >/tmp/mt09r.mtx 2>&1 & mp=$!; echo SERVER=$mp; sleep 1; tail -4 /tmp/mt09r.mtx
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt09r --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
D:/VideoLAN/VLC/vlc.exe --intf dummy --no-one-instance --no-media-library --rtsp-tcp --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt09r.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt09r- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtsp://192.168.130.229:8554/hdmi
D:/VideoLAN/VLC/vlc.exe --intf dummy --no-one-instance --no-media-library --rtsp-tcp --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt09b.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt09b- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtsp://192.168.130.229:8554/hdmi
```

首轮停源后 11:33:59 MediaMTX 读超时。重发时 11:34:02.194 报 av_interleaved_write_frame (rtsp, media delivery) failed: Broken pipe (native=-32)，11:34:02.488 报 resumed first_packet=video_key。新 VLC 会话 b37025e8 于 11:34:05 读取 H265，停源后 11:34:27 发布连接超时。现场确认拔插后恢复运动，11:34:07.574 至 11:34:10.083 等待，提交 614 → 616，encodedPacketsPopped 1266 → 1402。两次 VLC 各 4 张，核看首轮 00001 和重放 00001、00361，画面有变化。MediaMTX 报 RTP packets are too big (1472 > 1452) 并重分包，VLC 首轮 1 条迟到，重放 2 条 buffer deadlock prevented，不能证明无卡顿或零丢包。

234 条有效模式均为 3840×2160p30。提交 837 + 等待跳过 140 + 边 15 丢弃 879 = 解码 1856，连接跳过 0，编码 1856，软件帧 0。242 次 ps 采样累计 CPU 最高 19.3%，RSS 峰值及末值 29768 KiB，载荷峰值 155699999 B，最终归零，预留释放各 37463，errors=0，backpressureItems=18，无音频，漂移不适用。停源后 CLI 仍运行，核实身份后 SIGINT 清理 CLI 与 MediaMTX，均退出 0，已恢复 LightDM。

### RKMPP 22 RTSP H.264 → HDMI-A-2 + TS/UDP H.264 2560×1440 60fps CBR 12Mbps

2026-12-25 389af04e，.229 MediaMTX 3389015，.174 直接发布原片。以下两轮复用相同 CLI 和 FFmpeg，VLC 与抓包前缀按轮次区分。

```sh
printf '%s\n' 'rtspTransports: [tcp]' 'rtmp: no' 'hls: no' 'webrtc: no' 'srt: no' 'moq: no' 'authInternalUsers:' '- user: any' '  ips: [192.168.130.174]' '  permissions: [{action: publish, path: hdmi}]' '- user: any' '  ips: [127.0.0.1]' '  permissions: [{action: read, path: hdmi}]' 'paths: {hdmi: {}}' >/tmp/mt22r.yml; /home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mt22r.yml </dev/null >/tmp/mt22r.mtx 2>&1 & mp=$!; echo SERVER=$mp; sleep 1; tail -4 /tmp/mt22r.mtx
D:/Wireshark/dumpcap.exe -i 6 -f "src host 192.168.130.229 and dst host 192.168.96.122 and udp dst port 62020" -a duration:60 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt22r.pcapng
D:/VideoLAN/VLC/vlc.exe --intf dummy --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt22r.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt22r- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://192.168.130.229:8554/hdmi
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt22r --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/hdmi --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:62020 --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
D:/Wireshark/dumpcap.exe -i 6 -f "src host 192.168.130.229 and dst host 192.168.96.122 and udp dst port 62020" -a duration:60 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt22b.pcapng
D:/VideoLAN/VLC/vlc.exe --intf dummy --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt22b.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt22b- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt22b.pcapng -d udp.port==62020,mp2t -T fields -e frame.time_epoch
```

首轮 CLI 3390525、监控 3390526，11:38:14 DESCRIBE 404 Not Found (native=-875574520)，退出 1，无采样、画面或抓包数据。MPP client 12 driver is not ready。FFmpeg 3065346 于 11:38:17 才上线，MediaMTX 提示 1472 > 1452 重分包。重试等第二次 is publishing 后启动 CLI 3395465、监控 3395466，FFmpeg 3071934。两轮各发 943 帧退出 0。VLC 31164 首轮绑定，重试新开 32692 时端口仍显示 31164，结束前显示 32692。7 张图均来自 mt22r 前缀，时间在重试期间及之后，00001、00361、00721 内容不同。

现场确认拔插恢复，11:39:50.472 至 11:39:52.480 提交 211 → 213，encodedPacketsPopped 1670 → 2093。重试抓取 16356 个 UDP 包，抓包端丢弃 0，按两机墙钟对应等待窗口 2359 包，时差未校准，不能证明无网络丢包。46 条有效模式均为 3840×2160p30。提交 344 + 等待跳过 110 + 边 18 丢弃 369 = 解码 823；编码 803，差 20 待查，软件帧 0。52 次 ps 采样累计 CPU 最高 108%，RSS 峰值/末值 49600/32104 KiB，载荷峰值 11740499 B，最终归零，预留释放各 15964，errors=0，backpressureItems=14。无音频，漂移不适用。CLI 自然退出 0，MediaMTX SIGINT 退出 0，LightDM 已恢复。

### RKMPP 23 RTSP H.264 → HDMI-A-2 + TS/UDP HEVC 2560×1440 60fps CBR 12Mbps（短片已结束）

2026-12-25 389af04e，.229 MediaMTX 3404371，CLI 3405421，监控 3405422，.174 FFmpeg 3085225，Windows VLC 32108。

```sh
printf '%s\n' 'rtspTransports: [tcp]' 'rtmp: no' 'hls: no' 'webrtc: no' 'srt: no' 'moq: no' 'authInternalUsers:' '- user: any' '  ips: [192.168.130.174]' '  permissions: [{action: publish, path: hdmi}]' '- user: any' '  ips: [127.0.0.1]' '  permissions: [{action: read, path: hdmi}]' 'paths: {hdmi: {}}' >/tmp/mt23r.yml; /home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mt23r.yml </dev/null >/tmp/mt23r.mtx 2>&1 & mp=$!; echo SERVER=$mp; sleep 1; tail -4 /tmp/mt23r.mtx
D:/Wireshark/dumpcap.exe -i 6 -f "src host 192.168.130.229 and dst host 192.168.96.122 and udp dst port 62020" -a duration:60 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt23r.pcapng
D:/VideoLAN/VLC/vlc.exe --intf dummy --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt23r.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt23r- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://192.168.130.229:8554/hdmi
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt23r --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/hdmi --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:62020 --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
```

FFmpeg 单发 943 帧退出 0。11:42:46 RTSP 关闭，CLI 自然退出 0，现场插回未见恢复。内核 vp1 于 11:42:47 停用、49 秒重启 4K30，已晚于媒体结束，不能判定热插拔恢复。提交 304 + 边 18 丢弃 309 = 解码 613，等待跳过 0，编码 593，软件帧 0。抓包 11924，抓包丢弃 0，VLC 8 张图，00001 与 00361 内容不同。40 次 ps 累计 CPU 最高 62%，RSS 峰值/末值 49628/32020 KiB，载荷峰值 11601822 B，最终归零，errors=0，backpressureItems=14。无音频，漂移不适用。MediaMTX SIGINT 退出 0，LightDM 已恢复。

### RKMPP 23 RTSP H.264 → HDMI-A-2 + TS/UDP HEVC 2560×1440 60fps CBR 12Mbps（加长片）

2026-12-25 389af04e，.174 离线拼接 3094174，发流 3099171，.229 MediaMTX 3414455，CLI 3415666，监控 3415667，Windows VLC 30120。

```sh
for i in {1..8}; do printf 'file /home/tang/Video_weapon_skin_shuishan.mp4\nduration 15.716667\n'; done >/tmp/mt23long.list; /usr/bin/ffmpeg -hide_banner -nostdin -n -f concat -safe 0 -auto_convert 0 -i /tmp/mt23long.list -map 0:v:0 -an -c:v copy /tmp/mt23long.mp4
for f in /home/tang/Video_weapon_skin_shuishan.mp4 /tmp/mt23long.mp4; do /usr/bin/ffprobe -v error -select_streams v -show_packets -show_entries packet=pts,dts,data_hash -show_data_hash sha256 -of csv=p=0 "$f"; done | awk -F, 'NR<=943{h[NR-1]=$3;next}{i=NR-944;if($1!=i*1000||$2!=i*1000||$3!=h[i%943]||$3!~/SHA256/)bad++}END{print NR-943,bad+0}'
printf '%s\n' 'rtspTransports: [tcp]' 'rtmp: no' 'hls: no' 'webrtc: no' 'srt: no' 'moq: no' 'authInternalUsers:' '- user: any' '  ips: [192.168.130.174]' '  permissions: [{action: publish, path: hdmi}]' '- user: any' '  ips: [127.0.0.1]' '  permissions: [{action: read, path: hdmi}]' 'paths: {hdmi: {}}' >/tmp/mt23l.yml; /home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mt23l.yml </dev/null >/tmp/mt23l.mtx 2>&1 & mp=$!; echo SERVER=$mp; sleep 1; tail -4 /tmp/mt23l.mtx
D:/Wireshark/dumpcap.exe -i 6 -f "src host 192.168.130.229 and dst host 192.168.96.122 and udp dst port 62020" -a duration:165 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt23l.pcapng
D:/VideoLAN/VLC/vlc.exe --intf dummy --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt23l.log --video-filter=scene --scene-ratio=900 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt23l- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt23long.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://192.168.130.229:8554/hdmi
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt23l --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/hdmi --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:62020 --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
```

原片 943 帧重复 8 段，合计 125.733333 秒，7544 个视频包逐包 SHA256 与对应原包一致，PTS/DTS 每帧增 1000/60000 秒，差错 0。仅用于延长现场操作窗口，不替代原生连续源。两次 FFmpeg 退出 0。等发布上线后启动 CLI，自然退出 0。426 次有效采样均为 4K30，提交 3737 + 边 18 丢弃 3747 = 解码 7484，等待跳过 0，编码 7463，差 21 待查。软件帧 0，ps 累计 CPU 最高 59.8%，RSS 峰值/末值 49716/32740 KiB，载荷峰值 11755630 B，最终归零，预留释放各 148962，errors=0，backpressureItems=14，无音频，漂移不适用。抓取 152859 包，抓包丢弃 0，VLC 9 张抽图，核看 00001、00901、07201 画面变化，迟显 8 次最大 82 ms。未拔线，MediaMTX SIGINT 退出 0，LightDM 已恢复。

### RKMPP 23 RTSP H.264 → HDMI-A-2 + TS/UDP HEVC 2560×1440 60fps CBR 12Mbps（通道诊断）

2026-12-25 为定位显示与网络帧数差，将 codex/hdmi-out 6563c361 变更的执行器同步到 .229 /home/tang/MediaTranscode，归一换行后 SHA256 与 Git 一致。在 out/build/rk-release 重编该目录 realtime CLI，FFmpeg 前缀 /home/tang/ffmpeg-rkmpp-bfe755c0，退出 0。Windows VS2026 Release 全量构建退出 0，尚无同规格实屏结果。

参考 [GStreamer queue](https://gstreamer.freedesktop.org/documentation/coreelements/queue.html) 区分排队与溢出。复用线程执行器收尾路径，join 后在 State 级别输出已有原始视频通道计数，不新增线程、队列或帧引用。异常清理保留事件队列日志，诊断分配失败不打断收尾。计数含控制缓冲，clear_calls 为操作次数。只覆盖该执行器上下文，独立分支内部边不一定在内。

复用上节离线拼接与逐包检查命令，.174 3140041 退出 0，7544 包差错 0。发流 3144124，.229 MediaMTX 3454801，CLI 3456504，监控 3456505，VLC 4284。

```sh
printf '%s\n' 'rtspTransports: [tcp]' 'rtmp: no' 'hls: no' 'webrtc: no' 'srt: no' 'moq: no' 'authInternalUsers:' '- user: any' '  ips: [192.168.130.174]' '  permissions: [{action: publish, path: hdmi}]' '- user: any' '  ips: [127.0.0.1]' '  permissions: [{action: read, path: hdmi}]' 'paths: {hdmi: {}}' >/tmp/mt23q.yml; /home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mt23q.yml </dev/null >/tmp/mt23q.mtx 2>&1 & mp=$!; echo SERVER=$mp; sleep 1; tail -4 /tmp/mt23q.mtx
D:/VideoLAN/VLC/vlc.exe --intf dummy --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt23q.log --video-filter=scene --scene-ratio=900 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt23q- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt23long.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://192.168.130.229:8554/hdmi
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt23q --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/hdmi --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:62020 --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
```

FFmpeg 发完 7544 帧，CLI 随源自然结束，均退出 0。解码 7484，编码 7465，软件帧 0。边 11、12 各推取 7485，边 13 推取 7466，均无队列丢弃，边 13 清空调用 1 次。差额位于 VideoOutputFanout 节点 13 前后。解码首帧 PTS 85500，网络分支 HardwareTransfer、VideoFrameRate 首入及帧率首出均为 114000，差 28500/90000 秒即 19 帧，与本轮全部差额一致。MediaRealtimeOutputRunController 在取得编码器回读及源帧事实后订阅初始组，VideoOutputFanoutNode 无订阅时仍消费。证据支持启动订阅时差，未逐帧追踪，不能回推其他轮次。编码包推入 29865、取出 29864，差 1 未定位，不能据此判断网络丢包。

426 次采样均为 4K30，显示提交 3740，边 18 推入 7485、取出 3741、丢弃 3744。ps 累计 CPU 最高 88%，RSS 峰值/末次非零 49736/32384 KiB。载荷峰值 11765711 B，结束归零，预留释放各 148867，errors=0，backpressureItems=14，无音频，漂移不适用。VLC 9 张截图，00001、07201 内容不同，迟显 7 次最大 86 ms。未拔线，MediaMTX SIGINT 退出 0，LightDM 已恢复。

### RKMPP 10 RTP HEVC 2560×1440 60fps x265 ABR 12000 kb/s → HDMI-A-2 直显

2026-12-25，6563c361 队列诊断经两名独立审查者只读审查均 PASS。joined 表示工作线程已退出，不代表调度器已完成收尾。计数需结合队列策略和控制消息解释。

```sh
/usr/bin/ffmpeg -hide_banner -nostdin -n -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -f mp4 /tmp/mt10r.mp4
for i in {1..8}; do printf 'file /tmp/mt10r.mp4\nduration 15.716667\n'; done >/tmp/mt10long.list; /usr/bin/ffmpeg -hide_banner -nostdin -n -f concat -safe 0 -auto_convert 0 -i /tmp/mt10long.list -map 0:v:0 -an -c:v copy /tmp/mt10long.mp4
for f in /tmp/mt10r.mp4 /tmp/mt10long.mp4; do /usr/bin/ffprobe -v error -select_streams v -show_packets -show_entries packet=pts,dts,flags,data_hash -show_data_hash sha256 -of csv=p=0 "$f"; done | awk -F, 'NR<=943{if($3~/K/)print "key",NR;h[NR-1]=$4;p[NR-1]=$1;d[NR-1]=$2;next}{i=NR-944;j=i%943;o=(i-j)*256;if($1!=p[j]+o||$2!=d[j]+o||$4!=h[j]||$4!~/SHA256/)bad++}END{print NR-943,bad+0}'
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-hevc --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt10long.mp4 -map 0:v:0 -an -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
```

.174 编码 3055824 耗时 1430.69 秒，I/P/B=4/186/753，943 帧，SAR 1:1，11539197 bps，SHA256 与上次 5f5b21d4…11fec 相同。关键包 1、247、497、747。拼接 3168678，按 1/15360 时基逐包比较 8 段的 PTS/DTS 偏移及 SHA256，7544 包均匹配。长片 SHA256 857e8463b4f2570400df0308b0f57642d8d63b02598cfff143f929234df49d48，内容重复，不能替代原生连续源。发流 3171566，125.68 秒，三次 FFmpeg 均退出 0。

.229 CLI 3476984、监控 3476985，首快照 259 报，提交 5 单元取得首帧。准入 7544，clock_wait_packets、markers_without_unit、keyframe_wait_units 均 0。DRM PRIME 解码及 RGA 各 7542，软件帧 0，差 2 帧原因待查。边 5 推取各 7542，边 6 推入 7542、取出及显示提交 3767、丢弃 3775，等待与连接跳过均 0。内核 Esmart2-win0 NV12 ACTIVE，504 次模式采样均 3840×2160p30。ps 累计 CPU 最高 21.2%，RSS 峰值及末值 25756 KiB，载荷峰值 9673379 B，结束归零，预留释放各 77735，errors=0。MPP client 12 driver is not ready。源停后仍监听，SIGINT 收尾报 Cancelled: RTP runtime receive was stopped，caller_stop 退出 0，已恢复 LightDM。纯视频直显无输出编码、VLC 或音频漂移项，未目视，未验丢包恢复。

### RKMPP 11 RTP HEVC → HDMI-A-2 + RTP H.264 2560×1440 60fps CBR 12Mbps

2026-12-25 6563c361，Windows FFmpeg 34392，.174 拼接 3201534、发流 3206340，.229 CLI 3508948、监控 3508949，VLC 10128 中途加入。

```sh
C:/Windows/System32/OpenSSH/scp.exe -P 10022 root@192.168.130.174:/home/tang/Video_weapon_skin_shuishan.mp4 D:/Code/MyCode/MediaTranscode/out/mt11-shuishan.mp4
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/mt11-shuishan.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -f mp4 D:/Code/MyCode/MediaTranscode/out/mt11-hevc.mp4
C:/Windows/System32/OpenSSH/scp.exe -P 10022 D:/Code/MyCode/MediaTranscode/out/mt11-hevc.mp4 root@192.168.130.174:/tmp/mt11r.mp4
for i in {1..8}; do printf 'file /tmp/mt11r.mp4\nduration 15.716667\n'; done >/tmp/mt11long.list; /usr/bin/ffmpeg -hide_banner -nostdin -n -f concat -safe 0 -auto_convert 0 -i /tmp/mt11long.list -map 0:v:0 -an -c:v copy /tmp/mt11long.mp4
for f in /tmp/mt11r.mp4 /tmp/mt11long.mp4; do /usr/bin/ffprobe -v error -select_streams v -show_packets -show_entries packet=pts,dts,flags,data_hash -show_data_hash sha256 -of csv=p=0 "$f"; done | awk -F, 'NR<=943{if($3~/K/)print "key",NR;h[NR-1]=$4;p[NR-1]=$1;d[NR-1]=$2;next}{i=NR-944;j=i%943;o=(i-j)*256;if($1!=p[j]+o||$2!=d[j]+o||$4!=h[j]||$4!~/SHA256/)bad++}END{print NR-943,bad+0}'
D:/Wireshark/dumpcap.exe -i 6 -f "src host 192.168.130.229 and dst host 192.168.96.122 and udp dst port 62020" -a duration:190 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt11r.pcapng
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt11r --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/mt11r.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt11long.mp4 -map 0:v:0 -an -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
C:/Windows/System32/OpenSSH/scp.exe root@192.168.130.229:/home/tang/MediaTranscode/out/mt11r.sdp D:/Code/MyCode/MediaTranscode/out/acceptance/mt11r.sdp
D:/VideoLAN/VLC/vlc.exe --intf dummy --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt11rb.log --video-filter=scene --scene-ratio=900 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt11r- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance file:///D:/Code/MyCode/MediaTranscode/out/acceptance/mt11r.sdp
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt11r.pcapng -d udp.port==62020,rtp -q -z rtp,streams
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt11r.pcapng -d udp.port==62020,rtp -Y "udp.payload[12:2] == 7c:85 || udp.payload[12:2] == 7c:45 || udp.payload[12:2] == 5c:81 || udp.payload[12:2] == 5c:41 || udp.payload[12:2] == 7c:81 || udp.payload[12:2] == 7c:41" -T fields -e frame.number -e rtp.timestamp -e udp.length
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt11r.pcapng -d udp.port==62020,rtp -Y "frame.number >= 46403 && frame.number <= 46594" -T fields -e rtp.seq -e rtp.timestamp -e udp.length -e udp.payload
```

水扇原片 SHA256 8c6487d7…3316。Windows x265 fast ABR 12000k 耗时 23.34 秒，实际 11531151 bps，943 帧，SAR 1:1，SHA256 e00954bcfdd77621b68e9c5fc24a33001426dcf1417acf1df6dbddbf5f2b4021，与板端 x265 输出不同。关键包 1、247、497、747。拼接 8 段后 SHA256、PTS、DTS 逐包比对 7544 包零差错，单发 125.68 秒，三次 FFmpeg 均退出 0。重复内容不替代原生连续源。

准入 7544，clock_wait_packets、markers_without_unit、keyframe_wait_units 均 0。DRM PRIME 解码 7542、编码 7516，软件帧 0。解码首帧和网络分支首帧 PTS 1037561475 → 1037600475，相差 26 个帧间隔。边 10 推取 7542，边 11 推取 7517、clear_calls=1，均无队列丢弃。边 16 提交 3766、丢弃 3776，等待及连接跳过 0。554 次采样均为 4K30，内核 NV12 ACTIVE，ps 累计 CPU 最高 43.9%，RSS 峰值/末值 32356 KiB。载荷峰值 15284038 B，结束归零，预留释放各 138024，编码包进出各 22551，errors=0，backpressureItems=12，无音频，漂移不适用。

接收端 PT 96，SSRC 0x75324DEA，抓取 132517 包，抓包丢弃和 TShark RTP 丢包统计均 0。VLC 6 张截图，00001 近黑，00901、01801 有不同正常画面。报 buffer deadlock prevented、lost 28743 bytes、increasing buffer size to 500000、no data received in 10s，迟显 11、9418、9402 ms。帧号 46403–46594 的 192 个 RTP 包头首字节均为 80，序号 46402–46593 连续，时间戳 3965822057，FU-A 头 7c85/7c05/7c45。按 [RFC 6184 §5.8](https://www.rfc-editor.org/rfc/rfc6184#section-5.8) 重组 1 + Σ(UDP 长度 − 22) = 278743 字节，超出 VLC 初始 250000 字节恰好 28743。支持接收端截断，不能据此解释全部迟显。停源后仍监听，SIGINT 清理报 Cancelled: RTP runtime receive was stopped，退出 0，LightDM 已恢复。未目视或拔插。

### RKMPP 12 RTP HEVC → HDMI-A-2 + RTP HEVC 2560×1440 60fps CBR 12Mbps

2026-12-25 6563c361，Windows FFmpeg 1224，.174 拼接 3237604、发流 3242030，.229 CLI 3535077、监控 3535078，VLC 22852 中途加入。

```sh
C:/Windows/System32/OpenSSH/scp.exe -P 10022 root@192.168.130.174:/home/tang/Video_weapon_skin_shuishan.mp4 D:/Code/MyCode/MediaTranscode/out/mt12-shuishan.mp4
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/mt12-shuishan.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -f mp4 D:/Code/MyCode/MediaTranscode/out/mt12-hevc.mp4
C:/Windows/System32/OpenSSH/scp.exe -P 10022 D:/Code/MyCode/MediaTranscode/out/mt12-hevc.mp4 root@192.168.130.174:/tmp/mt12r.mp4
for i in {1..8}; do printf 'file /tmp/mt12r.mp4\nduration 15.716667\n'; done >/tmp/mt12long.list; /usr/bin/ffmpeg -hide_banner -nostdin -n -f concat -safe 0 -auto_convert 0 -i /tmp/mt12long.list -map 0:v:0 -an -c:v copy /tmp/mt12long.mp4
for f in /tmp/mt12r.mp4 /tmp/mt12long.mp4; do /usr/bin/ffprobe -v error -select_streams v -show_packets -show_entries packet=pts,dts,flags,data_hash -show_data_hash sha256 -of csv=p=0 "$f"; done | awk -F, 'NR<=943{if($3~/K/)print "key",NR;h[NR-1]=$4;p[NR-1]=$1;d[NR-1]=$2;next}{i=NR-944;j=i%943;o=(i-j)*256;if($1!=p[j]+o||$2!=d[j]+o||$4!=h[j]||$4!~/SHA256/)bad++}END{print NR-943,bad+0}'
D:/Wireshark/dumpcap.exe -i 6 -f "src host 192.168.130.229 and dst host 192.168.96.122 and udp dst port 62020" -a duration:190 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt12r.pcapng
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt12r --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/mt12r.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt12long.mp4 -map 0:v:0 -an -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
C:/Windows/System32/OpenSSH/scp.exe root@192.168.130.229:/home/tang/MediaTranscode/out/mt12r.sdp D:/Code/MyCode/MediaTranscode/out/acceptance/mt12r.sdp
D:/VideoLAN/VLC/vlc.exe --intf dummy --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt12rb.log --video-filter=scene --scene-ratio=900 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt12r- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance file:///D:/Code/MyCode/MediaTranscode/out/acceptance/mt12r.sdp
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt12r.pcapng -d udp.port==62020,rtp -q -z rtp,streams
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt12r.pcapng -d udp.port==62020,rtp -Y "udp.length == 389" -T fields -e frame.number -e rtp.timestamp -e rtp.seq
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt12r.pcapng -d udp.port==62020,rtp -Y "rtp.timestamp in {2162380276,2165154533,2167878533,2169186572,2170064072,2170692767}" -T fields -e rtp.timestamp -e frame.number
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt12r.pcapng -d udp.port==62020,rtp -Y "frame.number >= 99836 && frame.number <= 100013" -T fields -e rtp.seq -e rtp.timestamp -e udp.length -e udp.payload
```

原片及 HEVC 副本 SHA256 与第 11 项一致，x265 fast ABR 12000k 耗时 23.39 秒，实际 11531151 bps。拼接 8 段后 7544 包内容和时间戳偏移检查均匹配，单发 125.68 秒，三次 FFmpeg 均退出 0。重复片不替代原生连续源。

准入 7544，clock_wait_packets、markers_without_unit、keyframe_wait_units 均 0。DRM PRIME 解码 7542、编码 7515，软件帧 0。解码与网络分支首帧 PTS 2361106085 → 2361146585，差 27 个帧间隔，与帧数差一致。边 10 推取 7542，边 11 推取 7516、clear_calls=1，均无队列丢弃。边 16 提交 3765、丢弃 3777，无等待或连接跳过。549 次采样均为 4K30，内核 NV12 ACTIVE，ps 累计 CPU 最高 44.6%，RSS 峰值/末值 32116 KiB，载荷峰值 15270479 B，结束归零，预留释放各 138344，编码包进出各 22548，errors=0，backpressureItems=12，无音频，漂移不适用。

PT 96，SSRC 0x5E5FAA83，抓取 133053 包，抓包丢弃和 TShark RTP 丢包统计均 0。VLC 7 张抽图，00001、00901 均有正常画面且内容不同。两条 buffer deadlock prevented，迟显含 319、9504、9488 ms，日志末行截断。live555 报 lost 8257 bytes 后扩容至 500000。抓包帧号 99836–100013 共 178 个分片，RTP 序号 34299–34476 连续，首字节均 80，时间戳 2170692767，FU 头 620181/620101/620141。按 [RFC 7798 §4.4.3](https://www.rfc-editor.org/rfc/rfc7798#section-4.4.3) 重组类型 1 的 NAL，2 + Σ(UDP 长度 − 23) = 258257 字节，超过接收初始容量 250000 恰好 8257 字节。支持接收端截断，迟显原因未定。停源后仍监听，SIGINT 清理报 Cancelled: RTP runtime receive was stopped，退出 0，LightDM 已恢复。未目视或拔插。

### RKMPP 13 RTP HEVC → HDMI-A-2 + TS/UDP H.264 2560×1440 60fps CBR 12Mbps

2026-12-25 6563c361，Windows FFmpeg 29048，.174 拼接 3273507、发流 3277654，.229 CLI 3561063、监控 3561064，VLC 34616 绑定 62020。

```sh
C:/Windows/System32/OpenSSH/scp.exe -P 10022 root@192.168.130.174:/home/tang/Video_weapon_skin_shuishan.mp4 D:/Code/MyCode/MediaTranscode/out/mt13-shuishan.mp4
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/mt13-shuishan.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -f mp4 D:/Code/MyCode/MediaTranscode/out/mt13-hevc.mp4
C:/Windows/System32/OpenSSH/scp.exe -P 10022 D:/Code/MyCode/MediaTranscode/out/mt13-hevc.mp4 root@192.168.130.174:/tmp/mt13r.mp4
for i in {1..8}; do printf 'file /tmp/mt13r.mp4\nduration 15.716667\n'; done >/tmp/mt13long.list; /usr/bin/ffmpeg -hide_banner -nostdin -n -f concat -safe 0 -auto_convert 0 -i /tmp/mt13long.list -map 0:v:0 -an -c:v copy /tmp/mt13long.mp4
for f in /tmp/mt13r.mp4 /tmp/mt13long.mp4; do /usr/bin/ffprobe -v error -select_streams v -show_packets -show_entries packet=pts,dts,flags,data_hash -show_data_hash sha256 -of csv=p=0 "$f"; done | awk -F, 'NR<=943{if($3~/K/)print "key",NR;h[NR-1]=$4;p[NR-1]=$1;d[NR-1]=$2;next}{i=NR-944;j=i%943;o=(i-j)*256;if($1!=p[j]+o||$2!=d[j]+o||$4!=h[j]||$4!~/SHA256/)bad++}END{print NR-943,bad+0}'
D:/Wireshark/dumpcap.exe -i 6 -f "src host 192.168.130.229 and dst host 192.168.96.122 and udp dst port 62020" -a duration:190 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt13r.pcapng
D:/VideoLAN/VLC/vlc.exe --intf dummy --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt13r.log --video-filter=scene --scene-ratio=900 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt13r- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt13r --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:62020 --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt13long.mp4 -map 0:v:0 -an -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt13r.pcapng -d udp.port==62020,mp2t -Y "mpeg-pes.pts" -T fields -e frame.number -e mpeg-pes.pts
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt13r.pcapng -d udp.port==62020,mp2t -Y "mp2t.analysis.skips || mp2t.analysis.drops" -T fields -e frame.number -e mp2t.analysis.skips
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt13r.pcapng -d udp.port==62020,mp2t -Y "frame.number > 150000 && udp.payload contains 00:00:01:e0:00:00:80:80:05" -T fields -e frame.number -e udp.payload | Select-Object -Last 3
```

原片及 HEVC 副本 SHA256 与第 11 项一致，x265 fast ABR 12000k 耗时 23.35 秒，实际 11531151 bps。拼接 8 段后 7544 包内容和时间戳偏移检查均匹配，单发 125.68 秒，三次 FFmpeg 均退出 0。重复片不替代原生连续源。

准入 7544，clock_wait_packets、markers_without_unit、keyframe_wait_units 均 0。DRM PRIME 解码 7542、编码 7516，软件帧 0。解码与网络分支首帧 PTS 2904819233 → 2904858233，差 26 个帧间隔，与帧数差一致。边 10 推取 7542，边 11 推取 7517、clear_calls=1，均无队列丢弃。边 16 提交 3766、丢弃 3776，无等待或连接跳过。539 次采样均为 4K30，内核 NV12 ACTIVE，ps 累计 CPU 最高 51.2%，RSS 峰值/末值 32336/31676 KiB，载荷峰值 15456748 B，结束归零，预留释放各 138641，编码包进出各 30068，backpressureItems=12，无音频，漂移不适用。

抓取 154266 包，抓包丢弃 0，未命中 TS 跳号或丢弃过滤器。解析 7515 个 PTS 从 2904858000 到 2916129000，间隔均为 1500。第 153587 包原始 PES 头另确认末帧 2916130500，合计与编码数一致。VLC 9 张抽图，00001、00901、07201 内容不同，日志尾部截断，不能排除迟显。停源后仍监听，SIGINT 清理报 Cancelled: RTP runtime receive was stopped，退出 0，LightDM 已恢复。未目视或拔插。

### RKMPP 14 RTP HEVC → HDMI-A-2 + TS/UDP HEVC 2560×1440 60fps CBR 12Mbps

2026-12-25 6563c361，Windows FFmpeg 27232，.174 拼接 3315306、发流 3319941，.229 CLI 3596792、监控 3596793，VLC 29932 绑定 62020。

```sh
C:/Windows/System32/OpenSSH/scp.exe -P 10022 root@192.168.130.174:/home/tang/Video_weapon_skin_shuishan.mp4 D:/Code/MyCode/MediaTranscode/out/mt14-shuishan.mp4
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/mt14-shuishan.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -f mp4 D:/Code/MyCode/MediaTranscode/out/mt14-hevc.mp4
C:/Windows/System32/OpenSSH/scp.exe -P 10022 D:/Code/MyCode/MediaTranscode/out/mt14-hevc.mp4 root@192.168.130.174:/tmp/mt14r.mp4
for i in {1..8}; do printf 'file /tmp/mt14r.mp4\nduration 15.716667\n'; done >/tmp/mt14long.list; /usr/bin/ffmpeg -hide_banner -nostdin -n -f concat -safe 0 -auto_convert 0 -i /tmp/mt14long.list -map 0:v:0 -an -c:v copy /tmp/mt14long.mp4
for f in /tmp/mt14r.mp4 /tmp/mt14long.mp4; do /usr/bin/ffprobe -v error -select_streams v -show_packets -show_entries packet=pts,dts,flags,data_hash -show_data_hash sha256 -of csv=p=0 "$f"; done | awk -F, 'NR<=943{if($3~/K/)print "key",NR;h[NR-1]=$4;p[NR-1]=$1;d[NR-1]=$2;next}{i=NR-944;j=i%943;o=(i-j)*256;if($1!=p[j]+o||$2!=d[j]+o||$4!=h[j]||$4!~/SHA256/)bad++}END{print NR-943,bad+0}'
D:/Wireshark/dumpcap.exe -i 6 -f "src host 192.168.130.229 and dst host 192.168.96.122 and udp dst port 62020" -a duration:190 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt14r.pcapng
D:/VideoLAN/VLC/vlc.exe --intf dummy --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt14r.log --video-filter=scene --scene-ratio=900 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt14r- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt14r --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:62020 --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt14long.mp4 -map 0:v:0 -an -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt14r.pcapng -d udp.port==62020,mp2t -Y "mpeg-pes.pts" -T fields -e frame.number -e mpeg-pes.pts
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt14r.pcapng -d udp.port==62020,mp2t -Y "mp2t.analysis.skips || mp2t.analysis.drops" -T fields -e frame.number -e mp2t.analysis.skips
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt14r.pcapng -d udp.port==62020,mp2t -Y "frame.number > 150000 && udp.payload contains 00:00:01:e0:00:00:80:80:05" -T fields -e frame.number -e udp.payload | Select-Object -Last 3
```

原片及 HEVC 副本 SHA256 与第 11 项一致，x265 fast ABR 12000k 耗时 23.37 秒，x265 报告 11524.39 kb/s。拼接 8 段后 7544 包内容和时间戳偏移检查均匹配，单发 125.68 秒，三次 FFmpeg 均退出 0。重复片不替代原生连续源。

准入 7544，clock_wait_packets、markers_without_unit、keyframe_wait_units 均 0。DRM PRIME 解码 7542、编码 7516，软件帧 0。解码与网络分支首帧 PTS 2315546697 → 2315585697，差 26 个帧间隔，与帧数差一致。边 10 推取 7542，边 11 推取 7517、clear_calls=1，均无队列丢弃。边 16 提交 3766、丢弃 3776，无等待或连接跳过。568 次采样均为 4K30，内核 NV12 ACTIVE，ps 累计 CPU 最高 51.9%，RSS 峰值/末值 32568/31828 KiB，载荷峰值 15426780 B，结束归零，预留释放各 139075，编码包进出各 30068，backpressureItems=12，无音频，漂移不适用。

抓取 154614 包，抓包丢弃 0，未命中 TS 跳号或丢弃过滤器。解析 7515 个 PTS 从 2315586000 到 2326857000，间隔均为 1500。第 153643 包原始 PES 头另确认末帧 2326858500，合计与编码数一致。VLC 9 张抽图，00001、00901、07201 内容不同，日志尾部截断，不能排除迟显。停源后仍监听，SIGINT 清理报 Cancelled: RTP runtime receive was stopped，退出 0，LightDM 已恢复。未目视或拔插。

### RKMPP 15 RTP HEVC → HDMI-A-2 + TS/RTP H.264 2560×1440 60fps CBR 12Mbps

2026-12-25 6563c361，Windows FFmpeg 30508，.174 拼接 3347776、发流 3352304，.229 CLI 3620940、监控 3620941，VLC 2660 绑定 62020。

```sh
C:/Windows/System32/OpenSSH/scp.exe -P 10022 root@192.168.130.174:/home/tang/Video_weapon_skin_shuishan.mp4 D:/Code/MyCode/MediaTranscode/out/mt15-shuishan.mp4
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/mt15-shuishan.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -f mp4 D:/Code/MyCode/MediaTranscode/out/mt15-hevc.mp4
C:/Windows/System32/OpenSSH/scp.exe -P 10022 D:/Code/MyCode/MediaTranscode/out/mt15-hevc.mp4 root@192.168.130.174:/tmp/mt15r.mp4
for i in {1..8}; do printf 'file /tmp/mt15r.mp4\nduration 15.716667\n'; done >/tmp/mt15long.list; /usr/bin/ffmpeg -hide_banner -nostdin -n -f concat -safe 0 -auto_convert 0 -i /tmp/mt15long.list -map 0:v:0 -an -c:v copy /tmp/mt15long.mp4
for f in /tmp/mt15r.mp4 /tmp/mt15long.mp4; do /usr/bin/ffprobe -v error -select_streams v -show_packets -show_entries packet=pts,dts,flags,data_hash -show_data_hash sha256 -of csv=p=0 "$f"; done | awk -F, 'NR<=943{if($3~/K/)print "key",NR;h[NR-1]=$4;p[NR-1]=$1;d[NR-1]=$2;next}{i=NR-944;j=i%943;o=(i-j)*256;if($1!=p[j]+o||$2!=d[j]+o||$4!=h[j]||$4!~/SHA256/)bad++}END{print NR-943,bad+0}'
D:/Wireshark/dumpcap.exe -i 6 -f "src host 192.168.130.229 and dst host 192.168.96.122 and udp dst port 62020" -a duration:190 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt15r.pcapng
D:/VideoLAN/VLC/vlc.exe --intf dummy --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt15r.log --video-filter=scene --scene-ratio=900 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt15r- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62020
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt15r --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/mt15r.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt15long.mp4 -map 0:v:0 -an -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt15r.pcapng -d udp.port==62020,rtp -Y "mpeg-pes.pts" -T fields -e frame.number -e mpeg-pes.pts
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt15r.pcapng -d udp.port==62020,rtp -Y "mp2t.analysis.skips || mp2t.analysis.drops" -T fields -e frame.number -e mp2t.analysis.skips
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt15r.pcapng -d udp.port==62020,rtp -Y "frame.number > 150000 && udp.payload contains 00:00:01:e0:00:00:80:80:05" -T fields -e frame.number -e udp.payload | Select-Object -Last 3
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt15r.pcapng -d udp.port==62020,rtp -q -z rtp,streams
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt15r.pcapng -d udp.port==62020,rtp -Y "frame.time_delta > 0.09" -T fields -e frame.number -e frame.time_relative -e frame.time_delta -e rtp.seq
```

原片及 HEVC 副本 SHA256 与第 11 项一致，x265 fast ABR 12000k 耗时 23.31 秒，x265 报告 11524.39 kb/s。拼接 8 段后 7544 包内容和时间戳偏移检查均匹配，单发 125.68 秒，三次 FFmpeg 均退出 0。重复片不替代原生连续源。

准入 7544，clock_wait_packets、markers_without_unit、keyframe_wait_units 均 0。DRM PRIME 解码 7542、编码 7516，软件帧 0。解码与网络分支首帧 PTS 704756422 → 704795422，差 26 个帧间隔，与帧数差一致。边 10 推取 7542，边 11 推取 7517、clear_calls=1，均无队列丢弃。边 16 提交 3766、丢弃 3776，无等待或连接跳过。554 次采样均为 4K30，内核 NV12 ACTIVE，ps 累计 CPU 最高 53.1%，RSS 峰值/末值 33632/33632 KiB，载荷峰值 15493906 B，结束归零，预留释放各 138829，编码包进出各 30068，backpressureItems=12，无音频，漂移不适用。

抓取 154500 包，抓包丢弃 0，SDP PT 33 MP2T/90000，TShark RTP 流统计丢失 0，平均/最大抖动 0.618/4.455 ms，最大到包间隔 95.910 ms 在第 154271 包，晚于最后的视频 PES 起始包。未命中 TS 跳号或丢弃过滤器。解析 7515 个 PTS 从 704796000 到 716067000，间隔均为 1500。第 153587 包原始 PES 头另确认末帧 716068500，合计与编码数一致。VLC 9 张抽图，00001、00901、07201 内容不同，日志仅到解码器初始化，不能排除迟显。停源后仍监听，SIGINT 清理报 Cancelled: RTP runtime receive was stopped，退出 0，LightDM 已恢复。未目视或拔插。

### RKMPP 16 RTP HEVC → HDMI-A-2 + TS/RTP HEVC 2560×1440 60fps CBR 12Mbps

2026-12-25 6563c361，Windows FFmpeg 10836，.174 拼接 3379697、发流 3384445，.229 CLI 3644721、监控 3644722，VLC 27016 绑定 62020。

```sh
C:/Windows/System32/OpenSSH/scp.exe -P 10022 root@192.168.130.174:/home/tang/Video_weapon_skin_shuishan.mp4 D:/Code/MyCode/MediaTranscode/out/mt16-shuishan.mp4
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/mt16-shuishan.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -f mp4 D:/Code/MyCode/MediaTranscode/out/mt16-hevc.mp4
C:/Windows/System32/OpenSSH/scp.exe -P 10022 D:/Code/MyCode/MediaTranscode/out/mt16-hevc.mp4 root@192.168.130.174:/tmp/mt16r.mp4
for i in {1..8}; do printf 'file /tmp/mt16r.mp4\nduration 15.716667\n'; done >/tmp/mt16long.list; /usr/bin/ffmpeg -hide_banner -nostdin -n -f concat -safe 0 -auto_convert 0 -i /tmp/mt16long.list -map 0:v:0 -an -c:v copy /tmp/mt16long.mp4
for f in /tmp/mt16r.mp4 /tmp/mt16long.mp4; do /usr/bin/ffprobe -v error -select_streams v -show_packets -show_entries packet=pts,dts,flags,data_hash -show_data_hash sha256 -of csv=p=0 "$f"; done | awk -F, 'NR<=943{if($3~/K/)print "key",NR;h[NR-1]=$4;p[NR-1]=$1;d[NR-1]=$2;next}{i=NR-944;j=i%943;o=(i-j)*256;if($1!=p[j]+o||$2!=d[j]+o||$4!=h[j]||$4!~/SHA256/)bad++}END{print NR-943,bad+0}'
D:/Wireshark/dumpcap.exe -i 6 -f "src host 192.168.130.229 and dst host 192.168.96.122 and udp dst port 62020" -a duration:190 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt16r.pcapng
D:/VideoLAN/VLC/vlc.exe --intf dummy --extraintf=rc --rc-host=127.0.0.1:63016 --rc-quiet --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt16r.log --video-filter=scene --scene-ratio=900 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt16r- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62020
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt16r --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/mt16r.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt16long.mp4 -map 0:v:0 -an -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt16r.pcapng -d udp.port==62020,rtp -Y "mpeg-pes.pts" -T fields -e frame.number -e mpeg-pes.pts
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt16r.pcapng -d udp.port==62020,rtp -Y "mp2t.analysis.skips || mp2t.analysis.drops" -T fields -e frame.number -e mp2t.analysis.skips
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt16r.pcapng -d udp.port==62020,rtp -Y "frame.number > 150000 && udp.payload contains 00:00:01:e0:00:00:80:80:05" -T fields -e frame.number -e udp.payload | Select-Object -Last 3
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt16r.pcapng -d udp.port==62020,rtp -q -z rtp,streams
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt16r.pcapng -d udp.port==62020,rtp -Y "frame.time_delta > 0.085" -T fields -e frame.number -e frame.time_relative -e frame.time_delta -e rtp.seq
```

原片及 HEVC 副本 SHA256 与第 11 项一致，x265 fast ABR 12000k 耗时 23.26 秒，x265 报告 11524.39 kb/s。拼接 8 段后 7544 包内容和时间戳偏移检查均匹配，单发 125.68 秒，三次 FFmpeg 均退出 0。重复片不替代原生连续源。

准入 7544，clock_wait_packets、markers_without_unit、keyframe_wait_units 均 0。DRM PRIME 解码 7542、编码 7516，软件帧 0。解码与网络分支首帧 PTS 3715004281 → 3715043281，差 26 个帧间隔，与帧数差一致。边 10 推取 7542，边 11 推取 7517、clear_calls=1，均无队列丢弃。边 16 提交 3766、丢弃 3776，无等待或连接跳过。541 次采样均为 4K30，内核 NV12 ACTIVE，ps 累计 CPU 最高 52.9%，RSS 峰值/末值 32804/0（最后非零 32804） KiB，载荷峰值 15433559 B，结束归零，预留释放各 138928，编码包进出各 30068，backpressureItems=12，无音频，漂移不适用。

抓取 154371 包，抓包丢弃 0，SDP PT 33 MP2T/90000，TShark RTP 流统计丢失 0，平均/最大抖动 0.614/3.852 ms，最大到包间隔 86.003 ms 在第 153937 包，晚于最后的视频 PES 起始包。未命中 TS 跳号或丢弃过滤器。解析 7515 个 PTS 从 3715044000 到 3726315000，间隔均为 1500。第 153643 包原始 PES 头另确认末帧 3726316500，合计与编码数一致。VLC 9 张抽图，00001、00901、07201 内容不同，RC 三次 stats 均为 demux 667 KiB、解码 2、显示及丢失 0，与抽图不符，不据此判断丢帧。RC quit 返回 0，日志正常关闭。初始缓冲完成（984 ms 内缓存 1083 ms）后连续 5 次 too late（82、65、48、32、15 ms），另有可能迟显 1 ms 提示，随后无同类警告。退出时 Direct3D11 报 SetThumbNailClip failed: 0x800706F4。未定位迟显原因。停源后仍监听，SIGINT 清理报 Cancelled: RTP runtime receive was stopped，退出 0，LightDM 已恢复。未目视或拔插。

### RKMPP 17 RTP HEVC → HDMI-A-2 + RTSP Publish H.264 2560×1440 60fps CBR 12Mbps

2026-12-25 6563c361，Windows FFmpeg 30292，.174 拼接 3415536、发流 3419744，.229 MediaMTX 3669481、CLI 3670487、监控 3670488，VLC 31520。

```sh
C:/Windows/System32/OpenSSH/scp.exe -P 10022 root@192.168.130.174:/home/tang/Video_weapon_skin_shuishan.mp4 D:/Code/MyCode/MediaTranscode/out/mt17-shuishan.mp4
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/mt17-shuishan.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -f mp4 D:/Code/MyCode/MediaTranscode/out/mt17-hevc.mp4
C:/Windows/System32/OpenSSH/scp.exe -P 10022 D:/Code/MyCode/MediaTranscode/out/mt17-hevc.mp4 root@192.168.130.174:/tmp/mt17r.mp4
for i in {1..8}; do printf 'file /tmp/mt17r.mp4\nduration 15.716667\n'; done >/tmp/mt17long.list; /usr/bin/ffmpeg -hide_banner -nostdin -n -f concat -safe 0 -auto_convert 0 -i /tmp/mt17long.list -map 0:v:0 -an -c:v copy /tmp/mt17long.mp4
for f in /tmp/mt17r.mp4 /tmp/mt17long.mp4; do /usr/bin/ffprobe -v error -select_streams v -show_packets -show_entries packet=pts,dts,flags,data_hash -show_data_hash sha256 -of csv=p=0 "$f"; done | awk -F, 'NR<=943{if($3~/K/)print "key",NR;h[NR-1]=$4;p[NR-1]=$1;d[NR-1]=$2;next}{i=NR-944;j=i%943;o=(i-j)*256;if($1!=p[j]+o||$2!=d[j]+o||$4!=h[j]||$4!~/SHA256/)bad++}END{print NR-943,bad+0}'
printf '%s\n' 'rtspTransports: [tcp]' 'rtmp: no' 'hls: no' 'webrtc: no' 'srt: no' 'moq: no' 'authInternalUsers:' '- user: any' '  ips: [127.0.0.1]' '  permissions: [{action: publish, path: hdmi}]' '- user: any' '  ips: [192.168.96.122]' '  permissions: [{action: read, path: hdmi}]' 'paths: {hdmi: {}}' >/tmp/mt17r.yml; /home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mt17r.yml </dev/null >/tmp/mt17r.mtx 2>&1 & mp=$!; echo SERVER=$mp; sleep 1; tail -4 /tmp/mt17r.mtx
D:/Wireshark/dumpcap.exe -i 6 -f "host 192.168.130.229 and host 192.168.96.122 and tcp port 8554" -a duration:190 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt17r.pcapng
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt17r --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt17long.mp4 -map 0:v:0 -an -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
D:/VideoLAN/VLC/vlc.exe --intf dummy --extraintf=rc --rc-host=127.0.0.1:63017 --rc-quiet --no-one-instance --no-media-library --rtsp-tcp --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt17r.log --video-filter=scene --scene-ratio=900 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt17r- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtsp://192.168.130.229:8554/hdmi
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt17r.pcapng -d tcp.port==8554,rtsp -Y "rtp.marker == 1" -T fields -e frame.number -e rtp.marker -e rtp.timestamp
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt17r.pcapng -d tcp.port==8554,rtsp -Y "tcp.analysis.retransmission || tcp.analysis.lost_segment || tcp.analysis.zero_window" -T fields -e frame.number
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt17r.pcapng -d tcp.port==8554,rtsp -Y "rtp.marker == 1" -T fields -e frame.number -e rtp.marker -e rtp.seq
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt17r.pcapng -d tcp.port==8554,rtsp -Y "frame.number > 92490 && frame.number <= 92800" -T fields -e rtp.seq -e rtp.payload
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt17r.pcapng -d tcp.port==8554,rtsp -Y "frame.number > 98900 && frame.number <= 99210" -T fields -e rtp.seq -e rtp.payload
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt17r.pcapng -d tcp.port==8554,rtsp -Y "frame.number > 150059 && frame.number <= 150369" -T fields -e rtp.seq -e rtp.payload
```

原片及 HEVC 副本 SHA256 与第 16 项一致，x265 fast ABR 12000k 耗时 23.32 秒，11524.39 kb/s。8 段共 7544 包内容及时间戳偏移匹配，单发 125.68 秒，三次 FFmpeg 退出 0。预拼接片不替代原生连续源。

准入 7544，clock_wait_packets、markers_without_unit、keyframe_wait_units 均 0。DRM PRIME 解码和编码各 7542，软件帧 0，解码及网络分支首帧 PTS 均为 1372310009。边 9–14 各推取 7542、丢弃 0，边 15 提交 3768、丢弃 3774，末次无等待或连接跳过。619 次显示采样均为 4K30，内核 NV12，ps 累计 CPU 最高 32.8%，RSS 峰值/末值 30640/30640 KiB，载荷峰值 15174831 B、结束归零，预留释放各 139253，编码包进出各 7542，backpressureItems=18。无音频，漂移不适用。

MediaMTX 12:51:22 发布，因 1472 > 1452 重新分包，12:51:39 VLC 加入。接收端抓取 175346 包，抓包丢弃 0，TCP 重传、缺段、零窗口过滤无命中。转发侧 6567 个 RTP marker 时间戳 3456359012 至 3466208012，步长均 1500。不能据此证明发布端原始分包。VLC 共 8 张抽图，00001、00901、06301 内容不同。中段 RC stats 解码 2460、显示 1219、丢失 1、不连续 2、损坏 0，末次已停止无统计，quit 成功。

VLC 首次迟显 13 ms，随后 live555 报 lost 8759 bytes 并扩容至 500000。按连续 FU-A 负载减每包 2 字节分片头再补 1 字节 NAL 头，序号 16835–17014 的 IDR 为 258759 B，与 250000 B 缓冲差值恰好吻合。另两组 21116–21297、55340–55523 分别为 261458、264012 B。支持接收缓冲截断解释，未证明迟显根因。另有 5 次迟显 860–905 ms。停源后 MediaMTX 于 12:53:38 报发布端读超时并关闭会话。VLC 报 10 秒无数据、EOF 后另有 5 次迟显 9343–9409 ms，退出时 SetThumbNailClip failed: 0x800706F4。CLI 仍监听，SIGINT 清理报 Cancelled: RTP runtime receive was stopped，CLI 和服务均退出 0，LightDM 已恢复。未目视或拔插。

### RKMPP 18 RTP HEVC → HDMI-A-2 + RTSP Publish HEVC 2560×1440 60fps CBR 12Mbps

2026-12-25 6563c361，Windows FFmpeg 10572，.174 拼接 3456706、发流 3461463，.229 MediaMTX 3699455、CLI 3702155、监控 3702156，VLC 8632。

```sh
C:/Windows/System32/OpenSSH/scp.exe -P 10022 root@192.168.130.174:/home/tang/Video_weapon_skin_shuishan.mp4 D:/Code/MyCode/MediaTranscode/out/mt18-shuishan.mp4
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/mt18-shuishan.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -f mp4 D:/Code/MyCode/MediaTranscode/out/mt18-hevc.mp4
C:/Windows/System32/OpenSSH/scp.exe -P 10022 D:/Code/MyCode/MediaTranscode/out/mt18-hevc.mp4 root@192.168.130.174:/tmp/mt18r.mp4
for i in {1..8}; do printf 'file /tmp/mt18r.mp4\nduration 15.716667\n'; done >/tmp/mt18long.list; /usr/bin/ffmpeg -hide_banner -nostdin -n -f concat -safe 0 -auto_convert 0 -i /tmp/mt18long.list -map 0:v:0 -an -c:v copy /tmp/mt18long.mp4
for f in /tmp/mt18r.mp4 /tmp/mt18long.mp4; do /usr/bin/ffprobe -v error -select_streams v -show_packets -show_entries packet=pts,dts,flags,data_hash -show_data_hash sha256 -of csv=p=0 "$f"; done | awk -F, 'NR<=943{if($3~/K/)print "key",NR;h[NR-1]=$4;p[NR-1]=$1;d[NR-1]=$2;next}{i=NR-944;j=i%943;o=(i-j)*256;if($1!=p[j]+o||$2!=d[j]+o||$4!=h[j]||$4!~/SHA256/)bad++}END{print NR-943,bad+0}'
printf '%s\n' 'rtspTransports: [tcp]' 'rtmp: no' 'hls: no' 'webrtc: no' 'srt: no' 'moq: no' 'authInternalUsers:' '- user: any' '  ips: [127.0.0.1]' '  permissions: [{action: publish, path: hdmi}]' '- user: any' '  ips: [192.168.96.122]' '  permissions: [{action: read, path: hdmi}]' 'paths: {hdmi: {}}' >/tmp/mt18r.yml; /home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mt18r.yml </dev/null >/tmp/mt18r.mtx 2>&1 & mp=$!; echo SERVER=$mp; sleep 1; tail -4 /tmp/mt18r.mtx
D:/Wireshark/dumpcap.exe -i 6 -f "host 192.168.130.229 and host 192.168.96.122 and tcp port 8554" -a duration:190 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt18r.pcapng
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt18r --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt18long.mp4 -map 0:v:0 -an -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
D:/VideoLAN/VLC/vlc.exe --intf dummy --extraintf=rc --rc-host=127.0.0.1:63018 --rc-quiet --no-one-instance --no-media-library --rtsp-tcp --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt18r.log --video-filter=scene --scene-ratio=900 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt18r- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtsp://192.168.130.229:8554/hdmi
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt18r.pcapng -d tcp.port==8554,rtsp -Y "rtp.marker == 1" -T fields -e frame.number -e rtp.marker -e rtp.timestamp
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt18r.pcapng -d tcp.port==8554,rtsp -Y "tcp.analysis.retransmission || tcp.analysis.lost_segment || tcp.analysis.zero_window" -T fields -e frame.number
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt18r.pcapng -d tcp.port==8554,rtsp -Y "rtp.marker == 1" -T fields -e frame.number -e rtp.marker -e rtp.seq
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt18r.pcapng -d tcp.port==8554,rtsp -Y "frame.number > 5228 && frame.number <= 5608" -T fields -e rtp.seq -e rtp.payload
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt18r.pcapng -d tcp.port==8554,rtsp -Y "frame.number > 5813 && frame.number <= 6193" -T fields -e rtp.seq -e rtp.payload
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt18r.pcapng -d tcp.port==8554,rtsp -Y "sdp" -V | Select-String 'a=|fmtp|sprop-|rtpmap'
```

原片及 HEVC 副本 SHA256 与第 17 项一致，x265 fast ABR 12000k 耗时 23.33 秒，11524.39 kb/s。8 段共 7544 包内容及时间戳偏移匹配，单发 125.68 秒，三次 FFmpeg 退出 0。预拼接片不替代原生连续源。

准入 7544，clock_wait_packets、markers_without_unit、keyframe_wait_units 均 0。DRM PRIME 解码和编码各 7542，软件帧 0，解码及网络分支首帧 PTS 均为 187818067。边 9–14 各推取 7542、丢弃 0，边 15 提交 3766、丢弃 3776，末次无等待或连接跳过。587 次显示采样均为 4K30，内核 NV12，ps 累计 CPU 最高 32.9%，RSS 峰值/末值 29896/29896 KiB，载荷峰值 15248033 B、结束归零，预留释放各 137455，编码包进出各 7542，backpressureItems=18。无音频，漂移不适用。

MediaMTX 12:59:49 发布，因 1472 > 1452 重新分包，13:00:01 VLC 加入。接收端抓取 181985 包，抓包丢弃 0，TCP 重传、缺段、零窗口过滤无命中。转发侧 6803 个 RTP marker 时间戳 3437617425 至 3447820425，步长均 1500。不能据此证明发布端原始分包。VLC 共 8 张抽图，00001、00901、06301 内容不同。RC stats 三次显示 1045/4070/6194、丢失均 3、不连续均 2、损坏均 1。解码计数 2118/8168/12416 超过实际帧数，不作帧数依据。停播后无统计，quit 成功。

VLC 两次 buffer deadlock prevented，等待 VPS/SPS/PPS 期间 live555 报 lost 8110 bytes 并扩容至 500000。转发 SDP 含 sprop-vps/sps/pps。按连续 HEVC FU 负载减每包 3 字节再补 2 字节 NAL 头，序号 20092–20271 的类型 1 单元为 258110 B，与 250000 B 缓冲差值吻合。20448–20662 的类型 19 单元为 308417 B。支持接收缓冲截断解释，未证明参数集等待及迟显根因。VLC 有 21、9、9 ms 迟显，D3D11VA 报切片数及表面尺寸警告。停源后 MediaMTX 于 13:02:05 报发布端读超时并关闭会话。VLC 报 10 秒无数据、EOF 后另有 5 次迟显 9421–9486 ms，退出时 SetThumbNailClip failed: 0x800706F4。CLI 仍监听，SIGINT 清理报 Cancelled: RTP runtime receive was stopped，CLI 和服务均退出 0，LightDM 已恢复。未目视或拔插。

### 第 17、18 项 RTSP 截断定位

本机 VLC 3.0.24 的 [live555.cpp](https://github.com/videolan/vlc/blob/3.0.24/modules/access/live555.cpp#L1915-L1943) 在收到非零截断字节数后记录 lost，再尝试将缓冲翻倍。[初始值](https://github.com/videolan/vlc/blob/3.0.24/modules/access/live555.cpp#L88) 为 250000 B。两次日志分别对应 258759 − 250000 = 8759 B、258110 − 250000 = 8110 B。扩容不补回本次截断内容。这个计数不能用作网络丢包数。

按 [H.264 FU](https://www.rfc-editor.org/rfc/rfc6184#section-5.8) 与 [HEVC FU](https://www.rfc-editor.org/rfc/rfc7798#section-4.4.3)，改变分片边界不改变原 NAL 长度。共享代码 FFmpegOutputContextFactory::open 传入规划的 rtsp_transport，未设置 pkt_size；FFmpegFileMuxSession 调用 avformat_write_header。板上 FFmpeg 92aec19 的 RTSP muxer 默认 pkt_size 为 1472，符合 MediaMTX 重分包日志。缩小 RTP 包不能解决上述截断。

在 .229 运行 ffmpeg -hide_banner -h muxer=rtsp、-h encoder=h264_rkmpp 和 -h encoder=hevc_rkmpp，两种编码器专有 split 选项均只读。版本查询另报 mpp_platform: client 12 driver is not ready!，未证明与截断有关。MediaRkmppEncoderCompletionAdapter::readAfterOpen 仅在 splitMode 为 0 等条件成立时确认整帧输出。不能直接启用切片并沿用这份契约，也没有依据把 VLC 缓冲大小写成通用编码上限。

保留两项待验。接收截断已定位，迟显、参数集等待和发布端重连仍需独立验证。上述抓包只覆盖 MediaMTX 至 VLC，未验证发布端原始 RTP 序列或 Windows 编码器。

### RKMPP 18 补测 RTP HEVC → HDMI-A-2 + RTSP Publish HEVC 2560×1440 60fps CBR 12Mbps 服务中断

2026-12-25 6563c361，Windows FFmpeg 32724，.174 拼接 3503434、发流 3506989，.229 MediaMTX 3749326 → 3752470、CLI 3749818、监控 3749819、tcpdump 3752253，VLC 34108 → 34068。

```sh
C:/Windows/System32/OpenSSH/scp.exe -P 10022 root@192.168.130.174:/home/tang/Video_weapon_skin_shuishan.mp4 D:/Code/MyCode/MediaTranscode/out/mt18x-shuishan.mp4
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/mt18x-shuishan.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -f mp4 D:/Code/MyCode/MediaTranscode/out/mt18x-hevc.mp4
C:/Windows/System32/OpenSSH/scp.exe -P 10022 D:/Code/MyCode/MediaTranscode/out/mt18x-hevc.mp4 root@192.168.130.174:/tmp/mt18xr.mp4
for i in {1..8}; do printf 'file /tmp/mt18xr.mp4\nduration 15.716667\n'; done >/tmp/mt18xlong.list; /usr/bin/ffmpeg -hide_banner -nostdin -n -f concat -safe 0 -auto_convert 0 -i /tmp/mt18xlong.list -map 0:v:0 -an -c:v copy /tmp/mt18xlong.mp4
for f in /tmp/mt18xr.mp4 /tmp/mt18xlong.mp4; do /usr/bin/ffprobe -v error -select_streams v -show_packets -show_entries packet=pts,dts,flags,data_hash -show_data_hash sha256 -of csv=p=0 "$f"; done | awk -F, 'NR<=943{if($3~/K/)print "key",NR;h[NR-1]=$4;p[NR-1]=$1;d[NR-1]=$2;next}{i=NR-944;j=i%943;o=(i-j)*256;if($1!=p[j]+o||$2!=d[j]+o||$4!=h[j]||$4!~/SHA256/)bad++}END{print NR-943,bad+0}'
printf '%s\n' 'rtspTransports: [tcp]' 'rtmp: no' 'hls: no' 'webrtc: no' 'srt: no' 'moq: no' 'authInternalUsers:' '- user: any' '  ips: [127.0.0.1]' '  permissions: [{action: publish, path: hdmi}]' '- user: any' '  ips: [192.168.96.122]' '  permissions: [{action: read, path: hdmi}]' 'paths: {hdmi: {}}' >/tmp/mt18xr.yml; /home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mt18xr.yml </dev/null >/tmp/mt18xr.mtx 2>&1 & mp=$!; echo SERVER=$mp; sleep 1; tail -4 /tmp/mt18xr.mtx
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt18xr --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt18xlong.mp4 -map 0:v:0 -an -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200'
D:/VideoLAN/VLC/vlc.exe --intf dummy --extraintf=rc --rc-host=127.0.0.1:63028 --rc-quiet --no-one-instance --no-media-library --rtsp-tcp --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt18xr.log --video-filter=scene --scene-ratio=900 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt18xr- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtsp://192.168.130.229:8554/hdmi
if [ "$(readlink /proc/$mp/exe)" = /home/tang/mediamtx-hdmi-v1.22.1/mediamtx ]; then date +%T.%N; kill -INT $mp; wait $mp; echo OLD_RC=$?; /usr/sbin/tcpdump -i lo -s 0 -w /tmp/mt18xr.pcap 'tcp port 8554' >/tmp/mt18xr.cap 2>&1 & dp=$!; echo CAP=$dp; sleep 6; date +%T.%N; /home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mt18xr.yml </dev/null >/tmp/mt18xb.mtx 2>&1 & mp=$!; echo SERVER=$mp; sleep 1; tail -4 /tmp/mt18xb.mtx; sleep 5; kill -INT $dp; wait $dp; cat /tmp/mt18xr.cap; tail -3 /tmp/mt18xb.mtx; grep -E 'first_packet=|Broken pipe' /tmp/mt18xr.cli|tail -3; fi
D:/VideoLAN/VLC/vlc.exe --intf dummy --extraintf=rc --rc-host=127.0.0.1:63029 --rc-quiet --no-one-instance --no-media-library --rtsp-tcp --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt18xb.log --video-filter=scene --scene-ratio=900 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt18xb- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtsp://192.168.130.229:8554/hdmi
C:/Windows/System32/OpenSSH/scp.exe root@192.168.130.229:/tmp/mt18xr.pcap D:/Code/MyCode/MediaTranscode/out/acceptance/mt18xr.pcap
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt18xr.pcap -d tcp.port==8554,rtsp -Y "rtp.timestamp == 3429812067" -T fields -e rtp.seq -e rtp.timestamp -e rtp.marker -e rtp.payload
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt18xr.pcap -d tcp.port==8554,rtsp -Y "sdp" -V | Select-String 'a=|fmtp|sprop-|rtpmap'
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt18xr.pcap -d tcp.port==8554,rtsp -Y "sdp" -T fields -e tcp.payload
```

水扇原片及 HEVC 副本哈希同第 18 项。x265 fast ABR 12000k 耗时 23.49 秒、11524.39 kb/s。8 段 7544 包及时间戳校验一致，单发 125.68 秒，三次 FFmpeg 均退出 0。预拼接片不替代原生连续源。

13:09:05 发布 b6dd9ae7，13:09:18 VLC 读取。13:09:31.931 停专用服务器，31.951 Broken pipe (-32)，32.037 output_id=1 waiting_for_random_access，33.035、35.039、37.035 写头失败。37.975 重启服务，39.043 resumed first_packet=video_key，39.069 running，发布会话 7897bced。等待 7.092 秒期间 28 次采样未见设备等待，HDMI 提交 805 → 1008，恢复后 1016。全程同一 CLI 与源进程。

发布端回环抓取 1501 包，内核丢弃 0。新会话首个 RTP 时间戳 3429812067，序号 3753–3834 连续，HEVC FU 首尾 620193/620153，中间 620113，末包 marker，重组类型 19 IDR 118478 B。按时间戳逐包筛选，排除同一 TCP 段内后续帧。ANNOUNCE 含 VPS/SPS/PPS，原始 TCP 中 sprop-pps 解码为 4401c0f3c04d90 后附零字节，需核对发布端长度来源。两轮 MediaMTX 均报告 1472 > 1452 重新分包。

首个 VLC 有 1 张抽图。13:09:53 另起 VLC 读取，5 张抽图中前两张画面不同，RC 显示 2436、丢失 9、损坏 0、不连续 2。未证明原播放器自动恢复。两轮 live555 分别截断 8110/7830 B，EOF 前迟显最高 13/650 ms，10 秒无数据 EOF 后最高 9462/9713 ms，均报 SetThumbNailClip failed，首轮另报 buffer deadlock prevented。两轮 RC quit 成功。

准入 7544，DRM PRIME 解码编码各 7542，软件帧 0，边 9–14 各推取 7542 无丢弃，边 15 提交 3766、丢弃 3776。520 次显示模式采样均 4K30，ps 累计 CPU 最高 32.9%，RSS 峰值/末值 30600 KiB，载荷峰值 15335909 B、结束归零，预留释放各 137024，编码包进出各 7542，backpressureItems=18，无音频。停源后 13:11:20 发布连接读超时，CLI 仍监听，SIGINT 清理报 Cancelled: RTP runtime receive was stopped，CLI 及两轮服务均退出 0，LightDM 已恢复。未目视或拔插。

### RKMPP 23 拔插 RTSP H.264 → HDMI-A-2 + TS/UDP HEVC 2560×1440 60fps CBR 12Mbps

2026-12-25 原库 6563c361，.174 拼接 3551787、发流 3554133，.229 MediaMTX 3789656，VLC 14888。

```sh
for i in {1..8}; do printf 'file /home/tang/Video_weapon_skin_shuishan.mp4\nduration 15.716667\n'; done >/tmp/mt23z-long.list; /usr/bin/ffmpeg -hide_banner -nostdin -n -f concat -safe 0 -auto_convert 0 -i /tmp/mt23z-long.list -map 0:v:0 -an -c:v copy /tmp/mt23z-long.mp4
for f in /home/tang/Video_weapon_skin_shuishan.mp4 /tmp/mt23z-long.mp4; do /usr/bin/ffprobe -v error -select_streams v -show_packets -show_entries packet=pts,dts,data_hash -show_data_hash sha256 -of csv=p=0 "$f"; done | awk -F, 'NR<=943{h[NR-1]=$3;next}{i=NR-944;if($1!=i*1000||$2!=i*1000||$3!=h[i%943]||$3!~/SHA256/)bad++}END{print NR-943,bad+0}'
printf '%s\n' 'rtspTransports: [tcp]' 'rtmp: no' 'hls: no' 'webrtc: no' 'srt: no' 'moq: no' 'authInternalUsers:' '- user: any' '  ips: [192.168.130.174]' '  permissions: [{action: publish, path: hdmi}]' '- user: any' '  ips: [127.0.0.1]' '  permissions: [{action: read, path: hdmi}]' 'paths: {hdmi: {}}' >/tmp/mt23z.yml; /home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mt23z.yml </dev/null >/tmp/mt23z.mtx 2>&1 & mp=$!; echo SERVER=$mp; sleep 1; tail -4 /tmp/mt23z.mtx
D:/Wireshark/dumpcap.exe -i 6 -f "src host 192.168.130.229 and dst host 192.168.96.122 and udp dst port 62020" -a duration:165 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt23z.pcapng
D:/VideoLAN/VLC/vlc.exe --intf dummy --extraintf=rc --rc-host=127.0.0.1:63023 --rc-quiet --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt23z.log --video-filter=scene --scene-ratio=900 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt23z- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt23z-long.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://192.168.130.229:8554/hdmi
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt23z --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/hdmi --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:62020 --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt23z.pcapng -d udp.port==62020,mp2t -Y "mpeg-pes.pts" -T fields -e frame.number -e mpeg-pes.pts
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt23z.pcapng -d udp.port==62020,mp2t -Y "mp2t.analysis.skips || mp2t.analysis.drops" -T fields -e frame.number -e mp2t.analysis.skips
```

8 段 7544 包及时间戳校验匹配，拼接、发流均退出 0。桌面占用 DRM，首次 CLI 3791384、采样 3791385 报 dedicated HDMI requires DRM master (native=16)，退出 1。临时停 LightDM，同一发流中原命令重试 CLI 3792906、采样 3792907。13:19:51.312 提交 1551 后等待，54.073 恢复至 1557，期间 encodedPacketsPopped 12392 → 12995。现场确认拔插后运动恢复。末次提交 2824、等待跳过 140，边 18 丢弃 2857，DRM PRIME 解码 5821、编码 5802，软件帧 0。331 次 ps 累计 CPU 最高 64.5%，RSS 峰值/末值 50208/33292 KiB，322 行模式均为 4K30。载荷峰值 11796158 B、末值 0，预留释放各 115419，workerErrors=0，无音频。停源 CLI 自然退出 0，服务退出 0，桌面恢复。

抓取 118360 包，抓包丢弃 0，未命中 TS 跳号或丢弃。解析 5801 个 PTS，第 3092 → 3093 个相差 2827，其余 5799 个间隔均为 1500。时间接近拔插，因果未定。VLC 7 图，首图与 01801 内容不同，6 次迟显最大 78 ms，退出 SetThumbNailClip failed。预拼接片且中途接入，未通过完整门禁。

### 2026-12-25 RKMPP 全局头隔离构建 a58d8cca

重连 ANNOUNCE 的 PPS 多出 64 个零字节。原库 rkmpp_encode_init 在 0xab464 分配 pkt_len + 64，0xab478 同样加 64 写入有效长度。按 [FFmpeg 契约](https://github.com/FFmpeg/FFmpeg/blob/n8.0/libavcodec/avcodec.h#L485-L486) 和 [NVENC 实现](https://github.com/FFmpeg/FFmpeg/blob/n8.0/libavcodec/nvenc.c#L1974-L1975)，仅修正 RKMPP H.264/HEVC 的有效长度，不改变共享参数复制、封装器、内存所有权或 Windows 依赖。两位独立审查者对 a58d8cca 限定源码均 PASS。

.229 原 /home/tang/ffmpeg-rkmpp-bfe755c0 的 libavcodec.so.62 与 /home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry 构建件 SHA256 同为 ab73c4c3719c26817bbe8818fa56f414354af707b26e6c104f2bb3c85434b3e7。后者 92aec19 原树只读，复制到 /home/tang/ffmpeg-rkmpp-92aec19-pps/src 沿用原配置增量编译，退出 0。该目录 libavcodec/libavcodec.so.62 的 SHA256 为 c935915f7e61bfe32be1c01c94371d00af805320bfc4cc48ac3454057c23e338，无 RPATH/RUNPATH。未安装或切换运行库，仍需对两种编码的首次发布、重连及参数集做实测。该问题与 VLC 大 NAL 截断分开跟踪。

### RKMPP 24 拔插 RTSP H.264 → HDMI-A-2 + TS/RTP H.264 2560×1440 60fps CBR 12Mbps

2026-12-25 6563c361，进程映射为 ffmpeg-rkmpp-bfe755c0，.174 拼接 3575482、发流 3578307，.229 MediaMTX 3806655、CLI 3808511、采样 3808512，VLC 19956。

```sh
for i in {1..8}; do printf 'file /home/tang/Video_weapon_skin_shuishan.mp4\nduration 15.716667\n'; done >/tmp/mt24z-long.list; /usr/bin/ffmpeg -hide_banner -nostdin -n -f concat -safe 0 -auto_convert 0 -i /tmp/mt24z-long.list -map 0:v:0 -an -c:v copy /tmp/mt24z-long.mp4
for f in /home/tang/Video_weapon_skin_shuishan.mp4 /tmp/mt24z-long.mp4; do /usr/bin/ffprobe -v error -select_streams v -show_packets -show_entries packet=pts,dts,data_hash -show_data_hash sha256 -of csv=p=0 "$f"; done | awk -F, 'NR<=943{h[NR-1]=$3;next}{i=NR-944;if($1!=i*1000||$2!=i*1000||$3!=h[i%943]||$3!~/SHA256/)bad++}END{print NR-943,bad+0}'
printf '%s\n' 'rtspTransports: [tcp]' 'rtmp: no' 'hls: no' 'webrtc: no' 'srt: no' 'moq: no' 'authInternalUsers:' '- user: any' '  ips: [192.168.130.174]' '  permissions: [{action: publish, path: hdmi}]' '- user: any' '  ips: [127.0.0.1]' '  permissions: [{action: read, path: hdmi}]' 'paths: {hdmi: {}}' >/tmp/mt24z.yml; /home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mt24z.yml </dev/null >/tmp/mt24z.mtx 2>&1 & mp=$!; echo SERVER=$mp; sleep 1; tail -4 /tmp/mt24z.mtx
D:/Wireshark/dumpcap.exe -i 6 -f "src host 192.168.130.229 and dst host 192.168.96.122 and udp dst port 62020" -a duration:165 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt24z.pcapng
D:/VideoLAN/VLC/vlc.exe --intf dummy --extraintf=rc --rc-host=127.0.0.1:63024 --rc-quiet --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt24z.log --video-filter=scene --scene-ratio=900 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt24z- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62020
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt24z-long.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://192.168.130.229:8554/hdmi
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt24z --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/hdmi --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/mt24z.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt24z.pcapng -d udp.port==62020,rtp -Y "mpeg-pes.pts" -T fields -e frame.number -e mpeg-pes.pts
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt24z.pcapng -d udp.port==62020,rtp -Y "mp2t.analysis.skips || mp2t.analysis.drops" -T fields -e frame.number -e mp2t.analysis.skips
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt24z.pcapng -d udp.port==62020,rtp -q -z rtp,streams
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt24z.pcapng -d udp.port==62020,rtp -Y "frame.number >= 139110 && frame.number <= 139115" -T fields -e frame.number -e frame.time_relative -e rtp.seq
```

8 段 7544 包及时间戳校验匹配，拼接、发流均退出 0。13:23:30.640 提交 467 后等待，34.153 恢复至 472，期间 encodedPacketsPopped 3722 → 4506。现场确认拔插后运动恢复。末次提交 3632、等待跳过 185，边 18 丢弃 3667，DRM PRIME 解码 7484、编码 7464，软件帧 0。425 次 ps 累计 CPU 最高 69%，RSS 峰值/末值 49932/33696 KiB，414 行模式均 4K30。载荷峰值 11826179 B、末值 0，预留释放各 148516，workerErrors=0，无音频。停源 CLI 自然退出 0，服务退出 0，桌面恢复。

抓取 152953 包，抓包丢弃 0。解析 7463 个 PTS，间隔均 1500。但 113.344649 秒第 139113 包 RTP 序号从 13830 跳至 13833，TS skips=14，VLC 同报丢 2 包，晚于拔插，单点抓包未定位丢失环节。VLC 9 图，首图与 04501 内容不同，5 次迟显最大 80 ms，退出 SetThumbNailClip failed。预拼接片且有丢包，未通过完整门禁。

### 2026-12-25 候选库 RTP H.264 → HDMI-A-2 + RTSP Publish H.264 2560×1440 60fps CBR 12Mbps

a58d8cca，仅 CLI 3827621 的进程环境优先加载候选库，maps 确认路径。监控 3827622，.174 拼接 3604153、发流 3605944，服务 3826607 → 3830616，回环抓取 3827614/3830075，VLC 33512/12560。

```sh
for i in {1..8}; do printf 'file /home/tang/Video_weapon_skin_shuishan.mp4\nduration 15.716667\n'; done >/tmp/mtp4long.list; /usr/bin/ffmpeg -hide_banner -nostdin -n -f concat -safe 0 -auto_convert 0 -i /tmp/mtp4long.list -map 0:v:0 -an -c:v copy /tmp/mtp4long.mp4
for f in /home/tang/Video_weapon_skin_shuishan.mp4 /tmp/mtp4long.mp4; do /usr/bin/ffprobe -v error -select_streams v -show_packets -show_entries packet=pts,dts,data_hash -show_data_hash sha256 -of csv=p=0 "$f"; done | awk -F, 'NR<=943{h[NR-1]=$3;next}{i=NR-944;if($1!=i*1000||$2!=i*1000||$3!=h[i%943]||$3!~/SHA256/)bad++}END{print NR-943,bad+0}'
printf '%s\n' 'rtspTransports: [tcp]' 'rtmp: no' 'hls: no' 'webrtc: no' 'srt: no' 'moq: no' 'authInternalUsers:' '- user: any' '  ips: [127.0.0.1]' '  permissions: [{action: publish, path: hdmi}]' '- user: any' '  ips: [192.168.96.122]' '  permissions: [{action: read, path: hdmi}]' 'paths: {hdmi: {}}' >/tmp/mtp4r.yml; /home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mtp4r.yml </dev/null >/tmp/mtp4r.mtx 2>&1 & mp=$!; echo SERVER=$mp; sleep 1; tail -4 /tmp/mtp4r.mtx
/usr/sbin/tcpdump -i lo -c 900 -s 0 -w /tmp/mtp4a.pcap 'tcp port 8554' >/tmp/mtp4a.cap 2>&1 & ap=$!; echo CAP=$ap
LD_LIBRARY_PATH=/home/tang/ffmpeg-rkmpp-92aec19-pps/src/libavcodec:$LD_LIBRARY_PATH /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mtp4r --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mtp4long.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200' >/tmp/mtp4r.ff 2>&1 & sp=$!; echo SRC=$sp; ps -p $sp
D:/VideoLAN/VLC/vlc.exe --intf dummy --extraintf=rc --rc-host=127.0.0.1:63034 --rc-quiet --no-one-instance --no-media-library --rtsp-tcp --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mtp4r.log --video-filter=scene --scene-ratio=900 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtp4r- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtsp://192.168.130.229:8554/hdmi
if [ "$(readlink /proc/$mp/exe)" = /home/tang/mediamtx-hdmi-v1.22.1/mediamtx ]; then date +%T.%N; kill -INT $mp; wait $mp; echo OLD_RC=$?; /usr/sbin/tcpdump -i lo -s 0 -w /tmp/mtp4r.pcap 'tcp port 8554' >/tmp/mtp4r.cap 2>&1 & dp=$!; echo CAP=$dp; sleep 6; date +%T.%N; /home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mtp4r.yml </dev/null >/tmp/mtp4b.mtx 2>&1 & mp=$!; echo SERVER=$mp; sleep 1; tail -4 /tmp/mtp4b.mtx; sleep 5; kill -INT $dp; wait $dp; cat /tmp/mtp4r.cap; tail -3 /tmp/mtp4b.mtx; grep -E 'first_packet=|Broken pipe' /tmp/mtp4r.cli|tail -3; fi
D:/VideoLAN/VLC/vlc.exe --intf dummy --extraintf=rc --rc-host=127.0.0.1:63035 --rc-quiet --no-one-instance --no-media-library --rtsp-tcp --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mtp4b.log --video-filter=scene --scene-ratio=900 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtp4b- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtsp://192.168.130.229:8554/hdmi
C:/Windows/System32/OpenSSH/scp.exe root@192.168.130.229:/tmp/mtp4[ar].pcap D:/Code/MyCode/MediaTranscode/out/acceptance/
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mtp4a.pcap -d tcp.port==8554,rtsp -Y "sdp" -V | Select-String "sprop-|profile-level"; D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mtp4a.pcap -d tcp.port==8554,rtsp -Y "rtp && rtp.timestamp == 162604814" -T fields -e rtp.seq -e rtp.timestamp -e rtp.marker -e rtp.payload
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mtp4r.pcap -d tcp.port==8554,rtsp -Y "sdp" -V | Select-String "sprop-|profile-level"; D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mtp4r.pcap -d tcp.port==8554,rtsp -Y "rtp && rtp.timestamp == 352250020" -T fields -e rtp.seq -e rtp.timestamp -e rtp.marker -e rtp.payload
```

8 段水扇 7544 包及时间戳匹配，FFmpeg 均退出 0。首发和重连分别捕获 900/1358 包，内核丢弃均 0。两次 ANNOUNCE 的 SPS 均为 Z2QAMqwbGqAoALWhAAADAAEAAAMAeI8IBCo=，PPS 均为 aO4xshs=（5 B）。首发时间戳 162604814 序号 784–979，STAP-A 后接 IDR；重连时间戳 352250020 序号 3744–3843，首包 7c85、末包 7c45 带 marker，均连续。13:29:09.912 Broken pipe 至 17.220 video_key 恢复，29 次采样 HDMI 提交 790 → 1000，无设备等待。最终提交 3760，边 15 丢弃 3784，520 次均 4K30。DRM PRIME 解码编码各 7544、软件帧 0，ps 累计 CPU 最高 32.6%，RSS 峰值及末值 29912 KiB，图载荷峰值 156218195 B、末值 0，预留释放各 146036，无音频。

VLC 两会话均有画面，分别截断 42198/33872 B，均有 buffer deadlock prevented、迟显、EOF 及 SetThumbNailClip failed。服务均退出 0。停源后 CLI 保持监听，SIGINT 清理报 Cancelled，退出 0，桌面已恢复。仅验证 H.264 参数集长度和重连，未通过整体门禁。

### 2026-12-25 候选库 RTP H.264 → HDMI-A-2 + RTSP Publish HEVC 2560×1440 60fps CBR 12Mbps

a58d8cca，CLI 3844941 的 maps 确认候选库，监控 3844942，.174 拼接 3626865、发流 3628638，服务 3844410 → 3847454，回环抓取 3844936/3847312，VLC 11852/16116。

```sh
for i in {1..8}; do printf 'file /home/tang/Video_weapon_skin_shuishan.mp4\nduration 15.716667\n'; done >/tmp/mtp5long.list; /usr/bin/ffmpeg -hide_banner -nostdin -n -f concat -safe 0 -auto_convert 0 -i /tmp/mtp5long.list -map 0:v:0 -an -c:v copy /tmp/mtp5long.mp4
for f in /home/tang/Video_weapon_skin_shuishan.mp4 /tmp/mtp5long.mp4; do /usr/bin/ffprobe -v error -select_streams v -show_packets -show_entries packet=pts,dts,data_hash -show_data_hash sha256 -of csv=p=0 "$f"; done | awk -F, 'NR<=943{h[NR-1]=$3;next}{i=NR-944;if($1!=i*1000||$2!=i*1000||$3!=h[i%943]||$3!~/SHA256/)bad++}END{print NR-943,bad+0}'
printf '%s\n' 'rtspTransports: [tcp]' 'rtmp: no' 'hls: no' 'webrtc: no' 'srt: no' 'moq: no' 'authInternalUsers:' '- user: any' '  ips: [127.0.0.1]' '  permissions: [{action: publish, path: hdmi}]' '- user: any' '  ips: [192.168.96.122]' '  permissions: [{action: read, path: hdmi}]' 'paths: {hdmi: {}}' >/tmp/mtp5r.yml; /home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mtp5r.yml </dev/null >/tmp/mtp5r.mtx 2>&1 & mp=$!; echo SERVER=$mp; sleep 1; tail -4 /tmp/mtp5r.mtx
/usr/sbin/tcpdump -i lo -c 900 -s 0 -w /tmp/mtp5a.pcap 'tcp port 8554' >/tmp/mtp5a.cap 2>&1 & ap=$!; echo CAP=$ap
LD_LIBRARY_PATH=/home/tang/ffmpeg-rkmpp-92aec19-pps/src/libavcodec:$LD_LIBRARY_PATH /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mtp5r --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mtp5long.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200' >/tmp/mtp5r.ff 2>&1 & sp=$!; echo SRC=$sp; ps -p $sp
D:/VideoLAN/VLC/vlc.exe --intf dummy --extraintf=rc --rc-host=127.0.0.1:63036 --rc-quiet --no-one-instance --no-media-library --rtsp-tcp --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mtp5r.log --video-filter=scene --scene-ratio=900 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtp5r- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtsp://192.168.130.229:8554/hdmi
if [ "$(readlink /proc/$mp/exe)" = /home/tang/mediamtx-hdmi-v1.22.1/mediamtx ]; then date +%T.%N; kill -INT $mp; wait $mp; echo OLD_RC=$?; /usr/sbin/tcpdump -i lo -s 0 -w /tmp/mtp5r.pcap 'tcp port 8554' >/tmp/mtp5r.cap 2>&1 & dp=$!; echo CAP=$dp; sleep 6; date +%T.%N; /home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mtp5r.yml </dev/null >/tmp/mtp5b.mtx 2>&1 & mp=$!; echo SERVER=$mp; sleep 1; tail -4 /tmp/mtp5b.mtx; sleep 5; kill -INT $dp; wait $dp; cat /tmp/mtp5r.cap; tail -3 /tmp/mtp5b.mtx; grep -E 'first_packet=|Broken pipe' /tmp/mtp5r.cli|tail -3; fi
D:/VideoLAN/VLC/vlc.exe --intf dummy --extraintf=rc --rc-host=127.0.0.1:63037 --rc-quiet --no-one-instance --no-media-library --rtsp-tcp --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mtp5b.log --video-filter=scene --scene-ratio=900 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtp5b- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtsp://192.168.130.229:8554/hdmi
C:/Windows/System32/OpenSSH/scp.exe root@192.168.130.229:/tmp/mtp5[ar].pcap D:/Code/MyCode/MediaTranscode/out/acceptance/
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mtp5a.pcap -d tcp.port==8554,rtsp -Y "sdp" -V | Select-String "sprop-|profile-level"; D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mtp5a.pcap -d tcp.port==8554,rtsp -Y "rtp && rtp.timestamp == 3254160658" -T fields -e rtp.seq -e rtp.timestamp -e rtp.marker -e rtp.payload
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mtp5r.pcap -d tcp.port==8554,rtsp -Y "sdp" -V | Select-String "sprop-|profile-level"; D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mtp5r.pcap -d tcp.port==8554,rtsp -Y "rtp && rtp.timestamp == 1306544388" -T fields -e rtp.seq -e rtp.timestamp -e rtp.marker -e rtp.payload
```

8 段水扇 7544 包及时间戳匹配，FFmpeg 均退出 0。首发和重连分别捕获 900/1579 包，内核丢弃均 0。两次 ANNOUNCE 的 VPS/SPS/PPS 一致，PPS 均为 4401c0f3c04d90（7 B），不再含原先的 64 B 填充。首发时间戳 3254160658 序号 2462–2633，AP 后接 IDR；重连时间戳 1306544388 序号 408–589，首包 620193、末包 620153 带 marker，均连续。13:33:44.206 Broken pipe 至 50.369 video_key 恢复，24 次采样 HDMI 提交 647 → 820，无设备等待。最终提交 3760，边 15 丢弃 3784，529 次均 4K30。DRM PRIME 解码编码各 7544、软件帧 0，ps 累计 CPU 最高 33.5%，RSS 峰值及末值 30144 KiB，图载荷峰值 155847429 B、末值 0，预留释放各 148953，无音频。

VLC 两会话均出图，分别截断 24742/377 B，均有 buffer deadlock prevented、迟显、EOF 及 SetThumbNailClip failed。服务均退出 0。停源后 CLI 保持监听，SIGINT 清理报 Cancelled，退出 0，桌面已恢复。参数集修复验证通过，未通过整体门禁。

按授权将 .229 的 /etc/profile.d/ffenv.sh 中 FF_HOME 更新为 /home/tang/ffmpeg-rkmpp-92aec19-pps，保留原目录及 /etc/profile.d/ffenv.sh.before-92aec19-pps。复制原 bin/include/lib/share，更新新目录 pkg-config 前缀及 libavcodec.so.62.28.102，哈希与候选一致。重新加载 ffenv on，pkg-config、ldd 和 LD_DEBUG=libs 下 realtime CLI --help（PID 3858870，退出 0）均指向新前缀。旧进程不自动切换。已在 /home/tang/MediaTranscode/out/build/rk-release 刷新 FFmpeg 依赖查找，CMake 配置及生成退出 0，CMakeCache.txt 和 build.ninja 中旧前缀均为 0 处，libavcodec 前缀与运行路径一致。本次未重编 CLI。

### RKMPP 25 拔插 RTSP H.264 → HDMI-A-2 + TS/RTP HEVC 2560×1440 60fps CBR 12Mbps

2026-12-25 CLI 6563c361，进程映射为 ffmpeg-rkmpp-92aec19-pps/lib/libavcodec.so.62.28.102。原片为 .174 水扇，拼接 3657497、发流 3660189，.229 MediaMTX 3866899、CLI 3868936、采样 3868937、tcpdump 3867912，VLC 3308。

```sh
for i in {1..8}; do printf 'file /home/tang/Video_weapon_skin_shuishan.mp4\nduration 15.716667\n'; done >/tmp/mt25z-long.list; /usr/bin/ffmpeg -hide_banner -nostdin -n -f concat -safe 0 -auto_convert 0 -i /tmp/mt25z-long.list -map 0:v:0 -an -c:v copy /tmp/mt25z-long.mp4
for f in /home/tang/Video_weapon_skin_shuishan.mp4 /tmp/mt25z-long.mp4; do /usr/bin/ffprobe -v error -select_streams v -show_packets -show_entries packet=pts,dts,data_hash -show_data_hash sha256 -of csv=p=0 "$f"; done | awk -F, 'NR<=943{h[NR-1]=$3;next}{i=NR-944;if($1!=i*1000||$2!=i*1000||$3!=h[i%943]||$3!~/SHA256/)bad++}END{print NR-943,bad+0}'
printf '%s\n' 'rtspTransports: [tcp]' 'rtmp: no' 'hls: no' 'webrtc: no' 'srt: no' 'moq: no' 'authInternalUsers:' '- user: any' '  ips: [192.168.130.174]' '  permissions: [{action: publish, path: hdmi}]' '- user: any' '  ips: [127.0.0.1]' '  permissions: [{action: read, path: hdmi}]' 'paths: {hdmi: {}}' >/tmp/mt25z.yml; /home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mt25z.yml </dev/null >/tmp/mt25z.mtx 2>&1 & mp=$!; echo SERVER=$mp; sleep 1; tail -4 /tmp/mt25z.mtx
/usr/sbin/tcpdump -i eth0 -s 80 -w /tmp/mt25z.pcap 'src host 192.168.130.229 and dst host 192.168.96.122 and udp dst port 62020' >/tmp/mt25z.cap 2>&1 & dp=$!; echo DUMP=$dp; sleep 1; tail -1 /tmp/mt25z.cap
D:/Wireshark/dumpcap.exe -i 6 -f "src host 192.168.130.229 and dst host 192.168.96.122 and udp dst port 62020" -a duration:165 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt25z.pcapng
D:/VideoLAN/VLC/vlc.exe --intf dummy --extraintf=rc --rc-host=127.0.0.1:63025 --rc-quiet --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt25z.log --video-filter=scene --scene-ratio=900 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt25z- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62020
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt25z-long.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://192.168.130.229:8554/hdmi
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt25z --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/hdmi --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62020 --sdp out/mt25z.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
C:/Windows/System32/OpenSSH/scp.exe root@192.168.130.229:/tmp/mt25z.pcap D:/Code/MyCode/MediaTranscode/out/acceptance/mt25z.pcap
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt25z.pcapng -d udp.port==62020,rtp -Y "mpeg-pes.pts" -T fields -e frame.number -e mpeg-pes.pts
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt25z.pcapng -d udp.port==62020,rtp -Y "mp2t.analysis.skips || mp2t.analysis.drops" -T fields -e frame.number -e mp2t.analysis.skips
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt25z.pcapng -d udp.port==62020,rtp -Y "frame.number > 148000 && udp.payload contains 00:00:01:e0:00:00:80:80:05" -T fields -e frame.number -e udp.payload | Select-Object -Last 3
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt25z.pcap -d udp.port==62020,rtp -T fields -e rtp.seq
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt25z.pcapng -d udp.port==62020,rtp -T fields -e rtp.seq
```

8 段 7544 包及时间戳校验匹配，拼接、发流均退出 0。13:40:20.384 提交 896 后等待，24.176 恢复至 897，期间 encodedPacketsPopped 7154 → 8001。现场确认拔插后运动恢复。末次提交 3559、等待跳过 217，边 18 丢弃 3588，DRM PRIME 解码 7364、编码 7343，软件帧 0。417 次 ps 累计 CPU 最高 86.0%，RSS 峰值/末值 50252/34196 KiB，405 行模式均 4K30。载荷峰值 11763363 B、末值 0，预留释放各 146374，workerErrors=0，无音频。停源 CLI 自然退出 0，服务退出 0，桌面恢复。

发送端 eth0 只取前 80 B，接收端抓全包，各 150335 包、抓包丢弃均 0。两端 RTP 序号从 14376 至 33638，按模 65536 连续且逐包相同，未命中 TS 跳号或丢弃。解析 7342 个 PTS，从 114000 至 11125500，第 150315 包原始 PES 另确认末帧 11127000，7343 个时间戳间隔均 1500。VLC 9 图，首图与 02701 内容不同，5 次迟显最大 77 ms，退出 SetThumbNailClip failed。预拼接片不替代原生连续源；本轮未复现第 24 项缺包，不能排除其异常。

### RKMPP 26 拔插 RTSP H.264 → HDMI-A-2 + RTSP Publish H.264 2560×1440 60fps CBR 12Mbps

2026-12-25 CLI 6563c361，进程映射为 ffmpeg-rkmpp-92aec19-pps/lib/libavcodec.so.62.28.102。原片为 .174 水扇，拼接 3688062、发流 3691176，.229 MediaMTX 3889357、CLI 3891838、采样 3891839，VLC 28928。

```sh
for i in {1..8}; do printf 'file /home/tang/Video_weapon_skin_shuishan.mp4\nduration 15.716667\n'; done >/tmp/mt26z-long.list; /usr/bin/ffmpeg -hide_banner -nostdin -n -f concat -safe 0 -auto_convert 0 -i /tmp/mt26z-long.list -map 0:v:0 -an -c:v copy /tmp/mt26z-long.mp4
for f in /home/tang/Video_weapon_skin_shuishan.mp4 /tmp/mt26z-long.mp4; do /usr/bin/ffprobe -v error -select_streams v -show_packets -show_entries packet=pts,dts,data_hash -show_data_hash sha256 -of csv=p=0 "$f"; done | awk -F, 'NR<=943{h[NR-1]=$3;next}{i=NR-944;if($1!=i*1000||$2!=i*1000||$3!=h[i%943]||$3!~/SHA256/)bad++}END{print NR-943,bad+0}'
printf '%s\n' 'rtspTransports: [tcp]' 'rtmp: no' 'hls: no' 'webrtc: no' 'srt: no' 'moq: no' 'authInternalUsers:' '- user: any' '  ips: [192.168.130.174]' '  permissions: [{action: publish, path: source}]' '- user: any' '  ips: [127.0.0.1]' '  permissions: [{action: read, path: source}, {action: publish, path: hdmi}]' '- user: any' '  ips: [192.168.96.122]' '  permissions: [{action: read, path: hdmi}]' 'paths: {source: {}, hdmi: {}}' >/tmp/mt26z.yml; /home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mt26z.yml </dev/null >/tmp/mt26z.mtx 2>&1 & mp=$!; echo SERVER=$mp; sleep 1; tail -4 /tmp/mt26z.mtx
D:/Wireshark/dumpcap.exe -i 6 -f "host 192.168.130.229 and host 192.168.96.122 and tcp port 8554" -a duration:165 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt26z.pcapng
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt26z-long.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://192.168.130.229:8554/source
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt26z --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/source --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
D:/VideoLAN/VLC/vlc.exe --intf dummy --extraintf=rc --rc-host=127.0.0.1:63026 --rc-quiet --no-one-instance --no-media-library --rtsp-tcp --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt26z.log --video-filter=scene --scene-ratio=900 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt26z- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtsp://192.168.130.229:8554/hdmi
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt26z.pcapng -d tcp.port==8554,rtsp -Y "rtp.marker == 1" -T fields -e frame.number -e rtp.marker -e rtp.timestamp
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt26z.pcapng -d tcp.port==8554,rtsp -Y "tcp.analysis.retransmission || tcp.analysis.lost_segment || tcp.analysis.zero_window" -T fields -e frame.number
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt26z.pcapng -d tcp.port==8554,rtsp -Y "rtp.marker == 1" -T fields -e frame.number -e rtp.marker -e rtp.seq
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt26z.pcapng -d tcp.port==8554,rtsp -Y "frame.number > 23667 && frame.number <= 24047" -T fields -e rtp.seq -e rtp.payload
```

8 段 7544 包及时间戳校验匹配，拼接、发流均退出 0。13:47:49.242 提交 2999 后等待，51.752 恢复至 3002，期间 encodedPacketsPopped 6015 → 6151。现场确认拔插后运动恢复。末次提交 3646、等待跳过 138，边 17 丢弃 3670，DRM PRIME 解码编码各 7454，软件帧 0。420 次 ps 累计 CPU 最高 91%，RSS 峰值/末值 50248/30084 KiB，413 行模式均 4K30。载荷峰值 11625878 B、末值 0，预留释放各 145120，workerErrors=0，无音频。停源 CLI 自然退出 0，服务退出 0，桌面恢复。

MediaMTX 13:46:09 发布 d90a11b5，1472 > 1452 重新分包，13:46:23 VLC 会话 701007a4 加入，13:48:13 结束。接收端抓取 176124 包，抓包丢弃 0，TCP 重传、缺段、零窗口过滤无命中。转发侧 6559 个 RTP marker 时间戳 3027678139 至 3037515139，步长均 1500。VLC 8 图，首图与 04501 内容不同。RC 中段显示 2689、丢失 3、损坏 1、不连续 2。live555 截断 18892 B 后扩容至 500000。接收端序号 35265–35451 无缺口，FU-A 重组 268892 B，与初始容量 250000 B 的差值吻合。两次 buffer deadlock prevented，EOF 前迟显 8/9/10 ms，10 秒无数据 EOF 后另 5 次最大 9347 ms，退出 SetThumbNailClip failed。预拼接片不替代原生连续源，未通过整体门禁。

### RKMPP 27 拔插 RTSP H.264 → HDMI-A-2 + RTSP Publish HEVC 2560×1440 60fps CBR 12Mbps

2026-12-25 CLI 6563c361，进程映射为 ffmpeg-rkmpp-92aec19-pps/lib/libavcodec.so.62.28.102。原片为 .174 水扇，拼接 3720759、发流 3723119，.229 MediaMTX 3912762、CLI 3914796、采样 3914797，VLC 32668。

```sh
for i in {1..8}; do printf 'file /home/tang/Video_weapon_skin_shuishan.mp4\nduration 15.716667\n'; done >/tmp/mt27z-long.list; /usr/bin/ffmpeg -hide_banner -nostdin -n -f concat -safe 0 -auto_convert 0 -i /tmp/mt27z-long.list -map 0:v:0 -an -c:v copy /tmp/mt27z-long.mp4
for f in /home/tang/Video_weapon_skin_shuishan.mp4 /tmp/mt27z-long.mp4; do /usr/bin/ffprobe -v error -select_streams v -show_packets -show_entries packet=pts,dts,data_hash -show_data_hash sha256 -of csv=p=0 "$f"; done | awk -F, 'NR<=943{h[NR-1]=$3;next}{i=NR-944;if($1!=i*1000||$2!=i*1000||$3!=h[i%943]||$3!~/SHA256/)bad++}END{print NR-943,bad+0}'
printf '%s\n' 'rtspTransports: [tcp]' 'rtmp: no' 'hls: no' 'webrtc: no' 'srt: no' 'moq: no' 'authInternalUsers:' '- user: any' '  ips: [192.168.130.174]' '  permissions: [{action: publish, path: source}]' '- user: any' '  ips: [127.0.0.1]' '  permissions: [{action: read, path: source}, {action: publish, path: hdmi}]' '- user: any' '  ips: [192.168.96.122]' '  permissions: [{action: read, path: hdmi}]' 'paths: {source: {}, hdmi: {}}' >/tmp/mt27z.yml; /home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mt27z.yml </dev/null >/tmp/mt27z.mtx 2>&1 & mp=$!; echo SERVER=$mp; sleep 1; tail -4 /tmp/mt27z.mtx
D:/Wireshark/dumpcap.exe -i 6 -f "host 192.168.130.229 and host 192.168.96.122 and tcp port 8554" -a duration:165 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt27z.pcapng
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt27z-long.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://192.168.130.229:8554/source
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt27z --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/source --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
D:/VideoLAN/VLC/vlc.exe --intf dummy --extraintf=rc --rc-host=127.0.0.1:63027 --rc-quiet --no-one-instance --no-media-library --rtsp-tcp --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt27z.log --video-filter=scene --scene-ratio=900 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt27z- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtsp://192.168.130.229:8554/hdmi
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt27z.pcapng -d tcp.port==8554,rtsp -Y "rtp.marker == 1" -T fields -e frame.number -e rtp.marker -e rtp.timestamp
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt27z.pcapng -d tcp.port==8554,rtsp -Y "tcp.analysis.retransmission || tcp.analysis.lost_segment || tcp.analysis.zero_window" -T fields -e frame.number
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt27z.pcapng -d tcp.port==8554,rtsp -Y "rtp.marker == 1" -T fields -e frame.number -e rtp.marker -e rtp.seq
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt27z.pcapng -d tcp.port==8554,rtsp -Y "frame.number > 1458 && frame.number <= 1838" -T fields -e rtp.seq -e rtp.payload
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt27z.pcapng -d tcp.port==8554,rtsp -Y "frame.number==170518" -T fields -e tcp.analysis.flags -e _ws.col.Info
```

8 段 7544 包及时间戳校验匹配，拼接、发流均退出 0。13:53:02.564 提交 730 后等待，04.823 恢复至 732，期间 encodedPacketsPopped 1482 → 1601。现场确认拔插后运动恢复。末次提交 3604、等待跳过 124，边 17 丢弃 3636。DRM PRIME 解码编码各 7364，软件帧 0，编码包入出均 7365，与帧数差 1 待核查。417 次 ps 累计 CPU 最高 55%，RSS 峰值/末值 50148/31164 KiB，410 行模式均 4K30。载荷峰值 11601976 B、末值 0，预留释放各 144666，workerErrors=0，无音频。停源 CLI 自然退出 0，服务退出 0，桌面恢复。

MediaMTX 13:52:37 发布 6db98b0c，1472 > 1452 重新分包，13:52:48 VLC 会话 518a420a 加入，13:54:40 结束。接收端抓取 179460 包，抓包丢弃 0，170518 标记 TCP Spurious Retransmission，未见缺段或零窗口。转发侧 6704 个 RTP marker 时间戳 97406063 至 107460563，步长均 1500。VLC 8 图，首图与 01801 内容不同。RC 中段显示 2338、丢失 2、损坏 1、不连续 2。live555 截断 18229 B 后扩容至 500000。接收端序号 16106–16292 无缺口，HEVC FU 重组 268229 B，与初始容量 250000 B 的差值吻合。两次 buffer deadlock prevented，EOF 前迟显 12/9 ms，10 秒无数据 EOF 后另 5 次最大 9416 ms，退出 SetThumbNailClip failed。预拼接片不替代原生连续源，未通过整体门禁。

### RKMPP 30 拔插 RTSP HEVC → HDMI-A-2 + RTP HEVC 2560×1440 60fps CBR 12Mbps

2026-12-25 CLI 6563c361，映射 ffmpeg-rkmpp-92aec19-pps/lib/libavcodec.so.62.28.102。.174 制备 3744875 仅 0.47 fps，核对 PID 后 SIGINT 终止（86 帧未用）。水扇原片复制到 Windows 后 SHA256 一致，Windows FFmpeg 退出 0，943 帧 11524.39 kb/s，回传哈希一致。拼接 3761202、发流 3764711，.229 MediaMTX 3943788、CLI 3949659、采样 3949660，VLC 6868。CLI 生成的 SDP 经 base64 原样复制到本机。

```sh
/usr/bin/ffmpeg -hide_banner -nostdin -n -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -video_track_timescale 60000 /tmp/mt30z-hevc.mp4
scp -P 10022 root@192.168.130.174:/home/tang/Video_weapon_skin_shuishan.mp4 D:/Code/MyCode/MediaTranscode/out/acceptance/mt30z-source.mp4
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/acceptance/mt30z-source.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -video_track_timescale 60000 D:/Code/MyCode/MediaTranscode/out/acceptance/mt30z-win.mp4
scp -P 10022 D:/Code/MyCode/MediaTranscode/out/acceptance/mt30z-win.mp4 root@192.168.130.174:/tmp/mt30z-win.mp4
for i in {1..8}; do printf 'file /tmp/mt30z-win.mp4\nduration 15.716667\n'; done >/tmp/mt30z-long.list; /usr/bin/ffmpeg -hide_banner -nostdin -n -f concat -safe 0 -auto_convert 0 -i /tmp/mt30z-long.list -map 0:v:0 -an -c:v copy /tmp/mt30z-long.mp4
for f in /tmp/mt30z-win.mp4 /tmp/mt30z-long.mp4; do /usr/bin/ffprobe -v error -select_streams v -show_packets -show_entries packet=pts,dts,data_hash -show_data_hash sha256 -of csv=p=0 "$f"; done | awk -F, 'NR<=943{h[NR-1]=$3;p[NR-1]=$1;d[NR-1]=$2;next}{i=NR-944;if($1!=p[i%943]+int(i/943)*943000||$2!=d[i%943]+int(i/943)*943000||$3!=h[i%943]||$3!~/SHA256/)bad++}END{print NR-943,bad+0}'
printf '%s\n' 'rtspTransports: [tcp]' 'rtmp: no' 'hls: no' 'webrtc: no' 'srt: no' 'moq: no' 'authInternalUsers:' '- user: any' '  ips: [192.168.130.174]' '  permissions: [{action: publish, path: source}]' '- user: any' '  ips: [127.0.0.1]' '  permissions: [{action: read, path: source}, {action: publish, path: hdmi}]' '- user: any' '  ips: [192.168.96.122]' '  permissions: [{action: read, path: hdmi}]' 'paths: {source: {}, hdmi: {}}' >/tmp/mt30z.yml; /home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mt30z.yml </dev/null >/tmp/mt30z.mtx 2>&1 & mp=$!; echo SERVER=$mp; sleep 1; tail -4 /tmp/mt30z.mtx
D:/Wireshark/dumpcap.exe -i 6 -f "host 192.168.130.229 and host 192.168.96.122 and udp portrange 62020-62021" -a duration:165 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt30z.pcapng
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt30z-long.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://192.168.130.229:8554/source
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt30z --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/source --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout separate --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62020 --sdp /tmp/mt30z.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
D:/VideoLAN/VLC/vlc.exe --intf dummy --extraintf=rc --rc-host=127.0.0.1:63030 --rc-quiet --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt30z.log --video-filter=scene --scene-ratio=900 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt30z- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance file:///D:/Code/MyCode/MediaTranscode/out/acceptance/mt30z.sdp
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt30z.pcapng -d udp.port==62020,rtp -Y "rtp.p_type==96" -T fields -e rtp.seq -e rtp.marker -e rtp.timestamp -e frame.time_relative
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt30z.pcapng -d udp.port==62020,rtp -Y "rtp.marker==1" -T fields -e rtp.seq -e rtp.marker -e rtp.timestamp -e frame.time_relative -e frame.number
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt30z.pcapng -d udp.port==62020,rtp -Y "frame.number>=28662 && frame.number<=28839" -T fields -e rtp.seq -e rtp.payload
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt30z.pcapng -d udp.port==62020,rtp -Y "frame.number>=95441 && frame.number<=95629" -T fields -e rtp.seq -e rtp.payload
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt30z.pcapng -d udp.port==62020,rtp -Y "frame.number>=95701 && frame.number<=95878" -T fields -e rtp.seq -e rtp.payload
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt30z.pcapng -d udp.port==62020,rtp -Y "frame.number>=112113 && frame.number<=112307" -T fields -e rtp.seq -e rtp.payload
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt30z.pcapng -d udp.port==62020,rtp -Y "frame.number>=112370 && frame.number<=112599" -T fields -e rtp.seq -e rtp.payload
```

8 段 7544 包哈希及 PTS/DTS 校验匹配，拼接和发流退出 0。14:01:41.285 提交 994 后等待，48.063 恢复至 1002，期间 encodedPacketsPopped 5991 → 7166，现场确认恢复运动。末次提交 3445、等待跳过 380，边 18 丢弃 3469。DRM PRIME 解码 7294、编码 7293，软件帧 0。编码包通道合计入出各 21882（含控制消息，不能直接等同帧数）。424 次 ps 累计 CPU 最高 48.9%，RSS 峰值/末值 34024 KiB，402 行模式均 4K30。载荷峰值 11678078 B、末值 0，预留释放各 133545，workerErrors=0，无音频。停源 CLI 自然退出 0，服务退出 0，桌面恢复。

接收端抓取 128679 包，抓包丢弃 0。按 frame.number 每 16000 包分段核对，PT96 共 128647 包序号连续，7293 个 marker，最大相邻到达间隔 98.9043 ms。时间戳步长 1500 共 7290 次，抓包帧 9291 和 60308 分别为 2385、2383，均在拔插等待区间外，原因待查。VLC 7 图，首图与 01801 内容不同。RC 中段显示 1341、丢失 2、损坏 1、不连续 2。两次 buffer deadlock prevented，EOF 前迟显 273/9 ms。live555 截断 8041 B 后扩容至 500000，序号 28654–28831 的 HEVC FU 重组 258041 B，与初始容量差值吻合，尚不能认定迟显因果。退出 SetThumbNailClip failed。预拼接片不替代原生连续源，整体待验。

### RKMPP 31 拔插 RTSP HEVC → HDMI-A-2 + TS/UDP H.264 2560×1440 60fps CBR 12Mbps

2026-12-25 CLI 6563c361，映射 ffmpeg-rkmpp-92aec19-pps/lib/libavcodec.so.62.28.102。水扇原片与 Windows 副本 SHA256 一致，Windows FFmpeg 退出 0，943 帧 11524.39 kb/s，回传哈希一致。.174 拼接 3803688、发流 3807129，.229 MediaMTX 3988592、CLI 3992560、采样 3992561，VLC 14404。

```sh
scp -P 10022 root@192.168.130.174:/home/tang/Video_weapon_skin_shuishan.mp4 D:/Code/MyCode/MediaTranscode/out/acceptance/mt31z-source.mp4
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/acceptance/mt31z-source.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -video_track_timescale 60000 D:/Code/MyCode/MediaTranscode/out/acceptance/mt31z-win.mp4
scp -P 10022 D:/Code/MyCode/MediaTranscode/out/acceptance/mt31z-win.mp4 root@192.168.130.174:/tmp/mt31z-win.mp4
for i in {1..8}; do printf 'file /tmp/mt31z-win.mp4\nduration 15.716667\n'; done >/tmp/mt31z-long.list; /usr/bin/ffmpeg -hide_banner -nostdin -n -f concat -safe 0 -auto_convert 0 -i /tmp/mt31z-long.list -map 0:v:0 -an -c:v copy /tmp/mt31z-long.mp4
for f in /tmp/mt31z-win.mp4 /tmp/mt31z-long.mp4; do /usr/bin/ffprobe -v error -select_streams v -show_packets -show_entries packet=pts,dts,data_hash -show_data_hash sha256 -of csv=p=0 "$f"; done | awk -F, 'NR<=943{h[NR-1]=$3;p[NR-1]=$1;d[NR-1]=$2;next}{i=NR-944;if($1!=p[i%943]+int(i/943)*943000||$2!=d[i%943]+int(i/943)*943000||$3!=h[i%943]||$3!~/SHA256/)bad++}END{print NR-943,bad+0}'
printf '%s\n' 'rtspTransports: [tcp]' 'rtmp: no' 'hls: no' 'webrtc: no' 'srt: no' 'moq: no' 'authInternalUsers:' '- user: any' '  ips: [192.168.130.174]' '  permissions: [{action: publish, path: source}]' '- user: any' '  ips: [127.0.0.1]' '  permissions: [{action: read, path: source}, {action: publish, path: hdmi}]' '- user: any' '  ips: [192.168.96.122]' '  permissions: [{action: read, path: hdmi}]' 'paths: {source: {}, hdmi: {}}' >/tmp/mt31z.yml; /home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mt31z.yml </dev/null >/tmp/mt31z.mtx 2>&1 & mp=$!; echo SERVER=$mp; sleep 1; tail -4 /tmp/mt31z.mtx
D:/Wireshark/dumpcap.exe -i 6 -f "host 192.168.130.229 and host 192.168.96.122 and udp dst port 62020" -a duration:165 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt31z.pcapng
D:/VideoLAN/VLC/vlc.exe --intf dummy --extraintf=rc --rc-host=127.0.0.1:63031 --rc-quiet --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt31z.log --video-filter=scene --scene-ratio=900 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt31z- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt31z-long.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://192.168.130.229:8554/source
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt31z --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/source --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:62020 --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt31z.pcapng -d udp.port==62020,mp2t -Y "mpeg-pes.pts" -T fields -e frame.number -e mpeg-pes.pts -e frame.time_relative
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt31z.pcapng -d udp.port==62020,mp2t -Y "mp2t.analysis.skips || mp2t.analysis.drops" -T fields -e frame.number -e mp2t.analysis.skips
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt31z.pcapng -d udp.port==62020,mp2t -Y "mp2t.pid==257 && mp2t.pusi==1" -T fields -e frame.number -e mp2t.pusi
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt31z.pcapng -d udp.port==62020,mp2t -c 5 -Y "frame.number==5" -T fields -e udp.payload
```

8 段 7544 包哈希与 PTS/DTS 校验匹配，拼接、发流均退出 0。14:10:38.412 提交 1565 后等待，40.922 恢复至 1568，期间 encodedPacketsPopped 12510 → 13054，现场确认运动恢复。末次提交 3568，等待跳过 141，边 18 丢弃 3585。417 行均 4K30。425 次 ps 累计 CPU 最高 55.8%，RSS 峰值/末值 33716 KiB，载荷峰值 11837857 B、末值 0，预留释放各 134167，workerErrors=0，无音频。停源 CLI 自然退出 0，服务退出 0，桌面恢复。

DRM PRIME 解码 7294、编码 7283，软件帧 0。初始滤镜与网络分支首入 PTS 差 (376500−360000)/1500=11 帧，与边 12、13 推取量 7295、7284 差额一致。编码包通道合计入出均 29136，首轮差 1 未复现。发送末序号 149196，接收抓取 149196 包，抓包丢弃 0，TS skips/drops 过滤无命中。视频 PID 257 起始标记 7283 个。tshark 直接导出 7282 个 PTS，全部相邻步长为 1500/90000 秒，最大相邻到达间隔 79.23 ms。首个起始标记在抓包帧 5，手解 PES 头 2100177d69 为 376500，与首编码包 251/60 秒吻合。下一标记帧 173 为 4.183333333 秒，首个步长亦连续。

VLC 9 图，首图与 01801 内容不同，拔插前后显示 1729 → 4560，丢帧均 5、损坏和不连续均 0。EOF 前迟显 5 次最大 77 ms，EOF 后另 5 次最大 11892 ms，退出 SetThumbNailClip failed。预拼接片不替代原生连续源，整体待验。

### RKMPP 32 拔插 RTSP HEVC → HDMI-A-2 + TS/UDP HEVC 2560×1440 60fps CBR 12Mbps

2026-12-25 CLI 6563c361，映射 ffmpeg-rkmpp-92aec19-pps/lib/libavcodec.so.62.28.102。水扇原片与 Windows 副本 SHA256 一致，Windows FFmpeg 10708 退出 0，943 帧 11524.39 kb/s，回传哈希一致。.174 拼接 3838544、发流 3841874，.229 MediaMTX 4015579、CLI 4017507、采样 4017508，VLC 15416。

```sh
scp -P 10022 root@192.168.130.174:/home/tang/Video_weapon_skin_shuishan.mp4 D:/Code/MyCode/MediaTranscode/out/acceptance/mt32z-source.mp4
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/acceptance/mt32z-source.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -video_track_timescale 60000 D:/Code/MyCode/MediaTranscode/out/acceptance/mt32z-win.mp4
scp -P 10022 D:/Code/MyCode/MediaTranscode/out/acceptance/mt32z-win.mp4 root@192.168.130.174:/tmp/mt32z-win.mp4
for i in {1..8}; do printf 'file /tmp/mt32z-win.mp4\nduration 15.716667\n'; done >/tmp/mt32z-long.list; /usr/bin/ffmpeg -hide_banner -nostdin -n -f concat -safe 0 -auto_convert 0 -i /tmp/mt32z-long.list -map 0:v:0 -an -c:v copy /tmp/mt32z-long.mp4
for f in /tmp/mt32z-win.mp4 /tmp/mt32z-long.mp4; do /usr/bin/ffprobe -v error -select_streams v -show_packets -show_entries packet=pts,dts,data_hash -show_data_hash sha256 -of csv=p=0 "$f"; done | awk -F, 'NR<=943{h[NR-1]=$3;p[NR-1]=$1;d[NR-1]=$2;next}{i=NR-944;if($1!=p[i%943]+int(i/943)*943000||$2!=d[i%943]+int(i/943)*943000||$3!=h[i%943]||$3!~/SHA256/)bad++}END{print NR-943,bad+0}'
printf '%s\n' 'rtspTransports: [tcp]' 'rtmp: no' 'hls: no' 'webrtc: no' 'srt: no' 'moq: no' 'authInternalUsers:' '- user: any' '  ips: [192.168.130.174]' '  permissions: [{action: publish, path: source}]' '- user: any' '  ips: [127.0.0.1]' '  permissions: [{action: read, path: source}, {action: publish, path: hdmi}]' '- user: any' '  ips: [192.168.96.122]' '  permissions: [{action: read, path: hdmi}]' 'paths: {source: {}, hdmi: {}}' >/tmp/mt32z.yml; /home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mt32z.yml </dev/null >/tmp/mt32z.mtx 2>&1 & mp=$!; echo SERVER=$mp; sleep 1; tail -4 /tmp/mt32z.mtx
D:/Wireshark/dumpcap.exe -i 6 -f "host 192.168.130.229 and host 192.168.96.122 and udp dst port 62020" -a duration:165 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt32z.pcapng
D:/VideoLAN/VLC/vlc.exe --intf dummy --extraintf=rc --rc-host=127.0.0.1:63032 --rc-quiet --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt32z.log --video-filter=scene --scene-ratio=900 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt32z- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt32z-long.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://192.168.130.229:8554/source
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt32z --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/source --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport udp --output udp://192.168.96.122:62020 --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt32z.pcapng -d udp.port==62020,mp2t -Y "mpeg-pes.pts" -T fields -e frame.number -e mpeg-pes.pts -e frame.time_relative
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt32z.pcapng -d udp.port==62020,mp2t -Y "mp2t.analysis.skips || mp2t.analysis.drops" -T fields -e frame.number -e mp2t.analysis.skips
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt32z.pcapng -d udp.port==62020,mp2t -Y "mp2t.pid==257 && mp2t.pusi==1" -T fields -e frame.number -e mp2t.pusi
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt32z.pcapng -d udp.port==62020,mp2t -c 5 -Y "frame.number==5" -T fields -e udp.payload
```

8 段 7544 包哈希与 PTS/DTS 校验匹配，拼接、发流均退出 0。14:17:17.328 提交 963 后等待，21.091 恢复至 968，期间 encodedPacketsPopped 7692 → 8536，现场确认运动恢复。末次提交 3533，等待跳过 198，边 18 丢弃 3563。405 行均 4K30。416 次 ps 累计 CPU 最高 56.9%，RSS 峰值/末值 33752 KiB，载荷峰值 11852300 B、末值 0，预留释放各 133641，workerErrors=0，无音频。停源 CLI 自然退出 0，服务退出 0，桌面恢复。

DRM PRIME 解码 7294、编码 7283，软件帧 0。初始滤镜与网络分支首入 PTS 差 (154500−138000)/1500=11 帧，与边 12、13 推取量 7295、7284 差额一致。编码包通道合计入出均 29136。发送末序号 149228，接收抓取 149228 包，抓包丢弃 0，TS skips/drops 过滤无命中。视频 PID 257 起始标记 7283 个。tshark 直接导出 7282 个 PTS，全部相邻步长为 1500/90000 秒，最大相邻到达间隔 73.78 ms。首个起始标记在抓包帧 5，手解 PES 头 210009b709 为 154500，与首编码包 103/60 秒吻合。下一标记帧 132 为 1.716666666 秒，首个步长亦连续。

VLC 9 图，首图与 01801 内容不同，拔插前后显示 1515 → 3119，丢帧均 5、损坏和不连续均 0。EOF 前迟显 6 次最大 87 ms，EOF 后另 5 次最大 11799 ms，退出 SetThumbNailClip failed。预拼接片不替代原生连续源，整体待验。

### RKMPP 33 拔插 RTSP HEVC → HDMI-A-2 + TS/RTP H.264 2560×1440 60fps CBR 12Mbps

2026-12-25 CLI 6563c361，映射 ffmpeg-rkmpp-92aec19-pps/lib/libavcodec.so.62.28.102。水扇原片与 Windows 副本 SHA256 一致，Windows FFmpeg 3384 退出 0，943 帧 11524.39 kb/s，回传哈希一致。.174 拼接 3874448、发流 3877496，.229 MediaMTX 4039266、CLI 4041275、采样 4041276，VLC 7896。

```sh
scp -P 10022 root@192.168.130.174:/home/tang/Video_weapon_skin_shuishan.mp4 D:/Code/MyCode/MediaTranscode/out/acceptance/mt33z-source.mp4
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/acceptance/mt33z-source.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -video_track_timescale 60000 D:/Code/MyCode/MediaTranscode/out/acceptance/mt33z-win.mp4
scp -P 10022 D:/Code/MyCode/MediaTranscode/out/acceptance/mt33z-win.mp4 root@192.168.130.174:/tmp/mt33z-win.mp4
for i in {1..8}; do printf 'file /tmp/mt33z-win.mp4\nduration 15.716667\n'; done >/tmp/mt33z-long.list; /usr/bin/ffmpeg -hide_banner -nostdin -n -f concat -safe 0 -auto_convert 0 -i /tmp/mt33z-long.list -map 0:v:0 -an -c:v copy /tmp/mt33z-long.mp4
for f in /tmp/mt33z-win.mp4 /tmp/mt33z-long.mp4; do /usr/bin/ffprobe -v error -select_streams v -show_packets -show_entries packet=pts,dts,data_hash -show_data_hash sha256 -of csv=p=0 "$f"; done | awk -F, 'NR<=943{h[NR-1]=$3;p[NR-1]=$1;d[NR-1]=$2;next}{i=NR-944;if($1!=p[i%943]+int(i/943)*943000||$2!=d[i%943]+int(i/943)*943000||$3!=h[i%943]||$3!~/SHA256/)bad++}END{print NR-943,bad+0}'
printf '%s\n' 'rtspTransports: [tcp]' 'rtmp: no' 'hls: no' 'webrtc: no' 'srt: no' 'moq: no' 'authInternalUsers:' '- user: any' '  ips: [192.168.130.174]' '  permissions: [{action: publish, path: source}]' '- user: any' '  ips: [127.0.0.1]' '  permissions: [{action: read, path: source}, {action: publish, path: hdmi}]' '- user: any' '  ips: [192.168.96.122]' '  permissions: [{action: read, path: hdmi}]' 'paths: {source: {}, hdmi: {}}' >/tmp/mt33z.yml; /home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mt33z.yml </dev/null >/tmp/mt33z.mtx 2>&1 & mp=$!; echo SERVER=$mp; sleep 1; tail -4 /tmp/mt33z.mtx
D:/Wireshark/dumpcap.exe -i 6 -f "host 192.168.130.229 and host 192.168.96.122 and udp dst port 62020" -a duration:165 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt33z.pcapng
D:/VideoLAN/VLC/vlc.exe --intf dummy --extraintf=rc --rc-host=127.0.0.1:63033 --rc-quiet --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt33z.log --video-filter=scene --scene-ratio=900 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt33z- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62020
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt33z-long.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://192.168.130.229:8554/source
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt33z --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/source --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62020 --sdp /tmp/mt33z.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt33z.pcapng -d udp.port==62020,rtp -Y "mpeg-pes.pts" -T fields -e frame.number -e mpeg-pes.pts -e frame.time_relative
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt33z.pcapng -d udp.port==62020,rtp -Y "mp2t.analysis.skips || mp2t.analysis.drops" -T fields -e frame.number -e mp2t.analysis.skips
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt33z.pcapng -d udp.port==62020,rtp -Y "mp2t.pid==257 && mp2t.pusi==1" -T fields -e frame.number -e mp2t.pusi
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt33z.pcapng -d udp.port==62020,rtp -c 5 -Y "frame.number==5" -T fields -e udp.payload
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt33z.pcapng -d udp.port==62020,rtp -q -z rtp,streams
```

8 段 7544 包哈希与 PTS/DTS 校验匹配，拼接、发流均退出 0。14:24:08.135 提交 1278 后等待，14.416 恢复至 1285，期间 encodedPacketsPopped 10224 → 11670，现场确认运动恢复。末次提交 3333，等待跳过 350，边 18 丢弃 3361。390 行均 4K30。410 次 ps 累计 CPU 最高 57.4%，RSS 峰值/末值 34388/33240 KiB，CLI 单核均值/峰值 61.78%/104.35%，载荷峰值 11924077 B、末值 0，预留释放各 129222，workerErrors=0，无音频。停源 CLI 自然退出 0，服务退出 0，桌面恢复。

DRM PRIME 解码 7044、编码 7033，软件帧 0。首入 PTS 差 (363000−346500)/1500=11 帧，与边 12、13 推取量 7045、7034 差额一致。编码包合计推入 28137、取出 28136，复现差 1。总计 131444−128082−3361=1，末态 queued=0。MediaGraphThreadedExecutor 正常退出仅逐边记录原始视频队列，差额所属编码边及消息类型待查。

发送末序号 144154，接收仅抓 62020，未抓 RTCP，不能直接与发送末序号相减推算丢包。抓取 144125 包，抓包丢弃 0，RTP SSRC 41D3E044 统计丢失 0，最大间隔 72.332 ms，TS skips/drops 过滤无命中。视频 PID 257 起始标记 7033 个。tshark 导出 7032 个 PTS，步长均为 1500/90000 秒，最大相邻到达间隔 85.43 ms。首标记抓包帧 5，手解 PES 头 21001713f1 为 363000，与首编码包 242/60 秒吻合。帧 193 为 4.033333333 秒，首个步长亦连续。

VLC 9 图，首图、01801、03601 内容变化。拔插前后 RC 均停在 640 KiB、解码 2、显示 0，不能作为显示或丢帧证据。迟显 5 次最大 78 ms，退出 SetThumbNailClip failed。预拼接片不替代原生连续源，整体待验。

### RKMPP 34 拔插 RTSP HEVC → HDMI-A-2 + TS/RTP HEVC 2560×1440 60fps CBR 12Mbps

2026-12-25 CLI 6563c361，映射 ffmpeg-rkmpp-92aec19-pps/lib/libavcodec.so.62.28.102。水扇原片与 Windows 副本 SHA256 一致，Windows FFmpeg 5788 退出 0，943 帧 11524.39 kb/s，回传哈希一致。.174 拼接 3913017、发流 3916484，.229 MediaMTX 4063233、CLI 4065241、采样 4065242，VLC 10832。

```sh
scp -P 10022 root@192.168.130.174:/home/tang/Video_weapon_skin_shuishan.mp4 D:/Code/MyCode/MediaTranscode/out/acceptance/mt34z-source.mp4
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/acceptance/mt34z-source.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -video_track_timescale 60000 D:/Code/MyCode/MediaTranscode/out/acceptance/mt34z-win.mp4
scp -P 10022 D:/Code/MyCode/MediaTranscode/out/acceptance/mt34z-win.mp4 root@192.168.130.174:/tmp/mt34z-win.mp4
for i in {1..8}; do printf 'file /tmp/mt34z-win.mp4\nduration 15.716667\n'; done >/tmp/mt34z-long.list; /usr/bin/ffmpeg -hide_banner -nostdin -n -f concat -safe 0 -auto_convert 0 -i /tmp/mt34z-long.list -map 0:v:0 -an -c:v copy /tmp/mt34z-long.mp4
for f in /tmp/mt34z-win.mp4 /tmp/mt34z-long.mp4; do /usr/bin/ffprobe -v error -select_streams v -show_packets -show_entries packet=pts,dts,data_hash -show_data_hash sha256 -of csv=p=0 "$f"; done | awk -F, 'NR<=943{h[NR-1]=$3;p[NR-1]=$1;d[NR-1]=$2;next}{i=NR-944;if($1!=p[i%943]+int(i/943)*943000||$2!=d[i%943]+int(i/943)*943000||$3!=h[i%943]||$3!~/SHA256/)bad++}END{print NR-943,bad+0}'
printf '%s\n' 'rtspTransports: [tcp]' 'rtmp: no' 'hls: no' 'webrtc: no' 'srt: no' 'moq: no' 'authInternalUsers:' '- user: any' '  ips: [192.168.130.174]' '  permissions: [{action: publish, path: source}]' '- user: any' '  ips: [127.0.0.1]' '  permissions: [{action: read, path: source}, {action: publish, path: hdmi}]' '- user: any' '  ips: [192.168.96.122]' '  permissions: [{action: read, path: hdmi}]' 'paths: {source: {}, hdmi: {}}' >/tmp/mt34z.yml; /home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mt34z.yml </dev/null >/tmp/mt34z.mtx 2>&1 & mp=$!; echo SERVER=$mp; sleep 1; tail -4 /tmp/mt34z.mtx
D:/Wireshark/dumpcap.exe -i 6 -f "host 192.168.130.229 and host 192.168.96.122 and udp dst portrange 62020-62021" -a duration:165 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt34z.pcapng
D:/VideoLAN/VLC/vlc.exe --intf dummy --extraintf=rc --rc-host=127.0.0.1:63034 --rc-quiet --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt34z.log --video-filter=scene --scene-ratio=900 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt34z- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62020
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt34z-long.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://192.168.130.229:8554/source
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt34z --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/source --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62020 --sdp /tmp/mt34z.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt34z.pcapng -d udp.port==62020,rtp -Y "mpeg-pes.pts" -T fields -e frame.number -e mpeg-pes.pts -e frame.time_relative
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt34z.pcapng -d udp.port==62020,rtp -Y "mp2t.analysis.skips || mp2t.analysis.drops" -T fields -e frame.number -e mp2t.analysis.skips
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt34z.pcapng -d udp.port==62020,rtp -Y "mp2t.pid==257 && mp2t.pusi==1" -T fields -e frame.number -e mp2t.pusi
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt34z.pcapng -d udp.port==62020,rtp -c 5 -Y "frame.number==5" -T fields -e udp.payload
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt34z.pcapng -d udp.port==62020,rtp -q -z rtp,streams
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt34z.pcapng -d udp.port==62020,rtp -d udp.port==62021,rtcp -Y "udp.dstport==62021" -T fields -e frame.number -e rtcp.pt -e rtcp.sender.packetcount
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt34z.pcapng -d udp.port==62020,rtp -Y "frame.number>=110290 && frame.number<=110299" -T fields -e frame.number -e frame.time_relative -e rtp.seq -e rtp.timestamp -e mp2t.cc
```

8 段 7544 包哈希与 PTS/DTS 校验匹配，拼接、发流均退出 0。14:30:30.222 提交 609 后等待，36.499 恢复至 612，期间 encodedPacketsPopped 4866 → 6313，现场确认运动恢复。末次提交 3456，等待跳过 364，边 18 丢弃 3474。405 行均 4K30。425 次 ps 累计 CPU 最高 56.9%，RSS 峰值/末值 34232 KiB，CLI 单核均值/峰值 61.40%/103.23%，载荷峰值 11845367 B、末值 0，预留释放各 133777，workerErrors=0，无音频。停源 CLI 自然退出 0，服务退出 0，桌面恢复。

DRM PRIME 解码 7294、编码 7285，软件帧 0。首入 PTS 差 (382500−369000)/1500=9 帧，与边 12、13 推取量 7295、7286 差额一致。编码包合计入出各 29144，总计 136112−132638−3474=0，末态 queued=0。

14:31:40.088 发送端记录过期，距恢复约 63.6 秒。末序号 148583，实际提交 148580，deadline_misses 和 expired_unsubmitted_datagrams 均 3。批次激活后无 WouldBlock 的预留过期 2 次，仲裁前过期 1 次。首个过期媒体序号 110296，batch_index=11，batch_size=13，规划时已提交至 110284。主时钟纳秒值 release 93961227263，规划观察 93974671475，物化 93974816436，激活 93975114817，预留采样 93977686203，晚于最迟启动 93977675168 共 11035 ns。原协议截止 93977892128，服务耗时预算 216960 ns。未发现过期后提交，过期根因待查。

接收抓取 148580 包，抓包丢弃 0。端点提交与抓取均为 RTP 148552、RTCP 28，末次 SR/SDES/BYE 报告 148552。SSRC 41BE4D77 缺 3 包，最大到达间隔 73.313 ms。抓包帧 110294→110295 的 RTP 序号 4955→4959，时间戳均 3793261143，TS 连续性异常，与 VLC 报丢 3 包吻合。PID 257 起始标记 7285 个，tshark 导出 7284 个 PTS，步长均为 1500/90000 秒，最大相邻到达间隔 80.72 ms。帧 5 的 PES 头 210017ac49 解得 382500，吻合首编码包 255/60 秒。帧 131 为 4.25 秒，首个步长亦连续。PTS 连续仍有帧内载荷缺失。

VLC 9 图，首图、01801、04501 内容变化。两次 RC 均停在 600 KiB、解码 2、显示 0，不能作为显示或丢帧证据。迟显 6 次最大 78 ms，退出 SetThumbNailClip failed。预拼接片不替代原生连续源，整体待验。

### 发送过期诊断 25028527

第 34 项规划预计可用至激活相差 275967 ns。参照 [Linux 事件触发快照](https://docs.kernel.org/trace/events.html) 的有界捕获方法，复用跨平台发送线程已有批次统计。按激活前、激活后有或无 WouldBlock 三类，每类保留首个可观测预留过期的值快照。上一批次和当前批次已提交前缀在发送结束或代际清理时输出，避免在过期路径同步格式化。expiry_prefix 的 first/last_sequence 是整批范围，已提交部分看 accounted_submissions 和 last_accounted_sequence，accounting_incomplete 时不可据此分解耗时。计数仍逐次累计，不改队列、协议截止时间、速率或服务预留。进程异常退出可能无法输出快照。

2026-12-25，Windows 本地功能分支 25028527，VS2026 x64 Release 全量构建退出 0，产物 out/build/x64-release。为复测第 34 项，核对 .229 旧文件并同步该提交四个源文件至 /home/tang/MediaTranscode，归档 SHA256 1041e4727678c0fab2cdff28f668a262644416104afe8c975af95e5fdd4b9018。mtenv、ffenv 环境，基础库 /home/tang/ffmpeg-rkmpp-92aec19-pps，原构建目录 /home/tang/MediaTranscode/out/build/rk-release，PID 4093366 退出 0，产物 media_transcode_realtime_video_cli 包含 expiry_prefix，ldd 核对 libavcodec.so.62。构建不代表过期已解决。

### RKMPP 34 34e RTSP HEVC → HDMI-A-2 + TS/RTP HEVC 2560×1440 60fps CBR 12Mbps

2026-12-25 CLI 25028527，水扇制备及发流命令如下。

```sh
scp -P 10022 root@192.168.130.174:/home/tang/Video_weapon_skin_shuishan.mp4 D:/Code/MyCode/MediaTranscode/out/acceptance/mt34e-source.mp4
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/acceptance/mt34e-source.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -video_track_timescale 60000 D:/Code/MyCode/MediaTranscode/out/acceptance/mt34e-win.mp4
scp -P 10022 D:/Code/MyCode/MediaTranscode/out/acceptance/mt34e-win.mp4 root@192.168.130.174:/tmp/mt34e-win.mp4
for i in {1..8}; do printf 'file /tmp/mt34e-win.mp4\nduration 15.716667\n'; done >/tmp/mt34e-long.list; /usr/bin/ffmpeg -hide_banner -nostdin -n -f concat -safe 0 -auto_convert 0 -i /tmp/mt34e-long.list -map 0:v:0 -an -c:v copy /tmp/mt34e-long.mp4
for f in /tmp/mt34e-win.mp4 /tmp/mt34e-long.mp4; do /usr/bin/ffprobe -v error -select_streams v -show_packets -show_entries packet=pts,dts,data_hash -show_data_hash sha256 -of csv=p=0 "$f"; done | awk -F, 'NR<=943{h[NR-1]=$3;p[NR-1]=$1;d[NR-1]=$2;next}{i=NR-944;if($1!=p[i%943]+int(i/943)*943000||$2!=d[i%943]+int(i/943)*943000||$3!=h[i%943]||$3!~/SHA256/)bad++}END{print NR-943,bad+0}'
printf '%s\n' 'rtspTransports: [tcp]' 'rtmp: no' 'hls: no' 'webrtc: no' 'srt: no' 'moq: no' 'authInternalUsers:' '- user: any' '  ips: [192.168.130.174]' '  permissions: [{action: publish, path: source}]' '- user: any' '  ips: [127.0.0.1]' '  permissions: [{action: read, path: source}, {action: publish, path: hdmi}]' '- user: any' '  ips: [192.168.96.122]' '  permissions: [{action: read, path: hdmi}]' 'paths: {source: {}, hdmi: {}}' >/tmp/mt34e.yml; /home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mt34e.yml </dev/null >/tmp/mt34e.mtx 2>&1 & mp=$!; echo SERVER=$mp; sleep 1; tail -4 /tmp/mt34e.mtx
D:/Wireshark/dumpcap.exe -i 6 -f "host 192.168.130.229 and host 192.168.96.122 and udp dst portrange 62020-62021" -a duration:165 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt34e.pcapng
D:/VideoLAN/VLC/vlc.exe --intf dummy --extraintf=rc --rc-host=127.0.0.1:63034 --rc-quiet --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt34e.log --video-filter=scene --scene-ratio=900 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt34e- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62020
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt34e-long.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://192.168.130.229:8554/source
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt34e --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/source --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62020 --sdp /tmp/mt34e.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt34e.pcapng -d udp.port==62020,rtp -Y "mpeg-pes.pts" -T fields -e frame.number -e mpeg-pes.pts -e frame.time_relative
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt34e.pcapng -d udp.port==62020,rtp -Y "mp2t.analysis.skips || mp2t.analysis.drops" -T fields -e frame.number -e mp2t.analysis.skips
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt34e.pcapng -d udp.port==62020,rtp -Y "mp2t.pid==257 && mp2t.pusi==1" -T fields -e frame.number -e mp2t.pusi
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt34e.pcapng -d udp.port==62020,rtp -c 5 -Y "frame.number==5" -T fields -e udp.payload
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt34e.pcapng -d udp.port==62020,rtp -q -z rtp,streams
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt34e.pcapng -d udp.port==62020,rtp -d udp.port==62021,rtcp -Y "udp.dstport==62021" -T fields -e frame.number -e rtcp.pt -e rtcp.sender.packetcount
```

水扇原片，Windows FFmpeg 9276，.174 拼接 4038285、发流 4060358，.229 MediaMTX 4155507、CLI 4157185、监控 4157186，VLC 33532。制备、拼接、发流均退出 0，HEVC 哈希与前轮一致，7544 包校验无差异。进程映射 ffmpeg-rkmpp-92aec19-pps。无拔插，提交 3646，边 18 丢弃 3648，425 行 4K30。DRM PRIME 解码 7294、编码 7293，软件帧 0，编码包推取各 29176。单核均值/峰值 61.44%/86.49%，RSS 峰值/末值 33508 KiB，载荷峰值 11737613 B、末值 0，预留释放各 134080，workerErrors=0，无音频。停源 CLI 和服务退出 0，桌面恢复。

提交与抓取 149001，RTP 148970、RTCP 31，抓包丢弃、RTP 统计丢失、过期均 0，未触发快照。TS 连续性过滤无命中，7293 个起始标记，帧 5 首 PTS 361500，后续 7292 个 PTS 步长均 1500。VLC 9 图，首图与 01801 不同，RC 显示 0 不采信，迟显 5 次最高 78 ms，退出 SetThumbNailClip failed。预拼接源按用户要求用于紧接的重放。未复现不能证明过期已解决。

### RKMPP 34 34r RTSP HEVC → HDMI-A-2 + TS/RTP HEVC 2560×1440 60fps CBR 12Mbps

2026-12-25 CLI 25028527，复测命令如下。

```sh
printf '%s\n' 'rtspTransports: [tcp]' 'rtmp: no' 'hls: no' 'webrtc: no' 'srt: no' 'moq: no' 'authInternalUsers:' '- user: any' '  ips: [192.168.130.174]' '  permissions: [{action: publish, path: source}]' '- user: any' '  ips: [127.0.0.1]' '  permissions: [{action: read, path: source}, {action: publish, path: hdmi}]' '- user: any' '  ips: [192.168.96.122]' '  permissions: [{action: read, path: hdmi}]' 'paths: {source: {}, hdmi: {}}' >/tmp/mt34r.yml; /home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mt34r.yml </dev/null >/tmp/mt34r.mtx 2>&1 & mp=$!; echo SERVER=$mp; sleep 1; tail -4 /tmp/mt34r.mtx
D:/Wireshark/dumpcap.exe -i 6 -f "host 192.168.130.229 and host 192.168.96.122 and udp dst portrange 62020-62021" -a duration:165 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt34r.pcapng
D:/VideoLAN/VLC/vlc.exe --intf dummy --extraintf=rc --rc-host=127.0.0.1:63034 --rc-quiet --no-one-instance --no-media-library --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt34r.log --video-filter=scene --scene-ratio=900 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt34r- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62020
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt34e-long.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://192.168.130.229:8554/source
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt34r --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/source --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62020 --sdp /tmp/mt34r.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt34r.pcapng -d udp.port==62020,rtp -Y "mpeg-pes.pts" -T fields -e frame.number -e mpeg-pes.pts -e frame.time_relative
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt34r.pcapng -d udp.port==62020,rtp -Y "mp2t.analysis.skips || mp2t.analysis.drops" -T fields -e frame.number -e mp2t.analysis.skips
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt34r.pcapng -d udp.port==62020,rtp -Y "mp2t.pid==257 && mp2t.pusi==1" -T fields -e frame.number -e mp2t.pusi
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt34r.pcapng -d udp.port==62020,rtp -c 5 -Y "frame.number==5" -T fields -e udp.payload
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt34r.pcapng -d udp.port==62020,rtp -q -z rtp,streams
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt34r.pcapng -d udp.port==62020,rtp -d udp.port==62021,rtcp -Y "udp.dstport==62021" -T fields -e frame.number -e rtcp.pt -e rtcp.sender.packetcount
```

复用 mt34e 的水扇预拼接源，.174 发流 4088561，.229 MediaMTX 4173605、CLI 4175213、监控 4175214，VLC 35684。发流 7544 帧退出 0。进程映射 ffmpeg-rkmpp-92aec19-pps。15:00:27.541 提交 369 后等待，30.551 恢复至 370，期间编码包通道出队 2978 → 3641，现场确认运动恢复。末次提交 3551，等待跳过 167，边 18 丢弃 3576，415 行 4K30。DRM PRIME 解码 7294、编码 7293，软件帧 0，编码包推取各 29176。425 次采样，单核均值/峰值 61.27%/96.84%，RSS 峰值/末值 33288 KiB，载荷峰值 11737613 B、末值 0，预留释放各 134195，workerErrors=0，无音频。停源 CLI 自然退出 0，服务退出 0，桌面恢复。

提交与抓取 149000，RTP 148970、RTCP 30，末次 SR 报告 148970。抓包丢弃、RTP 统计丢失、过期均 0。TS 连续性过滤无命中，7293 个起始标记，帧 5 首 PTS 367500，后续 7292 个 PTS 步长均 1500。VLC 9 图，首图与 01801 内容变化。RC 显示 0 不采信，迟显 7 次最高 78 ms，Direct3D11 报 Could not create the depth stencil texture (0x80070057)，退出 SetThumbNailClip failed。未触发过期快照，不能判定原故障已修复，预拼接源仅作专项复测。

### RKMPP 35 拔插 RTSP HEVC → HDMI-A-2 + RTSP Publish H.264 2560×1440 60fps CBR 12Mbps

2026-12-25 CLI 25028527，进程映射 ffmpeg-rkmpp-92aec19-pps/lib/libavcodec.so.62.28.102。

```sh
scp -P 10022 root@192.168.130.174:/home/tang/Video_weapon_skin_shuishan.mp4 D:/Code/MyCode/MediaTranscode/out/acceptance/mt35z-source.mp4
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/acceptance/mt35z-source.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -video_track_timescale 60000 D:/Code/MyCode/MediaTranscode/out/acceptance/mt35z-win.mp4
scp -P 10022 D:/Code/MyCode/MediaTranscode/out/acceptance/mt35z-win.mp4 root@192.168.130.174:/tmp/mt35z-win.mp4
for i in {1..8}; do printf 'file /tmp/mt35z-win.mp4\nduration 15.716667\n'; done >/tmp/mt35z-long.list; /usr/bin/ffmpeg -hide_banner -nostdin -n -f concat -safe 0 -auto_convert 0 -i /tmp/mt35z-long.list -map 0:v:0 -an -c:v copy /tmp/mt35z-long.mp4
for f in /tmp/mt35z-win.mp4 /tmp/mt35z-long.mp4; do /usr/bin/ffprobe -v error -select_streams v -show_packets -show_entries packet=pts,dts,data_hash -show_data_hash sha256 -of csv=p=0 "$f"; done | awk -F, 'NR<=943{h[NR-1]=$3;p[NR-1]=$1;d[NR-1]=$2;next}{i=NR-944;if($1!=p[i%943]+int(i/943)*943000||$2!=d[i%943]+int(i/943)*943000||$3!=h[i%943]||$3!~/SHA256/)bad++}END{print NR-943,bad+0}'
printf '%s\n' 'rtspTransports: [tcp]' 'rtmp: no' 'hls: no' 'webrtc: no' 'srt: no' 'moq: no' 'authInternalUsers:' '- user: any' '  ips: [192.168.130.174]' '  permissions: [{action: publish, path: source}]' '- user: any' '  ips: [127.0.0.1]' '  permissions: [{action: read, path: source}, {action: publish, path: hdmi}]' '- user: any' '  ips: [192.168.96.122]' '  permissions: [{action: read, path: hdmi}]' 'paths: {source: {}, hdmi: {}}' >/tmp/mt35z.yml; /home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mt35z.yml </dev/null >/tmp/mt35z.mtx 2>&1 & mp=$!; echo SERVER=$mp; sleep 1; tail -4 /tmp/mt35z.mtx
D:/Wireshark/dumpcap.exe -i 6 -f "host 192.168.130.229 and host 192.168.96.122 and tcp port 8554" -a duration:165 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt35z.pcapng
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt35z-long.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://192.168.130.229:8554/source
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt35z --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/source --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
D:/VideoLAN/VLC/vlc.exe --intf dummy --extraintf=rc --rc-host=127.0.0.1:63035 --rc-quiet --no-one-instance --no-media-library --rtsp-tcp --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt35z.log --video-filter=scene --scene-ratio=900 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt35z- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtsp://192.168.130.229:8554/hdmi
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt35z.pcapng -d tcp.port==8554,rtsp -Y "rtp.marker == 1" -T fields -e frame.number -e rtp.marker -e rtp.timestamp
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt35z.pcapng -d tcp.port==8554,rtsp -Y "tcp.analysis.retransmission || tcp.analysis.lost_segment || tcp.analysis.zero_window" -T fields -e frame.number
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt35z.pcapng -d tcp.port==8554,rtsp -Y "rtp.marker == 1" -T fields -e frame.number -e rtp.marker -e rtp.seq
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt35z.pcapng -d tcp.port==8554,rtsp -Y "frame.number > 43 && frame.number <= 423" -T fields -e rtp.seq -e rtp.payload
```

水扇原片，Windows FFmpeg 21024、.174 拼接 4123713、发流 4126589，.229 MediaMTX 3580、CLI 5343、采样 5344，VLC 34264。制备、拼接、发流退出 0，8 段 7544 包及 PTS/DTS 校验一致。15:07:40.010 提交 1288 后等待，43.021 恢复至 1293，期间编码包出队 2588 → 2753，现场确认运动恢复。末次提交 3555、等待跳过 154，边 17 丢弃 3585，415 行 4K30。DRM PRIME 解码编码各 7294，软件帧 0，编码包推取各 7295。单核均值/峰值 36.75%/66.32%，424 次采样 RSS 峰值/末值 29936 KiB，载荷峰值 11608249 B、末值 0，预留释放各 133598，workerErrors=0，无音频。停源 CLI 自然退出 0，服务退出 0，桌面恢复。

MediaMTX 发布 5f6a22a9，1472 > 1452 重新分包，VLC 会话 1e60504d。抓取 179764 包，抓包丢弃 0，TCP 重传、缺段、零窗口过滤无命中。6698 个 marker 时间戳步长均为 1500。序号 13076–13286 无缺口，FU-A 重组 303277 B，比 250000 B 多 53277 B，与 live555 截断量吻合，随后扩容至 500000。VLC 8 图，首图与 01801 内容变化，拔插前后显示 1122 → 2805，丢帧 2、损坏 1、不连续 2 均未增加。一次 buffer deadlock prevented，EOF 前 5 次迟显最高 35 ms，10 秒无数据 EOF 后另 5 次最高 9488 ms，Direct3D11 两次纹理错误 0x80070057，退出 SetThumbNailClip failed。预拼接片仅作专项复测，整体待验。

### RKMPP 36 拔插 RTSP HEVC → HDMI-A-2 + RTSP Publish HEVC 2560×1440 60fps CBR 12Mbps

2026-12-25 CLI 25028527，进程映射 ffmpeg-rkmpp-92aec19-pps/lib/libavcodec.so.62.28.102。

```sh
scp -P 10022 root@192.168.130.174:/home/tang/Video_weapon_skin_shuishan.mp4 D:/Code/MyCode/MediaTranscode/out/acceptance/mt36z-source.mp4
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/acceptance/mt36z-source.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -video_track_timescale 60000 D:/Code/MyCode/MediaTranscode/out/acceptance/mt36z-win.mp4
scp -P 10022 D:/Code/MyCode/MediaTranscode/out/acceptance/mt36z-win.mp4 root@192.168.130.174:/tmp/mt36z-win.mp4
for i in {1..8}; do printf 'file /tmp/mt36z-win.mp4\nduration 15.716667\n'; done >/tmp/mt36z-long.list; /usr/bin/ffmpeg -hide_banner -nostdin -n -f concat -safe 0 -auto_convert 0 -i /tmp/mt36z-long.list -map 0:v:0 -an -c:v copy /tmp/mt36z-long.mp4
for f in /tmp/mt36z-win.mp4 /tmp/mt36z-long.mp4; do /usr/bin/ffprobe -v error -select_streams v -show_packets -show_entries packet=pts,dts,data_hash -show_data_hash sha256 -of csv=p=0 "$f"; done | awk -F, 'NR<=943{h[NR-1]=$3;p[NR-1]=$1;d[NR-1]=$2;next}{i=NR-944;if($1!=p[i%943]+int(i/943)*943000||$2!=d[i%943]+int(i/943)*943000||$3!=h[i%943]||$3!~/SHA256/)bad++}END{print NR-943,bad+0}'
printf '%s\n' 'rtspTransports: [tcp]' 'rtmp: no' 'hls: no' 'webrtc: no' 'srt: no' 'moq: no' 'authInternalUsers:' '- user: any' '  ips: [192.168.130.174]' '  permissions: [{action: publish, path: source}]' '- user: any' '  ips: [127.0.0.1]' '  permissions: [{action: read, path: source}, {action: publish, path: hdmi}]' '- user: any' '  ips: [192.168.96.122]' '  permissions: [{action: read, path: hdmi}]' 'paths: {source: {}, hdmi: {}}' >/tmp/mt36z.yml; /home/tang/mediamtx-hdmi-v1.22.1/mediamtx /tmp/mt36z.yml </dev/null >/tmp/mt36z.mtx 2>&1 & mp=$!; echo SERVER=$mp; sleep 1; tail -4 /tmp/mt36z.mtx
D:/Wireshark/dumpcap.exe -i 6 -f "host 192.168.130.229 and host 192.168.96.122 and tcp port 8554" -a duration:165 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt36z.pcapng
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt36z-long.mp4 -map 0:v:0 -an -c:v copy -f rtsp -rtsp_transport tcp rtsp://192.168.130.229:8554/source
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt36z --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type url --input rtsp://127.0.0.1:8554/source --rtsp-transport tcp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output-layout separate --output-transport rtsp --output rtsp://127.0.0.1:8554/hdmi --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
D:/VideoLAN/VLC/vlc.exe --intf dummy --extraintf=rc --rc-host=127.0.0.1:63036 --rc-quiet --no-one-instance --no-media-library --rtsp-tcp --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt36z.log --video-filter=scene --scene-ratio=900 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt36z- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtsp://192.168.130.229:8554/hdmi
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt36z.pcapng -d tcp.port==8554,rtsp -Y "rtp.marker == 1" -T fields -e frame.number -e rtp.marker -e rtp.timestamp
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt36z.pcapng -d tcp.port==8554,rtsp -Y "tcp.analysis.retransmission || tcp.analysis.lost_segment || tcp.analysis.zero_window" -T fields -e frame.number
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt36z.pcapng -d tcp.port==8554,rtsp -Y "rtp.marker == 1" -T fields -e frame.number -e rtp.marker -e rtp.seq
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt36z.pcapng -d tcp.port==8554,rtsp -Y "frame.number > 24926 && frame.number <= 25306" -T fields -e rtp.seq -e rtp.payload
```

水扇原片，Windows FFmpeg 35160、.174 拼接 4160625、发流 4163438，.229 MediaMTX 33618、CLI 35546、采样 35547，VLC 36160。制备、拼接、发流退出 0，8 段 7544 包及 PTS/DTS 校验一致。15:14:09.776 提交 1353 后等待，12.788 恢复至 1357，期间编码包出队 2719 → 2885，现场确认运动恢复。末次提交 3554、等待跳过 154，边 17 丢弃 3586，414 行 4K30。DRM PRIME 解码编码各 7294，软件帧 0，编码包推取各 7295。单核均值/峰值 37.58%/67.02%，423 次采样 RSS 峰值/末值 29448 KiB，载荷峰值 11604482 B、末值 0，预留释放各 132612，workerErrors=0，无音频。停源 CLI 自然退出 0，服务退出 0，桌面恢复。

CLI 日志无 PPS 错误，MPP cur_frm -6 仍报 missing ref poc -11、-13、-16、-18，与前轮相同。MediaMTX 发布 effc1ec1，1472 > 1452 重新分包，VLC 会话 545c7bb8。抓取 177082 包，抓包丢弃 0，TCP 重传、缺段、零窗口过滤无命中。6592 个 marker 时间戳步长均为 1500。序号 31846–32042 无缺口，HEVC FU 重组 282619 B，比 250000 B 多 32619 B，与 live555 截断量吻合，随后扩容至 500000。VLC 共 177 条 Waiting for VPS/SPS/PPS，截断后再次出现。8 图中首图、01801、06301 内容变化，拔插前后显示 1258 → 2924，丢帧 2、损坏 1、不连续 2 均未增加。一次 buffer deadlock prevented，EOF 前迟显 17/10 ms，10 秒无数据 EOF 后另 5 次最高 9468 ms，退出 SetThumbNailClip failed。预拼接片仅作专项复测，整体待验。

### RKMPP 37 TS/UDP H.264 2560×1440 60fps 8111 kb/s 原码流 → HDMI-A-2 3840×2160 30Hz（无编码 RC）

2026-12-25 CLI 25028527，映射 ffmpeg-rkmpp-92aec19-pps/lib/libavcodec.so.62.28.102。.174 拼接 4191115、发流 4194077 和 3678，.229 tcpdump 53590、CLI 53591、采样 53592。确认 CLI 已绑定 61884 后发第一段。

```sh
for i in {1..8}; do printf 'file /home/tang/Video_weapon_skin_shuishan.mp4\nduration 15.716667\n'; done >/tmp/mt37z-long.list; /usr/bin/ffmpeg -hide_banner -nostdin -n -f concat -safe 0 -auto_convert 0 -i /tmp/mt37z-long.list -map 0:v:0 -an -c:v copy /tmp/mt37z-long.mp4
for f in /home/tang/Video_weapon_skin_shuishan.mp4 /tmp/mt37z-long.mp4; do /usr/bin/ffprobe -v error -select_streams v -show_packets -show_entries packet=pts,dts,data_hash -show_data_hash sha256 -of csv=p=0 "$f"; done | awk -F, 'NR<=943{h[NR-1]=$3;next}{i=NR-944;if($1!=i*1000||$2!=i*1000||$3!=h[i%943]||$3!~/SHA256/)bad++}END{print NR-943,bad+0}'
/usr/sbin/tcpdump -i eth0 -s 0 -w /tmp/mt37z.pcap 'udp and src host 192.168.130.174 and dst port 61884'
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-ts-direct --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
sleep 20
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt37z-long.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316'
```

水扇原片与 8 段拼接片分别发 943、7544 帧，拼接与发流均退出 0，长片逐包哈希与时间戳校验一致。抓包退出 0，121920 包，内核丢弃 0。沿用 mt37c 第一段 Python 标准输入解析命令，文件替换为 /tmp/mt37z.pcap。端口 32824、59470 分别 17290360、138324948 B，视频 PID 256 共 943、7544 个 PES，PTS 分别 126000 至 1539000、126000 至 11440500，步长均 1500，连续计数无跳变。

提交 453 后 15:19:04.799 等待，12.827 恢复，generation=2，receiver_gap_ns=20190672565，15:21:30.597 再次等待。总提交 4223，边 7 丢弃 4230，合计与 DRM PRIME 解码及 RGA 8453 帧相符，软件帧 0。两段合计差 34 帧，与前次短片复验数量一致。旧段高水位 1536000，ts_retired_pes 隔离 1537500，FFmpeg 报 Packet corrupt dts=1539000、DTS 126000 < 1539000 out of order。新段首包 126000。失效 PES 可经 MediaTsReturnedPesCursor 清除 origin 并要求重获时钟，MpegTsDemuxNode 有多个不投递分支，尚不能由日志确定 1539000 的最终去向。

674 行 4K30，单核均值/峰值 19.14%/34.04%，RSS 峰值/末值 37956/34992 KiB，图峰值 5797910 B，97527 次预留全部释放，workerErrors=0，stalledIntervals=7。MPP client 12 driver is not ready，等待期间 SIGINT 后 MpegTsDemuxNode Cancelled: FFmpegNodeRuntime output channel closed，caller_stop 退出 0，Xorg 66745 恢复。直显无 VLC 及音频，未现场目视，整体待验。

### 第 37 项 TS/UDP H.264 → HDMI 断流边界诊断（待目视）

2026-12-25 将 cfe393b6 三个改动文件校验同步至 .229 /home/tang/MediaTranscode，在 out/build/rk-release 增量重建 media_transcode_realtime_video_cli（96258），实际加载 /home/tang/ffmpeg-rkmpp-92aec19-pps/lib/libavcodec.so.62.28.102。Windows Release 15424 按要求中止。参考 [GStreamer QoS](https://gstreamer.freedesktop.org/documentation/additional/design/qos.html) 的时间戳及计数和 [FFmpeg TS](https://ffmpeg.org/doxygen/trunk/mpegts_8c_source.html) 连续性检查。共享节点独占五类固定计数与首包信息，reset 汇总，不保留载荷，不改变背压与重放，不统计上游隔离与批次清空。

命令同上节，mt37z 全换为 mt37d，解析同 mt37c，输入 /tmp/mt37d.pcap。.174 拼接 60045，核验 7544 包无差异，发流 65582、69045，均退出 0。.229 抓包 100293、CLI 100294、采样 100295。抓包退出 0，121920 包，内核丢弃 0。源端口 44524、40976 分别 17290360、138324948 B，943、7544 个视频 PES，长度字段均为 0，连续计数和 PTS 步长 1500 无异常。

提交 453 后 15:30:22.492 等待，15:30:30.522 恢复，15:32:48.304 再次等待。旧段高水位 1536000，1537500 被 ts_retired_pes 隔离。FFmpeg 报 Packet corrupt dts=1539000 和 DTS 126000 < 1539000 out of order。ts_demux_discard 仅 invalid_boundary_pes 一次，stream=0，PTS/DTS=1539000，evidence=17290924 与 PCR 边界一致，generation=2。旧段尾包用于识别边界，未投递至新段。新段 raw_pts=126000，receiver_gap_ns=20214607366。DRM PRIME 解码及 RGA 均 8453，软件帧 0，提交 4223，边 7 丢弃 4230。输入与解码差 34，另 32 帧未定位。

710 次 3840×2160p30 采样，单核均值/峰值 19.11%/34.97%，RSS 峰值/末值 51648/33656 KiB，图峰值 5797910 B，97581 次预留全部释放，workerErrors=0，stalledIntervals=8。MPP client 12 driver is not ready。等待时 SIGINT 后 MpegTsDemuxNode Cancelled: FFmpegNodeRuntime output channel closed，caller_stop 退出 0，Xorg 114284 恢复。无音频及 VLC，未目视。

### 2026-12-25 RKMPP 37 TS/UDP H.264 2560×1440p60 8111 kb/s 原码流 → HDMI 4K30（无编码 RC）断流计数复核

沿用 cfe393b6 和 mt37z 全部制备、校验、CLI、抓包及两段发流命令，mt37z 替换为 mt37e。解析和离线管道沿用 mt37c 两段 Python 标准输入，mt37c 替换为 mt37e，ffmpeg-rkmpp-bfe755c0 替换为 ffmpeg-rkmpp-92aec19-pps，与 CLI 映射一致。.174 拼接 105416，7544 包哈希和时间戳无差异，发流 108686、112098，均退出 0。.229 抓包 128538、CLI 128539、采样 128540。抓包退出 0，121920 包，内核丢弃 0。端口 34439、42326 各 943、7544 个 PES，长度字段均 0，CC 与 PTS 步长 1500 无异常。

- 首段输入 PTS 126000，预检 before_first_key=9，重放 3 包 184091 B，首 PTS 171000，末 174000。15:37:26.857 开门，首解码包及首帧均为 171000。起播前共 (171000−126000)/1500=30 帧，其中 9 包在预检中跳过，另 21 包在其选包范围外。旧段高水位 1536000，1537500 被 ts_retired_pes 隔离，1539000 仅触发 invalid_boundary_pes 一次，证据偏移 17290924。943−30−2=911，与首段提交 453 加边 7 丢弃 458 相符。
- 15:37:54.196 等待，15:38:02.226 恢复，generation=2，receiver_gap_ns=20205343749，raw_pts=126000。15:40:20.002 再次等待。离线 ffprobe 142720 首段释放 941 包，续写后释放 7544 包，含旧段 1537500（C）、1539000，及新段 7542 包至 11437500。关闭管道才释放 11439000、11440500，退出 0。保留 Packet corrupt dts=1539000 和 DTS 126000 < 1539000 out of order。该对照说明尾包等待与 UDP 静默一致，不能证明套接字零丢包。
- 合计 911+7542=8453，与 DRM PRIME 解码、RGA 及提交 4222 加边 7 丢弃 4231 分别一致，软件帧 0。前次差额可按相同条件解释。668 次 3840×2160p30 采样，单核均峰 18.90%/34.41%，RSS 峰末 51576/29308 KiB，图峰值 5797910 B，97722 次预留全部释放，workerErrors=0，stalledIntervals=8。CLI 和 ffprobe 均报 client 12 driver is not ready。等待时 SIGINT 后 MpegTsDemuxNode Cancelled: FFmpegNodeRuntime output channel closed，caller_stop 退出 0，Xorg 141498 恢复。无音频和 VLC，仍待现场目视。

### 2026-12-25 RKMPP 46 TS/UDP HEVC 2560×1440p60 x265 ABR 12000 kb/s → HDMI 4K30 无再编码，刷新率复核

```sh
scp -P 10022 root@192.168.130.174:/home/tang/Video_weapon_skin_shuishan.mp4 D:/Code/MyCode/MediaTranscode/out/acceptance/mt46e-source.mp4
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/acceptance/mt46e-source.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -video_track_timescale 60000 D:/Code/MyCode/MediaTranscode/out/acceptance/mt46e-win.mp4
scp -P 10022 D:/Code/MyCode/MediaTranscode/out/acceptance/mt46e-win.mp4 root@192.168.130.174:/tmp/mt46e-win.mp4
for i in {1..8}; do printf 'file /tmp/mt46e-win.mp4\nduration 15.716667\n'; done >/tmp/mt46e-long.list; /usr/bin/ffmpeg -hide_banner -nostdin -n -f concat -safe 0 -auto_convert 0 -i /tmp/mt46e-long.list -map 0:v:0 -an -c:v copy /tmp/mt46e-long.mp4
for f in /tmp/mt46e-win.mp4 /tmp/mt46e-long.mp4; do /usr/bin/ffprobe -v error -select_streams v -show_packets -show_entries packet=pts,dts,data_hash -show_data_hash sha256 -of csv=p=0 "$f"; done | awk -F, 'NR<=943{h[NR-1]=$3;p[NR-1]=$1;d[NR-1]=$2;next}{i=NR-944;if($1!=p[i%943]+int(i/943)*943000||$2!=d[i%943]+int(i/943)*943000||$3!=h[i%943]||$3!~/SHA256/)bad++}END{print NR-943,bad+0}'
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id mt46 --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null >/tmp/mt46e.cli 2>&1 & cp=$!; (while ps -p $cp -o pid=,pcpu=,rss=;do grep "Display mode:" /sys/kernel/debug/dri/0/summary >>/tmp/mt46e.mode; sleep .25;done) >/tmp/mt46e.stats & mon=$!; echo CLI=$cp MON=$mon; sleep 1; ss -lunp "sport = :61884"
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt46e-win.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v hevc_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316' >/tmp/mt46e.1 2>&1 & s1=$!; echo FIRST=$s1; wait $s1; echo RC1=$?; sleep 20; /usr/bin/ffmpeg -hide_banner -nostdin -re -i /tmp/mt46e-long.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v hevc_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316' >/tmp/mt46e.2 2>&1 & sp=$!; echo SECOND=$sp; wait $sp; echo RC2=$?
awk '/completed_commits=/{split($2,t,":");sec=t[1]*3600+t[2]*60+t[3];split($6,c,"=");if(c[2]+0>last){if(!n){start=sec;first=c[2]}end=sec;last=c[2]+0;n++}} /state=waiting_for_input/{if(n>1)print first,last,end-start,(last-first)/(end-start);n=0}' /tmp/mt46e.cli
```

水扇原片两端 SHA256 均为 8c6487d7dc5b145ffff637b3f9b083b23e30865afdc16f70ba8803b1076e3316。Windows 仅 FFmpeg 制片，会话 41441 退出 0，943 帧，11524.39 kb/s。派生片两端 SHA256 均为 9c4b916fbc8d6d6f3e4530295e32042dc91e17d190a3ff470fd61ced4f283892。.174 拼接 147811，7544 包时间戳与哈希零差异。确认端口绑定后发流 149955、153387，943、7544 帧，12534.6、12499.7 kb/s，均退出 0。

.229 cfe393b6，CLI 154715 映射 ffmpeg-rkmpp-92aec19-pps/lib/libavcodec.so.62.28.102，采样 154716。首关键帧前 225 包，回放 3 包 191066 B，15:44:43.930 开门，首包 PTS/DTS 504000/495000，首帧 PTS 504000。首段提交 344、边 7 丢 345，15:45:07.508 等待，15:45:15.535 恢复，generation=2，receiver_gap_ns=20122741603，15:47:33.280 再等待。

632 次显示模式采样均为 3840×2160p30。取每段首次和最后一次计数增长的日志差值，首段 (344−7)/11.288=29.85 次/秒，第二段 (4115−346)/125.706=29.98 次/秒。DRM PRIME 解码及 RGA 均 8233，软件帧 0，提交 4115 加边 7 丢弃 4118 与之相符。此结果支持 30 Hz 下的平均提交速率，未证明逐帧均匀或 60 Hz 实屏。输入到解码差 254，未逐包归因。

单核均峰 20.19%/34.97%，RSS 峰末 32268 KiB，图载荷峰值 5829933 B，86704 次预留全部释放，压力失败及 workerErrors 为 0，stalledIntervals=6。MPP client 12 driver is not ready，cur_frm -6 missing ref poc -11、-13、-16、-18 各两次，画质影响待查。等待后核实 PID 并 kill -INT 154715，Cancelled: FFmpegNodeRuntime output channel closed，caller_stop 退出 0，lightdm active，Xorg 167099 恢复。无音频及 VLC，待目视。

### 2026-12-25 RKMPP 46 HEVC 2560×1440p60 x265 ABR 12000 kb/s → TS 离线边界对照

水扇原片、派生 MP4 与 mt46e 两项 SHA256 分别完全一致。Windows FFmpeg 会话 3305，943 帧，退出 0。下列离线命令在 .229 使用 ffenv on 的 /home/tang/ffmpeg-rkmpp-92aec19-pps，未启动生产 CLI、VLC 或 HDMI，纯视频，无实时 CPU、RSS 或音画漂移结论。

<details><summary>制片、码流检查和管道对照命令</summary>

```sh
scp -P 10022 root@192.168.130.174:/home/tang/Video_weapon_skin_shuishan.mp4 D:/Code/MyCode/MediaTranscode/out/acceptance/mt46f-source.mp4
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -n -i D:/Code/MyCode/MediaTranscode/out/acceptance/mt46f-source.mp4 -map 0:v:0 -an -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -video_track_timescale 60000 D:/Code/MyCode/MediaTranscode/out/acceptance/mt46f-win.mp4
scp D:/Code/MyCode/MediaTranscode/out/acceptance/mt46f-win.mp4 root@192.168.130.229:/tmp/mt46f-win.mp4
ffmpeg -hide_banner -nostdin -i /tmp/mt46f-win.mp4 -map 0:v:0 -an -c:v copy -bsf:v trace_headers -f null - >/tmp/mt46f.trace 2>&1 & fp=$!; wait $fp; echo TRACE=$fp RC=$?; ffprobe -v error -select_streams v:0 -show_entries packet=pts,dts,flags -of csv=p=0 /tmp/mt46f-win.mp4 >/tmp/mt46f.pts & pp=$!; wait $pp; echo PROBE=$pp RC=$?
awk '/Packet:/{i++} i==247 && /delta_poc_s0_minus1|used_by_curr_pic_s0_flag|slice_pic_order_cnt_lsb/{print $5,$NF} i>=247 && i<=252 && /nal_unit_type/ && $NF<32 {print i,$NF}' /tmp/mt46f.trace
for i in {1..8}; do printf 'file /tmp/mt46f-win.mp4\nduration 15.716667\n'; done >/tmp/mt46f-long.list; ffmpeg -hide_banner -nostdin -n -f concat -safe 0 -auto_convert 0 -i /tmp/mt46f-long.list -map 0:v:0 -an -c:v copy /tmp/mt46f-long.mp4 >/tmp/mt46f.concat 2>&1 & lp=$!; wait $lp; echo CONCAT=$lp RC=$?; ffmpeg -hide_banner -nostdin -n -i /tmp/mt46f-long.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v hevc_mp4toannexb -f mpegts /tmp/mt46f.ts >/tmp/mt46f.mux 2>&1 & mp=$!; wait $mp; echo MUX=$mp RC=$?; tail -c 255 /tmp/mt46f.mux
python3 - <<'PY'
import subprocess,threading,shutil,collections
p=subprocess.Popen('stdbuf -oL ffprobe -v warning -f mpegts -c:v hevc_rkmpp -select_streams v:0 -show_entries packet=pts,dts:frame=pts -of compact=p=1:nk=0 pipe:0'.split(),stdin=subprocess.PIPE,stdout=subprocess.PIPE)
print('PID',p.pid)
counts=collections.Counter()
tails=collections.defaultdict(lambda:collections.deque(maxlen=4))
def read():
 for line in p.stdout:
  k=line.split(b'|')[0]
  if k in (b'packet',b'frame'):
   counts[k]+=1
   tails[k].append(line[:36].strip())
t=threading.Thread(target=read)
t.start()
with open('/tmp/mt46f.ts','rb') as f: shutil.copyfileobj(f,p.stdin)
p.stdin.flush()
import time
for i in range(2):
 time.sleep(3)
 print('open',counts,dict(tails))
p.stdin.close()
t.join()
print('closed',p.wait(),counts,dict(tails))
PY
```

</details>

trace_headers 178270、ffprobe 178273、拼接 180042、复用 180248、管道 ffprobe 181782 均退出 0。MPP 560734e83，观察到 client 12 driver is not ready。按 1 起算，关键包为 1、247、497、747。第 247 包为 CRA（类型 21），PTS 250000、DTS 244000，随后的四包类型 9、8、8、8，PTS 分别 248000、246000、247000、249000，均为 [RASL](https://www.rfc-editor.org/rfc/rfc7798.html)。第 252 包类型 1。首段从 CRA 起播，对应显示顺序前 250 帧在起播点之前，包含解码顺序前 246 包和 4 个前导图像。

CRA 的 POC LSB 250，按日志 cur_frm −6，delta_poc_s0_minus1 为 4、1、2、1，得到 −11、−13、−16、−18。四个 used_by_curr_pic_s0_flag 均为 0。[MPP 参考列表处理](https://github.com/rockchip-linux/mpp/blob/develop/mpp/codec/dec/h265/h265d_dpb.c) 对 ST_FOLL 同样查找和记录缺失，只有 cur_used 成立才据此置 miss_ref_flag。可解释警告编号，不能仅凭警告推断 CRA 解码错误或认定两次出现的具体触发点。

长段 7544 包。管道打开 3 秒、6 秒均为 7542 包、7537 帧，最后一帧 PTS 11433000。关闭后均为 7544，末帧 PTS 11443500。SPS 重排上限为 2，不代表所有在途帧数。离线重封装为 11879.6 kb/s，与 .174 实时 UDP 封装 12499.7 kb/s 不同。生产累计差 254 中，起播前 250 与时间戳相符，另 4 帧不能从该对照直接分配给解封装和解码，需生产边计数。

### 2026-12-25 RKMPP 46 TS/UDP HEVC 2560×1440p60 x265 ABR 12000 kb/s → HDMI 4K30 无再编码，生产逐边计数

参考 [GStreamer tracing](https://gstreamer.freedesktop.org/documentation/additional/design/tracing.html) 的边界观测和 [FFmpeg 解码排空语义](https://ffmpeg.org/doxygen/trunk/group__lavc__encdec.html)。共享执行器仅在线程汇合后按 State 级别记录既有视频输入包队列指标，含控制缓冲，clear_calls 是调用次数。未新增队列、线程或逐包分配，不改变图、背压和错误处理。工作分支 a7fc36b1 校验变更文件后同步 .229 /home/tang/MediaTranscode，在 out/build/rk-release 增量重建 media_transcode_realtime_video_cli（200878），进程映射 /home/tang/ffmpeg-rkmpp-92aec19-pps/lib/libavcodec.so.62.28.102。按要求未编译 Windows。

沿用 mt46e 全部制备、校验、CLI、采样、发流及计速命令，mt46e 替换为 mt46g。另在 CLI 前启动下列抓包，源流结束后按 PID 中断抓包。离线重组、管道复读沿用 mt37c 两段 Python，mt37c 替换为 mt46g，ffmpeg-rkmpp-bfe755c0 替换为 ffmpeg-rkmpp-92aec19-pps。第一段将 zip(pts,pts[1:]) 改为 zip(sorted(pts),sorted(pts)[1:])，在 pts[:2] 后另打印 pts[246:251] 以核查重排。

```sh
/usr/sbin/tcpdump -i eth0 -s 0 -w /tmp/mt46g.pcap 'udp and src host 192.168.130.174 and dst port 61884'
```

水扇原片及派生 MP4 与 mt46e 哈希一致。Windows FFmpeg 会话 60961 退出 0。.174 拼接 220987，7544 包核验无差异，发流 223253、226614，943、7544 帧，12534.6、12499.7 kb/s，均退出 0。.229 抓包 206891 退出 0，171397 包，内核丢弃 0。端口 57407、35290 各 943、7544 个 PES，连续计数与排序后 PTS 步长 1500 无异常。ffprobe 221076 退出 0，先释放 941 包，续写释放 7544 包（前两包 PTS 1542000、1540500 属旧段），关闭才释放 11443500、11442000。

CLI 206892，采样 206893。预检关键帧前 225 包，回放 3 包，首包 PTS/DTS 504000/495000，首帧 504000。首段提交 345、显示边丢 344。15:57:57.465 等待，15:58:05.494 恢复，generation=2，旧高水位 1542000，新段 raw_pts=129000，receiver_gap_ns=20131790630，16:00:23.385 再等待。

- 8487−起播前 246−静默尾包 2=8239，解封装边 4、门控边 5 均推入和取出 8239，零丢弃、零清空，无 ts_retired_pes 或 ts_demux_discard。与 H.264 第 37 项不同，旧段尾包未被同样隔离。
- 解码边 6 收发均 8233，DRM PRIME、RGA 各 8233，软件帧 0。差 6 与第 247 包 CRA 后四个先于首帧的 RASL 和另外两帧相符，后两帧尚无逐帧去向证据，不能只按 SPS 重排上限认定。边 7 推入 8233、取出 4116、丢弃 4117。668 次 4K30，分段 29.83、29.96 次提交/秒。
- 单核均峰 19.16%/34.59%，RSS 峰末 33216 KiB，图峰值 5829933 B，88212 次预留全部释放，压力失败与 workerErrors 为 0，stalledIntervals=8。CLI 与 ffprobe 均报 client 12 driver is not ready，CLI 参考 POC −11、−13、−16、−18 各两次。等待时核实身份后 kill -INT 206892，Cancelled: FFmpegNodeRuntime output channel closed，caller_stop 退出 0，Xorg 219838 恢复。无音频和 VLC，待目视。

### 2026-12-25 RKMPP 46 TS/UDP HEVC 2560×1440p60 x265 ABR 12000 kb/s → HDMI 4K30 无再编码，末包与末帧

按 [FFmpeg 收发与排空语义](https://ffmpeg.org/doxygen/trunk/group__lavc__encdec.html)，共享 VideoDecodeNode 在成功送包与验证输出帧时记录最近 PTS，区分普通送包与空包排空。复用节点线程、固定标量及 stop 摘要，不保留帧、不改变调度。61d349f8 核验原文件与传输包后同步 .229 /home/tang/MediaTranscode，在 out/build/rk-release 增量重建 media_transcode_realtime_video_cli（233550），进程映射 /home/tang/ffmpeg-rkmpp-92aec19-pps/lib/libavcodec.so.62.28.102。按要求未编译 Windows。

沿用 mt46g 全部制备、校验、发流、抓包、CLI、监控和复读命令，mt46g 替换为 mt46h，解析输出 pts[-3:] 改为 pts[-8:]。原片和派生哈希同 mt46e，Windows FFmpeg 943 帧退出 0。.174 拼接 265549，7544 包校验一致，发流 267753、270614 各 943、7544 帧，12534.6、12499.7 kb/s，均退出 0。.229 抓包 239967 退出 0，171397 包，内核丢弃 0。源端口 52067、47998，两段 TS 哈希同 mt46g，CC 与排序后 PTS 步长 1500 无异常。ffprobe 257755 退出 0，管道保持打开依次释放 941、7544 包，关闭才释放 11443500、11442000。

CLI 239968、采样 239969。16:06:11.352 开门，首包 PTS/DTS 504000/495000，首帧 504000。提交 345、边 7 丢 344 后 16:06:34.929 等待，16:06:42.959 恢复，receiver_gap_ns=20130819572，16:09:00.839 再等待。边 4、5 各收发 8239，解码器接受 8239，last_accepted_pts=14663774，last_received_pts=14662274，drain_requests=0。

- generation=2 偏移 3353774−129000=3224774。末包源 PTS 11439000，末帧源 PTS 11437500。按发送顺序末八包为 11431500、11440500、11437500、11434500、11436000、11439000、11443500、11442000。倒数第七包因重排先送达，不能只用末包减末帧计算差额。
- 8487−起播前 246−解封装尾包 2=8239。扣除首 CRA 的 4 个前导图像和已送入但显示时间晚于末帧的 11439000、11440500，得到 8233，与 DRM PRIME 解码、RGA 和边 6 数量一致。此为计数和时间戳核对，未强制排空，不推断驱动内部持有位置或停止后仍能恢复。软件帧 0，边 7 提交 4117、丢弃 4116。692 次 4K30，分段 29.95、29.97 次提交/秒。
- 单核均峰 18.53%/35.16%，RSS 峰末 32528 KiB，图峰值 5829933 B，87189 次预留全部释放，压力失败与 workerErrors 为 0，stalledIntervals=9。CLI 与 ffprobe 均报 client 12 driver is not ready，CLI 参考 POC −11、−13、−16、−18 各两次。等待后核实身份并 kill -INT 239968，Cancelled: FFmpegNodeRuntime output channel closed，caller_stop 退出 0，Xorg 254544 恢复。无音频及 VLC，仍待目视。

### 2026-12-25 RKMPP 58 HDMI IN 1080p60 → HDMI 4K30 + TS/UDP H.264 1080p60 CBR 12000 kb/s（网络失败）

```sh
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt58g-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt58g- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
runuser -u firefly -- env DISPLAY=:0 mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --no-audio /home/tang/Video_weapon_skin_shuishan.mp4
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --progress-timeout-ms 12000 --output udp://192.168.96.122:62020 --video-codec h264 --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
```

61d349f8，CLI 映射 ffmpeg-rkmpp-92aec19-pps/lib/libavcodec.so.62.28.102。VLC 14120 已绑定 62020。.174 runuser 303357、mpv 303361，16:13:23.831–41.010 自然结束，退出 0，缺 libvdpau_rockchip.so。.229 CLI 274201，采样 274202。V4L2 1920×1080p60，MPP CBR 11250000/12000000/12750000，60/1，GOP 120。

16:13:41.136 TS accepted-work admission check exceeds original deadline，unmaterialized_PES，canonical_sequence=973，random_access=1，encoded_bytes=749979，framed_bytes=750019，minimum_ts_bytes=766476，minimum_media_datagrams=583。即使无排队，(766476+583×28)×8/50000000=125.248 ms，超过 100 ms。produced_datagrams=19775，expired_unpublished_access_units=0。VLC 七张，181 与 541 水扇动作变化，901、1081 已显示桌面。两机时钟未标定，抽帧序号不能直接映射到编码序号。VLC PID 257 两次 CC 不连续（0x9/0x0、0x0/0x4），迟显 5 次 22–89 ms，orphaned video window 后 5 次 20565–20630 ms，SetThumbNailClip 0x800706F4，关闭退出 0。未抓包，不能定位 CC 异常。

网络失败后 16:13:45.926 → 16:14:01.984 显示提交 636 → 1117。128 次 4K30，采集 2247，序号跳变 0，显示边 10 推入 2246、取出 1124、丢弃 1122。编码 DRM PRIME 993，软件帧 0，编码包推弹 3917/3914。单核均峰 28.01%/68.82%，工作集初始/峰值 26853376/29220864 B，图峰值 18415015 B，9671 对预留释放，压力失败 0，workerErrors=1，errors=1，stalledIntervals=4。MPP client 12 driver is not ready、cleaning misc group。源结束后 HDMI IN 仍有桌面信号，核实身份后 kill -INT 274201，CaptureInputNode Cancelled: FFmpegNodeRuntime output channel closed，caller_stop 退出 0，Xorg 276623 恢复。无音频、未拔插。

### 2026-12-25 RKMPP 58 HDMI IN 1080p60 → HDMI 4K30 + TS/UDP H.264 1080p60 CBR 12000 kb/s，超限后恢复

.229 ffmpeg -h encoder=h264_rkmpp、hevc_rkmpp 与 $FF_HOME/src/libavcodec/rkmppenc.c:619–625 证实 super_frame_retry_bits 仅 VBR 可用，CBR 返回 EINVAL。参考 [GStreamer QoS](https://gstreamer.freedesktop.org/documentation/additional/design/qos.html)、[丢包后等待关键帧](https://gstreamer.freedesktop.org/documentation/rtp/rtph264depay.html) 和 [RFC 6184](https://www.rfc-editor.org/rfc/rfc6184.html)。6fd9caee 在共用 TS 发布前按完整窗口和峰值服务判定视频不可发送，FIFO 激活时才转入等待独立 IDR，尚未提交的时钟与游标按 RAII 取消。沿用原线程、队列、启动准入、字节上限、音频和已发布前缀规则。首次诊断与实际激活计数分开，后续 IDR 持续超限时无法保证恢复时间。两名独立审查者均通过 6fd9caee 源码审查；前序三项诊断在 dc62cd7e 双审通过。Windows 共用此逻辑，按要求未编译验证。

分支 6fd9caee 变更文件校验同步至 .229 /home/tang/MediaTranscode，out/build/rk-release 增量重建 media_transcode_realtime_video_cli（306882），运行映射 /home/tang/ffmpeg-rkmpp-92aec19-pps/lib/libavcodec.so.62.28.102。沿用上节三条命令，将 mt58g 换为 mt58h，mpv 自然结束后间隔 8 秒再执行一次。另在 CLI 前启动抓包，结束后按 PID 停止。下列 Python 仅在 .229 标准输入执行，首次误用已清理的 mt46h.pcap 报 FileNotFoundError，更正路径后执行。

<details><summary>抓包和 TS 复核命令</summary>

```sh
/usr/sbin/tcpdump -i eth0 -s 0 -w /tmp/mt58h.pcap 'udp and dst host 192.168.96.122 and dst port 62020'
python3 - <<'PY'
import struct,hashlib
f=open('/tmp/mt58h.pcap','rb')
assert f.read(4)==bytes.fromhex('d4c3b2a1')
f.read(20)
streams={}
while True:
 h=f.read(16)
 if not h:break
 s,u,n,w=struct.unpack('<IIII',h)
 a=f.read(n)
 assert n==w and a[12:14]==b'\x08\x00'
 i=14+4*(a[14]&15)
 src,dst,size=struct.unpack_from('!HHH',a,i)
 b=a[i+8:i+size]
 assert len(b)==size-8 and len(b)%188==0
 streams.setdefault(src,bytearray()).extend(b)
import re
for port,b in streams.items():
 cc=[]; units=[]
 for i in range(0,len(b),188):
  t=b[i:i+188]
  assert t[0]==71 and not t[1]&128
  if (t[1]&31)*256+t[2]!=257 or not t[3]&16:continue
  cc.append(t[3]&15)
  j=5+t[4] if t[3]&32 else 4
  if t[1]&64:
   assert t[j:j+3]==b'\0\0\1' and t[j+7]&128
   a,c,d,e,g=t[j+9:j+14]
   pts=((a&14)<<29)+(c<<22)+((d&254)<<14)+(e<<7)+(g>>1)
   units.append((pts,bytearray()))
   j+=9+t[j+8]
  units[-1][1].extend(t[j:])
 print(port,len(cc),len(units),sum((x+1)%16!=y for x,y in zip(cc,cc[1:])))
 for i,(pts,data) in enumerate(units):
  diff=pts-units[i-1][0] if i else 0
  if diff!=1500:print(i+1,pts,diff,[v[0]&31 for v in re.findall(b'\0\0\1(.)',data,re.S)][:12])
PY
```

</details>

VLC 35580 绑定 62020，.174 runuser/mpv 348296/348300、350958/350964，两次均退出 0，缺 libvdpau_rockchip.so。.229 抓包 310657、CLI 311475、采样 311476。16:22:33.277 序号 961 随机访问帧 667528 B，TS 至少 682252 B、519 报、111.48544 ms，原限 50 Mbps/100 ms。3456 个访问单元中超大 14、缺参考 1522、时钟过期 0。剩余 1920 与发送端抓包 PID 257 的 1920 个 PES 一致，233401 个载荷包 CC 无跳变。抓包 36028 报退出 0，内核丢弃 0，sender would_block、expired_unsubmitted_datagrams 均 0。第 961 个已发 PES 的 PTS 跳 901500（相对正常步长多 10 秒），NAL 7/8/5，其余均步进 1500。末尾未再恢复的视频不能算作已交付。

VLC 13 张抽样，181 为水扇，901 为桌面，1261、1621、1801 恢复不同动作。迟显 5 次 19–86 ms、5 次 9024–9041 ms、1 次 9 ms，orphaned video window 后 5 次 12748–12814 ms，SetThumbNailClip 0x800706F4，关窗退出 0。接收端迟显仍待查。

采集 3525 帧序号连续，199 次 4K30，显示提交 1729，编码 DRM PRIME 3456、软件帧 0，编码包推弹各 13828，单核均峰 38.05%/75.56%，工作集初始/峰值 27127808/33886208 B，图峰值 19783100 B，16859 对预留释放，压力失败、errors、stalledIntervals 均 0。MPP client 12 driver is not ready、cleaning misc group。两次停源后 HDMI IN 仍有信号，核实身份后 kill -INT 311475，caller_stop 退出 0，Xorg 315558 恢复。无音频，未目视拔插。

### 2026-12-25 RKMPP 59 HDMI IN 1080p60 → HDMI 4K30 + TS/UDP HEVC 1080p60 CBR 12000 kb/s，IDR 恢复及发送过期

沿用 6fd9caee 与 mt58h 全部命令，mt58h 替换为 mt59h，--video-codec h264 改为 --video-codec hevc，NAL 类型取 (v[0]>>1)&63。VLC 19020 绑定 62020。.174 runuser/mpv 372931/372935、375677/375687，均退出 0，缺 libvdpau_rockchip.so。.229 抓包 327756、CLI 328261、采样 328262，映射 ffmpeg-rkmpp-92aec19-pps/lib/libavcodec.so.62.28.102。

16:27:14.944 序号 734 随机访问帧 860524 B，TS 至少 879464 B、669 报、143.71136 ms，原限 50 Mbps/100 ms。2678 个访问单元中超大 10、缺参考 975、发布前时钟过期 0。发送端抓包源端口 37522，1693 个 PES，第 734 个已发 PES 的 PTS 跳 901500（多 10 秒），NAL 32/33/34/19，其他步长 1500。后续桌面仍有未交付视频。

复用产生 30877 报，提交与抓包均 30755，抓包退出 0、内核丢弃 0。发送器过期 122，reservation_infeasible_at_release=113，激活后无 WouldBlock 过期 8，scope_infeasible=1，video_loss_recovery_requests=1，逾期提交 0。序号 14619 最新启动 12474005060 ns，采样 12474066847 ns。发送侧第 723 个视频 PES 处 CC 期望 10 实际 1，733 后 PAT/PMT 期望 10 实际 11，均与 VLC 一致，发生在恢复 IDR 前。复核沿用 mt59h 解析命令，在 import re 起替换为以下 Python。

```python
for b in streams.values():
 last={}; n=0
 for i in range(0,len(b),188):
  t=b[i:i+188]; pid=(t[1]&31)*256+t[2]
  if not t[3]&16:continue
  if pid==257 and t[1]&64:n+=1
  cc=t[3]&15
  if pid in last and (last[pid]+1)%16!=cc:print(pid,n,(last[pid]+1)%16,cc, i//188)
  last[pid]=cc
```

VLC 11 张抽帧，181 水扇、721 桌面，1081、1441、1621 水扇动作变化。初期迟显 5 次 12–79 ms，恢复附近 5 次 9299–9301 ms，orphaned video window 后 5 次 9700–9741 ms，SetThumbNailClip 0x800706F4，退出 0。采集 2746 帧序号连续，156 次 4K30，显示提交 1336，编码 DRM PRIME 2678、软件帧 0，编码包推弹各 10716。单核均峰 39.09%/59.26%，工作集初始/峰值 27234304/33345536 B，图峰值 19213652 B，11835 对预留释放，压力失败、errors、stalledIntervals 均 0。MPP client 12 driver is not ready、cleaning misc group。源结束后核实身份并 kill -INT 328261，Cancelled: FFmpegNodeRuntime output channel closed，caller_stop 退出 0，Xorg 331322 恢复。纯视频，未拔插，发送过期未解决。

### 2026-12-25 RKMPP 60 HDMI IN 1080p60 → HDMI 4K30 + TS/RTP H.264 1080p60 CBR 12000 kb/s，超限后恢复

6fd9caee，沿用 mt58h 播放两次、采样和抓包流程，mt58h 替换为 mt60h，VLC 与 CLI 命令如下。复用 mt58h Python，路径同步替换，streams 初始化后增加 seq=[]，UDP 提取后将原载荷断言替换为下列检查，按模 65536 核对相邻序号。

```sh
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt60h-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt60h- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62020
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host 192.168.96.122 --rtp-port 62020 --sdp /tmp/mt60h.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2
```
```python
 assert len(b)==size-8 and b[0]==128 and b[1]&127==33
 seq.append(int.from_bytes(b[2:4],'big'))
 b=b[12:]
 assert len(b)%188==0
 streams.setdefault(src,bytearray()).extend(b)
print('rtp',len(seq),sum((y-x)%65536!=1 for x,y in zip(seq,seq[1:])),sum((y-x-1)%65536 for x,y in zip(seq,seq[1:])))
```

VLC 30504 绑定 62020，.174 runuser/mpv 394045/394049、396861/396868 均退出 0，缺 libvdpau_rockchip.so。.229 抓包 341467、CLI 341988、采样 341989，映射 ffmpeg-rkmpp-92aec19-pps/lib/libavcodec.so.62.28.102。16:31:13.911 序号 961 随机访问帧 803002 B，TS 至少 820620 B、624 报、135.2928 ms，原限 50 Mbps/100 ms。3321 个访问单元，超大 11、缺参考 1270、发布前时钟过期 0。余 2040 与捕获 PES 一致。源端口 37213，产生及抓包各 37819 报，内核丢弃 0，抓包退出 0，RTP 序号和 PID 257 CC 无跳变，sender would_block、过期均 0。第 961 个已发 PES 的 PTS 跳 721500（多 8 秒），NAL 7/8/5，其余步长 1500。末段桌面仍有未交付帧。

VLC 13 张，181、1081、1621 水扇动作不同。迟显 5 次 11–78 ms，恢复附近 5 次 7032–7113 ms，orphaned video window、SetThumbNailClip 0x800706F4，退出 0。采集 3390 帧序号连续，192 次 4K30，显示提交 1660，编码 DRM PRIME 3321、软件帧 0，编码包推弹各 13288，单核均峰 39.03%/79.56%，工作集初始/峰值 27709440/34267136 B，图峰值 19129749 B，13256 对预留释放，压力失败、errors、stalledIntervals 均 0。MPP client 12 driver is not ready、cleaning misc group。停源后核实身份并 kill -INT 341988，Cancelled: FFmpegNodeRuntime output channel closed，caller_stop 退出 0，Xorg 346034 恢复。纯视频，未拔插。

### 2026-12-25 RKMPP 61 HDMI IN 1080p60 → HDMI 4K30 + TS/RTP HEVC 1080p60 CBR 12000 kb/s，IDR 恢复及过期

6fd9caee，沿用 mt60h 全部命令，mt60h 替换为 mt61h，--video-codec h264 改为 --video-codec hevc，NAL 类型取 (v[0]>>1)&63。VLC 36048 绑定 62020，.174 runuser/mpv 409290/409294、412338/412342 均退出 0，缺 libvdpau_rockchip.so。.229 抓包 351804、CLI 352315、采样 352316，映射 ffmpeg-rkmpp-92aec19-pps/lib/libavcodec.so.62.28.102。

16:34:03.148 序号 961 随机访问帧 740018 B，TS 至少 756324 B、575 报、124.69184 ms，原限 50 Mbps/100 ms。3023 个访问单元中超大 10、缺参考 1081、发布前时钟过期 0。余 1932 与 PES 起点数量一致，不证明每包完整。第 961 个已发 PES 的 PTS 跳 721500（多 8 秒），NAL 32/33/34/19，其余步长 1500。源端口 51852，复用产生 35506 报，媒体提交及抓包各 35155、另有端点 2 提交 14。抓包退出 0，内核丢弃 0，视频 CC 跳变 2 次。RTP 43694→43778、43787→44056 各缺 83、268，分别在第 1921、1922 个视频 PES 起点之后。发送器过期 351，释放时不可行 261、批次激活前 76、激活后无 WouldBlock 13、仲裁前 1。另有 submitted_after_deadline=1，video_loss_recovery_requests=1。补充解析首次计数变量与包长重名，位置作废，以下为修正后命令。

```sh
python3 - <<'PY'
import struct,hashlib
f=open('/tmp/mt61h.pcap','rb')
assert f.read(4)==bytes.fromhex('d4c3b2a1')
f.read(20)
streams={}; seq=[]; count=0
while True:
 h=f.read(16)
 if not h:break
 s,u,n,w=struct.unpack('<IIII',h)
 a=f.read(n)
 assert n==w and a[12:14]==b'\x08\x00'
 i=14+4*(a[14]&15)
 src,dst,size=struct.unpack_from('!HHH',a,i)
 b=a[i+8:i+size]
 assert len(b)==size-8 and b[0]==128 and b[1]&127==33
 seq.append(int.from_bytes(b[2:4],'big'))
 b=b[12:]
 assert len(b)%188==0
 if len(seq)>1 and (seq[-1]-seq[-2])%65536!=1:print('gap',seq[-2:],(seq[-1]-seq[-2]-1)%65536,'after PES start',count)
 for j in range(0,len(b),188):
  if b[j+1]&64 and (b[j+1]&31)*256+b[j+2]==257:count+=1
print('rtp',len(seq),sum((y-x)%65536!=1 for x,y in zip(seq,seq[1:])),sum((y-x-1)%65536 for x,y in zip(seq,seq[1:])))
PY
```

VLC 16 张抽样，181 水扇，1081 明显花屏和桌面残影，1441、1621 恢复运动画面。两次 CloseMainWindow 返回 False，核实 36048 身份后 Stop-Process，退出 −1，日志止于 D3D11VA 枚举，不能据此认定接收端零丢包。未建立抽帧与发送时刻映射，不能将花屏直接归因于上述缺口。

采集 3092 帧序号连续，175 次 4K30，显示提交 1509，编码 DRM PRIME 3024、软件帧 0，编码包推弹各 12097，单核均峰 39.20%/63.49%，工作集初始/峰值 27656192/34172928 B，图峰值 19266336 B，12106 对预留释放，压力失败、errors、stalledIntervals 均 0。MPP client 12 driver is not ready、cleaning misc group。停源后核实身份并 kill -INT 352315，Cancelled: FFmpegNodeRuntime output channel closed，caller_stop 退出 0，Xorg 355858 恢复。纯视频，未拔插，发送过期、迟交及花屏待查。

### 2026-12-25 RKMPP 61 HDMI IN 1080p60 → HDMI 4K30 + TS/RTP HEVC 1080p60 CBR 12000 kb/s，采集 EINVAL 中止

为区别第 59、61 项首批与后续批次发送窗口不足，121fe9e1 在共享 mux 线程按 [GStreamer QoS](https://gstreamer.freedesktop.org/documentation/additional/design/qos.html) 的主时钟比较、[Linux 事件触发快照](https://docs.kernel.org/trace/events.html) 的有界观测做法，State 级别各保留首次一例。成功准备批次后用规划前的主时钟及剩余 TS 字节，按峰值逐包向上取整，比较原始截止时间。未含排队、控制报文和系统开销，字段缺失不证明实际发送一定可行。无新线程、队列或载荷持有，不改变背压、丢弃及截止策略。独立审查 A/B 对 121fe9e1 均 PASS，Windows 未编译。

2026-12-25 从本地功能分支 121fe9e1 校验 4 个原文件、传输包 SHA-256 后同步到 .229 /home/tang/MediaTranscode，使用 mtenv on 和 ffenv on，前缀 /home/tang/ffmpeg-rkmpp-92aec19-pps，构建 PID 391065 在 out/build/rk-release 重编并生成同目录 media_transcode_realtime_video_cli，退出 0。实测加载该前缀 libavcodec.so.62.28.102。

沿用 mt61h 收发、采集、监控和解析命令，mt61h 替换为 mt61j。VLC 5772 绑定 62020，.174 runuser/mpv 464948/464952、467619/467623 均退出 0，缺 libvdpau_rockchip.so。.229 抓包 396163、CLI 396665、监控 396666。16:45:13.412 第二段尚未播完，CaptureInputNode 先报 IoFailure: HDMI VIDIOC_QUERY_DV_TIMINGS (native=22)，后续 Input channel aborted: 16，CLI 自行退出 1，未发停止信号。16:46:03 执行 /usr/bin/v4l2-ctl -d /dev/video11 --query-dv-timings --get-dv-timings --get-fmt-video，检测与配置均为 1920×1080p60、148500000 Hz，BGR3。journalctl -k --since "2026-12-25 16:45:10" --until "2026-12-25 16:45:27" 见接收器停流，无失锁证据。LightDM 与 Xorg 399863 已恢复。

采集 1740 帧序号连续，显示提交 871，102 次 4K30，编码输入 drm_prime=1、software_frame=0，编码包推弹各 6932，单核均峰 40.99%/68.82%，工作集初始/峰值 27934720/34062336 B，图峰值 21402402 B，预留释放各 7593，压力失败与 stalledIntervals 为 0，workerErrors 与 errors 各 4。MPP client 12 driver is not ready、cleaning misc group。纯视频无 A/V 漂移，未拔插。

1733 个访问单元，序号 961 是 690430 B 随机访问帧，至少 537 报、116327040 ns，原限 50 Mbps/100 ms。超大 5、缺参考 475、发布前过期 0。复用、媒体提交、抓包均 23080，另有 RTCP 8，内核丢弃 0，抓包退出 0。源端口 39783，RTP 和视频 CC 均连续，1253 个 PES，序号 961 的 PTS 跳 721500，NAL 32/33/34/19，其余步长 1500。发送过期、迟交、WouldBlock 均 0，未捕获两类预算不足。VLC 9 张抽帧，181 水扇，901 桌面，1081 花屏，1261、1441 恢复。迟到 14 次，含 7102–7151 ms 五次，More than 11 late frames, dropping frame，orphaned video window、SetThumbNailClip 0x800706F4，退出 0。此次花屏未伴随发送端序号缺口，尚无接收端逐包证据。

停流后在上述解析命令的 PY 结束行前追加以下内容。读取进程 406445，ffmpeg 406545、407645 退出 0，均有 MPP client 12 提示。完整解码 1253 帧与恢复 IDR 独立解码 293 帧的相同区段逐帧一致，恢复段有 293 种哈希，首帧 c168ef00ff4564a25334b47521aef446。仅证明捕获码流恢复段可独立解码。

```python
import subprocess,os
print('reader',os.getpid(),flush=True)
def decode(start):
 cmd='ffmpeg -nostdin -v error -xerror -err_detect explode -f hevc -i pipe:0 -map 0:v -fps_mode passthrough -f framemd5 -'.split()
 p=subprocess.Popen(cmd,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
 print('decoder',p.pid,flush=True)
 out,err=p.communicate(b''.join(data for _,data in units[start:]))
 digests=[t.split(b',')[-1].strip() for t in out.splitlines() if t and not t.startswith(b'#')]
 print('decode',start+1,p.returncode,len(digests),err[:380],flush=True)
 assert p.returncode==0 and len(digests)==len(units)-start
 return digests
whole=decode(0)
post=decode(960)
print('equal',whole[960:]==post,'first',post[0],'unique',len(set(post)),flush=True)
```

### 2026-12-25 RK HDMI IN 1080p60 同句柄时序采样（无采集）

.229 运行内核 5.10.110-g1cf46ce40714-dirty，按本机 linux/videodev2.h 与 v4l2-controls.h 取得 ioctl 编号、布局和控制 ID。/usr/bin/v4l2-ctl -d /dev/video11 -C power_present 返回 1。桌面运行、无 STREAMON，以下内联 Python PID 417120 用时 14.317 秒，基准为 1920×1080p60、148500000 Hz，后续 1800 次均与基准相同，无事件、电源仍为 1。未复现 EINVAL，不据此认定采集时稳定。进程退出后 fuser /dev/video11 返回 1，无设备占用或文件残留。无 CLI、编码和 A/V 指标。

```bash
/usr/bin/python3 - <<'PY'
import fcntl,os,select,struct,time,collections
fd=os.open('/dev/video11',os.O_RDWR|os.O_NONBLOCK|os.O_CLOEXEC)
def cmd(d,n,s):
 return d<<30 | s<<16 | ord('V')<<8 | n
fcntl.ioctl(fd,cmd(1,90,32),struct.pack('=8I',5,0,0,0,0,0,0,0))
poll=select.poll()
poll.register(fd,select.POLLPRI)
def power():
 return struct.unpack('=Ii',fcntl.ioctl(fd,cmd(3,27,8),struct.pack('=Ii',0xa00964,0)))[1]
def query():
 b=fcntl.ioctl(fd,cmd(2,99,132),bytes(132))
 return struct.unpack_from('=5IQ6I',b)
base=query()
print('timing reader',os.getpid(),power(),base,flush=True)
n=collections.Counter()
start=time.monotonic()
for i in range(1800):
 if poll.poll(0): print('event',i);break
 before=time.monotonic_ns()
 try:
  row=query()
  if row!=base:
   print('changed',i,row,flush=True)
   break
  n['ok']+=1
 except OSError as e:
  n[e.errno]+=1
  end=time.monotonic_ns()
  pre=power(),poll.poll(0)
  try: second=query()
  except OSError as e2: second=e2.errno
  n['reconfirmed']+=int(second==base)
  if sum(n[k] for k in n if type(k)==int)<=4: print(i,e.errno,(end-before)//1000,pre,second,power(),poll.poll(0),(time.monotonic_ns()-end)//1000,flush=True)
print(n,'elapsed',time.monotonic()-start, 'power',power(),'events',poll.poll(0))
os.close(fd)
PY
```

### 2026-12-25 RKMPP 59 HDMI IN 1080p60 → HDMI 4K30 + TS/UDP HEVC 1080p60 CBR 12000 kb/s，采集并发查询诊断

121fe9e1，沿用 mt59h 全部命令，标识改 mt59k，CLI 启动后 3 秒另用上节 /usr/bin/python3 同句柄命令查询 1800 次（独立于采集 fd）。VLC 38216 绑定 62020。.174 runuser/mpv 503724/503728、506355/506365 均退出 0，缺 libvdpau_rockchip.so。首播 16:52:19.110 开始，CLI 16:52:33.639 才启动，仅覆盖第一段尾部和第二段。.229 抓包 430065、CLI 431192、监控 431193、查询 431256，运行库 ffmpeg-rkmpp-92aec19-pps/lib/libavcodec.so.62.28.102。查询 14.388 秒，电源为 1，无事件，1800 次全部相同，无 EINVAL。查询可能干扰驱动，不计验收。

以原限 50 Mbps/100 ms，时间均为主时钟 ns。序号 121 原截止 2460832021，首批观测 2351009511、放行 2360832021，547456 B 至少 89456640。四批后观测 2392059521，剩余 429016 B 至少 70103040，大于可用 68772500。先前批次发布至提交合计 39707451（含等待放行）、提交至恢复合计 354380。首个激活后过期报 2256 采样 2460666569 晚于最迟启动 2460616981。序号 122 首批观测 2465783346、放行 2444165396、截止 2477498687，456276 B 至少 74558720，实际只剩 11715341。两份快照 incomplete=0。序号 133 原始 1007414 B，最少 783 报、168225920 ns，超出整个窗口。

共 1961 个访问单元，超大 10、缺参考 979、发布前时钟过期 0。18300 报产生，17854 提交与抓取，内核丢弃 0，抓包退出 0。发送过期 446，释放时已不可行 308、激活前 122、激活后无 WouldBlock 15、scope_infeasible 1，另有迟交 1，恢复请求 1。源端口 39392，972 个 PES，视频 CC 在第 122、123 起点分别期望 14/15 实得 2/13，132 后 PAT、PMT 期望 6 实得 7，与 VLC 一致。PTS 第 133 跳 952500，NAL 32/33/34/19，其他步长 1500×902、3000×67、1502×1。复用 mt59h 解析，从 for i,(pts,data) 起换为下文。

```python
 from collections import Counter
 changes=[(i+1,pts-units[i-1][0],[(v[0]>>1)&63 for v in re.findall(b'\0\0\1(.)',data,re.S)][:12]) for i,(pts,data) in enumerate(units) if i]
 print(Counter(t[1] for t in changes),max(changes,key=lambda t:t[1]))
```

另一次解析沿用同命令，将 streams={} 换为 times={};count=0;selected=(120,121,122,123,133)，自 streams.setdefault 起替换如下。每报按最后一个 TS 包识别 PID，第 121 个 PES 抓到 292 个视频报，首末间隔 99681 µs，相邻间隔最小/中位索引/P95 索引/最大 245/301/370/3861 µs，122 仅 27 报。仅为发送端抓包间隔，不等于单次系统调用耗时。

```python
 for j in range(0,len(b),188):
  t=b[j:j+188];pid=(t[1]&31)*256+t[2]
  if pid==257 and t[3]&16 and t[1]&64:count+=1
 if pid==257 and t[3]&16 and count in selected: times.setdefault(count,[]).append(s*1000000+u)
for p,a in times.items():
 gaps=sorted(y-x for x,y in zip(a,a[1:]))
 if gaps:print(p,len(a),a[-1]-a[0],gaps[0],gaps[len(gaps)//2],gaps[len(gaps)*95//100],gaps[-1])
```

VLC 7 张抽帧，首图水扇，181 桌面，361、901 运动有变化，1081 桌面，迟显含 9868–9885 ms，orphaned video window，SetThumbNailClip 0x800706F4，退出 0。采集 2029 帧序号连续，128 次 4K30，显示提交 1088，编码 DRM PRIME 1961、软件帧 0，编码包推弹各 7848，单核均峰 33.99%/69.19%，工作集初始/峰值 27090944/32694272 B，图峰值 18660689 B，8623 对预留释放，压力失败、errors、stalledIntervals 均 0。MPP client 12 driver is not ready、cleaning misc group。源结束后核实身份并 kill -INT 431192，caller_stop 退出 0，Xorg 433603 恢复。纯视频无 A/V 漂移，未拔插。

### 2026-12-28 RKMPP 59 HDMI IN 1080p60 → HDMI 离线等待 + TS/UDP HEVC 1080p60 CBR 12000 kb/s

第 59 项曾有一帧轮到首发时只剩 11.715 ms，最少需要 74.559 ms。3eafc2ea 在原共享 planner 维护让行之后，以实际视频 PES 的完整 TS 字节、逐报头开销和部署峰值，比较原截止时间减去观测与放行的较晚者。只在首批尚未发布且严格超限时按整帧取消，等待独立 IDR。保留已发前缀、音轨和已推进的维护时钟。参见 [GStreamer QoS](https://gstreamer.freedesktop.org/documentation/additional/design/qos.html)、[RFC 2212](https://www.rfc-editor.org/rfc/rfc2212.html) 与 [SRT 发送端过期清理](https://github.com/Haivision/srt/blob/master/srtcore/buffer_snd.cpp)。不将排队预测当作必定过期，不扩大队列或发送期限。

初审 A 通过、B 发现丢帧后可能掩盖音频回执。c070ff40 参照 [FFmpeg 分轨唤醒](https://github.com/FFmpeg/FFmpeg/blob/master/fftools/thread_queue.c) 和 [GStreamer 队列通知](https://github.com/GStreamer/gstreamer/blob/main/subprojects/gstreamer/plugins/elements/gstqueue.c)，在原 mux 线程明确报告单次完成，零包保持不变。下一轮取回执或进入可唤醒的 WouldBlock 等待。A、B 对 c070ff40（含 121fe9e1 与 3eafc2ea）复审均 PASS。本轮无双轨并发证据，Windows 同路径未编译。

2026-12-25 从本地功能分支 3eafc2ea 同步至 .229 /home/tang/MediaTranscode，PID 455409 在第 26/29 步中断，未完成链接。2026-12-28 校验 10 个文件一致后 PID 1632472 续编退出 0，再同步并核验 c070ff40 的 3 个文件，PID 1643549 重编退出 0。均复用 out/build/rk-release，产物为同目录 media_transcode_realtime_video_cli，mtenv on、ffenv on，基础库 /home/tang/ffmpeg-rkmpp-92aec19-pps，进程映射该前缀 libavcodec.so.62.28.102。media_transcode_hdmi_devices 查到 HDMI-A-1、HDMI-A-2 均断开，LightDM 保持运行。/usr/bin/v4l2-ctl -d /dev/video11 -C power_present --query-dv-timings 显示 1080p60、148500000 Hz。

<details><summary>mt59m 原命令和离线抓包解析</summary>

```sh
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt59m-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt59m- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
/usr/sbin/tcpdump -i eth0 -s 0 -w /tmp/mt59m.pcap 'udp and dst host 192.168.96.122 and dst port 62020' </dev/null 2>/tmp/mt59m.cap & tp=$!; echo CAP=$tp; sleep .3; head -2 /tmp/mt59m.cap; date -u +%s.%N
t=1798422789; d=$((t-$(date +%s))); if [ "$d" -gt 0 ]; then sleep $d; fi; for i in 1 2; do if [ "$i" = 2 ]; then sleep 8; fi; date +%T.%N; runuser -u firefly -- env DISPLAY=:0 mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --no-audio /home/tang/Video_weapon_skin_shuishan.mp4 >/tmp/mt59m.$i 2>&1 & sp=$!; sleep .4; echo RUN=$sp; pgrep -P $sp -a; wait $sp; echo RC=$?; date +%T.%N; tail -c 140 /tmp/mt59m.$i; done
t=1798422791; d=$((t-$(date +%s))); if [ "$d" -gt 0 ]; then sleep $d; fi; date +%T.%N; /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --progress-timeout-ms 12000 --output udp://192.168.96.122:62020 --video-codec hevc --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null >/tmp/mt59m.cli 2>&1 & cp=$!; (while ps -p $cp -o pid=,pcpu=,rss=;do grep "Display mode:" /sys/kernel/debug/dri/0/summary >>/tmp/mt59m.mode; sleep .25;done) >/tmp/mt59m.stats & mon=$!; echo CLI=$cp MON=$mon; sleep 3; grep completed_commits /tmp/mt59m.cli|tail -1; tail -1 /tmp/mt59m.stats; grep libavcodec /proc/$cp/maps|head -1; tail -2 /tmp/mt59m.cli|cut -c1-178
if [ "$(readlink /proc/$cp/exe)" = /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli ]; then kill -INT $cp; fi; wait $cp; echo EXIT=$?; if [ "$(readlink /proc/$tp/exe)" = /usr/sbin/tcpdump ]; then kill -INT $tp; wait $tp; echo CAP=$?; fi; wait $mon; ps -p $cp,$mon,$tp -o pid,comm; tail -3 /tmp/mt59m.cap; systemctl is-active lightdm; fuser /dev/video11; echo fuser=$?
grep 'final runtime report' /tmp/mt59m.cli|tr ' ' '\n' |grep -E 'SingleCore|stalledIntervals|workerErrors|errors=|graphPayload|encodedPackets|WorkingSet'; grep 'mpegts_emission stage=final' /tmp/mt59m.cli|tr ' ' '\n' |grep -E 'access_units|exit_reason|produced_datagrams|first_video|trace_incomplete'; grep -E 'driver is not ready|cleaning misc|end_reason|zero_copy_summary|sequence_discontinuities|runtime failed|worker.failed node=' /tmp/mt59m.cli|tail -8|cut -c1-175; uniq -c /tmp/mt59m.mode; grep completed_commits /tmp/mt59m.cli|tail -1; grep 'scheduled_datagram_sender stage=finished' /tmp/mt59m.cli|tail -1|tr ' ' '\n'|grep -E 'committed_datagrams|would_block=|video_loss_recovery|deadline_misses|expired_unsubmitted|reservation_inf|reservation_exp|submitted_after_deadline|scope_infeasible'; ls /tmp/mt59m*
python3 - <<'PY'
import os,struct,collections,re
print('reader',os.getpid())
f=open('/tmp/mt59m.pcap','rb')
assert f.read(4)==bytes.fromhex('d4c3b2a1')
f.read(20)
rtp=False
hevc=True
ports=set();seq=[];dgrams=0;last={};errors=[];units=[];pcr=[];times=[]
while True:
 h=f.read(16)
 if not h:break
 s,u,n,w=struct.unpack('<IIII',h)
 a=f.read(n)
 assert n==w and a[12:14]==b'\x08\x00'
 i=14+4*(a[14]&15)
 src,dst,size=struct.unpack_from('!HHH',a,i)
 ports.add(src)
 b=a[i+8:i+size]
 assert len(b)==size-8
 if rtp:
  assert b[0]==128 and b[1]&127==33
  seq.append(int.from_bytes(b[2:4],'big'))
  b=b[12:]
 assert len(b) and len(b)%188==0
 dgrams+=1
 ts=s*1000000+u
 for j in range(0,len(b),188):
  t=b[j:j+188]
  assert t[0]==71 and not t[1]&128
  pid=(t[1]&31)*256+t[2]
  if t[3]&32 and t[4]>=7 and t[5]&16:pcr.append((ts,int.from_bytes(t[6:11],'big')>>7))
  if not t[3]&16:continue
  if pid in last and (last[pid]+1)%16!=t[3]&15:errors.append((pid,len(units),dgrams))
  last[pid]=t[3]&15
  if pid!=257:continue
  off=5+t[4] if t[3]&32 else 4
  if t[1]&64:
   assert t[off:off+3]==b'\0\0\1' and t[off+7]&128
   a1,c,d,e,g=t[off+9:off+14]
   pts=((a1&14)<<29)+(c<<22)+((d&254)<<14)+(e<<7)+(g>>1)
   units.append((pts,bytearray()));times.append(ts)
   off+=9+t[off+8]
  units[-1][1].extend(t[off:])
print('wire',ports,dgrams,len(units),'cc',len(errors),errors[:6])
print('rtp',len(seq),sum((y-x)%65536!=1 for x,y in zip(seq,seq[1:])),sum((y-x-1)%65536 for x,y in zip(seq,seq[1:])))
steps=[(y[0]-x[0])%(1<<33) for x,y in zip(units,units[1:])]
print('pts',collections.Counter(steps).most_common(8))
print('pcr',len(pcr),max([0]+[b[0]-a[0] for a,b in zip(pcr,pcr[1:])]),max([0]+[(b[1]-a[1])%(1<<33) for a,b in zip(pcr,pcr[1:])]))
for i in sorted(range(1,len(units)),key=lambda i:steps[i-1],reverse=True)[:4]:
 if steps[i-1]>1500:print('jump',i+1,steps[i-1],times[i]-times[i-1],[(v[0]>>1)&63 if hevc else v[0]&31 for v in re.findall(b'\0\0\1(.)',units[i][1],re.S)][:12])
PY
```

</details>

VLC 29456 绑定 62020，.174 runuser/mpv 4023312/4023318、4025988/4025992 均自然退出 0，缺 libvdpau_rockchip.so。.229 抓包 1647606、CLI 1648136、监控 1648137、解析 1654028。进程 fd 17 绑定 HDMI-A-2，waiting_device=1、提交 0，skipped_waiting 159→896→1935→3064。HDMI IN 采集 3139 帧，序号连续，编码 DRM PRIME 3070、软件帧 0。首个超大帧 841，最低 106909440 ns。共超大 10、缺参考 1258、剩余窗口不足 1、发布前时钟过期 0。序号 2282 的 298168 B 需至少 48723840 ns，首次观察 38483635741 ns、截止 38505010896 ns，零前缀即取消。

产生、提交、抓包均 32831，内核丢弃 0，抓包退出 0。源端口 50918，1801 个视频 PES，TS 各载荷 PID 连续计数无跳变，615 个 PCR，最大到包间隔 95589 µs、PCR 步长最大 7500（90 kHz）。第 841 个 PES 对比前一个 PTS 跳 721500，首包间隔 8016653 µs，NAL 32/33/34/19。其余 1799 步为 1500。过期、迟交、WouldBlock 和发送器恢复请求均 0。VLC 11 张抽帧，1/361 运动，721 桌面，901 花屏，1081/1441/1621 运动，1801 桌面。53 条 More than 11 late frames 告警、迟显含 7089–7104 ms，关闭时 orphaned video window、SetThumbNailClip 0x800706F4，退出 0。不能据此证明全程可播。

编码包推弹各 12284，单核均峰 33.15%/55.61%，工作集初始/峰值 26488832/32862208 B，图峰值 13045843 B，15914 对预留释放，压力失败、errors、stalledIntervals 均 0。MPP client 12 driver is not ready、cleaning misc group。源停后保留桌面信号，核实身份后 kill -INT 1648136，caller_stop 退出 0，fuser /dev/video11 返回 1。纯视频无 A/V 漂移。缺实际显示与物理拔插，未通过整项验收。

### 2026-12-28 RKMPP 61 HDMI IN 1080p60 → HDMI 离线等待 + TS/RTP HEVC 1080p60 CBR 12000 kb/s

沿用 c070ff40 和第 59 项的库，进程映射确认 libavcodec.so.62.28.102。HDMI-A-1、A-2 均断开，LightDM 保持 active。VLC 16192 绑定 62020，第一轮接收抓包在发流前到时（会话 7175，未留 PID，0 包，退出 0），重开 24344 后发流。.174 runuser/mpv 4057641/4057652、4060461/4060465 均自然结束 0，仍有 libvdpau_rockchip.so 缺失提示。.229 tcpdump 1670557，CLI 1671084，监控 1671085。fd 17 持有 HDMI-A-2，提交 0，skipped_waiting 158→1031→1678→3034，未测试接屏与拔插。

采集 3096 帧序号连续，编码 DRM PRIME 3027、软件帧 0。第 841 帧 739879 B 至少需 124661760 ns，超过原 100 ms。超大 11、缺参考 1096、首批剩余时间不足 0、发布前过期 0。发出媒体 35454、控制 14，过期、迟交、WouldBlock 和发送器恢复请求均 0。板端抓到 35454（过滤器收到 35463、内核丢弃 0），网卡收到 35454、丢弃 0，抓包均退出 0。源端口 58600，SSRC 0x4CD7CA6F，RTP 序号和各载荷 PID 连续计数无跳变，接收间隔最大 83.503 ms。两侧按序 44121160 B UDP 载荷的逐包小写十六进制加 CRLF，SHA256 均为 4fcb67db0383615d1a28ba4d52b1f6a8c84a1027e333c6c1231cac1038248620。tshark 额外尾行 No matching RTP/H.264 payload dumped. 已单独核对，未计入 35454 行。网卡到达不证明 VLC 零丢弃。

1920 个视频 PES，1918 步为 1500，第 841 个相对前一个 PTS 跳 721500，首包间隔 8016683 µs，NAL 32/33/34/19。607 个 PCR，最大到包间隔 87525 µs、时钟步长最大 7500（90 kHz）。VLC 12 张取样，首段运动、901 桌面、1081 叠化、1261–1801 运动、1981 桌面。10 条迟显（含 7101–7147 ms）、More than 11 late frames, dropping frame，关闭时 orphaned video window、SetThumbNailClip 0x800706F4，退出 0。时间空档和迟显仍在，未通过整项验收。

离线解出完整 1920 帧和源片 943 帧，均退出 0。VLC 181/721/1081/1261/1441/1621 的 96×54 灰度最近帧在抓包为 173/713/985/1165/1345/1525，在水扇原片为 375/915/171/352/532/713。1081 到两者的灰度均方根误差为 1.63、3.63。另取原片第 171 帧目视确认相同叠化，不能据此张认定花屏。901 桌面与原片误差 46.1，静态桌面不能唯一定位帧号。此对照不追溯其他轮次。

单核均峰 34.43%/57.78%，初始/峰值工作集 27385856/33718272 B，图峰值 15549788 B，12362 对预留释放，编码包推弹各 12112，压力失败、errors、stalledIntervals 均 0。纯视频无 A/V 漂移。MPP client 12 driver is not ready、cleaning misc group。源停后仍有桌面信号，核实后 kill -INT 1671084，CaptureInputNode 报 Cancelled: FFmpegNodeRuntime output channel closed，caller_stop 退出 0，fuser /dev/video11 返回 1。

<details><summary>mt61m 实际命令与离线对照</summary>

```sh
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt61m-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mt61m- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62020
D:/Wireshark/dumpcap.exe -i 6 -f "udp and src host 192.168.130.229 and dst host 192.168.96.122 and dst port 62020" -a duration:100 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt61m-wire.pcapng -q
D:/Wireshark/dumpcap.exe -i 6 -f "udp and src host 192.168.130.229 and dst host 192.168.96.122 and dst port 62020" -a duration:100 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt61n-wire.pcapng -q
/usr/sbin/tcpdump -i eth0 -s 0 -w /tmp/mt61m.pcap 'udp and dst host 192.168.96.122 and dst port 62020' </dev/null 2>/tmp/mt61m.cap & tp=$!; echo CAP=$tp; sleep .3; head -2 /tmp/mt61m.cap; date -u +%s.%N
t=1798423184; d=$((t-$(date +%s))); if [ "$d" -gt 0 ]; then sleep $d; fi; for i in 1 2; do if [ "$i" = 2 ]; then sleep 8; fi; date +%T.%N; runuser -u firefly -- env DISPLAY=:0 mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --no-audio /home/tang/Video_weapon_skin_shuishan.mp4 >/tmp/mt61m.$i 2>&1 & sp=$!; sleep .4; echo RUN=$sp; pgrep -P $sp -a; wait $sp; echo RC=$?; date +%T.%N; tail -c 140 /tmp/mt61m.$i; done
t=1798423186; d=$((t-$(date +%s))); if [ "$d" -gt 0 ]; then sleep $d; fi; date +%T.%N; /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host 192.168.96.122 --rtp-port 62020 --sdp /tmp/mt61m.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null >/tmp/mt61m.cli 2>&1 & cp=$!; (while ps -p $cp -o pid=,pcpu=,rss=;do grep "Display mode:" /sys/kernel/debug/dri/0/summary >>/tmp/mt61m.mode; sleep .25;done) >/tmp/mt61m.stats & mon=$!; echo CLI=$cp MON=$mon; sleep 3; grep completed_commits /tmp/mt61m.cli|tail -1; tail -1 /tmp/mt61m.stats; grep libavcodec /proc/$cp/maps|head -1; tail -2 /tmp/mt61m.cli|cut -c1-178
if [ "$(readlink /proc/$cp/exe)" = /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli ]; then kill -INT $cp; fi; wait $cp; echo EXIT=$?; if [ "$(readlink /proc/$tp/exe)" = /usr/sbin/tcpdump ]; then kill -INT $tp; wait $tp; echo CAP=$?; fi; wait $mon; ps -p $cp,$mon,$tp -o pid,comm; tail -3 /tmp/mt61m.cap; systemctl is-active lightdm; fuser /dev/video11; echo fuser=$?
D:/Wireshark/tshark.exe -n -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt61n-wire.pcapng -d udp.port==62020,rtp -q -z rtp,streams
D:/Wireshark/tshark.exe -n -r D:/Code/MyCode/MediaTranscode/out/acceptance/mt61n-wire.pcapng -T fields -e udp.payload > D:/Code/MyCode/MediaTranscode/out/acceptance/mt61n-udp.txt
Get-FileHash -LiteralPath D:/Code/MyCode/MediaTranscode/out/acceptance/mt61n-udp.txt | Format-List
Get-Content D:/Code/MyCode/MediaTranscode/out/acceptance/mt61n-udp.txt -TotalCount 35454 | Set-Content D:/Code/MyCode/MediaTranscode/out/acceptance/mt61n-payload.txt -Encoding ascii
Get-FileHash D:/Code/MyCode/MediaTranscode/out/acceptance/mt61n-payload.txt
C:/Windows/System32/OpenSSH/scp.exe D:/Code/MyCode/MediaTranscode/out/acceptance/mt61m-00181.png D:/Code/MyCode/MediaTranscode/out/acceptance/mt61m-00721.png D:/Code/MyCode/MediaTranscode/out/acceptance/mt61m-00901.png D:/Code/MyCode/MediaTranscode/out/acceptance/mt61m-01081.png D:/Code/MyCode/MediaTranscode/out/acceptance/mt61m-01261.png D:/Code/MyCode/MediaTranscode/out/acceptance/mt61m-01441.png D:/Code/MyCode/MediaTranscode/out/acceptance/mt61m-01621.png root@192.168.130.229:/tmp/
C:/Windows/System32/OpenSSH/scp.exe -P 10022 D:/Code/MyCode/MediaTranscode/out/acceptance/mt61m-00181.png D:/Code/MyCode/MediaTranscode/out/acceptance/mt61m-00721.png D:/Code/MyCode/MediaTranscode/out/acceptance/mt61m-00901.png D:/Code/MyCode/MediaTranscode/out/acceptance/mt61m-01081.png D:/Code/MyCode/MediaTranscode/out/acceptance/mt61m-01261.png D:/Code/MyCode/MediaTranscode/out/acceptance/mt61m-01441.png D:/Code/MyCode/MediaTranscode/out/acceptance/mt61m-01621.png root@192.168.130.174:/tmp/
```

板端解析 PID 1675716 使用 mt59m 脚本，文件改为 /tmp/mt61m.pcap 且 rtp=True。沿用该脚本读到 assert len(b)==size-8（含），哈希 PID 1677198、1678213 在循环前 import hashlib 并初始化 h1、h2 为 hashlib.sha256()，后者增印头尾和长度。抽取 TS 的 PID 1681748 在同一脚本循环前打开 out=open('/tmp/mt61m.ts','xb')，每轮在 b=b[12:] 后写 out.write(b) 并在循环结束 out.close()。

```sh
# 两次哈希循环及收尾，第二次另计字节
 if not dgrams:print(b.hex()[:40])
 dgrams+=len(b)
 h1.update(b.hex().encode()+b'\n'); h2.update(b.hex().encode()+b'\r\n')
print(dgrams,b.hex()[:40]);print(h1.hexdigest(),h2.hexdigest())
# .229 PID 1681750，.174 PID 4082438
ffmpeg -hide_banner -nostdin -v warning -i /tmp/mt61m.ts -vf scale=96:54,format=gray -fps_mode passthrough -f rawvideo /tmp/mt61m.y </dev/null >/tmp/mt61m.ylog 2>&1 & fy=$!; echo FF=$fy; wait $fy; echo DECODE=$?; wc -c /tmp/mt61m.{ts,y}; tail -12 /tmp/mt61m.ylog
/usr/bin/ffmpeg -hide_banner -nostdin -v warning -i /home/tang/Video_weapon_skin_shuishan.mp4 -vf scale=96:54,format=gray -vsync 0 -f rawvideo /tmp/mt61m.y </dev/null >/tmp/mt61m.ylog 2>&1 & fy=$!; echo FF=$fy; wait $fy; echo DECODE=$?; wc -c /tmp/mt61m.y; tail -8 /tmp/mt61m.ylog
# .229 PID 1683779 与 .174 PID 4085369 各执行一次
python3 - <<'PY'
import os,glob,subprocess,math,time,array
print('compare',os.getpid())
f=open('/tmp/mt61m.y','rb')
frames=[]
while a:=f.read(96*54):
 assert len(a)==96*54
 frames.append(a)
for p in sorted(glob.glob('/tmp/mt61m-*.png')):
 ff=subprocess.Popen(['ffmpeg','-hide_banner','-nostdin','-v','error','-i',p,'-vf','scale=96:54,format=gray','-f','rawvideo','-'],stdout=subprocess.PIPE)
 b=ff.communicate()[0]
 assert len(b)==96*54 and ff.returncode==0
 scores=[sum((x-y)**2 for x,y in zip(a,b))/len(a) for a in frames]
 i=scores.index(min(scores))
 print(p,ff.pid,i+1,round(math.sqrt(scores[i]),2),round(10*math.log10(255**2/scores[i]),2))
PY
# .174 PID 4088466
/usr/bin/ffmpeg -nostdin -v error -i /home/tang/Video_weapon_skin_shuishan.mp4 -vf 'select=eq(n\,170),scale=384:216' -frames:v 1 -f image2pipe -vcodec mjpeg -q:v 4 - >/tmp/mt61m-171.jpg 2>/tmp/mt61m-171.err & fimg=$!;echo FF=$fimg;wait $fimg;echo EXIT=$?;wc -c /tmp/mt61m-171.jpg;echo BEGIN; base64 -w 64 /tmp/mt61m-171.jpg;echo BYE
```

按文件名顺序，PNG 解码进程 .229 为 1683780、1684238、1684353、1684433、1684917、1684966、1685427，.174 为 4085370、4085435、4085493、4085836、4086026、4086077、4086141。原片 SHA256 为 8c6487d7dc5b145ffff637b3f9b083b23e30865afdc16f70ba8803b1076e3316。

</details>

### 2026-12-28 RKMPP 双 HDMI OUT 直显基线，HDMI IN 原始 1080p60，无编码码率与 RC

```sh
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_hdmi_devices
runuser -u firefly -- env DISPLAY=:0 mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --no-audio /home/tang/Video_weapon_skin_shuishan.mp4 >/tmp/mtd0.1 2>&1 & sp=$!; echo RUN=$sp; sleep .5; pgrep -P $sp -a; wait $sp; echo EXIT=$?; tail -4 /tmp/mtd0.1
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id dual-hdmi --input-type hdmi --input /dev/video11 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-1 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null >/tmp/mtd0.cli 2>&1 & cp=$!; (while ps -p $cp -o pid=,pcpu=,rss=; do sleep .25; done) >/tmp/mtd0.stats & mon=$!; echo CLI=$cp MON=$mon; wait $cp; echo EXIT=$?;wait $mon; head -c 390 /tmp/mtd0.cli; cat /tmp/mtd0.stats; fuser /dev/video11; echo fuser=$?
```

c070ff40 实际运行。.174 水扇原片 runuser/mpv 4106140/4106144 自然结束 0，libvdpau_rockchip.so 缺失。.229 探测 1709962，card0 的 HDMI-A-1/2 分别为连接器 197/211，候选 CRTC 68/88，均断开，共用 NV12 候选平面 54/74/94/114。/dev/video11 有 1920×1080p60 信号。CLI 1711235 报 one --hdmi-out port_id is required for direct display，退出 2。监控 1711236 无采样，未进入 DAG，fuser 返回 1。MPP client 12 driver is not ready。纯视频无漂移，无网络播放器。此项为拒绝基线。

实施沿用 [GStreamer tee](https://gstreamer.freedesktop.org/documentation/coreelements/tee.html) 的分支隔离和 [queue](https://gstreamer.freedesktop.org/documentation/coreelements/queue.html) 的旧帧淘汰，单次采集或解码，每个端口有独立工作线程、单帧队列、呈现计数和绑定。planner 按分支累加持有上限，网络编码消费原共享源。初始绑定失败整组回收，断开只释放对应显示资源。

[DRM UAPI](https://docs.kernel.org/gpu/drm-uapi.html) 规定每个设备同时仅有一个当前 master，同一文件描述上重复导入可返回同一个 GEM 句柄。[kmssink](https://gstreamer.freedesktop.org/documentation/kms/index.html) 支持指定设备 fd。[Weston 的平面检查](https://sources.debian.org/src/weston/16.0.2-1/libweston/backend-drm/drm.c/#L5327) 同时考虑在途、已占用和可路由状态。专用 DRM 按卡共享 master，预留不冲突的活动 CRTC 和空闲平面，互斥区只覆盖同卡 PRIME 导入至 GEM 关闭，不跨越阻塞显示提交。Windows 使用已有桌面窗口和交换链，不采用 DRM API，本轮不编译。

### 2026-12-28 RKMPP HDMI IN 1080p60 → HDMI-A-1 + HDMI-A-2 离线绑定，原始视频无编码码率或 RC

本地 codex/hdmi-out 的 73c94fc9（同卡资源）和 4626f86c（多显示分支）依次同步至 .229 /home/tang/MediaTranscode，分别 8、11 个文件逐一 SHA256 一致。mtenv on、ffenv on，前缀 /home/tang/ffmpeg-rkmpp-92aec19-pps，运行映射 libavcodec.so.62.28.102。编译 PID 1724451、1734198 退出 0，后者有 FFmpeg pix_fmts 弃用提示。沿用 out/build/rk-release 和同目录 media_transcode_realtime_video_cli，未编译 Windows。

```sh
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id dual-hdmi --input-type hdmi --input /dev/video11 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-1 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null >/tmp/mtd1.cli 2>&1 & cp=$!; (while ps -p $cp -o pid=,pcpu=,rss=; do sleep .25; done) >/tmp/mtd1.stats & mon=$!; echo CLI=$cp MON=$mon; sleep 2; grep 'presentation completed_' /tmp/mtd1.cli | tail -2; grep libavcodec /proc/$cp/maps |head -1; ls -l /proc/$cp/fd |grep HDMI; tail -1 /tmp/mtd1.stats; tail -3 /tmp/mtd1.cli|cut -c1-148
runuser -u firefly -- env DISPLAY=:0 mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --no-audio /home/tang/Video_weapon_skin_shuishan.mp4 >/tmp/mtd1.1 2>&1 & sp=$!; echo RUN=$sp; sleep .5; pgrep -P $sp -a; wait $sp; echo EXIT=$?; tail -4 /tmp/mtd1.1
for p in /sys/class/drm/card0-HDMI-A-{1,2}; do /usr/bin/flock --nonblock --conflict-exit-code 75 "$p" /usr/bin/true & l=$!; wait $l; echo $p PID=$l rc=$?; done
if [ "$(readlink /proc/$cp/exe)" = /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli ]; then kill -INT $cp; fi; wait $cp; echo EXIT=$?; wait $mon; grep 'presentation completed_' /tmp/mtd1.cli|tail -2; grep -E 'presentation_edge |capture dequeued|end_reason|runtime failed|driver is not ready|cleaning misc' /tmp/mtd1.cli |tail -10|cut -c1-212; grep 'final runtime report' /tmp/mtd1.cli|tr ' ' '\n'|grep -E 'SingleCore|stalledIntervals|workerErrors|errors=|graphPayload|WorkingSet|^workers='; grep 'process.failed' /tmp/mtd1.cli|tail -1|tail -c 132; fuser /dev/video11; echo fuser=$?; systemctl is-active lightdm; for p in /sys/class/drm/card0-HDMI-A-{1,2}; do /usr/bin/flock --nonblock --conflict-exit-code 75 "$p" /usr/bin/true & l=$!; wait $l; echo $p PID=$l rc=$?; done
```

.174 runuser/mpv 4168392/4168406 播放水扇自然退出 0，缺 libvdpau_rockchip.so。.229 CLI 1757955、监控 1757956，3 个 DAG 工作线程。fd 17/18 绑定两个真实接口，两端口的等待计数均 99→1317→1979，提交均 0。外部 flock 1758528/1758530 均冲突返回 75，退出后 1760225/1760227 均返回 0。采集 1985，V4L2 序号连续，设备池 4、峰值借用 1。边 1、3 各推弹 1984、丢弃 0。单核均峰 8.62%/12.97%，工作集初始与峰值 19501056 B，图峰值 8246784 B，4008 对预留释放，压力失败和 errors 均 0。离线没有提交，stalledIntervals=6。无网络、音频和漂移。保留 MPP client 12 driver is not ready、收尾 Cancelled: FFmpegNodeRuntime output channel closed。源停仍有桌面信号，核实身份后 SIGINT，caller_stop 退出 0，fuser 返回 1，LightDM active。

仅证明双离线绑定及释放。两名审查者对 4626f86c 均判 FAIL，重连时尚无活动模式或无可用显示资源可能停止整图，未覆盖冷接入、双屏提交和拔插。

### 2026-12-28 RKMPP HDMI IN 1080p60 → 双 HDMI OUT 第二口冲突，原始帧无编码码率或 RC

cca70b21 为运行中已接纳的端口区分未连接、未激活、显示控制权、控制器、平面、拓扑变更和清理等待，按原刷新请求重试。仅 [drm_setmaster_ioctl 返回 EBUSY](https://github.com/torvalds/linux/blob/v5.10/drivers/gpu/drm/drm_auth.c#L218) 归入控制权等待，其他申请错误保留。断连清理失败保持帧持有和独立重试。[Windows 显示路径](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-querydisplayconfig) 查询成功且端口暂缺，或运行中切换至克隆桌面时暂停该分支。初始身份未知或已确认不支持仍拒绝。Windows 仅源码核查。

本地功能分支 14 个文件同步至 .229 /home/tang/MediaTranscode 并逐一核验，PID 1766309 重编等待处理至 out/build/rk-release/media_transcode_realtime_video_cli，退出 0。沿用 mtenv on、ffenv on 和 /home/tang/ffmpeg-rkmpp-92aec19-pps。

```sh
exec {hold}</sys/class/drm/card0-HDMI-A-2; /usr/bin/flock -n "$hold" & l=$!; wait $l; echo LOCK=$? PID=$l FD=$hold SHELL=$$
runuser -u firefly -- env DISPLAY=:0 mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --no-audio /home/tang/Video_weapon_skin_shuishan.mp4 >/tmp/mtd2.1 2>&1 & sp=$!; echo RUN=$sp; sleep .5; pgrep -P $sp -a; wait $sp; echo EXIT=$?; tail -4 /tmp/mtd2.1
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id dual-hdmi --input-type hdmi --input /dev/video11 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-1 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null >/tmp/mtd2.cli 2>&1 & cp=$!; (while ps -p $cp -o pid=,pcpu=,rss=; do sleep .25; done) >/tmp/mtd2.stats & mon=$!; echo CLI=$cp MON=$mon; wait $cp; echo EXIT=$?;wait $mon; tail -c 720 /tmp/mtd2.cli; cat /tmp/mtd2.stats; fuser /dev/video11; echo fuser=$?; for p in /sys/class/drm/card0-HDMI-A-{1,2}; do /usr/bin/flock --nonblock --conflict-exit-code 75 "$p" /usr/bin/true & l=$!; wait $l; echo $p PID=$l rc=$?; done
exec {hold}<&-; for p in /sys/class/drm/card0-HDMI-A-{1,2}; do /usr/bin/flock --nonblock --conflict-exit-code 75 "$p" /usr/bin/true & l=$!; wait $l; echo $p PID=$l rc=$?; done
```

.174 runuser/mpv 4187821/4187825 水扇原片自然结束 0，libvdpau_rockchip.so 缺失。.229 独立终端 1735846 的 fd 10 经 1771386 锁定 HDMI-A-2。CLI 1771887 在 preflight 返回 WouldBlock: HDMI port_id=/sys/devices/platform/display-subsystem/HDMI-A-2 HDMI port already reserved，退出 1，MPP client 12 driver is not ready。监控 1771888 仅一条 0.0% CPU、RSS 12156 KiB，未进入 DAG，无漂移或网络播放。fuser 返回 1。1771899/1771901 分别返回 0/75，证明 A-1 回收且 A-2 仍由原持有者独占。关闭 fd 10 后 1772381/1772383 均返回 0。此为冲突回收证据，未验证运行中重连。

### 2026-12-28 RKMPP 双口探测被重复属性拒绝

35f08313 从本地分支同步 7 文件并核验至 .229 /home/tang/MediaTranscode，为区分活动、闲置与克隆路径，使用 mtenv on、ffenv on、/home/tang/ffmpeg-rkmpp-92aec19-pps，PID 1784801 在 out/build/rk-release 重编 media_transcode_hdmi_devices 和 media_transcode_realtime_video_cli，日志到第 10/10 步并完成两个链接。运行设备工具 PID 1786049 退出 1，保留 MPP client 12 driver is not ready。两口断开。54/74/94/114 探测为主平面，134/148/162/176 均报 Unsupported: ambiguous DRM object property。此为只读探测，无媒体和 A/V 漂移。

```sh
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_hdmi_devices 2>&1 | sed -E "s/ formats=.*NV12.*/ NV12/;s/ formats=.*//"; echo CLI_EXIT=${PIPESTATUS[0]}; systemctl is-active lightdm
grep DRM_PROP_NAME_LEN /usr/include/libdrm/drm_mode.h | head -1
python3 - <<'PY'
import ctypes as c,os,collections
print('query',os.getpid())
u=c.c_uint32
class Obj(c.Structure):
 _fields_=[('n',u),('keys',c.POINTER(u)),('values',c.POINTER(c.c_uint64))]
class Prop(c.Structure):
 _fields_=[('id',u),('flags',u),('name',c.c_char*32)]
lib=c.CDLL('libdrm.so.2')
lib.drmModeObjectGetProperties.restype=c.POINTER(Obj)
lib.drmModeGetProperty.restype=c.POINTER(Prop)
fd=os.open('/dev/dri/card0',os.O_RDONLY)
assert lib.drmSetClientCap(fd,c.c_uint64(3),c.c_uint64(1))==0
for plane in (54,74,94,114,134,148,162,176):
 o=lib.drmModeObjectGetProperties(fd,u(plane),u(0xeeeeeeee))
 v=collections.defaultdict(list)
 for i in range(o.contents.n):
  prop=lib.drmModeGetProperty(fd,u(o.contents.keys[i]))
  v[prop.contents.name.decode()].append((prop.contents.id,o.contents.values[i]))
  lib.drmModeFreeProperty(prop)
 print(plane,{k:p for k,p in v.items() if len(p)>1 or k in ('type','zpos')})
 lib.drmModeFreeObjectProperties(o)
os.close(fd)
PY
```

按本机 libdrm 2.4.101 的头文件读取 card0，PID 1787572。后四个平面各自的 SHARE_ID 重复两次，均是同一编号 34，同一平面内值相同，依次为 0/2/4/6。type 编号 8、zpos 编号 139/153/167/181 各只出现一次。按 [DRM 属性的对象和值](https://docs.kernel.org/gpu/drm-kms.html) 核对同一个对象内的属性名、编号、当前值，三者全部一致才合为一条，编号或值冲突仍拒绝。未对厂商属性名作特判。

### 2026-12-28 RKMPP 双口只读枚举复核

a8c787dc 从本地分支同步 DrmObjectProperties.cpp 并核验至 .229 /home/tang/MediaTranscode，沿用 mtenv on、ffenv on、/home/tang/ffmpeg-rkmpp-92aec19-pps。为复测重复属性，PID 1791930 重编 out/build/rk-release 内 media_transcode_hdmi_devices 和 media_transcode_realtime_video_cli，退出 0。复用上一节设备枚举命令，1792437 退出 0，保留 MPP client 12 driver is not ready。A-1/A-2 断开，各自候选 CRTC 68/88 空闲。54/74/94/114 均 type=1，zpos 0/1/2/3，支持 NV12，134/148/162/176 均 type=0，zpos 4/6/8/10，未列 NV12。LightDM 保持 active，未执行显示提交。

### 2026-12-28 RKMPP HDMI IN 1080p60 → 双 HDMI 离线 + TS/RTP H.264 1080p60 CBR 12000 kb/s，末帧损坏

14736cfb 从本地 codex/hdmi-out 核对 12 个文件至 .229 /home/tang/MediaTranscode，mtenv on、ffenv on，/home/tang/ffmpeg-rkmpp-92aec19-pps。为验证冷接入规划，PID 1805669 重编 out/build/rk-release 下的 media_transcode_hdmi_devices 和 media_transcode_realtime_video_cli，退出 0。CLI maps 确认该前缀的 libavcodec.so.62.28.102。未编译 Windows。

[Rockchip fbdev](https://github.com/rockchip-linux/kernel/blob/develop-5.10/drivers/gpu/drm/drm_fb_helper.c#L1818-L1824) 在其他 master 持有期间可推迟热插拔处理。结合 [Weston KMS](https://sources.debian.org/src/weston/16.0.2-1/libweston/backend-drm/kms.c/#L4532)、[KMS](https://docs.kernel.org/gpu/drm-kms.html) 和 [DRM UAPI](https://docs.kernel.org/gpu/drm-uapi.html)，无活动路由时只规划已声明的首选逐行时序、空闲独立控制器及可用主平面。首帧预检和提交用同一 FB、模式 blob 和请求，停用前检查在用 FB。物理连接、激活和撤销仍待实测。

```sh
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mtd3-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd3- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62020
/usr/sbin/tcpdump -i eth0 -s 0 -w /tmp/mtd3.pcap 'udp and dst host 192.168.96.122 and dst port 62020' </dev/null 2>/tmp/mtd3.cap & tp=$!; echo CAP=$tp; sleep .3; head -2 /tmp/mtd3.cap; date -u +%s.%N
t=1798425394; d=$((t-$(date +%s))); if [ "$d" -gt 0 ]; then sleep $d; fi; for i in 1 2; do if [ "$i" = 2 ]; then sleep 8; fi; date +%T.%N; runuser -u firefly -- env DISPLAY=:0 mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --no-audio /home/tang/Video_weapon_skin_shuishan.mp4 >/tmp/mtd3.$i 2>&1 & sp=$!; sleep .4; echo RUN=$sp; pgrep -P $sp -a; wait $sp; echo RC=$?; date +%T.%N; tail -c 140 /tmp/mtd3.$i; done
t=1798425396; d=$((t-$(date +%s))); if [ "$d" -gt 0 ]; then sleep $d; fi; date +%T.%N; /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host 192.168.96.122 --rtp-port 62020 --sdp /tmp/mtd3.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-1 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null >/tmp/mtd3.cli 2>&1 & cp=$!; (while ps -p $cp -o pid=,pcpu=,rss=;do grep "Display mode:" /sys/kernel/debug/dri/0/summary >>/tmp/mtd3.mode; sleep .25;done) >/tmp/mtd3.stats & mon=$!; echo CLI=$cp MON=$mon; sleep 3; grep completed_commits /tmp/mtd3.cli|tail -1; tail -1 /tmp/mtd3.stats; grep libavcodec /proc/$cp/maps|head -1; tail -2 /tmp/mtd3.cli|cut -c1-178
if [ "$(readlink /proc/$cp/exe)" = /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli ]; then kill -INT $cp; fi; wait $cp; echo EXIT=$?; if [ "$(readlink /proc/$tp/exe)" = /usr/sbin/tcpdump ]; then kill -INT $tp; wait $tp; echo CAP=$?; fi; wait $mon; ps -p $cp,$mon,$tp -o pid,comm; tail -3 /tmp/mtd3.cap; systemctl is-active lightdm; fuser /dev/video11; echo fuser=$?
$p=Get-Process -Id 10728; if ($p.ProcessName -eq 'vlc' -and (Get-CimInstance Win32_Process -Filter 'ProcessId=10728').CommandLine -like '*mtd3-vlc.log*') {$p.CloseMainWindow()}; Get-ChildItem out/acceptance/mtd3* -Name
```

.174 的 runuser/mpv 49443/49447、52479/52487 两次自然结束 0，保留 libvdpau_rockchip.so 加载告警。桌面保持 HDMI IN，观察后按 PID 收尾。VLC 10728、.229 抓包 1808592、CLI 1809165、监测 1809166 均已退出，CLI end_reason=caller_stop，未留存三者退出码。LightDM active，/dev/video11 无占用。MPP client 12 driver is not ready 与 cleaning misc group 仍出现。

- 17 个 worker，采集 2810，序列断点 0，峰值租用 1/4，编码 DRM PRIME 2742，软件帧 0。A-1/A-2 同为 disconnected，末次各跳过 2735，idle_ms=0、提交 0。单核 CPU 均值/峰值 36.15/60.22%，工作集 27852800 → 34349056 B，158 个 ps 样本末值 31624 KiB、峰值 34632 KiB。载荷高水位 12729105 B，14753 次借还相等，worker 错误、停滞与压力失败均 0。仅视频，无 A/V 漂移数据。
- 2741 个 AU，8 个超大、1 个窗口不足、931 个缺参考。841 的 895676 B 至少需 150.914 ms，超过原 100 ms。2281 尾段首次失约时余下 523956 B 需 86.387 ms，已经完成两个前缀，仅余 84.009 ms。2282 启动也失约。生成 33224、提交 33068（媒体 33056，控制 12），过期未提交 168，迟发和 WouldBlock 均 0。
- mt59m 解析脚本改用 /tmp/mtd3.pcap、rtp=True 和 hevc=False，PID 1845311、1846557，后者在末尾增加下行。1847437 再按 mt61m 方法写 /tmp/mtd3.ts。抓包 33056，内核丢包 0，RTP 在 41775 → 41944 缺 168，TS CC 统计 0 断点仍有末帧残缺。1801 个 PES，第 841 个间隔 721500/90000 秒，恢复含 SPS/PPS/IDR，其他 1799 个步长 1500。末 PES 351608 B。PCR 最大实时间隔 90733 µs。VLC 11 张图见两段运动、桌面与恢复，另报迟帧 7044 ms、丢帧和 SetThumbNailClip 0x800706F4。离线 FFmpeg 1847591 退出 0，明确报 Packet corrupt、error while decoding MB 50 47, bytestream -5、corrupt decoded frame。两口等待未阻断整个任务，网络不满足完整性要求，不能算实屏或矩阵通过。

```python
print('end',len(units[-1][1]), [(len(v),v[0]&31) for v in re.split(b'\0\0\1',units[-1][1]) if v], 'seq',seq[-6:], 'seqgap',[(j,x,y) for j,(x,y) in enumerate(zip(seq,seq[1:])) if (y-x)%65536!=1])
```

```sh
ffmpeg -hide_banner -nostdin -v warning -i /tmp/mtd3.ts -map 0:v:0 -an -f null - </dev/null >/tmp/mtd3.decode 2>&1 & fy=$!;echo FF=$fy;wait $fy;echo DECODE=$?; wc -c /tmp/mtd3.ts /tmp/mtd3.decode;tail -15 /tmp/mtd3.decode
```

### 2026-12-28 RKMPP TS/UDP H.264 2560×1440p60 → 双 HDMI 离线 + TS/UDP HEVC 同规格 CBR 12000 kb/s

3d4db92f 从本地 codex/hdmi-out 同步 9 个已核对文件至 .229 /home/tang/MediaTranscode。mtenv on、ffenv on，/home/tang/ffmpeg-rkmpp-92aec19-pps，maps 确认该目录 libavcodec.so.62.28.102。PID 1865028 在 out/build/rk-release 重编同目录的 media_transcode_hdmi_devices 和 media_transcode_realtime_video_cli，退出 0，Windows 未编译。

- [Rockchip 移除 FB](https://github.com/rockchip-linux/kernel/blob/develop-5.10/drivers/gpu/drm/drm_framebuffer.c#L896-L983) 首次不保证关闭 CRTC。依 [Weston](https://sources.debian.org/src/weston/16.0.2-1/libweston/backend-drm/kms.c/#L4588) 和 [原子校验](https://github.com/rockchip-linux/kernel/blob/develop-5.10/drivers/gpu/drm/drm_atomic.c#L1255)，异常析构也尝试按 FB 归属撤销自身激活，记录清理错误。首帧预检与提交之间若状态改变，实际 EINVAL/ERANGE 用原请求复核，仅已等待且未激活的分支可据再次拒绝继续等待。已确认断线的刷新可推迟清退，最终停止仍传回错误。
- 按 [GStreamer 池所有权](https://gstreamer.freedesktop.org/documentation/additional/design/bufferpool.html) 和 [刷新语义](https://gstreamer.freedesktop.org/documentation/additional/design/events.html)，直显和共享图每口均计算两个 DRM 槽、工作帧和一帧队列。[Windows CUDA 流同步](https://docs.nvidia.com/cuda/cuda-driver-api/group__CUDA__STREAM.html) 在提交内完成，不跨调用保留源帧。两名独立审查者均对 a6498e78..3d4db92f 源码给出 PASS。缺少双口接屏、并发切换、异常清退、无新帧时拓扑变化和 Windows 运行证据，强杀后恢复另计。

```sh
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mtd4-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd4- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
/usr/sbin/tcpdump -i eth0 -s 0 -w /tmp/mtd4.pcap 'udp and dst host 192.168.96.122 and dst port 62020' </dev/null 2>/tmp/mtd4.cap & tp=$!; echo CAP=$tp; sleep .3; head -2 /tmp/mtd4.cap; date -u +%s.%N
date +%T.%N; /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --output-layout mpegts --output-transport udp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output udp://192.168.96.122:62020 --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-1 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null >/tmp/mtd4.cli 2>&1 & cp=$!; (while ps -p $cp -o pid=,pcpu=,rss=;do grep "Display mode:" /sys/kernel/debug/dri/0/summary >>/tmp/mtd4.mode; sleep .25;done) >/tmp/mtd4.stats & mon=$!; echo CLI=$cp MON=$mon; sleep 1; ss -lunp | grep :61884; grep libavcodec /proc/$cp/maps|head -1; tail -3 /tmp/mtd4.cli|cut -c1-178
for i in 1 2; do if [ "$i" = 2 ]; then sleep 20; fi; date +%T.%N; /usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -r 60 -c:v copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316' </dev/null >/tmp/mtd4.$i 2>&1 & sp=$!; echo FF=$sp; wait $sp; echo RC=$?; date +%T.%N; tail -c 340 /tmp/mtd4.$i; done
if [ "$(readlink /proc/$cp/exe)" = /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli ]; then kill -INT $cp; fi; wait $cp; echo EXIT=$?; if [ "$(readlink /proc/$tp/exe)" = /usr/sbin/tcpdump ]; then kill -INT $tp; wait $tp; echo CAP=$?; fi; wait $mon; ps -p $cp,$mon,$tp -o pid,comm; tail -3 /tmp/mtd4.cap; systemctl is-active lightdm; fuser /dev/video11; echo fuser=$?
$p=Get-Process -Id 3804; if ($p.ProcessName -eq 'vlc' -and (Get-CimInstance Win32_Process -Filter 'ProcessId=3804').CommandLine -like '*mtd4-vlc.log*') {$p.CloseMainWindow()}; Get-ChildItem out/acceptance/mtd4* -Name
ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd4.ts -map 0:v:0 -an -f null - </dev/null >/tmp/mtd4.decode 2>&1 & fy=$!;echo FF=$fy;wait $fy;echo DECODE=$?; wc -c /tmp/mtd4.ts /tmp/mtd4.decode; tr '\r' '\n' < /tmp/mtd4.decode |grep -v '^frame=' |head -12; tail -c 175 /tmp/mtd4.decode
```

.174 FFmpeg 141007、144211 各发 943 帧自然退出 0，第二次前间隔 20 秒。.229 CLI 1870555 确认监听后发流，监测 1870556。停源后仍监听，SIGINT caller_stop 退出 0。MPP client 12 driver is not ready、cleaning misc group 保留。两路 disconnected 各接收并跳过 1822，边 17/18 丢 0，提交 0。第 2 代接收差 20229410631 ns，输入 Packet corrupt 对应 invalid_boundary_pes 丢 1 个 PTS 1539000。两次合计源 1886，解码接收及输出各 1822，边 11 进出 1822，边 12 进出 1815，RGA 后段和编码 1814，软件帧 0。差额尚未完全归因。单核 CPU 均/峰 25.21/74.32%，工作集 29761536 → 77414400 B，298 个 ps 样本 RSS 峰/末 76924/76856 KiB。载荷 38468 次借还平衡，峰值 11806036 B，worker 错误、压力失败均 0，stalledIntervals=8。仅视频，无 A/V 漂移。

提交 38376，过期、迟发和 WouldBlock 均 0。tcpdump 1870548 退出 0，捕获 38376，过滤计数 38383，内核丢包 0。PID 1878620 复用 mt59m 解析脚本改为 /tmp/mtd4.pcap，1880135 同步写出每包 UDP 载荷至 /tmp/mtd4.ts。CC 跳变 0，1814 个 PES 中 1812 个步长 1500，序号 874 步长 1821623，实到间隔 20240082 µs，NAL 类型 1。PCR 实到间隔最大 100729 µs。离线 FFmpeg 1880140 退出 0，报 timestamp discontinuity 20223589，解码 1814 帧无损坏告警。VLC 3804 退出 0，14 张抽 9 张，停源重复画面后再次变化。迟显 32 次，重启约 19.36 s，窗口关闭后仍报 30.96 s、D3D11VA 6/28 及 SetThumbNailClip 0x800706F4。保留帧差、停顿和迟显问题，不计第 41 项实屏验收通过。

### 2026-12-28 RKMPP TS/UDP → 双 HDMI 视频 + TS/UDP HEVC 2560×1440p60 CBR 12000 kb/s、AAC 48 kHz 双声道 CBR 192 kb/s 预检拒绝

```sh
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --output-layout mpegts --output-transport udp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output udp://192.168.96.122:62020 --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-1 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null & cp=$!; echo CLI=$cp; ps -p $cp -o pid,pcpu,rss; wait $cp; echo RC=$?; ps -p $cp -o pid,comm; ss -lunp|grep 61884
```

.229 版本 3d4db92f，CLI 1890045 在绑定前报 Unsupported: Shared display requires a video-only source，退出 1。尚未到媒体探测，未启动发流、接收和抓包。ps 首样未留存，未建立 CPU/RSS 趋势，无 A/V 漂移。无该 PID 或 61884 占用，未创建临时文件。请求仅让网络分支编码音频，现有控制器将整个输入错误地限制成纯视频。

### 2026-12-28 RKMPP 单源音视频网络转码并联多口视频

依据 [GStreamer tee](https://gstreamer.freedesktop.org/documentation/coreelements/tee.html) 和 [queue](https://gstreamer.freedesktop.org/documentation/coreelements/queue.html)，每个显示线程独立消费单槽丢旧帧边。网络分支沿用原同步和背压。包源从独立 RGA 源帧池分流，采集源在唯一的启动释放消费者完成无转换转发后分流。按 [FFmpeg 硬件帧池](https://ffmpeg.org/doxygen/trunk/structAVHWFramesContext.html) 的分配归属，编码器帧池只计相应支路的持有。回读解码、网络和显示边的数量、端口及策略。
参照 [ffplay 序号](https://github.com/FFmpeg/FFmpeg/blob/master/fftools/ffplay.c#L1713) 与 [GStreamer 清退顺序](https://gstreamer.freedesktop.org/documentation/additional/design/events.html)，每口复用单请求清退通道并在显示线程确认，检查最低代际和同步组授权。驱动调用不占用组锁。generation_drops 计拒显帧，generation_purges 计已确认清退。拔线后驱动仍可能延迟释放有界资源，显示线程阻塞也受既有确认超时约束。两名独立审查者对 ac1dfd5c 的代际及帧池缺口判为 FAIL，修复后对 7d8c4092..d873e91f 均给出源码 PASS。仅含 HDMI 视频，网络音频保持独立。
两次均用 codex/hdmi-out 本地变更文件逐一校验，源码 /home/tang/MediaTranscode，mtenv on、ffenv on，基础库 /home/tang/ffmpeg-rkmpp-92aec19-pps，复用 out/build/rk-release，产物为其中的 media_transcode_realtime_video_cli。首次接入音视频源 ac1dfd5c，PID 1931678，177/177，退出 0。加入显示代际清退、预算和拓扑校验 d873e91f，PID 1976483，105/105，退出 0。Windows 未编译。

### 2026-12-28 RKMPP D6 TS/UDP H.264 + AAC → 双 HDMI 离线 + TS/UDP HEVC 2560×1440p60 CBR 12000 kb/s、AAC 48 kHz 双声道 CBR 192 kb/s

d873e91f，.174 按本轮指定水扇原片单次发送，.229 两口 disconnected，LightDM active，Windows 只接收。实际命令如下。

```sh
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mtd6-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd6- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
/usr/sbin/tcpdump -i eth0 -s 0 -w /tmp/mtd6.pcap 'udp and dst host 192.168.96.122 and dst port 62020' </dev/null 2>/tmp/mtd6.cap & tp=$!; echo CAP=$tp; sleep .3; head -2 /tmp/mtd6.cap; date -u +%s.%N
date +%T.%N; /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --output-layout mpegts --output-transport udp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output udp://192.168.96.122:62020 --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-1 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null >/tmp/mtd6.cli 2>&1 & cp=$!; (while ps -p $cp -o pid=,pcpu=,rss=;do grep "Display mode:" /sys/kernel/debug/dri/0/summary >>/tmp/mtd6.mode; sleep .25;done) >/tmp/mtd6.stats & mon=$!; echo CLI=$cp MON=$mon; sleep 1; ss -lunp | grep :61884; grep libavcodec /proc/$cp/maps|head -1; tail -3 /tmp/mtd6.cli|cut -c1-178
for i in 1; do if [ "$i" = 2 ]; then sleep 20; fi; date +%T.%N; /usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -map 0:a:0 -r 60 -c:v copy -c:a copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316' </dev/null >/tmp/mtd6.$i 2>&1 & sp=$!; echo FF=$sp; wait $sp; echo RC=$?; date +%T.%N; tail -c 340 /tmp/mtd6.$i; done
if [ "$(readlink /proc/$cp/exe)" = /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli ]; then kill -INT $cp; fi; wait $cp; echo EXIT=$?; if [ "$(readlink /proc/$tp/exe)" = /usr/sbin/tcpdump ]; then kill -INT $tp; wait $tp; echo CAP=$?; fi; wait $mon; ps -p $cp,$mon,$tp -o pid,comm; tail -3 /tmp/mtd6.cap; systemctl is-active lightdm; fuser /dev/video11; echo fuser=$?
$p=Get-Process -Id 2668; if ($p.ProcessName -eq 'vlc' -and (Get-CimInstance Win32_Process -Filter 'ProcessId=2668').CommandLine -like '*mtd6-vlc.log*') {$p.CloseMainWindow()}; Get-ChildItem out/acceptance/mtd6* -Name
ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd6.ts -map 0:v:0 -map 0:a:0 -f null - </dev/null >/tmp/mtd6.decode 2>&1 & fy=$!;echo FF=$fy;wait $fy;echo DECODE=$?; wc -c /tmp/mtd6.ts /tmp/mtd6.decode; tr '\r' '\n' < /tmp/mtd6.decode |grep -v '^frame=' |head -12; tail -c 175 /tmp/mtd6.decode
```

- VLC 2668 先绑定 62020，.229 抓包 1991467、CLI 1991472、采样 1991473，确认 61884 和映射库 libavcodec.so.62.28.102 来自上述 pps 前缀。.174 FFmpeg 300631 退出 0，原码流 943 帧，视频 15561 KiB、音频 609 KiB。CLI 停源仍监听，约 20 秒后按 PID 收尾，caller_stop 退出 0，mux aborted，MpegTsDemuxNode 报 Cancelled: FFmpegNodeRuntime output channel closed。mpp_platform: client 12 driver is not ready! 和 cleaning misc group 仍有。
- 851 包交硬解、851 帧解码、两级 RGA 和硬编各 851，软件帧 0。两个接口 fd 13/14，边 28、29 各丢最旧 3，分别跳过等待 848，均提交 0，generation_drops 和 generation_purges 均 0。未证明显示恢复或满源帧交付。
- 148 次 ps，RSS 14928→62628 KiB。CLI 单核均/峰 40.43/228.57%，工作集 33366016→峰值 62390272 B，载荷峰值 12069090 B，19280 次预留均释放，workerErrors=0，stalledIntervals=3。14 个校正样本，原始相位 −8362 至 7936 ns，滤波 −36 至 5386 ns，首末 5386→621 ns，stretch −2 至 0 ppm。
- 1513 AU，发送与提交均 18598，过期、迟发、缺参考、超限与 WouldBlock 全 0。抓包退出 0，捕获 18589，过滤器收到 18604、内核丢弃 0。提交与抓取相差 9 报、TS 有效载荷差 1692 B，不能据此判定零丢包。VLC 7 图，抽查 1、361、541、721 画面变化，901、1081 重复。迟显 77/60/44/27/10 ms，关闭另报 orphaned video window、SetThumbNailClip 0x800706F4，退出 0。
- 解析 1995568，第二次 1996574 再按 mt61m 方法写 /tmp/mtd6.ts。源端口 51833，CC 连续，视频 849 PES 的 848 步均 1500，AAC 664 PES 的 663 步均 1920，同起点 261000。401 个 PCR 最大实到间隔 91719 µs，时钟步长最大 7500/90000 秒。离线 FFmpeg 1996592 退出 0，849 帧，除 MPP 上述告警外未报损坏。发流、解码及输出帧差待查，本轮仅证实离线双口并联网络 A/V 可以运行。

D6 抓包分析复用 mt59m，路径改为 /tmp/mtd6.pcap，rtp=False、hevc=True，在 ports 初始化前增加 audio=[] 与 skew=[]，在筛选 pid!=257 前、输出 wire 前分别增加以下内容。skew 是同一抓包中音频与前一视频报的时间戳差，另从 CLI 取实际漂移。
```python
  if pid==258 and t[1]&64:
   offset=5+t[4] if t[3]&32 else 4
   assert t[offset:offset+3]==b'\0\0\1' and t[offset+7]&128
   a1,c,d,e,g=t[offset+9:offset+14]
   audio.append(((a1&14)<<29)+(c<<22)+((d&254)<<14)+(e<<7)+(g>>1))
   if units:skew.append((audio[-1]-units[-1][0]+(1<<32))%(1<<33)-(1<<32))
print('pids',list(last))
print('AAC',len(audio),audio[:1],audio[-1:],collections.Counter((b-a)%(1<<33) for a,b in zip(audio,audio[1:])).most_common(8))
print('video',len(units),[q[0] for q in units[:1]+units[-1:]])
if skew:print('audio-minus-last-video',len(skew),min(skew),max(skew),skew[0],skew[-1])
```
```sh
awk '/av_drift_trace generation=/{for(i=1;i<=NF;i++){split($i,v,"=");x[v[1]]=v[2]} k=x["generation"];n[k]++;if(n[k]==1){start[k]=x["source_master_ns"];first[k]=x["filtered_phase_ns"]}for(i=1;i<=3;i++){j=(i==1?"raw_phase_ns":(i==2?"filtered_phase_ns":"stretch_ppm")); y=x[j]+0;if(n[k]==1||y<lo[k,j])lo[k,j]=y;if(n[k]==1||y>hi[k,j])hi[k,j]=y}end[k]=x["source_master_ns"];last[k]=x["filtered_phase_ns"];rec[k]+=x["recovering"]}END{for(k in n)print "generation",k,"N",n[k],"master ns",start[k],end[k],"filtered ns",lo[k,"filtered_phase_ns"],hi[k,"filtered_phase_ns"],"first/last",first[k],last[k],"raw ns",lo[k,"raw_phase_ns"],hi[k,"raw_phase_ns"],"stretch ppm",lo[k,"stretch_ppm"],hi[k,"stretch_ppm"],"recovering",rec[k]}' /tmp/mtd6.cli
awk 'NR==1{a=b=$3;r=$3} {if($3<a)a=$3;if($3>b)b=$3;if($2>p)p=$2} END{print "samples",NR,"rss first/min/max/last",r,a,b,$3,"cpu lifetime max/last",p,$2}' /tmp/mtd6.stats
grep -iE 'video_decode.summary|video_filter.summary|audio_encode.summary|av_.*summary|unsupported|error|failed' /tmp/mtd6.cli |grep -vE 'errors=0|media.*progress +|workerErrors=0|failures=0' |tail -8|cut -c1-240
```

### 2026-12-28 RKMPP D7 HDMI IN 1920×1080p60 + PCM → 双 HDMI 离线 + TS/RTP HEVC 1080p60 CBR 12000 kb/s、AAC 48 kHz 双声道 CBR 192 kb/s

.174 HDMI-A-1 与 .229 HDMI IN 的 EDID SHA256 均为 40436466319af8fd46e3bc5f03f0c4eec8136c7e312d1e3843de54a08a1e9448。.174 设备树 hdmi0-sound 的 rockchip,codec 与 hdmi@fde80000 的 phandle 均为 0x1e8，aliases/hdmi0 同指此控制器。D6 同一构建与实载库。先起 VLC 17612 监听 62020，再按时间戳分别启动 .174 与 .229。

```sh
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mtd7-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd7- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62020
/usr/sbin/tcpdump -i eth0 -s 0 -w /tmp/mtd7.pcap 'udp and dst host 192.168.96.122 and dst port 62020' </dev/null 2>/tmp/mtd7.cap & tp=$!; echo CAP=$tp; sleep .3; head -2 /tmp/mtd7.cap; date -u +%s.%N
t=1798428647; d=$((t-$(date +%s))); if [ "$d" -gt 0 ]; then sleep $d; fi; date +%T.%N; /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host 192.168.96.122 --rtp-port 62020 --sdp /tmp/mtd7.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-1 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null >/tmp/mtd7.cli 2>&1 & cp=$!; (while ps -p $cp -o pid=,pcpu=,rss=;do grep "Display mode:" /sys/kernel/debug/dri/0/summary >>/tmp/mtd7.mode; sleep .25;done) >/tmp/mtd7.stats & mon=$!; echo CLI=$cp MON=$mon; sleep 3; grep completed_commits /tmp/mtd7.cli|tail -1; tail -1 /tmp/mtd7.stats; grep libavcodec /proc/$cp/maps|head -1; tail -2 /tmp/mtd7.cli|cut -c1-178
t=1798428645; d=$((t-$(date +%s))); if [ "$d" -gt 0 ]; then sleep $d; fi; for i in 1 2; do if [ "$i" = 2 ]; then sleep 8; fi; date +%T.%N; runuser -u firefly -- env DISPLAY=:0 XDG_RUNTIME_DIR=/run/user/$(id -u firefly) mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishan.mp4 >/tmp/mtd7.$i 2>&1 & sp=$!; sleep .4; echo RUN=$sp; pgrep -P $sp -a; wait $sp; echo RC=$?; date +%T.%N; tail -c 140 /tmp/mtd7.$i; done
if [ "$(readlink /proc/$cp/exe)" = /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli ]; then kill -INT $cp; fi; wait $cp; echo EXIT=$?; sleep 2; if [ "$(readlink /proc/$tp/exe)" = /usr/sbin/tcpdump ]; then kill -INT $tp; wait $tp; echo CAP=$?; fi; wait $mon; ps -p $cp,$mon,$tp -o pid,comm; tail -3 /tmp/mtd7.cap; systemctl is-active lightdm; fuser /dev/video11; echo fuser=$?
$p=Get-Process -Id 17612; if ($p.ProcessName -eq 'vlc' -and (Get-CimInstance Win32_Process -Filter 'ProcessId=17612').CommandLine -like '*mtd7-vlc.log*') {$p.CloseMainWindow()}; Get-ChildItem out/acceptance/mtd7* -Name
ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd7.ts -map 0:v:0 -map 0:a:0 -f null - </dev/null >/tmp/mtd7.decode 2>&1 & fy=$!;echo FF=$fy;wait $fy;echo DECODE=$?; wc -c /tmp/mtd7.ts /tmp/mtd7.decode; tr '\r' '\n' < /tmp/mtd7.decode |grep -v '^frame=' |head -12; tail -c 175 /tmp/mtd7.decode
```

- .174 runuser/mpv 为 317888/317893 和 321091/321096。两次自然退出 0，均报缺 libvdpau_rockchip.so，11:31:02.867 至 11:31:10.872 为桌面信号，第二次在 11:31:28.425 结束。板端保持桌面输入，监控命令有一次权限审查超时，复查时 CLI 仍持续采集，11:33:39 按 PID 收尾。CLI 2004677 caller_stop 退出 0，mux aborted，仍报 MPP client 12 未就绪和 cleaning misc group。采样 2004678。
- 11:30:48 和 11:31:06 执行 grep . /sys/class/video4linux/video11/device/hdmirx/hdmirx/audio_{present,rate} 和 cat /proc/asound/card3/pcm0c/sub0/hw_params，均有音频 44100 Hz，S16_LE 双声道，period 256，buffer 131072。采集 10339 帧、0 序号跳变，4 槽峰用 1。DRM PRIME 编码 10318、软件 0。两个离线口分别跳过 10302/10305，边 22/23 丢 22/19，均无显示提交及代际清退。582 次 RSS 首 12116、第 120 次 34440、第 240、360、480、580 次及峰值均为 35336 KiB。单核均/峰 65.22/120%，工作集峰 36184064 B，载荷峰 108027005 B，269430 次预留全部释放，workerErrors、stalledIntervals 均 0。按 D6 统计 172 组漂移，原始 12330 至 33021 ns，滤波 13322 至 23295 ns，首末 13322→22694 ns，stretch 0 至 3 ppm。
- 18351 AU，超大 69、缺参考 8430、首批窗口不足 2，发布前过期 0。961 号随机访问帧 990368 B 至少需 166842240 ns。841 号最初 524520 TS 字节需 86476800 ns，放行 14744928855，截止 14844928855，5 批后主时钟 14792971567，剩余 317908 B 需 52414080 ns，仅余 51957288 ns。842 号需 52661120 ns，首批仅余 11428353 ns。上述两份快照完整。前序批 17419–17466 中，线程 2004717 对序号 17446 请求等待 180209 ns，等待 API 实际 11574697 ns，回读晚 11410530 ns。序号 17456 的最大提交间隔 3627520 ns。调度策略 0，原 timer slack 50000 ns，设定与恢复未报告错误。3 处 accounting_incomplete=1，不能将等待归咎于单个系统调用。
- 产生 48435 媒体报。提交媒体 48195、控制 41，未提交过期 240（激活前 216、激活后无 WouldBlock 23、共享限速不可行 1），迟交 1，恢复请求 0。tcpdump 2003674 退出 0，捕获 48195，过滤器收 48204，内核丢弃 0。源端口 36035，RTP 26468→26618 缺 149、46919→47011 缺 91，TS CC 在第 17508 和 18294 报分别断于 258 和 257。AAC 8047 PES，步长 1920 共 8045 次、3840 一次。视频 1802 PES，1800 步为 1500，842 跳 900000，实到间隔 9999956 µs。841/842/1802 的有效载荷 323272/74441/436616 B，均以 32、33、34、19 开头。PCR 2062 个，最大实到间隔 91082 µs、时钟步长 7500。1802 后静态桌面的音频仍在，视频未继续交付。
- VLC 21 图，抽看两段水扇运动和桌面，报告 149、91 报丢失、两路 CC 跳变、5 帧迟到 9–76 ms 和 5 帧迟到 9069–9104 ms，另有 up-sampling、orphaned video window、SetThumbNailClip 0x800706F4，退出 0。解析 2018135，2018793 同步提取 TS，离线 FFmpeg 2019026 退出 0、1802 帧，明确报告 no PTS found at end of file 及 Packet corrupt (stream = 0, dts = NOPTS)。判定网络连续性失败。
- 复用 D6 脚本，路径改为 /tmp/mtd7.pcap、rtp=True，附加解析 2020661 在输出 wire 前增加如下内容。
```python
for i,(x,y) in enumerate(zip(seq,seq[1:]),1):
 if (y-x)%65536!=1:print('missing after',i,x,y,(y-x-1)%65536)
for i in (839,840,841,1800,1801):
 if i<len(units):print('access unit',i+1,'payload bytes',len(units[i][1]),[(v[0]>>1)&63 for v in re.findall(b'\0\0\1(.)',units[i][1],re.S)][:12])
```

### 2026-12-28 RKMPP D8 TS/UDP H.264 + AAC → 双 HDMI 离线 + TS/UDP HEVC 2560×1440p60 CBR 12000 kb/s、AAC 48 kHz 双声道 CBR 192 kb/s，断流重入失败

.174 水扇原片 ffprobe 360740、awk 360741，管道末端退出 0，共 943 帧，从第 1 帧起每 30 帧一个关键帧。再用 D6 构建，映射同一 PPS 库。观察结束时 CLI 已自行失败，未向 CLI 发送信号。
```sh
/usr/bin/ffprobe -v error -select_streams v:0 -show_entries packet=pts_time,dts_time,flags -of csv=p=0 /home/tang/Video_weapon_skin_shuishan.mp4 | awk -F, 'NR<=3||/K/{print NR,$0} END{print "total",NR,$0}' & pr=$!;echo AWK=$pr; jobs -l;wait $pr;echo RC=$?
```

```sh
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mtd8-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd8- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
/usr/sbin/tcpdump -i eth0 -s 0 -w /tmp/mtd8.pcap 'udp and ((dst host 192.168.96.122 and dst port 62020) or (src host 192.168.130.174 and dst host 192.168.130.229 and dst port 61884))' </dev/null 2>/tmp/mtd8.cap & tp=$!; echo CAP=$tp; sleep .3; head -2 /tmp/mtd8.cap; date -u +%s.%N
date +%T.%N; /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --output-layout mpegts --output-transport udp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output udp://192.168.96.122:62020 --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-1 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null >/tmp/mtd8.cli 2>&1 & cp=$!; (while ps -p $cp -o pid=,pcpu=,rss=;do grep "Display mode:" /sys/kernel/debug/dri/0/summary >>/tmp/mtd8.mode; sleep .25;done) >/tmp/mtd8.stats & mon=$!; echo CLI=$cp MON=$mon; sleep 1; ss -lunp | grep :61884; grep libavcodec /proc/$cp/maps|head -1; tail -3 /tmp/mtd8.cli|cut -c1-178
for i in 1 2; do if [ "$i" = 2 ]; then sleep 20; fi; date +%T.%N; /usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -map 0:a:0 -r 60 -c:v copy -c:a copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316' </dev/null >/tmp/mtd8.$i 2>&1 & sp=$!; echo FF=$sp; wait $sp; echo RC=$?; date +%T.%N; tail -c 340 /tmp/mtd8.$i; done
if [ "$(readlink /proc/$cp/exe)" = /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli ]; then kill -INT $cp; fi; wait $cp; echo EXIT=$?; sleep 2; if [ "$(readlink /proc/$tp/exe)" = /usr/sbin/tcpdump ]; then kill -INT $tp; wait $tp; echo CAP=$?; fi; wait $mon; ps -p $cp,$mon,$tp -o pid,comm; tail -3 /tmp/mtd8.cap; systemctl is-active lightdm; fuser /dev/video11; echo fuser=$?
$p=Get-Process -Id 17772; if ($p.ProcessName -eq 'vlc' -and (Get-CimInstance Win32_Process -Filter 'ProcessId=17772').CommandLine -like '*mtd8-vlc.log*') {$p.CloseMainWindow()}; Get-ChildItem out/acceptance/mtd8* -Name
ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd8.ts -map 0:v:0 -map 0:a:0 -f null - </dev/null >/tmp/mtd8.decode 2>&1 & fy=$!;echo FF=$fy;wait $fy;echo DECODE=$?; wc -c /tmp/mtd8.ts /tmp/mtd8.decode; tr '\r' '\n' < /tmp/mtd8.decode |grep -v '^frame=' |head -12; tail -c 175 /tmp/mtd8.decode
```

- VLC 17772、.229 抓包 2037296、CLI 2037301、监控 2037302。.174 FFmpeg 366014、368930 各 943 帧、退出 0。抓包退出 0，47052 报，过滤器收 47053、内核丢弃 0。输入端口 51440/55036，共 28450 报、1886 个视频 PES 和 452 个 AAC PES，源重启重置五个 PID 的 CC，第 944 帧 PTS 回到 126000、首包间隔 20175294 µs。
- 11:40:02.153 硬解首包 PTS 261000 对应入站第 91 帧，第一段 943−90−2=851，与解码和两级滤镜计数相符。尾部 PTS 1537500 退役，1539000 报 Packet corrupt，invalid_boundary_pes 1。显示等待 848/842，边 28、29 分别丢旧帧 3/9，两口提交、清退计数均 0。
- 11:40:35.967 报 av_reacquisition phase=purging old=1 next=2 transition=1 reason=1，同毫秒音频节点 5 realtime.av_sync.audio.generation_gate 报 InvalidArgument: Locked packet gate discontinuity requires the active generation。任务 failed→retired，CLI 退出 1，workerErrors=1，stalledIntervals=3。保留 MPP client 12 与 cleaning misc group 提示。单核均/峰 39.99/191.67%，150 次 RSS 14820→59844 KiB，工作集峰 61280256 B，载荷 19265 次均释放，峰 12027608 B。按 D6 统计第一代校正 14 样本，原始 −8362 至 7936 ns，滤波 −36 至 5386 ns，首末 5386→621 ns。
- 仅第一段交付。1513 AU，产生、提交和实抓同为 18602，没有发送过期、迟交、超限、WouldBlock 和 CC 跳变。视频 849 个 PES，步长 1500，AAC 664 个，步长 1920。406 个 PCR，实到最大间隔 87002 µs。VLC 9 张图抽查 1/361/541 有变化，901/1441 重复，迟显 16–83 ms 五次，另报 orphaned video window、SetThumbNailClip 0x800706F4，退出 0。离线 FFmpeg 2045460 退出 0，解码 849 帧，无损坏告警。
- D6 解析改为 /tmp/mtd8.pcap。读入站 2043440，在 ports.add(src) 前加 if dst!=61884:continue，视频/音频 PID 改为 256/257、hevc=False，在输出 wire 前增加下行。出站 2044438 只加 if dst!=62020:continue，2045459 再同步写出 /tmp/mtd8.ts。
```python
print('key',[(i+1,u[0]) for i,u in enumerate(units) if any(v[0]&31==5 for v in re.findall(b'\0\0\1(.)',u[1],re.S))][:5])
```

### 2026-12-28 RKMPP 双轨断流仲裁

D8 由同一时钟事件扇出给两道门控，旧逻辑会跨两个时间点分别检查清退状态和活动代次。参考 [GStreamer 事件关联](https://gstreamer.freedesktop.org/documentation/additional/design/seqnums.html)、[清退顺序](https://gstreamer.freedesktop.org/documentation/additional/design/events.html) 与 [FFplay serial](https://www.ffmpeg.org/doxygen/trunk/ffplay_8c_source.html#l00549)，c9a98ce8 复用同步组发布仲裁锁与状态锁，将校验、相同请求去重及关闭旧代次置于同一临界区，锁外通知参与者。去除门控单独观察与同步组副本，不增加队列、线程或媒体引用。非持久组切换中仍拒绝冲突请求，已退役的延迟通知不触发再次清退。错误继续上报，RTP 未来代证据和源排空规则保持。两名独立审查者均对 14bf2278..c9a98ce8 给出源码 PASS，Windows 共用代码，本轮按要求未在 Windows 编译或实测。

2026-12-28 将本地 codex/hdmi-out 的 c9a98ce8 变更 5 文件核对哈希后同步到 .229 /home/tang/MediaTranscode，使用 mtenv on、ffenv on，前缀 /home/tang/ffmpeg-rkmpp-92aec19-pps。为重测 D8 在 out/build/rk-release 重编 media_transcode_realtime_video_cli，PID 2065085，148/148，退出 0。

### 2026-12-28 RKMPP D9 TS/UDP H.264 + AAC → 双 HDMI 离线 + TS/UDP HEVC 2560×1440p60 CBR 12000 kb/s、AAC 48 kHz 双声道 CBR 192 kb/s，重入后仅四帧

```sh
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mtd9-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd9- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
/usr/sbin/tcpdump -i eth0 -s 0 -w /tmp/mtd9.pcap 'udp and ((dst host 192.168.96.122 and dst port 62020) or (src host 192.168.130.174 and dst host 192.168.130.229 and dst port 61884))' </dev/null 2>/tmp/mtd9.cap & tp=$!; echo CAP=$tp; sleep .3; head -2 /tmp/mtd9.cap; date -u +%s.%N
date +%T.%N; /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --output-layout mpegts --output-transport udp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output udp://192.168.96.122:62020 --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-1 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null >/tmp/mtd9.cli 2>&1 & cp=$!; (while ps -p $cp -o pid=,pcpu=,rss=;do grep "Display mode:" /sys/kernel/debug/dri/0/summary >>/tmp/mtd9.mode; sleep .25;done) >/tmp/mtd9.stats & mon=$!; echo CLI=$cp MON=$mon; sleep 1; ss -lunp | grep :61884; grep libavcodec /proc/$cp/maps|head -1; tail -3 /tmp/mtd9.cli|cut -c1-178
for i in 1 2; do if [ "$i" = 2 ]; then sleep 20; fi; date +%T.%N; /usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -map 0:a:0 -r 60 -c:v copy -c:a copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316' </dev/null >/tmp/mtd9.$i 2>&1 & sp=$!; echo FF=$sp; wait $sp; echo RC=$?; date +%T.%N; tail -c 340 /tmp/mtd9.$i; done
if [ "$(readlink /proc/$cp/exe)" = /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli ]; then kill -INT $cp; fi; wait $cp; echo EXIT=$?; sleep 2; if [ "$(readlink /proc/$tp/exe)" = /usr/sbin/tcpdump ]; then kill -INT $tp; wait $tp; echo CAP=$?; fi; wait $mon; ps -p $cp,$mon,$tp -o pid,comm; tail -3 /tmp/mtd9.cap; systemctl is-active lightdm; fuser /dev/video11; echo fuser=$?
$p=Get-Process -Id 35728; if ($p.ProcessName -eq 'vlc' -and (Get-CimInstance Win32_Process -Filter 'ProcessId=35728').CommandLine -like '*mtd9-vlc.log*') {$p.CloseMainWindow()}; Get-ChildItem out/acceptance/mtd9* -Name
ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd9.ts -map 0:v:0 -map 0:a:0 -f null - </dev/null >/tmp/mtd9.decode 2>&1 & fy=$!;echo FF=$fy;wait $fy;echo DECODE=$?; wc -c /tmp/mtd9.ts /tmp/mtd9.decode; tr '\r' '\n' < /tmp/mtd9.decode |grep -v '^frame=' |head -12; tail -c 175 /tmp/mtd9.decode
```

- VLC 35728，.229 抓包 2082286、CLI 2082291、监控 2082292，映射上述 PPS 库 libavcodec.so.62.28.102。.174 FFmpeg 431744、434685 各 943 帧且退出 0。D8 两向解析与 D6 漂移统计只替换文件名。入站解析 2089841、出站 2089829，导出 2090839。实抓 48626 报等于过滤器计数、内核丢 0。入站 28450 报、1886 视频 PES、452 AAC PES，5 个 PID 在重启附近重置 CC。第 944 个视频 PES 回到 126000，实到间隔 20183429 µs，含 SPS/PPS/IDR。旧段 1537500 退役，1539000 报 Packet corrupt，invalid_boundary_pes 2，DTS 126000 < 1539000 out of order。
- 11:53:57.469 发起 1→2，.472 回齐 6 个确认。两口各清退 1 次、代际拒显 0，等待 847/852、边 28/29 丢旧帧 8/3，均无实屏提交。11:53:57.597 第二代命中序号 1 关键帧。第一代硬解 851/851，第二代输入 12、接受 11、产出 4，末接受/产出 PTS 142500/130500，lineage_admission_receive_retries=2502。两级滤镜与编码均为 855 个 DRM 帧，软件帧 0。停止前排队 1096、峰 1228，backpressureItems 57，workerErrors 0，stalledIntervals 10。CLI 保持 waiting_for_encoded_progress，观测结束后 SIGINT，caller_stop 0。保留 MPP client 12、cleaning misc group 提示。
- 单核均/峰 25.36/163.18%，296 次 RSS 4580→73856 KiB，工作集峰 75628544 B。载荷峰 16576157 B，26404 次预留和释放相符。校正记录第一代 14 样本、第二代 10 样本，原始相位 −8362..7936、−9212..9496 ns，滤波 −36..5386、−9212..593 ns，校正 −2..0 和 0 ppm。音频时钟推进未带来连续视频。
- 两代分别产出 1513/7 AU、18604/1575 报，第二代激活前过期 3，首报截止 35941632042、预约采样 35944393878 ns，无等待。总提交 20176 等于实抓，WouldBlock、迟交及超大帧 0。出站端口集合 54624、38461，四个 PID 重置 CC，视频 849+4，AAC 664+3。第 850 帧含 VPS/SPS/PPS/IDR，PTS 跳 1812592，实际间隔 20183002 µs，PCR 最大间隔 609078 µs。VLC 10 图，1/361/721 有变化，1081/1441/1621 重复，PID 0/256 报 TS discontinuity，启动迟显 15–82 ms，重入迟显 19275–19306 ms，另有 orphaned video window、0x800706F4，关闭退出 0。离线 FFmpeg 2090847 解码 853 帧，报 dts=1533000 Packet corrupt 及 timestamp discontinuity，退出码未留存。抓包退出 0，桌面 active。D8 门控错误本轮未复现，重入持续输出失败。

### 2026-12-28 RKMPP 跨段 PES 归属与首代清退

D9 中音频 PID 的 CC 复位晚于首个重入视频，先前逻辑会把跨此边界的完整视频也判为失效。参考 [FFmpeg 逐 PID 检查连续性](https://github.com/FFmpeg/FFmpeg/blob/master/libavformat/mpegts.c#L3042)、[按长度处理 PES](https://github.com/FFmpeg/FFmpeg/blob/master/libavformat/mpegts.c#L1432) 和 [GStreamer 独立处理媒体轨](https://github.com/GStreamer/gstreamer/blob/main/subprojects/gst-plugins-bad/gst/mpegtsdemux/tsdemux.c#L3699-L3760)，在原探测及实时解析路径中仅以 PCR 轨的全组时钟边界清退跨界范围，其余连续性中断局限到本 PID。逐个完整 TS 载荷跟踪分片 PES 头，定长收齐即闭合，早到下一包头、超长及确认受损的数据保留失效证据。未声明长度的视频仍按下一起点闭合。首代校准及迟到数据共用原 PCR 边界，保留计数和硬上限，不加媒体队列或线程。独立双审指出定长闭合、首代迟到包和短头跨包遗漏，d1e8fa53 至 bedaff52 修订后两人对 7c3fd2d4..bedaff52 均给出源码 PASS。连续中断下首个损坏偏移量、单独 PCR PID 和极短起始片段的实流覆盖仍待补齐。Windows 复用同一链路，按本轮要求未在该平台编译。

2026-12-28 本地 codex/hdmi-out 变更逐次核对哈希同步到 .229 /home/tang/MediaTranscode，mtenv on、ffenv on，前缀 /home/tang/ffmpeg-rkmpp-92aec19-pps。为复现并修正 D9，616439c9 在 out/build/rk-release 重编 media_transcode_realtime_video_cli，PID 2110557，155/155，退出 0。审查修订后同步 bedaff52，在同目录重编同目标，PID 2151851，155/155，退出 0。

### 2026-12-28 RKMPP D10 TS/UDP H.264 + AAC → 双 HDMI 离线 + TS/UDP HEVC 2560×1440p60 CBR 12000 kb/s、AAC 48 kHz 双声道 CBR 192 kb/s，恢复解码、重入发包不通过

```sh
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mtd10-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd10- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
/usr/sbin/tcpdump -i eth0 -s 0 -w /tmp/mtd10.pcap 'udp and ((dst host 192.168.96.122 and dst port 62020) or (src host 192.168.130.174 and dst host 192.168.130.229 and dst port 61884))' </dev/null 2>/tmp/mtd10.cap & tp=$!; echo CAP=$tp; sleep .3; head -2 /tmp/mtd10.cap; date -u +%s.%N
date +%T.%N; /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --output-layout mpegts --output-transport udp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output udp://192.168.96.122:62020 --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-1 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null >/tmp/mtd10.cli 2>&1 & cp=$!; (while ps -p $cp -o pid=,pcpu=,rss=;do grep "Display mode:" /sys/kernel/debug/dri/0/summary >>/tmp/mtd10.mode; sleep .25;done) >/tmp/mtd10.stats & mon=$!; echo CLI=$cp MON=$mon; sleep 1; ss -lunp | grep :61884; grep libavcodec /proc/$cp/maps|head -1; tail -3 /tmp/mtd10.cli|cut -c1-178
for i in 1 2; do if [ "$i" = 2 ]; then sleep 20; fi; date +%T.%N; /usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -map 0:a:0 -r 60 -c:v copy -c:a copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316' </dev/null >/tmp/mtd10.$i 2>&1 & sp=$!; echo FF=$sp; wait $sp; echo RC=$?; date +%T.%N; tail -c 340 /tmp/mtd10.$i; done
if [ "$(readlink /proc/$cp/exe)" = /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli ]; then kill -INT $cp; fi; wait $cp; echo EXIT=$?; sleep 2; if [ "$(readlink /proc/$tp/exe)" = /usr/sbin/tcpdump ]; then kill -INT $tp; wait $tp; echo CAP=$?; fi; wait $mon; ps -p $cp,$mon,$tp -o pid,comm; tail -3 /tmp/mtd10.cap; systemctl is-active lightdm; fuser /dev/video11; echo fuser=$?
$p=Get-Process -Id 28824; if ($p.ProcessName -eq 'vlc' -and (Get-CimInstance Win32_Process -Filter 'ProcessId=28824').CommandLine -like '*mtd10-vlc.log*') {$p.CloseMainWindow()}; Get-ChildItem out/acceptance/mtd10* -Name
ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd10.ts -map 0:v:0 -map 0:a:0 -f null - </dev/null >/tmp/mtd10.decode 2>&1 & fy=$!;echo FF=$fy;wait $fy;echo DECODE=$?; wc -c /tmp/mtd10.ts /tmp/mtd10.decode; tr '\r' '\n' < /tmp/mtd10.decode |grep -v '^frame=' |head -12; tail -c 175 /tmp/mtd10.decode
```

- VLC 28824，.229 抓包 2172556、CLI 2172563、监控 2172564，映射上述 PPS 版 libavcodec.so.62.28.102。.174 FFmpeg 554011、556964 各 943 帧，退出 0。D8 入站解析 2185531、出站 2185968、导出 2186903 及 D6 漂移统计只替换文件名。抓包退出 0，67118 报与过滤器计数相同，内核丢 0。入站 28450 报、1886 视频和 452 AAC PES。5 个 PID 重置 CC，视频第 944 帧含 SPS/PPS/IDR，实到间隔 20161471 µs。12:18:47.605 清退旧 PES 1537500，1539000 报 Packet corrupt，DTS 126000 < 1539000 out of order。invalid_boundary_pes 由 2 变为 1，首证据偏移 17031860，保留第二段头部。
- 12:18:47.610 开始 1→2，.613 回齐 6 个确认，.739 命中第 1 个视频关键帧，12:18:48.197 media_resumed。两代分别接受并交付硬解 851 和 941，最后 PTS 1536000，lineage_admission_receive_retries=0，两级滤镜和编码各 1792 DRM 帧、软件帧 0。HDMI 两口各清退 1 次、代际拒显 0，等待 1787/1788、边 28/29 丢旧帧 5/4，实屏提交 0。
- 12:19:16.059 回 waiting_for_input，确认等待后 SIGINT，caller_stop 0。保留关闭时 MpegTsDemuxNode Cancelled: FFmpegNodeRuntime output channel closed、MPP client 12 和 cleaning misc group。workerErrors 0、stalledIntervals 7、排队峰 229，单核均/峰 39.54/196.86%，273 次 RSS 8924→59240 KiB，工作集峰 60661760 B。载荷峰 12303596 B、44233 次预留和释放相符。两代校正 14/15 样本，原始 −8362..7936、−9212..9637 ns，滤波 −36..5386、−9212..735 ns，各 −2..0 ppm。
- 首代源释放从 1618521132 重新锚定到 1730989978 ns，第二代释放和激活同为 35977641364 ns。第二代首报 release 35794308029、deadline 35877641364、采样 35880666583 ns，未等候已超 3025219 ns。首视频初始 254364 B，最小服务时间 41567360 ns，完成 4 个前缀后还剩 6956 B 已过期。两代产出 1513/1673 AU、18602/20079 报，过期未提交 13（激活前 9、后 4）、迟交 1、请求视频恢复 1，WouldBlock、超大帧 0。38668 次提交与实抓一致。
- 出站端口 42316、45799，视频 849+939，AAC 664+734。第 850 帧含 VPS/SPS/PPS/IDR，PTS 跳 1810199，实到间隔 20160150 µs。四个 PID 的 CC 重置有中断指示，第 18792 个报视频 PID 257 再跳一次且无指示。PCR 最大实到间隔 583020 µs。VLC 13 张图抽查 1/541/901/1261/1621/1981/2161 两段有变化。报 libdvbpsi PID 0/256 discontinuity、视频 0x9 instead of 0x8、启动迟显 20–87 ms、重入 19242–19420 ms、More than 11 late frames、orphaned video window、0x800706F4，退出 0。离线 FFmpeg 2186911 解码 1788 帧并退出 0，报视频 dts=1533000 及 NOPTS Packet corrupt、timestamp discontinuity。桌面 active。
- 2189058 复用出站解析，将 CC 异常追加语句和 PID 打印语句分别换为下列两行。
```python
errors.append((pid,len(units),dgrams,bool(t[3]&32 and t[4] and t[5]&128)))
print('pids',list(last));print('pcr100ms',[(i,b[0]-a[0],b[1]-a[1],a[0]-times[0]) for i,(a,b) in enumerate(zip(pcr,pcr[1:])) if b[0]-a[0]>100000][:9])
```

### 2026-12-28 RKMPP 共享音视频激活时序

D10 第二代首个 TS 报文的截止时刻等于激活主时钟减去传输提前量，尚未预约便已过期。参照 [GStreamer 时延补偿](https://gstreamer.freedesktop.org/documentation/additional/design/latency.html)、[同步与时钟](https://gstreamer.freedesktop.org/documentation/additional/design/synchronisation.html)、[FFmpeg 复用时间约束](https://github.com/FFmpeg/FFmpeg/blob/master/libavformat/mpegtsenc.c#L1338) 和 [RFC 2250](https://www.rfc-editor.org/rfc/rfc2250.html)，86dd70e2 在协议产品确定后，将共享组采集协调和首次重锚绑定到同一 activationOutputLead。TS 按传输提前量加协议准备与启动预滚中的较大值，分离 RTP 的 senderLead 继续按部署事实独立校验，RTSP 仍由复用准备时间主导。构图前校验两节点，未改工作线程、载荷所有权、队列、发包限速和超时策略。Windows 使用共享实现，本轮未在 Windows 编译。

2026-12-28 本地 codex/hdmi-out 86dd70e2 的 3 个文件核对哈希同步到 .229 /home/tang/MediaTranscode。在 mtenv on、ffenv on 下使用 /home/tang/ffmpeg-rkmpp-92aec19-pps，为复测 D10 在 out/build/rk-release 重编 media_transcode_realtime_video_cli，PID 2199518，5/5，退出 0。两名独立审查者对 ff81b62c..86dd70e2 均给出源码 PASS，重入处理积压仍可能消耗协议准备窗口。

### 2026-12-28 RKMPP D11 TS/UDP H.264 + AAC → 双 HDMI 离线 + TS/UDP HEVC 2560×1440p60 CBR 12000 kb/s、AAC 48 kHz 双声道 CBR 192 kb/s，重入发送未复现过期、VLC 有告警

```sh
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mtd11-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd11- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance udp://@:62020
/usr/sbin/tcpdump -i eth0 -s 0 -w /tmp/mtd11.pcap 'udp and ((dst host 192.168.96.122 and dst port 62020) or (src host 192.168.130.174 and dst host 192.168.130.229 and dst port 61884))' </dev/null 2>/tmp/mtd11.cap & tp=$!; echo CAP=$tp; sleep .3; head -2 /tmp/mtd11.cap; date -u +%s.%N
date +%T.%N; /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --output-layout mpegts --output-transport udp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --output udp://192.168.96.122:62020 --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-1 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null >/tmp/mtd11.cli 2>&1 & cp=$!; (while ps -p $cp -o pid=,pcpu=,rss=;do grep "Display mode:" /sys/kernel/debug/dri/0/summary >>/tmp/mtd11.mode; sleep .25;done) >/tmp/mtd11.stats & mon=$!; echo CLI=$cp MON=$mon; sleep 1; ss -lunp | grep :61884; grep libavcodec /proc/$cp/maps|head -1; tail -3 /tmp/mtd11.cli|cut -c1-178
for i in 1 2; do if [ "$i" = 2 ]; then sleep 20; fi; date +%T.%N; /usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -map 0:a:0 -r 60 -c:v copy -c:a copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316' </dev/null >/tmp/mtd11.$i 2>&1 & sp=$!; echo FF=$sp; wait $sp; echo RC=$?; date +%T.%N; tail -c 340 /tmp/mtd11.$i; done
if [ "$(readlink /proc/$cp/exe)" = /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli ]; then kill -INT $cp; fi; wait $cp; echo EXIT=$?; sleep 2; if [ "$(readlink /proc/$tp/exe)" = /usr/sbin/tcpdump ]; then kill -INT $tp; wait $tp; echo CAP=$?; fi; wait $mon; ps -p $cp,$mon,$tp -o pid,comm; tail -3 /tmp/mtd11.cap; systemctl is-active lightdm; fuser /dev/video11; echo fuser=$?
$p=Get-Process -Id 29156; if ($p.ProcessName -eq 'vlc' -and (Get-CimInstance Win32_Process -Filter 'ProcessId=29156').CommandLine -like '*mtd11-vlc.log*') {$p.CloseMainWindow()}; Get-ChildItem out/acceptance/mtd11* -Name
ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd11.ts -map 0:v:0 -map 0:a:0 -f null - </dev/null >/tmp/mtd11.decode 2>&1 & fy=$!;echo FF=$fy;wait $fy;echo DECODE=$?; wc -c /tmp/mtd11.ts /tmp/mtd11.decode; tr '\r' '\n' < /tmp/mtd11.decode |grep -v '^frame=' |head -12; tail -c 175 /tmp/mtd11.decode
```

- VLC 29156，.229 抓包 2202762、CLI 2202828、监控 2202829，映射上述 PPS 版 libavcodec.so.62.28.102。.174 FFmpeg 586342、589301 各 943 帧，退出 0。D8 入站 2209043、D10 出站 2209046、导出 2210026 及 D6 漂移只换文件名。抓包退出 0，67521 报与过滤器计数相等，内核丢 0。入站 28450 报、1886 视频和 452 AAC PES，重入跨 20174172 µs，5 个 PID 重置 CC，第 944 帧含 SPS/PPS/IDR。保留输入 DTS 126000 < 1539000 out of order、1539000 Packet corrupt，清退 1537500，invalid_boundary_pes=1，首证据偏移 17101796。
- 12:25:21.186 发起 1→2，.188 回齐 6 个确认，.317 命中首帧，.781 media_resumed。首代源释放从 1741586400 重锚到 1765624501 ns，第二代释放与激活同为 36109883893 ns。两代硬解接受及交付 851/941、末 PTS 1536000、lineage_admission_receive_retries 0，两级滤镜及编码各 1792 DRM 帧，软件帧 0。HDMI 两口各清退 1 次、代际拒显 0，等待 1784/1782、边 28/29 丢旧帧 8/10，实屏提交 0。
- 12:25:49.651 回 waiting_for_input，确认后 SIGINT，caller_stop 0。保留关闭时 MpegTsDemuxNode Cancelled: FFmpegNodeRuntime output channel closed、MPP client 12、cleaning misc group。workerErrors 0、stalledIntervals 7、排队峰 221。单核均/峰 40.49/183.96%，280 次 RSS 3352→60648 KiB，工作集峰 62103552 B。载荷峰 12182786 B、40398 次预留与释放相符。两代校正 14/15 样本，原始 −8362..7936、−9212..9637 ns，滤波 −36..5386、−9212..735 ns，各 −2..0 ppm。
- 两代产生 1513/1673 AU、18602/20469 报。总提交 39071 与实抓一致，过期、迟交、WouldBlock、超大帧、请求视频恢复均 0。出站端口 57102、38879，视频 849+939、AAC 664+734，视频第 850 帧带 VPS/SPS/PPS/IDR，PTS 跳 1818983，实到间隔 20211495 µs。PCR 跨清退最大间隔 597350 µs。视频 PID 257 首先发送仅含适配字段的 PCR 包（TS 序号从 0 起算 118627，CC 15、标志 0x90），随后第 118634 包首载荷 CC 0。四个 PID 首次复位均有中断指示，未见额外 CC 跳变。补查命令如下。
```sh
python3 - <<'PY'
import os
print('reader',os.getpid())
seen={}
at=None
with open('/tmp/mtd11.ts','rb') as f:
 for j,t in enumerate(iter(lambda:f.read(188),b'')):
  assert len(t)==188 and t[0]==71
  pid=int.from_bytes(t[1:3],'big')&8191
  af=t[5] if t[3]&32 and t[4] else 0
  if af&128 and not at:at=j;print('before',seen)
  if at and j-at<20:print(j,pid,t[3]&15,t[3]>>4,hex(af),bool(t[1]&64))
  seen[pid]=(j,t[3]&15,hex(af))
PY
```
- 离线 FFmpeg 2210041 解码 1788 帧退出 0，报 timestamp discontinuity ±20178923，未见 D10 的出站损坏提示。VLC 14 图抽查 1/541/1081/1441/1801/2161/2341 两段有变化，最后两张重复。启动迟显 13–80 ms，重入 19294–19329 ms，收尾 23942–24006 ms。保留 PID 0/256 libdvbpsi discontinuity、More than 11 late frames、orphaned video window、0x800706F4，退出 0。桌面 active。仅证实本次重入发送的改善，未判完整链路或 HDMI 实屏通过。

### 2026-12-28 RKMPP D12 TS/UDP H.264 + AAC → 双 HDMI 离线 + TS/RTP HEVC 2560×1440p60 CBR 12000 kb/s、AAC 48 kHz 双声道 CBR 192 kb/s，重入时发送源端口改变

```sh
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mtd12-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd12- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62020
/usr/sbin/tcpdump -i eth0 -s 0 -w /tmp/mtd12.pcap 'udp and ((dst host 192.168.96.122 and dst portrange 62020-62021) or (src host 192.168.130.174 and dst host 192.168.130.229 and dst port 61884))' </dev/null 2>/tmp/mtd12.cap & tp=$!; echo CAP=$tp; sleep .3; head -2 /tmp/mtd12.cap; date -u +%s.%N
date +%T.%N; /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --output-layout mpegts --output-transport rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --rtp-host 192.168.96.122 --rtp-port 62020 --sdp /tmp/mtd12.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-1 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null >/tmp/mtd12.cli 2>&1 & cp=$!; (while ps -p $cp -o pid=,pcpu=,rss=;do grep "Display mode:" /sys/kernel/debug/dri/0/summary >>/tmp/mtd12.mode; sleep .25;done) >/tmp/mtd12.stats & mon=$!; echo CLI=$cp MON=$mon; sleep 1; ss -lunp | grep :61884; grep libavcodec /proc/$cp/maps|head -1; tail -3 /tmp/mtd12.cli|cut -c1-178
for i in 1 2; do if [ "$i" = 2 ]; then sleep 20; fi; date +%T.%N; /usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -map 0:a:0 -r 60 -c:v copy -c:a copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316' </dev/null >/tmp/mtd12.$i 2>&1 & sp=$!; echo FF=$sp; wait $sp; echo RC=$?; date +%T.%N; tail -c 340 /tmp/mtd12.$i; done
if [ "$(readlink /proc/$cp/exe)" = /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli ]; then kill -INT $cp; fi; wait $cp; echo EXIT=$?; sleep 2; if [ "$(readlink /proc/$tp/exe)" = /usr/sbin/tcpdump ]; then kill -INT $tp; wait $tp; echo CAP=$?; fi; wait $mon; ps -p $cp,$mon,$tp -o pid,comm; tail -3 /tmp/mtd12.cap; systemctl is-active lightdm; fuser /dev/video11; echo fuser=$?
$p=Get-Process -Id 9696; if ($p.ProcessName -eq 'vlc' -and (Get-CimInstance Win32_Process -Filter 'ProcessId=9696').CommandLine -like '*mtd12-vlc.log*') {$p.CloseMainWindow()}; Get-ChildItem out/acceptance/mtd12* -Name
ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd12.ts -map 0:v:0 -map 0:a:0 -f null - </dev/null >/tmp/mtd12.decode 2>&1 & fy=$!;echo FF=$fy;wait $fy;echo DECODE=$?; wc -c /tmp/mtd12.ts /tmp/mtd12.decode; tr '\r' '\n' < /tmp/mtd12.decode |grep -v '^frame=' |head -12; tail -c 175 /tmp/mtd12.decode
```

- 复用 D11 的 86dd70e2，VLC 9696，.229 抓包 2217576、CLI 2217581、监控 2217582，映射 PPS 库 libavcodec.so.62.28.102。.174 FFmpeg 605932、608855 各 943 帧，退出 0。D8 入站 2223560，D11 出站 2223558、导出 2224388 改为 rtp=True，TS 标志检查 2225998 和 D6 漂移只换文件名。实抓 67453，过滤器 67454，内核丢 0，抓包退出 0。保留 1 报差异，实抓入站 28450、出站 RTP 38985 和 RTCP 18 可逐数对账。输入视频 1886、音频 452，5 个 PID 重置 CC，第 944 帧含 SPS/PPS/IDR，实到间隔 20177977 µs。保留输入 DTS 126000 < 1539000 out of order、1539000 Packet corrupt，清退 1537500，invalid_boundary_pes 1，首证据偏移 17101796。
- 12:29:21.664 发起 1→2，.666 回齐 7 个确认，.797 命中首帧，12:29:22.495 media_resumed。第二代主时钟释放 36112146576 ns。两代接受并交付硬解 851/941，最后 PTS 1536000，lineage_admission_receive_retries 0，双滤镜、编码各 1792 DRM 帧，软件帧 0。HDMI 各清退 1 次、代际拒显 0，等待 1780/1783、边 28/29 丢旧帧 12/9，实屏提交 0。
- 12:29:50.115 回 waiting_for_input，确认后 SIGINT，caller_stop 0。保留关闭时 MpegTsDemuxNode Cancelled: FFmpegNodeRuntime output channel closed、MPP client 12、cleaning misc group。workerErrors 0、stalledIntervals 7、排队峰 224，单核均/峰 44.15/194.92%，269 次 RSS 4084→63644 KiB，报告工作集峰 62742528 B，采样范围不同。载荷峰 12259542 B、40473 次预留与释放相符。两代校正 14/15 样本，原始 −8362..7936、−9212..9637 ns，滤波 −36..5386、−9212..735 ns，各 −2..0 ppm。
- 两代 1513/1673 AU、18602/20383 个媒体报。提交 39003 与实抓出站一致，无过期、迟交、WouldBlock、超大帧或视频恢复请求。视频 849+939、AAC 664+734。第 850 帧带 VPS/SPS/PPS/IDR，PTS 跳 1820690，实到间隔 20231317 µs。四个 PID 的 CC 重置均有指示（视频 TS 序号 118627，CC 15、标志 0x90），无额外跳变。PCR 最大实到间隔 625708 µs。离线 FFmpeg 2224552 解码 1788 帧，退出 0，报 timestamp discontinuity 20197889、−20197889、20197890，未见损坏提示。VLC 13 图抽查 1/541/1081/1261/1621/1981/2161 两段有变化，启动迟显 22–89 ms、重入 19312–19362 ms。保留 PID 0/256 libdvbpsi discontinuity、More than 11 late frames、orphaned video window、0x800706F4，退出 0。桌面 active。
- SDP 版本 1→2，MP2T/90000、SSRC 1289210479 不变。序号 8962→47946 无跳号，RTP 时间戳不回退，最大间隔 624835 µs。重入从序号 27564 起 RTP 源端口 48795→42157，RTCP 50900→58258，各 9 个 SR+SDES，18 个 SR 包计数均与当时实抓相符。根据 [RFC 3550 §8.2](https://www.rfc-editor.org/rfc/rfc3550.html#section-8.2)，保留同一 SSRC 而变更地址有被误识别为环路的互通风险。本次 VLC 仍出图，未证实该风险导致迟显，不判完整验收。2224361 使用下列命令去掉 3 行 SR 单项打印分支，2228593 执行全文。
```sh
python3 - <<'PY'
import os,struct,collections,re
print('reader',os.getpid())
f=open('/tmp/mtd12.pcap','rb')
assert f.read(4)==bytes.fromhex('d4c3b2a1')
f.read(20)
rtp=True
hevc=True
audio=[];skew=[];ports=set();seq=[];dgrams=0;last={};errors=[];units=[];pcr=[];times=[]
media={};control=collections.Counter();changes=[];prior=None
while True:
 h=f.read(16)
 if not h:break
 s,u,n,w=struct.unpack('<IIII',h)
 a=f.read(n)
 assert n==w and a[12:14]==b'\x08\x00'
 i=14+4*(a[14]&15)
 src,dst,size=struct.unpack_from('!HHH',a,i)
 b=a[i+8:i+size]
 if dst==62020:
  assert len(b)>=12 and b[0]==128 and b[1]&127==33
  sn,stamp,ssid=struct.unpack_from('!HII',b,2)
  if prior!=(src,ssid):changes.append((src,sn,stamp,ssid));prior=(src,ssid)
  media.setdefault(ssid,[]).append((s*1000000+u,sn,stamp))
 elif dst==62021:
  while b:
   sz=4*(int.from_bytes(b[2:4],'big')+1)
   assert sz<=len(b) and sz>=8
   if b[1]==200:
    stream=media.get(int.from_bytes(b[4:8],'big'),[])
    print('sr',src,struct.unpack_from('!III',b,16),len(stream),stream[-1][2] if stream else None)
   control[src,b[1],int.from_bytes(b[4:8],'big')]+=1
   b=b[sz:]
print('changes',changes[:8],'RTCP',control)
for key,rows in media.items():
 pairs=list(zip(rows,rows[1:]))
 print(key,len(rows),rows[0],rows[-1],'seqbreaks',sum((b[1]-a[1])%65536!=1 for a,b in pairs),'max us',max((b[0]-a[0] for a,b in pairs),default=0),'timestamp back',sum((b[2]-a[2])%4294967296>2147483647 for a,b in pairs))
PY
```

### 2026-12-28 RKMPP D13 HDMI IN 1920×1080p60 + PCM → 双 HDMI 离线 + TS/RTP HEVC 1920×1080p60 CBR 12000 kb/s、AAC 48 kHz 双声道 CBR 192 kb/s，分口接收耗时

- D7 只有采集及提交计数。按 [V4L2](https://docs.kernel.org/userspace-api/media/v4l/vidioc-qbuf.html) 和 [GStreamer latency](https://gstreamer.freedesktop.org/documentation/coretracers/latency.html)，从 DQBUF 成功后取主机单调时刻，保留原媒体时钟。经过 RGA、共享帧和克隆至代际授权后的显示节点，调用适配器前统计 sink；真实 [DRM atomic](https://docs.kernel.org/gpu/drm-kms.html) 成功返回或 [DXGI Present](https://learn.microsoft.com/en-us/windows/win32/api/dxgi/nf-dxgi-idxgiswapchain-present) 返回 S_OK 单列接受，排除试提交和解绑，后续清退结果独立。两种返回语义都不能证明屏幕出光。
- 每口 [HdrHistogram](https://github.com/HdrHistogram/HdrHistogram/blob/master/src/main/java/org/HdrHistogram/AbstractHistogram.java) 两位有效数字整数桶，秩向上取整，桶上界限于实际最大。均值与最大值使用原样本。节点线程写入，[OpenTelemetry](https://github.com/open-telemetry/opentelemetry-cpp/blob/main/sdk/src/metrics/aggregation/histogram_aggregation.cc) 式锁内快照、锁外统计与输出。不扩展媒体队列，不缓存像素。每节点内嵌 7296 × 8 B 桶，诊断关闭时仍常驻，汇总时另有同量级栈快照，既有图媒体账本未单列节点诊断对象。两名独立审查者对 ace989a7..7f9e64f4 源码均 PASS。Windows 本轮未编译。HDMI 处理上限尚未配置，网络驻留 100 ms 不替代该契约。
- 当日本地功能分支增量核对散列后同步至 .229 /home/tang/MediaTranscode，mtenv 与 ffenv on，基础库 /home/tang/ffmpeg-rkmpp-92aec19-pps，原目录 out/build/rk-release，产物同目录 media_transcode_realtime_video_cli。29f8ae76 增加采集时刻，2250264 退出 0。7f9e64f4 增加平台回执及统计，2277021 链接失败，DrmFramePresenter.cpp 源时间 12:38:59 早于旧对象 12:44:23，旧 present 签名未重编。对核对一致的 18 个变更文件刷新修改时刻后原目录重编 2280276 退出 0。CLI 映射 libavcodec.so.62.28.102。

```sh
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mtd13-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd13- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62020
/usr/sbin/tcpdump -i eth0 -s 0 -w /tmp/mtd13.pcap 'udp and dst host 192.168.96.122 and dst portrange 62020-62021' </dev/null 2>/tmp/mtd13.cap & tp=$!; echo CAP=$tp; sleep .3; head -2 /tmp/mtd13.cap; date -u +%s.%N
t=1798433305; d=$((t-$(date +%s))); if [ "$d" -gt 0 ]; then sleep $d; fi; date +%T.%N; /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host 192.168.96.122 --rtp-port 62020 --sdp /tmp/mtd13.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-1 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null >/tmp/mtd13.cli 2>&1 & cp=$!; (while ps -p $cp -o pid=,pcpu=,rss=;do grep "Display mode:" /sys/kernel/debug/dri/0/summary >>/tmp/mtd13.mode; sleep .25;done) >/tmp/mtd13.stats & mon=$!; echo CLI=$cp MON=$mon; sleep 3; grep completed_commits /tmp/mtd13.cli|tail -1; tail -1 /tmp/mtd13.stats; grep libavcodec /proc/$cp/maps|head -1; tail -2 /tmp/mtd13.cli|cut -c1-178
t=1798433303; d=$((t-$(date +%s))); if [ "$d" -gt 0 ]; then sleep $d; fi; for i in 1 2; do if [ "$i" = 2 ]; then sleep 8; fi; date +%T.%N; runuser -u firefly -- env DISPLAY=:0 XDG_RUNTIME_DIR=/run/user/$(id -u firefly) mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishan.mp4 >/tmp/mtd13.$i 2>&1 & sp=$!; sleep .4; echo RUN=$sp; pgrep -P $sp -a; wait $sp; echo RC=$?; date +%T.%N; tail -c 140 /tmp/mtd13.$i; done
if [ "$(readlink /proc/$cp/exe)" = /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli ]; then kill -INT $cp; fi; wait $cp; echo EXIT=$?; sleep 2; if [ "$(readlink /proc/$tp/exe)" = /usr/sbin/tcpdump ]; then kill -INT $tp; wait $tp; echo CAP=$?; fi; wait $mon; ps -p $cp,$mon,$tp -o pid,comm; tail -3 /tmp/mtd13.cap; systemctl is-active lightdm; fuser /dev/video11; echo fuser=$?
$p=Get-Process -Id 11448; if ($p.ProcessName -eq 'vlc' -and (Get-CimInstance Win32_Process -Filter 'ProcessId=11448').CommandLine -like '*mtd13-vlc.log*') {$p.CloseMainWindow()}; Get-ChildItem out/acceptance/mtd13* -Name
ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd13.ts -map 0:v:0 -map 0:a:0 -f null - </dev/null >/tmp/mtd13.decode 2>&1 & fy=$!;echo FF=$fy;wait $fy;echo DECODE=$?; wc -c /tmp/mtd13.ts /tmp/mtd13.decode; tr '\r' '\n' < /tmp/mtd13.decode |grep -v '^frame=' |head -12; tail -c 175 /tmp/mtd13.decode
```

- .174 以 1920×1080p60 双屏镜像输出，水扇原片 2560×1440p60 两次独立完整播放，runuser/mpv 702273/702278、705915/705920，退出均 0，保留缺 libvdpau_rockchip.so。CLI 2285136 在首段开始后加入，监控 2285137；采集锁定 1080p60，PCM S16_LE 双声道 44100 Hz，周期 256。两口 disconnected，未停桌面。采集出队 3318，池 4，峰值租用 1，序号中断 0。编码 DRM PRIME 3296、软件帧 0。停止汇总 HDMI-A-1 收到 3294，均值/最大 12010156/541013037 ns；A-2 收到 3300，12400666/541022079 ns。两口缺测与无效时间 0，接受与接受耗时样本 0。无屏幕出光、分位数或热插拔结论。
- 188 次 RSS 3304→35204 KiB。CLI 单核均值/峰值 77.60%/134.01%，工作集 28659712→峰值 36048896 B，图内峰值 111152203 B、127 对象，82389 次预留全部释放。D6 统计脚本改为 mtd13，56 点原相位 −9921 至 9779 ns，滤波 −7512 至 617 ns，末值 −286 ns，伸缩 0–3 ppm，无恢复。两次 mpv 退出后 HDMI IN 仍为桌面实信号，核对后主动 SIGINT，caller_stop 退出 0。保留 CaptureInputNode 的 Cancelled: FFmpegNodeRuntime output channel closed、封装 aborted、边 22/23 丢 23/17、编码包推/弹 25988/25951，workerErrors=0。保留 client 12 driver is not ready! 与 mpp_buffer_service_deinit cleaning misc group。
- 生成媒体 36541，提交 36540，控制 14，过期未提交、迟交、WouldBlock 均 0。抓包 2284272 退出 0，过滤及实收 36554，内核丢 0。D12 出站解析 2289819、RTP/RTCP 2289818、导出 2290797 仅替换文件名前缀。媒体源端口 56791，SSRC 1289210479，RTP 8962→45501 连续，时间戳无回退，最大报间隔 48231 µs。控制 52868 上 SR/SDES 各 14。TS CC 无断，PCR 657 个、最大实到间隔 87706 µs。AAC 2561 PES，步长均 1920。视频仅 1801 PES，1799 步 1500，一步 900000，实到间隔 9999969 µs，跳转后 NAL 32/33/34/19。
- 842 号起送时 221840 B 至少需 36576000 ns，仅余 28651498 ns。961 号随机访问帧 1058478 B，最少 822 报需 178341120 ns，超过 100 ms。超大 12、窗口不足 1、缺参考 1467，序号连续不能证明视频连续。VLC 11448 退出 0，12 图抽看两段水扇和桌面，迟到 13–80 ms 和 9067–9085 ms，More than 11 late frames, dropping frame，另见 up-sampling、orphaned video window、SetThumbNailClip 0x800706F4。离线 TS 42790492 B，FFmpeg 2290812 退出 0 解 1801 帧，无解码损坏报告。视频连续性失败，非完整验收。

### 2026-12-28 RKMPP D14 HDMI IN 1920×1080p60 原始视频 → 双 HDMI 直显离线等待，TS/UDP H.264 2560×1440p60 原流争用 A-2，均不编码，码率与 RC 不适用

```sh
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-direct --input-type hdmi --input /dev/video11 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-1 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null >/tmp/mtd14.cli 2>&1 & cp=$!; (while ps -p $cp -o pid=,pcpu=,rss=;do grep "Display mode:" /sys/kernel/debug/dri/0/summary >>/tmp/mtd14.mode; sleep .25;done) >/tmp/mtd14.stats & mon=$!; echo PID=$cp MON=$mon; sleep 2; grep completed_commits /tmp/mtd14.cli|tail -2; tail -1 /tmp/mtd14.stats; grep libavcodec /proc/$cp/maps|head -1; tail -3 /tmp/mtd14.cli |cut -c1-152; ls -l /proc/$cp/fd|grep HDMI
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-ts-direct --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null >/tmp/mtd14.net.cli 2>&1 & xp=$!; (while ps -p $xp -o pid=,pcpu=,rss=;do grep "Display mode:" /sys/kernel/debug/dri/0/summary >>/tmp/mtd14.net.mode; sleep .25;done) >/tmp/mtd14.net.stats & xm=$!; echo PID=$xp MON=$xm; sleep 1; grep completed_commits /tmp/mtd14.net.cli|tail -2; tail -1 /tmp/mtd14.net.stats; grep libavcodec /proc/$xp/maps|head -1; tail -3 /tmp/mtd14.net.cli |cut -c1-152; echo PRIMARY=$cp MON=$mon; ss -unlp |grep ':61884 '
runuser -u firefly -- env DISPLAY=:0 XDG_RUNTIME_DIR=/run/user/$(id -u firefly) mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishan.mp4 </dev/null >/tmp/mtd14.1 2>&1 & sp=$!; /usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -map 0:a:0 -r 60 -c:v copy -c:a copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316' </dev/null >/tmp/mtd14.net 2>&1 & fp=$!; sleep .4; echo RUN=$sp FF=$fp; pgrep -a -P $sp;wait $fp; echo FFRC=$?; wait $sp; echo MPVRC=$?; tail -c 260 /tmp/mtd14.net;tail -c 180 /tmp/mtd14.1
echo PID=$cp PID2=$xp; tail -4 /tmp/mtd14.net.cli |cut -c1-242; grep presentation_latency /tmp/mtd14.cli |tail -2; ps -p $cp,$xp -o pid,pcpu,rss,etime; grep " $cp " /proc/locks;grep . /sys/class/drm/*HDMI*/status
wait $xp; echo CONFLICT=$?; wait $xm; tail -9 /tmp/mtd14.net.cli|cut -c1-274;awk 'NR==1{o=$3} {if($2>a)a=$2;if($3>b)b=$3} END{print NR,o,b,$3,a,$2}' /tmp/mtd14.net.stats; grep completed_commits /tmp/mtd14.cli|tail -2; stat -Lc '%i %n' /sys/class/drm/card0-HDMI-A-{1,2}
date +%T; ps -p $cp -o pid,pcpu,rss,etime;grep completed_commits /tmp/mtd14.cli|tail -2; if [ "$(readlink /proc/$cp/exe)" = /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli ]; then kill -INT $cp; fi; wait $cp; echo EXIT=$?; wait $mon; grep " $cp " /proc/locks; ps -p $cp,$mon -o pid,comm; systemctl is-active lightdm; fuser /dev/video11; echo fuser=$?; ss -unlp|grep 61884
```

- 复用 D13 的 7f9e64f4 和库。主 CLI 2298360、监控 2298361，.174 runuser/mpv 725103/725109 在 1080p60 桌面播放水扇，退出 0，保留缺 libvdpau_rockchip.so。采集出队 3321，槽 4、峰值租用 1、序号中断 0；两边各推弹 3320，无队列丢弃，两口均 disconnected。到节点 A-1 均值/最大 10563573/36561799 ns，A-2 为 10589041/36569091 ns。缺测、无效、平台接受均 0。
- 争用 CLI 2299010、监控 2299011，确认 UDP 61884 后 .174 FFmpeg 725104 发原片 943 帧，TS 9171 kb/s，退出 0。h264_rkmpp 完成探测，重放准备 3 包，184091 B，预检按预期 WouldBlock: HDMI port_id=/sys/devices/platform/display-subsystem/HDMI-A-2 HDMI port already reserved，退出 1。39 次采样 RSS 3356→峰值 53136→23824 KiB，累计单核峰值 3.0%。主进程保持目录 FD 17/18，inode 29674/29694 的两把排他 FLOCK 均归主进程。冲突后两路仍从 1557 增至 3320。两 CLI 保留 client 12 driver is not ready!。
- 主进程复用 D6 采样汇总换 mtd14，188 点 RSS 14060→19140 KiB，单核均值/峰值 12.12%/17.30%，工作集 19599360 B 不变，图内峰值 8246784 B、2 对象，6714 次预留均释放。无音频漂移或网络接收端。源播放完后 HDMI IN 仍有桌面信号，核对 PID 主动 SIGINT，caller_stop 退出 0，保留 CaptureInputNode 的 Cancelled: FFmpegNodeRuntime output channel closed 和 stalledIntervals=11，workerErrors=0。锁、采集与端口释放，桌面 active。仅验证离线占用冲突和采集观测，实屏待验。

### 2026-12-28 RKMPP D15 TS/UDP H.264 2560×1440p60 → HDMI-A-2 直显离线，源 TS 9171 kb/s、不重编码、RC 不适用

```sh
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-ts-direct --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null >/tmp/mtd15.cli 2>&1 & cp=$!; (while ps -p $cp -o pid=,pcpu=,rss=;do grep "Display mode:" /sys/kernel/debug/dri/0/summary >>/tmp/mtd15.mode; sleep .25;done) >/tmp/mtd15.stats & mon=$!; echo PID=$cp MON=$mon; sleep 1; grep completed_commits /tmp/mtd15.cli|tail -2; tail -1 /tmp/mtd15.stats; grep libavcodec /proc/$cp/maps|head -1; tail -3 /tmp/mtd15.cli |cut -c1-152; ss -unlp |grep ':61884 '
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -map 0:a:0 -r 60 -c:v copy -c:a copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316' </dev/null >/tmp/mtd15.1 2>&1 & fp=$!; echo FF=$fp; wait $fp; echo FFRC=$?; tail -c 265 /tmp/mtd15.1
date +%T; ls -l /proc/$cp/fd |grep HDMI;grep " $cp " /proc/locks; grep -E "ts_video_probe|presentation_latency|completed_commits" /tmp/mtd15.cli|tail -4; tail -2 /tmp/mtd15.stats
date +%T; ps -p $cp -o pid,pcpu,rss,etime;grep completed_commits /tmp/mtd15.cli|tail -2; if [ "$(readlink /proc/$cp/exe)" = /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli ]; then kill -INT $cp; fi; wait $cp; echo EXIT=$?; wait $mon; grep " $cp " /proc/locks; ps -p $cp,$mon -o pid,comm; systemctl is-active lightdm; fuser /dev/video11; echo fuser=$?; ss -unlp|grep 61884
```

- 复用 D13 版本与库。原占用者退出后直接重试 D14 同一命令，CLI 2306710、监控 2306711，确认在 61884 监听后 .174 FFmpeg 736907 发完水扇 943 帧退出 0。端口成功再绑定，FD 16，inode 29694 排他锁归该 CLI。屏幕未连接，无网络输出和 VLC 接收端。无音频漂移。
- 探测首关键帧前 9 包，重放 3 包共 184091 B，PTS 171000→174000；h264_rkmpp 接受 911 包，输出 911 DRM PRIME，末 PTS 1536000，drain_requests=0。RGA 911 进出，软件帧 0。边 4–7 各推弹 911，丢 0。显示节点 attempts=911，sink_samples=0，sink_unmeasured=911。网络首包接收证据未贯通，不能用解码完成或出队代替。平台接受与延迟样本均 0。
- 复用 D6 统计改为 mtd15，144 点 RSS 4060→峰值 52736→33712 KiB，单核均值/峰值 10.11%/29.79%，工作集 30560256→峰值 38821888 B，图内峰值 5727628 B、7 对象，10760 次预留全部释放。源停后仍等待屏幕，核对后 SIGINT，caller_stop 退出 0。保留 client 12 driver is not ready!、MpegTsDemuxNode 的 Cancelled: FFmpegNodeRuntime output channel closed、stalledIntervals=6；workerErrors=0。接口已释放，桌面 active。仅验证重绑，网络时标缺失待修。

### 2026-12-28 RKMPP D16 TS/UDP H.264 2560×1440p60 → HDMI-A-2 离线直显，源 TS 9171 kb/s、无重编码及 RC

- 2026-12-28 在 .229 的 /home/tang/MediaTranscode 按本地分支差异同步并校对，194142cf（接收边界，PID 2332775）245/245 链接 CLI，eef38431（解码、滤镜和直显贯通，PID 2370304）60/60，后者退出 0。均复用 out/build/rk-release，产物为下列 CLI。mtenv on、ffenv on，实载 /home/tang/ffmpeg-rkmpp-92aec19-pps/lib/libavcodec.so.62.28.102。未构建 Windows。
- 参考 [GstAdapter](https://gstreamer.freedesktop.org/documentation/base/gstadapter.html#gst_adapter_pts_at_offset) 的字节偏移和 [FFmpeg PES 起点](https://ffmpeg.org/doxygen/trunk/mpegts_8c_source.html#l01142)。同一读取线程在 avio_read_partial 返回时采时，最多保留 188 个跨块字节的时刻（1504 B），沿已定位 PES、预读重放和原包传递。时间从引擎看见字节起算，未覆盖内核和 FFmpeg 协议缓冲。跨块首字节时刻也进入 TS 重锁观察。审查发现现有游标可能给 pos=-1 复用前一位置，待收紧计量条件。
- 按 [FFmpeg COPY_OPAQUE](https://ffmpeg.org/doxygen/trunk/group__lavc__core.html) 和 [fftools 解码](https://github.com/FFmpeg/FFmpeg/blob/master/fftools/ffmpeg_dec.c#L1499) 使用帧带回的标识，不按包顺序推算。planner 验证实际解码保留上限，代际和接收时刻入有界注册表，随引用释放，只在滤镜立即单进单出时传递。无新增线程、像素回读或等待队列。独立直显注册表准备预算待补齐。仅验证本链路，原始 RTP、RTSP 及并行输出另验。

```sh
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-ts-direct --input-type mpegts-udp --input udp://192.168.130.229:61884 --mpegts-max-pcr-gap-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null >/tmp/mtd16.cli 2>&1 & cp=$!; (while ps -p $cp -o pid=,pcpu=,rss=;do grep "Display mode:" /sys/kernel/debug/dri/0/summary >>/tmp/mtd16.mode; sleep .25;done) >/tmp/mtd16.stats & mon=$!; echo PID=$cp MON=$mon; sleep 1; grep completed_commits /tmp/mtd16.cli|tail -2; tail -1 /tmp/mtd16.stats; grep libavcodec /proc/$cp/maps|head -1; tail -3 /tmp/mtd16.cli |cut -c1-152; ss -unlp |grep ':61884 '
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -map 0:a:0 -r 60 -c:v copy -c:a copy -bsf:v h264_mp4toannexb -f mpegts 'udp://192.168.130.229:61884?pkt_size=1316' </dev/null >/tmp/mtd16.1 2>&1 & fp=$!; echo FF=$fp; wait $fp; echo FFRC=$?; tail -c 265 /tmp/mtd16.1
date +%T; ls -l /proc/$cp/fd |grep HDMI;grep " $cp " /proc/locks; grep -E "ts_video_probe|presentation_latency|completed_commits" /tmp/mtd16.cli|tail -4; tail -2 /tmp/mtd16.stats
date +%T; ps -p $cp -o pid,pcpu,rss,etime;grep completed_commits /tmp/mtd16.cli|tail -2; if [ "$(readlink /proc/$cp/exe)" = /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli ]; then kill -INT $cp; fi; wait $cp; echo EXIT=$?; wait $mon; grep " $cp " /proc/locks; ps -p $cp,$mon -o pid,comm; systemctl is-active lightdm; fuser /dev/video11; echo fuser=$?; ss -unlp|grep 61884
```

- .229 CLI 2380343、监控 2380344，确认 61884 已绑定再启 .174 FFmpeg 836314，943 帧、15.70 s、退出 0。无网络输出、不接 VLC；音频关闭，漂移不适用。首关键帧前 9 包，重放 3 包 184091 B、PTS 171000→174000。h264_rkmpp 接受 911 包，DRM PRIME 输出 911、末 PTS 1536000，drain_requests=0，RGA 911 进出，软件帧 0。边 4–7 各推弹 911 丢 0。inode 29694 锁归 CLI；911 次到达显示节点，sink_samples=911、sink_unmeasured=0、invalid_time=0，平均 53115975、最大 126123272 ns。两口离线，等待跳过 911，platform_accepts=0、latency_samples=0，无屏幕或提交延迟结论。
- D6 统计替换为 mtd16，136 点 RSS 9120→峰值 38156→33988 KiB，单核均值/峰值 11.07%/25.40%，工作集 30806016→峰值 39071744 B。图峰值 5727628 B、7 对象，10765 次预留全部释放。保留 client 12 driver is not ready!、stalledIntervals=6。源停后仍在等待，核对后 SIGINT，MpegTsDemuxNode 记录 Cancelled: FFmpegNodeRuntime output channel closed；workerErrors=0，caller_stop 退出 0，端口已释放、桌面 active。仅作诊断。

### 2026-12-28 RKMPP D17 TS/UDP H.264 2560×1440p60 → HDMI-A-2 离线直显，源 TS 9171 kb/s，无编码及 RC

- 两名独立审查者对 ff4c5649..eef38431 分别 FAIL、PASS。按 [FFmpeg 的未知位置定义](https://ffmpeg.org/doxygen/trunk/structAVPacket.html)，只计当前包位置非负且精确命中有效 PES 的延迟。按 [allocate_shared](https://eel.is/c%2B%2Bdraft/util.smartptr.shared.create) 实际分配尺寸计费，准备资源承担注册表外层共享持有者、状态、树及令牌。移除 7 个调用点均不使用的选项入口。ff4c5649..805135db 两人源码复审均 PASS。2026-12-28 复测前从本地分支核对 14 个差异文件至 .229 /home/tang/MediaTranscode，使用 mtenv on、ffenv on，/home/tang/ffmpeg-rkmpp-92aec19-pps，PID 2401888 在 out/build/rk-release 重编同目录 media_transcode_realtime_video_cli，19/19 退出 0。无 Windows 构建。
- 严格复用 D16 的全部命令和采样，将 mtd16 改为 mtd17。CLI 2414952、监控 2414953、.174 FFmpeg 875687，确认监听后发水扇原片，943 帧退出 0。实载原 PPS 版 libavcodec.so.62.28.102，锁 inode 29694。首关键帧前 9 包，重放 5 包共 231393 B，PTS 171000→177000。解码接受 911 包，末 PTS 1536000，drain_requests=0。DRM PRIME 911，RGA 911 进出，软件帧 0；边 4–7 各推弹 911 丢 0。显示节点 911 次尝试全部可计量，未测、无效均 0，均值 53335690 ns，首批 30 次内已出现全程最大值 327616909 ns。离线跳过 911，平台接收及延迟样本 0。无网络输出、VLC 或音频漂移。
- 125 点 RSS 3352→峰值 53996→35008 KiB，单核均/峰 9.63%/27.01%，工作集 33939456→峰值 40415232 B。图峰值 5737508 B、10 对象，10667 次预留全释放，无压力失败。保留 client 12 driver is not ready!、stalledIntervals=5，源停后仍等待，核实后 SIGINT，MpegTsDemuxNode 记录 Cancelled: FFmpegNodeRuntime output channel closed，workerErrors=0，caller_stop 退出 0，桌面 active，端口释放。仅诊断，未验实屏、Windows 与长时重入。

### 2026-12-28 RKMPP CBR 依赖候选 92aec19-mt-pps-cbr-d04c62d5

- D13 捕获 1058478 B 帧导致丢失参考。实查板机 560734e83 源 rc_model_v2.c:1272–1319、1736–1796，和 [MPP 超帧检查](https://github.com/rockchip-linux/mpp/blob/develop/mpp/codec/rc/rc_model_v2.c#L1246-L1289) 相同，重试受次数、QP 和比例调整约束，不能作为硬尺寸保证。私有配置沿用重编码模式，不启用切片或丢帧，编码器初始化和第一帧配置后均读回并比较。保持发送硬约束、线程、队列、引用管理不变。共享 planner 只对 RKMPP H.264/HEVC 实时随机访问 CBR 增加 VBV 加每帧峰值的重试目标。合成 VBR 仍走原策略。Windows 不走 MPP，按用户要求未编译。
- 依授权在 .229 复制 /home/tang/ffmpeg-rkmpp-92aec19-pps 的源及开发依赖至 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr，基于 Rockchip FFmpeg 92aec19cedcfc55cd5ef0a8b2fff1ca998bcb696 和已部署的 PPS 等变更。在新目录 src 内反向核对和撤销旧 VBR 重试补丁后，校验并应用本地 d04c62d50b672c0cfd9c033abbfd621ca57e7b18 的 ffmpeg-super-frame-retry.patch（工作区 CRLF SHA256 a329575692ef6b771b3201eda37c760d4fd40646b7b610bc60efbfee1c727c52），保留 extradata_size = pkt_len。沿用原配置，构建 PID 2420598 退出 0。替换候选目录内 bin/ffmpeg、bin/ffprobe 和 lib/libavcodec.so.62.28.102，其他运行库保留原已装二进制，所有 .pc 指向候选前缀。源树旧 libavutil、libavdevice 与部署件不完全相同，未用其替换部署件；av_version_info() 仍由原 libavutil 提供基线版本。
- libavcodec 原 SHA256 c935915f7e61bfe32be1c01c94371d00af805320bfc4cc48ac3454057c23e338，候选 64533f92d829d35ad9b03fff76b0b5ce3761610118d5eb7eddec7b37a54e9cd4，Build ID cde508f4cc0fe0c8f0f9d8a18c58eba9a294e7da。导出符号名一致，三件均无 RPATH/RUNPATH。候选 VERSION 写明父版本和补丁，SHA256SUMS 共 257 项校验成功，清单 SHA256 b5ccf5613c857114240648e278ccd0a4d249f683e5efcce46426b7905f4e782c。候选子进程执行下列检查成功，ffmpeg 和 ffprobe 显示 92aec19-mt-pps-cbr-d04c62d5，CBR 枚举为 1。保留 client 12 driver is not ready!。仅证明构建及装载检查，未切换默认前缀。
```sh
ff=/home/tang/ffmpeg-rkmpp-92aec19-pps; cand=/home/tang/ffmpeg-rkmpp-92aec19-pps-cbr
(set -e -o pipefail; export LD_LIBRARY_PATH="$cand/lib:$cand/lib/aarch64-linux-gnu:$LD_LIBRARY_PATH"; "$cand"/bin/ffmpeg -version |head -1; "$cand"/bin/ffprobe -version |head -1; for v in hevc h264;do "$cand"/bin/ffmpeg -hide_banner -h encoder=${v}_rkmpp 2>&1 | grep -E 'super_frame_retry_bits| CBR ';done; ldd /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli|grep -E 'libav|libsw|mpp|rga|not found';sha256sum /home/tang/MediaTranscode/3rds/rkmpp-lineage/ffmpeg-super-frame-retry.patch; cat /sys/class/drm/card0-HDMI-A-*/status; fuser /dev/video11 || true);echo CHECK=$?
```
- 1ec5971c 从本地功能分支校验并同步规划器到 .229 /home/tang/MediaTranscode，PID 2429929 在 out/build/rk-release 重编同目录 media_transcode_realtime_video_cli。mtenv on 和 ffenv on，编译仍取原 PPS 前缀，3/3 退出 0。需候选支持 CBR 才能运行该策略，正式切换前仅限显式选择候选库的验证进程。

### 2026-12-28 RKMPP D18 HDMI IN 1920×1080p60 → 双离线 HDMI OUT + TS/RTP HEVC CBR 12000 kb/s，AAC CBR 192 kb/s，候选重试未执行


```sh
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mtd18-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd18- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62020
/usr/sbin/tcpdump -i eth0 -s 0 -w /tmp/mtd18.pcap 'udp and dst host 192.168.96.122 and dst portrange 62020-62021' </dev/null 2>/tmp/mtd18.cap & tp=$!; echo CAP=$tp; sleep .3; head -2 /tmp/mtd18.cap; date -u +%s.%N
t=1798435752; d=$((t-$(date +%s))); if [ "$d" -gt 0 ]; then sleep $d; fi; date +%T.%N; rc_debug=0x40 LD_LIBRARY_PATH=/home/tang/ffmpeg-rkmpp-92aec19-pps-cbr/lib:/home/tang/ffmpeg-rkmpp-92aec19-pps-cbr/lib/aarch64-linux-gnu:$LD_LIBRARY_PATH /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host 192.168.96.122 --rtp-port 62020 --sdp /tmp/mtd18.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-1 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null >/tmp/mtd18.cli 2>&1 & cp=$!; (while ps -p $cp -o pid=,pcpu=,rss=;do grep "Display mode:" /sys/kernel/debug/dri/0/summary >>/tmp/mtd18.mode; sleep .25;done) >/tmp/mtd18.stats & mon=$!; echo CLI=$cp MON=$mon; sleep 3; grep completed_commits /tmp/mtd18.cli|tail -1; tail -1 /tmp/mtd18.stats; grep libavcodec /proc/$cp/maps|head -1; tail -2 /tmp/mtd18.cli|cut -c1-178
t=1798435750; d=$((t-$(date +%s))); if [ "$d" -gt 0 ]; then sleep $d; fi; for i in 1 2; do if [ "$i" = 2 ]; then sleep 8; fi; date +%T.%N; runuser -u firefly -- env DISPLAY=:0 XDG_RUNTIME_DIR=/run/user/$(id -u firefly) mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishan.mp4 >/tmp/mtd18.$i 2>&1 & sp=$!; sleep .4; echo RUN=$sp; pgrep -P $sp -a; wait $sp; echo RC=$?; date +%T.%N; tail -c 140 /tmp/mtd18.$i; done
if [ "$(readlink /proc/$cp/exe)" = /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli ]; then kill -INT $cp; fi; wait $cp; echo EXIT=$?; sleep 2; if [ "$(readlink /proc/$tp/exe)" = /usr/sbin/tcpdump ]; then kill -INT $tp; wait $tp; echo CAP=$?; fi; wait $mon; ps -p $cp,$mon,$tp -o pid,comm; tail -3 /tmp/mtd18.cap; systemctl is-active lightdm; fuser /dev/video11; echo fuser=$?
$p=Get-Process -Id 28908; if ($p.ProcessName -eq 'vlc' -and (Get-CimInstance Win32_Process -Filter 'ProcessId=28908').CommandLine -like '*mtd18-vlc.log*') {$p.CloseMainWindow()}; Get-ChildItem out/acceptance/mtd18* -Name
ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd18.ts -map 0:v:0 -map 0:a:0 -f null - </dev/null >/tmp/mtd18.decode 2>&1 & fy=$!;echo FF=$fy;wait $fy;echo DECODE=$?; wc -c /tmp/mtd18.ts /tmp/mtd18.decode; tr '\r' '\n' < /tmp/mtd18.decode |grep -v '^frame=' |head -12; tail -c 175 /tmp/mtd18.decode
```

- 复用 D13 原片与桌面间隔。CLI 1ec5971c PID 2438284、监控 2438285，maps 确认候选 92aec19-mt-pps-cbr-d04c62d5；.174 runuser/mpv 907415/907420、910649/910654 均退出 0，缺 libvdpau_rockchip.so。原片 2560×1440p60，双屏镜像 1080p60。出队 3453，池 4，峰值租用 1，无序号断点。DRM PRIME 3432、软件帧 0。显示 A-1 收 3429 均/峰 12298372/529010147 ns，A-2 收 3430 均/峰 12258921/412706535 ns。两口断开，缺测、无效、接收提交均 0。
- 196 次进程采样，RSS 4608→峰值 34948→退出前 33776 KiB（最后退出时读到 0）。单核均值/峰值 77.90%/133.33%，工作集 29519872→峰值 35786752 B，图峰值 108037092 B、124 对象，88747 次预留全释放。D6 脚本替换 mtd18，58 点原相位 −9921 至 9779 ns，滤波 −7512 至 617 ns，末 331 ns，伸缩 0–3 ppm，无恢复。两次播放后 HDMI IN 仍有桌面，核对后 SIGINT，caller_stop 退出 0。封装 aborted，边 22/23 丢 24/23，编码包推弹 27066/27030，workerErrors=0。保留 client 12 driver is not ready!、mpp_buffer_service_deinit cleaning misc group。
- 复用 D12 出站脚本，前缀 mtd18。抓包 2437493 退出 0，35344 报、内核丢 0，TS 解析 2442746、RTP 2442739、导出 2443471。生成媒体 35334，提交 35330 + 控制 14，无过期、迟交和 WouldBlock。53970 上 SSRC 1289210479，8962→44291 连续，时间戳无回退，最大间隔 54506 µs；46583 上 SR/SDES 各 14。TS CC 连续，PCR 684 个最大间隔 92386 µs，AAC 2668 个步长 1920，视频 1800 个步长 1500 共 1798 次，跳转 901500 一次，第 841 个收到的 PES 间隔 10016672 µs，NAL 32/33/34/19。VLC 28908 绑定 62020、12 图抽查 1/721/901/1261/1621/1981 两段水扇及桌面。迟显 12–78 和 9084–9105 ms，More than 11 late frames、orphaned video window、0x800706F4，退出 0。离线 40920268 B，原 PPS FFmpeg 2443624 解出 1800 帧，退出 0，未报损坏。
- 封装前首拒为生产序号 841 随机访问帧 690305 B，最少 TS 705564 B、537 报、116327040 ns，超过 100 ms。超大 15、缺参考 1602、窗口不足 0。三次 Super-frame readback 均 rc=1 mode=2 I=P=412504 retries=1 split=out=drop=0，但 grep -c 'rc_model_v2_end.*real_bit' 得 3432，最大 8468600 bit，79 次超过目标；grep -c 'reenc check target_bps' 为 0。[旧板机探针](realtime-composition-rk549-validation.md)、候选 rkmppenc.c:1270–1319 及 [异步执行路径](https://github.com/rockchip-linux/mpp/blob/develop/mpp/codec/mpp_enc_impl.c#L3274-L3339) 均表明读回不证明执行。启用码控日志只作诊断，连续性失败。两名审查者均指出执行路径问题。未替换默认库，LightDM active。

### D18 后的生产构建恢复与配套依赖边界

2026-12-28，`56cf391d` 撤回 D18 未真正执行的实时 CBR 重试请求。将本地功能分支对应源文件同步到 .229 的 `/home/tang/MediaTranscode` 并核对摘要，`mtenv on`、`ffenv on` 使用 `/home/tang/ffmpeg-rkmpp-92aec19-pps`，在 `out/build/rk-release` 重编同目录 `media_transcode_realtime_video_cli`，PID 2452722，3/3，退出 0。两名独立审查者对 `805135db..56cf391d` 的撤回均给出 PASS。D18 仍为失败，现用库未更换。

配套候选沿用 .229 已装 MPP 的源码 `560734e83e7d3d8a0a2a337d07108f04f4030caa` 及已有三处工程变更，原构建件与现用 `librockchip_mpp.so.0` SHA256 均为 `9acb34618336539c6360885f45995edf60d8e54dcd101ffbd455a37b301508cd`。只在 `/home/tang/ffmpeg-rkmpp-92aec19-pps-cbr` 下验证配套库，保留原前缀。

### D19 前置构建 · 2026-12-28 · 异步整帧重试配套候选

[MPP 普通编码线程](https://github.com/rockchip-linux/mpp/blob/develop/mpp/codec/mpp_enc_impl.c#L2576-L2598) 等待硬件后执行 [RC 重试判断](https://github.com/rockchip-linux/mpp/blob/develop/mpp/codec/rc/rc_model_v2.c#L1246-L1289)，[帧并行线程](https://github.com/rockchip-linux/mpp/blob/develop/mpp/codec/mpp_enc_impl.c#L3274-L3339) 缺这一步。目标源码 `mpp/hal/mpp_enc_hal.c:131` 用实际任务数创建任务组，VEPU580 按任务数启用帧并行。配套实现保留异步非阻塞收发、原有队列及输入归还，只在明确要求 CBR 重试时将硬件任务限制为一。当前帧完成重试、包分段回退和 RC 结算后才允许下一帧使用参考图。FFmpeg 通过版本化入口核对任务模式，再核对实际 RC 配置。planner 使用 [FFmpeg AVOption 能力查询](https://ffmpeg.org/doxygen/trunk/opt_8h_source.html) 区分可设置阈值和实际线程支持，已规划但缺少实际读回则失败。阈值由现有峰值帧预算与 VBV 推出，实际包仍受原发送门禁约束。Windows NVENC 不使用 MPP，未在 Windows 编译。

.229 依赖前缀 `/home/tang/ffmpeg-rkmpp-92aec19-pps-cbr`，仅测试进程选择。全部编译来自同机原开发依赖及本分支逐文件校验的变更。

- MPP `560734e83-mt-async-reencode-74d4f17b`，原始工作树 `/home/tang/MediaTranscode-composition-09093919/out/dependency-work/mpp-lineage` 保持不动，候选前缀下 `mpp-560734e/src` → `mpp-560734e/build`，GCC 12.4 Release，PID 2496863 退出 0。相对现用库仅新增 `mpp_init_async_reencode_v1` 导出。三个 `lib/librockchip_mpp.so{,.0,.1}` 同源，SHA256 `fdd6e3a9dcde4becc5bb33bbf0233e9aa12ae25761888c5e48440f455aa94b46`。
- FFmpeg Rockchip `92aec19cedcfc55cd5ef0a8b2fff1ca998bcb696` 同前缀 `src` 增量构建，保留原 PPS 与 D18 阈值补丁。`a48dd9a0` 联动 MPP，PID 2504464 退出 0。`25997df7` 补齐 EXPORT + READONLY，PID 2511374 退出 0。使用后者 `92aec19-mt-pps-cbr-25997df7` 的 `bin/ffmpeg`、`bin/ffprobe` 和 `lib/libavcodec.so.62.28.102`，编码库 SHA256 `071b57684b3a361126b3e7dceeff51ac15357a60a7e29068b7a715248f1e4c95`。沿用原基础库与 `libavutil`。候选 257 项 SHA256 校验通过，清单 SHA256 `b49c9986703409ab1f6199aa4b624a80b6ac17b441606c144aee644efaa1df0d`，上述新件无 RPATH/RUNPATH。`ffmpeg -version` 同时报告 `mpp_platform: client 12 driver is not ready!`，保留此探测告警。
- CLI `44288cea`，同步 .229 `/home/tang/MediaTranscode` 后按 `mtenv on`、`ffenv on` 在原 `out/build/rk-release` 重编 `media_transcode_realtime_video_cli`，PID 2514049，8/8 链接完成。SHA256 `567dfac63d9c41c1b877b2e240f8ada52642a1e5ae25063a6debf6569e170ccc`，存在原 `AVCodec::pix_fmts` 弃用告警。默认解析仍为 `/home/tang/ffmpeg-rkmpp-92aec19-pps`。

### 2026-12-28 RKMPP D19 HDMI IN 1920×1080p60 → 双离线 HDMI OUT + TS/RTP HEVC CBR 12000 kb/s，AAC CBR 192 kb/s，重试执行但视频连续性失败

```sh
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mtd19-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd19- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62020
/usr/sbin/tcpdump -i eth0 -s 0 -w /tmp/mtd19.pcap 'udp and dst host 192.168.96.122 and dst portrange 62020-62021' </dev/null 2>/tmp/mtd19.cap & tp=$!; echo CAP=$tp; sleep .3; head -2 /tmp/mtd19.cap; date -u +%s.%N
t=1798437146; d=$((t-$(date +%s))); if [ "$d" -gt 0 ]; then sleep $d; fi; date +%T.%N; rc_debug=0x40 LD_LIBRARY_PATH=/home/tang/ffmpeg-rkmpp-92aec19-pps-cbr/lib:/home/tang/ffmpeg-rkmpp-92aec19-pps-cbr/lib/aarch64-linux-gnu:$LD_LIBRARY_PATH /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host 192.168.96.122 --rtp-port 62020 --sdp /tmp/mtd19.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-1 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null >/tmp/mtd19.cli 2>&1 & cp=$!; (while ps -p $cp -o pid=,pcpu=,rss=;do grep "Display mode:" /sys/kernel/debug/dri/0/summary >>/tmp/mtd19.mode; sleep .25;done) >/tmp/mtd19.stats & mon=$!; echo CLI=$cp MON=$mon; sleep 3; grep completed_commits /tmp/mtd19.cli|tail -1; tail -1 /tmp/mtd19.stats; grep -E "libavcodec.so|librockchip_mpp.so" /proc/$cp/maps|tr -s " " |cut -d" " -f6|sort -u; tail -2 /tmp/mtd19.cli|cut -c1-178
t=1798437144; d=$((t-$(date +%s))); if [ "$d" -gt 0 ]; then sleep $d; fi; for i in 1 2; do if [ "$i" = 2 ]; then sleep 8; fi; date +%T.%N; runuser -u firefly -- env DISPLAY=:0 XDG_RUNTIME_DIR=/run/user/$(id -u firefly) mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishan.mp4 >/tmp/mtd19.$i 2>&1 & sp=$!; sleep .4; echo RUN=$sp; pgrep -P $sp -a; wait $sp; echo RC=$?; date +%T.%N; tail -c 140 /tmp/mtd19.$i; done
if [ "$(readlink /proc/$cp/exe)" = /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli ]; then kill -INT $cp; fi; wait $cp; echo EXIT=$?; sleep 2; if [ "$(readlink /proc/$tp/exe)" = /usr/sbin/tcpdump ]; then kill -INT $tp; wait $tp; echo CAP=$?; fi; wait $mon; ps -p $cp,$mon,$tp -o pid,comm; tail -3 /tmp/mtd19.cap; systemctl is-active lightdm; fuser /dev/video11; echo fuser=$?
$p=Get-Process -Id 320; if ($p.ProcessName -eq 'vlc' -and (Get-CimInstance Win32_Process -Filter 'ProcessId=320').CommandLine -like '*mtd19-vlc.log*') {$p.CloseMainWindow()}; Get-ChildItem out/acceptance/mtd19* -Name
ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd19.ts -map 0:v:0 -map 0:a:0 -f null - </dev/null >/tmp/mtd19.decode 2>&1 & fy=$!;echo FF=$fy;wait $fy;echo DECODE=$?; wc -c /tmp/mtd19.ts /tmp/mtd19.decode; tr '\r' '\n' < /tmp/mtd19.decode |grep -v '^frame=' |head -12; tail -c 175 /tmp/mtd19.decode
```

- .174 水扇 2560×1440p60 原片，runuser/mpv 1024194/1024204、1027566/1027571，退出 0，缺 libvdpau_rockchip.so。CLI 44288cea PID 2522177、监控 2522178，maps 核实前置构建的 libavcodec.so.62.28.102 和 librockchip_mpp.so.1 同在候选目录。HDMI IN 出队 3588、槽 4 峰租 1、无序号断点，DRM PRIME 3567、软件帧 0。A-1 3568 样本均/峰 12720490/524992508 ns，A-2 3570 样本 12897502/524971799 ns。均断开，无缺测或无效，实屏提交为零。
- 进程 202 点，RSS 3288→34336 KiB，末值为峰值。单核均/峰 80.68%/131.15%，工作集 28786688→峰值 35160064 B，图峰值 117144863 B、125 对象，93737 次预留全释放。D6 漂移脚本前缀改 mtd19，61 点原相位 12330–33021 ns，滤波 13322–23295 ns、末 22836 ns，伸缩 0–3 ppm，无恢复。两段播放自然结束后仍采集桌面，核对后 SIGINT，caller_stop 退出 0，封装 aborted，边 22/23 丢 20/18，编码包推弹 28131/28095，workerErrors=0。收尾 AudioResampleNode 报 Cancelled: FFmpegNodeRuntime output channel closed，另见 client 12 driver is not ready!、mpp_buffer_service_deinit cleaning misc group。
- 复用 D12 出站脚本，前缀 mtd19。抓包 2521176 退出 0，35511 报、内核丢 0，TS 解析 2526937、RTP 2526933、导出 2527654。媒体生成 35497、提交 35496 + 控制 15，无过期、迟交或 WouldBlock。58298 上 SSRC 1289210479，8962→44457 连续，无时间戳回退，最大间隔 49189 µs，48711 上 SR/SDES 各 15。TS CC 连续，PCR 711 个最大间隔 94993 µs，AAC 2773 个步长 1920，视频 1800 个步长 1500 共 1798 次，另有 901500 一次，第 841 个接收视频 PES 间隔 10016644 µs，NAL 32/33/34/19。VLC 320 绑定 62020，13 图抽查 1/541/901/1261/1621/2161，两段水扇与桌面，迟显 11–78 和 9085–9102 ms，More than 11 late frames、orphaned video window、0x800706F4，退出 0。原 PPS FFmpeg 2527840 离线解 40931548 B TS 共 1800 帧，退出 0，未报损坏。
- 三次 Super-frame readback 均为 rc=1 mode=2 I=P=412504 retries=1 split=out=drop=0 cbr_worker=1。D18 同样 grep 口径，3567 次帧结束、3650 次检查、83 次 reenc next ratio、72 个最终帧超过目标，最大 8467336 bit。按帧结束次数定位第 841 帧，目标 20851374 bit，初次 QP 9、5919136 bit，普通 CBR 重试 next_ratio=512 后 QP 2、8467296 bit。该随机访问帧 1058412 B，最少 TS 1081564 B、822 报、178311040 ns，超过 100 ms。超大 15、缺参考 1737、窗口不足 0。证实重编码工作线程运行，未解决静态桌面关键帧超限。两名审查者对 44288cea 均判 FAIL，需核实线程创建、RC 单次结算及异步错误归还。保留原库，LightDM active。

### 2026-12-28 RKMPP D20 HDMI IN 1920×1080p60 → 双离线 HDMI OUT + TS/RTP HEVC CBR 12000 kb/s，AAC CBR 192 kb/s，帧大小优先仍失败

沿用 D19 的 .229 源码、基础前缀、构建目录和 CLI 44288cea。用本分支 `944799bc/70b44855/45522ea2` 修正工作线程启动、[单次 RC 结算](https://github.com/rockchip-linux/mpp/blob/develop/mpp/codec/mpp_enc_impl.c#L2584-L2599)、异步失败归还，重编 MPP PID 2542182 退出 0。`aea0b0be` 选择并校验 [帧大小优先](https://github.com/rockchip-linux/mpp/blob/develop/mpp/codec/rc/rc_model_v2.c#L748-L751)，FFmpeg PID 2548109 退出 0。`aea4763d` 对齐 [I 帧重试不重复扣除 QP 差值](https://github.com/rockchip-linux/mpp/blob/develop/mpp/codec/rc/rc_model_v2.c#L1593-L1605)，首次源码检查返回 1 未启动构建，改为单引号逐字核实后 MPP PID 2549783 退出 0。实际 CLI maps 文件 SHA256，FFmpeg `92aec19-mt-pps-cbr-aea0b0be` 为 `aec391e37a2ac86ea2687d66857ac10e0ca71282256d572a9793e64a6f93ddf3`，MPP `560734e83-mt-async-reencode-aea4763d` 为 `00b35f7a24048e2a8caac915167aadee335a85905f741cf1cb28271550dbb134`。候选前缀 257 项清单校验通过，清单 SHA256 `e2008abbfca320da47c36253e712d596552d95306551b5d8be5617eb29161f90`，未发现 RPATH/RUNPATH。

```sh
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mtd20-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd20- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62020
/usr/sbin/tcpdump -i eth0 -s 0 -w /tmp/mtd20.pcap 'udp and dst host 192.168.96.122 and dst portrange 62020-62021' </dev/null 2>/tmp/mtd20.cap & tp=$!; echo CAP=$tp; sleep .3; head -2 /tmp/mtd20.cap; date -u +%s.%N
t=1798437692; d=$((t-$(date +%s))); if [ "$d" -gt 0 ]; then sleep $d; fi; date +%T.%N; rc_debug=0x40 LD_LIBRARY_PATH=/home/tang/ffmpeg-rkmpp-92aec19-pps-cbr/lib:/home/tang/ffmpeg-rkmpp-92aec19-pps-cbr/lib/aarch64-linux-gnu:$LD_LIBRARY_PATH /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host 192.168.96.122 --rtp-port 62020 --sdp /tmp/mtd20.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-1 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null >/tmp/mtd20.cli 2>&1 & cp=$!; (while ps -p $cp -o pid=,pcpu=,rss=;do grep "Display mode:" /sys/kernel/debug/dri/0/summary >>/tmp/mtd20.mode; sleep .25;done) >/tmp/mtd20.stats & mon=$!; echo CLI=$cp MON=$mon; sleep 3; grep completed_commits /tmp/mtd20.cli|tail -1; tail -1 /tmp/mtd20.stats; grep -E "libavcodec.so|librockchip_mpp.so" /proc/$cp/maps|tr -s " " |cut -d" " -f6|sort -u|xargs -r sha256sum; tail -2 /tmp/mtd20.cli|cut -c1-178
t=1798437690; d=$((t-$(date +%s))); if [ "$d" -gt 0 ]; then sleep $d; fi; for i in 1 2; do if [ "$i" = 2 ]; then sleep 8; fi; date +%T.%N; runuser -u firefly -- env DISPLAY=:0 XDG_RUNTIME_DIR=/run/user/$(id -u firefly) mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishan.mp4 >/tmp/mtd20.$i 2>&1 & sp=$!; sleep .4; echo RUN=$sp; pgrep -P $sp -a; wait $sp; echo RC=$?; date +%T.%N; tail -c 140 /tmp/mtd20.$i; done
if [ "$(readlink /proc/$cp/exe)" = /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli ]; then kill -INT $cp; fi; wait $cp; echo EXIT=$?; sleep 2; if [ "$(readlink /proc/$tp/exe)" = /usr/sbin/tcpdump ]; then kill -INT $tp; wait $tp; echo CAP=$?; fi; wait $mon; ps -p $cp,$mon,$tp -o pid,comm; tail -3 /tmp/mtd20.cap; systemctl is-active lightdm; fuser /dev/video11; echo fuser=$?
$p=Get-Process -Id 32728; if ($p.ProcessName -eq 'vlc' -and (Get-CimInstance Win32_Process -Filter 'ProcessId=32728').CommandLine -like '*mtd20-vlc.log*') {$p.CloseMainWindow()}; Get-ChildItem out/acceptance/mtd20* -Name
ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd20.ts -map 0:v:0 -map 0:a:0 -f null - </dev/null >/tmp/mtd20.decode 2>&1 & fy=$!;echo FF=$fy;wait $fy;echo DECODE=$?; wc -c /tmp/mtd20.ts /tmp/mtd20.decode; tr '\r' '\n' < /tmp/mtd20.decode |grep -v '^frame=' |head -12; tail -c 175 /tmp/mtd20.decode
```

- .174 同 D19 原片，runuser/mpv 1072208/1072213、1075448/1075453 均退出 0，仍缺 libvdpau_rockchip.so。CLI/监控 2555502/2555503。采集出队 3740、池 4 峰租 1、序号连续，DRM PRIME 3719、软件帧 0。A-1 3717 样本均/峰 11907628/281654283 ns，A-2 3724 样本 12368089/529937036 ns，均未连接，无缺测或无效，无实屏提交。
- 211 点 RSS 9168→峰 33224→33112 KiB，单核均/峰 80.22%/141.94%，工作集 29446144→峰 34021376 B，图峰 107941892 B、128 对象，99124 次预留全释放。D6 漂移脚本 mtd20，63 点原相位 −9921 至 9780 ns、滤波 −7511 至 617 ns、末 549 ns，伸缩 0–3 ppm，无恢复。播放结束后仍有桌面，核对后 SIGINT，caller_stop 退出 0。封装 aborted，边 22/23 丢 22/15，编码包推弹 29330/29293，workerErrors=0。停止时 CaptureInputNode 报 Cancelled: FFmpegNodeRuntime output channel closed，另见 client 12 driver is not ready!、mpp_buffer_service_deinit cleaning misc group。
- 复用 D12 出站脚本 mtd20，抓包 2554517 退出 0，37701 报、内核丢 0，TS 解析 2560804、RTP 2560818、导出 2561379。媒体生成 37820，提交 37686 + 控制 15，过期未交 134、迟交 1、WouldBlock 0，恢复请求 1。34350 上 SSRC 1289210479，8962→46781，两处断点共 134 报，无时间戳回退，最大间隔 51217 µs，56614 上 SR/SDES 各 15。TS PID 257 在视频 841/864 处有 CC 断点，PCR 742 个最大间隔 88419 µs，AAC 2892 个步长 1920，视频 1943 个步长 1499/1500/1501 各 646/648/647 次，另 721499 一次，第 984 个接收视频 PES 间隔 8016635 µs，NAL 32/33/34/19。VLC 32728 绑定 62020，13 图抽查 1/721/901/1261/1621/2161 可见水扇与桌面。PID 257 两处 discontinuity，迟显 21–87 和 9480–9485 ms，orphaned video window、0x800706F4，退出 0。原 PPS FFmpeg 2561386 离线解 43498500 B TS，1943 帧退出 0，明确报告 Packet corrupt (stream = 0, dts = NOPTS)。
- 三次读回，rc=1 mode=2 I=P=412504 retries=1 split=out=drop=0 cbr_worker=1 priority=1。3719 次帧结束、3875 次检查、28 次帧目标受限，24 帧仍超目标，最大 5967864 bit。第 841 帧 QP 13→10，3286784→4122200 bit，初需 526588 B/86820480 ns，完成两段后余 400252 B 至少需 65992320 ns，超过余窗。第 864 帧 QP 3→11，6837096→3826240 bit。第 984 帧目标降到 386723 bit，实际 QP 1→5、7583736→5967736 bit，随机访问帧 745967 B 最少 TS 762340 B、580 报、125686400 ns。超大 15、缺参考 1746、窗口不足 0。帧大小优先限制了目标，现有单次重试仍可能降低 QP 或升幅不足。独立复审另指出 32 位重试比例溢出风险，本轮未证实发生该溢出。原库保留，LightDM active。

### 2026-12-28 RKMPP D21 HDMI IN 1920×1080p60 → 双离线 HDMI OUT + TS/RTP HEVC CBR 12000 kb/s，AAC CBR 192 kb/s，网络连续，候选未换库

沿用 D19 的 .229 原始依赖、GCC 12.4、mtenv/ffenv 与 CLI 44288cea。在 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr 下从 mpp-560734e/src 到 mpp-560734e/build、FFmpeg src 重编到该前缀，MPP 2608665、FFmpeg 2610161 退出 0。分支 e4f6374e 修正重试比例收窄，02093f45 配套 v2 工作线程保留本次实测码量，在重试前按 [oneVPL GetNewQP](https://github.com/intel/vpl-gpu-rt/blob/739358b5724c7190440e3658caeec38d1baf11eb/_studio/enctools/src/mfx_enctools_brc.cpp#L388-L419) 的[严格帧大小控制](https://github.com/intel/vpl-gpu-rt/blob/739358b5724c7190440e3658caeec38d1baf11eb/_studio/enctools/src/mfx_enctools_brc.cpp#L1366-L1374)计算下一图片 QP。保持 MPP ≥ 阈值判定、最多一次重试、行级 RC/AQ 与现有发送门禁。所有 52 个 Qstep 千分值和 8268 组量化结果与参考计算一致。CLI maps 核实 MPP 560734e83-mt-async-reencode-02093f45 SHA256 a3fb46a522dfe15887327e2672bd658968c6c6fb5754b51589e343e6e44ae33f，FFmpeg 92aec19-mt-pps-cbr-02093f45 libavcodec 33e624302203b42472b8e50f21938f517313fd7b3387cf7a0761da2ab35894f3。257 项清单全过，清单 SHA256 5afd728d1339d209fb82b107a169f78127924fdbc20cfaa2d4d6662c5c77cf7e，未见 RPATH/RUNPATH。

```sh
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mtd21-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd21- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62020
/usr/sbin/tcpdump -i eth0 -s 0 -w /tmp/mtd21.pcap 'udp and dst host 192.168.96.122 and dst portrange 62020-62021' </dev/null 2>/tmp/mtd21.cap & tp=$!; echo CAP=$tp; sleep .3; head -2 /tmp/mtd21.cap; date -u +%s.%N
t=1798438585; d=$((t-$(date +%s))); if [ "$d" -gt 0 ]; then sleep $d; fi; date +%T.%N; rc_debug=0x40 LD_LIBRARY_PATH=/home/tang/ffmpeg-rkmpp-92aec19-pps-cbr/lib:/home/tang/ffmpeg-rkmpp-92aec19-pps-cbr/lib/aarch64-linux-gnu:$LD_LIBRARY_PATH /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host 192.168.96.122 --rtp-port 62020 --sdp /tmp/mtd21.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-1 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null >/tmp/mtd21.cli 2>&1 & cp=$!; (while ps -p $cp -o pid=,pcpu=,rss=;do grep "Display mode:" /sys/kernel/debug/dri/0/summary >>/tmp/mtd21.mode; sleep .25;done) >/tmp/mtd21.stats & mon=$!; echo CLI=$cp MON=$mon; sleep 3; grep completed_commits /tmp/mtd21.cli|tail -1; tail -1 /tmp/mtd21.stats; grep -E "libavcodec.so|librockchip_mpp.so" /proc/$cp/maps|tr -s " " |cut -d" " -f6|sort -u|xargs -r sha256sum; tail -2 /tmp/mtd21.cli|cut -c1-178
t=1798438583; d=$((t-$(date +%s))); if [ "$d" -gt 0 ]; then sleep $d; fi; for i in 1 2; do if [ "$i" = 2 ]; then sleep 8; fi; date +%T.%N; runuser -u firefly -- env DISPLAY=:0 XDG_RUNTIME_DIR=/run/user/$(id -u firefly) mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishan.mp4 >/tmp/mtd21.$i 2>&1 & sp=$!; sleep .4; echo RUN=$sp; pgrep -P $sp -a; wait $sp; echo RC=$?; date +%T.%N; tail -c 140 /tmp/mtd21.$i; done
if [ "$(readlink /proc/$cp/exe)" = /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli ]; then kill -INT $cp; fi; wait $cp; echo EXIT=$?; sleep 2; if [ "$(readlink /proc/$tp/exe)" = /usr/sbin/tcpdump ]; then kill -INT $tp; wait $tp; echo CAP=$?; fi; wait $mon; ps -p $cp,$mon,$tp -o pid,comm; tail -3 /tmp/mtd21.cap; systemctl is-active lightdm; fuser /dev/video11; echo fuser=$?
$p=Get-Process -Id 29432; if ($p.ProcessName -eq 'vlc' -and (Get-CimInstance Win32_Process -Filter 'ProcessId=29432').CommandLine -like '*mtd21-vlc.log*') {$p.CloseMainWindow()}; Get-ChildItem out/acceptance/mtd21* -Name
ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd21.ts -map 0:v:0 -map 0:a:0 -f null - </dev/null >/tmp/mtd21.decode 2>&1 & fy=$!;echo FF=$fy;wait $fy;echo DECODE=$?; wc -c /tmp/mtd21.ts /tmp/mtd21.decode; tr '\r' '\n' < /tmp/mtd21.decode |grep -v '^frame=' |head -12; tail -c 175 /tmp/mtd21.decode
```

- .174 runuser/mpv 1147985/1147990、1151329/1151342 均 0，仍缺 libvdpau_rockchip.so。CLI/监控 2624954/2624955，HDMI 出队 3288，4 槽峰租 1，序号连续，DRM PRIME 3268、软件 0。A-1/A-2 3268/3265 样本，均 12974910/12741173 ns，峰 528140064/528132481 ns，均 disconnected，无缺测或无效，提交 0。
- 186 点 RSS 11912→峰及末 31548 KiB，单核均/峰 83.31%/138.95%，工作集 28893184→峰 32305152 B，图峰 107946721 B、123 对象、85591 次预留全释放。D6 漂移脚本 mtd21，56 点原相位 −9921 至 9779 ns、滤波 −7512 至 617 ns、末 −285 ns，伸缩 0–3 ppm，无恢复。两段播完桌面仍有效，SIGINT caller_stop 退出 0，封装 aborted，边 22/23 丢 20/23，编码包推弹 25765/25728，workerErrors=0，停止时 VideoEncodeNode 报 Cancelled: graph payload credit waiters were cancelled，另见 client 12 driver is not ready!、mpp_buffer_service_deinit cleaning misc group。
- D12 出站脚本 mtd21，抓包 2623921 退出 0，共 51894 报内核丢 0，TS/RTP 解析 2630092/2630110，导出 2630729。媒体生成 51891，实际提交 51881 + 控制 13。超大、缺参考、窗口不足、过期、迟交、WouldBlock、恢复请求均 0。34868 上 SSRC 1289210479 序号 8962→60842 连续，时间戳无回退，最大间隔 51354 µs，37524 上 SR/SDES 各 13。TS CC 断点 0，PCR 651 个最大间隔 95169 µs，AAC 2539 个步长 1920，视频 3252 个步长 1500。VLC 29432 绑定 62020，19 图抽查 1/541/901/1261/1621/2161 可见两段水扇及中间桌面，迟显 73/56/39/23 ms，orphaned video window、0x800706F4，退出 0。原 PPS FFmpeg 2630751 离线解 61818536 B TS 得 3252 帧退出 0，未见损坏。
- 三次读回 rc=1 mode=2 I=P=412504 retries=1 split=out=drop=0 cbr_worker=1 priority=1。3268 次帧结束，3686 次检查、418 次码量重试、21 次帧目标受限。第 841 帧 QP 14→31，3038824→444392 bit。峰值第 1296 帧 QP 0→24，7166616→1145000 bit。26 帧仍超重试阈值，本次未超发送窗口。两名独立审查者指出 QP 51 可越界读下一帧的增量表，本轮 QP 上限 48 未覆盖。待修复后复测，原库保留，LightDM active。

### 2026-12-28 RKMPP D22 HDMI IN 1920×1080p60 → 双离线 HDMI OUT + TS/RTP HEVC CBR 12000 kb/s，AAC CBR 192 kb/s，复测第 61 项网络部分

在 D21 相同 .229 源码、工具链、目录及 CLI 44288cea 上用 23468191、0bba7904 重编，MPP 2661714、FFmpeg 2663222 均 0。两名独立审查者对 56cf391d..0bba7904 限定源码 PASS。保留 [QP 51](https://github.com/videolan/x265/blob/master/source/common/common.h#L150)，只对共享增量表的索引取上界，保留 [VP8 共用模型](https://github.com/rockchip-linux/mpp/blob/c08762ebfadeb4e986d2fed993bc7a54862d3ebe/mpp/codec/rc/vp8e_rc.c#L155-L166) 的实际质量值。板机核实 vp8e_rc.c:162、jpege_rc.c:38 注册，utils/mpi_enc_utils.c:2237–2239 允许 127。本轮未实测 QP 51、VP8 或 MJPEG。
CLI maps 核实 MPP 560734e83-mt-async-reencode-0bba7904 SHA256 b40691850d81be104c0502e0df484905eadbc107d5d119a7da64ae337df81065，FFmpeg 92aec19-mt-pps-cbr-0bba7904 libavcodec 7a6557328a9f1c790b5f97b6da795afeddc6e46caa5933d3873e69f0e312c1f1。257 项校验通过，清单 SHA256 103d5f4239b75b33b883f05f52b588aa5b5ddfef634919648e1fe8d2d8177665，未见 RPATH/RUNPATH，v2 弱引用与导出匹配。

```sh
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mtd22-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd22- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62020
/usr/sbin/tcpdump -i eth0 -s 0 -w /tmp/mtd22.pcap 'udp and dst host 192.168.96.122 and dst portrange 62020-62021' </dev/null 2>/tmp/mtd22.cap & tp=$!; echo CAP=$tp; sleep .3; head -2 /tmp/mtd22.cap; date -u +%s.%N
t=1798439102; d=$((t-$(date +%s))); if [ "$d" -gt 0 ]; then sleep $d; fi; date +%T.%N; LD_LIBRARY_PATH=/home/tang/ffmpeg-rkmpp-92aec19-pps-cbr/lib:/home/tang/ffmpeg-rkmpp-92aec19-pps-cbr/lib/aarch64-linux-gnu:$LD_LIBRARY_PATH /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host 192.168.96.122 --rtp-port 62020 --sdp /tmp/mtd22.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-1 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null >/tmp/mtd22.cli 2>&1 & cp=$!; (while ps -p $cp -o pid=,pcpu=,rss=;do grep "Display mode:" /sys/kernel/debug/dri/0/summary >>/tmp/mtd22.mode; sleep .25;done) >/tmp/mtd22.stats & mon=$!; echo CLI=$cp MON=$mon; sleep 3; grep completed_commits /tmp/mtd22.cli|tail -1; tail -1 /tmp/mtd22.stats; grep -E "libavcodec.so|librockchip_mpp.so" /proc/$cp/maps|tr -s " " |cut -d" " -f6|sort -u|xargs -r sha256sum; tail -2 /tmp/mtd22.cli|cut -c1-178
t=1798439100; d=$((t-$(date +%s))); if [ "$d" -gt 0 ]; then sleep $d; fi; for i in 1 2; do if [ "$i" = 2 ]; then sleep 8; fi; date +%T.%N; runuser -u firefly -- env DISPLAY=:0 XDG_RUNTIME_DIR=/run/user/$(id -u firefly) mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishan.mp4 >/tmp/mtd22.$i 2>&1 & sp=$!; sleep .4; echo RUN=$sp; pgrep -P $sp -a; wait $sp; echo RC=$?; date +%T.%N; tail -c 140 /tmp/mtd22.$i; done
if [ "$(readlink /proc/$cp/exe)" = /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli ]; then kill -INT $cp; fi; wait $cp; echo EXIT=$?; sleep 2; if [ "$(readlink /proc/$tp/exe)" = /usr/sbin/tcpdump ]; then kill -INT $tp; wait $tp; echo CAP=$?; fi; wait $mon; ps -p $cp,$mon,$tp -o pid,comm; tail -3 /tmp/mtd22.cap; systemctl is-active lightdm; fuser /dev/video11; echo fuser=$?
$p=Get-Process -Id 34972; if ($p.ProcessName -eq 'vlc' -and (Get-CimInstance Win32_Process -Filter 'ProcessId=34972').CommandLine -like '*mtd22-vlc.log*') {$p.CloseMainWindow()}; Get-ChildItem out/acceptance/mtd22* -Name
ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd22.ts -map 0:v:0 -map 0:a:0 -f null - </dev/null >/tmp/mtd22.decode 2>&1 & fy=$!;echo FF=$fy;wait $fy;echo DECODE=$?; wc -c /tmp/mtd22.ts /tmp/mtd22.decode; tr '\r' '\n' < /tmp/mtd22.decode |grep -v '^frame=' |head -12; tail -c 175 /tmp/mtd22.decode
```

- .174 runuser/mpv 1193106/1193111、1196420/1196429 均 0，仍缺 libvdpau_rockchip.so。CLI/监控 2669616/2669617，三次读回与 D21 相同，未开 rc_debug。HDMI 出队 3996，4 槽峰租 1，序号连续，DRM PRIME 3975、软件 0。A-1/A-2 3981/3972 样本，均 12328537/11890856 ns，峰 529860602/529874311 ns，均 disconnected，无缺测或无效，提交 0。
- 226 点 RSS 12152→峰及末 31808 KiB，单核均/峰 79.04%/134.01%，工作集 29233152→峰 32571392 B，图峰 107952848 B、124 对象、101203 次预留全释放。D6 漂移脚本 mtd22，67 点原相位 12330 至 33021 ns、滤波 13322 至 23295 ns、末 22652 ns，伸缩 0–3 ppm，无恢复。播放结束桌面仍有效，SIGINT caller_stop 退出 0，封装 aborted，边 22/23 丢 14/23，编码包推弹 31353/31317，workerErrors=0。停止时 VideoEncodeNode 报 Cancelled: graph payload credit waiters were cancelled，CaptureInputNode 报 Cancelled: FFmpegNodeRuntime output channel closed，另见 client 12 driver is not ready!、mpp_buffer_service_deinit cleaning misc group。
- D12 出站脚本 mtd22，在 TS 解析与导出打印 AAC 前加 `print('pes peak B',max((len(u[1]),i+1) for i,u in enumerate(units)), 'sum B',sum(len(u[1]) for u in units))`。抓包 2668445 退出 0，共 61130 报内核丢 0，TS/RTP 解析 2675941/2675973，导出 2676694。媒体生成 61115，提交 61114 + 控制 16。超大、缺参考、窗口不足、过期、迟交、WouldBlock、恢复请求均 0。60569 上 SSRC 1289210479 序号 8962→4539 跨回绕连续，无时间戳回退，最大间隔 53576 µs，55097 上 SR/SDES 各 16。TS CC 断点 0，PCR 793 个最大间隔 96634 µs，AAC 3092 个步长 1920，视频 3959 个步长 1500，PES 视频负载共 68834248 B、峰 85073 B（第 1375 个）。
- VLC 34972 绑定 62020，22 图抽查 1/541/901/1261/1621/2161 可见两段水扇与桌面。首轮缓冲 1083 ms 用时 1007 ms，紧接 playback too late (103310) 和 75/58/42/25/8 ms 迟显，后续未再出现。关闭时 orphaned video window、0x800706F4，退出 0。原 PPS FFmpeg 2677019 离线解 72341084 B TS 得 3959 帧，退出 0，未见损坏。原规格 HEVC 发送连续，未验实际显示或拔插。LightDM active。

### 2026-12-28 RKMPP D23 HDMI IN 1920×1080p60 → 双离线 HDMI OUT + TS/RTP H.264 CBR 12000 kb/s，AAC CBR 192 kb/s，复测第 60 项网络部分

CLI 44288cea，maps 核实与 D22 相同的两份 0bba7904 候选库及哈希。三次读回 rc=1 mode=2 I=P=412504 retries=1 split=out=drop=0 cbr_worker=1 priority=1，未开 rc_debug。

```sh
D:/VideoLAN/VLC/vlc.exe --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mtd23-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd23- --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance rtp://@:62020
/usr/sbin/tcpdump -i eth0 -s 0 -w /tmp/mtd23.pcap 'udp and dst host 192.168.96.122 and dst portrange 62020-62021' </dev/null 2>/tmp/mtd23.cap & tp=$!; echo CAP=$tp; sleep .3; head -2 /tmp/mtd23.cap; date -u +%s.%N
t=1798439360; d=$((t-$(date +%s))); if [ "$d" -gt 0 ]; then sleep $d; fi; date +%T.%N; LD_LIBRARY_PATH=/home/tang/ffmpeg-rkmpp-92aec19-pps-cbr/lib:/home/tang/ffmpeg-rkmpp-92aec19-pps-cbr/lib/aarch64-linux-gnu:$LD_LIBRARY_PATH /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host 192.168.96.122 --rtp-port 62020 --sdp /tmp/mtd23.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-1 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null >/tmp/mtd23.cli 2>&1 & cp=$!; (while ps -p $cp -o pid=,pcpu=,rss=;do grep "Display mode:" /sys/kernel/debug/dri/0/summary >>/tmp/mtd23.mode; sleep .25;done) >/tmp/mtd23.stats & mon=$!; echo CLI=$cp MON=$mon; sleep 3; grep completed_commits /tmp/mtd23.cli|tail -1; tail -1 /tmp/mtd23.stats; grep -E "libavcodec.so|librockchip_mpp.so" /proc/$cp/maps|tr -s " " |cut -d" " -f6|sort -u|xargs -r sha256sum; tail -2 /tmp/mtd23.cli|cut -c1-178
t=1798439358; d=$((t-$(date +%s))); if [ "$d" -gt 0 ]; then sleep $d; fi; for i in 1 2; do if [ "$i" = 2 ]; then sleep 8; fi; date +%T.%N; runuser -u firefly -- env DISPLAY=:0 XDG_RUNTIME_DIR=/run/user/$(id -u firefly) mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback /home/tang/Video_weapon_skin_shuishan.mp4 >/tmp/mtd23.$i 2>&1 & sp=$!; sleep .4; echo RUN=$sp; pgrep -P $sp -a; wait $sp; echo RC=$?; date +%T.%N; tail -c 140 /tmp/mtd23.$i; done
if [ "$(readlink /proc/$cp/exe)" = /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli ]; then kill -INT $cp; fi; wait $cp; echo EXIT=$?; sleep 2; if [ "$(readlink /proc/$tp/exe)" = /usr/sbin/tcpdump ]; then kill -INT $tp; wait $tp; echo CAP=$?; fi; wait $mon; ps -p $cp,$mon,$tp -o pid,comm; tail -3 /tmp/mtd23.cap; systemctl is-active lightdm; fuser /dev/video11; echo fuser=$?
$p=Get-Process -Id 37568; if ($p.ProcessName -eq 'vlc' -and (Get-CimInstance Win32_Process -Filter 'ProcessId=37568').CommandLine -like '*mtd23-vlc.log*') {$p.CloseMainWindow()}; Get-ChildItem out/acceptance/mtd23* -Name
ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd23.ts -map 0:v:0 -map 0:a:0 -f null - </dev/null >/tmp/mtd23.decode 2>&1 & fy=$!;echo FF=$fy;wait $fy;echo DECODE=$?; wc -c /tmp/mtd23.ts /tmp/mtd23.decode; tr '\r' '\n' < /tmp/mtd23.decode |grep -v '^frame=' |head -12; tail -c 175 /tmp/mtd23.decode
```

- .174 runuser/mpv 1216996/1217001、1220205/1220210 均 0，仍缺 libvdpau_rockchip.so。CLI/监控 2688283/2688284，出队 3724，4 槽峰租 1，序号连续，DRM PRIME 3702、软件 0。A-1/A-2 各 3701 样本，均 11898943/11917601 ns，峰 430392008/540427001 ns，均 disconnected，无缺测或无效，提交 0。
- 210 点 RSS 11952→峰及末 31556 KiB，单核均/峰 84.04%/146.24%，工作集 28676096→峰 32313344 B，图峰 111062934 B、125 对象、95970 次预留全释放。D6 漂移脚本 mtd23，63 点原相位 −9921 至 9779 ns、滤波 −7512 至 617 ns、末 549 ns，伸缩 0–3 ppm，无恢复。两段播完桌面仍有效，SIGINT caller_stop 退出 0，封装 aborted，边 22/23 丢 23/23，编码包推弹 29198/29160，workerErrors=0，另见 client 12 driver is not ready!、mpp_buffer_service_deinit cleaning misc group。
- D12/D22 出站脚本 mtd23，抓包 2687529 退出 0，过滤 63259、捕获 63258 与提交总数一致，内核丢 0，TS/RTP 解析 2694432/2694444，导出 2695060。媒体生成及提交 63243 + 控制 15。超大、缺参考、窗口不足、过期、迟交、WouldBlock、恢复请求均 0。48519 上 SSRC 1289210479 序号 8962→6668 连续，无时间戳回退，最大间隔 46835 µs，48931 上 SR/SDES 各 15。TS CC 断点 0，AAC 2879 个步长 1920，视频 3687 个步长 1499/1500/1501 各 1229/1228/1229 次，无原长空档。PES 视频负载 72430468 B、峰 122825 B（第 1305 个）。
- VLC 37568 绑定 62020，21 图抽查 1/541/901/1261/1621/2161 可见两段水扇与桌面。首次缓冲 1083 ms 用时 1011 ms，紧接 playback too late (107851) 和 78/61/45/28/11 ms 迟显，后续未再出现。关闭时 orphaned video window、0x800706F4，退出 0。原 PPS FFmpeg 2695102 离线解 75861008 B TS 得 3687 帧，退出 0，无损坏报告。LightDM active。
- PCR 738 个，出站解析 2698748 发现 4 对墙钟间隔 100297/101097/100346/100141 µs，紧随其后各 66569/66295/67432/67329 µs。每对的 RTP 和 PCR 基值均前进 7500/90000 秒，pacing_maximum_submit_lateness_ns=17403227，deadline_misses=0。原规格 CBR 超帧引发的断流未复现。保留发送调度偏差、迟显、接屏及拔插待查，不计为整项通过。

```sh
python3 - <<'PY'
import os,struct
print('clock',os.getpid())
f=open('/tmp/mtd23.pcap','rb')
assert f.read(4)==bytes.fromhex('d4c3b2a1')
f.read(20)
p=[];n=0
while h:=f.read(16):
 s,u,l,w=struct.unpack('<IIII',h)
 a=f.read(l)
 i=14+4*(a[14]&15)
 src,dst,size=struct.unpack_from('!HHH',a,i)
 if dst!=62020:continue
 b=a[i+8:i+size]; n+=1
 assert b[0]==128 and b[1]&127==33
 stamp=int.from_bytes(b[4:8],'big')
 for j in range(12,len(b),188):
  t=b[j:j+188]
  if t[3]&32 and t[4]>=7 and t[5]&16:
   p.append((n,s*1000000+u,stamp,int.from_bytes(t[6:11],'big')>>7))
def step(a,b):
 return (b[0]-a[0],b[1]-a[1],(b[2]-a[2])%(1<<32),(b[3]-a[3])%(1<<33))
for k,(a,b) in enumerate(zip(p,p[1:])):
 if b[1]-a[1]>100000:print(k,a[0],[step(x,y) for x,y in zip(p[max(k-1,0):k+2],p[max(k-1,0)+1:k+3])])
PY
grep 'scheduled_datagram_sender stage=finished' /tmp/mtd23.cli |tr ' ' '\n' | grep -E 'maximum.*(pacing|residence|release|jitter|late)|deadline_misses|expired_unsubmitted'|head -16
```

### 2026-12-28 RKMPP D24 RTP H.264 2560×1440p60 原流 8111 kb/s → HDMI-A-2 离线直显，未编码、RC 不适用，缺测复现

按授权在 D22、D23 原规格 CBR 断流回归后将 .229 的 /etc/profile.d/ffenv.sh 仅 FF_HOME 一行改为 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr。旧目录 /home/tang/ffmpeg-rkmpp-92aec19-pps 及 /etc/profile.d/ffenv.sh.before-92aec19-pps-cbr-0bba7904 保留。原配置 SHA256 5c920045de076752ed3b2b94029ec65555b9093c43e54ae0c20a40f8ab91c0f5，新配置 08660aeacb34da31be86ab86fa88daa4d3eb026824496cdf9a0e59de2c00a8db。核对两份旧库、D22 清单、独立新登录 ffenv on、pkg-config、ldd 及本轮 CLI maps。MPP 560734e83-mt-async-reencode-0bba7904、FFmpeg 92aec19-mt-pps-cbr-0bba7904 均与 D22 相同，未给 CLI 注入临时路径。ffmpeg/ffprobe -version（2708099/2708101）均报新版本及 client 12 driver is not ready!。已运行进程不自动切换。

用 /home/tang/MediaTranscode 中的本分支源码 44288cea、原 out/build/rk-release、mtenv on 和上述新前缀刷新 FFmpeg 包查找，配置 2708106 退出 0，CMakeCache.txt/build.ninja 新前缀 27/885 处、旧前缀 0。全量重编 2709488 尚在运行，用重链前 CLI（SHA256 567dfac63d9c41c1b877b2e240f8ada52642a1e5ae25063a6debf6569e170ccc）诊断，不作性能验收。

```sh
/home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --media-id hdmi-rtp-h264 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --video-rtp-url rtp://192.168.130.229:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --no-audio --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-2 </dev/null >/tmp/mtd24.cli 2>&1 & cp=$!; (while ps -p $cp -o pid=,pcpu=,rss=;do grep "Display mode:" /sys/kernel/debug/dri/0/summary >>/tmp/mtd24.mode; sleep .25;done) >/tmp/mtd24.stats & mon=$!; echo PID=$cp MON=$mon; sleep 1; grep completed_commits /tmp/mtd24.cli|tail -2; tail -1 /tmp/mtd24.stats; grep libavcodec /proc/$cp/maps|head -1; tail -3 /tmp/mtd24.cli |cut -c1-152; ss -unlp|grep ':61884 '; grep -E 'libavcodec.so|librockchip_mpp.so' /proc/$cp/maps|tr -s ' '|cut -d' ' -f6|sort -u|xargs -r sha256sum; sha256sum /proc/$cp/exe
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200' </dev/null >/tmp/mtd24.1 2>&1 & fp=$!; echo FF=$fp; wait $fp; echo FFRC=$?; tail -c 265 /tmp/mtd24.1
date +%T; ls -l /proc/$cp/fd |grep HDMI;grep " $cp " /proc/locks; grep -E "ts_video_probe|presentation_latency|completed_commits" /tmp/mtd24.cli|tail -4; tail -2 /tmp/mtd24.stats
/usr/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/Video_weapon_skin_shuishan.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?rtcpport=61885&pkt_size=1200' </dev/null >/tmp/mtd24.2 2>&1 & fp=$!; echo FF=$fp; wait $fp; echo FFRC=$?; tail -c 265 /tmp/mtd24.2
date +%T; ps -p $cp -o pid,pcpu,rss,etime;grep completed_commits /tmp/mtd24.cli|tail -2; if [ "$(readlink /proc/$cp/exe)" = /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli ]; then kill -INT $cp; fi; wait $cp; echo EXIT=$?; wait $mon; grep " $cp " /proc/locks; ps -p $cp,$mon -o pid,comm; systemctl is-active lightdm; fuser /dev/video11; echo fuser=$?; ss -unlp|grep 61884
```

- .229 CLI/监控 2723327/2723328 已绑定 61884，A-2 FLOCK 独占；.174 FFmpeg 1261405、1265030 均 943 帧 15.70 s、8220.4 kb/s，退出 0。探测第 25 次 804 报，跳过 29，送 5 AU 得首帧。第一段 943 次到达。第二段完整关键帧恢复，generation=1，receiver_gap_ns=30105036878。clock_wait_packets=0，markers_without_unit=1，keyframe_wait_units=29。准入、DRM PRIME 解码和 RGA 各 1856，软件帧 0，边 3–6 推取各 1856 无丢弃。A-2 disconnected，1856 次均 sink_unmeasured，sink_samples、invalid_time、platform_accepts 均 0。尚未启用 RTP 直显接收时间传递。无音频、网络回送或 VLC。
- D6 ps 脚本 mtd24，301 点 RSS 9252→峰及末 28064 KiB，单核均/峰 7.78%/25.13%，工作集初值和峰 26992640 B，图峰 150265167 B、11 对象，22920 次预留全部释放。停源后保持监听，stalledIntervals=15、workerErrors=0，核对后 SIGINT 退出 0，caller_stop，RawRtpInputNode 报 Cancelled: RTP runtime receive was stopped。锁和监听口释放，LightDM active。

### 2026-12-28 RKMPP D25 HDMI IN 1920×1080p60 → 双离线 HDMI OUT + TS/RTP H.264 CBR 12000 kb/s，AAC CBR 192 kb/s，默认库复核第 60 项网络分支

同一源码 44288cea，D24 配置，原 rk-release 目录对齐已启用的 FFmpeg 92aec19-mt-pps-cbr-0bba7904 和 MPP 560734e83-mt-async-reencode-0bba7904。Release 重编 886 项成功，保留 FFmpeg 弃用警告。两 CLI、枚举工具无 RPATH/RUNPATH，进程映射与 D22 相符。源机独立播放水扇原片两次，间隔 8 秒。下列命令用变量代替环境信息，详单单独留存。

```sh
vlc --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd25-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd25- --scene-path=$CAPTURE_DIR rtp://@:62020
mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --audio-device=$HDMI_AUDIO $SOURCE
media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input $CAPTURE --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 输入原始逐行 1080p60，采集 3363 帧无序号断点，DRM PRIME 3342、软件 0。两个离线端口各有 3352/3341 次到达，缺测、无效、平台接受均 0。单核均/峰 85.11%/136.79%，RSS 12080→32196 KiB，图预留 86852 次全释放。滤波相位 57 点 −7512 至 617 ns，末 224 ns，伸缩 0–3 ppm。两段结束后仍采桌面，caller_stop 退出 0，封装 aborted，捕获节点报告通道关闭，边 22/23 丢 10/21，workerErrors=0。
- 生成媒体 58822，提交 58820 + 控制 14，与抓包一致，停止差 2 报共 376 B。无超大、缺参考、过期、迟交和序号断点。3326 帧步长 1500，2597 个 AAC 步长 1920。666 个 PCR 出站最大间隔 86346 µs，未复现 D23 的超时。离线全解 3326 帧，VLC 可见两段运动与桌面，均退出 0。首次缓冲 1083 ms 用时 1010 ms，紧接 80/63/47/30/13 ms 迟显。保留起播、停止差额及接屏拔插待查，未判整项通过。

### 2026-12-28 RKMPP D25b HDMI IN 1920×1080p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 1920×1080p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 60 项停机尾帧损坏

使用 44288cea 与 D25 默认配套库。命令参数中的环境路径和地址按 D25 表示。

```sh
vlc --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd25b-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd25b- --scene-path=$CAPTURE_DIR rtp://@:62020
mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --audio-device=$HDMI_AUDIO $SOURCE
media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input $CAPTURE --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
ffmpeg -hide_banner -nostdin -nostats -loglevel info -debug_ts -threads:v 1 -i $RUN.ts -map 0:v:0 -an -vf showinfo -fps_mode passthrough -f null -
```

- 水扇原片独立播放三次，各自然结束。两路显示边各入 5825 帧，未接屏端出 5040、丢 785，已接屏端出 2896、丢 2928、余 1。60 fps 输入对 30 Hz 屏，队列峰 1，不能把丢弃统称为超时。平台接受 2896，未测、无效均 0。接收至接受均 58.052 ms，P50/P95/P99 上界 58.720/61.342/61.604 ms，最大 585.936 ms。接收至节点均 24.853 ms，最大 540.913 ms。无拔插状态变化及目视确认，非屏幕出光测量。
- 采集 5826，无序号断点，4 槽峰租 1。DRM PRIME 5804，软件帧 0。单核均/峰 88.04%/137.63%，328 点 RSS 9140→32108 KiB，图峰 114205655 B、126 对象，149315 次预留全释放。漂移 97 点原相位 −9921 至 10063 ns、滤波 −7511 至 617 ns、末 76 ns，伸缩 0–3 ppm、无恢复。播完采集仍运行，SIGINT caller_stop 退出 0，封装 aborted，捕获节点报告通道关闭，workerErrors=0。
- 实抓与提交均为 99526 媒体报 + 23 控制报，无缺参考、超大、过期、迟交、内核丢包、序号或 TS CC 断点。视频 5788 个步长均 1500，AAC 4520 个步长均 1920，PCR 1159 个，最大出站间隔 95252 µs。VLC 见三段水扇与桌面，首次缓冲后 80/64/47/30/14 ms 迟显。离线 FFmpeg 解出 5788 帧，退出 0 仍报 error while decoding MB 38 54, bytestream -5 和 corrupt decoded frame。单线程追至第 5788 帧 PTS 96.45 s，为最后一个 P 帧。停止时媒体生成 99532，未提交 6 报共 6392 B，活动批次 99540–99554 只交至 99549，末 TS 包仍承载 184 B 视频。待修主动停止截断，未通过。

### 2026-12-28 RKMPP D26 RTP H.264 2560×1440p60 原流 8111 kb/s → HDMI 3840×2160p30 直显，未重编码、RC 不适用，第 1 项计时复测

a3ef1e7e 和 a350b00f 按 [WebRTC 接收端](https://webrtc.googlesource.com/src/+/refs/heads/main/video/rtp_video_stream_receiver2.cc#1041) 对有效分片取最早原始收包时间，保留重排时钟和重放调度。按 [RFC 6184 §5.1](https://www.rfc-editor.org/rfc/rfc6184.html#section-5.1)、[RFC 7798 §4.1](https://www.rfc-editor.org/rfc/rfc7798.html#section-4.1) 沿用既有组帧与完整性约束。通过 [FFmpeg COPY_OPAQUE](https://github.com/FFmpeg/FFmpeg/blob/master/libavcodec/avcodec.h#L246-L279) 关联解码帧，仅解码令牌将零起始代次加一，溢出显式失败。两名独立审查者均通过 e4265b0d..a350b00f 的源码。原 rk-release 使用 D25 默认配套库，8 核重编 83 项成功。先启动 CLI 等待绑定，再独立执行同一条 FFmpeg 命令两次。

```sh
ffmpeg -hide_banner -nostdin -re -i $SOURCE -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://$BOARD:61884?rtcpport=61885&pkt_size=1200"
media_transcode_realtime_video_cli --media-id hdmi-rtp-h264 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --progress-timeout-ms 12000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --no-audio --hdmi-out $PORT_2
```

- 两次各 943 帧，15.70 s，8220.4 kb/s，均退出 0。首段 448 次提交，停源后保持监听，第二段换 SSRC，关键帧恢复，generation=1，接收间隔 34985728232 ns。共 1 个标记无完整单元，29 个单元等关键帧，42 个包等时钟。准入、DRM PRIME 解码、RGA 各 1856，软件 0。边 3–5 无丢弃，显示边 6 入 1856、出 906、丢 950。60 fps 源对 30 Hz 屏，队列丢弃不能算作延迟超限次数。
- 节点到达、平台接受、计时各 906，缺测、无效均 0。收包至平台接受均 60668121 ns，P50/P95/P99 上界 56098815/73924607/74973183 ns，最大 875873878 ns 已出现在前 7 个样本。节点前均 27496637 ns、峰 853491016 ns。D24 离线 1856 次缺测，本次接屏计入平台样本，不能直接对比两次的提交总数。
- 302 点 RSS 3216→峰及末 26688 KiB，单核均/峰 10.08%/34.04%，图峰 150265167 B、13 对象，23189 次预留全部释放。无音频、VLC 回送。停源后再次等待，SIGINT caller_stop 退出 0，workerErrors=0。桌面已恢复。第 1 项目视、乱序专项及 Windows 同规格复验仍待进行。

### D25b 后续设计，单源固定音视频网络输出的主动停止

D25b 的 caller_stop 先关闭所有 worker，截断已开始发送的 P 帧。按 [GStreamer EOS](https://gstreamer.freedesktop.org/documentation/additional/design/events.html#eos)、[有界队列](https://gstreamer.freedesktop.org/documentation/coreelements/queue.html#queue:flush-on-eos) 和 [FFmpeg 封装收尾](https://ffmpeg.org/doxygen/trunk/group__lavf__encoding.html) 区分尚未调度的积压和已交给协议栈的完整单元。[RFC 3550 §6.3.7](https://www.rfc-editor.org/rfc/rfc3550.html#section-6.3.7) 对离会报告有发送条件，沿用现有协议节点的决定。

- planner 按已登记的 A/V scheduler 及媒体边规划到 datagram sender 的有序结束路径，启动前核实归属、终点和进度时限。固定合屏沿用聚合器排空，动态分支沿用其入口 EOF。RTSP 由独立发布器管理，未使用该发送器。
- 控制线程只请求并唤醒。调度线程先完成在途事务，再在单元边界发布当前代 EOF，已发布的代次结束按既有屏障处理。已清理的旧代不重启。下游按原队列、截止和背压依次完成封装、协议尾报及端口关闭。无新媒体线程、无额外像素或报文缓存。
- 只统计目标链路的载荷进度及线程完成，失败保留首错，无进展受现有超时约束。重测接屏 D25b 的发送批次、VLC、停源行为、最后帧、RTCP、漂移与资源，同时核对 HEVC、TS/UDP 和分离 RTP。共用 Windows 路径保留待验。

### 2026-12-28 RKMPP D27 HDMI IN 1920×1080p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 1920×1080p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 60 项主动停止复测

使用 6a52855b 与 D25 默认配套库。命令参数中的环境路径和地址按 D25 表示。

```sh
vlc --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd27-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd27- --scene-path=$CAPTURE_DIR rtp://@:62020
mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --audio-device=$HDMI_AUDIO $SOURCE
media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input $CAPTURE --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 为复查 D25b，RKMPP Release 在原构建目录全 8 核重编，22 步完成。水扇原片依次播放三次，自然结束，HDMI IN 仍在采集桌面。SIGINT 后 caller_stop，调度输出排空从 requested 到 completed 用时 250 ms，封装 completed，退出 0。采集节点仍报告通道关闭 Cancelled，workerErrors=0。仅覆盖已调度单元，未承诺排空未调度输入。
- TS 生成、发送与实抓均 105091 个媒体报，另 25 个 RTCP 复合报含 1 次 BYE，积压撤销、缺参考、超大、过期、越期、内核丢包、RTP 序号和 TS CC 断点均 0。视频 6068、AAC 4739，PTS 步长 1500、1920，PCR 1215 个，最大出站间隔 92401 µs。离线 FFmpeg 解码 6068 帧，未复现 D25b 末帧损坏。VLC 见三段画面和桌面，首次缓冲后仍有七次迟显，最大 81 ms。
- 采集 6120 帧，无序号断点，4 槽峰租 1。DRM PRIME 6083，软件帧 0。两显示边各入 6105 帧，未接屏端等待 5215、丢弃 890，接屏端接受 2993、丢弃 3112。测时缺失和无效均 0，接收至节点均值 24.511 ms，至平台接受均值 58.197 ms，P50/P95/P99 上界 57.672/60.293/61.080 ms，峰 570.076 ms。桌面保护在 CLI 停止前启动，收尾后已确认桌面重新接管。未目视、未拔插，平台提交不能证明实际出光。启动和代次交错仍待修复，不计完整验收通过。
- 单核均/峰 82.26%/139.68%，346 点 RSS 12120→32336 KiB，图峰 120307343 B、130 对象，153742 次预留全部释放。漂移 102 点原相位 12330 至 33021 ns、滤波 13322 至 23295 ns、末 22682 ns，伸缩 0–3 ppm，无恢复。

### 2026-12-28 固定音视频输出停止的并发边界

两名独立审查者对 b68fd484..6a52855b 均判定 FAIL。D27 复现条件下尾帧完整，仍缺首帧分片、退代竞态和跨平台证据。按 [GStreamer 序列化事件及 FLUSH](https://gstreamer.freedesktop.org/documentation/additional/design/events.html) 区分有序结束与撤销，按 [watchdog](https://gstreamer.freedesktop.org/documentation/debugutilsbad/watchdog.html) 在媒体流而非控制流上判定停滞。

- 保留现有调度线程和代次仲裁锁。一次停止只保留当前代的一份关闭决定，锁内裁定主动 EOF 与源离开，锁外等背压。首个媒体单元是否已发布由调度线程确认，已开始的事务必须完整交付。控制线程的 Running 通知不作交付凭据。
- 源先离开时必须等发送器确认有序屏障和全体清理，应答前被强制撤销则显式失败。主动结束先获准时保留该代提交权，不再开启新源关闭或清除已排队的 EOF。不增加线程、媒体队列、外部参数或软件像素路径。
- 270b808d 在停止前复查原始工作线程错误。a467b695 对仍可周期发送的报文边不续期，生产者退出后计剩余有限报文，并限制单次轮询睡眠。共同作用于 RKMPP 与 Windows，按指示当前只在 RKMPP 编译。

### 2026-12-28 RKMPP D28 HDMI IN 1920×1080p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 1920×1080p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 60 项主动停止复查

使用 391aea3d 与 D25 默认配套库。命令参数中的环境路径和地址按 D25 表示。

```sh
vlc --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd28-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd28- --scene-path=$CAPTURE_DIR rtp://@:62020
mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --audio-device=$HDMI_AUDIO $SOURCE
media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input $CAPTURE --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 原构建目录使用 8 核完成两轮重编。独立审查发现了依赖外部运行通知、源退代与主动停止交错、首次激活和准备锁反序等问题，修正后两位审查者对 b68fd484 至 391aea3d 的单源调度数据报收尾改动均判通过。依据为 [GStreamer 串行事件](https://gstreamer.freedesktop.org/documentation/additional/design/events.html)、[FFmpeg 复用收尾](https://ffmpeg.org/doxygen/trunk/group__lavf__encoding.html)和 [RFC 3550](https://www.rfc-editor.org/rfc/rfc3550.html#section-6.3.7)。未覆盖将来若开放音频 CopyPacket 时的通道与代次锁顺序，也不代表整个功能或 PR 通过。
- 三次独立播放水扇原片均自然结束，间隔约 8 s、122 s，画面返回桌面后 HDMI 采集持续。SIGINT 后调度输出排空 250 ms，封装 completed，最终 caller_stop、退出 0。178572 个媒体报生成、提交、实抓一致，另 47 个 RTCP 复合报含一次 BYE。内核丢报、RTP 断序、TS CC 断点、缺参考、超大帧、过期、越期和积压撤销均 0。2292 个 PCR，最大出站间隔 92422 µs。视频 11455 帧、AAC 8947 帧，PTS 步长 1500、1920。离线解码 11455 帧，未见 D25b 的尾帧损坏。VLC 见三段水扇和间隔桌面，首次缓冲后 5 次迟显，最大 82 ms。关闭时仍有缩略图窗口错误。
- 采集 11506 帧，序号断点 0，4 槽峰租 1。编码 DRM PRIME 11470、软件帧 0。两显示边各入 11493，未接屏端取 10033、丢 1460，接屏端接受 5732、丢 5761。无测时缺失或无效，接收至节点均值 24.414 ms，至平台接受均值 57.602 ms，P50/P95/P99 上界 57.672/60.555/61.342 ms，峰 554.091 ms。已复核桌面接管。仍缺实际出光和热插拔证据，不计通过。
- 647 点 RSS 3216→32092 KiB，单核均值 81.94%、峰 145.05%，图峰 117425675 B、135 对象，285504 次预留全部释放，workerErrors=0。191 点漂移原相位 −10346 至 10346 ns、滤波 −7512 至 617 ns、末 −33 ns，伸缩 0–3 ppm，未进入恢复。

### 2026-12-28 RKMPP D29 HDMI IN 1920×1080p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 1920×1080p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 60 项长轮询停止诊断

使用 391aea3d 与 D25 默认配套库。命令参数中的环境路径和地址按 D25 表示。

```sh
vlc --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd29-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd29- --scene-path=$CAPTURE_DIR rtp://@:62020
mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --audio-device=$HDMI_AUDIO $SOURCE
media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input $CAPTURE --output-layout mpegts --output-transport rtp --poll-interval-ms 10000 --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 将现有状态轮询间隔设为 10 s。原片自然结束，HDMI IN 持续采集桌面。首个媒体报在 15:55:33.980 出站，running 在 15:55:43.285，随后 15:55:43.772 发 SIGINT，晚于目标窗口。15:55:52.909 请求排空，15:55:52.921 封装和发送工作线程已完成，15:56:02.909 才观察到完成。最终 caller_stop、退出 0，workerErrors=0。边 18 停止时积压 212 帧，图峰从 D28 的 117425675 B 升至 761296534 B，474 对象，36202 次预留全部释放。需排查轮询延迟导致的上游积压。
- 实抓 16275 个媒体报与生成和提交一致，另 7 个 RTCP 复合报含 1 次 BYE，未见序号、CC 断点或超期、超大、缺参考、积压撤销。视频 1134、AAC 885，PTS 步长 1500、1920，PCR 228 次最大间隔 91683 µs。离线解码 1134 帧，VLC 抽查仅见桌面，首次缓冲后 5 次迟显，最大 77 ms。采集 1393 帧、序号断点 0，DRM PRIME 1149、软件 0，接屏端平台接受 571、丢 601，P95 上界 61.866 ms。102 点 RSS 14564→34284 KiB，CLI 单核均值和峰均 70.12%，24 点原相位 12330 至 33022 ns、滤波 13322 至 23120 ns、末 22331 ns，伸缩 0–3 ppm，无恢复。桌面已恢复。无目视和拔插，不计通过。

### 2026-12-28 RKMPP D29b HDMI IN 1920×1080p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 1920×1080p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 60 项运行通知前主动停止

使用 391aea3d 与 D25 默认配套库。命令参数中的环境路径和地址按 D25 表示。

```sh
vlc --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd29b-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd29b- --scene-path=$CAPTURE_DIR rtp://@:62020
mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --audio-device=$HDMI_AUDIO $SOURCE
media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input $CAPTURE --output-layout mpegts --output-transport rtp --poll-interval-ms 18000 --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 18 s 轮询，原片于 15:59:13.341 播完。15:59:07.214 已实抓首个媒体报，15:59:20.592 发 SIGINT 时仍为 waiting_for_random_access，最终直接 retired，全程无 running 通知。15:59:24.111 请求排空，15:59:24.123 发送线程结束，15:59:36.111 报完成，命中 12 s 进度静默上限的等待路径。最终 caller_stop、退出 0，workerErrors=0。上游边 18 再次积压 212 帧，图峰 764422022 B、474 对象，30430 次预留全部释放。
- 15906 个媒体报生成、提交、抓包一致，6 个 RTCP 复合报含 1 次 BYE。RTP 断序、CC 断点、缺参考、超大、超期、积压撤销均 0。视频 1012、AAC 789，PTS 步长 1500、1920，203 个 PCR 最大间隔 90258 µs。离线解码 1012 帧，VLC 见水扇运动和桌面，首次缓冲后 5 次迟显，最大 82 ms。采集 1271 帧无序号断点，DRM PRIME 1027、软件 0，平台接受 510、丢 540，P95 上界 62.390 ms。101 点 RSS 11860→32548 KiB，外采进程累计单核峰 122%、末 49.5%，CLI 长轮询期间 CPU 报 0，不能作为使用率。22 点原相位 −9921 至 9496 ns、滤波 −7512 至 617 ns、末 −450 ns，伸缩 0–3 ppm，无恢复。桌面已恢复。未目视、未拔插，不计通过。

### 2026-12-28 RKMPP D29c HDMI IN 1920×1080p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 1920×1080p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 60 项完成通知复查

使用 bb20f3dd 与 D25 默认配套库。命令参数中的环境路径和地址按 D25 表示。

```sh
vlc --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd29c-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd29c- --scene-path=$CAPTURE_DIR rtp://@:62020
mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --audio-device=$HDMI_AUDIO $SOURCE
media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input $CAPTURE --output-layout mpegts --output-transport rtp --poll-interval-ms 18000 --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 依据 [FFmpeg 调度器的完成信号](https://ffmpeg.org/doxygen/trunk/ffmpeg__sched_8c_source.html)、[C++ 条件变量](https://eel.is/c++draft/thread.condition.condvar)和 [GStreamer 串行 EOS](https://gstreamer.freedesktop.org/documentation/additional/design/events.html#eos)，统一主图与聚合输出的收尾等待。线程释放并发布退出、首错、汇聚关闭或调度确认无发布时通知。监视器先取通知序号再查完成条件，按单调绝对截止等待，扫描跨过截止点后复查媒体计数。唤醒本身不续期。每个完整图、抽离段和新分段各计一份固定条件变量存储，无新增线程或每帧通知。两位独立审查者先后指出 d0090500 漏计和误超时、1ff69f09 漏掉扫描中媒体进度，修正后均通过 391aea3d 至 bb20f3dd 的增量源码复审。Windows 使用同一实现，未编译、未运行。
- 18 s 轮询复现同样的启动窗口。原片播完后于 16:16:18.327 发 SIGINT，首个 RTP 媒体报已于 16:16:06.841 出站。状态从 waiting_for_random_access 直接 retired。16:16:23.677 请求排空，16:16:23.700 发送线程完成并观察到排空完成。排空从 D29b 的 12000 ms 缩短到 23 ms，不含信号桥约 5.35 s 的轮询。采集端收尾 Cancelled，最终 caller_stop、退出 0，workerErrors=0。边 18 入出各 1046，积压从 212 帧降到 0。图峰从 764422022 B 降至 114197212 B、127 对象，27057 次预留全部释放。
- 15642 个媒体报生成、提交、抓包一致，另 6 个 RTCP 复合报含一次 BYE，无断序、CC 错、超大、缺参考、过期、越期、积压撤销。视频 1009、AAC 787，PTS 步长 1500、1920，203 个 PCR 最大间隔 90157 µs。离线解码 1009 帧。VLC 抽查见水扇与桌面，首次缓冲后 5 次迟显，最大 78 ms。采集 1047 帧无序号断点，DRM PRIME 1024、软件 0。接屏端接受 508、丢 538，均值 58.762 ms，P95 和 P99 上界 60.555 ms，峰 570.361 ms，无缺测。62 点 RSS 2880→33412 KiB，进程累计单核峰 94.3%、末 72.1%，CLI 长轮询 CPU 报 0。19 点原相位 13322 至 33022 ns、滤波 13322 至 23120 ns、末 22138 ns，伸缩 0–3 ppm，无恢复。桌面已恢复，未目视、未拔插，不计完整通过。

### 2026-12-28 RKMPP D29d HDMI IN 1920×1080p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 1920×1080p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 60 项运行通知后停止

使用 bb20f3dd 与 D25 默认配套库。命令参数中的环境路径和地址按 D25 表示。

```sh
vlc --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd29d-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd29d- --scene-path=$CAPTURE_DIR rtp://@:62020
mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --audio-device=$HDMI_AUDIO $SOURCE
media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input $CAPTURE --output-layout mpegts --output-transport rtp --poll-interval-ms 10000 --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 10 s 轮询。原片自然播完后 HDMI IN 继续采集桌面。16:19:36.313 状态 running，16:19:41.226 发 SIGINT，16:19:45.915 受理排空，16:19:45.936 发送线程结束并确认完成。排空从 D29 的 10000 ms 降到 21 ms，信号桥仍有约 4.69 s 轮询。caller_stop、退出 0，workerErrors=0。边 18 入出各 1171，积压从 212 降到 0，图峰从 761296534 降至 107915838 B、122 对象，31607 次预留全部释放。68 点 RSS 15096→33100 KiB，CLI 单核均值及峰值均 67.47%。21 点原相位 13322 至 33022 ns、滤波 13322 至 23119 ns、末 22696 ns，伸缩 0–3 ppm，无恢复。
- 16271 个媒体报生成、提交、实抓一致，另 7 个 RTCP 复合报含一次 BYE。无断序、CC 错、超大、缺参考、越期或撤销。视频 1134、AAC 885，PTS 步长 1500、1920，离线解码 1134 帧。采集 1171 帧无序号断点，DRM PRIME 1149、软件 0，接屏平台接受 571、丢 599，P95 上界 61.604 ms，无缺测。VLC 抽查仅桌面，首次缓冲 1083 ms、解码等待 0 ms、音频迟到 108624 µs、5 次视频迟显最大 84 ms。首帧 PTS 相对首 PCR 领先 13625 个 90 kHz 刻度，首帧 PES 晚 50032 µs 出站，按最近 PCR 与实抓间隔推算的首帧余量约 101357 µs。不能据此证明接收端内部处理时间。
- 共 228 个 PCR，实抓一对间隔 100293 µs，相邻两对 83910 和 65790 µs。三对 PCR 和 RTP 时标均前进 7500 个 90 kHz 刻度。媒体报 13068 到 13069 间隔 24715 µs，控制报前出现积压。发送诊断序号 13074 请求等待 175969 ns，等待 API 实耗 24594955 ns，目标晚醒 24432403 ns，提交耗时 87793 ns。未观察到提交截止违约。保留实际出站间隔异常，尚不能确定内核延迟原因。桌面已恢复，未目视、未拔插，不计完整通过。

### 2026-12-28 RKMPP D29e HDMI IN 1920×1080p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 1920×1080p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 60 项首次发布前停止

使用 bb20f3dd 与 D25 默认配套库。命令参数中的环境路径和地址按 D25 表示。

```sh
vlc --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd29e-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd29e- --scene-path=$CAPTURE_DIR rtp://@:62020
mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --audio-device=$HDMI_AUDIO $SOURCE
media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input $CAPTURE --output-layout mpegts --output-transport rtp --poll-interval-ms 20 --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
```

- 水扇原片在独立电脑自然播完，随后采集持续输出的 HDMI 桌面。CLI 报告等待随机访问点时发送 SIGINT，88 ms 后同一毫秒记录 requested 和 before_publication，46 ms 后输出 retired，caller_stop 退出 0。workerErrors 和预算压力失败均为 0，载荷峰值 5,136,384 B，结束归零。CPU 单核均值/峰值 17.78%/53.33%，8 次采样 RSS 5,580 → 29,900 KiB，短时启动数据不能判定长期趋势。
- HDMI 提交和延迟样本均为 0，VLC 未出图，无有效 A/V 漂移样本。抓包仅有文件头，过滤器计数 2，内核丢包 0，不能据此断言线上无包。验证范围仅为首发前停止，未执行离线解码、目视或物理拔插。桌面已恢复。

### 2026-12-28 RKMPP D30 HDMI IN 1920×1080p60 → HDMI OUT 3840×2160p30 + TS/RTP HEVC 1920×1080p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 61 项接屏复测

使用 bb20f3dd 与 D25 默认配套库。命令参数中的环境路径和地址按 D25 表示。

```sh
vlc --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd30-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd30- --scene-path=$CAPTURE_DIR rtp://@:62020
mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --audio-device=$HDMI_AUDIO $SOURCE
media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input $CAPTURE --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 水扇原片三次自然结束，HDMI IN 持续采集。4818 帧无序号断点，编码器 DRM PRIME 4794、软件 0。未接屏等待分支和接屏分支分别丢 236、2423 帧。接屏 2393 次接受全部计时，均值 49.239 ms，P50/95/99 上界 49.021/51.642/52.167 ms，最大 565.083 ms。首份非空统计仅 2 次接受就已达最大值，其中到显示节点最大 530.358 ms，后续最大值未增加。仍需核对起播积压。
- 78048 媒体报、20 个 RTCP 复合报含一次 BYE，生成、提交与实抓对应，RTP 序号及 CC 无断点，无超大、缺参考、过期或迟交。视频 4779、AAC 3733，PTS 步长 1500、1920。957 个 PCR，实抓最大间隔 93539 µs。首帧 PTS 比首 PCR 领先 13880 个 90 kHz 刻度，首 PES 晚 52979 µs 出站。离线 4779 帧解码退出 0。VLC 抽查三段运动和间隔桌面，初始缓冲 1083 ms、音频迟到 108767 µs，视频迟显 5 次最大 80 ms，关闭时有缩略图错误。
- CLI 单核 CPU 均值/峰值 87.63%/139.13%，272 点 RSS 19328→32620 KiB，图载荷峰值 114203549 B、末 0。漂移 81 点原相位 12330 至 33021 ns，滤波 13322 至 23295 ns、末 22419 ns，伸缩 0–3 ppm，无恢复。16:29:48.289 请求排空，.301 完成，.306 采集节点报告输出通道已关闭的 Cancelled。边 18 无积压，workerErrors=0，caller_stop 退出 0。桌面已恢复。未目视、未拔插。

### 2026-12-28 RKMPP D31 HDMI IN 1920×1080p60 → HDMI OUT 3840×2160p30 + TS/UDP H.264 1920×1080p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 58 项接屏复测

使用 bb20f3dd 与 D25 默认配套库。命令参数中的环境路径和地址按 D25 表示。

```sh
vlc --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd31-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd31- --scene-path=$CAPTURE_DIR udp://@:62020
mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --audio-device=$HDMI_AUDIO $SOURCE
media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input $CAPTURE --output-layout mpegts --output-transport udp --progress-timeout-ms 12000 --output udp://$RECEIVER:62020 --video-codec h264 --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 水扇原片三次自然结束，切回桌面后持续采集。采集 4713 无断号，编码器 DRM PRIME 4690、软件 0。等待、接屏分支各丢 413、2371 帧。接屏 2340 次接受全部计时，均值 52.278 ms，P50/95/99 上界 52.167/54.788/55.050 ms，最大 562.143 ms 在首批 3 次内，到显示节点已达 542.243 ms。16:34:02.097 首帧进入硬件转发，.098 首次同步放行，.193 网络报告运行。
- 84447 个媒体报，生成、提交、实抓相符，最大间隔 46973 µs，无超大、缺参考、过期、迟交或 CC 断点。视频 4675、AAC 3651，PTS 步长 1500、1920。936 个 PCR，最大间隔 98305 µs。首帧 PTS 比首 PCR 领先 13260 个 90 kHz 刻度，首 PES 晚 46973 µs。离线解码 4675 帧退出 0。VLC 抽查三段画面和空档桌面，初始缓冲 1083 ms，音频迟到 109092 µs，视频迟显 5 次最大 79 ms。VLC 在停止请求及 EOF 后报告缓冲迟到丢弃 12587071 µs，末读取位置和发送、抓包 TS 字节数同为 102079112，未见相应时长断流。关闭有缩略图错误。
- CPU 单核均值/峰值 84.13%/149.22%，266 点 RSS 7768→32040 KiB，图载荷峰值 114184881 B、末 0。79 点原相位 12330 至 33021 ns，滤波 13322 至 23295 ns、末 22905 ns，伸缩 0–3 ppm，无恢复。16:35:20.081 排空，.085 完成，.096 采集节点报告通道关闭 Cancelled，边 18 无积压，workerErrors=0，caller_stop 退出 0。恢复桌面，未目视或拔插。

### 2026-12-28 RKMPP D32 HDMI IN 1920×1080p60 → HDMI OUT 3840×2160p30 + TS/UDP HEVC 1920×1080p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 59 项接屏采集中止

使用 bb20f3dd 与 D25 默认配套库。命令参数中的环境路径和地址按 D25 表示。

```sh
vlc --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd32-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd32- --scene-path=$CAPTURE_DIR udp://@:62020
mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --audio-device=$HDMI_AUDIO $SOURCE
media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input $CAPTURE --output-layout mpegts --output-transport udp --progress-timeout-ms 12000 --output udp://$RECEIVER:62020 --video-codec hevc --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 水扇原片三次自然播放完毕，桌面继续出信号。16:39:42.597 采集节点失败，原始错误 `IoFailure: HDMI VIDIOC_QUERY_DV_TIMINGS (native=22)`，.910 输出 failed、retired，CLI 自行退出 1，早于 16:39:43.825 停止检查。workerErrors=1，复用器 aborted。内核在 16:39:42.894–.901 记录接收器停止采集，无明确拔线或失锁记录。16:40:57 复查供电 1，检测和配置均为 1920×1080p60、148500000 Hz、BGR3。不能用事后采样断定故障瞬间信号状态。
- 采集 4517 帧无断号，编码输入 DRM PRIME，无正常结束汇总。等待、接屏分支各丢 586、2273。接屏 2244 次接受全部计时，均值 54.943 ms，P50/95/99 上界 54.788/57.410/57.672 ms。首批 3 次内达最大 545.812 ms，到节点最大 535.586 ms，首次同步放行 33 视频、87 音频。单核 CPU 均值/峰值 85.04%/150.54%，256 点 RSS 11880→33892 KiB，图载荷峰值 111108795 B、结束归零。漂移 76 点原相位 12330 至 33021 ns，滤波 13322 至 23295 ns、末 22861 ns，伸缩 0–3 ppm，无恢复。
- 中断前 74429 个媒体报，生成、提交、抓包相符，最大间隔 44513 µs，未见超大、缺参考、过期、迟交或 CC 断点。视频 4481、AAC 3499，PTS 步长 1500、1920，897 个 PCR 最大间隔 92523 µs。离线解码 4481 帧退出 0。VLC 抽查三段运动与间隔桌面未见花屏，初始音频迟到 111968 µs，视频迟显 6 次最大 85 ms。停止请求、读至 89128168 B 及 EOF 后有缓冲迟到丢弃 12603790 µs 和缩略图错误。桌面已恢复，未目视拔插，本轮失败。

### 2026-12-28 RKMPP D33 RTP H.264 2560×1440p60 原流 8111 kb/s → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 6 项双轨换代诊断

使用 bb20f3dd 与 D25 默认配套库。命令参数中的环境路径和地址按 D25 表示。

```sh
vlc --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd33-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd33- --scene-path=$CAPTURE_DIR rtp://@:62020
ffmpeg -hide_banner -nostdin -re -i $SOURCE -map 0:v:0 -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye "rtp://$BOARD:61884?rtcpport=61885&pkt_size=1200" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye "rtp://$BOARD:61886?rtcpport=61887&pkt_size=1200"
media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 两次独立发流各 943 帧，间隔 8 秒。16:44:17.230 获得新代完整关键帧，两次停源均清退相应代，最后进入 waiting_for_input，主动停止得到 source_retired、caller_stop 退出 0。经同步释放、解码、两级 RGA 和编码的 DRM PRIME 帧 1856，软件帧 0。等待、接屏边各丢 160、961。接屏平台接受 895 次，全数缺输入时间，另口 1696 次尝试也全缺。对照 D26 单视频 906 次均有时标，不能把缺测记作零延迟。
- CPU 单核均值/峰值 52.22%/263.69%，243 点 RSS 13660→37148 KiB。图峰值 156275032 B，末 0，workerErrors=0。两代漂移各 15 点，原相位 7228 至 25936、−8079 至 8219 ns，滤波 15552 至 25652、−835 至 5669 ns，末 15692、−51 ns，伸缩 −2 至 0 ppm，无恢复。两代复用 aborted，分别 9、8 个发布前过期，调度欠时最大 1216673806、1466666665 ns。超大、缺参考、发送过期和迟交为 0。
- 媒体报 18254+17676，RTCP 5+5，实抓与提交相符。同一 SSRC 序号连续，但换代时 RTP、RTCP 源端口均变化，D12 风险仍在。四个 PID 均有 discontinuity_indicator，视频 PID 先以无载荷 PCR 包标记，无未标记 CC 跳变。第 938 个视频 PES 含 SPS、PPS、IDR，距上个 PES 8542826 µs，PTS 跨度 8541844 µs。跨代 PCR 墙钟间隔 7229307 µs。视频 1845、AAC 1443，代内 PTS 步长 1500、1920，离线解码 1845 帧退出 0。VLC 抽查两段运动，初始视频迟显 5 次最大 80 ms。换代时 PSI 连续计数告警、缓冲丢弃和最长 7559 ms 迟显，保留排查。已恢复桌面，无新增拔插证据。

### 2026-12-28 RKMPP D34 RTP H.264 2560×1440p60 原流 8111 kb/s → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 6 项双轨同步计时候选复测

使用 aa2f3e34 与 D25 默认配套库。命令参数中的环境路径和地址按 D25 表示。

```sh
vlc --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd34-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd34- --scene-path=$CAPTURE_DIR rtp://@:62020
ffmpeg -hide_banner -nostdin -re -i $SOURCE -map 0:v:0 -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye "rtp://$BOARD:61884?rtcpport=61885&pkt_size=1200" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye "rtp://$BOARD:61886?rtcpport=61887&pkt_size=1200"
media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 两次独立发流各 943 帧，间隔 8 秒。16:56:22.855 新代完整关键帧就绪。两次停源清退各自代，末段保持 waiting_for_input，主动停止得到 source_retired、caller_stop 退出 0。解码、两级 RGA 和编码各 1856 帧 DRM PRIME，软件帧 0。等待、接屏边分别丢 116、960。接屏受理 452+444 次，全部缺测，另口 1740 次尝试也全缺。D33 的计时问题仍存在，不能将本轮记作修复通过。
- CPU 单核均值/峰值 19.02%/195.83%（含约 141 秒空闲），635 点 RSS 4720→38360 KiB。图峰值 156120697 B，末 0，workerErrors=0。两代漂移各 15 点，原相位 4960 至 23668、−8079 至 8219 ns，滤波 13284 至 23384、−835 至 5669 ns，末 13424、−51 ns，伸缩 −2 至 0 ppm，无恢复。两代复用 aborted，各 9、8 个发布前过期，调度欠时最大 1216676074、1466666665 ns。超大、缺参考、发送过期和迟交为 0。
- 媒体报 18254+17676，RTCP 5+5，实抓与提交相符。同一 SSRC 序号连续，RTP、RTCP 源端口均变化。四个 PID 均有不连续标记，无未标记 CC 跳变。第 938 个视频 PES 含 SPS、PPS、IDR，距上个 PES 8537349 µs，PTS 跨度 8536344 µs，跨代 PCR 墙钟间隔 7222421 µs。视频 1845、AAC 1443，代内 PTS 步长 1500、1920，离线解码 1845 帧退出 0。VLC 可见两段运动，初始迟显 5 次最大 82 ms，换代仍有 PSI 告警、缓冲丢弃和最长 7554 ms 迟显。已恢复桌面，无新增现场证据。
- 两名独立审查者对 aa2f3e34 同判 FAIL。同步解码在 RKMPP 上按提交顺序取首包时间，[FFmpeg 收发契约](https://ffmpeg.org/doxygen/8.0/group__lavc__encdec.html)允许丢帧和重排，无法据此保证归属。须核验打开后的逐帧关联能力和令牌预算，同时继续定位首收时刻丢失点。

### 2026-12-29 RKMPP 同步解码与滤镜计时复审

- 7f885ef7 从支持逐帧令牌的已打开解码器读回持有量，禁止按提交顺序发布接收时间。ee940d20 让同步 Canonical 滤镜按输出令牌恢复对应输入时刻，避免延迟出帧误配。依据 [FFmpeg 收发契约](https://ffmpeg.org/doxygen/8.0/group__lavc__encdec.html) 和 [AVFrame 引用语义](https://ffmpeg.org/doxygen/8.0/structAVFrame.html)。
- 09:53:26 从 codex/hdmi-out 的 ee940d20 同步至 /home/tang/MediaTranscode，7 个文件同步前后均核验哈希。沿用 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr，原 out/build/rk-release 全 8 核重编 50/50 退出 0。该目录 media_transcode_realtime_video_cli 的 SHA-256 为 8de0e1d352f34cace86a5d3dc265b904a71a3abe461bb4ec62586c6f4b84201c。
- 两名独立审查者对 e2eb09df..ee940d20 静态复审均为 PASS。D34 仍为失败记录。待实测双代 RTP、带 B 帧的 TS 和热插拔。水扇原片无 B 帧，不能单独证明重排正确。Windows 共享逻辑待验。

### 2026-12-29 RKMPP D35 RTP H.264 2560×1440p60 原流 8111 kb/s → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 6 项双轨同步计时修复复测

使用 ee940d20 与 D25 默认配套库。命令参数中的环境路径和地址按 D25 表示。

```sh
vlc --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd35-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd35- --scene-path=$CAPTURE_DIR rtp://@:62020
ffmpeg -hide_banner -nostdin -re -i $SOURCE -map 0:v:0 -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye "rtp://$BOARD:61884?rtcpport=61885&pkt_size=1200" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye "rtp://$BOARD:61886?rtcpport=61887&pkt_size=1200"
media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 两段独立发流各 943 帧，间隔 8 秒，09:59:40.461 第二代完整关键帧就绪。两代清退完成，末段等待输入，主动停止得到 source_retired、caller_stop、退出 0。停机时解码和两个收包节点报告 Cancelled，workerErrors=0。解码、两级 RGA、编码各 1856 帧 DRM PRIME，软件 0。两显示边丢弃 85、963。桌面已恢复，未目视或拔插。
- 接屏受理 450+443，893 次全有样本（D34 为 0/896）。未接屏口 1771 次尝试均有到达时间，平台接受 0。两口无无效时间。接屏首收至节点平均 53.523 ms，至平台平均 86.615 ms，P50/P95/P99 上界 77.595/98.566/251.658 ms。首 6 次峰值 856.457 ms，449→450、892→893 时峰值升至 2027.749、2037.046 ms，与停源清退重叠。09:59:33.784 开始排空音频，33.792 有迟交和迟入复用日志，33.869 清退确认，33.948 统计已更新。不能凭轮询时间判定实际提交在清退之后。
- 单核 CPU 均值/峰值 57.18%/245.83%，225 点 RSS 4224→39052 KiB。图峰 156142997 B，44702 次预留全部释放。两代漂移各 15 点，原相位 9495 至 28203、−8079 至 8219 ns，滤波 17819 至 27919、−835 至 5669 ns，末 17959、−51 ns，伸缩 −2 至 0 ppm，无恢复。两代复用 aborted，发布前过期 9、8，最大欠时 1133338204、1466666665 ns。超大、缺参考、发送过期和迟交 0。
- 实抓媒体报 18253+17676，RTCP 5+5，提交相符。SSRC 不变，序号连续，媒体和控制源端口均改变，保留 [RFC 3550 §8.2](https://www.rfc-editor.org/rfc/rfc3550.html#section-8.2) 的环路误判风险。四 PID 均有不连续标记，未标记 CC 跳变 0。视频 PES 938 带 SPS、PPS、IDR，跨代间隔 8484292 µs，PTS 跨度 8482878 µs。PCR 跨代 7252953 µs，代内 101715、101567、101036 µs 三次超过 100 ms，对应 PCR、RTP 均进 7500 刻度。视频 1845、AAC 1443，代内步长 1500、1920，离线解码 1845 帧退出 0。VLC 抽查两段运动，有初段迟显、缓冲清空、换代 PSI 告警及最长 7497 ms 迟显。本轮确认双轨计时覆盖，未证明重排和停源尾帧时限，不计整项通过。

### 2026-12-29 RKMPP D36 RTP H.264 2560×1440p60 原流 8111 kb/s → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 6 项同会话发送端口保留复测

使用 0b5037cd 与 D25 默认配套库。命令参数中的环境路径和地址按 D25 表示。

```sh
vlc --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd36-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd36- --scene-path=$CAPTURE_DIR rtp://@:62020
ffmpeg -hide_banner -nostdin -re -i $SOURCE -map 0:v:0 -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye "rtp://$BOARD:61884?rtcpport=61885&pkt_size=1200" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye "rtp://$BOARD:61886?rtcpport=61887&pkt_size=1200"
media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 2026-12-29 10:10，功能分支 0b5037cd 同步 5 个文件并核验散列。板机原工程 out/build/rk-release 用 D25 前缀 8 核增量编译 12/12，实时 CLI 的 SHA-256 为 52cf0e4446e0738ea09af0759a2fe0a02156c511178bfb58b595dc0dc18fc65d。进程实际加载的 avcodec 和 MPP 与 D25 一致。独立静态审查一人通过，一人指出保留套接字后迟到的时间戳可能占用 Windows 缓冲或误计入下一代，待修复。未编译 Windows。
- 两次独立发流相隔 8 s，各 943 帧、退出 0。输入抓包 31018 包，每次视频 14823 包 15954495 字节、音频 676 包 625717 字节，序号连续且各自与末次 SR 一致。两次 BYE 后均无后续 RTP，视频尾包至 BYE 相差 0 和 10.203 ms。音频首次排空分别约晚于 BYE 2004 和 2003 ms，出现 9 和 8 个未发布过期 AU。显示提交从 449 到 450、893 到 894 时出现峰值。保留原窗口，继续查证完整性判断。
- 两代同一 RTP 源端口、同一 RTCP 源端口和同一 SSRC。输出 35930 RTP + 10 RTCP，与提交一致。两侧抓包内核丢包均 0，RTP 无断序或时间戳回退，两段间空档 7.169 s。四个 TS PID 均标记不连续，段间 PCR 间隔 7169.892 ms，段内未见大于 100 ms，离线解码 1845 帧、退出 0。VLC 两段均取得不同场景帧，但有迟帧、清缓冲和丢帧警告。板机时间戳来源为 0，未取得内核发送时间戳覆盖。
- HDMI-A-1 等待中跳过 1742 帧。HDMI-A-2 接受和计时均 894 次，平均 86.810 ms，P95 上界 99.090 ms，最大 2043.973 ms。解码、两条 RGA、编码各 1856 帧，软件帧 0。两代各 15 个同步样本，滤波漂移 15.552～25.652 和 −0.835～5.669 μs。CPU 单核平均 16.41%、峰值 245.16%，748 次采样 RSS 4904 至 36932 KiB，图内存峰值 156151918 字节，回收后 0。边 37/38 分别丢弃 114/962，保留 MPP client 12 未就绪告警。
- 两次清退后进入等待，确认源退出再中断本轮 CLI，caller_stop 退出 0，两个输入记录 Cancelled，workerErrors=0。VLC 无主窗口，按本轮 PID 清理。桌面定时恢复先于 CLI 退出，复核仅登录界面后重新启动显示管理器，确认 Xorg 取得主控且为 4K30。未做物理拔插及现场目视，本轮仅作诊断。

### 2026-12-29 RKMPP D37 RTP H.264 2560×1440p60 原流 8111 kb/s → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 6 项同套接字跨代发送时间戳复测

使用 13a07885 与 D25 默认配套库。命令参数中的环境路径和地址按 D25 表示。

```sh
vlc --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd37-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd37- --scene-path=$CAPTURE_DIR rtp://@:62020
ffmpeg -hide_banner -nostdin -re -i $SOURCE -map 0:v:0 -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye "rtp://$BOARD:61884?rtcpport=61885&pkt_size=1200" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye "rtp://$BOARD:61886?rtcpport=61887&pkt_size=1200"
media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 2026-12-29 10:26，分支 13a07885 同步 6 个文件并核验散列。在原工程 out/build/rk-release 用 D25 前缀 8 核编译完成 14/14。实时 CLI SHA-256 为 5d2e7fea6a65e51bf35aca160df4b05d1fd9d6eb733d4bbd57e117b0096355ff，实际加载 D25 两库，未见 RPATH/RUNPATH。仅在 RKMPP 编译。
- [Linux 5.10 时间戳接口](https://docs.kernel.org/5.10/networking/timestamping.html)支持按报文申请。板机旧编译门禁把枚举误作宏。内核回环五包全申请返回 0～4，仅申请第 1、3、5 包返回 0、1、2。发送线程独占原套接字和控制存储，编号按请求的已提交前缀推进，错误队列按计划容量读取。内核可能在分配 skb 前取号，整批阻塞且首包取号时保留 Report/Fail 语义，禁止猜测编号。见 [内核发送代码](https://github.com/torvalds/linux/blob/v5.10/net/ipv4/ip_output.c#L934-L936)。
- 按 [Winsock 时间戳规范](https://learn.microsoft.com/en-us/windows/win32/winsock/winsock-timestamping)保留已提交未取回 ID，复用现有表并占用原预算，取回后释放。Linux 迟到旧代事件单列。两位独立审查者对 0bde884c..13a07885 均给出静态 PASS。长期缺失回执可能增加轮询代价，内核编号失去依据后同一套接字不再采新证据。此次未触发上述情形，Windows 运行仍待验。
- 原片独立发两遍相隔 8 s，各 943 帧、退出 0。四个输入 SSRC 首份 SR 均为零计数，末次计数均匹配。输入 31018 包，输出 35930 RTP + 10 RTCP，两侧零内核丢包。RTP/RTCP 各自源端口未变，SSRC 与序号连续。两代规划采样各 4397，均追踪并收到 4397，未丢失、迟到、错配或重复。各代媒体提交 18254 和 17676，另各 5 个控制包，提交未过截止时间。采样覆盖仅限规划窗口。
- 两次音轨排空仍晚于 BYE 约 2003 和 2004 ms，未发布过期 AU 为 9 和 8。PCR 跨段 7206.416 ms，段内有一次 100.125 ms，PCR 数值步长 7500。四个 PID 均有不连续标志。离线解码 1845 帧退出 0。VLC 两段场景帧有变化，仍报 PSI PID 0、256 期待 10 收到 0、迟显最高约 7538 ms 及缩略图告警。不能由换代源端口保持推定播放无间断。
- HDMI-A-1 等待跳过 1724 帧。HDMI-A-2 提交计时 896/896，平均 86.306 ms、P95 上界 99.090 ms、最大 2043.388 ms，尾帧峰值仍在。解码、两条 RGA 和编码各 1856 帧，软件帧 0。每代 15 个同步样本，滤波漂移 15.552～25.652 和 −0.835～5.669 μs。单核平均 48.00%、峰值 232.26%，262 次采样 RSS 从 13448 至 36680 KiB，图峰值 156203075 字节、最终归零。边 37/38 丢弃 132/960，保留 client 12 未就绪告警。等待时长不同，不能与 D36 直接比较 CPU 均值。
- 清退两次并进入等源后通知 CLI 停止，两个输入 Cancelled，workerErrors=0，caller_stop 退出 0。VLC 退出 0，桌面主控及 4K30 已恢复。未拔插、未现场目视，诊断记录。

### 2026-12-29 RKMPP D38 RTP H.264 2560×1440p60 原流 8111 kb/s → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 6 项排空阻塞分轨计时

使用 b97a38d7 与 D25 默认配套库。命令参数中的环境路径和地址按 D25 表示。

```sh
vlc --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd38-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd38- --scene-path=$CAPTURE_DIR rtp://@:62020
ffmpeg -hide_banner -nostdin -re -i $SOURCE -map 0:v:0 -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye "rtp://$BOARD:61884?rtcpport=61885&pkt_size=1200" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye "rtp://$BOARD:61886?rtcpport=61887&pkt_size=1200"
media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 2026-12-29 10:36，分支 b97a38d7 同步 1 个源文件并核验散列。在原工程 out/build/rk-release、D25 前缀下 8 核重编排空计时诊断，4/4 完成。实时 CLI SHA-256 为 014691beafbf06f71f5e8c1908f2f5b40e2d9ef303a14a0842a1299ea6c4f4ea，加载 D25 两库，无 RPATH/RUNPATH。仅编译 RKMPP。
- 原片独立发两遍间隔 8 s，每遍 943 帧退出 0。每代输入视频 14823、音频 676 个 RTP 包，序号无缺口。输入抓到 31018 包。输出抓到 35920 包，过滤器计数多 1，内核报告两侧均零丢包。输出 35910 RTP 和 10 RTCP，媒体和控制各自源端口保持，RTP 序号连续。两代各追踪并收到 4397 个发送时间戳，丢失、迟到、错配均为 0，提交超时为 0。
- 重排上限音频 40.351199 ms、视频 30.201274 ms。音频捕获水位迟于截止时间 1951.463/1951.499 ms，封口迟 1962.013/1961.843 ms。视频水位迟 1971.962/1971.928 ms，封口迟 1972.859/1972.030 ms。两代均受空闲接收 2000 ms 阻塞影响，未发布过期 AU 各 8 个。按 [RFC 3550](https://www.rfc-editor.org/rfc/rfc3550.html#section-6.2.1) 保留 BYE 后迟到包窗口，参照 [GStreamer](https://github.com/GStreamer/gstreamer/blob/main/subprojects/gst-plugins-good/gst/rtpmanager/gstrtpjitterbuffer.c) 独立唤醒截止等待并按序排空，不能用 SR 计数提前封口。
- 四个 PID 带不连续标志，PCR 跨段 7214.334 ms，段内没有超过 100 ms。离线解码 1846 帧退出 0，首个视频 PTS 为 2³³−90，随后为 1410，保留 DTS 乱序、末尾无 PTS、client 12 未就绪告警。VLC 两段共 17 张场景帧可见变化，无主窗口可关闭，核对进程后清退退出 −1，日志可能不完整。
- HDMI-A-1 等待跳过 1746 帧。HDMI-A-2 提交计时 895/895，平均 86.053 ms、P95 上界 98.042 ms，最大 2038.477 ms。硬解和一条 RGA 各 1846，另一条 RGA 与编码各 1856，软件帧 0，计数不等。每代 15 个同步样本，滤波漂移 15.552～25.652、−0.835～5.669 μs。单核平均 43.53%、峰值 230.37%，283 次 RSS 从 13444 至 36856 KiB，图峰值 156221401 字节，最终归零。边 37/38 丢弃 100/951。
- 两次清退进入等源后通知 CLI 停止，两个输入 Cancelled，workerErrors=0，caller_stop 退出 0。桌面主控及 4K30 已恢复。未拔插、未现场目视，诊断记录。

### 2026-12-29 RKMPP D39 RTP H.264 2560×1440p60 原流 8111 kb/s → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 6 项空闲截止复测与输入缺包

使用 5ba470ba 与 D25 默认配套库。命令参数中的环境路径和地址按 D25 表示。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63039 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd39-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd39- --scene-path=$CAPTURE_DIR rtp://@:62020
ffmpeg -hide_banner -nostdin -re -i $SOURCE -map 0:v:0 -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye "rtp://$BOARD:61884?rtcpport=61885&pkt_size=1200" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye "rtp://$BOARD:61886?rtcpport=61887&pkt_size=1200"
media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 2026-12-29 10:47 和 10:57，在原工程从当前功能分支同步 e73aff06 的 11 个文件，再同步 5ba470ba 的 5 个文件，均核对散列。为修复空闲接收和审查发现的竞态，用 D25 前缀在 out/build/rk-release 分别 8 核构建 331/331 和 155/155，保留 AVCodec::sample_fmts、pix_fmts 弃用警告。实时 CLI SHA-256 依次为 c43dc00606a4cd774d1d52ad49a9852c3ecce39e9d3a424639020ea0c0031e4d、c7b9c98e4ef03ac4588ba7a2ff8fe83b9bc494d38a8ad2f7d8b7c983a71f071a，本轮运行后者，实载 D25 两库，无 RPATH/RUNPATH。只在 RKMPP 编译。
- 依 D38 的 [RFC 3550](https://www.rfc-editor.org/rfc/rfc3550.html#section-6.2.1) 和 [GStreamer](https://gstreamer.freedesktop.org/documentation/rtpmanager/rtpjitterbuffer.html) 排空依据，接收者打戳和空闲水位读取共用原租约锁，首个观测保护未发布批次。共享组只弱引用对端，单轨 BYE 登记后唤醒，不续期。无新线程或队列，原对象尺寸计费。重排到期看 RTP，时钟老化看 RTCP，封口检查两者。依据为用户态观测，不代表网卡到达时间。两位审查者曾发现补洞包及早到刷新与通知竞争、晚到包被接纳，修复后对 0b63d7e6..5ba470ba 均静态 PASS。Windows 仅审查。
- 水扇原片分两次发出，间隔 8 s，各 943 帧、退出 0。第一段末 SR 计 14823 个视频包，板机入口仅 13978，首 5 秒有 89 处缺口、共缺 845 个包，CLI 的 89 次超窗口和缺包总数均一致。第二段 14823 个视频包及两段各 676 个音频包序号连续。视频预读 4185 加运行期 24616，恰等于入口 28801，四个输入套接字丢弃均为 0，不能据此区分发端和网络。输入抓包 30172，输出 29232，均无内核抓包丢失。
- 音频、视频的重排窗口分别 41.804、30.397 ms，读超时仍为 2000 ms。相对各自截止时间，两段音频封口只晚 0.192/0.282 ms，视频晚 0.105/0.157 ms。两代未发布过期 AU 均为 0。首代从封口到清退仍约 9.7 s，不能把封口改善视作整体低延迟。
- 输出 29224 RTP、8 RTCP。RTP 序号连续，每代时间戳实收 4397/4397，无提交超时。四个 PID 有不连续标志，PCR 跨段 3530.050 ms，未见段内超 100 ms。硬解、两条 RGA、编码及离线解码各 1526 帧，软件帧 0，离线解码退出 0，保留 client 12 未就绪。VLC 16 张场景帧可见变化，PID 0、256 期待 7 收到 0，音频迟到 112121 µs，画面迟显最高 2597 ms，另有读错误、缩略图告警。shutdown 未退出，quit 正常退出 0。
- HDMI-A-1 等待跳过 1459 帧，A-2 计时 715/715，平均 5756.367 ms、P95 上界 8858.370 ms，最大 9616.323 ms。两代同步样本 10/15，滤波漂移 1.295～6.520、5.967～12.471 μs。单核均值 28.62%、峰值 359.36%，332 个 RSS 样本从 3064 到 61644 KiB，图峰值 165563150 字节、终值 0。边 37/38 丢弃 67/811。两次清退等源后通知 CLI 停止，两输入 Cancelled，workerErrors=0，caller_stop 退出 0。桌面主控及 4K30 已恢复。未拔插、未目视，需在输入无缺口时重测。

### 2026-12-29 RKMPP D40 RTP H.264 2560×1440p60 原流 8111 kb/s → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 6 项三点抓包复测

使用 5ba470ba 与 D25 默认配套库。命令参数中的环境路径和地址按 D25 表示。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63040 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd40-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd40- --scene-path=$CAPTURE_DIR rtp://@:62020
ffmpeg -hide_banner -nostdin -re -i $SOURCE -map 0:v:0 -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye "rtp://$BOARD:61884?rtcpport=61885&pkt_size=1200" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye "rtp://$BOARD:61886?rtcpport=61887&pkt_size=1200"
media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 沿用 D39 产物与默认配套库。两次原片相隔 8 s，各 943 帧、退出 0。发送端抓到 31018 包，视频各 14823、音频各 676，序号连续，与各自 SR 一致。板机入口抓到 30168 包，仅第一段视频前约 5 s 少 850 包，101 个缺口最大 20，CLI 超窗口的次数和总数相符。四个套接字丢弃均为 0。两端千兆全双工，发端网卡 TX 丢弃 0，板机 RX dropped 累计 12，无同窗基线。三个抓包点内核丢弃均为 0。缺口已出现在引擎接收前，无法单凭主机抓包定位物理丢包点，两机时钟未对齐。
- 视频、音频重排窗口 30.283、41.327 ms。两代视频封口晚 0.132/0.160 ms，音频晚 0.119/0.113 ms。音频首次排空至清退约 583/579 ms，未发布过期 AU 均为 0。输出 29224 RTP、8 RTCP，RTP 序号连续，两代时间戳证据各 4397/4397，提交超时 0。四个 PID 标记不连续，PCR 跨段 8633.846 ms，段内未见超 100 ms。视频 PTS 跨段 8680.300 ms，对应抓包间隔 8681.992 ms。
- 硬解、两路 RGA、编码及离线解码各 1526 帧，软件帧 0，离线退出 0，保留 client 12 未就绪。VLC 12 张场景帧可见变化，PID 0、256 期待 7 收到 0，音频迟到丢弃 7602896 µs，画面迟显最高 7703 ms，另有缩略图错误，quit 退出 0。
- HDMI-A-1 等待跳过 1403 帧，A-2 计时 735/735，平均 82.280 ms、P95 上界 101.712 ms、最大 579.470 ms，平台提交最大 544.956 ms。两代同步样本 10/15，滤波漂移 −0.973～4.251、−0.835～5.669 μs。单核均值 40.08%、峰值 178.72%，274 个 RSS 样本从 13564 到 48068 KiB，图峰值 156123944 字节、终值 0。边 37/38 丢弃 123/791。两次清退等源后通知停止，两输入 Cancelled，workerErrors=0，caller_stop 退出 0。桌面主控及 4K30 已恢复。未拔插、未目视，保留为异常定位记录。

### 2026-12-29 RKMPP D41 RTP H.264 2560×1440p60 原流 8111 kb/s → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 6 项单轨 BYE 与准备期锁钟诊断

使用 5ba470ba 与 D25 默认配套库。命令参数中的环境路径和地址按 D25 表示。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63041 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd41-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd41- --scene-path=$CAPTURE_DIR rtp://@:62020
ffmpeg -hide_banner -nostdin -re -i $SOURCE -map 0:v:0 -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source "rtp://$BOARD:61884?rtcpport=61885&pkt_size=1200" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye "rtp://$BOARD:61886?rtcpport=61887&pkt_size=1200"
ffmpeg -hide_banner -nostdin -re -i $SOURCE -map 0:v:0 -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye "rtp://$BOARD:61884?rtcpport=61885&pkt_size=1200" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source "rtp://$BOARD:61886?rtcpport=61887&pkt_size=1200"
media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 沿用 D39 产物及 D25 默认库，.174 水扇原片独立发两遍，间隔 8 s，均 943 帧、退出 0。发端 31016 包，板机入口 30188 包，出口 29233 包，三个抓包点内核丢弃为 0。第一遍仅音频带 BYE、第二遍仅视频带 BYE，两端抓包一致。首段少视频 827 包（112 个缺口，CLI 计数一致）及首份音频 SR 复合报文。后段和两段音频 RTP 完整。四个套接字无丢弃，网卡 RX dropped 前后均为 12。
- 视频、音频重排窗口 39.659、42.487 ms。两代视频封口晚 0.119/0.119 ms，音频晚 0.135/0.089 ms，均不再等满 2000 ms。音频首次排空至清退仍需 9693/4593 ms。原始错误 `RTP clock group sender report clock-offset skew exceeds planner threshold` 出现两次。入口首份视频 SR 11:16:17.449103，首份可见音频 SR 11:16:22.452158，两份候选到达时间却相同，源 NTP 相差 5003 ms。视频下一份 SR 也记录为同一到达时间。11:16:22.935 完整关键帧已就绪，直到 11:16:32.492 才锁钟，.534 首次送解码，.543 出首帧。需要区分准备期原始接收时间与运行期回放时钟。
- 输出 29225 RTP、8 RTCP，序号连续，时间戳证据各 4397/4397，提交超时、过期未发布 AU 均为 0。四 PID 带不连续标志，PCR 跨段 3558.353 ms，段内未见超过 100 ms，视频 PTS 跨段 3605.689 ms，对应发包间隔 3605.052 ms。硬解、两路 RGA、编码和离线解码均 1526 帧，软件帧 0，离线退出 0。保留 client 12 未就绪、VLC 11 张场景帧抽查有变化、PID 0/256 期待 7 收到 0、音频迟到丢弃 2506630 µs、画面迟显最高 2620 ms、缩略图错误。quit 退出 0。
- HDMI-A-1 等待跳过 1415 帧，A-2 计时 715/715，均值 5761.532 ms、P95 上界 8858.370 ms、最大 9635.400 ms。同步样本 10/15，滤波漂移 12.633～15.590、3.700～10.204 μs。单核平均 36.98%、峰值 249.46%，256 个 RSS 样本从 13700 到 61752 KiB，图峰值 165640050 字节、终值 0。边 37/38 丢弃 111/811。两代清退等源后通知停止，两输入 Cancelled，workerErrors=0，caller_stop 退出 0。桌面及 4K30 已恢复。未拔插、未目视，不计整项通过。

### 2026-12-29 RKMPP D42 RTP H.264 2560×1440p60 原流 8111 kb/s → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 6 项单轨 BYE 与原始 SR 时刻复测

使用 134e38a9 与 D25 默认配套库。命令参数中的环境路径和地址按 D25 表示。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63042 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd42-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd42- --scene-path=$CAPTURE_DIR rtp://@:62020
ffmpeg -hide_banner -nostdin -re -i $SOURCE -map 0:v:0 -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source "rtp://$BOARD:61884?rtcpport=61885&pkt_size=1200" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye "rtp://$BOARD:61886?rtcpport=61887&pkt_size=1200"
ffmpeg -hide_banner -nostdin -re -i $SOURCE -map 0:v:0 -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye "rtp://$BOARD:61884?rtcpport=61885&pkt_size=1200" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source "rtp://$BOARD:61886?rtcpport=61887&pkt_size=1200"
media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 2026-12-29 11:22:50，原功能分支 134e38a9 同步至 /home/tang/MediaTranscode 并核对文件散列。针对 D41 假时差，在 out/build/rk-release 以 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr 为依赖前缀 8 核重编，4/4，实时 CLI SHA-256 a95830cbf54a95b9131ebcb584eeb1a9d84ff15a27cc76e41b6dc90a9e0c5b9c，无 RPATH/RUNPATH，进程映射匹配 D25。Windows 共用接收缓冲，按要求仅静态检查。
- [RFC 3550 §6.4.1](https://www.rfc-editor.org/rfc/rfc3550.html#section-6.4.1)、[GStreamer RTPSession](https://github.com/GStreamer/gstreamer/blob/main/subprojects/gst-plugins-good/gst/rtpmanager/rtpsession.c#L2633) 和 [WebRTC RTCPReceiver](https://webrtc.googlesource.com/src/+/refs/heads/main/modules/rtp_rtcp/source/rtcp_receiver.cc) 分开记录发送时钟和接收观测。启动 RTP 的重排时钟不变，RTCP 按已有存储中的原始单调接收时刻交付及计算水位，SR 7 s、外推 9 s 和跨轨偏差 50 ms 门限不变。无新线程或队列。首轮独立审查一通过、一拒绝，准备队列跨 BYE 截止的后继分流尚需处理。
- 同 D41 两次独立发流，第一遍仅音频 BYE，第二遍仅视频 BYE，各 943 帧、退出 0。两端各 31016 包，逐段视频 14823、音频 676，均无序号缺口，套接字及三点内核抓包无丢弃，网卡 RX dropped 保持 12。首段 11:24:38.815 两候选到达时刻已不同，当次即锁钟，.835 送解码、.843 出首帧。时差拒绝 0。本次首报完整，不能替代 D41 缺首报反例。视频封口晚 0.369/0.133 ms，音频晚 0.107/0.119 ms，首次排空至清退 858/600 ms。
- 输出 36012 RTP、10 RTCP，序号连续，证据各 4397/4397，提交超时和未发布过期 AU 均 0。四个 PID 标记不连续，PCR 跨段 8369.497 ms，段内无超过 100 ms。视频 PTS 跨段 8413.400 ms，对应发包间隔 8414.436 ms。硬解、两路 RGA、编码和离线解码各 1856 帧，软件帧 0。第二段等待关键帧，保留 clock_wait_packets=208、markers_without_unit=1、keyframe_wait_units=29，不能记作完整 1886 帧。离线退出 0，保留 client 12 未就绪。VLC 13 张场景帧抽查有变化，PID 0/256 期待 14 收到 0、音频迟到丢弃 7330290 µs、画面迟显最高 7428 ms、缩略图错误，quit 退出 0。
- HDMI-A-1 等待跳过 1736，A-2 计时 892/892，平均 80.058 ms、P95 上界 96.469 ms、最大 797.516 ms。两代各 15 个同步样本，滤波漂移 17.819～27.919、−0.835～5.669 μs。单核平均 50.90%、峰值 220.11%，RSS 240 个样本从 5108 到 37652 KiB，图峰值 156194817 字节、末值 0，边 37/38 丢弃 120/964。两次清退等源后通知停止，双输入 Cancelled，workerErrors=0，caller_stop 退出 0。桌面主控及 4K30 已恢复，未拔插、未目视。

### 2026-12-29 RKMPP D43 RTP H.264 2560×1440p60 原流 8111 kb/s → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 6 项双轨 BYE 与重入首帧诊断

使用 94ffe8d6 与 D25 默认配套库。命令参数中的环境路径和地址按 D25 表示。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63043 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd43-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd43- --scene-path=$CAPTURE_DIR rtp://@:62020
ffmpeg -hide_banner -nostdin -re -i $SOURCE -map 0:v:0 -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye "rtp://$BOARD:61884?rtcpport=61885&pkt_size=1200" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye "rtp://$BOARD:61886?rtcpport=61887&pkt_size=1200"
media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 2026-12-29 11:31:36，功能分支 dcc135c1 在 /home/tang/MediaTranscode 的 out/build/rk-release 以 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr 为前缀，8 核重编 RTP 跨代保留。108/155 处停止，GCC 12.4 的 stl_algo.h:1943 对 iota 迭代器差类型报 __lg 重载歧义，未运行旧 CLI。11:40:08 同源同目录同前缀同步 94ffe8d6 并核对散列，8 核重编 310/310，实时 CLI SHA-256 63149709d4ff9be2348b10ba1c9136f68827a1af109aee0c39108b93f47322d1，无 RPATH/RUNPATH。保留 FFmpeg 属性弃用警告，实载两库匹配 D25。
- 按 [RFC 3550](https://www.rfc-editor.org/rfc/rfc3550.html#section-6.2.1) 的 BYE 尾包语义和 [GStreamer](https://gstreamer.freedesktop.org/documentation/rtpmanager/rtpjitterbuffer.html) 的有界重排，已捕获的包按真实到达时间分类。重试持有所有者，可读头约束到期水位，后继留在既有环形队尾，清退后按原时刻和序号用[随机访问迭代器](https://eel.is/c++draft/iterator.concept.random.access)原地排序。3b3b7455 另为 RK HDMI IN 时序查询错误补充触发现场，不改变驱动返回值。两名独立静态复审均通过 94ffe8d6，Windows 未构建。
- 两次间隔 8 秒，各 943 帧、双轨 BYE、退出 0。发送 31018 包，入口 30152 包，首段视频 14823→13957，前 5.022 秒 97 处缺 866 包。首个 IDR 仅 49/224 包，缺 FU 尾和 marker。每段音频均 676 包。三点抓包内核丢弃和四个套接字丢弃均 0，RX dropped 仍 12，未定位到具体丢失环节。两段首份 SR 到达，时差拒绝 0，封口晚 0.118/0.152、0.212/0.126 ms，首次排空到清退 593/579 ms。未覆盖后继在清退前到达。
- 第二段入口视频 14823 包、943 个时间戳，首帧序号 1795–2018 连续，STAP-A 含 AUD/SPS/PPS，223 个 IDR FU-A 起止和末包 marker 完整。11:51:04.312 两轨已锁，.781 才恢复关键帧。下一 IDR 在第 31 帧，相差 45000 刻度。时钟等待跳包 0，累计无完整单元的 marker 25、等待关键帧 306。追踪到正常成员清退也调用 SequenceGap，首个时间戳被当作损坏边界丢弃。待与真实序号缺口区分。
- 两段视频 613+913，硬解、两路 RGA、编码、离线解码各 1526 帧，无软件帧。离线退出 0，保留 client 12 未就绪。TS/RTP 29224 报序号连续、RTCP 8，证据两次 4397/4397，超期和未发布过期 AU 均 0。AAC 1191，跨段 PTS 8671.856 ms、发包间隔 8678.798 ms，4 个 PID 有不连续标记，段内无 PCR 间隔超过 100 ms。VLC 12 图抽查有运动，PID 0/256 期待 7 收到 0，音频迟到丢弃 7565815 µs、视频迟显最高 7664 ms、缩略图错误，quit 退出 0。
- A-1 等待跳过 1424，A-2 计时 734/734，平均 82.453 ms、P95 上界 98.566 ms、最大 589.609 ms。同步 10/15 点，滤波相位 −0.973～4.251、−0.835～5.669 μs。单核平均/峰值 47.01%/223.16%，RSS 243 点 3904→46928 KiB，图载荷峰值 156092250 字节、末值 0，边 37/38 丢弃 102/792。清退等源后调用停止，双输入 Cancelled、workerErrors=0、caller_stop 退出 0，桌面已恢复 4K30。未目视或拔插，未通过全量验收。

### 2026-12-29 RKMPP D44 HDMI IN 1920×1080p60 → HDMI OUT 3840×2160p30 + TS/UDP HEVC 1920×1080p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 59 项接屏时序查询复测

使用 94ffe8d6 和 D25 默认配套库。独立电脑在已登录桌面全屏播放 4 次原片，相邻两次间隔 8 秒，桌面持续输出。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63044 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd44-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd44- --scene-path=$CAPTURE_DIR udp://@:62020
media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --progress-timeout-ms 12000 --output udp://$RECEIVER:62020 --video-codec hevc --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
runuser -u $USER_NAME -- env DISPLAY=:0 XDG_RUNTIME_DIR=/run/user/$(id -u $USER_NAME) mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback $SOURCE
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 独立电脑 HDMI 输出与接收端检测均 1920×1080p60，供电 1、148500000 Hz。四次 mpv 均退出 0，保留 libvdpau_rockchip.so 缺失提示。VLC 39 图中抽查四段不同动作与间隔桌面。接收端加载的 FFmpeg 与 MPP 符合 D25。
- 采集首末相隔 115.250 秒，6916 帧、序号 0–6915 无断点，4 槽、借用峰值 1。等帧触发 6 次查询，未见 hdmi_timing_failure。按 [V4L2 时序查询](https://docs.kernel.org/userspace-api/media/v4l/vidioc-query-dv-timings.html) 区分无信号、失锁和其他驱动错误。此轮没有重现 D32 的原生 22，不能证明已修复。A-1 在等屏，A-2 计时 3443/3443，均值 51.725 ms，P50/95/99 上界 51.642/54.264/54.788 ms，前 4 次内达最大 533.463 ms。边 22/23 分别丢弃 574/3471。
- 单核平均/峰值 88.69%/144.26%，RSS 391 点 13244→31760 KiB，图载荷峰值 107911582 字节、结束归零。漂移 115 点，原相位 12330–33021 ns、滤波 13322–23295 ns、末 22822 ns，伸缩 0–3 ppm，未触发重获。
- 采集后发布 6915 帧，停止时边 19/20/21 各余 5/7/7，送编码 6894 帧 DRM PRIME、软件帧 0。TS 视频 6879、AAC 5373，PTS 步长 1500、1920，1377 个 PCR 最大间隔 95285 µs。提交和抓包 114377 报，最大间隔 51939 µs，CC 断点、超大、缺参考、过期、迟交均 0。离线解码 6879 帧退出 0，保留 client 12 未就绪。退出时数据仍在上游，不能将发包排空等同于末帧全部送达。
- VLC 启动音频迟到最高 180854 µs、画面迟显 15 次最高 159 ms，停止请求及 EOF 后另报 11669825 µs 缓冲迟到丢弃、5 次迟显最高 11852 ms 及缩略图错误，quit 退出 0。四次原片结束后源桌面仍有信号，调用停止，已调度输出排空 23 ms，采集 Cancelled，workerErrors=0、caller_stop 退出 0，桌面主控与 4K30 已恢复。未目视拔插。

### 2026-12-29 RKMPP D45 RTP H.264 2560×1440p60 原流 8111 kb/s → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 6 项正常成员换源首帧复测

使用 227350d1 与 D25 默认配套库。命令参数中的环境路径和地址按 D25 表示。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63045 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd45-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd45- --scene-path=$CAPTURE_DIR rtp://@:62020
ffmpeg -hide_banner -nostdin -re -i $SOURCE -map 0:v:0 -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye "rtp://$BOARD:61884?rtcpport=61885&pkt_size=1200" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye "rtp://$BOARD:61886?rtcpport=61887&pkt_size=1200"
media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 2026-12-29 12:04:39，codex/hdmi-out 227350d1 源码经散列核对同步至 /home/tang/MediaTranscode。为区分正常成员清退与缺包，使用 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr 在 out/build/rk-release 下 8 核重编 162/162。该目录实时 CLI SHA-256 6f34fe9fc0e200911ce97a4b2674df318975902e2fd41a90677c1608cfd0bf54，无 RPATH/RUNPATH，运行时两库匹配 D25。
- 参考 [RFC 6051](https://www.rfc-editor.org/rfc/rfc6051.html#section-2.1.1)、[GStreamer](https://github.com/GStreamer/gstreamer/blob/main/subprojects/gst-plugins-good/gst/rtpmanager/gstrtpjitterbuffer.c#L4553-L4575) 的独立时钟与媒体到达，以及 [H.264 起始宏块检查](https://github.com/GStreamer/gstreamer/blob/main/subprojects/gst-plugins-good/gst/rtp/gstrtph264depay.c#L1027-L1044)。正常清退后允许先组帧，仍受有界时钟绑定、成员和代次约束。缺包保持保守边界，已知损坏按时间戳隔离。仅验证本例逐行 H.264，两名独立静态审查者通过，未在 Windows 编译。
- 与 D43 不同，抓包前向源机 ping 一次，往返 0.480 ms。不能据此判定 D43 首段丢包原因。两次独立发流各 943 帧、双轨 BYE，间隔 8 秒，均退出 0。发送与入口各 31018 包，视频各 14823 包、音频各 676 包，四个套接字及三处抓包内核丢弃均 0。两个首帧都是 STAP-A 和 223 个 IDR 分片，序号 567–790、3378–3601，起止、marker 完整。第二段 12:11:53.776 收到完整关键帧。时钟拒绝、等时钟跳包、空 marker、等待关键帧跳帧均 0，首次音频排空到清退分别约 899/576 ms。未覆盖清退前后继已到达。
- 硬解、两路 RGA、编码、TS 视频和离线解码各 1886 帧，段内 PTS 步长 1500，第二段从第 944 帧开始。软件帧 0，离线退出 0，保留 client 12 未就绪。AAC 1472，TS/RTP 36608 报、RTCP 10，SSRC 与媒体端口不变，序号连续，两段发送证据各 4397，超期 0。跨段 PTS 间隔 7918.189 ms、发送 7918.258 ms。4 个 PID 均有不连续标记，无未标记跳变。首段第 123 处 PCR 实发间隔 103.594 ms，前后 83.344/62.827 ms，RTP 与 PCR 均各增 7500 刻度，保留物理发送间隔异常。
- VLC 14 张抽查有运动，跨段 PID 0/256 期待 14 收到 0，音频迟到丢弃 6854539 µs，抽查视频迟显最高 6939 ms，缩略图错误，quit 退出 0。A-1 等待跳过 1770，A-2 提交 907/907，平均 81.637 ms、P95 上界 97.518 ms、最大 809.902 ms。每段 15 点同步滤波相位 15.552–25.652 µs。单核均值/峰值 51.53%/234.04%，RSS 250 点 13708→38340 KiB，图载荷峰值 156149962 字节，45161 次预约释放平衡、末值 0，边 37/38 丢弃 116/979。两次清退后等源，调用停止，双输入 Cancelled，workerErrors=0，caller_stop 退出 0，桌面恢复 4K30。仅首帧复测符合预期，未目视和拔插，未通过整体门禁。

### 2026-12-29 RKMPP D46 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，HEVC 双轨未改包对照失败

使用 227350d1 与 D25 配套库。临时转发器仅绑定本机回环输入，62384–62387 各减 500 发往板机，模式 clean。

```sh
ffmpeg -hide_banner -nostdin -n -i $SOURCE -map 0:v:0 -map 0:a:0 -c:v libx265 -preset fast -b:v 12000k -x265-params repeat-headers=1 -video_track_timescale 60000 -c:a copy -f mp4 $HEVC
vlc --extraintf=rc --rc-host=127.0.0.1:63046 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd46-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd46- --scene-path=$CAPTURE_DIR rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200' -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62386?rtcpport=62387&pkt_size=1200'
```

- 仅受控验证，无现场原包。水扇原片 SHA-256 8c6487d7dc5b145ffff637b3f9b083b23e30865afdc16f70ba8803b1076e3316，临时 HEVC 66beb2df495a6cf949ffed2ef7f00f79443a22ce5f3959704ac13886116b92fe，传输前后相符。FFmpeg 离线编码退出 0，保留 943 帧、B 帧和原 AAC 44.1 kHz 双声道。完整播放一次 15.716667 秒，无循环。诊断源仅供本组复测。
- 基准未改包。发流与转发均退出 0，视频 19591 包、音频 676 包、RTCP 各 5 报。转发进程与两端抓包分别按端口计算的 SHA-256 全部相同，序号连续，三处内核丢弃 0。943 个时间戳、943 个 marker，外层 F/TID 无误。第 1 帧 IDR，第 247/497/747 帧 CRA，含 12 个 RASL。视频相对时间戳开头为 0、7500、4500、1500、3000、6000，符合 [RFC 3550 §5.1](https://www.rfc-editor.org/rfc/rfc3550.html#section-5.1) 的传输和显示顺序差异。
- 12:17:21.648 节点 5 MediaRtpPacketClockBinderNode 报 InvalidArgument: RTP video binder requires positive representable timestamp delta。双轨路径以相邻压缩包 PTS 正差作为时长，参考 [FFmpeg RTP](https://github.com/FFmpeg/FFmpeg/blob/master/libavformat/rtpdec.c#L626-L630) 应保留有符号时差，显示区间需在重排后形成。该失败发生在注入前，与无效 NAL 头分列。CLI 自行退出 1，workerErrors=1，HDMI 与网络均 0，VLC 无图 quit 退出 0。CPU 内部采样不足，外部累计单核峰 3.2%，RSS 27 点 4672→33296 KiB，无有效漂移样本，图载荷峰值 9693887 字节，30 次预约释放平衡、末值 0。桌面恢复 4K30，保留 client 12 未就绪。

### 2026-12-29 RKMPP D47 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，HEVC 单视频未改包对照

使用 227350d1 与 D25 配套库。临时转发器仅绑定本机回环输入，62384–62385 各减 500 发往板机，模式 clean。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63047 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd47-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd47- --scene-path=$CAPTURE_DIR rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -f null -
```

- D46 同源单视频诊断，仅去掉音轨。转发未改包，FFmpeg 943 帧退出 0，视频 19591、RTCP 5，转发与两侧抓包的两项 SHA-256 一致，抓包内核和套接字丢弃 0。943 个 marker，序号连续，外层 F/TID 无误。第 1 帧 IDR，第 247/497/747 帧 CRA，12 个 RASL。A/V 漂移不适用。
- 943 个 AU 准入，硬解首帧 PTS 470015240，接受 943、输出 941、排空请求 0。显示 RGA 941。边 10 送 941，边 11 送 903，帧率节点首入 470073740，较硬解首帧晚 39 个帧周期。网络 RGA、编码、TS 与离线解码各 902，退出 0，保留 client 12 未就绪和运行时 MPP cleaning misc group。软件帧 0。媒体 18147 报、RTCP 11，序号、CC 连续，PTS 步长 1500，PCR 最长 92.139 ms，发送证据 4391，超期 0。不能将 902 帧等同输入完整交付。
- A-1 等待跳过 822，A-2 提交 459，计时样本 0。VLC 8 图抽查有运动，5 次迟显 15–82 ms 和缩略图错误，quit 退出 0。单核均值/峰值 30.78%/88.40%，RSS 151 点 13416→31568 KiB，图载荷峰值 15283168 字节，18312 次预约释放平衡，边 16/17 丢弃 119/482。12:21:05.970 等源后调用停止，RawRtpInputNode Cancelled，workerErrors=0，caller_stop 退出 0，桌面恢复 4K30。单视频未经过 D46 的双轨正差校验，未覆盖现场拔插。

### 2026-12-29 RKMPP D48 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，单包诊断因编码线程启动失败中止

使用 227350d1 与 D25 配套库。临时转发器仅绑定本机回环输入，62384–62385 各减 500 发往板机，模式 tid。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63048 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd48-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd48- --scene-path=$CAPTURE_DIR rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- D47 同源和视频配置，第 360 帧序号 9647、SSRC 462537526、RTP TS 1705686042 的 FU 中段仅改 62 01 00 c4 为 62 00 00 c4。发流 943 帧、转发退出 0，19591+5 报，两端与转发摘要一致，抓包内核丢弃 0。CLI 在注入前即退出 1，未验证坏包处理。
- 12:23:50.020 预检失败链为 mpp_enc_start_async failed to start asynchronous encoder worker → Failed to init MPP context: -1 → HardwareUnavailable: avcodec_open2(encoder h264_rkmpp) failed: Generic error in an external library。MPP 560734e83 配套实现启动后无锁读工作状态，要求等于 RUNNING。osal/mpp_thread.c:294 等待时写 WAITING，mpp/codec/mpp_enc_impl.c:3665 起允许工作线程先进入等待。存在启动成功被误判的竞争窗口，缺本次 pthread_create 返回值，无法认定唯一根因。
- 外部单核累计峰值/末值 3.0%/0.5%，RSS 24 点 5132→14880 KiB，无音频、无可用内部遥测，HDMI 和网络均未发布，VLC 无图 quit 退出 0。桌面恢复 4K30。

### 2026-12-29 RKMPP D49 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，单个 HEVC 非法 TID 导致全图退出

使用 227350d1 与 D25 配套库。临时转发器仅绑定本机回环输入，62384–62385 各减 500 发往板机，模式 tid。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63049 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd49-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd49- --scene-path=$CAPTURE_DIR rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -f null -
```

- D47 同源，转发器仅把第 360 帧一个 FU 中段的 temporal_id_plus1 清零。两端均见序号 11421、SSRC 1514305358、时间戳 3583005870，完整 UDP 载荷 1200 字节，视频载荷前缀 62 01 00 c4 → 62 00 00 c4。除低位外未改动。FFmpeg 943 帧正常结束，转发退出 0，视频 19591、RTCP 5，三处摘要逐流一致。抓包内核丢弃 0，序号连续，943 个 marker、1 个坏头；下一个 CRA 在第 497 帧。
- 节点 1 RawRtpInputNode 仅准入 359 帧，12:26:59.940 报 InvalidArgument: HEVC RTP payload NAL header is invalid。12:27:00.183 节点 5/15 报 Cancelled: Input channel aborted，workerErrors=3，CLI 自行退出 1。A-1 等待跳过 334，A-2 提交 166，无计时样本。TS/RTP 视频 317 帧、6137 报，RTCP 1，序号和 CC 连续，PTS 步长 1500，发送证据 4391，超期 0，离线只解出故障前 317 帧，退出 0。VLC 5 图抽查有运动，迟显 16–83 ms、缩略图错误，quit 退出 0。保留 client 12 未就绪和 MPP cleaning misc group。
- 单核均值/峰值 62.37%/77.01%，RSS 46 点首/峰/末 4252/32744/31976 KiB。图载荷峰值 15251514 字节，6104 次预约释放平衡，边 16/17 丢弃 22/190。单视频无 A/V 漂移，桌面恢复 4K30。已复现单包导致整链退出，缺现场原包，无法断定现场 F、TID 或上游原因。
- 处理计划依据 [RFC 7798](https://www.rfc-editor.org/rfc/rfc7798.html#section-4.4.3)、[RFC 6184](https://www.rfc-editor.org/rfc/rfc6184.html#section-5.8)、[GStreamer 的 AU 关键帧等待](https://gstreamer.freedesktop.org/documentation/rtp/rtph265depay.html#rtph265depay:wait-for-keyframe) 和 [WebRTC 的无效负载拒收](https://webrtc.googlesource.com/src/+/refs/heads/main/video/rtp_video_stream_receiver2.cc#1397)。在现有重排后单一持有线程按类型隔离损坏，整帧清退并归还预约，保留时钟、代际和后继包。等可独立解码的画面，跳过依赖旧图的 RASL；重复异常合并，保留原错、包身份和计数。准备探测和运行共用。平台收包、批处理、背压、时限、容量和配置校验不变，不新增线程、反馈会话或对外参数。

### 2026-12-29 RKMPP D50 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，D49 单包损坏后恢复及旧帧残留

使用 23e7ec5c 与 D25 配套库。临时转发器仅绑定本机回环输入，62384–62385 各减 500 发往板机，模式 tid。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63050 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd50-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd50- --scene-path=$CAPTURE_DIR rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -f null -
```

- 2026-12-29 12:41:26 从 codex/hdmi-out 23e7ec5c 按内容摘要同步至 /home/tang/MediaTranscode，复测 D49 单包损坏。基础库 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr，out/build/rk-release 全 8 核 176/176，保留 AVCodec::pix_fmts 弃用警告。该目录实时 CLI SHA256 d030cd9db43c72ba058109d8cab1f9796bb4dab18d5247a3a126942eae4b212d，无 RPATH/RUNPATH，实载两库与 D25 一致。两名独立审查者初审指出协议字段过读及单单元 AP 冒充完整帧，两项修正后均对 227350d1..23e7ec5c 静态 PASS。按 [RFC 7798 §4.4.2](https://www.rfc-editor.org/rfc/rfc7798.html#section-4.4.2) 分别验证 AP 数量、LayerId 和 TID，诊断仅记录有边界的协议字段。
- 同 D49，第 360 帧中间 FU，序号 9517、SSRC 3254808683、时间戳 1264162513、UDP 载荷 1200 字节，62 01 00 c4 → 62 00 00 c4。FFmpeg 正常发送 943 帧，转发退出 0。视频 19591、RTCP 5，转发与两端摘要一致，无序号断点，抓包内核丢弃与套接字丢弃均 0。
- 12:48:39.041 记录原错 HEVC RTP payload NAL header is invalid，整帧损坏 1，抑制同帧尾包 2，未封闭 0，等关键帧跳过 136。12:48:41.320 准入第 497 帧 CRA（首片 12234、末包 12406、时间戳 1264377013），跳过 RASL 4，恢复 1，准入 802，硬解 800（未 drain），编码接收 761，无软件帧。A-1 等待跳过 728，A-2 在 167 停顿后 12:48:41.525 增至 172，最终提交 391，无计时样本。串流未退出，源停后进入 waiting_for_input，观察结束 caller_stop 返回 0，节点 1 停机 Cancelled，workerErrors=0。桌面已恢复 4K30。
- TS/RTP 15202 报、RTCP 10，序号和 CC 连续，PCR 最大间隔 85.756 ms，发送证据 4391、超期 0。758 帧全部离线解码退出 0。VLC 7 图中抽查恢复前后画面变化，迟显 11–1423 ms、缩略图错误，quit 退出 0。第 319、320、321、354 帧 PTS 差分别为 199581、3000、16567、6000 tick，其余 753 次 1500。恢复后帧率节点先收 1264164013、1264167013 再到 CRA，前两帧属于损坏前解码缓存，12:48:42.040 下游请求帧内刷新。保留迟到、3 帧编码与发送差、MPP client 12 未就绪和 cleaning misc group，待查，不判完整验收。
- 单核均值/峰值 28.58%/93.85%，RSS 143 点首/峰/末 5296/31380/31380 KiB，stalledIntervals=3，边 16/17 丢弃 72/409。图载荷峰值 15279220 字节，15823 次预约释放平衡，压力失败 0。单视频无 A/V 漂移。本项仅证明受控非法 TID 后恢复，未获得原现场包或本轮物理观察。

### 2026-12-29 RKMPP D51 RTP H.264 原流 8111 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，H.264 坏包与独立 AAC 输入

使用 23e7ec5c 与 D25 配套库。临时转发器仅绑定本机回环输入，62384–62387 各减 500 发往板机，模式 forbidden。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63051 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd51-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd51- --scene-path=$CAPTURE_DIR rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $SOURCE -map 0:v:0 -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200' -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62386?rtcpport=62387&pkt_size=1200'
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 水扇原片 943 帧，源与转发退出 0。第 360 帧序号 5638、时间戳 2125508578、SSRC 80977329 的 FU-A 中段仅将 7c 改为 fc。转发与两侧抓包四流摘要全部一致，视频 14823、音频 676、两路 RTCP 各 5，序号连续，套接字和抓包内核丢弃均 0。
- 12:55:31.116 报 H264 RTP NAL forbidden_zero_bit is set，只记录 octet0=252。损坏帧 1，抑制同帧余包 7，12:55:31.145 在第 361 帧 IDR 末包 5790 恢复，未跨过其他完整图。准入与硬解 942，原帧率路径编码 943，RGA 及编码软件帧 0。A-1 等待跳过 874，A-2 恢复前最近样本 149，末次 450，全部计时，均值 81.48 ms、P95 上界 96.99 ms、峰值 814.87 ms。桌面恢复 4K30。
- TS/RTP 18296、RTCP 5，序号、CC 连续，发送超期 0，PCR 最大实时间隔 85.182 ms。视频 943 帧 PTS 步长 1500，AAC 736 个 PES 步长 1920，离线音视频解码成功。内部漂移 15 点，原始 11763–30471 ns，滤波 20087–30187 ns，伸缩 −2 至 0 ppm，无恢复标志。VLC 7 张图抽查有运动，迟显 15–82 ms、上采样提示 107977 及缩略图错误，quit 退出 0。未验证内容同步和现场拔插。
- 源停后完成第 1 代清退，7 项确认。观察结束 caller_stop 返回 0，workerErrors=0。单核均值/峰值 56.12%/240.41%，RSS 130 点首/峰/末 13532/37060/37060 KiB，图载荷峰值 156185504 字节，23116 次预约释放平衡，压力失败 0。stalledIntervals=3，边 37/38 丢弃 68/492，保留 client 12 未就绪和 MPP cleaning misc group。

### 2026-12-29 RKMPP D52 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，隔离 MPP 启动与 HEVC 恢复对照

使用 23e7ec5c 与隔离库 560734e83-mt-async-reencode-thread-a8865b46（FFmpeg 沿用 D25）。临时转发器仅绑定本机回环输入，62384–62385 各减 500 发往板机，模式 tid。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63052 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd52-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd52- --scene-path=$CAPTURE_DIR rtp://@:62020
(FF_HOME=$CANDIDATE; ffenv on >/dev/null && exec $CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2)
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -f null -
```

- 2026-12-29 12:52:52 为 D48 编码工作线程启动故障，按 D25 实际 560734e83 工作树和 codex/hdmi-out a8865b46 的增量，在 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46 的 mpp-560734e/src、mpp-560734e/build 隔离 8 核重编整套 MPP。安装到同级 prefix 后核对，原 RKPLATFORM 变量提示未使用。12:54:14 再次 8 核构建安装确认返回 0，产物 lib/librockchip_mpp.so.1 SHA256 09cbfd9b86899c34e71cf083b222121282e04014caf46a6bb6e2a7f6624d52b8，无 RPATH/RUNPATH。原 FFmpeg 92aec19-mt-pps-cbr-0bba7904 不变，258 项及 D25 原清单均核验成功。两位审查者对 a8865b46 及实际线程源码静态 PASS。默认路径未改，CLI 实载与隔离目录的两库相符。
- D50 同条件，943 帧，原始视频载荷 62 01 00 → 62 00 00，序号 7878、SSRC 715514384、时间戳 818299509。FFmpeg 与转发退出 0，19591+5 报与转发及两侧摘要一致，抓包内核和套接字丢弃 0。12:58:41.681 报 HEVC RTP payload NAL header is invalid，损坏 1，抑制尾包 2，跳过 136，12:58:43.965 第 497 帧 CRA 末包 10767 恢复，跳过 RASL 4。准入 802、硬解 800、编码输入 761，软件帧 0。A-1 等待跳过 716，A-2 从 167 恢复至 391，无计时样本。
- 帧率节点依次见 818301009、818304009、818514009，前两帧来自损坏前的解码提交。网络边 19 从 12:58:44.494 起 6 次满 7/7，触发 6 次帧内刷新，TS/RTP 747 帧、15048 报，RTCP 11，序号、CC 连续，PTS 737 次步长 1500，另有 9 个非标准间隔，最大 199966 tick。PCR 最大实时间隔 92.417 ms，发送证据 4391、超期 0。离线解码 747 帧退出 0。VLC 7 图抽查恢复前后变化，迟显 10–1426 ms、缩略图错误，quit 退出 0。未据此认定队列满载由 MPP 导致。
- 源停等待后 caller_stop 返回 0，停机节点 1 Cancelled，workerErrors=0。单核均值/峰值 25.67%/88.89%，RSS 158 点首/峰/末 13408/31540/31540 KiB，图载荷峰值 15271770 字节，15903 次预约归还平衡、压力失败 0。边 16/17 丢弃 84/409，stalledIntervals=4，单视频无 A/V 漂移。保留 client 12 未就绪及 cleaning misc group，桌面恢复 4K30。单次启动成功不能证明随机故障消失，保留旧库。
- 下一步按 [FFmpeg 解码引用释放](https://ffmpeg.org/doxygen/trunk/group__lavc__misc.html)、[ffplay 解码序列切换](https://github.com/FFmpeg/FFmpeg/blob/master/fftools/ffplay.c#L651) 处理恢复边界。沿用 planner 的丢失后关键帧门禁，标记第一个完整恢复 AU。现有解码工作线程在代际核验后、首次提交前一次性释放旧参考和提交顺序引用，保留已交付画面、代际、时钟和序列。RKMPP 实际回调在 rkmppdec.c:1447 执行 reset，失败仅由后端记录，须查原日志和恢复首帧。共享节点不加缓存、线程、外部参数或整图清退。

### 2026-12-29 RKMPP D53 RTP HEVC 2560×1440p60 11531 kb/s → HDMI OUT 3840×2160p30 直显，未重编码、RC 不适用，首帧后缺片与准备字节硬界

使用 14c15cfc 与 D52 隔离库，D46 水扇 HEVC 输入。临时转发模式 earlygap，源机回环 62384/62385 分别转到板机 61884/61885。直显无网络输出及 VLC，未要求现场操作。

```sh
(FF_HOME=$CANDIDATE; ffenv on >/dev/null && exec $CLI --media-id hdmi-rtp-reg --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --progress-timeout-ms 12000 --no-audio --hdmi-out $PORT_2)
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 13:02:08 因 D52 的解码残帧，板机 /home/tang/MediaTranscode 使用 codex/hdmi-out 14c15cfc 校验 6 个源文件，在 out/build/rk-release、基础库 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr 下全 8 核构建 391 项成功，同目录实时 CLI SHA-256 0a049001ac60f19bb5f013f218a4c9e4a73ea2cdb41dafe5a43ca408c4759e74，无 RPATH/RUNPATH，仍有 FFmpeg sample_fmts 弃用警告。进程实际两库摘要与 D52 相符。此版未包含 a6b765e6 的首帧修复。两位复审者对 eee3cafb..a6b765e6 静态 PASS，均另指出已有的首帧探测遇到序列缺口时提前结束问题。
- 只移除第 2 帧中间 FU 序号 550，SSRC 3721151479，时间戳 2608894877。943 帧、943 个 marker、19590 个视频包和 5 个 RTCP，两端与转发按端口摘要均一致，抓包内核丢弃 0，唯一缺口与注入一致，FFmpeg 和转发均退出 0。
- CLI 在第 206 帧触及原 5000000 字节观察上限，自行退出 1，原错 AllocationFailed: raw RTP probe exceeded total byte capacity: observed_bytes=4999699 capacity=5000000。第 247 帧 CRA 之前实收 6248145 字节，全流 22950883 字节。尚未拿到下个随机访问点，不能仅据此判定反复探测。监视 39 点，进程累计单核占用最高 10.0%，RSS 784→24680 KiB。无生产图、显示提交或音频漂移样本。桌面恢复 3840×2160p30，结果失败。

### 2026-12-29 RKMPP D54 RTP HEVC 2560×1440p60 11531 kb/s → HDMI OUT 3840×2160p30 直显，未重编码、RC 不适用，有限缺口截断首帧探测复现

使用 14c15cfc 与 D52 隔离库，D46 水扇 HEVC 输入。临时转发模式 earlygap，源机回环 62384/62385 分别转到板机 61884/61885。直显无网络输出及 VLC，未要求现场操作。

```sh
(FF_HOME=$CANDIDATE; ffenv on >/dev/null && exec $CLI --media-id hdmi-rtp-reg --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 22950883 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --progress-timeout-ms 12000 --no-audio --hdmi-out $PORT_2)
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 仅诊断，将 probe-size 从 D53 的 5000000 调整为实测的完整输入 22950883 字节，未更改生产容量规划或验收门槛。943 帧、943 个 marker，第 2 帧丢弃序号 1407，SSRC 917268051，时间戳 1445047018。两端和转发的视频 19590 包及 5 个 RTCP 摘要一致，序号唯一缺口 1407，内核抓包丢弃 0，FFmpeg 与转发均退出 0。
- 首次后继分片明确报 HEVC FU continuation without start。快照从 6689 增至 11558 个报文，已经覆盖第 247 和第 497 帧 CRA，仍仅提交首个 IDR（时间戳 1445039518），未获得首帧。相同缺口日志 20 次，重开解码器 10 次。实收 22886481 字节时 CLI 自行退出 1，原错 AllocationFailed: raw RTP capture exhausted shared storage while a probe snapshot was retained。进程监视 77 点，累计单核最高 57.0%，RSS 13716→57056 KiB，未进入生产图，无显示提交或音频漂移样本，桌面已恢复。失败。
- 复核发现原始快照每次都在首个已提交包后的缺口返回，重开仍会重放相同前缀。按 [GStreamer rtpjitterbuffer 的串行丢包事件](https://gstreamer.freedesktop.org/documentation/rtpmanager/rtpjitterbuffer.html)和 [FFmpeg RTP 队列](https://ffmpeg.org/doxygen/trunk/rtpdec_8c_source.html#l00804) 在恢复序号前处理断点，复用运行时的有界丢包判定，配合 [RFC 7798 §4.4.3](https://www.rfc-editor.org/rfc/rfc7798.html#section-4.4.3) 隔离残片。保留准备线程及原有 deadline、字节和队列上限，无新增异步队列或媒体拷贝。

### 2026-12-29 RKMPP D55 RTP HEVC 2560×1440p60 11531 kb/s → HDMI OUT 3840×2160p30 直显，未重编码、RC 不适用，同快照继续探测与关键帧恢复复测

使用 7ab72082 与 D52 隔离库，D46 水扇 HEVC 输入。临时转发模式 earlygap，源机回环 62384/62385 分别转到板机 61884/61885。直显无网络输出及 VLC，未要求现场操作。

```sh
(FF_HOME=$CANDIDATE; ffenv on >/dev/null && exec $CLI --media-id hdmi-rtp-reg --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 22950883 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --progress-timeout-ms 12000 --no-audio --hdmi-out $PORT_2)
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 13:19:24 为 D54 有界丢包探测和 D52 恢复参考修复，/home/tang/MediaTranscode 同步 codex/hdmi-out 7ab72082，六个源码文件校验一致。沿用 out/build/rk-release 和 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr，全 8 核重编 18 项返回 0，同目录实时 CLI SHA-256 00e07b007db4816961514ad060797d89cd727c99f87a9aa2e6b7cf04c562fae2，无 RPATH/RUNPATH。两位独立复审者对 eee3cafb..7ab72082 源码均 PASS。
- 发流机重启后按 D46 相同参数从同摘要原片重建临时 HEVC。原片和 HEVC 的 SHA-256 均与 D46 完全相同，943 帧，第 1、247、497、747 帧为随机访问点。备用板机文件未用于发流。恢复原发流机与板机的跨机链路，沿用 D54 的诊断字节上限。
- FFmpeg 与转发均退出 0，943 帧、943 个 marker，仅移除第 2 帧序号 3886 中间分片，SSRC 1105864547、时间戳 3962715254。19590 个视频报文、5 个 RTCP，两端及转发摘要一致，单个序号缺口，内核及套接字丢弃 0。首轮快照 6680 包，识别缺口，等待关键帧跳过 244 个单元，累计提交 6 个单元，取得首帧。第 247 帧 CRA 时间戳 3963082754，运行时丢弃参考与恢复首帧时间戳均相同。原始 IDR 3962707754 在清理前已解码并交给过滤器。无重置失败日志。
- 694 个准入单元，抑制残片 1，跳过 RASL 4。DRM PRIME 硬解和过滤各 692，未排空，软件 0。显示边 6 丢 410，282 次提交均计时，收包至平台接受均值 172.084 ms，P50/P95/P99 上界 102.236/159.384/2122.318 ms，最大 6326.019 ms。节点前首 6 个样本已含峰值 6320.549 ms，从第 180 到 282 次按累计数差分，末 102 次节点前均值约 69.968 ms。无逐帧屏摄证据，不能用此峰值认定具体哪帧上屏或声称端到端达标。
- 单核均值/峰值 9.70%/86.60%，138 点 RSS 7768→45768 KiB，图载荷高水位 9670036 字节，7905 次预约释放平衡，压力失败 0，stalledIntervals=3。无音轨，保留 client 12 未就绪告警。源停后保持等待，caller_stop 退出 0，workerErrors=0，桌面恢复 4K30。D54 循环已消除，D53 原字节上限先于下一关键帧，仍须独立对照。

### 2026-12-29 RKMPP D56 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，坏包后解码参考清退与输出恢复复测

使用 7ab72082 与隔离库 560734e83-mt-async-reencode-thread-a8865b46（FFmpeg 沿用 D25）。临时转发器仅绑定本机回环输入，62384–62385 各减 500 发往板机，模式 tid。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63056 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd56-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd56- --scene-path=$CAPTURE_DIR rtp://@:62020
(FF_HOME=$CANDIDATE; ffenv on >/dev/null && exec $CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2)
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -f null -
```

- 恢复 D52 全部原参数和 5000000 字节探测限制，进程实载与 D52 两库相同。943 帧、943 个 marker，仅第 360 帧中间 FU 将 62 01 00 改为 62 00 00，序号 10379、时间戳 1084947202、SSRC 1846851703。19591 个视频包和 5 个 RTCP，两侧及转发按端口 SHA-256 相符，RTP 无序号缺口，抓包及套接字丢弃 0。FFmpeg 和转发均退出 0。
- 13:29:00.992 记录 HEVC RTP payload NAL header is invalid，损坏 1、抑制 2、等待关键帧跳过 136、跳过 RASL 4。13:29:03.272 第 497 帧 CRA 末包 13268 完成，仍为第 0 代，恢复 1 次。13:29:03.273 清旧参考，13:29:03.390 首帧与恢复点 PTS 同为 1085161702，帧率节点从 1084945702 直接到该点，仅跳跃一次，D52 的两张旧图未复现。802 个准入包、798 个硬解输出，未排空，编码 759，软件 0。A-1 等待跳过 731，A-2 从 168 恢复至 390 次提交，本链路没有平台延迟样本。
- TS/RTP 15267 报，10 个 RTCP，RTP 序号、TS 连续计数无缺口。759 帧，757 个 1500 tick 间隔，第 319 帧相邻 PTS 唯一长间隔 216000 tick（2.4 秒），线上间隔 2400027 µs，PCR 实际最大间隔 86.909 ms。无分支满队列和刷新请求，发送证据 4391，超期、遗失、迟到、未匹配均 0。离线解码 759 帧退出 0，VLC 7 图抽查恢复前后画面变化，迟显 10 次 12–1418 ms、缩略图错误，quit 退出 0。停顿仍存在。
- 源停后进入等待，caller_stop 退出 0，workerErrors=0、stalledIntervals=4。单核均值/峰值 26.19%/85.11%，RSS 148 点 3420→31812 KiB，图载荷峰值 15251514 字节，15843 次预约释放平衡，压力失败 0，边 16/17 丢弃 67/408。保留 client 12 未就绪及 cleaning misc group，无音频漂移样本，桌面恢复 4K30。受控复现的同代恢复成立，未取得现场原包、屏摄或跨平台证据。

### 2026-12-29 RKMPP D57 RTP H.264 原流 8111 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，H.264 禁止位与双轨恢复复测

使用 7ab72082 与隔离库 560734e83-mt-async-reencode-thread-a8865b46（FFmpeg 沿用 D25）。临时转发器仅绑定本机回环输入，62384–62387 各减 500 发往板机，模式 forbidden。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63057 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd57-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd57- --scene-path=$CAPTURE_DIR rtp://@:62020
(FF_HOME=$CANDIDATE; ffenv on >/dev/null && exec $CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2)
ffmpeg -hide_banner -nostdin -re -i $SOURCE -map 0:v:0 -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200' -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62386?rtcpport=62387&pkt_size=1200'
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- D51 水扇原片和完整 AAC 路径。943 帧、943 个 marker，仅第 360 帧中间 FU 序号 7309，时间戳 3635136788，SSRC 1784698664，7c 01 86 改 fc 01 86。两端与转发的全部端口核对相符，14823 个视频包、676 个音频包、两路 RTCP 各 5，套接字及内核抓包丢弃 0，FFmpeg 和转发退出 0。
- 13:32:32.107 记录 H264 RTP NAL forbidden_zero_bit is set，损坏 1、抑制 7，仅记录 octet0=252。13:32:32.131 第 361 帧 IDR 末包 7461 完成，清旧参考与 13:32:32.169 恢复首帧 PTS 均为 3635138288。准入硬解各 942，原帧率规划输出 943，RGA、解码与编码软件帧 0。A-1 等待跳过 874，A-2 从 149 到 450 次提交，计时无缺测，平均 85.105 ms，P95 上界 101.712 ms，峰值 802.612 ms。
- 视频 943 帧、AAC 736 个 PES，PTS 首值均 0，全部间隔分别 1500 和 1920 tick，离线音视频解码退出 0。TS/RTP 18296 报、RTCP 5，序号及连续计数无缺口，最大 PCR 实际间隔 97.399 ms，发送超期 0。内部漂移 15 点，原始 11763–30471 ns、滤波 20087–30187 ns，伸缩 −2 至 0 ppm，恢复标志 0。VLC 7 图抽查有运动，迟显 5 次 12–79 ms，上采样 107873、缩略图错误，quit 退出 0。
- 源停完成第 1 代清退，7 项确认，caller_stop 退出 0。单核均值/峰值 51.60%/226.09%，RSS 133 点 3492→36964 KiB，高水位 156170429 字节，23375 次预约释放平衡，压力失败 0。workerErrors=0、stalledIntervals=3，边 37/38 丢弃 68/492，保留 client 12 未就绪、cleaning misc group。桌面恢复 4K30。以上为双轨回归，未验证内容级音画同步或物理插拔。

### 2026-12-29 RKMPP D58 RTP HEVC 2560×1440p60 11531 kb/s → HDMI OUT 3840×2160p30 直显，未重编码、RC 不适用，原 5000000 字节启动限制对照

使用 7ab72082 与 D52 隔离库，D46 水扇 HEVC 输入。临时转发模式 earlygap，源机回环 62384/62385 分别转到板机 61884/61885。直显无网络输出及 VLC，未要求现场操作。

```sh
(FF_HOME=$CANDIDATE; ffenv on >/dev/null && exec $CLI --media-id hdmi-rtp-reg --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --progress-timeout-ms 12000 --no-audio --hdmi-out $PORT_2)
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- D53 原规格重测，在第 2 帧丢弃中间 FU 序号 688，SSRC 191357142，时间戳 2502047243。943 帧、943 个 marker、视频 19590 包、RTCP 5。转发和两侧抓包摘要相同，唯一序号缺口与注入一致，内核抓包无丢弃，FFmpeg 和转发退出 0。
- 仍在第 206 帧触发 AllocationFailed: raw RTP probe exceeded total byte capacity: observed_bytes=4999699 capacity=5000000。第 247 帧 CRA 前已输入 6248145 字节，全流 22950883 字节。首个后续随机访问点在显式观察上限以外，不修改上限、重置累计计数或伪造解码成功。仅 D55 证明有足够证据时探测可恢复，D56 证明同一 5000000 上限下正常起播后坏包可恢复。
- 预检退出 1，未建图或提交 HDMI，无音频样本。RSS 35 点 13728→25276 KiB，进程累计单核峰值 11.0%，保留 client 12 未就绪。桌面恢复 4K30。此启动条件仍失败。

### 2026-12-29 RKMPP D59 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，连续五帧损坏及告警合并

使用 7ab72082 与隔离库 560734e83-mt-async-reencode-thread-a8865b46（FFmpeg 沿用 D25）。临时转发器仅绑定本机回环输入，62384–62385 各减 500 发往板机，模式 burst。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63059 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd59-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd59- --scene-path=$CAPTURE_DIR rtp://@:62020
(FF_HOME=$CANDIDATE; ffenv on >/dev/null && exec $CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2)
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -f null -
```

- 943 帧、943 个 marker，SSRC 4148891019。对第 360–364 帧中间 FU 依次修改 TID、禁止位、S/E 同置、FU 类型和清空 FU 载荷，板机抓包逐一核实序号 10109、10112、10116、10153、10158，最后一包仅 15 字节。视频 19591 包、RTCP 5，同端口转发及收发抓包摘要一致，序号无缺口，抓包及套接字丢弃 0，FFmpeg 和转发退出 0。
- 13:37:39.346 仅一条 damaged 告警，首错 HEVC RTP payload NAL header is invalid，损坏 5、同帧抑制 47、等待关键帧跳过 132、跳过 RASL 4。13:37:41.634 第 497 帧 CRA 末包 12998 完成，13:37:41.743 解码首帧与恢复点 PTS 均为 679125920。代次 0，恢复 1。准入 802、硬解 798、编码 759，未排空，软件 0。A-1 等待跳过 733，A-2 从 167 恢复至 388 次提交，计时缺测。
- TS/RTP 15167、RTCP 10，序号、CC 连续，发送证据 4391，超期、遗失、迟到、未匹配均 0。第 319 帧唯一长间隔 PTS 216000 tick，线上间隔 2400109 µs，另 757 个步长均为 1500。最大 PCR 实际间隔 93.996 ms。离线解码 759 帧退出 0。VLC 6 图抽查恢复前后变化，迟显 10 次 9–1447 ms，quit 退出 0。
- 源停等待后 caller_stop 退出 0。单核均值/峰值 28.70%/90.32%，RSS 137 点 13524→31752 KiB，图载荷峰值 15234314 字节，15524 次预约释放平衡，压力失败及 workerErrors 均 0，stalledIntervals=3，边 16/17 丢弃 65/410。保留 client 12 未就绪及 cleaning misc group，无音频，桌面已恢复 4K30。

### 2026-12-29 RKMPP D60 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，HEVC 单成员 AP 损坏及后续 CRA 恢复

使用 7ab72082 与隔离库 560734e83-mt-async-reencode-thread-a8865b46（FFmpeg 沿用 D25）。临时转发器仅绑定本机回环输入，62384–62385 各减 500 发往板机，模式 oneap。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63060 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd60-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd60- --scene-path=$CAPTURE_DIR rtp://@:62020
(FF_HOME=$CANDIDATE; ffenv on >/dev/null && exec $CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2)
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -f null -
```

- 将第 247 帧 CRA 的 HEVC AP 从 95 字节裁至 40 字节。入口复核序号 6209、时间戳 1939207671、SSRC 768145849，载荷 60 01 00 18 40 01 开始，仅含一个 24 字节的 VPS。943 帧、943 个 marker、19591 个视频包、5 个 RTCP，转发与两端分端口 SHA-256 一致，序号无缺口，收发抓包和套接字未见丢弃。
- 13:43:31.043 报 HEVC AP requires at least two NAL units。损坏 1、抑制 135、等待跳过 249、RASL 4。13:43:35.222 第 497 帧 CRA 末包 11313 在第 0 代完成恢复，解码器清退旧参考，13:43:35.323 首帧 PTS 1939582671 与恢复点一致。准入 689、硬解 685、编码 644，软件 0。A-1 等待跳过 580，A-2 从 110 恢复至 331 次提交，无平台延迟样本。
- TS/RTP 13024 报、RTCP 10，RTP 序号和 TS 连续计数无缺口。644 帧中相邻 PTS 有 642 个 1500 tick、第 204 帧唯一 385500 tick 间隔（约 4.283 秒），线上 4283353 µs，PCR 最大间隔 85.865 ms。发送证据 4391，超期、遗失、迟到、未匹配均 0。离线解码 644 帧退出 0，VLC 6 张场景图抽查可见动作变化，迟显 10 次 11–3306 ms，缩略图报错，quit 退出 0。
- 源停后等待，主动停止记录 RawRtpInputNode Cancelled: RTP runtime receive was stopped，caller_stop 退出 0，workerErrors=0、stalledIntervals=3。单核均值/峰值 25.82%/85.11%，RSS 145 点 3288→31816 KiB，载荷峰值 15261389 字节，13815 次预约释放平衡，压力失败 0，边 16/17 丢弃 105/354。保留 client 12 未就绪和 cleaning misc group，桌面恢复 4K30。仅验证聚合包损坏后的同代恢复，无音频、现场屏摄或跨平台结论。

### 2026-12-29 RKMPP D61 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，末个 CRA 后损坏且无后继随机访问点

使用 7ab72082 与隔离库 560734e83-mt-async-reencode-thread-a8865b46（FFmpeg 沿用 D25）。临时转发器仅绑定本机回环输入，62384–62385 各减 500 发往板机，模式 last。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63061 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd61-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd61- --scene-path=$CAPTURE_DIR rtp://@:62020
(FF_HOME=$CANDIDATE; ffenv on >/dev/null && exec $CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2)
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -f null -
```

- 第 747 帧为最后一个 CRA。第 826 帧 FU 中段仅将 62 01 00 改成 62 00 00（序号 18891、时间戳 179744670、SSRC 1842583598）。两端均查到此唯一异常，943 帧、943 个 marker、19591 个视频包、5 个 RTCP，转发与双端抓包分端口 SHA-256 一致。序号无缺口，抓包和套接字丢弃 0，FFmpeg 和转发退出 0。
- 13:46:44.972 报 HEVC RTP payload NAL header is invalid。损坏 1、抑制 7、等待跳过 117、恢复 0，未把后续预测帧作为随机访问点。准入 825、硬解 824、编码 785，软件 0。A-1 等待跳过 734，A-2 提交 401，无平台延迟样本。13:46:57.260 等待编码进度，13:46:59.016 等待输入。源停后仍存活，未出现假恢复，画面无新内容。
- TS/RTP 16081 报、RTCP 11，序号、TS 连续计数无缺口，视频相邻 784 个 1500 tick，PCR 最大间隔 93.008 ms。发送证据 4391，超期、遗失、迟到、未匹配 0。离线解码 785 帧退出 0，VLC 7 图抽查损坏前有运动，迟显 5 次 11–78 ms，quit 退出 0。
- 主动停止 RawRtpInputNode Cancelled，caller_stop 退出 0，workerErrors=0、stalledIntervals=4。单核均值/峰值 26.22%/82.90%，RSS 155 点 13424→32428 KiB，载荷峰值 15252220 字节，16236 次预约释放平衡，压力失败 0，边 16/17 丢弃 90/423。保留 client 12 未就绪和 cleaning misc group，桌面恢复 4K30。仅为无后继关键帧的等待验证，未验证长期损坏、现场目视、音频或 Windows。

### 2026-12-29 RKMPP D62 HDMI IN 1920×1080p60 → HDMI OUT 3840×2160p30 + TS/UDP HEVC 1920×1080p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 59 项配套库接屏复测

使用 7ab72082 和 D52 的 MPP 候选配套库，默认路径保留 D25。独立电脑在已登录桌面全屏播放 4 次原片，相邻两次间隔 8 秒，桌面持续输出。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63062 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd62-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd62- --scene-path=$CAPTURE_DIR udp://@:62020
(FF_HOME=$CANDIDATE; ffenv on >/dev/null && exec media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --progress-timeout-ms 12000 --output udp://$RECEIVER:62020 --video-codec hevc --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2)
runuser -u $USER_NAME -- env DISPLAY=:0 XDG_RUNTIME_DIR=/run/user/$(id -u $USER_NAME) mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback $SOURCE
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 四次播放均退出 0，VLC 40 张场景图抽查四段水扇动作和桌面，源端保留 VDPAU 库缺失提示。实载 FFmpeg 和 MPP 摘要符合 D52，HEVC 超大帧读回 rc=1、mode=2、I/P=412504、retries=1、cbr_worker=1。启动成功。
- 114.301 秒采集 6859 帧，序号 0–6858 连续，4 槽峰值借用 1，等帧查询 6 次，无 hdmi_timing_failure，本轮未复现 D32 的 EINVAL。A-1 等待，A-2 提交与计时 3414/3414，均值 57.343 ms，P50/95/99 上界 57.410/60.031/60.556 ms、最大 554.968 ms。边 22/23 丢弃 872/3444。
- 单核均值/峰值 87.03%/146.24%，RSS 385 点 3332→31556 KiB，图载荷峰值 111025397 字节，174016 次预约释放平衡，压力失败 0。漂移 114 点，原相位 −9921 至 10063 ns，滤波 −7512 至 617 ns、末 −305 ns，伸缩 0–3 ppm，未重获。
- 停止时边 19/20/21 余 5/7/7，编码输入 DRM PRIME 6838、软件 0。TS 视频 6823、AAC 5329，PTS 步长 1500、1920，PCR 1366 次，最大间隔 91743 µs。提交与抓包 113469 报，最大间隔 51893 µs，抓包内核丢弃、TS 连续性错误、超大、缺参考、过期、迟交均 0。离线解码 6823 帧退出 0，保留 client 12 未就绪。
- VLC 启动音频迟到 110175 µs、画面迟显 5 次 10–77 ms，EOF 后另报 18323791 µs 迟到丢弃、5 次迟显最高 18503 ms 和缩略图错误，quit 退出 0。信号源桌面仍输出，调用停止后已调度发送排空 14 ms，workerErrors=0、stalledIntervals=0、caller_stop 退出 0，桌面主控及 4K30 恢复。未验证末帧全部送达或现场拔插。

## 2026-12-29 D46 单源同步转码的 RTP 显示时间与恢复设计

[受控对照 D46、D49、D56–D61](hdmi-out.md) 中，损坏 FU 可导致旧版退出。另一个独立失败发生在未损坏的 HEVC 加 AAC 双轨源，相邻视频 PTS 从 7500 回到 4500。前者在访问单元层隔离。后者需要独立的压缩包预滚和解码后显示时间契约。当前为设计，未完成验收。

### 依据与边界

- [RFC 3550 §5.1](https://www.rfc-editor.org/rfc/rfc3550.html#section-5.1) 与 [FFmpeg rtpdec](https://github.com/FFmpeg/FFmpeg/blob/master/libavformat/rtpdec.c#L617-L630) 允许传输顺序与采样顺序不同。保留序号、解码提交顺序与 SR 投影，源 DTS、时长未知时保持未知。
- [GStreamer queue](https://github.com/GStreamer/gstreamer/blob/main/subprojects/gstreamer/plugins/elements/gstqueue.c#L610-L644) 允许用已知时间点度量队列，时长需有事实。[WebRTC FrameBuffer](https://webrtc.googlesource.com/src/+/refs/heads/main/api/video/frame_buffer.cc) 仅向解码器交付满足连续性条件的时域单元。这里没有 WebRTC 依赖描述符，依赖现有 RTP 重排、完整图像校验、关键帧门和恢复标记，仅证明完整 AU 时间跨度。解码是否出图由实际解码器证明。
- RKMPP 当前由 MppFrame 借出解码表面。500 ms 的启动预滚若搬到解码后，60 fps 就需要额外保留约 30 张图像，尚无池容量证明。共享单源双轨保留有界压缩预滚。合成源继续按已准备的独立图像使用 DecodedPresentationSpan。
- [RFC 7798 §1.1.2](https://www.rfc-editor.org/rfc/rfc7798.html#section-1.1.2) 要求区分随机进入时的 RASL 和可解码 RADL。[FFmpeg fps](https://github.com/FFmpeg/FFmpeg/blob/master/libavfilter/vf_fps.c#L252-L305) 的输出区间由目标帧率确定。

### 计划

1. 仅在共享单源、独立 RTP 音视频、视频重编码、目标帧率和源节奏已规划并具备解码器精确身份返回能力时选择 AccessUnitPresentationSpan。准备时用实际打开的解码器核验保留合同。缺少事实拒绝建图。包复制、采集、音频裁剪及合成源沿用各自契约，无新对外参数。
2. 解包器传递随机访问与 RASL 标记。时钟绑定使用 SourcePresentation，代际门与启动封装校验来源、序号、代际、PTS、KEY 和恢复标记。候选 key 仅使用本代、本次损坏恢复后的到达后缀。索引按呈现时间检查可达性，使用源节奏向上取整得到的相邻点间距上限和既有空洞限额。仅以实际收到的完整视频点延伸预滚，恢复 key 隔断旧候选。选定的起始 IRAP 后关联的 RASL 不参与预滚、起点或解码，随被裁前缀一并归还。保留 RADL 及后续连续 IRAP 的正常依赖。最终发布仍按 FIFO。
3. 解码与硬件传递保留 AU 和真实显示身份。COPY_OPAQUE 按真实回传匹配，禁止按提交顺序猜测。恢复首帧将边界带到帧率节点，清除旧历史并跳过缺口。首张显示帧建立该代网格，恢复保留原网格，换代清空。即使输入输出同频，显示点也必须经帧率节点转为输出区间。相邻网格点作差，每个输出位置有独立序号，保留所选 AU、显示序号与源 PTS。终止不延展尾帧。
4. 沿用节点线程、调度、既有负载预约、批量释放和反压。启动数量与字节硬界不变，耗尽原样报错。索引复用现有到达及呈现顺序结构。计入 AU、令牌、显示身份、输出贡献与历史帧的共存数量。保持单个解码器和帧率历史槽，禁止像素回读或额外缓存整段启动图像。
5. RKMPP 全核构建后，复测 D46 原片、原参数与损坏对照、无后继关键帧、H.264 双轨和停源再入。分别记录入口摘要、关键帧、首个实际解码 PTS、提交和出网时间、完整解码、VLC 画面、漂移、内存和终止。Windows 共用实现，依用户要求当前不在 Windows 编译。同规格跨平台验收仍待完成。

### 2026-12-29 RKMPP D63 HDMI IN 1920×1080p60 → HDMI OUT 3840×2160p30 + TS/UDP H.264 1920×1080p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 58 项等帧查询 EINVAL 失败定位

使用 7ab72082 和 D52 的 MPP 候选配套库，默认路径保留 D25。独立电脑在已登录桌面全屏播放 4 次原片，相邻两次间隔 8 秒，桌面持续输出。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63063 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd63-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd63- --scene-path=$CAPTURE_DIR udp://@:62020
(FF_HOME=$CANDIDATE; ffenv on >/dev/null && exec media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --progress-timeout-ms 12000 --output udp://$RECEIVER:62020 --video-codec h264 --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2)
runuser -u $USER_NAME -- env DISPLAY=:0 XDG_RUNTIME_DIR=/run/user/$(id -u $USER_NAME) mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback $SOURCE
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 四次播放均退出 0，源端 VDPAU 库缺失。板机实载 D52 两库，H.264 读回 rc=1、mode=2、I/P=412504、retries=1、cbr_worker=1。第二次播放期间 13:56:29.362 首错 hdmi_timing_failure power_present=1 native=22 trigger=video_wait last_sequence=2701 elapsed_us=17410 frame_period_us=16667 video_wait_checks=7。CaptureInputNode 先报 IoFailure: HDMI VIDIOC_QUERY_DV_TIMINGS (native=22)，输出同时失败，CLI 自行退出 1，workerErrors=1。第三、四次源端播放未被采集。
- V4L2 采集 2702 帧、序号 0–2701 连续，4 槽峰值借用 1。内核仅见随后停止采集，复查 power_present=1、1080p60 148500000 Hz。实机为 5.10.110-g1cf46ce40714-dirty 内置 rk_hdmirx。仅有头文件，[Rockchip 5.10 同类实现](https://github.com/rockchip-linux/kernel/blob/develop-5.10/drivers/media/platform/rockchip/hdmirx/rk_hdmirx.c#L982-L1057) 的检测时序校验可返回 EINVAL，不能断言现场瞬时原因。保留 [V4L2 事件与无信号、失锁语义](https://docs.kernel.org/userspace-api/media/v4l/vidioc-query-dv-timings.html)。
- A-2 提交与计时 1336/1336，均值 56.018 ms，P50/95/99 上界 59.507/62.391/63.177 ms，首 3 次内最大 543.119 ms。边 22/23 丢弃 275/1365。单核均值/峰值 85.63%/128.50%，RSS 154 点 5220→31720 KiB，载荷峰值 111024683 字节，70172 次预约释放平衡、压力失败 0。漂移 46 点，原相位 12330–33022 ns，滤波 13322–23119 ns、末 22325 ns，伸缩 0–3 ppm，未重获。
- 提交与抓包 48204 报，最大间隔 52935 µs，内核丢弃、TS 连续性错误、超大、缺参考、过期、迟交均 0。视频 2666、AAC 2081，PTS 步长 1500、1920，PCR 534 次最大间隔 87043 µs。残段离线解码 2666 帧退出 0。VLC 22 图抽查两段动作及间隔桌面，启动音频迟到 109193 µs，迟显 5 次 12–79 ms，EOF 后另报 94324141 µs 的缓冲迟到丢弃，quit 退出 0。保留 client 12 未就绪及 cleaning misc group，主控和桌面 4K30 恢复。本轮失败，不切换默认库。

### 2026-12-29 RKMPP D66 HDMI IN 1920×1080p60 → HDMI OUT 3840×2160p30 + TS/UDP H.264 1920×1080p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 58 项等帧时序复核原规格复测

使用 1f5da684 和 D52 的 MPP 候选配套库，默认路径保留 D25。独立电脑在已登录桌面全屏播放 4 次原片，相邻两次间隔 8 秒，桌面持续输出。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63066 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd66-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd66- --scene-path=$CAPTURE_DIR udp://@:62020
(FF_HOME=$CANDIDATE; ffenv on >/dev/null && exec media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport udp --progress-timeout-ms 12000 --output udp://$RECEIVER:62020 --video-codec h264 --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2)
runuser -u $USER_NAME -- env DISPLAY=:0 XDG_RUNTIME_DIR=/run/user/$(id -u $USER_NAME) mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback $SOURCE
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 2026-12-29 在板机 /home/tang/MediaTranscode 按功能分支 1f5da684 同步核验 4 个源码文件，为 D63 单次等帧时序查询失败增加复核。基础库 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr，复用 out/build/rk-release，8 核 PID 3920038，6/6 退出 0，同目录 media_transcode_realtime_video_cli SHA-256 f5eba1af2d36a597bf721ecc7189485d792cb765876b2db05cdee3c5cf262267，无 RPATH/RUNPATH。两名独立静态审查通过。仅本轮进程加载 D52 候选。
- 4 次完整播放均退出 0，保留源端 VDPAU 库缺失提示。VLC 86 张场景图抽查四段水扇动作和源端桌面。实载 FFmpeg/MPP 指纹符合 D52，H.264 超大帧读回 rc=1、mode=2、I/P=412504、retries=1、cbr_worker=1。
- 251.869 秒采集 15112 帧，序号 0–15111 连续，4 槽峰值借用 1，等帧查询 4 次，timing_confirmations=0。原规格跑完但没有触发 EINVAL 复核，尚无该分支的实机恢复证据。A-1 等待，A-2 接受/计时 7492/7492，平均 49.798 ms，P50/95/99 上界 49.545/52.691/63.177 ms，最大 544.453 ms，边 22/23 丢弃 937/7620。
- 单核平均/峰值 81.00%/134.78%，RSS 849 点 3320→31492 KiB，图载荷峰值 111052432 字节，378241 次预约释放平衡，压力失败 0。漂移 250 点，原相位 −10346 至 10346 ns，滤波 −7512 至 619 ns、末 −490 ns，伸缩 0–3 ppm，未重获。
- 停止时边 19/20/21 余 6/7/7，编码输入 DRM PRIME 15091、软件 0。TS 视频 15076、AAC 11777，PTS 步长 1500、1920，PCR 3016 次，最大间隔 96966 µs。提交与出口抓包 238423 报，抓包内核丢弃、TS 连续性错误、超大、缺参考、过期、迟交均 0。离线解码 15076 帧退出 0，保留 client 12 未就绪提示。
- VLC 启动音频迟到 109082 µs、画面迟显 5 次 10–77 ms，EOF 后另报 18471179 µs 迟到丢弃、5 次迟显最高 18594 ms 和缩略图错误，quit 退出 0。源端持续输出桌面，主动停止后已调度发送排空 16 ms，workerErrors=0、stalledIntervals=0、caller_stop 退出 0。桌面主控及 4K30 已恢复。未验证末帧全部送达或现场拔插。

### 2026-12-29 RKMPP D64 HDMI IN 1920×1080p60 → HDMI OUT 3840×2160p30 + TS/RTP HEVC 1920×1080p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 61 项原规格并行复测

使用 1f5da684 和 D52 的 MPP 候选配套库，默认路径保留 D25。独立电脑在已登录桌面全屏播放 4 次原片，相邻两次间隔 8 秒，桌面持续输出。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63064 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd64-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd64- --scene-path=$CAPTURE_DIR rtp://@:62020
(FF_HOME=$CANDIDATE; ffenv on >/dev/null && exec media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2)
runuser -u $USER_NAME -- env DISPLAY=:0 XDG_RUNTIME_DIR=/run/user/$(id -u $USER_NAME) mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback $SOURCE
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 实载指纹符合 D52，HEVC 超大帧读回 rc=1、mode=2、I/P=412504、retries=1、cbr_worker=1。四次播放均退出 0，保留源端 VDPAU 库缺失提示，VLC 40 张场景图抽查四段水扇和桌面。
- 115.068 秒 6905 帧，序号 0–6904 连续，4 槽峰值借用 1，等帧查询 4 次，timing_confirmations=0，未触发 EINVAL 复核。A-1 等待，A-2 接受/计时 3437/3437，平均 53.640 ms，P50/95/99 上界 53.477/56.361/56.885 ms、最大 288.071 ms。边 22/23 丢弃 688/3466。
- 单核平均/峰值 88.78%/148.15%，RSS 390 点 6280→34284 KiB，图载荷峰值 107934063 字节，175403 次预约释放平衡，压力失败 0。漂移 115 点，原相位 12330–33022 ns，滤波 13322–23295 ns、末 22823 ns，伸缩 0–3 ppm，未重获。
- 停止时边 19/20/21 余 5/7/7，编码输入 DRM PRIME 6883、软件 0。TS 视频 6868、AAC 5364，PTS 步长 1500、1920，PCR 1375 次，最大间隔 92346 µs。提交数据 113396、控制 29，出口数据抓包 113396，最大间隔 53496 µs。抓包内核丢弃、RTP 序号异常、TS 连续性错误、超大、过期、迟交均 0。离线解码 6868 帧退出 0，保留 client 12 未就绪。
- VLC 启动音频迟到 109840 µs、画面迟显 9 次 10–77 ms，quit 退出 0。桌面信号持续，14:13:37.425 请求排空、.448 已调度发送排空、.453 CaptureInputNode 报 Cancelled: FFmpegNodeRuntime output channel closed。发生于主动停止收尾，workerErrors=0、stalledIntervals=0、caller_stop 退出 0。桌面主控及 4K30 恢复。未验证末帧全部送达或现场拔插。

### 2026-12-29 RKMPP D65 HDMI IN 1920×1080p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 1920×1080p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 60 项原规格并行复测

使用 1f5da684 和 D52 的 MPP 候选配套库，默认路径保留 D25。独立电脑在已登录桌面全屏播放 4 次原片，相邻两次间隔 8 秒，桌面持续输出。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63065 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd65-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd65- --scene-path=$CAPTURE_DIR rtp://@:62020
(FF_HOME=$CANDIDATE; ffenv on >/dev/null && exec media_transcode_realtime_video_cli --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input /dev/video11 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2)
runuser -u $USER_NAME -- env DISPLAY=:0 XDG_RUNTIME_DIR=/run/user/$(id -u $USER_NAME) mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --audio-device=pulse/alsa_output.platform-hdmi0-sound.stereo-fallback $SOURCE
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 实载指纹符合 D52，H.264 超大帧读回 rc=1、mode=2、I/P=412504、retries=1、cbr_worker=1。四次播放均退出 0，源端报告 VDPAU 库缺失。VLC 39 张场景图抽查四段水扇动作和桌面。
- 114.068 秒采集 6845 帧，序号 0–6844 连续，4 槽峰值借用 1，等帧查询 4 次，timing_confirmations=0，未触发 EINVAL 复核。A-1 等待，A-2 接受/计时 3406/3406，平均 57.456 ms，P50/95/99 上界 57.410/60.031/60.555 ms、最大 569.653 ms，边 22/23 丢弃 925/3437。
- 单核平均/峰值 88.40%/138.07%，RSS 386 点 12044→32568 KiB，图载荷峰值 111027218 字节，171955 次预约释放平衡，压力失败 0。漂移 114 点，原相位 −9921 至 10063 ns，滤波 −7511 至 617 ns、末 −304 ns，伸缩 0–3 ppm，未重获。
- 停止时边 19/20/21 余 6/7/7，编码输入 DRM PRIME 6822、软件 0。TS 视频 6807、AAC 5317，PTS 步长 1500、1920，PCR 1362 次，最大间隔 94076 µs。提交数据 124143、控制 28，出口数据抓包 124143。抓包内核丢弃、RTP 序号异常、TS 连续性错误、超大、过期、迟交均 0。离线解码 6807 帧退出 0，保留 client 12 未就绪。
- VLC 启动音频迟到 109393 µs、画面迟显 8 次 8–77 ms，quit 退出 0。桌面信号持续，14:20:06.343 请求排空、.355 已调度发送排空、.357 CaptureInputNode 报 Cancelled: FFmpegNodeRuntime output channel closed。发生于主动停止收尾，workerErrors=0、stalledIntervals=0、caller_stop 退出 0。桌面主控及 4K30 恢复。未验证末帧全部送达或现场拔插。

### 2026-12-29 RKMPP D67 更新配套依赖并核对编译路径

- D52、D56、D57、D59–D62、D64–D66 在真实 CLI 多次启动编码器。D62、D66、D64、D65 分别覆盖 HDMI IN 1080p60 + AAC → HDMI OUT 4K30 与 HEVC/H.264 CBR 12000 kb/s、AAC CBR 192 kb/s 的 TS/UDP 与 TS/RTP 同发。启动均成功，接收侧留有迟显告警。D63 仍计为采集失败。D48 未保留 pthread_create 返回码，不能证明原失败必然由竞争引起。未替代物理拔插验收。
- 14:24:28 在板机按授权将 ffenv 默认前缀改为 `/home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46`。FFmpeg `92aec19-mt-pps-cbr-0bba7904` 的 libavcodec.so.62.28.102 SHA-256 为 `7a6557328a9f1c790b5f97b6da795afeddc6e46caa5933d3873e69f0e312c1f1`。MPP `560734e83-mt-async-reencode-thread-a8865b46` 的 librockchip_mpp.so.1 为 `09cbfd9b86899c34e71cf083b222121282e04014caf46a6bb6e2a7f6624d52b8`。
- 原候选有 7 个 FFmpeg .pc 的 libdir、includedir 或静态链接参数指向父目录。改成使用自身 prefix 后 9 个 pkg-config 模块逐个核验，二进制未变。更新 VERSION 和 258 项 SHA256SUMS，全量复验通过，清单 SHA-256 为 `006282f63ae46ec26931aa88d19aa811a72882b84b1a103822e8301595502aec`。
- 新登录环境执行 ffenv on 后 ffmpeg、pkg-config 和 CLI 动态链接均解析到新版。原 /home/tang/MediaTranscode/out/build/rk-release 刷新依赖查询，缓存与 Ninja 均无旧前缀引用。后续实流仍须核验进程映射。D25 旧目录保持不变，原配置为 `/etc/profile.d/ffenv.sh.before-92aec19-pps-cbr-thread-a8865b46`。回退需恢复该配置并重新加载 ffenv，刷新同一构建目录的 FFmpeg 依赖缓存。

### 2026-12-29 RKMPP D46 双轨启动与时钟校准构建记录

源码由 codex/hdmi-out 同步至 /home/tang/MediaTranscode，逐文件核对版本摘要。沿用 out/build/rk-release，8 核，依赖前缀 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46。产物为构建目录下的 media_transcode_realtime_video_cli 和 media_transcode_local_video_cli。

- 14:49:28 27828300，核验 10 个变更文件，PID 4096694。补入资源投影、网格校验与跨 SR 边界修复，本次增量编译无警告，实时 CLI 无 RPATH 或 RUNPATH。构建成功，实时 CLI SHA-256 为 c2b4eab2d0b4c3ec327a95384d5b2721d832ab800c63e5eb9bdb8bbe56d44211。
- 14:28:58 aa94112a，核验 52 个变更文件，PID 4028501。切换 D67 默认证据后重配，合成源仍以三参数调用账本版启动策略，MediaCompositionSourcePlanningKernel.cpp 第 216 行编译失败。构建中断，未使用旧二进制验收。
- 14:38:19 de4aec9f，核验 16 个变更文件，PID 4057274。按原容量域区分合成源和压缩包启动路径，接入显示网格，保留 FFmpeg 弃用警告。构建成功，实时 CLI SHA-256 为 084ee6aed81da698f0a0124c2e0113569eeeedc6dfb6bfa98a970f204be450a7。
- 两次独立审查均指出 05f97564 对同一网格边界可能重复应用不同 SR 斜率。采用 [GStreamer videorate](https://github.com/GStreamer/gstreamer/blob/main/subprojects/gst-plugins-base/gst/videorate/gstvideorate.c#L763-L798) 与 [FFmpeg fps](https://github.com/FFmpeg/FFmpeg/blob/master/libavfilter/vf_fps.c#L252-L305) 的连续输出边界原则。同代复用已确定的相邻边界，新终点跟随实际标定，跳过缺口后重新投影，代际切换清空。两人均已静态复审通过 1f5da684..27828300 的源码。真实验收另记。

### 2026-12-29 RKMPP D68 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，D46 对照通过解码后在分流前失败

使用 27828300 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384–62387 各减 500 发往板机，模式 clean。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63068 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd68-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd68- --scene-path=$CAPTURE_DIR rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200' -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62386?rtcpport=62387&pkt_size=1200'
```

- 进程映射中 libavcodec.so.62.28.102 和 librockchip_mpp.so.1 路径、SHA-256 均与 D67 一致，未覆盖环境。保留 MPP client 12 driver is not ready 提示。原样转发 943 帧、943 个标记，视频 RTP 19591、音频 676、两路 RTCP 各 5，转发与两端 4 组摘要逐项一致，无改包及抓包内核丢弃。起始相对 PTS 0、7500、4500、1500、3000、6000。
- 输入准入 36、损坏 0。节点 19 首帧 1479972361，DRM PRIME 2560×1440，源显示点 32333333 ns。14:52:18.089 边 31 已送达一帧，节点 25 VideoFilterNode 报 InvalidArgument: Invalid video ingress evidence，边 32、37、38 未送达。解码器交付真实显示点，共享拷贝规划却固定为完整区间，令牌校验正确拒绝空身份。
- HDMI 提交 0，出口 0 包，VLC 无图退出 0，无可供离线解码的数据和漂移样本。CLI 退出 1，workerErrors=1。运行时 CPU 采样为 0 次，ps 31 点单核峰值 3.0%，RSS 14888→34280 KiB。图载荷峰值 10505114 字节，74 次预约释放平衡。桌面已恢复 4K30。

### 2026-12-29 RKMPP D68 共享滤镜输入与输出身份

源码由 codex/hdmi-out 同步至 /home/tang/MediaTranscode，逐文件核对版本摘要。沿用 out/build/rk-release，8 核，依赖前缀 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46。产物为构建目录下的 media_transcode_realtime_video_cli 和 media_transcode_local_video_cli。

- 14:57:47 1bf141ee，核验 13 个变更文件，PID 4124888。针对 D68，将解码帧的来源、首次接收时刻与显示点保留至共享滤镜输出，182 项，12 条 AVCodec::pix_fmts 既有弃用告警，无 RPATH/RUNPATH。构建成功，实时 CLI SHA-256 为 b2506cc075e21f6bc6d75719a71d40cbc0618bcf5af58e17b06c9ef233abd3b5。
- 根据 [FFmpeg AVFrame::opaque_ref](https://ffmpeg.org/doxygen/trunk/structAVFrame.html) 与 [RGA 复制帧属性](https://github.com/nyanmisaka/ffmpeg-rockchip/blob/master/libavfilter/rkrga_common.c)，按返回令牌关联原帧。两位独立审查者对 27828300..1bf141ee 源码静态复审均 PASS。板机滤镜是否传递该身份仍须实测。

### 2026-12-29 RKMPP D69 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，双轨 B 帧正常对照完成输出

使用 1bf141ee 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384–62387 各减 500 发往板机，模式 clean。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63069 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd69-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd69- --scene-path=$CAPTURE_DIR rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200' -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62386?rtcpport=62387&pkt_size=1200'
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- D68 原规格重测，不注入损坏。943 帧，视频 19591 包、音频 676 包，RTCP 各 5 包。转发与两端抓包四路摘要逐一相同，内核抓包无丢弃，4 个接收套接字 drops=0。FFmpeg、转发退出 0。实际加载的 avcodec 和 MPP 摘要均与 D67 一致。
- B 帧 PTS 开头相对值 0、7500、4500、1500、3000、6000。准入、DRM PRIME 解码及共享 RGA 滤镜输入输出均为 943，软件帧 0。首帧 PTS 3402473638，CFR 首区间起点相同，时长 1500/90000 秒。HDMI-A-1 等待，A-2 提交并计时 456 次，均值 109.653 ms，P95 上界 162.529 ms，峰 611.262 ms。
- 网络视频 943 帧、AAC 735 个 PES，首 PTS 均 3000，全部步长分别为 1500 和 1920。TS/RTP 18942 报、RTCP 5，序号及 TS 连续计数无缺口，PCR 最大实际间隔 87.845 ms，发送超期 0，完整离线音视频解码退出 0。漂移 15 点，原始 −9070 至 9638 ns、滤波 −686 至 2410 ns，伸缩 −2 至 0 ppm，恢复标志 0。VLC 7 图抽查有变化，迟显 5 次 10–77 ms、上采样 108059、缩略图错误，quit 返回 0。
- 第 1 代停源清退 7 项确认后等待，调用方停止时两路 RawRtpInputNode 报 Cancelled，caller_stop 退出 0。单核均值/峰值 49.22%/196.86%，RSS 143 点 3576→36576 KiB，图载荷高水位 15567308 字节，21513 次预约释放平衡，压力失败 0。workerErrors=0、stalledIntervals=3，边 37/38 丢弃 61/487，保留 client 12 未就绪及 cleaning misc group。桌面恢复 4K30。仅证明正常双轨链路，尚未验证损坏、物理拔插或内容级同步。

### 2026-12-29 RKMPP D70 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，单个坏包恢复，同轮出现非预期启动缺口及 80 个音频单元过期

使用 1bf141ee 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384–62387 各减 500 发往板机，模式 tid。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63070 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd70-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd70- --scene-path=$CAPTURE_DIR rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200' -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62386?rtcpport=62387&pkt_size=1200'
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 第 360 帧中间 FU 的 620100 改为 620000，序号 10383、SSRC 3717145314、时间戳 560556528。943 帧，视频 19591 包、音频 676 包、RTCP 各 5。转发和两端抓包四路摘要一致，内核抓包及 4 个套接字 drops=0，FFmpeg 和转发退出 0。
- 另有启动异常，15:08:18.261 重排窗口报 first_missing=3113 resumed=3114 pending=65 window=64。板机入口第 271 包确为 3113，夹在 3112 与 3114 间，UDP 校验正确，入口全程无序号缺口。尚不能确定在抓包至重排的哪一步丢失。首解码推迟至第 247 帧 CRA，PTS 560396028。
- 15:08:23.713 保留原错 HEVC RTP payload NAL header is invalid。25.996 收到第 497 帧 CRA，25.997 清旧参考，26.107 恢复首张图像，PTS 均为 560771028。损坏 1、压制 3 包、跳过 RASL 共 8、恢复 1，硬解接受 552、输出 DRM PRIME 550，软件帧 0。A-1 等待，A-2 从 39 到 261 次提交，均值 107.831 ms，P95 上界 167.772 ms，峰 678.046 ms。
- 同一代继续运行，但音频未连续。节点 35 于 26.127 才处理目标 6229218802 ns 的音频，实际 7884873626 ns。发布前过期 80 个 AU。网络视频 550 帧，步长 1500，另一次 216000 tick，实际 2399879 µs。AAC 459 个 PES，步长 1920，另一次 155520 tick，实际 1814644 µs。TS/RTP 10912 报、RTCP 4，序号及 TS 连续计数无缺口，PCR 最大实际间隔 84.423 ms，发送超期 0，离线音视频解码退出 0。漂移 11 点，原始 −7512 至 11055 ns、滤波 1046–2779 ns，伸缩 0 ppm。VLC 5 图抽查有变化，迟显 10 次 12–1418 ms、音频缓冲迟到丢弃及缩略图错误，quit 返回 0。
- 第 1 代停源清退 7 项确认后等待，调用方停止时两路 RawRtpInputNode 报 Cancelled，caller_stop 退出 0。单核均值/峰值 36.47%/169.31%，RSS 139 点 13488→37040 KiB，图载荷高水位 15519727 字节，14795 次预约释放平衡，压力失败 0。workerErrors=0、stalledIntervals=3，边 37/38 丢弃 55/289。桌面恢复 4K30。本轮证明未退出及关键帧恢复，启动和音频隔离待修，未通过完整验收。

### 2026-12-29 RKMPP D71 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，无启动缺口仍复现 AAC 过期

使用 1bf141ee 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384–62387 各减 500 发往板机，模式 tid。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63071 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd71-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd71- --scene-path=$CAPTURE_DIR rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200' -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62386?rtcpport=62387&pkt_size=1200'
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- D70 同规格。第 360 帧 FU 序号 10430，SSRC 2133121897、时间戳 3166233905，仅改 620100 为 620000。943 帧，视频 19591 包、音频 676 包、RTCP 各 5。转发与两端抓包摘要匹配，内核抓包和套接字丢弃 0。FFmpeg 与转发退出 0。封存时视频尾序号 3159 为第 270 包，第 271 包 3160 接续，无重排缺口，首解码 PTS 3165698405。
- 15:14:02.233 报原错，04.521 收到第 497 帧 CRA，04.523 清参考，04.620 首帧 PTS 3166448405。损坏 1、压制 2 包、等待 136 个单元、跳过 4 个 RASL，恢复 1。解码接收 802，DRM PRIME 输出 800，软件帧 0。A-1 等待，A-2 提交从 164 到 386，均值 97.382 ms，P95 上界 157.286 ms，峰 584.957 ms。
- 节点 35 明确报第 280 个音频单元等待视频 1794649223 ns，恢复时调度已晚 1660958177 ns，后续 78 个 late_audio_head，发布前过期 79 个 AU。网络视频 800 帧，PTS 一次 216000 tick 缺口，实际 2400045 µs。AAC 656 个 PES，PTS 一次 153600 tick 缺口，实际 1803261 µs。TS/RTP 16156 报、RTCP 5，序号及 TS 连续计数无错，PCR 最大实际间隔 87.400 ms，发送超期 0。离线音视频解码退出 0。漂移 15 点，原始 −9070 至 9638 ns、滤波 −686 至 2410 ns、伸缩 −2 至 0 ppm。VLC 7 图抽查有变化，迟显 10 次 17–1419 ms，缓冲迟到丢弃及缩略图错误，quit 返回 0。
- 停源第 1 代清退 7 项确认后等待，调用方停止时两路 RawRtpInputNode 报 Cancelled，caller_stop 退出 0。单核均值/峰 45.17%/196.86%，RSS 136 点 13484→37004 KiB，图载荷高水位 15928544 字节，19528 次预约释放平衡，压力失败 0。workerErrors=0、stalledIntervals=3，边 37/38 丢弃 82/414，保留 client 12 未就绪、cleaning misc group。桌面恢复 4K30。音频隔离失败独立复现。

#### 启动交接修复依据

[Linux recv](https://man7.org/linux/man-pages/man2/recv.2.html)、[Winsock recvfrom](https://learn.microsoft.com/en-us/windows/win32/api/winsock/nf-winsock-recvfrom) 与 [Asio 取消语义](https://www.boost.org/doc/libs/latest/doc/html/boost_asio/overview/core/cancellation.html) 均要求区分已完成读取的副作用和未完成等待。D70 缺口恰处于 D71 同源封存后的首包位置。两平台均由 MediaRtpUdpTransport 在生命周期锁内完成读取。上层交接请求与已读包入队可并发，原 capture 会因线程停止令牌丢弃已读包。封存只终止下一次读取，现有单读线程按原时刻、原序和共享字节预算入队已读包，join 后封存。真实错误继续上报，终止或中止才放弃。记录竞态命中时的尾序号。无额外线程、队列、重读或重排窗口扩张。D70 未留交接尾序号，不能由该次数据单独确定丢失点。

### 2026-12-29 RKMPP RTP 接收线程封存已读尾包

源码由 codex/hdmi-out 同步至 /home/tang/MediaTranscode，逐文件核对版本摘要。沿用 out/build/rk-release，8 核，依赖前缀 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46。产物为构建目录下的 media_transcode_realtime_video_cli 和 media_transcode_local_video_cli。

- 15:17:11 53cf78cc，核验 1 个变更文件，PID 3406。D70/D71 接收交接按已读所有权封存，4 项构建，零告警，无 RPATH/RUNPATH。构建成功，实时 CLI SHA-256 为 7cb93fc8b693e286a48599539ea25dc234a61974c716782916ea87cc57e8dffc。
- 两位独立审查者对 1bf141ee..53cf78cc 源码均给出静态 PASS。Linux 与 Windows 共用读取完成后的队列交付，连续预备接收与已终止接收不走有限封存。实测仍需确认尾包交付及首帧可用。

### 2026-12-29 RKMPP D72 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，接收交接后正常双轨回归

使用 53cf78cc 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384–62387 各减 500 发往板机，模式 clean。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63072 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd72-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd72- --scene-path=$CAPTURE_DIR rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200' -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62386?rtcpport=62387&pkt_size=1200'
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- D69 同规格，无损转发。943 帧，视频 19591 包、音频 676 包，RTCP 各 5，转发与双端摘要相同，内核抓包及套接字无丢弃，FFmpeg、转发退出 0。首包序号 1466，封存尾包 1737（第 272 个 RTP 包），后继 1738，入口连续。未观察到 retained_inflight，尚未实测到封存与已读包并发。
- 首解码和帧率首输出 PTS 3897932655，准入和硬解均为 943，软件帧 0。A-1 等待，A-2 提交及计时 456 次，均值 108.187 ms、P95 上界 163.578 ms、峰 592.334 ms。已开启编码器有序完成能力，但显示网格未交付后继下界。未观察到 encoder_completion_first_au 或 av_scheduler_video_progress_release。
- 双轨首 PTS 均 3000。视频 943 帧、AAC 735 个 PES，步长均为 1500、1920，实抓最大间隔 24.369、33.918 ms。TS/RTP 18942 报、RTCP 5，序号及 TS 连续计数无缺口，PCR 最大实际间隔 86.732 ms，发布前过期和发送超期均 0，离线音视频解码退出 0。漂移 15 点，原始 −9070 至 9638 ns，滤波 −686 至 2410 ns，伸缩 −2 至 0 ppm。VLC 8 图抽查有变化，迟显 5 次 12–79 ms 及缩略图错误，quit 退出 0。
- 第 1 代停源清退 7 项确认后等待，调用方停止时两路 RawRtpInputNode 报 Cancelled，caller_stop 退出 0。单核均值/峰值 43.12%/154.31%，RSS 154 个非零样本 3176→36044 KiB，退出末样本 0。图载荷高水位 15478679 字节，21664 次预约释放平衡，压力失败 0。workerErrors=0、stalledIntervals=4，边 37/38 丢弃 75/487。保留 client 12 未就绪及 cleaning misc group。桌面恢复 4K30。此轮仅为正常回归。

## 2026-12-29 D70–D72 视频受损期间的独立音频调度

- D71 证明等待视频编码头时 AAC 被扣留。D72 的编码器读回允许完整 AU 按提交顺序完成，帧率节点却未交付生产进度。沿用[编码输出进度契约](realtime-composition-encoded-progress-plan.md)，对照 [GstAggregator 的有序 GAP 与实时截止点](https://gstreamer.freedesktop.org/documentation/base/gstaggregator.html)、[rtph265depay 的等待关键帧](https://gstreamer.freedesktop.org/documentation/rtp/rtph265depay.html) 和 [FFmpeg 交织上限](https://ffmpeg.org/ffmpeg-formats.html#Format-Options)。单纯超时、最后 DTS 加时长、未收到视频或源端丢包都不能证明将来解码时间下界。
- 规划仅给共享输出的 RTP 音视频显示网格授予损坏区间推进能力。每个输出区间的已验证终点作为后继帧下界，经同一帧令牌、已验证的无重排编码完成合同和已提交 AU 传至调度器。不能证明编码顺序时保留双头屏障。已有合成、解码探测、文件和单轨不获得新权限。
- 仅 RTP 有界缺包或类型化损坏触发关键帧等待，记录视频输入序号边界。按当前锁定成员、同一代和输出时间线校验。帧率节点与调度器在同一把短锁下核对已生成和已提交序号，任何排队、编码中、未提交的帧均阻止扩展。只在音频原定释放点到达后才能推进。先封住生产端早于已准许音频的网格位置，之后到达的旧位置在编码前跳过并计数。恢复后不回填缺口，不移动时间轴，保持真实关键帧、时钟、代次和终止检查。
- 沿用接收、帧率、编码和调度线程。状态为每同步组固定大小的序号及时间边界，复用原接收锁和现有提交、负载、令牌、背压机制，不持锁等待输出，无新增像素读写、帧队列或外部参数。超限、身份不符及硬件错误仍按原语义报告。两平台共用，后端完成权仅来自打开后的真实能力。
- 验收按 D69 至 D72 原规格分别核对音频 PES 数量和 PTS、实际间隔、发布前过期、视频恢复点、入口序号、封存命中、HDMI 提交、VLC、内存及漂移。覆盖无损、单包、连续异常、无后续关键帧和停源再入。

### 2026-12-29 RKMPP D71 有序进度分步构建

源码由 codex/hdmi-out 同步至 /home/tang/MediaTranscode，逐文件核对版本摘要。沿用 out/build/rk-release，8 核，依赖前缀 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46。产物为构建目录下的 media_transcode_realtime_video_cli 和 media_transcode_local_video_cli。

- 15:27:27 07bebc67，核验 5 个变更文件，PID 46170。针对 D71 和 D72，验证单源显示网格经过帧率、滤镜和编码的有序进度。构建成功，实时 CLI SHA-256 为 2c89bca6cf776ce9dee90b79b9c964cdb98638c7acd33efb7062ac0619801557。
- 37 个步骤完成，无编译警告。只用于进度验证，尚未启用损坏期间的独立音频推进。

### 2026-12-29 RKMPP D73 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，D73 单源编码进度交付诊断

使用 07bebc67 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384–62387 各减 500 发往板机，模式 clean。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63073 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd73-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd73- --scene-path=$CAPTURE_DIR rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200' -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62386?rtcpport=62387&pkt_size=1200'
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- D69 原规格无损转发，视频 19591 包 943 帧、音频 676 包、各 5 个 RTCP，四路两端摘要与转发器一致。首包 1728，封存尾包 1993。未触发读包交接重叠，套接字和内核抓包零丢弃，源与转发退出 0。
- 准入及 DRM PRIME 均为 943，软件帧 0。A-1 等待，A-2 提交 456 次，平均 108.046 ms、P95 上界 163.578 ms、峰值 584.121 ms。三次编码器能力读回均为 authorized=1、submission_order，但没有 encoder_completion_first_au 或 av_scheduler_video_progress_release。检查发现单源解析节点捕获了打开后的能力，却在封装上下文时传入空合同。不能据此宣布进度已生效。
- 双轨首 PTS 3000，943 个视频帧及 735 个音频 PES，步长 1500 与 1920，最大实际间隔分别 23.552 与 35.847 ms。TS/RTP 18942 包、RTCP 5，RTP 及 TS 连续计数均连续，PCR 最大间隔 89.022 ms，发送超期和发布前过期均 0，离线解码退出 0。漂移 15 点，原始 −9070 至 9638 ns，滤波 −686 至 2410 ns，伸缩 −2 至 0 ppm。VLC 7 张图抽查画面有变化，有音频迟播、5 次迟显 15–82 ms 和缩略图错误，quit 退出 0。
- 首代清退 7 项确认后等待。两路 RawRtpInputNode 在调用侧停止时 Cancelled，caller_stop 退出 0，保留 client 12 和 cleaning misc group 提示。单核均值/峰值 52.56%/212.50%，RSS 138 样本 2460→35448 KiB，图载荷峰 15656214 字节，21474 次预约释放平衡，压力失败 0。workerErrors=0，stalledIntervals=3，边 37/38 丢弃 90/487。桌面恢复 4K30。

## 2026-12-29 D58 启动期受损前缀的首帧证据

- 第 2 帧损坏前，有一个完整的随机访问 AU；后继 CRA 在 5000000 字节之外。只对原始数据报快照的首帧目标，将已由有界缺包或明确 AU 损坏终止、等待下一个随机访问点的完整前缀视为结束。普通快照截断、无首个完整随机访问点、跨成员或无界跳变、连续身份验证均不获得排空权限。遇到后续完整关键帧仍优先从该处恢复。
- [GstVideoDecoder](https://github.com/GStreamer/gstreamer/blob/main/subprojects/gst-plugins-base/gst-libs/gst/video/gstvideodecoder.c) 在段结束时交付延迟画面，普通 GAP 可等待有序帧。此处可结束的仅是独立探测解码器已消费且再无合法后继的片段。按 [FFmpeg 解码协议](https://ffmpeg.org/doxygen/trunk/group__lavc__encdec.html) 送入一次成功的空包，保留 EAGAIN 重试的所有权。取到首帧就按原有像素格式、硬件、损坏和画幅合同校验。EOF 无图仍缺证据。保留准备截止时间、取消、硬件错误与原始字节硬上限。
- .229 的 D67 解码器具备中断回调，核对了 EOS 发送、等待输出和格式改变路径。复用现有探测线程与解码预算，不增加接收、缓存或运行图路径。前缀探测结束后销毁探测解码器，按原有合同重新打开未消费的运行实例，回放时仍隔离损坏并等待完整随机访问点。不得将首帧探测成功计作实际显示或恢复。
- 复测 D58 的原规格和同一故障位置，记录首帧证据、坏包、首个恢复关键帧、显示提交、内存和退出方式。另测无可用随机访问前缀，不能产生虚假首帧。

### 2026-12-29 RKMPP D74 有序完成证据分步构建

源码由 codex/hdmi-out 同步至 /home/tang/MediaTranscode，逐文件核对版本摘要。沿用 out/build/rk-release，8 核，依赖前缀 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46。产物为构建目录下的 media_transcode_realtime_video_cli 和 media_transcode_local_video_cli。

- 15:36:08 1d4873fb，核验 4 个变更文件，PID 75512。D73 发现编码器能力未交付，补传真实合同并核对共享组损坏策略的规划与验证。构建成功，实时 CLI SHA-256 为 82e0393994dab923efbe404dd73c6aeec1cd0828c098c4d71632f5b1893fdeb7。
- 完成 268 步。15 条警告均来自原音频 codec 和像素格式能力读取的 FFmpeg 弃用字段，无 RPATH/RUNPATH。两名审查者独立静态通过 53cf78cc..07083b09 的源代码，覆盖帧令牌、编码完成、同一时钟代次和锁内序号核对；本次构建仅到 1d4873fb，损坏封存尚未运行。

### 2026-12-29 RKMPP D74 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，无损有序编码交付对照

使用 1d4873fb 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384–62387 各减 500 发往板机，模式 clean。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63074 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd74-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd74- --scene-path=$CAPTURE_DIR rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200' -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62386?rtcpport=62387&pkt_size=1200'
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- D73 同规格，转发与两端四路摘要一致，视频 19591 包 943 帧、AAC 676 包、各 5 个 RTCP。首包 2601，封存尾包 2870，下一包 2871，未触发并发尾包。抓包及入口套接字零丢弃，FFmpeg 和转发退出 0。
- 首个完整编码 AU 由 realtime.av 输出序号 1、提交顺序 1 证明，提交与返回 PTS/DTS 均为 1367572，规范调度时刻 33333333 ns。无缺头单独授权记录，尚未覆盖损坏期间音频单独推进。943 个视频 AU 全部硬解，软件帧 0。A-1 等待，A-2 提交 456 次，平均 101.737 ms、P95 上界 165.675 ms、峰值 590.838 ms。
- TS/RTP 18942 报、RTCP 5，RTP 与 TS 连续，视频 943 和 AAC 735，首 PTS 均 3000，分别固定步长 1500 与 1920，实际最大间隔 32.555 和 41.801 ms。PCR 最大间隔 99.359 ms，发布前过期和发送超期均 0。离线解码退出 0。漂移 15 点，原始 −9070 至 9638 ns，滤波 −686 至 2410 ns，伸缩 −2 至 0 ppm。VLC 7 张抽查可见动作变化，迟显 5 次 18–85 ms，quit 退出 0。
- 停源后第一代清退 7 项确认，等待新源。调用方停止时两路 RawRtpInputNode 报 Cancelled，caller_stop 退出 0。单核均值/峰值 55.13%/205.24%，RSS 129 点 2368→35684 KiB，图载荷峰 15573729 字节，21184 次预约和释放平衡，无压力失败。workerErrors=0、stalledIntervals=3，边 37/38 丢弃 59/487。保留 client 12 未就绪及 cleaning misc group。桌面恢复 4K30。

### 2026-12-29 RKMPP D75 双轨损坏恢复与直显探测构建

源码由 codex/hdmi-out 同步至 /home/tang/MediaTranscode，逐文件核对版本摘要。沿用 out/build/rk-release，8 核，依赖前缀 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46。产物为构建目录下的 media_transcode_realtime_video_cli 和 media_transcode_local_video_cli。

- 15:49:16 dc86d890，核验 16 个变更文件，PID 129801。合入损坏期间的有序音频释放和启动前缀首帧取证，准备同规格复测 D71、D58。构建成功，实时 CLI SHA-256 为 d8b3b4d61d67a08fe57a4fb9bf9f1e9ce797cd6b6538c09a7ebb2cbe083481c3。
- 完成 261 步，确认包含 MediaAvSchedulerEncodedProgress、MediaAvSyncGroupVideoGap 和 MediaRtpSourceFirstFrameProbe。12 条警告均为现有 FFmpeg 音频格式和采样率字段弃用。无 RPATH/RUNPATH。07083b09..dc86d890 的前缀排空、资源所有权与重开边界已获两位独立审查者静态通过。

### 2026-12-29 RKMPP D75 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 360 帧 HEVC TID 为零，复测 D71

使用 dc86d890 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384–62387 各减 500 发往板机，模式 tid。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63075 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd75-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd75- --scene-path=$CAPTURE_DIR rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200' -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62386?rtcpport=62387&pkt_size=1200'
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- D74 同源同规格。FFmpeg 与中继退出 0。视频 19591 包、943 帧，AAC 676 包，各 5 个 RTCP。两端四路摘要一致，三处抓包内核丢弃 0。第 360 帧 SSRC 3112177951、PT 96、序列 8859、时间戳 611543376，FU 头 62 01 00 改为 62 00 00。15:58:35.213 保留原错 HEVC RTP payload NAL header is invalid，隔离 1 个损坏单元，抑制 2 包，等待关键帧 136 单元。第 497 帧 CRA 于 15:58:37.489 完整，37.603 硬解首帧，37.605 从格点 500 恢复，跳过 4 个 RASL。802 个单元送解，800 帧 DRM PRIME，软件帧 0。A-1 等待，A-2 提交 386 次，均值 101.876 ms、P95 上界 159.384 ms、峰值 586.014 ms。
- 15:58:35.853 音频序号 280 在先前视频下界 5983333333 ns 之后以 5985333333 ns 完成独立提交。缺帧期间音频提交 83 次，未跨越在途视频，跳过格点计数 0。late_audio_head、发布前过期及发送超期均 0。TS/RTP 16235 报、RTCP 5，RTP 序号与 TS 连续计数正常。视频 800 帧，798 个间隔 1500、1 个间隔 216000，实测最大间隔 2400.047 ms。AAC 735 个 PES，734 个间隔均 1920，实测最大间隔 39.051 ms，D71 的 79 个未发布过期不再出现。PCR 最大间隔 90.969 ms。离线解码退出 0。VLC 7 张抽查可见前后运动变化，迟显 10 次 13–1419 ms，保留 SetThumbnailClip 诊断，不认定无卡顿。
- 漂移 15 点，原始 −9070 至 9638 ns，滤波 −686 至 2410 ns，伸缩 −2 至 0 ppm。停源后 7 项清退确认，进入下一代等待。调用方停止，两路 RawRtpInputNode 报 Cancelled，caller_stop 退出 0。单核均值/峰值 43.68%/223.16%，RSS 146 点 2424→37436 KiB，图载荷峰 15486450 字节，19784 次预约和释放平衡，压力失败及 workerErrors 均 0，stalledIntervals=3，边 37/38 丢弃 56/414。桌面恢复 4K30。

### 2026-12-29 RKMPP D76 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，连续五帧损坏

使用 dc86d890 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384–62387 各减 500 发往板机，模式 burst。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63076 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd76-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd76- --scene-path=$CAPTURE_DIR rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200' -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62386?rtcpport=62387&pkt_size=1200'
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 第 360–364 帧分别注入 TID 零、禁止位置位、FU 起止同时置位、FU 类型不匹配、FU 数据为空，对应序列 9174、9177、9181、9218、9223，SSRC 1099830400。943 帧视频 19591 报、AAC 676 报、两路 RTCP 各 5 报。中继及 FFmpeg 退出 0，两端四路摘要一致，抓包无内核丢弃。16:04:40.514 首报 HEVC RTP payload NAL header is invalid，首次异常和恢复各一次，损坏计数 5，抑制 47 包，等待 132 个单元。42.797 收齐第 497 帧 CRA，42.798 清理解码引用，42.907 交付首帧，42.909 恢复到格点 500。跳过 4 个 RASL。802 个单元送解，DRM PRIME 800，软件 0。A-1 等待，A-2 提交 386，均值 104.610 ms、P95 上界 160.432 ms、峰值 589.997 ms。
- 音频从序号 280 独立交付，缺帧区间共提交 83 次，格点跳过、late_audio_head、未发布过期和发送超期均为 0。出口 TS/RTP 16235 报、RTCP 5，序列和 TS 连续计数无缺口。视频 800 帧，798 次步长 1500，1 次 216000，实测最长 2400.072 ms。AAC 735 个 PES，734 次步长 1920，实测最长 43.614 ms。PCR 最长 85.010 ms。离线解码退出 0。VLC 7 张抽帧可见前后人物动作变化，迟显 10 次 9–1424 ms，SetThumbNailClip 报错，退出 0。
- 漂移 15 点，原始 −6660 至 11905 ns，滤波 1582 至 3003 ns，伸缩 −2 至 0 ppm。停源后 7 项清退确认并等待下一代。调用方停止，两路 RawRtpInputNode 报 Cancelled，caller_stop 退出 0。单核均值/峰值 48.77%/231.58%，RSS 138 点 13336→36188 KiB，图载荷峰 15505993 字节，19675 次预约和释放平衡，压力失败、workerErrors 均 0，stalledIntervals=3，边 37/38 丢弃 65/414。桌面已恢复。

### 2026-12-29 RKMPP D77 RTP H.264 原流 8111 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，H.264 FU-A 禁止位与紧随其后的 IDR

使用 dc86d890 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384–62387 各减 500 发往板机，模式 forbidden。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63077 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd77-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd77- --scene-path=$CAPTURE_DIR rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $SOURCE -map 0:v:0 -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200' -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62386?rtcpport=62387&pkt_size=1200'
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- FFmpeg 和转发进程退出 0，943 帧、视频 14823 包、AAC 676 包、RTCP 各 5 报，两端四路摘要一致，三处抓包无内核丢弃。第 360 帧 SSRC 3068412946、序列 7304、时间戳 2409463123，原 7c 01 86 首字节改为 fc。16:08:05.838 报 H264 RTP NAL forbidden_zero_bit is set，隔离 1 帧，抑制 7 包。05.870 收齐相邻 IDR，05.871 清理旧参考，05.888 硬解首帧，06.057 恢复格点 360。送解及 DRM PRIME 各 942，软件 0。A-1 继续等待，A-2 提交 450 次，均值 69.716 ms、P95 上界 81.789 ms、峰值 803.287 ms。
- 出口 18271 个 TS/RTP、5 个 RTCP，RTP 及 TS 连续。942 帧视频，940 个步长 1500、1 个 3000，最大实测 33.376 ms。AAC 736 个 PES，735 个步长均为 1920，最大实测 46.702 ms。PCR 最大间隔 86.683 ms。独立音频推进、跳过格点、late_audio_head、未发布过期和发送超期均 0。离线解码退出 0。VLC 7 张抽帧可见人物动作变化，迟显 5 次 11–78 ms，SetThumbNailClip 报错，退出 0。
- 漂移 15 点，原始 11763 至 30471 ns，滤波 20087 至 30187 ns，伸缩 −2 至 0 ppm。停源后 7 项清退确认并等待下一代。调用方停止，两路 RawRtpInputNode 报 Cancelled，caller_stop 退出 0。单核均值/峰值 54.32%/229.15%，RSS 134 点 13352→36760 KiB，图载荷峰 156659958 字节，22898 次预约与释放平衡，压力失败、workerErrors 均 0，stalledIntervals=3，边 37/38 丢弃 69/492。保留 MPP cleaning misc group 记录，桌面恢复 4K30。

### 2026-12-29 RKMPP D78 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，末个 CRA 后损坏，音频完整与显示收尾迟交付

使用 dc86d890 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384–62387 各减 500 发往板机，模式 last。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63078 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd78-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd78- --scene-path=$CAPTURE_DIR rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200' -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62386?rtcpport=62387&pkt_size=1200'
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 最后一个 CRA 在第 747 帧，第 826 帧 SSRC 677638718、序列 20022、时间戳 2843304562 的中间 FU 从 62 01 00 改为 62 00 00。源 943 帧、视频 19591 报、AAC 676 报、两路 RTCP 各 5 报，FFmpeg 和转发退出 0，两端四路摘要一致，抓包无内核丢弃。16:11:47.715 报 HEVC RTP payload NAL header is invalid，损坏 1，抑制 7 包，等待跳过 117 帧，恢复 0。准入及 DRM PRIME 各 825，软件 0。
- 48.365 音频 644 依据编码下界放行，48.386 从序号 645 开始缺帧推进，共 65 次，网络跳过 1 个已封存格点。late_audio_head、未发布过期和发送超期均 0。TS/RTP 16801 报、RTCP 5，序号和 TS 连续。视频 824 帧，823 个步长 1500，最后 PTS 1237500，实测最大间隔 27.921 ms。AAC 735 个 PES，734 个步长 1920，最后 PTS 1412280，实测最大间隔 39.516 ms。PCR 间隔最长 93.601 ms，离线解码退出 0。VLC 7 张抽帧可见损坏前运动，迟显 5 次 14–81 ms，SetThumbNailClip 报错，退出 0。
- A-1 等待。A-2 47.814 已提交 397 次，49.733 双轨入口封存，49.737 视频格点跳过缺口，49.824 增至 398 次。末次进显示节点已 2083.369 ms，平台受理延迟峰值 2088.874 ms，均值 105.143 ms、P95 上界 159.384 ms。最后送解 PTS 2843301562，最后解码返回 PTS 2843306062。无完整恢复点，网络已挡住迟到格点，显示端仍在收尾时提交陈旧画面，需核对输出时间线。
- 漂移 15 点，原始 −9070 至 9638 ns，滤波 −686 至 2410 ns，伸缩 −2 至 0 ppm。50.331 完成 7 项清退确认。调用方停止，两路 RawRtpInputNode 报 Cancelled，caller_stop 退出 0。单核均值/峰值 50.96%/201.07%，RSS 131 点 13380→35752 KiB，图载荷峰 15523908 字节，19729 次预约与释放平衡，压力失败、workerErrors 均 0，stalledIntervals=3，边 37/38 丢弃 40/427。桌面已恢复。

### 2026-12-29 RKMPP D79 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，首段损坏恢复后第二代干净源重入

使用 dc86d890 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384–62387 各减 500 发往板机，模式 tid → clean，两个独立 FFmpeg 会话间隔 8 秒。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63079 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd79-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd79- --scene-path=$CAPTURE_DIR rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200' -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62386?rtcpport=62387&pkt_size=1200'
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 同一 CLI 接受两个独立源会话，首段第 360 帧序列 10864、时间戳 772306034 的 HEVC 中段 FU 由 62 01 00 改为 62 00 00，次段不修改。两个 FFmpeg 及转发均退出 0，两端四路摘要一致。两段视频 SSRC 508462918、638354095 各 19591 报、943 帧，音频 SSRC 2348856980、3671902251 各 676 报，合计 RTCP 20 报。按端口观察各有一次换源序号变化，按各 SSRC 复核连续，抓包及板机套接字无丢弃。实测接收交接命中 retained_inflight，音频尾序 3210 与封存一致，未见重排缺口。
- 16:15:08.013 报 HEVC RTP payload NAL header is invalid，10.297 完整 CRA，10.401 恢复至格点 500。损坏 1、抑制 2 包、等关键帧 136、跳过 RASL 4、恢复 1。18.432 清退第一代，26.056 第二代收到完整关键帧，26.632 编码以序号 1 重启，42.394 第二代清退，均 7 项确认。送解 1745，DRM PRIME 1743，软件 0。A-1 等待，A-2 由首段 386 至累计 841 次受理，均值 103.722 ms、P95 上界 159.384 ms、峰值 597.142 ms。
- TS/RTP 共 35177 报、RTCP 10，RTP 序列连续。首段视频 800 帧，798 个步长 1500、1 个 216000，最大间隔 2400.155 ms。次段 943 帧，942 个步长 1500，最大间隔 25.526 ms。两段 AAC 各 735 个 PES，段内步长均为 1920，最大间隔各 39.457 和 39.849 ms。缺帧音频提交 83 次，格点跳过、late_audio_head、过期和发送超期均 0。换源间隔视频 8267.953 ms、音频 8308.617 ms、PCR 8223.578 ms，段内 PCR 最长 92.210 ms。PID 0、256、257、258 共 4 次连续计数重置，逐 TS 包含仅 PCR 包核对，均有不连续标识。离线解码 1743 帧退出 0。VLC 12 图抽查两段有运动，libdvbpsi 仍报 PAT/PMT 跳变及多个 PID 不连续标识，迟显 15 次 15–7282 ms，SetThumbNailClip 报错，退出 0，不判流畅。
- 每代漂移各 15 点，原始 −6660 至 11905、−9070 至 9638 ns，滤波 1582 至 3003、−686 至 2410 ns，伸缩均 −2 至 0 ppm。调用方停止，两路 RawRtpInputNode 报 Cancelled，caller_stop 退出 0。单核均值/峰值 56.82%/204.17%，RSS 221 点含退出时 0，220 个正值样本 13324→37012 KiB，图载荷峰 15658422 字节，40524 次预约和释放平衡，压力失败、workerErrors 均 0，stalledIntervals=4，边 37/38 丢弃 114/902。桌面恢复 4K30。

### 2026-12-29 RKMPP D80 RTP HEVC 2560×1440p60 11531 kb/s → HDMI OUT 3840×2160p30 直显，未重编码、RC 不适用，D80 第 2 帧丢包仍在首帧前达到字节上限

使用 dc86d890 与 D67 ffenv 正式路径的 FFmpeg 92aec19-mt-pps-cbr-0bba7904 和 MPP 560734e83-mt-async-reencode-thread-a8865b46，D46 水扇 HEVC 输入。临时转发模式 earlygap，源机回环 62384/62385 分别转到板机 61884/61885。直显无网络输出及 VLC，未要求现场操作。

```sh
$CLI --media-id hdmi-rtp-reg --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --progress-timeout-ms 12000 --no-audio --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- D58 同规格，第二帧第一个中段 FU 序列 3237、时间戳 433503152、SSRC 1106494876 未转发，原 62 01 01。943 帧，转发和两端抓包视频 19590 包、RTCP 5，两路 SHA-256 一致，仅序号 3236→3238 处缺包，tcpdump 报内核丢弃 0。源和转发退出 0。
- CLI 自行退出 1，AllocationFailed: raw RTP probe exceeded total byte capacity: observed_bytes=4999699 capacity=5000000。无 rtp_display_probe 或首帧记录。缺口出现于接收后 4.106 ms，第 206 帧序列 7249 的 1200 字节在 3373.447 ms 时将跨界，距缺口仅 3369.341 ms。第 247 帧前已有 6248145 字节。未指定输入延迟的启动重排按分析期 5000 ms、5000000/12 包规划，观测字节先到上限，首帧前缀排空未获执行机会。
- 监视 38 点，进程累计单核最高 9.4%，RSS 13480→24832 KiB。无运行图、HDMI 提交或 A/V 漂移，进程已结束，未取得套接字丢弃计数。原 MPP client 12 提示保留，桌面恢复 4K30。该项未通过。

### 2026-12-29 RKMPP D81 RTP HEVC 2560×1440p60 11531 kb/s → HDMI OUT 3840×2160p30 直显，未重编码、RC 不适用，D81 第 2 帧非法 TID 与完整前缀首帧取证

使用 dc86d890 与 D67 ffenv 正式路径的 FFmpeg 92aec19-mt-pps-cbr-0bba7904 和 MPP 560734e83-mt-async-reencode-thread-a8865b46，D46 水扇 HEVC 输入。临时转发模式 afterprime，源机回环 62384/62385 分别转到板机 61884/61885。直显无网络输出及 VLC，未要求现场操作。

```sh
$CLI --media-id hdmi-rtp-reg --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --progress-timeout-ms 12000 --no-audio --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 仅将第 2 帧中段 FU 的 62 01 01 改为 62 00 01，SSRC 2768743050、序列 3715、时间戳 391987000。943 帧、19591 报、RTCP 5，转发和两端摘要一致，序号连续，抓包和入口套接字无丢弃。FFmpeg 和转发退出 0，下一 CRA 之前已接收 6249345 字节。
- 16:22:41.077 探测记录 HEVC RTP payload NAL header is invalid。41.159 首次快照 273 报、1 处不连续、跳过 6、仅提交时间戳 391979500 的完整 IDR，prefix_drain_accepted=1、first_frame=1。41.369 正式接收隔离坏包，损坏 1、抑制 2、等关键帧 244、跳过 RASL 4。45.129 完整第 247 帧 CRA 清理旧参考，45.245 恢复首帧 PTS 392354500。探测和运行分离，未扩大 5000000 字节上限。
- 运行期准入 694、硬解及 RGA 各 692，软件帧 0，drain_requests=0。HDMI 提交 348 次，平台受理均值 115.643 ms、P95 上界 165.675 ms、峰值 350.270 ms。停源后等待新输入，调用方停止时 RawRtpInputNode 报 Cancelled，caller_stop 退出 0。单核均值/峰值 10.15%/38.71%，RSS 147 点 3232→26584 KiB，图载荷峰 9670036 字节、8950 次预约释放平衡，压力失败和 workerErrors 均 0，stalledIntervals=4，边 6 丢弃 344。无音频漂移，桌面恢复 4K30。

### 2026-12-29 RKMPP D82 RTP HEVC 2560×1440p60 11531 kb/s → HDMI OUT 3840×2160p30 直显，未重编码、RC 不适用，D82 首个 IDR 损坏且范围内无后续关键帧

使用 dc86d890 与 D67 ffenv 正式路径的 FFmpeg 92aec19-mt-pps-cbr-0bba7904 和 MPP 560734e83-mt-async-reencode-thread-a8865b46，D46 水扇 HEVC 输入。临时转发模式 preflight，源机回环 62384/62385 分别转到板机 61884/61885。直显无网络输出及 VLC，未要求现场操作。

```sh
$CLI --media-id hdmi-rtp-reg --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --progress-timeout-ms 12000 --no-audio --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 第 1 帧中段 FU 从 62 01 14 改为 62 00 14，序列 2904、时间戳 1892739413、SSRC 4086339326。943 帧、视频 19591 报、RTCP 5，转发及两端摘要一致，无序号缺口，抓包内核丢弃 0，源和转发退出 0。
- 16:25:01.592 记录 HEVC RTP payload NAL header is invalid。快照 271 报至第 200 次探测的 2776 报，已记录样本均无完整随机访问点，未提交任何 AU，未排空，未产出首帧。第 247 帧前实收 6249345 字节。触及容量保护时观测 4935137/5000000 字节，尚余 64863 字节，低于最大数据报 65507，保留内存 85775684/1015116486 字节。保留原错 AllocationFailed: raw RTP capture exhausted shared storage while a probe snapshot was retained。
- CLI 自行退出 1，进程累计单核峰值 26.2%，RSS 32 点 13420→25648 KiB。无运行图、显示提交或漂移样本，未取得退出后套接字统计。桌面恢复 4K30。该负例证实未用损坏的首帧获得准入，不能记为启动成功。

### 2026-12-29 RKMPP D83 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 360 帧 HEVC 未定义类型导致图退出

使用 dc86d890 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384–62387 各减 500 发往板机，模式 reserved。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63083 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd83-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd83- --scene-path=$CAPTURE_DIR rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200' -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62386?rtcpport=62387&pkt_size=1200'
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 第 360 帧中间 FU 类型 49 改为 51，62 01 00 → 66 01 00，SSRC 567280585、序列 9272、时间戳 3489858256。943 帧，19591 报视频、676 报 AAC，RTCP 各 5 报。两端与转发摘要相符，抓包内核丢弃 0，FFmpeg 和转发均退出 0。
- 16:30:26.176 RawRtpInputNode 触发 Unsupported: HEVC RTP PACI or unsupported packetization mode。视频准入 359、损坏计数 0，workerErrors=1，音频节点报 Cancelled，CLI 自行退出 1，取样时已无套接字。类型 51 被归入类型 50 的不支持分支。A-2 中止于 163 次受理，均值 109.196 ms、P95 上界 164.626 ms、峰值 571.160 ms。A-1 未受理，桌面已恢复。
- 网络输出同时截断。TS/RTP 6516 报，RTCP 1，RTP 序号和 TS 连续计数未见跳变。319 个视频 PTS 步长 1500，249 个 AAC PTS 步长 1920，发送超期 0。离线解码虽退出 0，却有 error while decoding MB 31 70, bytestream -6 和 corrupt decoded frame。VLC 5 张抽帧可见故障前运动，迟显 5 次 15–82 ms，SetThumbNailClip 报错，退出 0。漂移 7 点，原始 −6803 至 11763 ns、滤波 1582 至 4677 ns，伸缩 0 ppm。单核均值/峰值 130.74%/188.24%，RSS 55 点 13240→34336 KiB，图载荷峰 15560863 字节，7473 次预约与释放平衡，压力失败及 stalledIntervals 均 0，边 37/38 丢弃 29/194。该项未通过。

### 2026-12-29 RKMPP D84 RTP H.264 原流 8111 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 360 帧 H.264 保留类型导致图退出

使用 dc86d890 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384–62387 各减 500 发往板机，模式 reserved。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63084 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd84-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd84- --scene-path=$CAPTURE_DIR rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $SOURCE -map 0:v:0 -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200' -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62386?rtcpport=62387&pkt_size=1200'
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 第 360 帧中间 FU-A 类型 28 改为 30，7C 01 86 → 7E 01 86，SSRC 1074868369、序列 8277、时间戳 702830522。943 帧，14823 报视频、676 报 AAC，RTCP 各 5 报。两端与转发摘要相符，抓包内核丢弃 0，FFmpeg 和转发均退出 0。
- 16:33:55.293 RawRtpInputNode 报 Unsupported: H264 RTP packetization type is not planned (STAP-B/MTAP/FU-B unsupported)。准入 359、损坏计数 0，workerErrors=1，音频和视频编码节点报 Cancelled，CLI 自行退出 1，取样时已无套接字。A-2 中止于 157 次受理，均值 74.279 ms、P95 上界 77.070 ms、峰值 777.128 ms。A-1 未受理，桌面已恢复。
- 网络仅 TS/RTP 6202 报，RTCP 1，RTP 序号和 TS 连续计数未见跳变。视频 308、AAC 240 个 PTS，步长分别为 1500、1920，发送超期 0。离线解码退出 0 但报 error while decoding MB 14 74, bytestream -6 和 corrupt decoded frame。VLC 5 张抽帧可见故障前运动，迟显 5 次 17–84 ms，有音频迟到和 SetThumbNailClip 提示，退出 0。漂移 7 点，原始 11763 至 30329 ns、滤波 20486 至 30187 ns，伸缩 0 ppm。单核均值/峰值 109.12%/233.85%，RSS 45 点 13304→35688 KiB，图载荷峰 156137502 字节，8129 次预约与释放平衡，压力失败及 stalledIntervals 均 0，边 37/38 丢弃 18/200。该项未通过。

### 2026-12-29 D78、D80、D83、D84 剩余故障的处理边界

- [RFC 7798 §6](https://www.rfc-editor.org/rfc/rfc7798.html#section-6) 禁止把 48–63 直接交给解码器。[FFmpeg HEVC 解包](https://github.com/FFmpeg/FFmpeg/blob/master/libavformat/rtpdec_hevc.c#L209-L212) 将大于 50 的值判为数据错误。[GStreamer HEVC 解包](https://github.com/GStreamer/gstreamer/blob/main/subprojects/gst-plugins-good/gst/rtp/gstrtph265depay.c) 单独处理未实现的 PACI。51–63 走现有按时间戳隔离、重新等待干净随机访问点及连续异常合并，50 仍保留能力错误。不能把已识别的能力冲突、载荷身份、硬容量或驱动错误转为丢包。
- [RFC 6184 §5.4](https://www.rfc-editor.org/rfc/rfc6184.html#section-5.4) 要求忽略 0、30、31，包括聚合和分片内的保留 NAL。[§5.8](https://www.rfc-editor.org/rfc/rfc6184.html#section-5.8) 要求一条 FU 链连续。保留单元本身不作为画面或节拍证据，若打断有效 FU 则该在途 AU 已不完整，不能拼接两端。STAP-B、MTAP 和 FU-B 仍按未规划模式处理。探测与运行共用解析及边界语义。
- [FFmpeg RTP 重排](https://github.com/FFmpeg/FFmpeg/blob/master/libavformat/rtpdec.c#L843-L855) 和 [RTSP 等待](https://github.com/FFmpeg/FFmpeg/blob/master/libavformat/rtsp.c#L2376-L2385) 分别以队列和时限结束等待。[GStreamer rtpjitterbuffer](https://gstreamer.freedesktop.org/documentation/rtpmanager/rtpjitterbuffer.html) 在等待范围内重排，超过边界后报告丢失。协议未规定本机容量。套接字打开后，信令、节拍、独立显示首帧按与运行期一致的真实接收描述符容量规划包数，延迟取原启动等待合同。禁止把全部探测字节按最短 RTP 头折算的理论包数当作活动窗口。不提前使用尚未封存的最终时延，不扩大预算，也不绕过完整首帧和最终乱序校验。
- [GstBaseSink](https://gstreamer.freedesktop.org/documentation/base/gstbasesink.html#max-lateness) 及 [FFplay](https://github.com/FFmpeg/FFmpeg/blob/master/fftools/ffplay.c#L1742-L1749) 在提交显示前按播放进度丢弃过期帧。共享 HDMI 在帧率变换前分流，没有下一帧或完整时长，不能照搬时钟或推断结束时刻。仅在 planner 已授权缺口封存且同代已证实音频推进时，用同域显示点及现有丢帧阈值判定，按物理口另计丢弃与最大落后量。不得用本机到达时间替代显示时间，不跨代、不拦控制事件。
- 复用接收、准备、同步与显示工作线程和原有批处理。每输入一条在途 AU，原有负载信用、窗口、队列、超时、背压不变。只在现有短锁下复制边界，释放后再调用平台。每口固定统计，无额外像素复制或外部参数。Windows 与 Linux 共用策略，套接字与提交实现由现有平台适配器承担。先在 RKMPP 原规格复核损坏、短乱序、无后续关键帧、无损和重新入流。Windows 仍需同规格验证。

### 2026-12-29 RKMPP 损坏边界与显示提交复测版本

源码由 codex/hdmi-out 同步至 /home/tang/MediaTranscode，逐文件核对版本摘要。沿用 out/build/rk-release，8 核，依赖前缀 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46。产物为构建目录下的 media_transcode_realtime_video_cli 和 media_transcode_local_video_cli。

- 16:40:53 173a8107，核验 18 个变更文件，PID 321974。复核 D83/84 分包隔离、D80 启动窗口、D78 迟帧拦截。构建成功，实时 CLI SHA-256 为 54f4d59ed98aa98fbde4b352689c6d918841acd13eada20f48d02b0cff520fa1。
- 266/266，未发现 RPATH 或 RUNPATH。15 条弃用告警涉及 AudioCodecResolverNode 和 FFmpegCodecPixelFormatCapability 读取的 FFmpeg 能力字段。两名独立审查者均对 dc86d890..173a8107 的源码给出静态 PASS。显示拦截以提交前读到的进度为准，已进入驱动的帧无法撤回。

### 2026-12-29 RKMPP D85 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 360 帧 HEVC 类型 51 隔离与 CRA 恢复

使用 173a8107 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384–62387 各减 500 发往板机，模式 reserved。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63085 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd85-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd85- --scene-path=$CAPTURE_DIR rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200' -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62386?rtcpport=62387&pkt_size=1200'
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 按 D83 在第 360 帧将 62 01 00 改为 66 01 00，SSRC 752349556、序列 10980、时间戳 2613668826。FFmpeg 和转发退出 0，943 帧、视频 19591 包、AAC 676 包、各 5 个 RTCP。转发及两端四路摘要一致，抓包与套接字丢弃均 0。
- 16:50:40.100 报 HEVC RTP payload structure type is undefined，损坏 1，抑制 2 包，等待 136 个单元，跳过 4 个 RASL。42.383 收齐第 497 帧 CRA，42.384 清引用，42.492 硬解首帧，42.494 恢复格点 500。准入 802，解码、RGA 与编码各 800 个硬件帧，软件帧 0。A-1 等待 726 次，A-2 提交 386 次，均值 106.506 ms、P95 上界 160.432 ms、峰值 594.170 ms。两口 sealed_drops 均 0。显示帧边 37/38 丢弃 74/414，与相应尝试次数相加均为 800。
- 音频从序号 280 独立推进，缺帧期间提交 83 次。网络跳过格点、late_audio_head、未发布过期及发送超期均 0。TS/RTP 16235 报、RTCP 5，RTP 和 TS 连续。视频 800 帧，798 次步长 1500、一次 216000，实际最大间隔 2400.047 ms。AAC 735 个 PES，734 次步长均为 1920，最大间隔 41.583 ms。PCR 最长 93.200 ms。离线解码 800 帧退出 0。VLC 7 张抽帧可见前后动作变化，迟显 10 次 10–1421 ms，有 SetThumbNailClip 提示，退出 0。该项证实链路恢复，仍有视频空档。
- 漂移 15 点，原始 −6803 至 11905 ns、滤波 1582 至 4677 ns，伸缩 −2 至 0 ppm。停源后清退确认 7 项并等待下一代。调用方停止时两路 RawRtpInputNode 报 Cancelled，caller_stop 退出 0。单核均值/峰值 49.12%/176.41%，RSS 144 点 13500→36316 KiB，图载荷峰 15510044 字节，19751 次预约释放平衡，压力失败、workerErrors 均 0，stalledIntervals=3。保留 MPP client 12 及 cleaning misc group 提示。桌面恢复 4K30。

### 2026-12-29 RKMPP D86 RTP H.264 原流 8111 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，第 360 帧 H.264 保留类型中断 FU-A 后由相邻 IDR 恢复

使用 173a8107 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384–62387 各减 500 发往板机，模式 reserved。

```sh
vlc --extraintf=rc --rc-host=127.0.0.1:63086 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$CAPTURE_DIR/mtd86-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd86- --scene-path=$CAPTURE_DIR rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $RECEIVER --rtp-port 62020 --sdp $RUN.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $SOURCE -map 0:v:0 -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200' -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62386?rtcpport=62387&pkt_size=1200'
ffmpeg -hide_banner -nostdin -v warning -stats -i $RUN.ts -map 0:v:0 -map 0:a:0 -f null -
```

- 按 D84 在第 360 帧把 7c 01 86 改成 7e 01 86，SSRC 1673115294、序列 9651、时间戳 739906883。原片 943 帧，视频 14823 包、AAC 676 包、各 5 个 RTCP。发送与转发退出 0，四路转发记录和两端抓包摘要一致，内核及套接字丢弃均 0。
- 16:54:27.932 报 H264 reserved type interrupted FU-A，损坏 1，抑制 7 包。27.955 收齐相邻 IDR，27.956 清引用，27.966 硬解首帧。准入、解码、两个 RGA 分支、编码均 942 帧，软件帧 0。A-1 等待 884 次，A-2 提交 450 次，均值 63.952 ms、P95 上界 76.022 ms、峰值 795.920 ms。两口 sealed_drops 均 0。显示帧边 37/38 分别丢弃 58/492 帧。
- 网络 TS/RTP 18271 报、RTCP 5，RTP 和 TS 连续。视频 942 帧，940 次步长 1500、仅损坏处一次 3000，最大间隔 33.395 ms。AAC 736 个 PES，735 次步长均 1920，最大间隔 40.542 ms。PCR 最长 88.762 ms。late_audio_head、格点跳过、未发布过期及发送超期均 0。离线解码 942 帧退出 0。VLC 7 张抽帧显示动作在故障前后变化，迟显 5 次 17–84 ms，有 SetThumbNailClip 提示，退出 0。
- 漂移 15 点，原始 11763 至 30471 ns、滤波 20087 至 30187 ns，伸缩 −2 至 0 ppm。停源后清退确认 7 项并等待下一代，调用方停止时两路 RawRtpInputNode 报 Cancelled，caller_stop 退出 0。单核均值/峰值 48.14%/222.68%，RSS 138 点 13288→38296 KiB，图载荷峰 156114113 字节，23362 次预约释放平衡，压力失败、workerErrors 均 0，stalledIntervals=3。保留 MPP client 12 与 cleaning misc group 提示。桌面恢复 4K30。

### 2026-12-29 RKMPP D87 RTP HEVC 2560×1440p60 11531 kb/s → HDMI OUT 3840×2160p30 直显，未重编码、RC 不适用，第 2 帧缺包后恢复，收尾观测中断

使用 173a8107 与 D67 ffenv 正式路径的 FFmpeg 92aec19-mt-pps-cbr-0bba7904 和 MPP 560734e83-mt-async-reencode-thread-a8865b46，D46 水扇 HEVC 输入。临时转发模式 earlygap，源机回环 62384/62385 分别转到板机 61884/61885。直显无网络输出及 VLC，未要求现场操作。

```sh
$CLI --media-id hdmi-rtp-reg --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --progress-timeout-ms 12000 --no-audio --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 第 2 帧中段 FU 序号 2372、时间戳 3189670205、SSRC 1936490982 未转发。原始负载开头 62 01 01。943 帧，视频 19590 报、RTCP 5，转发和两端 SHA-256 均一致，仅缺该包，内核丢弃均 0，FFmpeg 与转发退出 0。第 247 帧前有 6248145 字节。
- 16:59:56.814 在 65 个待排序报超过 64 槽时识别缺口，记录 HEVC FU continuation without start。56.832 首次快照 321 报、1 处不连续，仅提交完整 IDR，prefix_drain_accepted=1、first_frame=1。17:00:00.730 由下一 CRA 清参考，00.832 硬解首帧。最后观测 HDMI 提交 347 次，均值 115.623 ms、P95 上界 165.675 ms、峰值 432.688 ms。
- 17:00:24.473 等待新输入。单核均值/峰值 10.59%/41.24%，RSS 152 点 3328→25508 KiB，最后观测压力失败、workerErrors 均 0，stalledIntervals=4。直显无音频漂移。监控连接中断，日志止于 17:00:33.507，无 end_reason 或 CLI 退出码。次日核查进程均已退出，桌面恢复 4K30。只证明启动和运行恢复，收尾未验，保留原 MPP client 12 提示。

### 2026-12-30 RKMPP D87A RTP HEVC 2560×1440p60 11531 kb/s → HDMI OUT 3840×2160p30 直显，未重编码、RC 不适用，第 2 帧丢包在原探测限额内启动并恢复

使用 173a8107 与 D67 ffenv 正式路径的 FFmpeg 92aec19-mt-pps-cbr-0bba7904 和 MPP 560734e83-mt-async-reencode-thread-a8865b46，D46 水扇 HEVC 输入。临时转发模式 earlygap，源机回环 62384/62385 分别转到板机 61884/61885。直显无网络输出及 VLC，未要求现场操作。

```sh
$CLI --media-id hdmi-rtp-reg --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --progress-timeout-ms 12000 --no-audio --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 复跑 D87。第 2 帧首个中段 FU 序列 1883、SSRC 2462510252、时间戳 695801755 未转发。原片派生流 943 帧，视频 19590 报、RTCP 5，转发与两端载荷摘要一致，仅缺该包，抓包与套接字无丢弃，FFmpeg、转发均退出 0。首个缺口在 4.312 ms，第 247 帧前 6248145 字节。
- 11:04:53.269 记录 window_exceeded，pending=65、window=64，HEVC FU continuation without start。53.287 首次快照 321 报、1 处不连续，提交完整首帧，prefix_drain_accepted=1、first_frame=1。53.520 运行图确认同一缺口，57.170 完整 CRA 清参考，57.287 硬解首帧。等待关键帧 244、跳过 RASL 4。未扩大 5000000 字节限额。
- 准入 694、硬解和 RGA 各 692，软件帧 0，drain_requests=0，尾差 2 帧仍待查。HDMI 接受 347 次，均值 100.808 ms、P95 上界 158.335 ms、峰值 475.822 ms，边 6 丢弃 345。无音频漂移。单核均值/峰值 10.46%/37.70%，RSS 143 点 13560→25236 KiB，图载荷峰 9670036 字节，8698 次预约释放平衡，压力失败和 workerErrors 均 0，stalledIntervals=3。停源后等待新输入，调用方停止时 RawRtpInputNode 报 Cancelled，caller_stop 退出 0。保留 MPP client 12 提示，桌面恢复 4K30。

### 2026-12-30 RKMPP D88 RTP HEVC 2560×1440p60 11531 kb/s → HDMI OUT 3840×2160p30 直显，未重编码、RC 不适用，相邻 FU 乱序未误报丢包，退出观测中断

使用 173a8107 与 D67 ffenv 正式路径的 FFmpeg 92aec19-mt-pps-cbr-0bba7904 和 MPP 560734e83-mt-async-reencode-thread-a8865b46，D46 水扇 HEVC 输入。临时转发模式 swap，源机回环 62384/62385 分别转到板机 61884/61885。直显无网络输出及 VLC，未要求现场操作。

```sh
$CLI --media-id hdmi-rtp-reg --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --progress-timeout-ms 12000 --no-audio --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 仅将第 2 帧的 1120 延至 1121 后发送，SSRC 1174624957、时间戳 3809334729。转发还原与原序 SHA-256 一致。收发两端均见 1119→1121→1120→1122，共 943 帧、视频 19591 包、RTCP 5，转发与两端线上摘要一致，内核与套接字丢弃均 0。FFmpeg、转发退出 0。
- 11:07:39.080 首次探测 259 报，提交 5 个单元，discontinuities=0、prefix_drain_accepted=0、first_frame=1。39.326 硬解首帧。重排缺口 0。末次观测提交 462 次，均值 100.562 ms、P95 上界 158.335 ms、峰值 342.205 ms。边 6 丢弃 479。无音频漂移。
- 11:08:03.414 之后两台主机的控制连接均关闭，未获得 CLI 退出记录。末次单核均值/峰值 18.95%/41.88%，RSS 110 点 13680→26328 KiB，压力失败、workerErrors 均 0，stalledIntervals=1。保留 MPP client 12 提示。重连核实本轮进程已退出并恢复 4K30 桌面，未计完整验收。

### 2026-12-30 RKMPP D88A RTP HEVC 2560×1440p60 11531 kb/s → HDMI OUT 3840×2160p30 直显，未重编码、RC 不适用，相邻 FU 乱序准入 943 帧及 BYE 后硬解尾差

使用 173a8107 与 D67 ffenv 正式路径的 FFmpeg 92aec19-mt-pps-cbr-0bba7904 和 MPP 560734e83-mt-async-reencode-thread-a8865b46，D46 水扇 HEVC 输入。临时转发模式 swap，源机回环 62384/62385 分别转到板机 61884/61885。直显无网络输出及 VLC，未要求现场操作。

```sh
$CLI --media-id hdmi-rtp-reg --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --progress-timeout-ms 12000 --no-audio --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 第 2 帧序号 3572 延至 3573 之后发送，SSRC 2052053554，时间戳 2714708820。源端还原摘要与原序一致。转发及两端线上摘要一致，视频 19591 包、943 帧、RTCP 5，未缺包。抓包与套接字丢弃均 0，FFmpeg、转发退出 0。
- 11:10:39.813 首次快照 259 报、提交 5 个单元，discontinuities=0、prefix_drain_accepted=0、first_frame=1。40.065 硬解首帧，PTS 2714701320。准入 943，损坏、弃置、抑制、重排缺口均 0。硬解、RGA 各 941，软件帧 0。HDMI 接受 462 次，均值 114.489 ms、P95 上界 163.578 ms、峰值 348.232 ms，边 6 丢弃 479。
- 最后一个 RTP 后 20.299 ms 收到同 SSRC 的 RTCP BYE。按显示顺序末三帧 PTS 为 2716111320、2716112820、2716114320。解码最后输出为其中第一帧，drain_requests=0。两帧尾差在无缺包时仍存在，需核查单路直显的代际排空。
- 停源后等待新输入，调用方停止时 RawRtpInputNode 报 Cancelled，caller_stop 退出 0。单核均值/峰值 11.53%/34.04%，RSS 149 点 3244→25664 KiB，图载荷峰 9674350 字节、11001 次预约释放平衡，压力失败与 workerErrors 均 0，stalledIntervals=4。无音频漂移。保留 MPP client 12 提示，桌面恢复 4K30。

### 2026-12-30 RKMPP D89 RTP HEVC 2560×1440p60 11531 kb/s → HDMI OUT 3840×2160p30 直显，未重编码、RC 不适用，首个 IDR 损坏且限额内无下一随机访问点的拒绝记录

使用 173a8107 与 D67 ffenv 正式路径的 FFmpeg 92aec19-mt-pps-cbr-0bba7904 和 MPP 560734e83-mt-async-reencode-thread-a8865b46，D46 水扇 HEVC 输入。临时转发模式 preflight，源机回环 62384/62385 分别转到板机 61884/61885。直显无网络输出及 VLC，未要求现场操作。

```sh
$CLI --media-id hdmi-rtp-reg --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --progress-timeout-ms 12000 --no-audio --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 第 1 帧中段 FU 从 62 01 14 改为 62 00 14，序号 201、SSRC 3778540842、时间戳 2235272774。943 帧、视频 19591 报、RTCP 5，转发与两端摘要相同，仅此一处非法头，序号连续，抓包内核丢弃均 0。FFmpeg 与转发退出 0。
- 11:13:20.845 保留 HEVC RTP payload NAL header is invalid。首个快照 271 报，第 300 次 3873 报，均无完整随机访问点，未提交访问单元，未排空，无首帧。第 247 帧前已有 6249345 字节。11:13:24.171 触及容量保护，实收 4935137/5000000 字节，保留 85777556/1015116486 字节，原错 AllocationFailed: raw RTP capture exhausted shared storage while a probe snapshot was retained。
- CLI 自行退出 1。41 次采样，累计单核峰值 20.8%，RSS 3240→25592 KiB，无运行图、HDMI 提交或漂移，未取得进程退出后的套接字丢弃计数。保留 MPP client 12 提示，桌面恢复 4K30。本负例证实损坏首帧未准入，不计为成功启动。

### 2026-12-30 RKMPP D90 RTP HEVC 2560×1440p60 11531 kb/s → HDMI OUT 3840×2160p30 直显，未重编码、RC 不适用，第 2 帧非法 TID 从完整 IDR 启动并恢复

使用 173a8107 与 D67 ffenv 正式路径的 FFmpeg 92aec19-mt-pps-cbr-0bba7904 和 MPP 560734e83-mt-async-reencode-thread-a8865b46，D46 水扇 HEVC 输入。临时转发模式 afterprime，源机回环 62384/62385 分别转到板机 61884/61885。直显无网络输出及 VLC，未要求现场操作。

```sh
$CLI --media-id hdmi-rtp-reg --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --progress-timeout-ms 12000 --no-audio --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 第 2 帧 FU 的 62 01 01 改为 62 00 01，SSRC 300321668、序列 1280、时间戳 612980082。943 帧、19591 报、RTCP 5，转发与两端摘要一致，仅此一处头错误，序号连续。抓包与套接字丢弃均 0，FFmpeg 和转发退出 0。
- 11:15:40.510 探测记录 HEVC RTP payload NAL header is invalid。40.594 首次快照 273 报，1 处不连续，提交完整 IDR，prefix_drain_accepted=1、first_frame=1。40.819 运行图隔离同一坏包，损坏 1，抑制 2，等待关键帧 244、跳过 RASL 4。44.562 收齐第 247 帧 CRA，44.563 清引用，44.673 硬解恢复首帧。5 MB 限额保持不变。
- 准入 694，硬解、RGA 各 692，软件帧 0，drain_requests=0。HDMI 提交 347，均值 112.718 ms、P95 上界 163.578 ms、峰值 364.612 ms，边 6 丢弃 345。无音频漂移。停源等待新输入，调用方停止时 RawRtpInputNode 报 Cancelled，caller_stop 退出 0。单核均值/峰值 9.63%/33.68%，RSS 154 点 13588→25012 KiB，图载荷峰 9670036 字节、8938 次预约释放平衡，压力失败与 workerErrors 均 0，stalledIntervals=4。保留 MPP client 12 提示，桌面恢复 4K30。尾差同 D88A。

### 2026-12-30 RKMPP D91 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，末段非法 TID 后按音频进度拦截陈旧显示帧

使用 173a8107 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384–62387 各减 500 发往板机，模式 last。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63091 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd91-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd91- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd91.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200' -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62386?rtcpport=62387&pkt_size=1200'
```

- 按 D78 在第 826 帧将 62 01 00 改为 62 00 00，SSRC 154494111、序号 19196、时间戳 3475316060。943 帧、视频 19591 报、AAC 676 报、各 5 个 RTCP，转发与两端四路摘要相同，三处抓包及套接字丢弃 0。FFmpeg、转发退出 0。
- 11:18:44.512 报 HEVC RTP payload NAL header is invalid，损坏 1，抑制 7 包，等待 117 个单元。最后 CRA 在第 747 帧，之后无干净恢复点。准入、硬解和显示 RGA 均 825，网络 RGA 和编码 824，软件帧 0。46.539 双轨封存，46.544 跳过已封存格点。两显示口各拦截 1 帧，相对音频封存边界迟 1354 ms。A-1 等待 753 次，A-2 提交 397 次，均值 109.984 ms、P95 上界 163.578 ms、峰值 571.964 ms，未再出现 D78 的 2088.874 ms 迟交。边 37/38 分别丢弃 71/427。
- 缺帧期 66 次音频提交，跳过 1 个视频格点，late_audio_head、未发布过期及发送超期均 0。TS/RTP 16801 报、RTCP 5，序号及 TS 连续。视频 824 帧、823 次步长均 1500，最大间隔 26.363 ms。AAC 735 个 PES、734 次步长均 1920，最大间隔 36.602 ms，PCR 最长 89.185 ms。离线解码 824 帧退出 0。VLC 生成 7 张抽帧，抽看 6 张可见运动后尾部画面停留，迟显 18 次 8–1488 ms，解码晚帧丢弃提示 39 次、缓冲迟到丢弃 22 次，另有 faad、D3D11、SetThumbNailClip 提示，退出 0。网络时间戳连续不能证明接收端流畅。
- 漂移 15 点，原始 −6803 至 11905 ns、滤波 1582 至 4677 ns、伸缩 −2 至 0 ppm。47.127 清退确认 7 项。调用方停止时两路 RawRtpInputNode 报 Cancelled，caller_stop 退出 0。单核均值/峰值 57.65%/183.67%，RSS 127 点 13376→36344 KiB，图载荷峰 15528114 字节、19560 次预约释放平衡，压力失败及 workerErrors 均 0，stalledIntervals=2。桌面恢复 4K30。

### 2026-12-30 RKMPP D92 RTP H.264 原流 8111 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，插入保留单元且不破坏合法分片的对照

使用 173a8107 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384–62387 各减 500 发往板机，模式 ignored。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63092 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd92-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd92- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd92.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $WATERFAN -map 0:v:0 -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200' -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62386?rtcpport=62387&pkt_size=1200'
```

- 水扇 H.264 原片，SSRC 1736435959。首个 STAP-A 混入保留单元，另在第 2、120、240、360、480、600 帧插入 7 报共 31 字节，含类型 0/30/31、保留类型 FU-A、仅保留单元的 STAP-A 和位于有效单元后的 marker。同步修正 4 个 SR 的计数。视频 14830 报、943 个 marker，音频 676 报，两路各 5 个 RTCP，转发及两端四路摘要相同，三处抓包及套接字丢弃 0，转发和 FFmpeg 退出 0。
- 准入、硬解、两路 RGA、编码各 943，软件帧、损坏、抑制、等待关键帧、无单元 marker、过期、超期及封存迟交均 0，排空 1 次。A-1 等待 877 次，A-2 提交 450 次，均值 68.538 ms、P95 上界 79.692 ms、峰值 784.467 ms，边 37/38 丢弃 66/493。11:22:26.445 收齐 7 项清退确认，随后等待新源。
- TS/RTP 18304 报、RTCP 5，RTP 及 TS 连续，视频 943 帧、942 次步长均 1500、最大间隔 35.409 ms，AAC 736 个 PES、735 次步长均 1920、最大间隔 44.599 ms，PCR 最长 88.705 ms。离线解码 943 帧退出 0。VLC 生成 17 张抽帧，抽看 6 张前段运动、停源后尾画面停留，迟显 5 次 12–79 ms，另有 faad、D3D11、SetThumbNailClip 和音频上采样提示，退出 0。
- 漂移 15 点，原始 11763–30471 ns、滤波 20087–30187 ns、伸缩 −2 至 0 ppm。含停源等待，单核均值/峰值 12.55%/207.25%，RSS 554 点 13520→36712 KiB，图载荷峰 156148979 字节，30303 次预约释放平衡，workerErrors、压力失败均 0，stalledIntervals=27。调用方停止时两路 RawRtpInputNode 报 Cancelled，CLI 退出 0，桌面恢复 4K30。

### 2026-12-30 RKMPP D93 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，原始 HEVC 双轨无注入对照

使用 173a8107 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384–62387 各减 500 发往板机，模式 clean。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63093 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd93-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd93- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd93.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200' -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62386?rtcpport=62387&pkt_size=1200'
```

- 水扇 HEVC 对照片未改包。943 帧、视频 19591 报、音频 676 报、各 5 个 RTCP，转发与两端四路摘要相同，三处抓包及套接字丢弃 0，转发、FFmpeg 退出 0。
- 准入、硬解、两路 RGA 和编码均 943，排空 1 次，软件帧、损坏、关键帧等待、缺帧补偿、封存迟交、未发布过期、发送超期均 0。11:27:35.394 收齐 7 项清退确认。A-1 等待 864 次，A-2 提交 456 次，均值 107.418 ms，P50/P95/P99 上界 101.188/164.626/167.772 ms，峰值 569.756 ms，边 37/38 丢弃 79/487。
- TS/RTP 18942 报、RTCP 5，序号与 TS 连续。视频 943 帧、942 次步长均 1500、最大间隔 36.467 ms，AAC 735 个 PES、734 次步长均 1920、最大间隔 40.200 ms，PCR 最长 86.691 ms。离线解码 943 帧退出 0。VLC 生成 7 张抽帧，抽看 6 张可见运动和尾部停留，迟显 5 次 10–77 ms，另有 faad、D3D11、SetThumbNailClip 和音频上采样提示，退出 0。
- 漂移 15 点，原始 −9070 至 9638 ns、滤波 −686 至 2410 ns、伸缩 −2 至 0 ppm。单核均值/峰值 63.58%/204.26%，RSS 122 点 13344→35632 KiB，图载荷峰 15940814 字节，21063 次预约释放平衡，workerErrors、压力失败均 0，stalledIntervals=2。调用方停止时两路 RawRtpInputNode 报 Cancelled，CLI 退出 0，桌面恢复 4K30。此结果证明双轨路径可排空，单路直显另验。

### 2026-12-30 RKMPP D94 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，连续五帧损坏复测

使用 173a8107 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384–62387 各减 500 发往板机，模式 burst。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63094 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd94-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd94- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd94.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200' -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62386?rtcpport=62387&pkt_size=1200'
```

- 水扇 HEVC 第 360–364 帧的 FU 中片依次注入 TID 零、禁止位置位、起止位同时置位、类型不符、空负载，SSRC 3890864181，序号 11511/11514/11518/11555/11560。943 帧、视频 19591 报、AAC 676 报、各 5 个 RTCP，转发与两端四路摘要相同。三处抓包及套接字丢弃 0，转发、FFmpeg 退出 0。
- 11:30:13.698 首报 HEVC RTP payload NAL header is invalid。损坏 5 个单元，抑制 47 包，等待 132 个单元。15.987 收齐第 497 帧 CRA，清理解码引用，16.089 交付恢复首帧，跳过 4 个 RASL。准入 802、硬解、两路 RGA、编码各 800，软件帧 0，正常排空 1 次。A-1 等待 725 次，A-2 提交 386 次，均值 107.829 ms、P50/P95/P99 上界 101.188/163.578/189.792 ms、峰值 569.138 ms，边 37/38 丢弃 75/414。
- 缺帧期间音频独立提交 83 次，跳格、late_audio_head、封存迟交、未发布过期和发送超期均 0。TS/RTP 16235 报、RTCP 5，序号及 TS 连续。视频 800 帧，798 次步长 1500、一次 216000，恢复间隔 2400.078 ms。AAC 735 个 PES，734 次步长均 1920，最大间隔 35.545 ms。PCR 最长 92.522 ms。离线解码 800 帧退出 0。VLC 生成 7 张抽帧，抽看 6 张可见恢复后动作变化，迟显 10 次 10–1422 ms，另有 faad、D3D11、SetThumbNailClip 和音频上采样提示，退出 0。持续运行和视频无停顿是两项不同指标。
- 漂移 15 点，原始 −9070 至 9638 ns、滤波 −686 至 2410 ns、伸缩 −2 至 0 ppm。11:30:24.111 收齐 7 项清退确认，随后调用方停止，两路 RawRtpInputNode 报 Cancelled，CLI 退出 0。单核均值/峰值 60.02%/183.33%，RSS 123 点 13256→37680 KiB，图载荷峰 16005624 字节，19324 次预约释放平衡，workerErrors、压力失败均 0，stalledIntervals=2，桌面恢复 4K30。

### 2026-12-30 RKMPP D95 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，坏包恢复后重换 SSRC

使用 173a8107 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384–62387 各减 500 发往板机，模式 tid + clean。同一 CLI 下执行两次下列 FFmpeg 命令，第一段结束后等待 8 秒。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63095 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd95-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd95- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd95.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200' -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62386?rtcpport=62387&pkt_size=1200'
```

- 视频 SSRC 524220316、3718164514 各 19591 报、943 帧，音频 2172258625、2234633934 各 676 报，RTCP 合计 20 报。按各 SSRC 核对无断号。第一段第 360 帧序号 10736、时间戳 778057231 的 FU 中片 62 01 00 改为 62 00 00，第二段不改。转发与两端四路摘要相同，三处抓包及套接字丢弃 0。FFmpeg 两次和转发均退出 0。
- 11:33:01.548 报 HEVC RTP payload NAL header is invalid，03.828 收齐 CRA，03.932 硬解交付恢复首帧。损坏 1、抑制 2 包、等待 136 个单元、跳过 4 个 RASL，恢复 1 次。11.961 第一代清退，19.567 第二代拿到完整关键帧，35.899 第二代清退，两次均 7 项确认。准入 1745、硬解、两路 RGA、编码均 1743，排空 2 次，软件帧 0。A-1 等待 1624 次，A-2 提交 843 次，均值 99.682 ms、P50/P95/P99 上界 93.323/162.529/196.084 ms、峰值 591.470 ms，封存迟交 0，边 37/38 丢弃 119/900。
- TS/RTP 16235+18942 报、RTCP 5+5，RTP 序号连续。第一段视频 800 帧，损坏区间 2399.963 ms、PTS 跨 216000，缺帧音频提交 83 次。第二段视频 943 帧，942 次步长均 1500，最长间隔 26.866 ms。两段各 735 个 AAC PES，段内步长均 1920，最长间隔 37.003/35.010 ms。跳格、late_audio_head、过期和超期均 0。换源视频、音频、PCR 间隔 8245.077/8285.781/8202.186 ms，段内 PCR 最长 88.247 ms。PID 0/256/257/258 各一次计数重置，含第 16238 报 PID 257 仅 PCR 包逐包检查均有不连续标识。离线解码 1743 帧退出 0。
- VLC 生成 13 张抽帧，抽看 6 张可见两段运动。迟显 15 次 12–7259 ms，缓冲迟到丢弃 1 次，4 个 PID 提示不连续，libdvbpsi 报两次 PSI 连续计数错误，另有 faad、D3D11、SetThumbNailClip 和上采样提示，退出 0。两代漂移各 15 点，原始均 −6803 至 11905 ns、滤波 1582 至 4677 ns、伸缩 −2 至 0 ppm。单核均值/峰值 61.48%/179.17%，RSS 213 点 9100→36884 KiB，图载荷峰 16005624 字节，39882 次预约释放平衡，workerErrors、压力失败均 0，stalledIntervals=3。调用方停止，两路 RawRtpInputNode 报 Cancelled，CLI 退出 0，桌面恢复 4K30。

### 2026-12-30 RKMPP D96 RTP H.264 原流 8111 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，H.264 原片无注入对照

使用 173a8107 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384–62387 各减 500 发往板机，模式 clean。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63096 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd96-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd96- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd96.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $WATERFAN -map 0:v:0 -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200' -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62386?rtcpport=62387&pkt_size=1200'
```

- 指定水扇 H.264 原片，未改包。943 帧，视频 14823 报、AAC 676 报、各 5 个 RTCP。转发与两端四路摘要相同，三处抓包和套接字丢弃 0，FFmpeg、转发退出 0。
- 准入、硬解、两路 RGA 和编码均 943，排空 1 次，软件帧、损坏、关键帧等待、封存迟交、补偿、过期与发送超期均 0。A-1 等待 905 次，A-2 提交 451 次，均值 64.173 ms、P50/P95/P99 上界 58.720/75.497/145.752 ms、峰值 759.919 ms。边 37/38 丢弃 38/492。11:37:32.416 收齐 7 项清退确认。
- TS/RTP 18304 报、RTCP 5，序号及 TS 连续。视频 943 帧、942 次步长均 1500，最大间隔 26.577 ms。AAC 736 个 PES、735 次步长均 1920，最大间隔 36.483 ms，PCR 最长 87.984 ms。离线解码 943 帧退出 0。VLC 生成 7 张抽帧，抽看 6 张可见运动和尾部停留，迟显 5 次 11–78 ms，另有 faad、D3D11、SetThumbNailClip 和上采样提示，退出 0。
- 漂移 15 点，原始 11763–30471 ns、滤波 20087–30187 ns、伸缩 −2 至 0 ppm。单核均值/峰值 64.37%/210.31%，RSS 124 点 3252→36340 KiB，图载荷峰 156132212 字节，22630 次预约释放平衡，压力失败、workerErrors 均 0，stalledIntervals=2。调用方停止，两路 RawRtpInputNode 报 Cancelled，CLI 退出 0，桌面恢复 4K30。

### 2026-12-30 RKMPP D97 RTP HEVC 2560×1440p60 11531 kb/s → HDMI OUT 3840×2160p30 直显，未重编码、RC 不适用，无注入对照复现 BYE 后硬解少两帧

使用 173a8107 与 D67 ffenv 正式路径的 FFmpeg 92aec19-mt-pps-cbr-0bba7904 和 MPP 560734e83-mt-async-reencode-thread-a8865b46，D46 水扇 HEVC 输入。临时转发模式 clean，源机回环 62384/62385 分别转到板机 61884/61885。直显无网络输出及 VLC，未要求现场操作。

```sh
$CLI --media-id hdmi-rtp-reg --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --progress-timeout-ms 12000 --no-audio --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 未改包，SSRC 304772365，19591 个 RTP 序号连续、943 个 marker、943 个独立时间戳、RTCP 5，转发与两端双路摘要一致，抓包与套接字丢弃 0。FFmpeg、转发均退出 0。11:39:48.691 首次探测 259 报，提交 5 个单元，首帧可用。
- 最后一个视频包后 20.197 ms 收到匹配的 RTCP BYE。显示顺序末三个 PTS 为 1138210080、1138211580、1138213080。准入与送解均 943，损坏、抑制、乱序缺口均 0，最后送解 1138211580、最后交付 1138210080，drain_requests=0，硬解及 RGA 各 941 帧，软件 0。与 D88A 相同，未注入乱序仍少两帧。A-2 提交 462 次，均值 107.920 ms、P50/P95/P99 上界 105.906/159.384/161.481 ms、峰值 327.799 ms，边 6 丢弃 479，显示边计数只能解释 941 帧。
- 11:40:16.529 等待输入，调用方停止时 RawRtpInputNode 报 Cancelled，caller_stop 退出 0。单核均值/峰值 12.46%/34.41%，RSS 143 点 3244→26748 KiB，图载荷峰 9674350 字节，10805 次预约释放平衡，压力失败和 workerErrors 均 0，stalledIntervals=3。纯视频无 A/V 漂移。已恢复桌面 4K30。

### 2026-12-30 RKMPP D98 RTP HEVC 2560×1440p60 11531 kb/s → HDMI OUT 3840×2160p30 直显，未重编码、RC 不适用，同进程两次无损输入仍跳过第二段完整 IDR

使用 173a8107 与 D67 ffenv 正式路径的 FFmpeg 92aec19-mt-pps-cbr-0bba7904 和 MPP 560734e83-mt-async-reencode-thread-a8865b46，D46 水扇 HEVC 输入。临时转发模式 clean，源机回环 62384/62385 分别转到板机 61884/61885。直显无网络输出及 VLC，未要求现场操作。 同一 CLI 执行两次下列 FFmpeg 命令，首段结束后等待 8 秒，第二段不修改。

```sh
$CLI --media-id hdmi-rtp-reg --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --progress-timeout-ms 12000 --no-audio --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 两次发送与转发均退出 0。SSRC 1211503916、1357634936 各 19591 个 RTP，逐源无断号，各 943 个 marker 和 943 个独立时间戳，各 5 个 RTCP，匹配 BYE 在末包后 10.201/20.169 ms。转发与两端双路摘要相同。板机入口 captured 39192、received by filter 39193，内核丢弃 0。按端口的 20317→3079 跨 SSRC，源抓包与套接字丢弃 0。
- 首段 11:42:06.133 交付首帧，停源后 A-2 提交停在 462。第二段首个 SR 与首个 RTP 抓包时间相同，11:42:29.761 记录 generation=1 的时钟依据。IDR 时间戳 3964302029，序号 3079–3329，4.161 ms 内收齐。33.819 才从第 247 帧 CRA（3964677029）接入，距新源首包 4057.846 ms。33.820 清旧参考，33.932 交付恢复首帧，34.003 显示恢复。
- 时钟等待 1 包、抑制 250 包、关键帧等待 245 个单元、跳过 4 个 RASL，损坏和弃置均 0。准入与送解 1636，硬解和 RGA 各 1632，软件帧 0，drain_requests=0。A-2 累计提交 808 次，均值 115.664 ms、P50/P95/P99 上界 112.198/165.675/167.772 ms、峰值 332.419 ms，边 6 丢弃 824。两段累计仍差 4 帧，不能归结为网络丢包。
- 11:42:57.600 等待输入，调用方停止时 RawRtpInputNode 报 Cancelled，caller_stop 退出 0。单核均值/峰值 13.68%/38.71%，RSS 220 点 13484→25112 KiB，图载荷峰 9674350 字节，18928 次预约释放平衡，压力失败和 workerErrors 均 0，stalledIntervals=5。纯视频无 A/V 漂移，已恢复桌面 4K30。

### 2026-12-30 RKMPP D99 HDMI IN 1920×1080p60 → HDMI OUT 3840×2160p30 + RTP H.264 1920×1080p60 CBR 12000 kb/s，第 56 项接收准备中止

使用 173a8107 与 D67 默认配套库。SSH 终端在 SDP 校验值首行折行，接收准备中止，未启动 VLC 或水扇播放，只捕获源电脑桌面。事后按两行各 32 位传回摘要，已核对原文件和本地副本 SHA-256 相同。

```sh
/usr/bin/v4l2-ctl -d /dev/video11 --query-dv-timings --get-dv-timings -C power_present
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd99.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd99.h264 -map 0:v:0 -f null -
```

- 入口 1080p60、A-1 离线、A-2 4K30。V4L2 采集 838 帧，0–837 连续。A-1 等待 703 次，A-2 提交 419 次，均值 54.321 ms、P95 上界 59.507 ms、峰值 60.076 ms。边 10/11 丢弃 134/417。硬件编码 769，软件帧 0。出口 RTP 8994 报，收发两端均无断号，最大发送间隔 26.601 ms，最大 NAL 66959 字节，提交报文合计 8999，发送超期 0。离线解码 769 帧退出 0，保留 MPP client 12 driver is not ready 提示。
- CLI 单核均值/峰值 35.48%/47.57%，RSS 50 点 3372→28888 KiB，图载荷峰 20795183 字节，3264 次预约释放平衡，工作线程错误、压力失败及 stalledIntervals 均 0，纯视频无 A/V 漂移。调用方中止，CaptureInputNode 报 Cancelled: FFmpegNodeRuntime output channel closed，caller_stop 退出 0，桌面恢复 4K30。接收抓包按命令行与 PID 定向停止，退出 −1。

### 2026-12-30 RKMPP D99A HDMI IN 1920×1080p60 → HDMI OUT 3840×2160p30 + RTP H.264 1920×1080p60 CBR 12000 kb/s，第 56 项双端发送及接收复核

使用 173a8107 与 D67 的 ffenv 默认库 560734e83-mt-async-reencode-thread-a8865b46、92aec19-mt-pps-cbr-0bba7904。独立电脑以 1080p60 桌面 HDMI 输出，水扇原片 5 次独立播放，每次结束后间隔 8 秒。CLI 仅视频，A/V 漂移不适用。VLC 打开板机生成且核对摘要的 SDP。FFmpeg 仅读取停机后按序重组的发送数据。

```sh
/usr/bin/v4l2-ctl -d /dev/video11 --query-dv-timings --get-dv-timings -C power_present
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd99a.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63099 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd99a-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd99a- --scene-path=$OUT file:///$OUT/mtd99a.sdp
runuser -u firefly -- env DISPLAY=:0 XDG_RUNTIME_DIR=/run/user/$(id -u firefly) mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --no-audio $WATERFAN
ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd99a.h264 -map 0:v:0 -f null -
```

- 水扇五次播放退出均 0，播放器报告 VDPAU 后端库不可用。V4L2 采集 17361 帧无断序，A-1 离线，A-2 提交 8625 次，均值 54.368 ms、P95 上界 60.817 ms、峰值 477.644 ms，边 10/11 丢弃 1815/8735。编码 DRM PRIME 17291 帧、软件帧 0。播放结束后测试控制延迟，桌面保护先行触发，11:52:13 已见 LightDM 启动，11:53:38 CLI 才结束，最终桌面 4K30。不能据提交数断言后段可见，也不把峰值归因于桌面。
- 发送抓包 288.211 秒内 RTP 224811 报，序号连续，最大间隔 50.071 ms，17291 个时间戳及 marker，最大 NAL 148179 字节。提交合计 224879 报，would_block、超期及取消积压均 0。Windows 仅覆盖前 180.762 秒，153094 报无断号，两端捕获内核丢包数均 0。离线解码 17291 帧退出 0，保留 MPP client 12 driver is not ready 提示。
- VLC 留下 89 张抽帧，可见水扇运动与桌面，迟到 11 次 10–33 ms、buffer deadlock prevented 2 次，另有 D3D11 纹理切片与缩略图告警。CLI 单核均值/峰值 37.25%/55.32%，RSS 975 点 11700→28992 KiB，图载荷峰 20906715 字节，89725 次预约释放平衡，压力失败、workerErrors、stalledIntervals 均 0。caller_stop 退出 0。未做现场热插拔。

### 2026-12-30 RKMPP D100 HDMI IN 1920×1080p60 → HDMI OUT 3840×2160p30 + RTP HEVC 1920×1080p60 CBR 12000 kb/s，第 57 项双端发送及接收复核

使用 173a8107 与 D67 的 ffenv 默认库 560734e83-mt-async-reencode-thread-a8865b46、92aec19-mt-pps-cbr-0bba7904。独立电脑以 1080p60 桌面 HDMI 输出，水扇原片 5 次独立播放，每次结束后间隔 8 秒。CLI 仅视频，A/V 漂移不适用。VLC 打开板机生成且核对摘要的 SDP。FFmpeg 仅读取停机后按序重组的发送数据。

```sh
/usr/bin/v4l2-ctl -d /dev/video11 --query-dv-timings --get-dv-timings -C power_present
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd100.sdp --video-codec hevc --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63100 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd100-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd100- --scene-path=$OUT file:///$OUT/mtd100.sdp
runuser -u firefly -- env DISPLAY=:0 XDG_RUNTIME_DIR=/run/user/$(id -u firefly) mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --no-audio $WATERFAN
ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd100.h265 -map 0:v:0 -f null -
```

- 水扇五次播放退出均 0，播放器报告 VDPAU 后端库不可用。V4L2 采集 9650 帧、0–9649 连续，A-1 离线，A-2 提交 4825 次，均值 57.724 ms、P95 上界 66.585 ms、峰值 71.614 ms，边 10/11 丢弃 1551/4824。编码 DRM PRIME 9581 帧、软件帧 0。
- 发送与接收各捕获 124530 个 RTP 包，序号 0–58993 经一次回绕，两侧无断号、抓包内核丢包均 0。发送/接收最大间隔 35.611/32.215 ms。发送端 9581 个时间戳及 marker、80 个 IDR，最大 NAL 118667 字节。合计提交 124569 报，would_block 和超期均 0。离线重组解码 9581 帧退出 0，保留 MPP client 12 driver is not ready 提示。
- VLC 48 张抽帧中确认水扇动作变化，迟到 12 次 10–116 ms，另有 D3D11 纹理、表面尺寸及缩略图告警。CLI 单核均值/峰值 36.65%/53.61%，RSS 544 点 11812→29240 KiB，图载荷峰 20837888 字节，42532 次预约释放平衡，压力失败、workerErrors、stalledIntervals 均 0。主动停止时 CaptureInputNode 报 Cancelled: FFmpegNodeRuntime output channel closed，caller_stop 退出 0，桌面恢复 4K30。未做现场热插拔。

### 2026-12-30 RKMPP D101 HDMI IN 1920×1080p60 → HDMI OUT 3840×2160p30 + RTSP Publish H.264 1920×1080p60 CBR 12000 kb/s，第 62 项发布与转发逐帧复核

使用 173a8107 与 D67 的 ffenv 默认库 560734e83-mt-async-reencode-thread-a8865b46、92aec19-mt-pps-cbr-0bba7904。独立电脑以 1080p60 桌面 HDMI 输出，水扇原片 5 次独立播放，每次结束后间隔 8 秒。CLI 仅视频，A/V 漂移不适用。VLC 通过 MediaMTX v1.22.1 接收，核对发布及播放连接。FFmpeg 仅读取停机后按序重组的发送数据。

```sh
/usr/bin/v4l2-ctl -d /dev/video11 --query-dv-timings --get-dv-timings -C power_present
$MTX/mediamtx $MTX/hdmi.yml
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --progress-timeout-ms 12000 --output rtsp://127.0.0.1:8554/hdmi --video-codec h264 --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63101 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd101-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd101- --scene-path=$OUT --rtsp-tcp rtsp://$BOARD:8554/hdmi
runuser -u firefly -- env DISPLAY=:0 XDG_RUNTIME_DIR=/run/user/$(id -u firefly) mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --no-audio $WATERFAN
ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd101.h264 -map 0:v:0 -f null -
```

- 水扇五次播放退出均 0，播放器报告 VDPAU 后端库不可用。V4L2 采集 9273 帧、0–9272 连续，A-1 离线，A-2 提交 4637 次，均值 47.006 ms、P95 上界 48.234 ms、峰值 70.801 ms。边 9/10 丢弃 340/4634。编码 DRM PRIME 9272 帧、软件帧 0，编码包入出 9271/9271。
- MediaMTX 记录 1472 > 1452，重新分包并换 SSRC。回环发布/到播放器的网卡出站分别捕获 21286/30696 个 TCP 包，抓包内核丢弃均 0。重组后分别 135407/131114 个 RTP 包，序号均连续，最大发送间隔 74.882/75.896 ms。发布端 9271 帧，相邻时间戳 9269 次差 1500、一次差 6000，最大 NAL 131012 字节。离线解码 9271 帧退出 0，保留 MPP client 12 driver is not ready 提示。
- 12:03:19 发布、12:03:27 加入，按 RTP 时间戳与逐 VCL NAL 类型、字节数和 SHA-256 对齐。转发 8756 帧恰好覆盖发布帧 516–9271，无缺口或内容差异。发布末包到对应转发首包按抓包时间计算，中位 0.551 ms、P95 1.627 ms、峰值 19.628 ms。服务器本轮未报丢弃，不抹除此前丢弃 144 的记录。
- VLC 49 张抽帧确认水扇动作变化。播放中 7 次迟到 8–44 ms，buffer deadlock prevented 2 次，另有 D3D11 纹理和缩略图告警。停源提示 no data received in 10s 后另有 5 次迟到 9399–9459 ms。CLI 单核均值/峰值 24.73%/33.86%，RSS 521 点 13368→25696 KiB，图载荷峰 20734842 字节，37452 次预约释放平衡，压力失败、workerErrors、stalledIntervals 均 0。主动停止时 VideoEncodeNode 报载荷等待取消，CaptureInputNode 报输出通道关闭，caller_stop 退出 0，桌面恢复 4K30。未做现场热插拔。

### 2026-12-30 RKMPP D102 HDMI IN 1920×1080p60 → HDMI OUT 3840×2160p30 + RTSP Publish HEVC 1920×1080p60 CBR 12000 kb/s，第 63 项水扇播放前预检中止

使用 173a8107 与 D67 的 ffenv 默认库 560734e83-mt-async-reencode-thread-a8865b46、92aec19-mt-pps-cbr-0bba7904。仅采集信号源桌面 1080p60，预检过程返回的文本被截断，未启动水扇播放器。CLI 仅视频，A/V 漂移不适用。VLC 通过 MediaMTX v1.22.1 接收，核对发布及播放连接。FFmpeg 仅读取停机后按序重组的发送数据。

```sh
/usr/bin/v4l2-ctl -d /dev/video11 --query-dv-timings --get-dv-timings -C power_present
$MTX/mediamtx $MTX/hdmi.yml
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --progress-timeout-ms 12000 --output rtsp://127.0.0.1:8554/hdmi --video-codec hevc --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63102 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd102-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd102- --scene-path=$OUT --rtsp-tcp rtsp://$BOARD:8554/hdmi
ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd102.h265 -map 0:v:0 -f null -
```

- 预检仅保留末 1254 个字符，进程号被截为 94，未通过身份核对。已按启动时完整 PID 297294 核对程序后停止，桌面恢复 4K30。保留校验并扩大观测窗口后再试。
- V4L2 连续 1773 帧，A-1 离线，A-2 提交 886 次，均值 55.318 ms、P95 上界 56.623 ms、峰值 73.370 ms。边 9/10 丢弃 242/886。编码 DRM PRIME 1773 帧、软件帧 0。发布/转发 14429/10394 个 RTP，序号连续，抓包内核丢弃均 0，服务器从 1472 重新分包至 1452 字节。转发 1274 帧逐 VCL 对齐发布帧 500–1773。发布端离线解码 1773 帧退出 0，保留 MPP client 12 driver is not ready 提示。
- VLC 7 张抽帧仅见桌面，buffer deadlock prevented 2 次，D3D11 纹理、表面及缩略图告警，停源提示 10 秒无数据后 5 次迟到 9367–9432 ms。CLI 单核均值/峰值 23.89%/29.95%，RSS 102 点 13284→26984 KiB，图载荷峰 20774885 字节，7334 次预约释放平衡，压力失败、workerErrors、stalledIntervals 均 0。caller_stop 退出 0，本轮不计通过。

### 2026-12-30 RKMPP D102A HDMI IN 1920×1080p60 → HDMI OUT 3840×2160p30 + RTSP Publish HEVC 1920×1080p60 CBR 12000 kb/s，第 63 项接收进程核对中止

使用 173a8107 与 D67 的 ffenv 默认库 560734e83-mt-async-reencode-thread-a8865b46、92aec19-mt-pps-cbr-0bba7904。仅采集信号源桌面 1080p60，接收安全检查误用已退出的旧进程号，未启动水扇播放器。CLI 仅视频，A/V 漂移不适用。VLC 通过 MediaMTX v1.22.1 接收，核对发布及播放连接。FFmpeg 仅读取停机后按序重组的发送数据。

```sh
/usr/bin/v4l2-ctl -d /dev/video11 --query-dv-timings --get-dv-timings -C power_present
$MTX/mediamtx $MTX/hdmi.yml
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --progress-timeout-ms 12000 --output rtsp://127.0.0.1:8554/hdmi --video-codec hevc --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63102 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd102a-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd102a- --scene-path=$OUT --rtsp-tcp rtsp://$BOARD:8554/hdmi
ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd102a.h265 -map 0:v:0 -f null -
```

- VLC 被上轮预检命令中的旧 PID 误判为未就绪。事后按实际 PID、命令行与控制端口核对退出，桌面恢复 4K30。后续只从新进程取 PID，并独立检查停止与桌面恢复结果。
- V4L2 连续 1593 帧，A-1 离线，A-2 提交 796 次，均值 55.503 ms、P95 上界 56.623 ms、峰值 74.149 ms。边 9/10 丢弃 254/795。编码 DRM PRIME 1592 帧、软件帧 0。发布/转发 RTP 13383/9272，序号连续，两侧抓包内核丢弃均 0，网卡抓包 2511、过滤器接收 2513。重新分包后 1074 帧逐 VCL 对齐发布帧 519–1592。发布离线解码 1592 帧退出 0，保留 MPP client 12 driver is not ready 提示。
- VLC 6 张抽帧仅见桌面，buffer deadlock prevented 2 次，D3D11 纹理、表面及缩略图告警，停源提示 10 秒无数据后 5 次迟到 9361–9426 ms。CLI 单核均值/峰值 24.11%/29.79%，RSS 92 点 13280→26896 KiB，图载荷峰 20757810 字节，6410 次预约释放平衡，压力失败、workerErrors、stalledIntervals 均 0。主动停止时 CaptureInputNode 报输出通道关闭，caller_stop 退出 0，不计通过。

### 2026-12-30 RKMPP D102B HDMI IN 1920×1080p60 → HDMI OUT 3840×2160p30 + RTSP Publish HEVC 1920×1080p60 CBR 12000 kb/s，第 63 项发布与转发逐帧复核

使用 173a8107 与 D67 的 ffenv 默认库 560734e83-mt-async-reencode-thread-a8865b46、92aec19-mt-pps-cbr-0bba7904。独立电脑以 1080p60 桌面 HDMI 输出，水扇原片 5 次独立播放，每次结束后间隔 8 秒。CLI 仅视频，A/V 漂移不适用。VLC 通过 MediaMTX v1.22.1 接收，核对发布及播放连接。FFmpeg 仅读取停机后按序重组的发送数据。

```sh
/usr/bin/v4l2-ctl -d /dev/video11 --query-dv-timings --get-dv-timings -C power_present
$MTX/mediamtx $MTX/hdmi.yml
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type hdmi --input /dev/video11 --output-layout separate --output-transport rtsp --progress-timeout-ms 12000 --output rtsp://127.0.0.1:8554/hdmi --video-codec hevc --rc cbr --bitrate 12000 --width 1920 --height 1080 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63102 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd102b-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd102b- --scene-path=$OUT --rtsp-tcp rtsp://$BOARD:8554/hdmi
runuser -u firefly -- env DISPLAY=:0 XDG_RUNTIME_DIR=/run/user/$(id -u firefly) mpv --no-config --fs --hwdec=auto --no-terminal --no-osc --osd-level=0 --no-audio $WATERFAN
ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd102b.h265 -map 0:v:0 -f null -
```

- 水扇五次播放退出均 0，播放器报告 VDPAU 后端库不可用。V4L2 连续 9290 帧，A-1 离线，A-2 提交 4645 次，均值 52.130 ms、P50/P95/P99 上界 55.575/59.507/60.817 ms、峰值 79.928 ms。边 9/10 丢弃 954/4644。编码输入 DRM PRIME 9290 帧、软件帧 0，编码包入队 9289。
- 发布/转发抓包 19667/28413 个 TCP 包，重组后 122229/119628 个 RTP 包，抓包内核丢弃和 RTP 断号均 0，最大间隔 50.453/78.236 ms。发布 9289 帧、相邻时间戳差均为 1500，最大 NAL 142819 字节。发布离线解码 9289 帧退出 0，保留 MPP client 12 driver is not ready 提示。
- 12:15:26 发布、12:15:34 加入。MediaMTX 把 1472 字节 RTP 包重新分包至不超过 1452 字节并换 SSRC。按 RTP 时间戳、VCL NAL 类型、大小及 SHA-256 核对，转发 8794 帧对应发布帧 496–9289，无内容变化或中间缺帧。发布末包到对应转发首包的抓包时间差中位 0.492 ms、P95 1.358 ms、峰值 45.422 ms。本轮服务器未报丢弃，此前的 51 次丢弃仍保留。
- VLC 49 张抽帧确认水扇动作变化，播放中迟到 10/13 ms，buffer deadlock prevented 2 次，另有 D3D11 纹理、表面及缩略图告警。停源提示 10 秒无数据后另有 5 次迟到 9373–9439 ms。CLI 单核均值/峰值 24.61%/34.22%，RSS 522 点 3300→25728 KiB，图载荷峰 20770643 字节，37922 次预约释放平衡，压力失败、workerErrors、stalledIntervals 均 0。主动停止时 VideoEncodeNode 报载荷等待取消，caller_stop 退出 0，桌面恢复 4K30。未做现场热插拔。

### 2026-12-30 RKMPP D103 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，第 15 项双段无损对照复现换源首帧和排空缺口

使用 173a8107 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384/62385 各减 500 发往板机，模式 clean + clean。 同一 CLI 下执行两次下列 FFmpeg 命令，间隔 8 秒，第二段无注入。 仅视频，A/V 漂移不适用。停机后重组 TS 并执行 ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd103.ts -map 0:v:0 -f null -。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63103 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd103-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd103- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd103.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 水扇 HEVC 两次发送，SSRC 2112093402、3821912870 各 19591 个 RTP、943 个 marker 和独立时间戳、5 个 RTCP，分别在尾包后 20.188/20.237 ms 收到 BYE。无注入、逐源无断号，转发器和两端双路摘要相同，两次 FFmpeg 和转发退出 0，三处抓包及套接字丢弃均 0。
- 第二段首包与 SR 同时，IDR 序号 1721–1971、时间戳 2793985265，17.603 ms 收齐。等待时钟证据 1 包、抑制 250 包、等关键帧 245 单元、跳过 4 个 RASL，损坏和弃置均 0。12:23:21.947 从第 247 帧 CRA（2794360265）接入，距新源首包 4058.950 ms，22.057 交付恢复首帧。准入 1636、硬解及源 RGA 各 1632，drain_requests=0，软件帧 0。A-1 离线，A-2 接受 805 次且全部缺接收时间，无法量化显示延迟，边 16/17 丢弃 96/827。
- 编码支路 RGA、硬编、离线解码各 1593，分段 902/691，首段起始帧差与解码器尾差另核。TS/RTP 31717 报、RTCP 15，序号及 TS 连续，PCR 最大间隔 91.518 ms，超期 0。PTS 1591 次差 1500、一次差 1114500，恢复 PES 为非 IDR，发送间隔 12382.191 ms。离线 FFmpeg 报时间戳跳变 12366666 µs 及 MPP client 12 driver is not ready，退出 0。VLC 13 张抽帧可见运动，迟到 11 次 8–11407 ms，另有纹理及缩略图告警。
- 12:23:45.826 等待输入，主动停止时 RawRtpInputNode 报 Cancelled，caller_stop 退出 0。单核均值/峰值 32.22%/86.60%，RSS 235 点 6192→31940 KiB，图载荷峰 15238650 字节，31672 次预约释放平衡，压力失败、workerErrors 均 0，stalledIntervals=5。已恢复桌面 4K30，本轮不计通过。

### 单视频 RTP 成员离开与后继接入

D97、D98、D103 在完整原包、匹配 BYE 下每段少两帧，换源还跳过了完整 IDR。单视频接收时钟路径立即失效旧成员，既未通知解码器排空，又在首次时钟证据前抑制了后继分片。D103 在并行 TS/RTP 输出复现。该问题与 D49 的非法载荷分开处理。

- [RFC 3550 §6.2](https://www.rfc-editor.org/rfc/rfc3550.html#section-6.2) 说明 BYE 后仍可能到达旧包。[GStreamer RTPSession](https://github.com/GStreamer/gstreamer/blob/main/subprojects/gst-plugins-good/gst/rtpmanager/rtpsession.c#L4328-L4334) 记录成员离开，[rtpbin](https://gstreamer.freedesktop.org/documentation/rtpmanager/rtpbin.html#rtpbin::on-bye-ssrc) 按 SSRC 通知。这里沿用已规划的接收重排时限与两路采集水位，拒绝用新的固定等待时长推断会话结束。
- [GstVideoDecoder drain](https://gstreamer.freedesktop.org/documentation/video/gstvideodecoder.html#GstVideoDecoderClass::drain) 支持后续继续输入。按 [libavcodec 收发契约](https://ffmpeg.org/doxygen/trunk/group__lavc__encdec.html) 在同一包 FIFO 排入解码器局部边界，发送空包，取完延迟帧至 EOF，重置 codec 后再取后继包。控制只到解码器，保留 HDMI 扫描、编码器、网络会话与连续时间轴。
- planner 区分同步绑定、接收时钟包消费及有准备资源的单视频解码。仅第三种启用局部排空。共享音视频保留组仲裁与有序清理，合成保持原时钟域。复用输入和解码任务，已有捕获线程、批次租约、准备环及载荷预算不扩容。已交付的帧仍由下游持有，背压按原通道等待。
- 仅匹配且有效的首次离开冻结截止时间。等已捕获的旧包、重排和完整单元处理完，丢弃残缺尾组，保留有界后继并按原接收时间回放，从可独立解码点恢复。身份冲突、容量耗尽、驱动失败保留显式错误。记录代号、截止、解码排空、换代首帧与输出计数。接收、调度与 libavcodec 节点跨平台共用，Windows 仍需同规格验证。

### 单视频 RTP 换源边界复核

两名独立审查者对 173a8107..e940575d 均给出静态 FAIL。两者认可局部排空、包 FIFO 背压、解码器重用及有界接收主路径，指出以下三项共用代码风险。分别用两次水扇实流验证。

- 前后源交叠。保留原始收包时间用于测量。参考 [GStreamer concat 的段基准调整](https://github.com/GStreamer/gstreamer/blob/main/subprojects/gstreamer/plugins/elements/gstconcat.c#L400-L460)，按已播放区间上界接续有序后继，保留真正的正向时间间隔。同批等时与后继先到均需覆盖。
- [RFC 3550 §6.2.1](https://www.rfc-editor.org/rfc/rfc3550.html#section-6.2.1) 提及 BYE 后的迟到数据。复用 [附录 A.1](https://www.rfc-editor.org/rfc/rfc3550.html#appendix-A.1) 和 [GStreamer RTPSource](https://github.com/GStreamer/gstreamer/blob/main/subprojects/gst-plugins-good/gst/rtpmanager/rtpsource.c#L1272-L1315) 的连续序号验证，单个旧包不能抢占后继。同一 SSRC 合法重启时保留首包。证据、候选存储与控制等待有界。
- 旧尾部超窗缺口。[GStreamer jitterbuffer](https://gstreamer.freedesktop.org/documentation/rtpmanager/rtpjitterbuffer.html) 对迟到与丢失作有限等待。BYE 已由协议确认时，旧代缺口仍需报告，残缺单元不能交付，成员只允许退场一次。保留错误类型与发送方身份校验。
- Linux 同次接收可共用观测时刻，Windows 每项单独记录。两端复用接收水位与批次交接，需防较晚批次越过另一通道已观测、尚未发布的 BYE。D103 并行显示缺少入口时间另查。

### 2026-12-30 12:35:16 RKMPP e940575d 构建

为复核 D97、D98、D103 单视频成员离开时的接收、排空和换源，将 codex/hdmi-out e940575d 的变更同步至 .229 原工程 /home/tang/MediaTranscode，逐文件校对同步前后 SHA-256。使用 mtenv、ffenv 及 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 399715，211/211 退出 0。该目录 media_transcode_realtime_video_cli 的 SHA-256 为 79cad6bf5519c7c3f3bd327b0e2a65aaa8d6f2082199a4c0b2299492b61cd9ef，未发现 RPATH 或 RUNPATH。12 条告警来自 AudioCodecResolverNode 读取弃用的 FFmpeg 音频能力字段。本次仅构建 RKMPP。

### 2026-12-30 RKMPP D104 RTP HEVC 2560×1440p60 11531 kb/s → HDMI OUT 3840×2160p30 直显，未重编码、RC 不适用，第 10 项双段换源首个 IDR 接入且两次排空

使用 e940575d 与 D67 ffenv 正式路径的 FFmpeg 92aec19-mt-pps-cbr-0bba7904 和 MPP 560734e83-mt-async-reencode-thread-a8865b46，D46 水扇 HEVC 输入。临时转发模式 clean，源机回环 62384/62385 分别转到板机 61884/61885。直显无网络输出及 VLC，未要求现场操作。 同一 CLI 执行两次下列 FFmpeg 命令，首段结束后等待 8 秒，第二段不修改。

```sh
$CLI --media-id hdmi-rtp-reg --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --progress-timeout-ms 12000 --no-audio --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- FFmpeg 两次及转发均退出 0。SSRC 1543939974、3092544599 各 19591 包、943 个 marker、5 个 RTCP，逐源序号连续。双端抓包与转发器摘要一致，抓包与套接字丢弃为 0。BYE 分别滞后尾包 20.311/9.926 ms，重排时限 20.21056 ms，水位越过截止 0.105/0.115 ms。
- 12:43:27.432、51.364 分别在准入 943/1886 后排空，drain_requests=2。第二段 IDR 序号 1705–1955，时间戳 2560167169，首末包相距 4.219 ms。35.683 准入，35.696 解码器返回首帧。接收间隔 8293.005214 ms，PTS 2630216812→2630963183。等待时钟、等待关键帧、抑制、损坏及弃置均 0。硬解和 RGA 均 1886 帧，无软件帧。D98 的迟至 CRA 才接入与尾部缺帧均未复现。
- A-2 提交 935 次，边 6 丢弃 951。从接收到屏幕提交均值 114.324 ms，P50/P95/P99 上界 111.673/165.675/168.821 ms，峰值 335.763 ms。12:44:03.552 等待输入，调用方停止时 RawRtpInputNode 报 Cancelled，caller_stop 退出 0。保留 MPP client 12 driver is not ready 提示。
- 单核均值/峰值 15.15%/38.30%，RSS 227 点 2464→25116 KiB，图载荷峰 9674350 字节，21028 次预约释放平衡，压力失败和 workerErrors 均 0，stalledIntervals=4。无音频，已恢复 4K30 桌面。额外观察命令首次误传数字已重查，停机后一轮辅助抓包解析的 PID 输出被截断，已重跑并核对无残留。仅作诊断，未目视，不计整项通过。

### 2026-12-30 RKMPP D105 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，第 15 项解码首尾齐全，分发和交付数量仍有差异

使用 e940575d 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384/62385 各减 500 发往板机，模式 clean + clean。 同一 CLI 下执行两次下列 FFmpeg 命令，间隔 8 秒，第二段无注入。 仅视频，A/V 漂移不适用。停机后重组 TS 并执行 ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd105.ts -map 0:v:0 -f null -。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63105 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd105-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd105- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd105.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 两次 FFmpeg 与转发均 0，SSRC 1421678750、593203957 各 19591 个 RTP、943 个 marker、5 个 RTCP。逐源不断号，三处摘要相同，抓包与套接字丢弃均 0。BYE 分别在最后一包后 20.106/20.108 ms 到达，重排时限 20.149368 ms。第二段 IDR 序号 3903–4153，时间戳 3304081054，首末包相距 4.120 ms。12:47:27.395 准入、27.413 首帧，接收间隔 8272.043185 ms，PTS 696129392→696873876。
- 两次排空，准入、硬解及源 RGA 各 1886，等待时钟、等待关键帧、抑制、损坏和弃置均 0。D103 丢首个 IDR 与尾帧缺失均未复现。A-1 离线，A-2 提交 933 次，全部缺接收时间。边 16/17 丢弃 168/953。边 9/10 均收发 1886，分发后边 11 收发 1850，均未报队列丢弃。首次解码 PTS 694716392，编码支路首个硬件传递 PTS 694771892，差 37 个帧周期，首帧差异发生在该支路帧率转换之前。
- 支路 RGA 与硬编均 1849，软件帧 0。TS/RTP 36646 报、RTCP 15，序号及 TS 连续，PCR 最大间隔 89.437 ms，超期和未发布超时为 0。PES 与离线解码各 1847 帧（906+941）。1844 次 PTS 增量 1500，907 号非 IDR 跨段增量 744000，发包间隔 8266.697 ms。915 号 IDR 增量 2699，间隔 30.040 ms。分发、编码与发送帧差待查。离线 FFmpeg 退出 0，保留 MPP client 12 driver is not ready 提示。VLC 14 张场景帧中抽查 6 张可见动作变化，迟到 10 次 11–7287 ms，另有纹理及缩略图告警。
- 12:47:55.322 等待输入，停止时 RawRtpInputNode 报 Cancelled，caller_stop 退出 0。单核均值/峰值 36.35%/92.15%，RSS 230 点 13412→32024 KiB，图载荷峰 15284493 字节，36109 次预约与释放平衡，压力失败、workerErrors 均 0，stalledIntervals=4。桌面已恢复 4K30。未目视拔插，本轮不计整项通过。

### 2026-12-30 RKMPP D106 RTP HEVC 2560×1440p60 11531 kb/s → HDMI OUT 3840×2160p30 直显，未重编码、RC 不适用，第 10 项换源交叠导致时间轴退出

使用 e940575d 与 D67 ffenv 正式路径的 FFmpeg 92aec19-mt-pps-cbr-0bba7904 和 MPP 560734e83-mt-async-reencode-thread-a8865b46，D46 水扇 HEVC 输入。临时转发模式 overlap，源机回环 62384/62385 分别转到板机 61884/61885。直显无网络输出及 VLC，未要求现场操作。 同一 CLI 执行两次下列 FFmpeg 命令。保留首段的最后一个 RTP 包和 BYE，第二段开始时先发首段 BYE，再发第二段原始 SR 与完整 IDR，紧接着释放首段尾包。两次 FFmpeg 之间不额外等待。

```sh
$CLI --media-id hdmi-rtp-reg --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --progress-timeout-ms 12000 --no-audio --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 保留 A 的末包 19997 与 BYE，发送顺序为 A 的 BYE、B 首个 IDR、A 末包。FFmpeg 两次及转发均 0，SSRC 3458641702、799574561 各 19591 报、943 marker、5 个 RTCP。逐源均不断号，转发与两端摘要相同，抓包丢弃 0。
- 板机抓包中 B 首帧序号 3998–4248，时间戳 1351905542，末包在 BYE 后 19.415 ms。A 末包在 BYE 后 19.528 ms，晚于 B 首帧 113 µs，仍在 20.111804 ms 窗内。12:50:56.093 冻结边界，56.096 排空 943，最后 PTS 1095974635。56.099 准入 B 的完整关键帧，随后 RawRtpInputNode 及 worker 报 InvalidArgument: Video generation has no forward ingress interval，CLI 自行退出 1。准入计数 944，损坏、弃置及等待时钟均 0。
- 中止时 A-2 接受 464 次，未取得最终图报告和退出后的套接字丢弃。RSS 80 点 3256→26440 KiB，进程累计单核最高 17.8%，无音频。保留 MPP client 12 driver is not ready，桌面恢复 4K30。该项失败。

### 2026-12-30 RKMPP D107 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，第 15 项退场后单个旧尾包重放导致新源失败

使用 e940575d 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384/62385 各减 500 发往板机，模式 stale + clean。 同一 CLI 执行两次下列 FFmpeg 命令。首段 BYE 后等 4 秒重复发送首段最后一个 RTP 包一次，再等 4 秒开始第二段。 仅视频，A/V 漂移不适用。停机后重组 TS 并执行 ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd107.ts -map 0:v:0 -f null -。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63107 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd107-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd107- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd107.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 两次原视频各 19591 个 RTP、943 个 marker、5 个 RTCP，FFmpeg 与转发均退出 0。两路发送、接收和转发摘要一致，抓包丢弃均 0。SSRC 2866892884 末包序号 23226、时间戳 1550029404，20.100 ms 后 BYE。首代正常排空 943 帧，重排时限 20.154127 ms。BYE 后 4152.023 ms 重放该包，12:53:41.028 却被识别为第二代并报 HEVC FU continuation without start。再过 4094.162 ms SSRC 1501004747 新源完整首个 IDR 的第一个包抵达，立即触发 Unsupported: RTP source identity changed; shared playback session requires replanning，CLI 退出 1。重放的旧包提前认领了空闲身份。
- 准入 943，损坏和抑制各 1。A-1 等待，A-2 提交 460 次均缺入口时间，边 16/17 丢弃 69/483。TS/RTP 发出 17743 报、RTCP 6，RTP/TS 连续，PES 904 帧且 PTS 步长均为 1500，PCR 最大间隔 94.242 ms。停机后 FFmpeg 解码 904 帧退出 0。VLC 20 张场景帧抽查可见运动，迟到 5 次 11–78 ms，保留纹理及缩略图告警。
- 单核均值/峰值 44.69%/88.89%，RSS 104 点 3392→32592 KiB，峰 32640 KiB。图载荷峰 15270154 字节，17111 次预约与释放平衡，压力失败、发送超时均 0，workerErrors=3，stalledIntervals=1。桌面恢复 4K30，未拔插，复现失败路径。

### 2026-12-30 RKMPP D108 RTP HEVC 2560×1440p60 11531 kb/s → HDMI OUT 3840×2160p30 直显，未重编码、RC 不适用，第 10 项已离开成员超窗尾部丢包触发重复退场

使用 e940575d 与 D67 ffenv 正式路径的 FFmpeg 92aec19-mt-pps-cbr-0bba7904 和 MPP 560734e83-mt-async-reencode-thread-a8865b46，D46 水扇 HEVC 输入。临时转发模式 tailgap，源机回环 62384/62385 分别转到板机 61884/61885。直显无网络输出及 VLC，未要求现场操作。 同一 CLI 执行两次下列 FFmpeg 命令。首段仅删去倒数第 66 至倒数第 2 共 65 个连续 RTP 包，保留最后一包到 BYE 后发出，第二段不修改。

```sh
$CLI --media-id hdmi-rtp-reg --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --progress-timeout-ms 12000 --no-audio --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 两次 FFmpeg 和转发均退出 0。SSRC 499430270 仅删除序号 23228–23292，收到 19526 包、933 个 marker，尾包 23293 在 BYE 后 2.109 ms 到达。第二段 SSRC 2808969766 完整 19591 包、943 个 marker。每段各 5 个 RTCP，逐源仅有注入的缺口，转发与两端摘要相同，抓包丢弃 0。
- 12:59:18.983 重排截止，记录 first_missing=23228、resumed=23293、pending=1、window=64。缺口超窗触发 generation_before=0 generation_after=1。18.984 仍尝试封存冻结的旧代，RawRtpInputNode 报 InvalidArgument: RTP member retirement requires its exact frozen member and closing reason，CLI 自行退出 1，第二段不能播放。准入 932，抑制 1，损坏和弃置计数 0。
- 中止时 A-2 接受 458 次，入口至提交均值 99.206 ms、P95 桶上界 157.287 ms、最大 323.478 ms。RSS 78 点 13940→26736 KiB，进程累计单核最高 18.3%，无音频，未获得最终图报告及退出后的套接字丢弃。桌面恢复 4K30，复现失败路径。

### 第二轮退场复核与后续取证

两位审查者对 b7b3c752 静态复审均为 FAIL。D106–D108 所示条件已有对应修改，仍须实测，继续核对以下边界。

- 乱序跨套接字。沿用 [FFmpeg framesync](https://ffmpeg.org/doxygen/trunk/framesync_8c_source.html) 的最早时间优先和[多输入水位](https://nightlies.apache.org/flink/flink-docs-stable/docs/concepts/time/)的最小边界。采集线程可在标记到达后、持锁发布前被抢占。Linux 同批同戳，Windows 在单批内也可能跨过另一路的 BYE。按对侧已发布与在途最早观测交付批次前缀，限时等待且停止可唤醒。保留原接收区和背压，前缀和余段均释放后才能复用。
- 同 SSRC 连续旧尾包。按 [RFC 3550 §6.2.1](https://www.rfc-editor.org/rfc/rfc3550.html#section-6.2.1)、[GStreamer 已输出序号检查](https://github.com/GStreamer/gstreamer/blob/main/subprojects/gst-plugins-good/gst/rtpmanager/gstrtpjitterbuffer.c#L3355-L3379) 和 [WebRTC PacketBuffer](https://webrtc.googlesource.com/src/+/refs/heads/main/modules/video_coding/packet_buffer.cc#81) 分开验证重复与重启。保留重排窗口内的报文标识，按已规划容量计费，候选首包复用重排所有权。时限沿用发送报告超时，允许音频包间隔长于乱序容限。
- 复合 BYE 与新旧同源时间交叠。按 [RFC 3550 §6.4.1](https://www.rfc-editor.org/rfc/rfc3550.html#section-6.4.1) 对照发送报告 NTP、RTP 时间戳与累计报文和字节数。核验旧 BYE 的重复证据、新报告的计数起点及旧尾帧的组装归属。无充分区分证据时不推测重启，不放宽时钟回退或 PT 冲突检查。

### 2026-12-30 13:03:27 RKMPP b7b3c752 构建

为复核 D106 交叠时间轴、D107 重复尾包与 D108 已退场成员的超窗尾部缺口，将 codex/hdmi-out b7b3c752 的变更同步至 .229 原工程 /home/tang/MediaTranscode，逐文件校对同步前后 SHA-256。使用 mtenv、ffenv 及 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 495545，179/179 退出 0。该目录 media_transcode_realtime_video_cli 的 SHA-256 为 a313254032f5b875cfec4cc05185c351bb587c1f4a037f2dfcaa147854928109，未发现 RPATH 或 RUNPATH。3 条弃用告警来自 FFmpegCodecPixelFormatCapability.h 读取 AVCodec::pix_fmts。仅在 RKMPP 编译。

### 2026-12-30 RKMPP D109 RTP HEVC 2560×1440p60 11531 kb/s → HDMI OUT 3840×2160p30 直显，未重编码、RC 不适用，第 10 项新段首帧与旧段尾包同戳接续

使用 b7b3c752 与 D67 ffenv 正式路径的 FFmpeg 92aec19-mt-pps-cbr-0bba7904 和 MPP 560734e83-mt-async-reencode-thread-a8865b46，D46 水扇 HEVC 输入。临时转发模式 overlap，源机回环 62384/62385 分别转到板机 61884/61885。直显无网络输出及 VLC，未要求现场操作。 同一 CLI 执行两次下列 FFmpeg 命令。保留首段的最后一个 RTP 包和 BYE，第二段开始时先发首段 BYE，再发第二段原始 SR 与完整 IDR，紧接着释放首段尾包。两次 FFmpeg 之间不额外等待。

```sh
$CLI --media-id hdmi-rtp-reg --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --progress-timeout-ms 12000 --no-audio --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 两次 FFmpeg 和转发均退出 0。SSRC 275199898、3265591613 各 19591 个 RTP 包、943 个 marker、5 个 RTCP，逐源连续，三处摘要相同，抓包和套接字丢弃均 0。首段 BYE 后 6.157 ms，第二段 IDR 末包 810 与首段尾包 20454 同戳，仍在 20.100533 ms 重排窗口内。
- 13:10:31.562 排空 943 帧，31.566 准入新 IDR，接收间隔 0，PTS 4028390942→4028392442，31.573 返回首帧。两次局部排空，准入、硬解和 RGA 各 1886，软件帧、损坏、抑制和关键帧等待均 0。A-2 提交 934 次，边 6 丢弃 952。接收到提交均值 109.047 ms，P95 桶上界 165.675 ms，最大 343.563 ms。
- 单核均值/峰值 17.76%/42.78%，RSS 195 点 13688→25552 KiB。图载荷峰 9674350 字节，20381 次预约释放平衡，压力失败和 workerErrors 均 0，stalledIntervals=3。无音频，13:10:59.404 等待输入，caller_stop 退出 0，桌面恢复 4K30。未目视拔插，负间隔仍待重测。

### 2026-12-30 RKMPP D110 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，第 15 项单个旧尾包重放复核

使用 b7b3c752 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384/62385 各减 500 发往板机，模式 stale + clean。 同一 CLI 执行两次下列 FFmpeg 命令。首段 BYE 后等 4 秒重复发送首段最后一个 RTP 包一次，再等 4 秒开始第二段。 仅视频，A/V 漂移不适用。停机后重组 TS 并执行 ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd110.ts -map 0:v:0 -f null -。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63110 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd110-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd110- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd110.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 两段各 19591 个 RTP 包、943 个 marker、5 个 RTCP，另重放 SSRC 1564134952 末包 23678 一次，后继 SSRC 14485367。两次 FFmpeg 和转发均 0，三处摘要一致，抓包及套接字丢弃均 0。restart_probes=1、confirmed_restarts=0，两次排空，准入、硬解、源 RGA 均 1886，无损坏、抑制、关键帧等待。13:16:41.767 新 IDR 准入，41.784 返回首帧，D107 的身份变更失败未复现。
- A-1 离线，A-2 提交 933，均缺入口时间。边 16/17 丢弃 179/953。支路 RGA 和硬编各 1849，软件帧 0。TS/RTP 36726 报，RTP 与 TS 序号连续，PCR 最大间隔 88.824 ms。PES 与离线解码 1844 帧（906+938），FFmpeg 退出 0。907、915、932 号帧 PTS 增量 745500、5413、3535，其他 1840 次为 1500。VLC 14 张场景帧抽查 6 张可见动作变化，迟到 10 次 15–7301 ms，保留纹理与缩略图告警。
- 单核均值/峰值 36.07%/89.84%，RSS 237 点 13508→32288 KiB，图载荷峰 15324704 字节，36027 次预约释放平衡，压力失败、workerErrors、发送超期均 0，stalledIntervals=5。13:17:09.728 等待输入，停止时接收取消，caller_stop 退出 0，桌面恢复 4K30。未拔插，编码与发送帧差仍待核对。

### 2026-12-30 RKMPP D112 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，第 15 项连续旧尾包重放误判重启

使用 b7b3c752 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384/62385 各减 500 发往板机，模式 stale + clean。 同一 CLI 执行两次下列 FFmpeg 命令。首段 BYE 后等 4 秒重复发送首段最后两个连续 RTP 包各一次，再等 4 秒开始第二段。 仅视频，A/V 漂移不适用。停机后重组 TS 并执行 ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd112.ts -map 0:v:0 -f null -。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63112 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd112-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd112- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd112.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 两次 FFmpeg 各 19591 个视频包、943 个 marker，转发重放 SSRC 3062081841 的 21461、21462 两包，时间戳均为 767178272。入口 39184 个 RTP、10 个 RTCP，抓包丢弃 0。首段排空 943 帧，restart_probes=2、confirmed_restarts=1。13:20:30.802 新源到达后报 Unsupported: RTP source identity changed; shared playback session requires replanning，CLI 退出 1。连续旧包误通过重启检查。
- A-2 提交 461 次，均缺入口时间。边 16/17 丢弃 69/482。TS/RTP 17741 报，RTP 与 TS 连续，PCR 最大间隔 86.123 ms，PES 和离线 FFmpeg 解码均为 904 帧，退出 0。VLC 9 张场景帧抽查 6 张可见首段运动，迟到 5 次 11–78 ms，另有纹理和缩略图告警。
- 单核均值/峰值 41.90%/85.56%，RSS 114 点 13372→31976 KiB，峰 32672 KiB，图载荷峰 15283168 字节，17225 次预约释放平衡，压力失败 0，workerErrors=3，stalledIntervals=1。桌面恢复 4K30。未拔插，本次复现失败。

### 2026-12-30 13:22:58 RKMPP 3119b031 构建

为复核 D112 连续两个已交付 RTP 尾包重放误判重启，将 codex/hdmi-out 3119b031 的变更同步至 .229 原工程 /home/tang/MediaTranscode，逐文件校对同步前后 SHA-256。使用 mtenv、ffenv 及 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 574351，178/178 退出 0。该目录 media_transcode_realtime_video_cli 的 SHA-256 为 672c45e2b03ef18ac6e3f33874b74e5df6bac67477c541faadfbd3ef49f32ee2，未发现 RPATH 或 RUNPATH。3 条告警均为 FFmpegCodecPixelFormatCapability.h 使用已弃用 AVCodec::pix_fmts。仅在 RKMPP 编译。

### 2026-12-30 RKMPP D117 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，第 15 项连续双旧尾包隔离复核

使用 3119b031 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384/62385 各减 500 发往板机，模式 stale + clean。 同一 CLI 执行两次下列 FFmpeg 命令。首段 BYE 后等 4 秒重复发送首段最后两个连续 RTP 包各一次，再等 4 秒开始第二段。 仅视频，A/V 漂移不适用。停机后重组 TS 并执行 ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd117.ts -map 0:v:0 -f null -。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63117 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd117-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd117- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd117.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 两次 FFmpeg 与转发均退出 0。两段各 19591 个 RTP、943 个 marker、5 个 RTCP，另重放 SSRC 3635272983 的序号 23285、23286，时间戳同为 3473882032。入口 39184 个 RTP、10 个 RTCP，三处摘要一致，抓包和套接字丢弃均 0。retired_duplicates=2，restart_probes=0，confirmed_restarts=0。13:30:32.729 新 SSRC 1664016597 首个 IDR 准入，32.746 返回首帧。两次排空，准入和 DRM PRIME 硬解均 1886，损坏、抑制及关键帧等待均 0。D112 的误重启和退出未复现。
- A-1 离线，A-2 提交 933，全部缺入口时间。边 16/17 丢弃 142/953。硬件传递和硬编输入各 1849，软件帧、上传及下载均 0。13:30:32.865–38.242 输出 2 的编码分发边 19 六次满队列（7/7），均记录 media=unaccepted，随后各有一次恢复 IDR 被接纳。TS 交付 1835 个访问单元，发送端 would_block、deadline_misses、expired_unpublished_access_units 均 0。14 帧差异发生在硬编输入至 TS 交付间，现有日志不能逐帧归因。
- TS/RTP 36433 报，RTP 与 TS 连续，PCR 最大间隔 93.409 ms。帧 907 跨段间隔 8300.028 ms，段内另有 6 处 PTS 步长偏离 1500。离线 FFmpeg 解码 1835 帧（906+929）退出 0。VLC 14 张场景帧抽查 6 张可见运动，迟到 10 次 10–7319 ms，保留纹理和缩略图告警。
- 单核均值/峰值 35.79%/90.81%，RSS 238 点 9004→32116 KiB。图载荷峰 15329123 字节，35889 次预约释放平衡，压力失败和 workerErrors 均 0，stalledIntervals=5。13:31:00.676 等待输入，停止时接收取消，caller_stop 退出 0。桌面已恢复 4K30。未拔插，本轮只确认双旧包隔离。

### 2026-12-30 RKMPP D116 RTP HEVC 2560×1440p60 11531 kb/s → HDMI OUT 3840×2160p30 直显，未重编码、RC 不适用，第 10 项同源重启后重放原复合离开报告触发时钟回退

使用 3119b031 与 D67 ffenv 正式路径的 FFmpeg 92aec19-mt-pps-cbr-0bba7904 和 MPP 560734e83-mt-async-reencode-thread-a8865b46，D46 水扇 HEVC 输入。临时转发模式 oldBye，源机回环 62384/62385 分别转到板机 61884/61885。直显无网络输出及 VLC，未要求现场操作。 同一 CLI 执行两次下列 FFmpeg 命令。两次 FFmpeg 均指定 -ssrc 32598001，独立随机初始序号与时间戳。 第二段第 360 个 marker 后重放首段最后一份原始 SR/SDES/BYE 复合包一次。

```sh
$CLI --media-id hdmi-rtp-reg --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --progress-timeout-ms 12000 --no-audio --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -ssrc 32598001 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 两段 SSRC 32598001，各 19591 个 RTP、943 个 marker，转发与 FFmpeg 均 0。入口 39182 个 RTP、11 个 RTCP，抓包丢弃 0。首段结束报告与第二段第 360 个 marker 后重放的 60 字节复合包 SHA-256 均为 3e783354783868cfb1c609c991f457872bfd40868cbd7e778f48b9d1d8337764，相隔 14.201245 秒。
- 13:34:33.856 排空首段 943 帧，42.103 新段首个 IDR 准入，42.117 返回首帧。restart_probes=2，confirmed_restarts=1，准入 1302，无损坏或抑制。48.034 重复 SR/SDES/BYE 抵达后，CLI 报 InvalidArgument: RTCP sender report NTP timestamp regressed 并自行退出 1。
- A-2 提交 643 次，接收到提交均值 102.928 ms，P95 桶上界 164.626 ms，峰值 315.246 ms。128 次采样 RSS 13880 至 25528 KiB，进程累计 CPU 峰值 18.1%，末次 15.8%。无最终图报告，无音频。桌面恢复 4K30，未拔插。

### 2026-12-30 RKMPP D115 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，第 15 项紧邻离开交接诊断

使用 3119b031 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384/62385 各减 500 发往板机，模式 BYE 紧邻新首包。 同一 CLI 执行两次下列 FFmpeg 命令。保留首段 BYE，第二段首个 RTP 报文到达时先转发旧 BYE，紧接着发第二段首包，再转发第二段首个 SR。其余未改。 仅视频，A/V 漂移不适用。停机后重组 TS 并执行 ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd115.ts -map 0:v:0 -f null -。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63115 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd115-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd115- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd115.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 两次 FFmpeg、转发器均退出 0，入口 39182 RTP、10 RTCP，入口和出口抓包无内核丢弃。旧 SSRC 4194827240 的 SR/SDES/BYE 与新 SSRC 4128173627 首包抓包时间同为 1798609191483745 µs，无法据此证明工作线程的先后顺序。13:39:51.517 首段排空 943，51.518 新关键帧准入，51.524 首帧返回。总准入与 DRM PRIME 解码均 1886，损坏、抑制、重启探测均 0。
- A-2 提交 931，全部缺入口时间。硬编输入 1847，软件帧 0，分发压力和恢复 IDR 各 2 次。TS 1841 访问单元，36439 RTP 报，RTP 和 TS 连续，PTS 有四处非 1500 步长，最大 18266。离线解码 1841 帧退出 0。VLC 13 张场景帧抽查 6 张有运动，迟到 9 次 11–84 ms，另有纹理及缩略图告警。
- 单核均值/峰值 43.43%/88.40%，RSS 200 点 13484→32044 KiB，stalledIntervals=3。源结束后等待输入，主动停止时接收取消，CLI 退出 0。桌面恢复 4K30，未拔插。仅作交接诊断，未证明跨线程乱序不会发生。

### 2026-12-30 13:43:29 RKMPP af5f6112 构建

为复核 D116 同源复合离开重放及双通道采集顺序，将 codex/hdmi-out af5f6112 的变更同步至 .229 原工程 /home/tang/MediaTranscode，逐文件校对同步前后 SHA-256。使用 mtenv、ffenv 及 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 650297，165/165 退出 0。该目录 media_transcode_realtime_video_cli 的 SHA-256 为 93d732e08ba79dd21fe4e6666dc0b44b8f7649831623f7d83d03379d9f8c0099，未发现 RPATH 或 RUNPATH。出现 3 条 AVCodec::pix_fmts 弃用警告。仅在 RKMPP 编译，审查发现共享同步组初始化等问题，本版未做实流验收。

### 2026-12-30 13:49:59 RKMPP 9759c355 构建

为复核同步组初始化、重排计时器和路由前离开报告去重，将 codex/hdmi-out 9759c355 的变更同步至 .229 原工程 /home/tang/MediaTranscode，逐文件校对同步前后 SHA-256。使用 mtenv、ffenv 及 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 675623，8/8 退出 0。该目录 media_transcode_realtime_video_cli 的 SHA-256 为 9edf924f720c9493cd7fa51e56f66ae73ab8383942b06757dd28d587dfaf8cb3，未发现 RPATH 或 RUNPATH。仅在 RKMPP 编译，未在 Windows 构建。

### 2026-12-30 RKMPP D118 RTP HEVC 2560×1440p60 11531 kb/s → HDMI OUT 3840×2160p30 直显，未重编码、RC 不适用，第 10 项同源重启后复合离开报告重放复核

使用 9759c355 与 D67 ffenv 正式路径的 FFmpeg 92aec19-mt-pps-cbr-0bba7904 和 MPP 560734e83-mt-async-reencode-thread-a8865b46，D46 水扇 HEVC 输入。临时转发模式 oldBye，源机回环 62384/62385 分别转到板机 61884/61885。直显无网络输出及 VLC，未要求现场操作。 同一 CLI 执行两次下列 FFmpeg 命令。两次 FFmpeg 均指定 -ssrc 32598001，独立随机初始序号与时间戳。 第二段第 360 个 marker 后重放首段最后一份原始 SR/SDES/BYE 复合包一次。

```sh
$CLI --media-id hdmi-rtp-reg --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --progress-timeout-ms 12000 --no-audio --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -ssrc 32598001 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 两次 FFmpeg 与转发器均退出 0，SSRC 32598001，合计 39182 RTP、11 RTCP，入口抓包内核丢弃 0。首段离开与第二段第 360 个 marker 后重放的 60 字节复合包 SHA-256 同为 ebddf55ac6df33f1289dd6078a3e4e13c0f190e95345de0e0ee62587171eeb92，间隔 14.201447 秒。duplicate_reported_departures=1，第二段真实离开摘要不同。
- 13:51:35.487 首段排空 943，43.733 新关键帧准入，43.746 返回首帧，59.414 再排空，准入和硬解累计 1886。restart_probes=2，confirmed_restarts=1，无损坏或抑制。D116 的 NTP 回退退出未重现。
- A-2 提交 935，接收到提交均值 110.279 ms，P95 桶上界 162.529 ms，峰值 345.876 ms。RSS 225 点 5656→24900 KiB，单核均值/峰值 14.73%/38.50%，workerErrors=0，stalledIntervals=4。13:52:11.562 等待输入，caller_stop 退出 0。桌面恢复 4K30，无音频、未拔插。此结论仅覆盖已提交的同一复合报告重放。

### 2026-12-30 RKMPP D121 RTP HEVC 2560×1440p60 11531 kb/s → HDMI OUT 3840×2160p30 直显，未重编码、RC 不适用，第 10 项同源重启后重放已交付旧尾包导致重排误跳

使用 9759c355 与 D67 ffenv 正式路径的 FFmpeg 92aec19-mt-pps-cbr-0bba7904 和 MPP 560734e83-mt-async-reencode-thread-a8865b46，D46 水扇 HEVC 输入。临时转发模式 同源重启后单旧 RTP，源机回环 62384/62385 分别转到板机 61884/61885。直显无网络输出及 VLC，未要求现场操作。 同一 CLI 执行两次下列 FFmpeg 命令。两次 FFmpeg 均指定 -ssrc 32598001，在目标 URL 前依次插入 -seq 5000、-seq 1000，时间戳独立随机。 第二段第 360 个 marker 后重放首段最后一个原始 RTP 包一次。

```sh
$CLI --media-id hdmi-rtp-reg --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --progress-timeout-ms 12000 --no-audio --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -ssrc 32598001 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 两段 FFmpeg 各 943 marker、19591 RTP，均退出 0；转发器退出 0，共 39183 RTP、10 RTCP，入口抓包内核丢弃 0。首段尾包 (24590,1825987042,32598001) 与第二段序号 8541 后重放的 159 字节 RTP 间隔 14.215903 秒，SHA-256 均为 70978e1e2a76f723399a695938f9d2251606f1ec7b64a36ff95199b4673f278d。
- 13:54:53.171 排空 943，13:55:01.434 返回新首帧，07.374 重排超时从 8546 跳到 24590（窗口 64）。17.102 仅累计排空 1304，少 582 帧。restart_probes=2，confirmed_restarts=1，retired_duplicates=0，抑制 1 包。进程仍在运行但媒体不再正常推进。
- A-2 提交 645，均值 142.100 ms，P95 桶上界 162.529 ms，峰值 9842.399 ms。RSS 222 点 13680→25144 KiB，单核均值/峰值 11.20%/38.50%。13:55:29.216 等待输入，主动停止接收取消，caller_stop 退出 0。桌面恢复 4K30，无音频、未拔插。

### 2026-12-30 13:57:59 RKMPP 5f9e446a 构建

为复测 D121 同源重启后旧 RTP 尾包误跳，将 codex/hdmi-out 5f9e446a 的变更同步至 .229 原工程 /home/tang/MediaTranscode，逐文件校对同步前后 SHA-256。使用 mtenv、ffenv 及 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 704861，29/29 退出 0。该目录 media_transcode_realtime_video_cli 的 SHA-256 为 23c9552639fe64e292fa00330d65d09dd42016999be6b934057af46f901c832c，未发现 RPATH 或 RUNPATH。仅在 RKMPP 编译。两名独立审查者对 5f9e446a 单源直接接收路径静态复审通过。多输入合成连续会话、窗口外旧包和 Windows 实流不在该结论内。

### 2026-12-30 RKMPP D122 RTP HEVC 2560×1440p60 11531 kb/s → HDMI OUT 3840×2160p30 直显，未重编码、RC 不适用，第 10 项同源重启后重放已交付旧尾包复核

使用 5f9e446a 与 D67 ffenv 正式路径的 FFmpeg 92aec19-mt-pps-cbr-0bba7904 和 MPP 560734e83-mt-async-reencode-thread-a8865b46，D46 水扇 HEVC 输入。临时转发模式 同源重启后单旧 RTP，源机回环 62384/62385 分别转到板机 61884/61885。直显无网络输出及 VLC，未要求现场操作。 同一 CLI 执行两次下列 FFmpeg 命令。两次 FFmpeg 均指定 -ssrc 32598001，在目标 URL 前依次插入 -seq 5000、-seq 1000，时间戳独立随机。 第二段第 360 个 marker 后重放首段最后一个原始 RTP 包一次。

```sh
$CLI --media-id hdmi-rtp-reg --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --progress-timeout-ms 12000 --no-audio --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -ssrc 32598001 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- FFmpeg 两次各 943 marker、19591 RTP，均退出 0。转发器退出 0，共 39183 RTP、10 RTCP，入口抓包内核丢弃 0。首段尾包 (24590,3016869126,32598001) 与第二段序号 8541 后重放的 159 字节 RTP 间隔 14.191043 秒，SHA-256 均为 e8f40d11c521b33922db740378c17f203e254e8336a5e60ee66389d56190e3d4。
- 14:00:37.363 排空 943，45.610 新段首帧，14:01:01.279 累计排空 1886。restart_probes=2，confirmed_restarts=1，retired_duplicates=1，无跳序、抑制和损坏。相比 D121 多 582 帧，仅验证上一代窗口内相同身份包。
- A-2 提交 936，均值 109.350 ms，P95 桶上界 160.432 ms，峰值 311.922 ms。RSS 220 点 13648→25164 KiB，单核均值/峰值 15.30%/38.30%，workerErrors=0。14:01:13.419 等待输入，主动停止时接收取消，caller_stop 退出 0。桌面恢复 4K30，无音频、未拔插。

### 2026-12-30 RKMPP D123 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s、AAC CBR 192 kb/s，共享音视频损坏恢复与双段退场复核

使用 5f9e446a 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384–62387 各减 500 发往板机，模式 tid + clean。同一 CLI 下执行两次下列 FFmpeg 命令，第一段结束后等待 8 秒。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63123 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd123-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd123- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://$BOARD:61886 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd123.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 48000 --channels 2 --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200' -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62386?rtcpport=62387&pkt_size=1200'
```

- 两段视频 SSRC 4214285619、2613477293 各 19591 报、943 帧，音频 3658353776、2390569915 各 676 报，RTCP 共 20 报。两次 FFmpeg、转发器均退出 0。四路转发与两端摘要一致，三处抓包及四个套接字丢弃 0。首段第 360 帧序号 9578 时间戳 2616334549 的 FU 中片由 62 01 00 改为 62 00 00，第二段不改。
- 14:04:21.698 报 HEVC RTP payload NAL header is invalid，23.976 收齐随机访问帧，24.096 硬解交付恢复首帧。损坏 1、抑制 2 包、等待 136 单元、跳过 4 个 RASL、恢复 1 次。32.118 首段清退，39.727 新关键帧就绪，56.054 第二段清退，两次均 7 项确认。准入 1745、硬解和硬编各 1743，均无软件帧。A-2 提交 842，均值 106.660 ms、P95 桶上界 162.529 ms、峰值 596.793 ms。边 37/38 丢弃 163/901。
- 出口 35177 个 RTP 序号连续。视频 800+943 帧，损坏间隔 2400.045 ms，第二段 PTS 全部步长 1500。音频 735+735 帧，段内 PTS 步长 1920，视频缺口期提交音频 83 次。换源视频、音频、PCR 间隔 8234.094/8274.915/8187.311 ms。逐查 229460 个 TS 包，PID 0/256/257/258 的计数重置均有不连续标志，第 105469 包 PID 257 仅适配字段。离线 FFmpeg 解码 1743 帧退出 0。VLC 13 张抽查 6 张可见运动，迟到 15 次 9–7251 ms，四个 PID 报不连续，libdvbpsi 报两次 PSI 连续计数错误，另有 faad、纹理与缩略图告警，退出 0。
- 两代漂移各 15 点，原始 −9070 至 9638 ns，滤波 −686 至 2410 ns，伸缩 −2 至 0 ppm。单核均值/峰值 60.43%/238.30%，RSS 220 点 13496→37536 KiB。图载荷峰 15525199 字节，40245 次预约释放平衡，压力失败、workerErrors、超期、late_audio_head 和跳格均 0，stalledIntervals=3。主动停止后两路接收取消，CLI 退出 0，桌面恢复 4K30。未拔插，未验证 HDMI 音频。

### 2026-12-30 RKMPP D119 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，第 15 项紧邻离开交接复核

使用 5f9e446a 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384/62385 各减 500 发往板机，模式 BYE 紧邻新首包。 同一 CLI 执行两次下列 FFmpeg 命令。保留首段 BYE，第二段首个 RTP 报文到达时先转发旧 BYE，紧接着发第二段首包，再转发第二段首个 SR。其余未改。 仅视频，A/V 漂移不适用。停机后重组 TS 并执行 ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd119.ts -map 0:v:0 -f null -。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63119 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd119-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd119- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd119.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 两段各 19591 RTP、943 帧，入口 39182 RTP、10 RTCP。两次 FFmpeg 与转发器均退出 0，三处抓包和入口套接字无丢弃。旧 SSRC 118779949 的复合 BYE 与新 SSRC 1437908255 首包抓包时间均为 1798610941286757 µs。14:09:01.309 首段排空 943，01.313 新关键帧准入，01.319 首帧返回。累计硬解 1886。
- A-2 提交 930，全部缺入口时间。边 16/17 丢弃 117/956，硬编输入 1845，分发压力和恢复 IDR 各 2 次。交付 TS 1840 个访问单元，36294 RTP 报，RTP 与 TS 连续。PTS 有 4 处偏离 1500，最大步长 17771。离线解码 1840 帧退出 0。VLC 生成 13 张场景帧，抽查 6 张可见运动，迟到 6 次 11–79 ms，保留纹理及缩略图告警。
- 单核均值/峰值 42.99%/87.05%，RSS 199 点 13404→32140 KiB，workerErrors=0。14:09:29.220 等待输入，主动停止时接收取消，CLI 退出 0。桌面恢复 4K30，未拔插。紧邻交接完成，未证明两线程所有乱序情形，缺少延迟样本仍待处理。

### 2026-12-30 14:14:27 RKMPP d246b745 构建

为验证单视频 RTP 并行 HDMI 的解码入口时间传递，将 codex/hdmi-out d246b745 的变更同步至 .229 原工程 /home/tang/MediaTranscode，逐文件校对同步前后 SHA-256。使用 mtenv、ffenv 及 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 769772，138/138 退出 0。该目录 media_transcode_realtime_video_cli 的 SHA-256 为 69f58a1ea2d841a7e9996d1d57772f900b017acc71166a84cafa201dd079089c，未发现 RPATH 或 RUNPATH。有 AVCodec::pix_fmts 弃用警告。再次 wait 核对退出码，8 核增量复核 PID 791416 无待构建项，退出 0。两名独立审查者均指出共享 RGA 复制尚未转交时间，本版仅编译，不作为验收。

### 2026-12-30 14:20:55 RKMPP 0fc8bf50 构建

为验证并行 HDMI 经共享 RGA 复制后的入口时间，将 codex/hdmi-out 0fc8bf50 的变更同步至 .229 原工程 /home/tang/MediaTranscode，逐文件校对同步前后 SHA-256。使用 mtenv、ffenv 及 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 795962，9/9 退出 0。该目录 media_transcode_realtime_video_cli 的 SHA-256 为 9cba2ed7572474659e24883f9bf4f64051f6ecbcc7ee3ae1d7682588f9fb71d3，未发现 RPATH 或 RUNPATH。板端 ffmpeg-rkmpp-92aec19-pps-cbr/src/libavfilter/vf_vpp_rkrga.c:425 每次输入调用一次，rkrga_common.c:1436–1447 在 async_depth=0 时写入后立即出队，运行期逐次检查单输出。仅在 RKMPP 编译。

### 2026-12-30 RKMPP D124 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，第 15 项紧邻交接并行显示入口时间复核

使用 0fc8bf50 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384/62385 各减 500 发往板机，模式 BYE 紧邻新首包。 同一 CLI 执行两次下列 FFmpeg 命令。保留首段 BYE，第二段首个 RTP 报文到达时先转发旧 BYE，紧接着发第二段首包，再转发第二段首个 SR。其余未改。 仅视频，A/V 漂移不适用。停机后重组 TS 并执行 ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd124.ts -map 0:v:0 -f null -。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63124 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd124-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd124- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd124.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 两段各 19591 RTP、943 帧，另有 10 RTCP。两次 FFmpeg、转发器退出 0，三处抓包和入口套接字丢弃 0。旧 SSRC 1188858816 复合 BYE 与新 SSRC 1583882241 首包抓包时间均为 1798611773269773 µs。14:22:53.293 首段排空 943，53.297 新关键帧准入，53.304 首帧返回，累计硬解 1886。
- A-2 提交 930、延迟样本 930，accepted_unmeasured、sink_unmeasured、invalid_time 均 0，接收到提交平均 106.661 ms，P50/P95/P99 桶上界 104.333/162.529/166.724 ms，最大 465.765 ms。D119 同样 930 次提交均无入口时间。该指标不含外部屏幕显示耗时。两名独立审查者均对 0fc8bf50 入口时间传递静态复审通过。
- 边 16/17 丢弃 154/956。硬编输入 1845，输出 2 边 19 出现 7 次 7/7 未接纳，前 6 次各有一次恢复 IDR 接纳，最后一次在 14:23:08.939，未观察到后继恢复。TS 交付 1827，差额 18 帧尚不能逐帧归因。36066 RTP 报，RTP 与 TS 连续，PTS 有 8 处步长偏离 1500，最大 17616。离线解码 1827 帧退出 0。VLC 13 张场景帧抽查 6 张可见运动，迟到 5 次 11–78 ms，另有纹理及缩略图告警。
- 单核均值/峰值 42.94%/86.02%，RSS 201 点 3196→32372 KiB，35392 次载荷预约释放平衡，压力失败与 workerErrors 为 0，stalledIntervals=3。14:23:21.214 等待输入，主动停止取消接收，CLI 退出 0。桌面恢复 4K30，未拔插，仅确认本次入口计时修复。

### 2026-12-30 RKMPP D125 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，第 15 项紧邻换源时输入身份错误退出

使用 0fc8bf50 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384/62385 各减 500 发往板机，模式 BYE 紧邻新首包。 同一 CLI 执行两次下列 FFmpeg 命令。保留首段 BYE，第二段首个 RTP 报文到达时先转发旧 BYE，紧接着发第二段首包，再转发第二段首个 SR。其余未改。 仅视频，A/V 漂移不适用。停机后重组 TS 并执行 ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd125.ts -map 0:v:0 -f null -。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63125 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd125-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd125- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd125.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- FFmpeg 两段各 19591 报、943 marker，转发与 FFmpeg 均退出 0。板机入口 39182 RTP、10 RTCP。源机抓包依次为旧 SR/SDES/BYE（1798612059.412638）、新 RTP 首包（+74 µs）、新 SR（再 +157 µs）。板机旧 SSRC 2824766763 的 BYE 与新 SSRC 4252702651 序号 1178 首包均标为 1798612055241199 µs，抓包中 BYE 在前，新 SR 晚 196 µs。未记录两接收线程分别取得首包的实际次序。
- 14:27:35.241 节点 1 RawRtpInputNode 报 Unsupported: RTP source identity changed; shared playback session requires replanning。只准入 943，未见排空记录。35.293 节点 15 MediaVideoOutputSchedulerNode 被取消，边 19 峰值 6/7，无分发压力事件。CLI 自行退出 1，workerErrors=3（含两处取消）。本次不能据此归因 D124 的队列满。
- A-2 中止时提交 458，全部可测，平均 107.613 ms，P95 桶上界 160.432 ms，峰值 461.542 ms。TS 902 帧、17450 RTP 报，RTP 和 TS 序号连续，901 个 PTS 间隔均 1500，离线解码 902 帧退出 0。VLC 9 张抽查 6 张仅可见首段运动，迟到 5 次 11–78 ms，保留纹理及缩略图告警。
- 单核均值/峰值 67.47%/87.43%，RSS 81 点 13368→32132 KiB，峰 32184 KiB。三处抓包无内核丢弃，CLI 退出后无法再读套接字丢弃计数。桌面恢复 4K30，未拔插。

### 2026-12-30 14:33:49 RKMPP 18f7df4c 构建

为复核 D125 旧 BYE 交接与候选先达，将 codex/hdmi-out 18f7df4c 的变更同步至 .229 原工程 /home/tang/MediaTranscode，逐文件校对同步前后 SHA-256。使用 mtenv、ffenv 及 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 845268，29/29 退出 0。该目录 media_transcode_realtime_video_cli 的 SHA-256 为 8df723cd48f737066fbc465a3af88faf960bca3e78dcd3462f0e01c4418e6ca9，未发现 RPATH 或 RUNPATH。仅在 RKMPP 编译。候选期控制报告、单个外源包及时钟过期仍待复核。

### 2026-12-30 RKMPP D126 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，第 15 项新首包先于旧 BYE 交接诊断

使用 18f7df4c 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384/62385 各减 500 发往板机，模式 新首包先到。 同一 CLI 执行两次下列 FFmpeg 命令。保留首段 BYE，第二段首个 RTP 报文到达时先转发第二段首包，等待 0.002 秒后发旧 BYE，再转发第二段首个 SR。其余未改。 仅视频，A/V 漂移不适用。停机后重组 TS 并执行 ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd126.ts -map 0:v:0 -f null -。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63126 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd126-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd126- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd126.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 两段各 19591 RTP、943 帧，另有 10 RTCP。FFmpeg 两次与转发均退出 0，入口套接字和三处抓包丢弃 0。新 SSRC 4177978759 首包比旧 SSRC 2864627340 复合 BYE 在源端早 2122 µs、板端早 2146 µs。14:37:06.091 记录 await_departure，06.115 到达旧段解码边界（重排窗口 20129862 ns），06.117 排空 943，06.121 新关键帧准入，06.127 返回首帧。累计硬解 1886。未发生 D125 身份错误退出。
- A-2 提交及延迟样本各 933，无缺失及无效时间。平均 107.940 ms，P95 桶上界 162.529 ms，最大 435.323 ms。边 16/17 丢弃 197/953，硬编输入 1849。边 19 在 06.231 和 06.730 两次满队列，均接纳恢复 IDR。前者落在出口相邻视频 PES 起始间隔 122.5 ms 内，后者附近仍按约 16.7 ms 输出。最大 TS 调度欠时为 0，无未发布过期单元，不能归因于网络发送失败。
- TS 交付 1843 帧，36483 RTP 报，TS 与 RTP 连续。四处 PTS 步长偏离 1500，分别为 16302、11019、4284、3532。离线解码 1843 帧退出 0。VLC 生成 13 张场景帧，抽查 6 张可见运动，迟到 5 次 11–78 ms。
- 单核均值/峰值 40.97%/90.72%，RSS 206 点 3312→32496 KiB，workerErrors=0。14:37:34.060 等待输入，主动停止时接收取消，CLI 退出 0。桌面恢复 4K30，未拔插。仅验证新首包先于旧 BYE，候选期 RTCP、单包和成员时钟过期仍待处理。

### 2026-12-30 RKMPP D127 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，第 15 项单个外源 RTP 使正常播放退出

使用 18f7df4c 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384/62385 各减 500 发往板机，模式 BYE 紧邻新首包。 同一 CLI 执行两次下列 FFmpeg 命令。保留首段 BYE，第二段首个 RTP 报文到达时先转发旧 BYE，紧接着发第二段首包，再转发第二段首个 SR。第一段第 360 个 marker 后复制该包一次，仅将 SSRC 最低位取反，原包不改。 仅视频，A/V 漂移不适用。停机后重组 TS 并执行 ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd127.ts -map 0:v:0 -f null -。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63127 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd127-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd127- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd127.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 每段 FFmpeg 各 19591 RTP、943 marker，两次和转发器均退出 0，转发共 39183 RTP、10 RTCP。首段第 360 marker 序号 10633、时间戳 2319479432，复制一份仅将 SSRC 3608215079 换成 3608215078。入口仍有原源，抓包内核丢弃 0。
- 14:41:22.636 await_departure，22.656 节点 1 报 Unsupported: RTP source identity changed; shared playback session requires replanning。准入 360、损坏 0，节点 15、5 随后取消。CLI 自行退出 1。A-2 提交 166，均值 109.824 ms，P95 桶上界 160.432 ms，峰值 462.295 ms。网络 TS 317 帧，6163 RTP 无序号缺口，离线解码 317 退出 0，VLC 抽帧可见首段运动、迟到 12 次 11–93 ms，另有纹理及缩略图告警。
- 单核平均/峰值 70.70/86.49%，45 次 RSS 首/峰/末 13260/31592/31468 KiB。桌面恢复 4K30，未拔插。

### 2026-12-30 14:47:27 RKMPP 25dae8c5 构建

为复核 D127 外源单包隔离及重排清空后身份跟踪，将 codex/hdmi-out 25dae8c5 的变更同步至 .229 原工程 /home/tang/MediaTranscode，逐文件校对同步前后 SHA-256。使用 mtenv、ffenv 及 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 897329，159/159 退出 0。该目录 media_transcode_realtime_video_cli 的 SHA-256 为 8117b574fdbefae6653e2538094200507ed0a0f94db874fae4da94033922dd45，未发现 RPATH 或 RUNPATH。仅在 RKMPP 编译。

### 2026-12-30 RKMPP D128 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，第 15 项外源单包隔离复测

使用 25dae8c5 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384/62385 各减 500 发往板机，模式 BYE 紧邻新首包。 同一 CLI 执行两次下列 FFmpeg 命令。保留首段 BYE，第二段首个 RTP 报文到达时先转发旧 BYE，紧接着发第二段首包，再转发第二段首个 SR。第一段第 360 个 marker 后复制该包一次，仅将 SSRC 最低位取反，原包不改。 仅视频，A/V 漂移不适用。停机后重组 TS 并执行 ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd128.ts -map 0:v:0 -f null -。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63128 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd128-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd128- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd128.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 两段各 19591 RTP、943 marker，额外包序号 8967，SSRC 从 3424063611 改为 3424063610。入口 39183 RTP、10 RTCP，discarded_candidate_datagrams=1，准入 1886，损坏、放弃均 0。未重现 D127 退出，CLI caller_stop 退出 0，非自然 EOS。
- A-2 提交 931，均值 112.240 ms，P95 桶上界 162.529 ms，峰值 462.826 ms。网络 36442 RTP，无序号缺口或 TS 连续计数错误，离线解码 1841 帧退出 0。VLC 抽帧见两段画面变化，迟到 7 次 8–83 ms。准入与网络解码差 45 帧待查，未拔插，不计完整验收。
- 单核平均/峰值 42.84/84.21%，200 次 RSS 首/峰/末 13312/32128/32128 KiB。桌面恢复 4K30。

### 2026-12-30 RKMPP D129 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，第 15 项间隔 9.1 秒新源先达

使用 25dae8c5 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384/62385 各减 500 发往板机，模式 新首包先到。 同一 CLI 执行两次下列 FFmpeg 命令。保留首段 BYE，第二段首个 RTP 报文到达时先转发第二段首包，等待 0.002 秒后发旧 BYE，再转发第二段首个 SR。其余未改。 第二段启动前额外等待 9.1 秒。 仅视频，A/V 漂移不适用。停机后重组 TS 并执行 ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd129.ts -map 0:v:0 -f null -。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63129 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd129-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd129- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd129.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 入口 39182 RTP、10 RTCP。新源 492590385 首包 1798613956369636 µs，比旧源 3641016793 BYE 早 2136 µs。14:59:16.369 await_departure，16.392 decoder_boundary，16.399 完整关键帧。隔离丢弃 0，准入、硬解均 1886，CLI 退出 0，未证明时钟过期分支实际执行。
- 节点 11 VideoOutputFanout 的输入边 10 推取 1886，输出边 11 推取 1848（含控制的队列计数，clear_calls=1），两边 dropped=0。硬件传递、过滤、编码 1847，编码前差 39，与 D128 一致。编码提交最大间隔 9382.709 ms。边 19 在 14:59:16.509、17.424、21.291、21.840 满载 7/7，均恢复。TS/RTP 36526 包无序号或 CC 缺口，离线解码 1835 帧退出 0，编码后差 12。调度器序号 902→903 最大 PTS 间隔 9291.082 ms，不能将间隔全部归为丢帧。
- A-2 提交 932，均值 114.397 ms，P95 桶上界 161.481 ms，峰值 9436.686 ms。VLC 抽帧见两段运动，迟到 17 次 11–8423 ms。单核平均/峰值 35.77/83.77%，225 次 RSS 首/峰/末 13316/32508/32508 KiB。恢复桌面 4K30，未拔插，未计完整验收。

### 2026-12-30 15:03:42 RKMPP 8c335589 构建

为逐分支核对 D128/D129 的原始帧与编码输出差额，将 codex/hdmi-out 8c335589 的变更同步至 .229 原工程 /home/tang/MediaTranscode，逐文件校对同步前后 SHA-256。使用 mtenv、ffenv 及 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 956068，10/10 退出 0。该目录 media_transcode_realtime_video_cli 的 SHA-256 为 4bce76d63bb86a0a078b209fce782c5f0f6f2df1735c815f92fc99822e669723，未发现 RPATH 或 RUNPATH。仅在 RKMPP 编译。

### 2026-12-30 RKMPP D130 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，第 15 项紧邻切换分发计数

使用 8c335589 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384/62385 各减 500 发往板机，模式 BYE 紧邻新首包。 同一 CLI 执行两次下列 FFmpeg 命令。保留首段 BYE，第二段首个 RTP 报文到达时先转发旧 BYE，紧接着发第二段首包，再转发第二段首个 SR。其余未改。 仅视频，A/V 漂移不适用。停机后重组 TS 并执行 ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd130.ts -map 0:v:0 -f null -。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63130 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd130-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd130- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd130.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 入口 39182 RTP、10 RTCP。旧 BYE 1798614339244757 µs 比新源首包早 1 µs，运行时仍先 await_departure，随后两个 decoder_boundary 的 accepted_frontier 为 943、1886。准入和硬解 1886，caller_stop 退出 0，非自然 EOS。
- 15:05:23.972 边 11 首次接收 offered=40 before_subscription=39 inactive=0 blocked=0。1886−39=1847，与实际编码数一致。边 19 从首包订阅，三次恢复分别在 offered=917/947/995，最后累计 blocked=3 waiting_for_access=5 accepted_media=987。1847−3−5=1839，与出口 TS 帧及离线解码帧数一致（退出 0）。切换后有满队列与等待随机访问点损失。出口 RTP 36333 无序号或 TS CC 缺口，但 VLC 报 discontinuity received 0xd instead of 0x6 (pid=257)，迟到 10 次 13–1020 ms，缩略图告警，抽帧可见运动。接收端原因未证实。
- A-2 提交 932，均值 100.841 ms，P95 桶上界 158.335 ms，峰值 431.909 ms。单核平均/峰值 43.03/80%，201 次 RSS 首/峰/末 13500/32132/32132 KiB。桌面恢复 4K30，未拔插，未计完整验收。

### 2026-12-30 15:10:55 RKMPP 2eb94196 构建

为验证 D130 网络初始订阅首帧预滚，将 codex/hdmi-out 2eb94196 的变更同步至 .229 原工程 /home/tang/MediaTranscode，逐文件校对同步前后 SHA-256。使用 mtenv、ffenv 及 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 987137，7/7 退出 0。该目录 media_transcode_realtime_video_cli 的 SHA-256 为 b32511e7b68212bc83800a97dc34adef5526188ba2583eeab48c123f4199646c，未发现 RPATH 或 RUNPATH。仅在 RKMPP 编译。

### 2026-12-30 RKMPP D131 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，第 15 项首次订阅预滚与启动突发

使用 2eb94196 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384/62385 各减 500 发往板机，模式 BYE 紧邻新首包。 同一 CLI 执行两次下列 FFmpeg 命令。保留首段 BYE，第二段首个 RTP 报文到达时先转发旧 BYE，紧接着发第二段首包，再转发第二段首个 SR。其余未改。 仅视频，A/V 漂移不适用。停机后重组 TS 并执行 ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd131.ts -map 0:v:0 -f null -。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63131 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd131-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd131- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd131.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 两段各 19591 RTP、943 marker，FFmpeg 与转发器均退出 0。准入、硬解、编码各 1886，CLI caller_stop 退出 0。边 10 峰值 7，推取 1886，边 11 峰值 7，推取 1887（含控制），均 dropped=0。边 11 和 19 首次接收 offered=1 before_subscription=0。D130 的订阅前 39 帧缺口消失。
- 15:12:36.191 至 37.126，边 19 在 935 ms 内收到 96 次尝试，仅接纳 56，blocked=16 waiting_for_access=24。全程 19 次压力，末次恢复 offered=1300 blocked=19 waiting_for_access=31 accepted_media=1250。调度前视 116666666 ns，nominal_beyond_lookahead_count=1830，最大超出 681454663 ns。1886−19−31=1836，出口 RTP 36273 无序号或 TS CC 缺口，离线解码 1836 帧退出 0，较 D130 少 3 帧，启动突发仍待处理。
- A-2 提交 927，均值 114.441 ms，P95 桶上界 167.772 ms，峰值 434.302 ms。VLC 抽帧可见运动，迟到 4 次 17–77 ms，缩略图告警。单核平均/峰值 44.44/136.17%，197 次 RSS 首/峰/末 3324/32460/32460 KiB。桌面恢复 4K30，未拔插，未计完整验收。

### 2026-12-30 RKMPP D132 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，第 15 项控制轮询单变量诊断

使用 2eb94196 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384/62385 各减 500 发往板机，模式 BYE 紧邻新首包。 同一 CLI 执行两次下列 FFmpeg 命令。保留首段 BYE，第二段首个 RTP 报文到达时先转发旧 BYE，紧接着发第二段首包，再转发第二段首个 SR。其余未改。 仅本轮将 CLI 控制轮询间隔改为 16 ms（60 fps 一帧时长向下取整），验证初始订阅时机，仅诊断。 仅视频，A/V 漂移不适用。停机后重组 TS 并执行 ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd132.ts -map 0:v:0 -f null -。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63132 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd132-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd132- --scene-path=$OUT rtp://@:62020
$CLI --poll-interval-ms 16 --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd132.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 板机入口首个 RTP 15:18:11.155734，11.208 封存，270 RTP、1 RTCP，跨度 51 ms。11.213 codec_resolver.decoder.runtime 至 11.529 compile.begin 日志相隔 316 ms，不能据此归因。11.550 开始预读回放，11.573 过滤首帧，11.585 边 11 首次接纳，11.611 边 19 首次接纳。11.670 offered=9 时首次满载。缩短控制轮询未消除启动积压。
- 准入、硬解、编码 1886，边 10 峰值 3，推取 1886 无丢弃。边 19 累计 17 次压力，末次恢复 offered=1054 blocked=17 waiting_for_access=27 accepted_media=1010。出口 RTP 36502 无序号或 TS CC 缺口，离线解码 1842 帧退出 0，与 1886−17−27 相符。CLI caller_stop 退出 0。
- A-2 提交 932，均值 106.517 ms，P95 桶上界 160.432 ms，峰值 447.748 ms。VLC 抽帧可见运动，迟到 17 次 8–81 ms，缩略图告警。单核平均/峰值 56.09/266.67%，202 次 RSS 首/峰/末 13452/32496/32496 KiB。桌面恢复 4K30，未拔插，仅诊断。

### 2026-12-30 RKMPP D133 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，第 15 项启动内核等待栈采样

使用 2eb94196 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384/62385 各减 500 发往板机，模式 BYE 紧邻新首包。 同一 CLI 执行两次下列 FFmpeg 命令。保留首段 BYE，第二段首个 RTP 报文到达时先转发旧 BYE，紧接着发第二段首包，再转发第二段首个 SR。其余未改。 使用默认轮询；编译图开始前由监视器约每 16 ms 采样 CLI 主线程内核等待栈，按板机时间与日志对齐。 仅视频，A/V 漂移不适用。停机后重组 TS 并执行 ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd133.ts -map 0:v:0 -f null -。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63133 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd133-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd133- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd133.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 使用默认轮询。15:23:28.491 codec_resolver.decoder.runtime 至 28.800 compile.begin 间隔 309 ms。主线程内核栈在 28.502806、28.563658、28.628536 采到 rockchip_drm_lastclose，28.628536 经 drm_fb_helper_restore_fbdev_mode_unlocked 等待 vblank，28.710700 在 drm_get_edid → dw_hdmi_i2c_xfer。16 ms 是 sleep 参数，实际采样间隔更长；采样不能直接换算各阶段耗时或关闭次数。
- 15:23:29.068/29.092 边 11/19 首次接纳均 offered=1。边 10 峰值 7，推取 1886，无丢弃。编码 1886，末次恢复 offered=955 blocked=18 waiting_for_access=29 accepted_media=908。出口 RTP 36254 无序号或 TS CC 缺口，离线解码 1839 帧退出 0。CLI caller_stop 退出 0。
- A-2 提交 928，均值 115.328 ms，P95 桶上界 165.675 ms，峰值 441.037 ms。VLC 抽帧可见运动，迟到 17 次 8–80 ms，缩略图告警。单核平均/峰值 43.46/121.08%，303 次 RSS 首/峰/末 13440/32304/32304 KiB。桌面恢复 4K30，未拔插，仅诊断。

### 2026-12-30 15:29:31 RKMPP 3039eb58 构建

为验证 D133 规划期重复 DRM lastclose，将 codex/hdmi-out 3039eb58 的变更同步至 .229 原工程 /home/tang/MediaTranscode，逐文件校对同步前后 SHA-256。使用 mtenv、ffenv 及 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 1063952，10/10 退出 0。该目录 media_transcode_realtime_video_cli 的 SHA-256 为 62db3c8ac0db6f534c48218f7fb15ffda5caf06e5e56341a84cd771d2c266307，未发现 RPATH 或 RUNPATH。仅在 RKMPP 编译。

### 2026-12-30 RKMPP D134 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，第 15 项 DRM 规划期复用对照

使用 3039eb58 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384/62385 各减 500 发往板机，模式 BYE 紧邻新首包。 同一 CLI 执行两次下列 FFmpeg 命令。保留首段 BYE，第二段首个 RTP 报文到达时先转发旧 BYE，紧接着发第二段首包，再转发第二段首个 SR。其余未改。 使用默认轮询；编译图开始前由监视器采样 CLI 主线程内核等待栈，按板机时间与日志对齐。 仅视频，A/V 漂移不适用。停机后重组 TS 并执行 ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd134.ts -map 0:v:0 -f null -。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63134 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd134-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd134- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd134.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 15:31:02.724 codec_resolver.decoder.runtime 至 02.875 compile.begin 间隔 151 ms，D133 为 309 ms。02.735582 主线程采到 rockchip_drm_lastclose，02.794169、02.856317 采到 drm_get_edid，非调用次数。02.900 解码首帧，03.137 分支首帧相隔 237 ms；03.163 边 19 首次接纳。两边首包 offered=1。
- 边 10 峰值 7，推取 1886 无丢弃。编码 1886，末次恢复 offered=1019 blocked=18 waiting_for_access=27 accepted_media=974。出口 RTP 36250 无序号或 TS CC 缺口，离线解码 1841 帧退出 0。CLI caller_stop 退出 0。
- A-2 提交 933，均值 107.246 ms，P95 桶上界 167.772 ms，峰值 472.639 ms。VLC 抽帧可见运动，迟到 5 次 10–77 ms，缩略图告警。单核平均/峰值 44.04/89.36%，282 次 RSS 首/峰/末 6308/31808/31808 KiB。桌面恢复 4K30，未拔插，未计完整验收。

### 2026-12-30 15:37:05 RKMPP 277c0511 构建

为验证 D134 首帧就绪至初始订阅的等待，将 codex/hdmi-out 277c0511 的变更同步至 .229 原工程 /home/tang/MediaTranscode，逐文件校对同步前后 SHA-256。使用 mtenv、ffenv 及 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 1098341，12/12 退出 0。该目录 media_transcode_realtime_video_cli 的 SHA-256 为 f044858b0ed94975933d76681361904b8a95506a15c009082fd29f516fd9fa84，未发现 RPATH 或 RUNPATH。仅在 RKMPP 编译。

### 2026-12-30 RKMPP D135 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，第 15 项初始订阅就绪唤醒对照

使用 277c0511 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384/62385 各减 500 发往板机，模式 BYE 紧邻新首包。 同一 CLI 执行两次下列 FFmpeg 命令。保留首段 BYE，第二段首个 RTP 报文到达时先转发旧 BYE，紧接着发第二段首包，再转发第二段首个 SR。其余未改。 使用默认轮询；编译图开始前由监视器采样 CLI 主线程内核等待栈，按板机时间与日志对齐。 仅视频，A/V 漂移不适用。停机后重组 TS 并执行 ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd135.ts -map 0:v:0 -f null -。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63135 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd135-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd135- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd135.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 默认轮询下 15:38:58.880 codec_resolver.decoder.runtime 至 59.030 compile.begin 间隔 150 ms。58.935632、59.004977 采到 drm_get_edid。59.062 解码首帧，59.071 边 11 首次接纳相隔 9 ms（D134 为 237 ms），59.099 边 19 首次接纳。两边首包 offered=1，边 10 峰值由 7 降至 1，推取 1886 无丢弃。
- 硬件编码 1886，15:39:02.063 offered=196 blocked=7 waiting_for_access=13 accepted_media=176。14.710 等待离场，14.731 排空前沿 943，14.913 恢复 offered=955 blocked=8 waiting_for_access=15 accepted_media=932。首段差 20，切换后差 3。出口 RTP 36682 无序号或 TS CC 缺口，离线解码 1863 帧退出 0。CLI caller_stop 退出 0。
- A-2 提交 935，均值 113.005 ms，P95 桶上界 162.529 ms，峰值 322.241 ms。VLC 抽帧可见运动，迟到 4 次 9–77 ms，缩略图告警。单核平均/峰值 45.39/400%，272 次 RSS 首/峰/末 2276/32264/32264 KiB。桌面恢复 4K30，未拔插，未计完整验收。

### 2026-12-30 15:45:10 RKMPP 2ac1c50d 构建

为验证 HDMI 设备预探测对 D135 首段积压的影响，将 codex/hdmi-out 2ac1c50d 的变更同步至 .229 原工程 /home/tang/MediaTranscode，逐文件校对同步前后 SHA-256。使用 mtenv、ffenv 及 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 1135611，16/16 退出 0。该目录 media_transcode_realtime_video_cli 的 SHA-256 为 9919ee076662df935918e47c4dae16ae8717dd3f99bdc9f15b17fc6b154bd777，未发现 RPATH 或 RUNPATH。仅在 RKMPP 编译。

### 2026-12-30 RKMPP D136 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，第 15 项 HDMI 设备预探测

使用 2ac1c50d 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384/62385 各减 500 发往板机，模式 BYE 紧邻新首包。 同一 CLI 执行两次下列 FFmpeg 命令。保留首段 BYE，第二段首个 RTP 报文到达时先转发旧 BYE，紧接着发第二段首包，再转发第二段首个 SR。其余未改。 使用默认轮询；编译图开始前由监视器采样 CLI 主线程内核等待栈，按板机时间与日志对齐。 仅视频，A/V 漂移不适用。停机后重组 TS 并执行 ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd136.ts -map 0:v:0 -f null -。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63136 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd136-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd136- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd136.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 15:47:12.319905、12.395641 采到 drm_get_edid，均早于入口首包 21.182023。21.243 codec_resolver.decoder.runtime 至 21.256 compile.begin 间隔 13 ms（D135 为 150 ms）。21.285 解码首帧，21.292 边 11 首次接纳，21.314 边 19 首次接纳。两边首包 offered=1，边 10 峰值 2，推取 1886 无丢弃。
- 编码 1886。15:47:23.118 offered=116 blocked=7 waiting_for_access=8 accepted_media=101。旧 BYE 37.092959 比新源首包早 1 µs。37.113 排空前沿 943，37.124 解码恢复，46.527 末次恢复 offered=1509 blocked=17 waiting_for_access=22 accepted_media=1470。首段差 15，第二段差 24；调度器 activation_lead_ns=183333335 transport_lead_ns=100000000 protocol_preparation_lead_ns=13596553，前视 116666666 ns，最大映射超出 48181846 ns。出口 RTP 36450 无序号或 TS CC 缺口，离线解码 1847 帧退出 0，较 D135 少 16 帧。CLI caller_stop 退出 0。
- A-2 提交 941，均值 107.203 ms，P95 桶上界 164.626 ms，峰值 300.461 ms。VLC 抽帧可见运动，迟到 5 次 17–84 ms，缩略图告警。单核平均/峰值 43.32/200%，309 次 RSS 首/峰/末 11852/32204/32204 KiB。桌面恢复 4K30，未拔插，未计完整验收。

### 2026-12-30 15:53:23 RKMPP 157cd0f2 构建

为验证 D136 MPEG-TS 激活预滚期间的调度入口预算，将 codex/hdmi-out 157cd0f2 的变更同步至 .229 原工程 /home/tang/MediaTranscode，逐文件校对同步前后 SHA-256。使用 mtenv、ffenv 及 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 1170790，102/102 退出 0。该目录 media_transcode_realtime_video_cli 的 SHA-256 为 9a51b30083419eb35d4541262d9a640969b4ebf50c9090914d95a76e9c60e3cd，未发现 RPATH 或 RUNPATH。仅在 RKMPP 编译。

### 2026-12-30 RKMPP D137 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，第 15 项调度入口独立预算首轮全帧核对

使用 157cd0f2 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384/62385 各减 500 发往板机，模式 BYE 紧邻新首包。 同一 CLI 执行两次下列 FFmpeg 命令。保留首段 BYE，第二段首个 RTP 报文到达时先转发旧 BYE，紧接着发第二段首包，再转发第二段首个 SR。其余未改。 使用默认轮询；编译图开始前由监视器采样 CLI 主线程内核等待栈，按板机时间与日志对齐。 仅视频，A/V 漂移不适用。停机后重组 TS 并执行 ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd137.ts -map 0:v:0 -f null -。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63137 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd137-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd137- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd137.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 15:58:48.525 codec_resolver.decoder.runtime 至 48.533 compile.begin 间隔 8 ms。48.566 边 11 容量 7、48.591 边 19 容量 12，均从首帧接纳。激活提前 183333335 ns，稳态 100000000 + 13596553 ns，差值按 60 fps 上取整 5 帧。边 10 峰值 1，推取 1886 无丢弃，fanout.pressure 为 0。
- 两段各 19591 RTP、943 marker，排空前沿 943、1886。准入、硬件编码、TS 复用、出口离线解码各 1886；RTP 37148 无序号或 TS CC 缺口。TS 无缺参考、超大、窗口不足、过期未发，最大调度债 76 ns。PTS 步长 1500 共 1883 次，切换附近另有 7498、11103。前视仍 116666666 ns，映射超出 1877 次，最大超出 88649896 ns。CLI caller_stop 退出 0，workerErrors=0，stalledIntervals=3；离线解码退出 0。
- A-2 提交 940，均值 108.166 ms，P95 桶上界 165.675 ms，峰值 352.870 ms。VLC 抽帧可见运动，迟到 5 次 10–77 ms，缩略图告警。单核平均/峰值 46.21/228.57%，288 次 RSS 首/峰/末 5172/32676/32676 KiB。桌面恢复 4K30，未拔插，仅确认本轮发送端帧数一致，未计完整验收。

### 2026-12-30 RKMPP D138 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，第 15 项首报告时序未命中

使用 157cd0f2 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384/62385 各减 500 发往板机，模式 新首包先到。 同一 CLI 执行两次下列 FFmpeg 命令。保留首段 BYE，第二段首个 RTP 报文到达时先转发第二段首包和首个 SR，再等待 0.002 秒后发旧 BYE。其余未改。 仅视频，A/V 漂移不适用。停机后重组 TS 并执行 ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd138.ts -map 0:v:0 -f null -。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63138 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd138-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd138- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd138.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 抓包纠正上述预期：新 SSRC 3614336965 首 RTP 为 1798617798286920 µs，旧 BYE 289120 µs（秒内），新 SR 289241 µs，比旧 BYE 晚 121 µs。转发器先读到 RTP，初始 SR 尚未缓存。未覆盖新 SR 早到。16:03:18.309 新源证据 age_ms=20，18.321 解码恢复。
- 边 11/19 容量 7/12，从首帧接纳，边 10 峰值 2，推取 1886，无队列压力。准入、硬件编码、离线解码各 1886，出口 RTP 37164 无序号或 TS CC 缺口。CLI caller_stop 与离线解码退出 0。
- A-2 提交 940，均值 111.540 ms，P95 桶上界 163.578 ms，峰值 327.540 ms。VLC 抽帧可见运动，迟到 5 次 11–78 ms，缩略图告警。单核平均/峰值 44.74/184.62%，193 次 RSS 首/峰/末 11904/32040/32040 KiB。桌面恢复 4K30，未拔插，不计目标场景通过。

### 2026-12-30 16:07:48 RKMPP b5142f0d 构建

为核对 D137 调度入口全局编码账户及首报顺序，将 codex/hdmi-out b5142f0d 的变更同步至 .229 原工程 /home/tang/MediaTranscode，逐文件校对同步前后 SHA-256。使用 mtenv、ffenv 及 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 1226726，105/105 退出 0。该目录 media_transcode_realtime_video_cli 的 SHA-256 为 4c724ce10c109161040ad890f168528bcaf28edb12952b7e0199e1daa42c5517，未发现 RPATH 或 RUNPATH。仅在 RKMPP 编译。

### 2026-12-30 RKMPP D139 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，第 15 项早到首报告丢失与编码额度核对

使用 b5142f0d 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384/62385 各减 500 发往板机，模式 新首包先到。 同一 CLI 执行两次下列 FFmpeg 命令。保留首段 BYE，第二段首个 RTP 报文到达时先转发第二段首包和首个 SR，再等待 0.008 秒后发旧 BYE。其余未改。 转发器第二段先读 RTCP 后读 RTP，再按上述顺序转发。 仅视频，A/V 漂移不适用。停机后重组 TS 并执行 ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd139.ts -map 0:v:0 -f null -。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63139 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd139-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd139- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd139.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 16:13:18.562 编码器 engine_bytes=67829760 maximum_unit_bytes=5652480 objects=102，12 个最大 AU 的字节额度生效，未施加全峰值负载。新 RTP 34.362319、新 SR 34.362439、旧 BYE 34.370656，新报告早到 8217 µs。34.391 排空，34.405 恢复解码，但新源 236147538 的第一条 generation=1 时钟证据在 39.367，吻合第二份 SR，第一份未生效。
- 边 11/19 容量 7/12，首帧均接收。边 10 峰值 1，推取 1886。18.791 offered=20 blocked=1 waiting_for_access=1 accepted_media=18，全程一次压力。准入、硬件编码各 1886，出口 RTP 37177 无序号或 TS CC 缺口，离线解码 1884。CLI caller_stop 与离线解码退出 0。
- A-2 提交 939，均值 111.829 ms，P95 桶上界 162.529 ms，峰值 327.801 ms。VLC 抽帧可见运动，迟到 5 次 11–78 ms，缩略图告警。单核平均/峰值 45.73/200%，195 次 RSS 首/峰/末 5124/32540/32540 KiB。桌面恢复 4K30，未拔插，不计通过。

### 2026-12-30 16:19:14 RKMPP d01002a0 构建

为复测 D139 早到首报告，将 codex/hdmi-out d01002a0 的变更同步至 .229 原工程 /home/tang/MediaTranscode，逐文件校对同步前后 SHA-256。使用 mtenv、ffenv 及 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 1277966，8/8 退出 0。该目录 media_transcode_realtime_video_cli 的 SHA-256 为 a960f1301d753ce67de5f705558a39770959413a3ed315f2d7953ae4e72ec718，未发现 RPATH 或 RUNPATH。仅在 RKMPP 编译。

### 2026-12-30 RKMPP D140 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，第 15 项早到首报告复测

使用 d01002a0 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384/62385 各减 500 发往板机，模式 新首包先到。 同一 CLI 执行两次下列 FFmpeg 命令。保留首段 BYE，第二段首个 RTP 报文到达时先转发第二段首包和首个 SR，再等待 0.008 秒后发旧 BYE。其余未改。 转发器第二段先读 RTCP 后读 RTP，再按上述顺序转发。 仅视频，A/V 漂移不适用。停机后重组 TS 并执行 ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd140.ts -map 0:v:0 -f null -。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63140 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd140-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd140- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd140.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 新源 788331755 首 RTP 和 SR 抓包均为 16:21:13.494201，旧 BYE 13.502328，排空 13.522，解码恢复 13.537。generation=1 首条时钟证据仍在 18.495，首报告未证实生效，需区分双 socket 处理顺序。
- 边 11/19 容量 7/12，边 10 峰值 2，压力 0。准入、硬编、离线解码均 1886，RTP 37330 包无序号或 TS CC 缺口，CLI caller_stop 和解码退出 0。
- A-2 提交 940，平均 103.037 ms，P95 桶上界 159.384 ms，峰值 359.155 ms。VLC 运动，迟到 5 次 9–76 ms，缩略图报错。单核平均/峰值 40.16/160%，224 次 RSS 首/峰/末 12096/32392/32392 KiB。桌面恢复 4K30，未拔插，不计通过。

### 2026-12-30 RKMPP D141 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，第 15 项早到首报告分离时序

使用 d01002a0 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384/62385 各减 500 发往板机，模式 新首包先到。 同一 CLI 执行两次下列 FFmpeg 命令。保留首段 BYE，第二段首个 RTP 报文到达时先转发第二段首包和首个 SR，再等待 0.008 秒后发旧 BYE。其余未改。 转发器第二段先读 RTCP 后读 RTP，再按上述顺序转发。 在新首 RTP 与 SR 之间再间隔 3 ms。 仅视频，A/V 漂移不适用。停机后重组 TS 并执行 ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd141.ts -map 0:v:0 -f null -。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63141 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd141-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd141- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd141.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 新源 2381627387 首 RTP 16:24:54.505128、SR 54.508321、旧 BYE 54.516471。54.537 排空并发布 generation=1 时钟证据，age_ms=28，54.548 恢复解码。仅证明 RTP 先到，D140 同时到达仍有反例。
- 边 11/19 容量 7/12，边 10 峰值 1，压力 0。准入、硬编、离线解码均 1886，RTP 37266 包无序号或 TS CC 缺口，CLI caller_stop 和解码退出 0。
- A-2 提交 939，平均 115.965 ms，P95 桶上界 165.675 ms，峰值 330.274 ms。VLC 运动，迟到 5 次 10–77 ms，缩略图报错。单核平均/峰值 43.93/400%，203 次 RSS 首/峰 12052/32592 KiB，末样本为 0。桌面恢复 4K30，未拔插，不计整体验收通过。

### 2026-12-30 RKMPP D142 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，第 15 项SR 早于 RTP 丢失复现

同一 CLI 两次发流，保留旧 BYE，新源先发 SR，3 ms 后首 RTP，再过 8 ms 发旧 BYE。 仅视频，A/V 漂移不适用。停机后重组 TS 并执行 ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd142.ts -map 0:v:0 -f null -。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63142 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd142-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd142- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd142.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 16:28:33.423313 新 SR，33.426400 首 RTP，33.434532 旧 BYE。33.454 排空，33.466 恢复解码，38.432 才建立新时钟，首报告丢失。
- 准入、硬编、离线解码均 1886，压力 0，RTP 37289 包无序号或 TS CC 缺口，CLI caller_stop 和解码退出 0。
- A-2 提交 941，平均 113.207 ms，P95 桶上界 164.626 ms，峰值 328.287 ms。VLC 运动，迟到 5 次 11–78 ms，缩略图报错。单核平均/峰值 42.90/320%，206 次 RSS 首/峰/末 12044/32628/32628 KiB。桌面恢复 4K30，未拔插，不计通过。

### 2026-12-30 16:31:43 RKMPP 1affd89d 构建

为验证 D142 首 SR 早于 RTP，将 codex/hdmi-out 1affd89d 的变更同步至 .229 原工程 /home/tang/MediaTranscode，逐文件校对同步前后 SHA-256。使用 mtenv、ffenv 及 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 1330548，8/8 退出 0。该目录 media_transcode_realtime_video_cli 的 SHA-256 为 48ae5e53bae1a57498653e8e79913fcc9e0725211ebd66bce2ee306681d39821，未发现 RPATH 或 RUNPATH。仅在 RKMPP 编译。

### 2026-12-30 RKMPP D143 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，第 15 项SR 早于 RTP 生效但启动少三帧

同一 CLI 两次发流，保留旧 BYE，新源先发 SR，3 ms 后首 RTP，再过 8 ms 发旧 BYE。 仅视频，A/V 漂移不适用。停机后重组 TS 并执行 ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd143.ts -map 0:v:0 -f null -。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63143 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd143-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd143- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd143.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 16:33:34.326780 新 SR，34.329922 首 RTP，34.338035 旧 BYE。34.361 排空并发布 generation=1 时钟，age_ms=34，34.375 恢复解码。首报告生效。
- 18.703 输出 2 边 19 queued=12 capacity=12 offered=19 blocked=1 accepted_media=18。准入、硬编各 1886，离线解码 1883，出口 RTP 37078 包无序号或 TS CC 缺口，CLI caller_stop 与解码退出 0。启动压力未消除。
- A-2 提交 940，平均 111.172 ms，P95 桶上界 166.724 ms，峰值 329.909 ms。VLC 运动，迟到 5 次 11–78 ms，缩略图报错。单核平均/峰值 45.24/123.08%，190 次 RSS 首/峰/末 12032/32284/32284 KiB。桌面恢复 4K30，未拔插，不计通过。

### 2026-12-30 16:42:10 RKMPP 942dbff3 构建

为验证 D143 启动突发容量，将 codex/hdmi-out 942dbff3 的变更同步至 .229 原工程 /home/tang/MediaTranscode，逐文件校对同步前后 SHA-256。使用 mtenv、ffenv 及 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 1372099，48/48 退出 0。该目录 media_transcode_realtime_video_cli 的 SHA-256 为 d0667b38b044717c3f6db60e07cc5efa8929b9e51b10d536edcb6e6c49f09d6c，未发现 RPATH 或 RUNPATH。同日 16:39:16 同工程、同目录与依赖，分支 56c4796e 同步后 8 核 PID 1356775 退出 1，MediaRealtimeVideoRuntimePlanner.cpp:410 的 RTSP 初始化缺字段，无新交付物，本次已修复。

### 2026-12-30 RKMPP D144 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，第 15 项封存预读计入启动容量复测

同一 CLI 两次发流，保留旧 BYE，新源先发 SR，3 ms 后首 RTP，再过 8 ms 发旧 BYE。 仅视频，A/V 漂移不适用。停机后重组 TS 并执行 ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd144.ts -map 0:v:0 -f null -。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63144 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd144-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd144- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd144.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 16:45:37.911373 新 SR，37.914429 首 RTP，37.922568 旧 BYE。37.943 排空并发布 generation=1 时钟，age_ms=31，37.955 恢复解码。
- 输出 2 边 19 容量 21，首帧接收。编码额度 118702080=21×5652480 字节，objects=129。压力 0，准入、硬编、离线解码各 1886，出口 RTP 37283 包无序号或 TS CC 缺口，CLI caller_stop 与解码退出 0。单次复测没有复现 D143 启动丢帧。
- A-2 提交 940，平均 107.249 ms，P95 桶上界 164.626 ms，峰值 317.374 ms。VLC 运动，迟到 5 次 16–83 ms，缩略图报错。单核平均/峰值 42.37/160%，208 次 RSS 首/峰/末 2428/32752/32752 KiB。桌面恢复 4K30，未拔插，不计整体验收通过。

### 2026-12-30 RKMPP D145 RTP HEVC 11531 kb/s 2560×1440p60 → HDMI OUT 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s，第 15 项孤立异源包抢占切换身份导致退出

使用 942dbff3 与 D67 的 ffenv 默认配套库 560734e83-mt-async-reencode-thread-a8865b46 和 92aec19-mt-pps-cbr-0bba7904。临时转发器仅绑定本机回环输入，62384/62385 各减 500 发往板机，模式 BYE 紧邻新首包。 同一 CLI 执行两次下列 FFmpeg 命令。保留首段 BYE，第二段首个 RTP 报文到达时先转发旧 BYE，紧接着发第二段首包，再转发第二段首个 SR。其余未改。 旧 BYE 前 2 ms 额外转发一份仅 SSRC 最低位翻转的旧源末包。 仅视频，A/V 漂移不适用。停机后重组 TS 并执行 ffmpeg -hide_banner -nostdin -v warning -stats -i /tmp/mtd145.ts -map 0:v:0 -f null -。

```sh
vlc.exe --extraintf=rc --rc-host=127.0.0.1:63145 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd145-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd145- --scene-path=$OUT rtp://@:62020
$CLI --media-id hdmi-rtp-reg --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://$BOARD:61884 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --output-layout mpegts --output-transport rtp --progress-timeout-ms 12000 --rtp-host $PLAYER --rtp-port 62020 --sdp /tmp/mtd145.sdp --video-codec h264 --rc cbr --bitrate 12000 --width 2560 --height 1440 --fps 60 --gop 120 --no-audio --hdmi-out $PORT_1 --hdmi-out $PORT_2
ffmpeg -hide_banner -nostdin -re -i $HEVC -map 0:v:0 -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -cname hdmi-source -rtpflags send_bye 'rtp://127.0.0.1:62384?rtcpport=62385&pkt_size=1200'
```

- 16:49:40.414 旧源 717524157 的孤立异源末包 717524156 进入等待，40.416092 旧 BYE、新源 1807187413 的 RTP 与 SR 到达。节点 1 报 Unsupported: RTP closing has multiple successor senders in a single-source session，CLI 退出 1，链路中断。
- 准入 943，压力 0，离线解码 941 帧退出 0，出口 RTP 18174 包无序号或 TS CC 缺口。
- A-2 提交 468，平均 114.040 ms，P95 桶上界 163.578 ms，峰值 165.721 ms。VLC 仅见首段，迟到 5 次 10–77 ms，缩略图报错。单核平均/峰值 66.41/184.62%，83 次 RSS 首/峰/末 3400/33352/32756 KiB。桌面恢复 4K30，未拔插，失败。

### 2026-12-30 16:53:44 RKMPP 07db57bf 构建

为复测 D145 孤立异源报文，将 codex/hdmi-out 07db57bf 的变更同步至 .229 原工程 /home/tang/MediaTranscode，逐文件校对同步前后 SHA-256。使用 mtenv、ffenv 及 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 1412142，155/155 退出 0。该目录 media_transcode_realtime_video_cli 的 SHA-256 为 48efaa545f39b16aff746722e7d59c050720e34e83d48c060f598307f2b5155d，未发现 RPATH 或 RUNPATH。有 FFmpeg pix_fmts 弃用警告。

### RKMPP D146 异源包复测准备中断

07db57bf，VLC PID 39632。启动监听后本机检查进程退出 -1073741502，VLC 宿主退出 1073807364，未确认监听就绪。未启动 CLI 和 FFmpeg，无媒体指标，不计通过。复核两台设备均无本轮临时文件，板机 lightdm active，VLC 已退出。

`vlc.exe --extraintf=rc --rc-host=127.0.0.1:63146 --rc-quiet --no-one-instance --network-caching=1000 --verbose=2 --file-logging --logfile=$OUT/mtd146-vlc.log --video-filter=scene --scene-ratio=180 --scene-width=384 --scene-height=216 --scene-format=png --scene-prefix=mtd146- --scene-path=$OUT rtp://@:62020`

### 2026-12-31 RKMPP D147 HEVC RTP 11531 kb/s 2560×1440p60 → HDMI 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s

07db57bf 重放 D145。水扇 HEVC 派生文件 SHA-256 66beb2df495a6cf949ffed2ef7f00f79443a22ce5f3959704ac13886116b92fe。两次发流，旧 BYE 前约 2 ms 插入旧源末包副本，仅翻转 SSRC 最低位。未拔插，无音频，未测 A/V 漂移。

- 09:11:43.595 异源 2352785691 到达，43.618 旧源排空，43.627 解出新源首帧，09:11:59.285 第二段排空。丢弃候选包 1，准入 1886，队列压力 0。出口 RTP 37529 包无序号或 TS CC 缺口，离线解码 1886 帧退出 0。PTS 步长 1500 共 1883 次，切换附近另有 7914 和 11100。CLI 源结束后仍运行，主动停止 caller_stop 退出 0。
- HDMI-A-2 提交 941，平均 109.088 ms，P95 桶上界 163.578 ms，峰值 333.864 ms。A-1 无提交。VLC 可见运动，19 次迟到 11–513 ms，未确认原因。单核 CPU 平均/峰值 38.20/266.67%，233 次 RSS 首/峰/末 2676/32356/32356 KiB。桌面恢复 4K30。本次未复现退出，未通过整体验收。

命令与 D145 同，编号 147，VLC 控制端口 63147。离线解码在结束抓包后执行。完整命令与转发器保存在本机 out/build/hdmi-evidence/D147.md。

复核 CLI、监控、收发端抓包、转发及编解码 PID 无残留，VLC 退出 0。两台设备与本机 D147 临时产物已清理。离线解码仍提示 MPP client 12 driver is not ready，未据此认定驱动状态正常。

### 2026-12-31 RKMPP D148 HEVC RTP 11531 kb/s 2560×1440p60 → HDMI 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s

07db57bf，沿用 D147 水扇源及命令，编号 148，VLC 控制端口 63148。只改变转发顺序。入口抓包 09:17:39.359522 孤立 SSRC 963ce2d3，.375710 和 .375974 真源 b90c4f58 序号 242、243，.385093 旧源 963ce2d2 BYE。真源仅等待 9.383 ms，节点 1 却在 .380 返回 Unsupported: RTP source identity changed; shared playback session requires replanning。CLI 退出 1，复现跨候选期限错误。

- 准入 943，出口 18172 RTP 包无序号或 TS CC 缺口，离线解码 941 帧退出 0。A-2 提交 468，平均 115.170 ms，P95 桶上界 165.675 ms，最大 178.365 ms。VLC 首段有画面，5 次迟到 16–83 ms。无音频，不测漂移。
- 单核 CPU 平均/峰值 68.96/160%，79 次 RSS 首/峰/末 12032/33028/32332 KiB。桌面恢复 4K30，未拔插。此前 udevadm monitor --kernel --subsystem-match=drm --property（PID 701729）未收到事件，已停止。两名审查者对 8ca434ec 均判 FAIL，仍需处理跨排空验证、迟到 SR 和候选检索开销。

### 2026-12-31 09:23:09 RKMPP 65662e7a 构建

为复测 D148，将 codex/hdmi-out 65662e7a 的六个变更文件同步至 .229 /home/tang/MediaTranscode，逐文件校验同步前后内容。mtenv、ffenv 前缀 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 727062 完成 180/180，退出 0。该目录 media_transcode_realtime_video_cli SHA-256 为 4cfbd31c8e936bf080e905fbdb94addee878cc896b9866387a735af6b51f1392，未见 RPATH/RUNPATH。

### 2026-12-31 RKMPP D149 HEVC RTP 11531 kb/s 2560×1440p60 → HDMI 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s

65662e7a 复用 D148 水扇源及转发逻辑，编号 149，控制端口 63149。入口抓包 09:31:10.749349 孤立包，.765485 新源 RTP 及 SR，.765639 次包，.774731 旧 BYE。孤立包到 BYE 25.382 ms 超过窗口 20.132 ms，新源仅等 9.246 ms。丢弃候选 1，.795 排空，.810 解出新帧。与 D148 不同，本轮 SR 随首包到达，仍需明确延后 SR 复测。

- 准入和离线解码各 1886，出口 RTP 37341 包无序号或 TS CC 缺口。CLI caller_stop、解码及 VLC 退出 0。A-2 提交 940，平均 105.492 ms，P95 桶上界 159.384 ms，峰值 376.801 ms。VLC 有运动，5 次迟到 9–76 ms。
- 单核 CPU 平均/峰值 40.86/177.78%，211 次 RSS 首/峰/末 4696/32028/32028 KiB。无音频不测漂移，桌面恢复 4K30，未拔插，不计完整验收通过。

### 2026-12-31 RKMPP D150 HEVC RTP 11531 kb/s 2560×1440p60 → HDMI 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s

65662e7a 使用 D148 水扇源与命令，编号 150，控制端口 63150，延后新 SR 至旧 BYE 之后发送。09:34:41.629124 孤立包，.645242 新源连续两包，.654398 旧 BYE、新 SR 同时间戳按此顺序入抓包。孤立包到 BYE 25.274 ms 超过窗口 20.141 ms，新源等待 9.156 ms。丢弃候选 1，.675 排空，.685 解出新帧，未复现 D148 退出。

- 准入和离线解码各 1886，出口 RTP 37330 包无序号或 TS CC 缺口。CLI caller_stop、解码及 VLC 退出 0。A-2 提交 940，平均 114.747 ms，P95 桶上界 164.626 ms，峰值 377.114 ms。VLC 可见运动，5 次迟到 20–87 ms。
- 单核 CPU 平均/峰值 38.91/240%，209 次 RSS 首/峰/末 9012/31920/31920 KiB。无音频不测漂移，桌面恢复 4K30，未拔插，不计完整验收通过。

### 2026-12-31 RKMPP D151 HEVC RTP 11531 kb/s 2560×1440p60 → HDMI 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s

65662e7a，D147 水扇命令编号改 151，控制端口 63151。入口抓包 09:38:02.429434 旧 BYE，60.136 ms 后插入孤立异源末包，3.060 ms 后真实新源首 RTP，随后 SR 和第二包。排空窗口 20.113 ms。节点将孤立包 3987412762 当作当前源，等待其退出，.513 报 Unsupported: RTP source identity changed; shared playback session requires replanning。CLI 退出 1。

- 候选丢弃 0，损坏 1，准入和离线解码各 943，出口 RTP 18216 包无序号或 TS CC 缺口。解码、VLC 退出 0。A-2 提交 471，平均 114.399 ms，P95 桶上界 168.821 ms，峰值 387.382 ms。VLC 首段有运动，7 次迟到 9–77 ms。
- 单核 CPU 平均/峰值 69.74/200%，81 次 RSS 首/峰/末 12020/32372/32268 KiB。无音频不测漂移，桌面恢复 4K30，未拔插，失败。

### 2026-12-31 09:41:46 RKMPP eb3644ef 构建

为复测 D151，将 codex/hdmi-out eb3644ef 的三个变更文件同步至 .229 /home/tang/MediaTranscode，校验同步前后内容。mtenv、ffenv 前缀 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 803016 完成 8/8，退出 0。该目录 media_transcode_realtime_video_cli SHA-256 为 319d99403e7f8cc3df4d99b42fa1ed5fef609d76828b2a352ec7603aebed447e，未见 RPATH/RUNPATH。

### 2026-12-31 RKMPP D152 HEVC RTP 11531 kb/s 2560×1440p60 → HDMI 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s

eb3644ef，沿用 D151 水扇命令，编号 152，控制端口 63152。09:43:43.446435 旧 BYE，.466 旧源排空，.506659 孤立包，.509829 真源首 RTP，.509968 SR，.510145 第二包，.535 解出首帧。丢弃 1 个候选，未复现 D151 身份抢占。仍需验证跨排空首包及迟到旧源 SR。

- 出口 RTP 37077 包无序号或 TS CC 缺口，离线解码 1886 帧。CLI caller_stop、解码、VLC 退出 0。A-2 提交 939，平均 98.555 ms，P95 桶上界 158.335 ms，峰值 357.414 ms。VLC 可见运动，5 次迟到 14–81 ms。
- 单核 CPU 平均/峰值 48.30/246.15%，186 次 RSS 首/峰/末 11932/32936/32936 KiB。无音频不测漂移，桌面恢复 4K30，未拔插，不计完整验收通过。

### 2026-12-31 RKMPP D153 HEVC RTP 11531 kb/s 2560×1440p60 → HDMI 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s

eb3644ef，沿用 D147 水扇命令，编号 153，控制端口 63153。09:46:50.576135 旧 BYE，.590233 新首包，.596 旧源排空，.603423 新 SR 和次包，.616 解出新首帧。首包与次包分处排空边界两侧，候选丢弃 0，损坏 0。

- 准入和出口离线解码各 1886，RTP 37023 包无序号或 TS CC 缺口。CLI caller_stop、解码、VLC 退出 0。A-2 提交 940，平均 106.483 ms，P95 桶上界 162.529 ms，峰值 323.871 ms。VLC 可见运动，5 次迟到 20–87 ms。
- 单核 CPU 平均/峰值 50.21/320%，176 次 RSS 首/峰/末 3436/32632/32632 KiB。无音频不测漂移，桌面恢复 4K30，未拔插，不计完整验收通过。

### 2026-12-31 RKMPP D154 HEVC RTP 11531 kb/s 2560×1440p60 → HDMI 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s

eb3644ef，D147 水扇命令编号 154，控制端口 63154，连续发流三次。入口 09:50:03.583434 第三源 ac644d0d 首包，.586645 重放第一源 62d9e138 的普通 SR，.589765 第二源 e4888f16 BYE、第三源 SR 与次包。节点 1 在 .590 报 Unsupported: Multiple confirmed RTP successors，CLI 退出 1。首次离线检查误指已清理的 D149 文件，未读到内容，已用 D154 重查。

- 准入 1886，出口 RTP 36581 包无序号或 TS CC 缺口，离线解码 1884，第三段缺失。解码、VLC 退出 0。A-2 提交 939，平均 110.172 ms，P95 桶上界 165.675 ms，峰值 315.597 ms。VLC 可见运动，5 次迟到 9–76 ms。
- 单核 CPU 平均/峰值 69.66/266.67%，134 次 RSS 首/峰/末 3368/32716/32612 KiB。无音频不测漂移，桌面恢复 4K30，未拔插，失败。

### 2026-12-31 09:53:24 RKMPP fee59a65 构建

为复测 D154，将 codex/hdmi-out fee59a65 的三个文件同步至 .229 /home/tang/MediaTranscode，核对同步前后内容。mtenv、ffenv 前缀 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 845360 完成 8/8，退出 0。该目录 media_transcode_realtime_video_cli SHA-256 为 3546c0b9ed2aea74eab905ff67f7594455e41f57c839ded988a0ba94b0ba805c，未见 RPATH/RUNPATH。

### 2026-12-31 RKMPP D155 HEVC RTP 11531 kb/s 2560×1440p60 → HDMI 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s

fee59a65，沿用 D154 三段水扇命令，编号 155，控制端口 63155。入口 09:55:35.851272 第三源 98a47fd8 首包，.854395 第一源 ad20849b 普通 SR，.857522 第二源 f3182894 BYE，.857523 第三源 SR，.857748 次包。未复现 D154 退出。

- 三段准入和离线解码各 2829，损坏 0，RTP 55689 包无序号或 TS CC 缺口。CLI caller_stop、解码、VLC 退出 0。A-2 提交 1411，平均 109.185 ms，P95 桶上界 162.529 ms，峰值 341.282 ms。VLC 可见运动，5 次迟到 10–77 ms。
- 单核 CPU 平均/峰值 47.14/320%，264 次 RSS 首/峰/末 11860/32156/32156 KiB。无音频不测漂移，桌面恢复 4K30，未拔插，不计完整验收通过。两位审查者对 fee59a65 仍判 FAIL，候选独立过期、断序重置、预算硬上限及跨代迟到 RTP 尚未闭环。

### 2026-12-31 RKMPP D156 HEVC RTP 11531 kb/s 2560×1440p60 → HDMI 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s

fee59a65，沿用 D150 水扇命令，编号 156，控制端口 63156。09:58:56.840731 孤立包，.856854 新首包，.865069 次包，.867100 旧 BYE 和新 SR。窗口 20.107 ms，两次进入等待。只注入一个孤立包，却丢弃两个候选包，证实新源首包随孤立包被清除。

- 准入和离线解码各 1886，损坏 0，出口 RTP 36992 包无序号或 TS CC 缺口。CLI caller_stop、解码、VLC 退出 0。A-2 提交 939，平均 112.518 ms，P95 桶上界 162.529 ms，峰值 342.045 ms。VLC 可见运动，9 次迟到 15–82 ms。
- 单核 CPU 平均/峰值 51.22/400%，175 次 RSS 首/峰/末 4200/32220/32220 KiB。无音频不测漂移，桌面恢复 4K30，未拔插，候选保留失败。

### 2026-12-31 10:02:33 RKMPP 2d269734 构建

为复测 D156，将 codex/hdmi-out 2d269734 的五个文件同步至 .229 /home/tang/MediaTranscode，核对同步前后内容。mtenv、ffenv 前缀 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 878522 完成 155/155，退出 0。该目录 media_transcode_realtime_video_cli SHA-256 为 61a5fc21f268153f2ce581ce778ed097a61af497c62b66a40a761156c68c21be，未见 RPATH/RUNPATH。

### 2026-12-31 RKMPP D157 HEVC RTP 11531 kb/s 2560×1440p60 → HDMI 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s

2d269734，沿用 D156 水扇命令，编号 157，控制端口 63157。10:10:06.880884 孤立包，.897014 新首包，.905214 次包，.907259 旧 BYE 和新 SR。窗口 21.154 ms，一次进入等待，仅丢弃 1 个候选包。未复现 D156 误删。未施加预算峰值负载。

- 准入和离线解码各 1886，损坏 0，出口 RTP 37314 包无序号或 TS CC 缺口。CLI caller_stop、解码、VLC 退出 0。A-2 提交 939，平均 105.795 ms，P95 桶上界 164.626 ms，峰值 336.037 ms。VLC 可见运动，5 次迟到 12–79 ms。
- 单核 CPU 平均/峰值 42.99/200%，210 次 RSS 首/峰/末 7804/32212/32212 KiB。无音频不测漂移，桌面恢复 4K30，未拔插，不计完整验收通过。

### 2026-12-31 RKMPP D158 HEVC RTP 11531 kb/s 2560×1440p60 → HDMI 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s

2d269734，沿用 D152 水扇命令，编号 158，控制端口 63158。10:15:16.072577 旧 BYE，.132849 新源首包副本序号加 30000，.135974、.136193 连续合法包，.138239 新 SR。丢弃候选 0，第二段无输出，复现失败。

- 准入和离线解码各 943/1886，损坏 0，出口 RTP 18958 包无序号或 TS CC 缺口。CLI caller_stop、解码、VLC 退出 0。A-2 提交 470，平均 116.256 ms，P95 桶上界 164.626 ms，峰值 365.947 ms。VLC 第一段可见运动，5 次迟到 10–77 ms。
- 单核 CPU 平均/峰值 33.12/320%，167 次 RSS 首/峰/末 11884/32728/32728 KiB。无音频不测漂移，桌面恢复 4K30，未拔插。

### 2026-12-31 10:18:11 RKMPP c4a1a918 构建

为复测 D158，将 codex/hdmi-out c4a1a918 的文件同步至 .229 /home/tang/MediaTranscode，核对同步前后内容。mtenv、ffenv 前缀 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 937499 完成 155/155，退出 0。该目录 media_transcode_realtime_video_cli SHA-256 为 5d700c6a8e3c63bebd335cc721e403e094ed0bcd2028257af6d7f260e566913b，未见 RPATH/RUNPATH。

### 2026-12-31 RKMPP D159 HEVC RTP 11531 kb/s 2560×1440p60 → HDMI 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s

c4a1a918，沿用 D158 水扇命令，编号 159，控制端口 63159。10:25:39.563034 旧 BYE，.623311 新源首包副本序号加 30000，.626431、.626649 连续合法包，.628726 新 SR。丢弃候选 1，.653 解码恢复首帧。

- 准入和离线解码各 1886，损坏 0，出口 RTP 36751 包无序号或 TS CC 缺口。CLI caller_stop、解码、VLC 退出 0。A-2 提交 939，平均 111.003 ms，P95 桶上界 166.724 ms，峰值 368.532 ms。VLC 可见运动，5 次迟到 10–77 ms。
- 单核 CPU 平均/峰值 63.52/400%，148 次 RSS 首/峰/末 11484/32012/32012 KiB。无音频不测漂移，桌面恢复 4K30，未拔插，不计完整验收通过。

### 2026-12-31 RKMPP D160 HEVC RTP 11531 kb/s 2560×1440p60 → HDMI 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s

c4a1a918，沿用 D155 三段水扇命令，编号 160，控制端口 63160。10:28:53.633466 B BYE，.693722 回送 A 首两个 RTP 包，.696870 C 首包。旧 A 被重新选中，.717 节点 1 报 Unsupported: RTP source identity changed; shared playback session requires replanning，CLI 退出 1。

- 准入和离线解码各 1886/2829，损坏 0，出口 RTP 36611 包无序号或 TS CC 缺口。解码、VLC 退出 0。A-2 中止前提交 941，平均 111.326 ms，P95 桶上界 162.529 ms，峰值 358.033 ms。VLC 可见运动，5 次迟到 11–78 ms。
- 单核 CPU 平均/峰值 65.39/218.18%，133 次 RSS 首/峰/末 11740/32324/32324 KiB。无音频不测漂移，桌面恢复 4K30，未拔插。

### 2026-12-31 10:31:13 RKMPP 16422e3e 构建

为复测 D160，将 codex/hdmi-out 16422e3e 的文件同步至 .229 /home/tang/MediaTranscode，核对同步前后内容。mtenv、ffenv 前缀 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 992637 完成 4/4，退出 0。该目录 media_transcode_realtime_video_cli SHA-256 为 4bcefe7625b1004ed7f236812306f4b9fc5750965832200f2acef3f40b1f3d91，未见 RPATH/RUNPATH。

### 2026-12-31 RKMPP D161 HEVC RTP 11531 kb/s 2560×1440p60 → HDMI 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s

16422e3e，沿用 D160 三段水扇命令，编号 161，控制端口 63161。10:33:31.047974 B BYE，.108188 回送 A 首两个 RTP 包，.111362 C 首包，.135 恢复解码。首次停止因沿用前轮 PID 被核验拦截，抓包尚未闭合时解析断言失败，再读同名 TS 触发 FileExistsError。按当轮 PID 收尾，改用独立 .closed.ts 重新读取完整抓包。

- 准入和完整离线解码各 2829，损坏 0，出口 RTP 57855 包无序号或 TS CC 缺口。CLI caller_stop、解码、VLC 退出 0。A-2 提交 1412，平均 112.057 ms，P95 桶上界 166.724 ms，峰值 351.189 ms。VLC 可见运动，6 次迟到 15–82 ms。
- 单核 CPU 平均/峰值 26.02/177.78%，495 次 RSS 首/峰/末 11728/31864/31864 KiB，含停源等待期。无音频不测漂移，桌面恢复 4K30，未拔插。仅覆盖 C 到达前的迟到包，不计完整验收通过。

### 2026-12-31 RKMPP D162 HEVC RTP 11531 kb/s 2560×1440p60 → HDMI 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s

16422e3e，沿用 D159 水扇命令，编号 162，控制端口 63162。10:38:40.170797 旧 BYE，.230959 新源首包副本序号加 30000，.232033 新 SR，.234107、.234271 连续合法包。丢弃候选 0，第二段无输出。

- 准入和离线解码各 943/1886，损坏 0，出口 RTP 18849 包无序号或 TS CC 缺口。CLI caller_stop、解码、VLC 退出 0。A-2 提交 471，平均 112.462 ms，P95 桶上界 167.772 ms，峰值 364.254 ms。VLC 第一段可见运动，5 次迟到 11–78 ms。
- 单核 CPU 平均/峰值 35.07/266.67%，148 次 RSS 首/峰/末 11952/31840/31840 KiB。无音频不测漂移，桌面恢复 4K30，未拔插。

### 2026-12-31 10:41:18 RKMPP bc861fd4 构建

为复测 D162，将 codex/hdmi-out bc861fd4 的文件同步至 .229 /home/tang/MediaTranscode，核对同步前后内容。mtenv、ffenv 前缀 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 1029027 完成 5/5，退出 0。该目录 media_transcode_realtime_video_cli SHA-256 为 e3fb48aefa1b162768fe65500c17b5d9e907b93da3249b6bc12f25bbad6c0eac，未见 RPATH/RUNPATH。

### 2026-12-31 RKMPP D163 HEVC RTP 11531 kb/s 2560×1440p60 → HDMI 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s

bc861fd4，沿用 D162 水扇命令，编号 163，控制端口 63163。10:43:15.601978 旧 BYE，.662280 新源首包副本序号加 30000，.663456 新 SR，.665626、.665940 连续合法包。丢弃候选 1，.691 解码恢复首帧。

- 准入和离线解码各 1886，损坏 0，出口 RTP 36959 包无序号或 TS CC 缺口。CLI caller_stop、解码、VLC 退出 0。A-2 提交 940，平均 113.460 ms，P95 桶上界 168.821 ms，峰值 385.187 ms。VLC 可见运动，6 次迟到 11–78 ms。
- 单核 CPU 平均/峰值 51.64/160%，172 次 RSS 首/峰/末 11908/32428/32428 KiB。无音频不测漂移，桌面恢复 4K30，未拔插，不计完整验收通过。

### 2026-12-31 RKMPP D164 HEVC RTP 11531 kb/s 2560×1440p60 → HDMI 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s

bc861fd4，沿用 D161 三段水扇命令，编号 164，控制端口 63164。10:46:46.261035 B BYE，.321274 C 首包，.338783 首帧末包，.341971 回送 A 首两个 RTP 包。误入 await_departure，节点 1 报 Unsupported: RTP source identity changed; shared playback session requires replanning，CLI 退出 1。

- 准入 1895/2829，损坏 0，离线解码 1886，出口 RTP 36613 包无序号或 TS CC 缺口。解码、VLC 退出 0。A-2 中止前提交 943，平均 108.119 ms，P95 桶上界 163.578 ms，峰值 346.449 ms。VLC 可见运动，5 次迟到 10–77 ms。
- 单核 CPU 平均/峰值 66.08/266.67%，138 次 RSS 首/峰/末 11904/32664/32560 KiB。无音频不测漂移，桌面恢复 4K30，未拔插。

### 2026-12-31 10:49:20 RKMPP 6987b76d 构建

为复测 D164，将 codex/hdmi-out 6987b76d 的文件同步至 .229 /home/tang/MediaTranscode，核对同步前后内容。mtenv、ffenv 前缀 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 1057547 完成 5/5，退出 0。该目录 media_transcode_realtime_video_cli SHA-256 为 cffe8569d6ce003b051acc784ee6cd18b02d05e54ccdec047633eab6f13d1860，未见 RPATH/RUNPATH。

### 2026-12-31 RKMPP D165 HEVC RTP 11531 kb/s 2560×1440p60 → HDMI 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s

6987b76d，沿用 D164 三段水扇命令，编号 165，控制端口 63165。10:51:34.525973 B BYE，.586151 C 首包，.590330 首帧末包，.593437 回送 A 首两个 RTP 包。未复现退出。按 RFC 3550 §6.2.1 防止迟到包重新建立成员关系，当前实现保留前两代退出身份至 C 开始排空，此时 A 可重新竞争。该范围是项目选择，未覆盖 C 排空时的 A 复用。

- 准入和离线解码各 2829，损坏 0，出口 RTP 55239 包无序号或 TS CC 缺口。CLI caller_stop、解码、VLC 退出 0。A-2 提交 1411，平均 106.193 ms，P95 桶上界 164.626 ms，峰值 342.412 ms。VLC 可见运动，11 次迟到 8–79 ms。
- 单核 CPU 平均/峰值 58.15/320%，215 次 RSS 首/峰/末 11948/32436/32436 KiB。无音频不测漂移，桌面恢复 4K30，未拔插，不计完整验收通过。

### 2026-12-31 RKMPP D166 HEVC RTP 11531 kb/s 2560×1440p60 → HDMI 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s

6987b76d，沿用 D163 两段水扇命令，编号 166，控制端口 63166。10:54:42.041084 A BYE，.043186 X SR/SDES（B 首报告的 SSRC 异或 1），.045273 B 首两包，.047433 B SR。节点 1 报 Unsupported: RTCP replay has multiple successor senders，CLI 退出 1。

- 准入 943/1886，损坏 0，离线解码 941，出口 RTP 18181 包无序号或 TS CC 缺口。解码、VLC 退出 0。A-2 中止前提交 469，平均 110.858 ms，P95 桶上界 167.772 ms，峰值 176.588 ms。VLC 可见运动，4 次迟到 24–74 ms。
- 单核 CPU 平均/峰值 68.32/266.67%，78 次 RSS 首/峰/末 11824/32012/32012 KiB。无音频不测漂移，桌面恢复 4K30，未拔插。

### 2026-12-31 10:57:36 RKMPP 0aef1c09 构建

为复测 D166，将 codex/hdmi-out 0aef1c09 的文件同步至 .229 /home/tang/MediaTranscode，核对同步前后内容。mtenv、ffenv 前缀 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 1087091 完成 8/8，退出 0。该目录 media_transcode_realtime_video_cli SHA-256 为 b82a7ebcb0c0c3cba5de01f3762b356dad04c569436d774fff641b1a495e4078，未见 RPATH/RUNPATH。

### 2026-12-31 RKMPP D167 HEVC RTP 11531 kb/s 2560×1440p60 → HDMI 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s

0aef1c09，沿用 D166 两段水扇命令，编号 167，控制端口 63167。10:59:33.628757 A BYE，.630862 X SR/SDES，.632945、.633065 B 首两包，.635111 B SR。未复现异源报告导致退出。未覆盖同源重启的混合报告顺序及旧 BYE。

- 准入和离线解码各 1886，损坏 0，出口 RTP 36764 包无序号或 TS CC 缺口。CLI caller_stop、解码、VLC 退出 0。A-2 提交 940，平均 109.848 ms，P95 桶上界 162.529 ms，峰值 293.768 ms。VLC 可见运动，5 次迟到 12–79 ms。
- 单核 CPU 平均/峰值 56.95/200%，150 次 RSS 首/峰/末 11904/32128/32128 KiB。无音频不测漂移，桌面恢复 4K30，未拔插，不计完整验收通过。

### 2026-12-31 RKMPP D168 HEVC RTP 11531 kb/s 2560×1440p60 → HDMI 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s

0aef1c09，沿用 D167 两段水扇命令，编号 168，控制端口 63168，FFmpeg 两次均增加 -ssrc 123456789。第一段结束发 SR/SDES(123456788)+BYE(123456789)，等 60 ms 再发同源新 SR，2 ms 后发 RTP。排空点 943、1886，重启探测 2 次确认 1 次，丢弃候选 1，未复现旧 BYE 重复关闭。重排窗口 20.139 ms。

- 准入和离线解码各 1886，损坏 0，出口 RTP 36739 包无序号或 TS CC 缺口。CLI caller_stop、解码、VLC 退出 0。A-2 提交 940，平均 115.786 ms，P95 桶上界 165.675 ms，峰值 381.997 ms。VLC 可见运动，4 次迟到 22–72 ms。
- 单核 CPU 平均/峰值 61.75/400%，151 次 RSS 首/峰/末 11772/32156/32156 KiB。无音频不测漂移，桌面恢复 4K30，未拔插，不计完整验收通过。

### 2026-12-31 RKMPP D169 HEVC RTP 11531 kb/s 2560×1440p60 → HDMI 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s

0aef1c09，沿用 D168 两段水扇命令，编号 169，控制端口 63169。11:05:28.628940 正常 BYE，.689202 混合 SR(X,A)，A 使用上一段最后一份不含 BYE 的报告，NTP eee044fc66a7ef9d，.691440 新 SR(A) NTP eee044fd4353f7ce，.693657、.693961 同源 RTP 对。确认重启 1 次，.694 节点 1 报 InvalidArgument: RTCP sender report NTP timestamp regressed，CLI 退出 1。

- 准入和离线解码各 943/1886，损坏 0，出口 RTP 18216 包无序号或 TS CC 缺口。解码、VLC 退出 0。A-2 中止前提交 470，平均 109.934 ms，P95 桶上界 160.432 ms，峰值 358.405 ms。VLC 可见运动，5 次迟到 21–88 ms。
- 单核 CPU 平均/峰值 66.67/200%，84 次 RSS 首/峰/末 11904/32372/32268 KiB。无音频不测漂移，桌面恢复 4K30，未拔插。

### 2026-12-31 11:08:12 RKMPP d0623cb0 构建

为复测 D169，将 codex/hdmi-out d0623cb0 的文件同步至 .229 /home/tang/MediaTranscode，核对同步前后内容。mtenv、ffenv 前缀 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 1125254 完成 4/4，退出 0。该目录 media_transcode_realtime_video_cli SHA-256 为 daae2c2f1a210ff95761659b2feebb4f46b81da2bd151570a721899d20379987，未见 RPATH/RUNPATH。

### 2026-12-31 RKMPP D170 HEVC RTP 11531 kb/s 2560×1440p60 → HDMI 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s

d0623cb0，沿用 D169 两段水扇命令，编号 170，控制端口 63170。11:10:17.286224 正常 BYE，.346431 混合 SR(X,A)，A 的 NTP eee0461d024dd2f1，.348615 新 SR(A) NTP eee0461dec49ba5e，.350719 同源 RTP 首包。确认重启 1 次，排空点 943、1886，未复现报告逆序。未覆盖重复送达的混合 BYE。

- 准入和离线解码各 1886，损坏 0，出口 RTP 37075 包无序号或 TS CC 缺口。CLI caller_stop、解码、VLC 退出 0。A-2 提交 942，平均 113.704 ms，P95 桶上界 164.626 ms，峰值 350.541 ms。VLC 可见运动，5 次迟到 18–85 ms。
- 单核 CPU 平均/峰值 47.16/290.91%，182 次 RSS 首/峰/末 12092/32816/32816 KiB。无音频不测漂移，桌面恢复 4K30，未拔插，不计完整验收通过。

### 2026-12-31 RKMPP D171 HEVC RTP 11531 kb/s 2560×1440p60 → HDMI 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s

d0623cb0，沿用 D169 两段水扇命令，编号 171，控制端口 63171。11:14:09.917852 正常 BYE，.933041 SR/SDES(X)+BYE(A)，.944195 新 SR(A)，.946229 同源首包。窗口 20.213 ms，排空点 943、943、1636，误确认两次重启，11:14:14.089 恢复解码。少输出 250 帧，失败。

- 准入和离线解码各 1636/1886，损坏 1，等待关键帧 245，出口 RTP 31845 包无序号或 TS CC 缺口。CLI caller_stop、解码、VLC 退出 0。A-2 提交 816，平均 112.028 ms，P95 桶上界 164.626 ms，峰值 355.757 ms。VLC 可见运动，11 次迟到 10–3341 ms。
- 单核 CPU 平均/峰值 53.70/400%，153 次 RSS 首/峰/末 11948/32124/32124 KiB。无音频不测漂移，桌面恢复 4K30，未拔插。

### 2026-12-31 11:16:39 RKMPP cd7a1fb4 构建

为复测 D171，将 codex/hdmi-out cd7a1fb4 的文件同步至 .229 /home/tang/MediaTranscode，核对同步前后内容。mtenv、ffenv 前缀 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 1155302 完成 8/8，退出 0。该目录 media_transcode_realtime_video_cli SHA-256 为 a6cb283f256766d9b914c952aa30a8f35c2d5cdf9b77ee323f9ec72890feba60，未见 RPATH/RUNPATH。

### 2026-12-31 RKMPP D172 HEVC RTP 11531 kb/s 2560×1440p60 → HDMI 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s

cd7a1fb4，沿用 D171 两段水扇命令，编号 172，控制端口 63172。11:18:42.843077 正常 BYE，.858186 SR/SDES(X)+BYE(A)，.869293 新 SR(A)，.871338 同源首包。窗口 20.097 ms，排空点 943、1886，确认重启一次，丢弃候选 1。未复现重复排空。仅覆盖排空截止前的重复包。

- 准入和离线解码各 1886，损坏和等待关键帧均为 0，出口 RTP 36758 包无序号或 TS CC 缺口。CLI caller_stop、解码、VLC 退出 0。A-2 提交 941，平均 107.634 ms，P95 桶上界 161.481 ms，峰值 322.466 ms。VLC 可见运动，5 次迟到 15–82 ms。
- 单核 CPU 平均/峰值 58.33/240%，149 次 RSS 首/峰/末 11940/33084/33084 KiB。无音频不测漂移，桌面恢复 4K30，未拔插，不计完整验收通过。

### 2026-12-31 RKMPP 同卡显示拓扑与故障隔离验证方案

在桌面运行时执行 `out/build/rk-release/media_transcode_hdmi_devices`，与 `/sys/kernel/debug/dri/0/{state,summary}` 交叉核对。内核 5.10.110，libdrm 2.4.101。以下对象号只用于定位本次观测，不能作为部署参数。

|物理口|连接器|候选 CRTC|状态|
|---|---|---|---|
|HDMI-A-1|197|68|未接线|
|HDMI-A-2|211|88|3840×2160p30，平面 74 占用，XR24|

两口都列出平面 54、74、94、114 支持 NV12/NV15，134、148、162、176 未列出这两种格式。当前控制器集合不重叠，不能复现可选控制器与唯一控制器相争的静态反例。平面掩码与格式只用于筛选，实际配置仍需原子测试。参考 [wlroots DRM 分配](https://github.com/swaywm/wlroots/blob/master/backend/drm/drm.c#L986-L1023)。

- 按 [DRM UAPI](https://docs.kernel.org/gpu/drm-uapi.html#drm-mode-get-connector) 和 [KMS link-status](https://docs.kernel.org/gpu/drm-kms.html)，验证停流期间换屏、重新探测与 BAD 链路恢复。板端有 libudev.so.1，缺开发头。未改 EDID、force 或系统依赖。
- 同卡隔离先验证未接线口的瞬态查询失败对正常显示及网络输出的影响。运行中的单口状态查询应与新路由所需的完整资源快照分离。沿用显示工作线程、端口租约及现有有界帧队列，资源不全时禁止新分配。核对失败端口、系统错误、提交数、网络连续性及停止原因。
- Windows 交换链失效由桌面适配器处理，不使用 DRM 连接器。上述 Linux 风险未作现场复现，本次只读枚举不计入矩阵。

### 2026-12-31 RKMPP D173 H.264 RTP 8111 kb/s + AAC 2560×1440p60 → HDMI 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s + AAC CBR 192 kb/s

cd7a1fb4，沿用 D96 的水扇原片命令，编号 173、控制端口 63173。单次发流，不循环，不注入故障。A-1 未接线，等待跳过 899 次，A-2 提交 457 次，平均 62.387 ms，P95 桶上界 76.022 ms，峰值 561.511 ms。无现场目视或拔插，不能证明拓扑异常已隔离。

- 视频准入和离线解码各 943，损坏 0，视频 PTS 942 步均为 1500，AAC 736 个单元、735 步均为 1920，出口 RTP 18304 包无序号或 TS CC 缺口。CLI caller_stop、双轨离线解码、VLC 退出 0。VLC 可见运动，5 次迟到 8–75 ms。workerErrors=0，stalledIntervals=2。
- 单核 CPU 平均/峰值 63.23/176.41%，116 次 RSS 首/峰/末 12092/36860/36860 KiB。15 个内部漂移样本，滤波相位 20087–30187 ns，末值 20227 ns，频差 −12 至 0 ppm，末值 −12 ppm。未测内容级同步。桌面恢复 4K30，不计完整验收通过。

### 2026-12-31 RKMPP D174 H.264 RTP 8111 kb/s + AAC 2560×1440p60 → HDMI 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s + AAC CBR 192 kb/s

cd7a1fb4，沿用 D173 水扇原片命令，编号 174、控制端口 63174。初次查询仅见 VLC 控制口，复核同 PID 已监听 UDP 后开始。停源后等 A-2 空闲超过 16.5 秒再收尾。A-1 断开等待跳过 850 次，A-2 提交 457 次，平均 63.277 ms，P95 桶上界 74.449 ms，峰值 558.823 ms。

- MediaRealtimeVideoRunController 采样 encodedPacketsPushed，MediaRuntimeAcceptanceCollector 按 5 秒无进展区间计数。板端最后 RTP 于 11:31:39.383578 发出。三次计数增加对应的相邻 HDMI 观测为 11:31:44.570、49.597、54.627，空闲 5528、10555、15586 ms，编码包推入均为 7458，最终弹出 7458。三次均在停源后，不能据此归因 D173 每次停滞。workerErrors=0。
- 视频准入和离线解码各 943，损坏 0，视频 PTS 942 步均为 1500，AAC 736 单元、735 步均为 1920。出口 RTP 18304 包无序号或 TS CC 缺口，最大间隔 72.939 ms。板端视频 PES 起始包间隔最大 23.325 ms，相对第一帧的出包时间增量减 PTS 增量范围 −0.139 至 6.611 ms。CLI caller_stop、双轨离线解码、VLC 退出 0。VLC 可见运动，20 次迟到 12–1149 ms，27 条解码丢帧告警，6 条 buffer too late。未同步抓接收端，不能区分网络和播放器影响。
- 单核 CPU 平均/峰值 50.35/175.92%，137 次 RSS 首/峰/末 3432/36652/36652 KiB。15 个内部漂移样本，滤波相位 20087–30187 ns，末值 20227 ns，频差 −12 至 0 ppm，末值 −12 ppm。未测内容级同步。桌面恢复 4K30，未拔插，不计完整验收通过。

### 2026-12-31 RKMPP D175 H.264 RTP 8111 kb/s + AAC 2560×1440p60 → HDMI 3840×2160p30 + TS/RTP H.264 2560×1440p60 CBR 12000 kb/s + AAC CBR 192 kb/s

cd7a1fb4，沿用 D174 水扇原片命令，编号 175、控制端口 63175。接收端 dumpcap -i 6 -f "udp and src host $BOARD and dst host $PLAYER and dst port 62020" -a duration:85 -w $OUT/mtd175-rx.pcapng -q。tshark -n -r $OUT/mtd175-rx.pcapng -T fields 分别取 -e udp.payload 和 -e frame.time_delta。原导出末尾附加插件提示，排除非十六进制提示行后重新核对。

- 两端各 18304 个 UDP 载荷，按捕获顺序逐包小写十六进制加 CRLF 的 SHA-256 均为 fac108af6e3e84cc0282fa9bf9c95e33b2648668ad59c85db3f36a21cd831414，无 RTP 序号或 TS CC 缺口。首末包跨度发送端 15.786419 s、接收端 15.7865724 s。18303 个接收间隔均值 0.863 ms，最大 79.0331 ms，发送端最大 78.708 ms。未同步时钟，不作单向延迟推断。VLC 可见运动，5 次迟到 12–79 ms，未复现 D174 秒级迟显，不能追溯其原因。
- 视频准入和双轨离线解码视频各 943，损坏 0，AAC 736 单元。A-1 未接线等待 877 次，A-2 提交 457 次，平均 63.807 ms，P95 桶上界 74.449 ms，峰值 555.428 ms。CLI caller_stop、解码、VLC 退出 0，workerErrors=0、stalledIntervals=3，末次 A-2 空闲 17107 ms。
- 单核 CPU 平均/峰值 54.67/175.92%，136 次 RSS 首/峰/末 12076/36864/36864 KiB。15 个内部漂移样本，滤波相位 20087–30187 ns，末值 20227 ns，频差 −12 至 0 ppm，末值 −12 ppm。未测内容级同步，桌面恢复 4K30，未拔插，不计完整验收通过。

### 2026-12-31 RKMPP D176 H.264 RTP 8111 kb/s + AAC 2560×1440p60 → HDMI 3840×2160p30 + TS/RTP HEVC 2560×1440p60 CBR 12000 kb/s + AAC CBR 192 kb/s

cd7a1fb4，沿用 D173 水扇原片命令，编号 176、控制端口 63176，改 --video-codec hevc。A-1 等待，A-2 提交 457 次，平均 62.23 ms、P95 上界 75.50 ms、峰值 563.78 ms。

- 准入和离线解码各 943 帧，损坏 0，出口 RTP 18473 包无序号或 TS CC 缺口，AAC 736 单元。CLI caller_stop 退出 0，workerErrors=0，stalledIntervals=1，离线解码退出 0。VLC 抽帧可见运动，5 次迟到 10–77 ms。
- 单核 CPU 平均/峰值 65.12/154.31%，110 次 RSS 首/峰/末 11964/37000/37000 KiB。漂移 15 次，相位 20087–30187 ns、频偏 −12–0 ppm。桌面恢复 4K30，未拔插，不计完整验收通过。

### 2026-12-31 D177 RKMPP RTP HEVC → HDMI 3840×2160p30 + RTP H.264 2560×1440p60 CBR 12000 kb/s 第 11 项接收缓冲对照

cd7a1fb4，沿用第 11 项命令，编号 mtd177，SDP 在 /tmp，VLC 增加 --rtsp-frame-buffer-size=500000 --extraintf=rc --rc-host=127.0.0.1:63177 --rc-quiet。用 D46 水扇 HEVC 副本（66beb2df…92fe）预拼 8 段单发 125.68 秒。沿用旧副本每帧 256 tick 校验报 6601 处差异，按本片 1/60000 时间基每帧 1000 tick 重核，7544 包哈希、PTS 和 DTS 全部一致。终端换行导致 SDP 转存失败，重取后两端 SHA-256 一致，VLC 中途加入。

- .229 出口 127032 个 RTP 包无序号缺口，7544 个 marker，准入 7544，损坏 0。按 [RFC 6184 §5.8](https://www.rfc-editor.org/rfc/rfc6184#section-5.8) 重组的最大 FU-A NAL 仅 67757 B，未触发 [VLC 默认 250000 B 边界](https://github.com/videolan/vlc/blob/3.0.24/modules/access/live555.cpp#L88)。未报截断，不能据此归功于接收扩容或证明旧问题消失，未改产品参数。
- VLC 6 图首图偏暗、后续画面变化。迟显 14 ms，另报 buffer deadlock prevented，10 秒无数据 EOF 后 5 次迟显 9388–9440 ms，退出 SetThumbNailClip 0x800706F4。即使无大 NAL 截断也有尾部迟显。A-2 提交 3769 次，平均 116.67 ms，P95 上界 166.72 ms，峰值 178.18 ms。
- 单核 CPU 平均/峰值 48.82/184.62%，510 次 RSS 首/峰/末 3392/32652/32652 KiB。无音频不测漂移。源退出后 CLI 仍监听，caller_stop 退出 0，workerErrors=0，stalledIntervals=3。FFmpeg 和 VLC 退出 0，桌面恢复 4K30。未拔插，预拼接仅作诊断，未通过完整门禁。

### 2026-12-31 D178 RKMPP RTP HEVC → HDMI 3840×2160p30 + RTP H.264 2560×1440p60 CBR 12000 kb/s 第 11 项终止时序对照

cd7a1fb4，沿用 D177 命令与水扇 HEVC 副本，编号 mtd178、控制端口 63178。7544 包哈希与 PTS/DTS 校验一致。SDP 终端换行重取后两端 SHA-256 一致。源自然结束后确认 CLI 仍在运行，11:54:53.567 开始收尾，按 PID 请求 caller_stop。

- .229 同机抓包，入口 156728、出口 127032 个 RTP 包，各 7544 个 marker，无序号缺口。入口末包后 20.210 ms 收到 SSRC 1221104120 的 SR+BYE，之后 202.274 ms 才发完出口媒体。出口末包后 2131.087 ms 仍发 SR+SDES，3675.225 ms 发 SR+SDES+BYE，SSRC 617519022 与视频一致。差值包含主动等待和控制开销，不是引擎排空耗时。最大 FU-A NAL 67757 B，准入 7544，损坏 0。
- VLC 8 图首图偏暗，后续画面变化，记录 track Close 和 EOF，未报截断、10 秒无数据或迟显，仍报两次 buffer deadlock prevented 和 SetThumbNailClip 0x800706F4。与 D177 的输出包数、最大 NAL 和提交数相同，接收加入时刻不同。符合 [VLC BYE 回调](https://github.com/videolan/vlc/blob/3.0.24/modules/access/live555.cpp#L1167) 与[无数据超时](https://github.com/videolan/vlc/blob/3.0.24/modules/access/live555.cpp#L1439-L1444) 的区别。未证明所有迟显同因。入口 BYE 后仍需交付排队帧并允许源重入，不能直接终止输出。
- A-2 提交 3769 次，平均 115.42 ms，P95 上界 164.63 ms，峰值 177.97 ms。单核 CPU 平均/峰值 52.63/133.33%，453 次 RSS 首/峰/末 11916/32160/32160 KiB。无音频不测漂移。FFmpeg、CLI、VLC 退出 0，workerErrors 和 stalledIntervals 均 0。已恢复 4K30 桌面，预拼接且未拔插，不计整项通过。

### 2026-12-31 11:57:44 RKMPP 95d134a7 HDMI 枚举工具构建与实机核对

将 codex/hdmi-out 95d134a7 的 tools/hdmi_devices/main.cpp 同步到 .229 /home/tang/MediaTranscode，校验变更前后文件。为核对非整数时序，沿用 mtenv、ffenv，基础库前缀 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46。复用 out/build/rk-release，8 核 PID 1321920 增量编译链接退出 0。该目录 media_transcode_hdmi_devices SHA-256 为 111d2c2ca0fec6467de4fe54c9a596764d9a31bbb5ca2348d3bb344047afcb10，未见 RPATH/RUNPATH。

- 运行 out/build/rk-release/media_transcode_hdmi_devices，PID 1323730 退出 0。仍有 MPP client 12 driver is not ready 提示。A-1 断开，A-2 活动 3840×2160 为 30/1 Hz。对 19 个候选模式及 1 个活动模式用 Python Fraction 独立复算（PID 1324400），20 项一致。1280×1024、1024×768、800×600 各有一项非整数时序，分别约为 60.020、70.069、72.188 Hz。
- [Linux DRM 时序公式](https://github.com/torvalds/linux/blob/v5.10/drivers/gpu/drm/drm_modes.c#L719-L735) 在取整前保留分数。板端未覆盖隔行、双扫描、多扫描及缺失时序。Windows 保持系统分数值，未编译。两名独立审查者对 c049fec3..95d134a7 源码均判 PASS，仅覆盖枚举增量。

### 2026-12-31 D179 RKMPP TS/UDP H.264 2560×1440p60 8111 kb/s → HDMI 3840×2160p30 直显（无重编码，RC 不适用）跨进程多口回收

b3fc9029 工作树，沿用 cd7a1fb4 实时 CLI。复用 D14 的 TS/UDP 直显与 FFmpeg 命令，media-id 分别为 mtd179a/b/c/d，UDP 端口 61884/61890/61892/61894，--hdmi-out 顺序 A-1、A-2 再 A-1、A-2、A-1。四次水扇原片各 943 帧、TS 9171 kb/s，FFmpeg 均退出 0。仅直显，无 VLC 网络分支、无音频漂移。

- A（1336282）在未接线 A-1 保持 FLOCK，inode 29674。B（1337223）申请 A-2 后在 A-1 报 WouldBlock: HDMI port already reserved，预检退出 1，启动 1 秒后未观察到 UDP 监听，后发的源不用于证明 B 收流。此时仅 A 的锁存在。C（1338054）随即绑定 A-2，inode 29694，A 的锁仍在。A 停止后仅 C 持锁，D（1340357）重新取得 A-1，C 的锁未变。C、D 停止后两锁均消失。此项验证进程退出后的回收，未验证同进程连续重试。
- A/D 等待跳过 895/911 次。C 提交 455 次，平均 88.70 ms、P95 上界 106.95 ms、最大 142.37 ms。A/C/D 停源后仍监听，caller_stop 退出 0，workerErrors 均 0，stalledIntervals 分别 11/10/5，含停源观察期。四进程均报 MPP client 12 driver is not ready。
- A/C/D 单核均值和峰值分别 6.70/30.43%、6.27/29.95%、11.21/25.95%。RSS 首/峰/末 KiB 分别 210 点 11776/38860/35960、248 点 11940/53944/34752、131 点 9072/38936/35168。B 仅一条 4172 KiB 样本，无法评估 CPU 趋势。桌面恢复 4K30。无目视或物理拔插，不计矩阵通过。

### 2026-12-31 RKMPP D180 同进程多端口预检回收诊断

12:05:30 从 codex/hdmi-out 8f21aa0b 对应的 .229 /home/tang/MediaTranscode 取头文件，链接 out/build/rk-release 中已有的 core、drm 静态库。mtenv、ffenv 前缀 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46。临时调用程序 /tmp/mtd180.cpp → /tmp/mtd180，LTO 采用全部 8 核，编译 PID 1354075 退出 0。未改生产代码或库选择。

- 临时停桌面后运行 /tmp/mtd180，PID 1355428。按 [flock 独立打开语义](https://man7.org/linux/man-pages/man2/flock.2.html) 复用 MediaPresentationPlanner::preparePorts。先保留未接屏的 A-1。连续 10 轮先申请 A-2、A-1，均被拒，首轮明确为 A-1 WouldBlock。每轮失败对象仍在作用域内时，进程指向 /dev/dri/card0 的 FD 为 0。随即单独申请 A-2 成功，FD 为 1，再申请 A-2 返回 WouldBlock。释放后每轮均回到 0。
- 释放 A-1 后同一 PID 成功同时预留两口，card0 FD 为 1，销毁后为 0，退出 0。保留 MPP client 12 driver is not ready 提示。退出后无对应目录锁，桌面恢复 4K30。本项补充 D179 的进程内回收证据，仅覆盖预检，未执行 Session、媒体提交或热插拔。

### 2026-12-31 RKMPP D181 Beta HDMI 枚举与快照生命周期

12:08:48 为接入独立枚举，将 codex/hdmi-out 47077dc4 变更同步到 .229 /home/tang/MediaTranscode，逐文件校验。git apply 对新增文件的 CRLF 发出空白提示，源文件确认 CRLF。mtenv、ffenv 前缀 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 1365299 完成 24 项，退出 0。该目录 libmedia_transcode_beta.a SHA-256 为 9a890af908f6b1f95b3eb05849391d366658c95b53c5a8b326410b4052a728b6，实时 CLI 为 056e5b281c132b77d05c115fde954e4e9786df783184207724f07b78896abf27，实时 CLI 无 RPATH/RUNPATH。

- 12:09:46 同一源码与库，临时 C11 调用方 /tmp/mtd181.c，PID 1368600，8 核 LTO，链接 Beta 与 DRM 静态库、系统 libdrm，退出 0。运行 /tmp/mtd181（1369129）退出 0。空参数与非空槽拒绝，100 轮双快照交替释放并重复释放空槽，检查余下快照、端口名称、模式数量和非整数时序。/proc/self/fd 目录项计数 6→6（含目录遍历自身和点目录），未做长期泄漏判定。
- out/build/rk-release/media_transcode_hdmi_devices（1369130）退出 0，保留 MPP client 12 driver is not ready。A-1 断开，A-2 活动 3840×2160 30/1 Hz、19 项候选模式，桌面保持运行。未测试 Windows、无 DRM 构建、热插拔及部分探测失败。仅设备查询，未做媒体验收。

### 2026-12-31 RKMPP D182 静态 SDK 归档遗漏 DRM

12:12:01，.229 /home/tang/MediaTranscode，040d7a38 对应的 47077dc4 产物，out/build/rk-release，mtenv、ffenv 前缀 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46。按 package_release.py 既有三库 MRI 合并规则临时生成 /tmp/mtd182/old.a，用 8 核 LTO 编译链接 C11 枚举调用方（PID 1382712）。链接退出 1，MediaHdmiInventory.cpp.o 缺失 inspectHdmiConnectors 与 modeRefreshRatio。尚未运行程序，未出正式包。按 [GNU ar ADDLIB](https://sourceware.org/binutils/docs/binutils/ar-scripts.html) 逐个纳入构建启用的归档，再按 CMake 缓存链接平台动态库。

### 2026-12-31 RKMPP D183 静态 SDK 四库链接及无权限查询

12:13:51，.229 /home/tang/MediaTranscode，codex/hdmi-out 5cbe422f 脚本与 47077dc4 构建产物，out/build/rk-release，mtenv、ffenv 前缀 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46。PID 1389401 调用 package_release.merge_archives 合并 beta、realtime_application、core、drm，/tmp/mtd183/merged.a 含 MediaHdmiInventory.cpp.o 与 DrmConnectorSnapshot.cpp.o。D182 同一 C11 调用方，追加缓存指定的 libdrm，8 核 LTO PID 1389499 链接退出 0。readelf 显示 libdrm.so.2，无 RPATH/RUNPATH。

- /tmp/mtd183/enum（1390407）返回两个物理端口、零错误，保留 MPP client 12 driver is not ready，退出 0。
- runuser -u nobody -- /tmp/mtd183/enum（1390411）快照构造成功，端口数 0、错误数 2，card1 和 card0 均报告 open errno=13 Permission denied。调用方核对后退出 0。未改变权限。
- 仅验证静态合并、链接和设备查询。未执行正式发布、便携包或无 DRM 构建。

### 2026-12-31 RKMPP D184 HDMI 运行库来源及复制校验

.229 使用 codex/hdmi-out a5fad793 打包模块、/home/tang/MediaTranscode/out/build/rk-release 的 CMake 缓存与 47077dc4 产物。python3 -B（PID 1400899）连续两次 record_runtime，设备枚举工具和实时 CLI 的 dependencies 均解析到 /usr/lib/aarch64-linux-gnu/libdrm.so.2.4.0，SONAME libdrm.so.2，SHA-256 45ecf019c7e65eee02ba15711743db52de18ab870b53eb060a0c177587bf19a7。按 [ld.so 搜索规则](https://man7.org/linux/man-pages/man8/ld.so.8.html)，核验系统 DRM 库时不将其所在目录提前。

- 临时副本末尾附加字节后 SONAME 不变，record_runtime 拒绝摘要不一致；指向原库的临时符号链接因未使用已解析路径被拒。仅将异常副本交给 assemble 的复制环节，报 Copied runtime differs from the SDK provenance，副本仍与异常输入逐字节一致，未进入 ELF 改写。诊断退出 0。未加载异常副本，未更改系统库，未生成发布包。
- 缺少 drm_library 记录的旧 SDK 无法凭现有元数据追溯并补锁，需从对应构建重新生成。两名审查者对 459b9323..a5fad793 复审均通过。

### 2026-12-31 RKMPP D185 TS/UDP H.264 2560×1440p60 8111 kb/s → 双口 HDMI 直显（A-2 3840×2160p30，A-1 等待，无重编码、RC 不适用）

47077dc4 实时 CLI，沿用 D179 C 命令改 mtd185，再追加 --hdmi-out /sys/devices/platform/display-subsystem/HDMI-A-1。水扇原片 FFmpeg 4188769 发送 943 帧后退出 0。CLI 1406521，监控 1406522。A-2 提交 454 次，平均 88.94 ms，P95 上界 108.01 ms，峰值 153.13 ms。A-1 等待 845 次。单核 CPU 均值/峰值 10.76/34.22%，RSS 160 点首/峰/末 4136/39688/35704 KiB。无音频输出，漂移不适用。workerErrors=0、stalledIntervals=4。停源后仍监听，caller_stop，未留存 CLI 数值退出码。桌面恢复 4K30。

- python3 inotify 1406518 只读观察 /dev/dri/card0 的 IN_OPEN，退出 0。最后一次打开为 12:19:19.366，12:19:35.163 检查时 CLI 仍在轮询，最近一条 A-2 idle_ms=15319，期间没有新的打开记录。当前 snapshot 每次都重新打开卡，节点只在 submit 消费刷新请求，停流后无法轮询端口。此观察不能归属每次打开的 PID，未实拔，未验证拓扑变化。指标采集额外查询不存在的 .mode，双口统计来自 .cli。

### 2026-12-31 12:21:58 RKMPP bc0c4eb6 构建

D185 复现后，从 codex/hdmi-out bc0c4eb6 同步刷新与帧提交分离的文件到 .229 /home/tang/MediaTranscode，校验变更前后内容。mtenv、ffenv 前缀 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 1417321 完成 13 项退出 0。实时 CLI SHA-256 为 9001e3e59466e6e6ee4d7d9b0fd178e90fa7b9a32bed739c3c2943f6af03dd52，无 RPATH/RUNPATH。两名审查者指出空闲查询错误升级及重接后等待状态不准确，先修正再实测。

### 2026-12-31 12:24:12 RKMPP 38349120 构建

为复测 D185，将 codex/hdmi-out 38349120 的刷新修订同步至 .229 /home/tang/MediaTranscode，校验同步前后内容。mtenv、ffenv 前缀 /home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46，复用 out/build/rk-release，8 核 PID 1424551 完成 20 项退出 0。实时 CLI SHA-256 为 8ad53016bb8af1feb72856113770aeb3938f6e736a8837fce1088ba00d4f4392，无 RPATH/RUNPATH。

遵循 [GStreamer 任务线程](https://gstreamer.freedesktop.org/documentation/gstreamer/gsttask.html)、[DRM 拓扑探测](https://docs.kernel.org/gpu/drm-uapi.html#drm-mode-get-connector) 与 [Windows 显示配置查询](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-querydisplayconfig) 的线程及状态边界。每个节点使用原有唤醒序号和一个合并请求位，显示线程优先完成代际清理。空闲探测不新增帧引用，不上报媒体进度。空闲错误保留绑定，记录首次失败和恢复时累计次数，等待下一轮。断开后重接等待有效帧再激活。两名审查者均通过该增量，未涵盖有帧时的同卡错误隔离。

### 2026-12-31 RKMPP D186 TS/UDP H.264 2560×1440p60 8111 kb/s → 双口 HDMI 直显（A-2 3840×2160p30，A-1 等待，无重编码、RC 不适用）

38349120，沿用 D185 命令改 mtd186。同一 CLI 1431661，监控 1431662，inotify 1431624。水扇原片两次独立发流（FFmpeg 21744、24684），各 943 帧，TS 9171 kb/s，均退出 0。无音频输出和网络接收分支。

- 第一段 A-2 提交 455 次，12:26:00.938 报 idle_ms=17329。12:25:45 至 12:26:01 左闭右开 16 秒，card0 每秒 7–8 次 IN_OPEN，共 127 次。与 D185 同样无物理操作；inotify 事件不带 PID，不能据此证明实拔恢复。第二段同一 CLI 提交从 455 增至 543，最终 925。A-1 持续 disconnected，跳过 1799 次。空闲探测失败日志 0。
- A-2 平均 95.47 ms、P95 上界 114.82 ms、最大 156.21 ms。单核均值/峰值 13.85/34.04%，RSS 256 点首/峰/末 2960/54284/35640 KiB。workerErrors=0，stalledIntervals=7，含停流观察期。停源后仍监听，caller_stop、inotify 均退出 0。桌面已恢复 4K30。未验证物理热插拔、异常探测、Windows 或内容画面，不计矩阵通过。

### 2026-12-31 RKMPP D187 TS/UDP H.264 2560×1440p60 8111 kb/s → 双口 HDMI 直显（A-2 3840×2160p30，A-1 等待，无重编码、RC 不适用）

38349120，沿用 D185 命令改 mtd187。CLI 1444193，监控 1444194，水扇 FFmpeg 36513 原片 943 帧，退出 0。A-2 提交 455 次、平均 90.63 ms、P95 上界 111.15 ms、最大 123.40 ms。A-1 等待 882 次。CPU 单核均值/峰值 12.09/34.22%，160 点 RSS 首/峰/末 11952/39492/35052 KiB，workerErrors=0、stalledIntervals=4，末次空闲 24616 ms。caller_stop 退出 0。无音频、无网络输出，桌面恢复 4K30。

- inotify 1444133 退出 0。播放和停流均见 card0、card1 反复打开。12:29:26–12:29:38 共 13 个整秒每卡每秒各 8 次，端口 status 无打开事件。inotify 不区分 PID，代码中 snapshot 调用 inspectHdmiConnectors 遍历全部卡。card1 实为 fdab0000.npu。5.10.110 板端实测 openat 持锁目录下的 status 可分别读取 disconnected、connected（1442411）。按 [Linux status_show](https://github.com/torvalds/linux/blob/v5.10/drivers/gpu/drm/drm_sysfs.c#L139-L150) 读取单口当前状态，完整模式和资源仍在规划时探测。未实拔，不计完整验收。
