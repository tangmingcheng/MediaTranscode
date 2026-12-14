# RKMPP 218e65d5 发布与摄像机交叉验证

2026-12-14 从 master `218e65d5618802f1a9c26c1de62488b736d8db8e` 导出 Git 归档，在 .229 校验归档 SHA256 后解到 `/home/tang/mt-camera-218e65d5/tree`。为发布包含首次断序探测与回放接续修复的版本，在同级 build 以 GCC 12.4、八核 Release 构建 CLI 和 SDK 库，FFmpeg 和 RGA 来自 /home/tang/ffmpeg-rkmpp-bfe755c0。未纳入固定七包策略。

## 验证条件

原生摄像机 `34020000001320000071_34020000001320000071` H.264 1280×720 25 fps，按独立 SSRC 调用 .232 的 startSendRtp 和 stopSendRtp，原生 RTP PT 96，90 kHz，UDP，use_ps=0。每组供源 120 秒，视频单轨，无音频漂移项。到时先停本轮 SSRC，保留业务会话，观察退出，再由调用方发 SIGINT。每次运行的入口、地址、PID 和结果见下文。三出口并发时 .232 执行无线和回环两个会话，数据用于功能覆盖，不能视为单因素网卡性能对照。

| 接口 | 板端输入 | 目标 | VLC RC |
|---|---|---|---|
| eth0 | 192.168.130.229:61982 | 192.168.96.122:42992 | 63382 |
| wlan0 | 192.168.110.232:61984 | 192.168.96.122:42994 | 63384 |
| lo | 192.168.110.232:61986 | 127.0.0.1:42996 | 63386 |

### 实际命令模板

`id` 为轮次，`iface` 为上表接口，`name=r218-$id-$iface`，`d=/tmp/mt218e65d5-validation/r$id$iface`，SSRC 为 21865000 + 10 × id + 接口行号（从 0 计）。输入和输出地址端口由上表填入。CLI 和 C 示例从各自 bin 运行，portable 清除 LD_LIBRARY_PATH、LD_PRELOAD、LD_AUDIT。预验收使用 build 和明确的 FFmpeg、GCC 运行库。

```sh
media_transcode_realtime_video_cli --media-id "$name" --input-type rtp --video-rtp-url "rtp://$ip:$p" --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 60000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-codec "$codec" --width "$w" --height "$h" --fps 30 --rc cbr --bitrate 6000 --gop 60 --no-audio --output-layout mpegts --output-transport rtp --rtp-host "$host" --rtp-port "$q" --egress-capacity-bps 50000000 --sdp "$d/out.sdp"
realtime_beta_c "$name" "$ip" "$p" h264 96 90000 "$host" "$q" "$codec" "$w" "$h" 30 1 60 cbr 6000000 50000000
D:/VideoLAN/VLC/vlc.exe --intf=qt --no-one-instance --extraintf=rc --rc-quiet --rc-host=127.0.0.1:$rc --snapshot-format=png --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=$name- rtp://@$host:$q
runuser -u user -- env DISPLAY=:0 XAUTHORITY=/run/user/1002/gdm/Xauthority XDG_RUNTIME_DIR=/run/user/1002 DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1002/bus /usr/bin/vlc --intf=qt --no-one-instance --no-qt-privacy-ask --no-qt-minimal-view --extraintf=oldrc --rc-fake-tty --rc-host=127.0.0.1:63386 --snapshot-format=png --snapshot-path=$d/snap --snapshot-prefix=$name- rtp://@127.0.0.1:42996
tcpdump -ni "$iface" -s 0 -B 12288 -w wire.pcap udp dst port "$q"
/usr/bin/ffprobe -v error -threads 2 -select_streams v:0 -count_frames -show_entries stream=codec_name,width,height,nb_read_frames -of csv=p=0 out.ts
```

通过 SSH 传入临时监测命令，不安装测试脚本。轮询 /proc/PID/stat 的 utime、stime 与 RSS，CPU 按整机归一化。抓包只观察发送端。逐包检查 RTP v2、PT 33、序号、188 字节对齐和 0x47，同步统计视频 PID 257 的连续计数及 PES 起始间隔，提取 TS 后离线解码。快照使用 VLC 原生接口，比较解码像素哈希。间隔为抓包墙钟时间，不能单独证明显示冻结或全程无卡顿。每轮独立记录失败、退出方式和非零异常。

### 0 RKMPP eth0 pre RTP H.264 720p25 转 MPEG-TS/RTP h264 640×360 30fps 6Mbps CBR

诊断记录，未计为完整通过。供源 120.103 秒。PID（监测、入口、抓包、VLC、ffprobe、供源控制）为 1828954、1828958、1828956、25632、1839318、2227086。调用方停止 True，退出 0。CPU % 与起末峰 RSS 字节为 4.497 13164544 28577792 28577792。

出口 73509 包，数据报/视频跨度 137.191/119.822 秒，最大 RTP 1328 字节，序号缺失/回退 86/0，TS 同步或结构异常 0，视频 CC 跳变 17，抓包内核丢弃 0。最大数据报/PES 间隔 82.02/322.71 ms。遇阻/过期未提交/迟提交 0/86/9。解码 h264,640,360,3480，错误日志 0 行，停滞计数 3。匹配分辨率快照 3 张，像素哈希 9796142AC150、02530C42C038、398E991D0C25。
首次离线解码 PID 1837201。复核只取 scheduled_datagram_sender 的遇阻字段，未混入 RTCP 接收统计。过期 86 与缺号相等，预约过期 71，仲裁前 5、服务不可行 9、提交前 1。最后一次缺号之后仍有数据报 22.504 秒。

## 发布物核验

.229 的 SDK 为 `/home/tang/packages/media-transcode-beta-rkmpp-218e65d5-20261214`，运行目录为 `dist/media-transcode-beta-rkmpp-218e65d5-20261214-portable-aarch64`，同级 tar.gz SHA256 为 `ce46ad8a52cb09981c5aab1dba6c25447b7c08b09040b9d9a653ead2265b623d`。使用 deployment.md 两阶段脚本，指定版本 `218e65d5618802f1a9c26c1de62488b736d8db8e` 和预验收记录 validated.md。包含 4 个程序及三个 C 示例源码、参数说明。打包阶段收集 75 个依赖库，运行目录 lib 共 76 项，与 40c1b4b8 比较无缺失名称。

SDK、portable 的 SHA256SUMS 和归档校验通过，.232 临时副本 `/tmp/mt218e65d5-validation/media-transcode-beta-rkmpp-218e65d5-20261214-portable-aarch64` 独立解包复核清单成功。打包有 MPP client 12 driver is not ready 提示，实流结果分项列出。

### 1 RKMPP eth0 cli RTP H.264 720p25 转 MPEG-TS/RTP h264 640×360 30fps 6Mbps CBR

诊断记录，未计为完整通过。供源 120.101 秒。PID（监测、入口、抓包、VLC、ffprobe、供源控制）为 1849706、1849727、1849712、25632、1858591、2259984。调用方停止 True，退出 0。CPU % 与起末峰 RSS 字节为 4.388 14159872 29511680 29511680。

出口 70584 包，数据报/视频跨度 138.522/119.859 秒，最大 RTP 1328 字节，序号缺失/回退 113/0，TS 同步或结构异常 0，视频 CC 跳变 19，抓包内核丢弃 0。最大数据报/PES 间隔 74.83/933.31 ms。遇阻/过期未提交/迟提交 0/113/5。解码 h264,640,360,3381，错误日志 0 行，停滞计数 3。匹配分辨率快照 3 张，像素哈希 E69F6DEC25F4、D8C6B8385A87、692825F59B45。
预验收 VLC 25632 在控制命令后仍在接收该端口，新启动 24456。三张快照按本轮采样时间匹配旧窗口前缀，未作为独立新窗口通过。两个实例均已按 PID 清理。

### 1 RKMPP wlan0 cli RTP H.264 720p25 转 MPEG-TS/RTP h264 640×360 30fps 6Mbps CBR

诊断记录，未计为完整通过。供源 120.099 秒。PID（监测、入口、抓包、VLC、ffprobe、供源控制）为 2258541、2258544、2258543、36360、2274671、2259984。调用方停止 True，退出 0。CPU % 与起末峰 RSS 字节为 1.899 14254080 28770304 28770304。

出口 72504 包，数据报/视频跨度 137.13/119.842 秒，最大 RTP 1328 字节，序号缺失/回退 198/0，TS 同步或结构异常 0，视频 CC 跳变 11，抓包内核丢弃 0。最大数据报/PES 间隔 70.32/144.92 ms。遇阻/过期未提交/迟提交 42/198/1。解码 h264,640,360,3458，错误日志 12 行，停滞计数 3。匹配分辨率快照 3 张，像素哈希 A8FB9FC55C6F、A30B1A239B39、C5B246FA910F。
解码日志包含 H.264 error while decoding MB，最后缺号后仍有 17.911 秒报文。

### 1 RKMPP lo cli RTP H.264 720p25 转 MPEG-TS/RTP h264 640×360 30fps 6Mbps CBR

诊断记录，未计为完整通过。供源 120.094 秒。PID（监测、入口、抓包、VLC、ffprobe、供源控制）为 2259078、2259271、2259250、2259091 (runuser 2259090)、2274811、2259984。调用方停止 True，退出 0。CPU % 与起末峰 RSS 字节为 1.636 14315520 28573696 28573696。

出口 9388 包，数据报/视频跨度 133.328/119.833 秒，最大 RTP 25580 字节，序号缺失/回退 0/0，TS 同步或结构异常 0，视频 CC 跳变 0，抓包内核丢弃 0。最大数据报/PES 间隔 67.89/192.49 ms。遇阻/过期未提交/迟提交 0/0/0。解码 h264,640,360,3454，错误日志 0 行，停滞计数 2。匹配分辨率快照 3 张，像素哈希 adf271c5b87d、e736554b7303、dafbfc900a37。 VLC 报文截断 1 次。
原始日志为 25580 bytes packet truncated (MRU was 1472)。出口抓包无缺号，接收端提示与出口分别记录。

### 2 RKMPP eth0 cli RTP H.264 720p25 转 MPEG-TS/RTP hevc 640×360 30fps 6Mbps CBR

诊断记录，未计为完整通过。供源 120.102 秒。PID（监测、入口、抓包、VLC、ffprobe、供源控制）为 1863531、1863543、1863533、37456、1873530、2285286。调用方停止 True，退出 0。CPU % 与起末峰 RSS 字节为 3.919 14303232 29442048 29442048。

出口 72360 包，数据报/视频跨度 147.312/119.781 秒，最大 RTP 1328 字节，序号缺失/回退 6/0，TS 同步或结构异常 0，视频 CC 跳变 1，抓包内核丢弃 0。最大数据报/PES 间隔 68.87/154.71 ms。遇阻/过期未提交/迟提交 0/6/1。解码 hevc,640,360,3449，错误日志 0 行，停滞计数 5。匹配分辨率快照 3 张，像素哈希 8747D07F7779、A8A50E7C1348、FEFFEE656619。

### 2 RKMPP wlan0 cli RTP H.264 720p25 转 MPEG-TS/RTP hevc 640×360 30fps 6Mbps CBR

诊断记录，未计为完整通过。供源 120.103 秒。PID（监测、入口、抓包、VLC、ffprobe、供源控制）为 2283557、2283667、2283576、33376、2301630、2285286。调用方停止 True，退出 0。CPU % 与起末峰 RSS 字节为 1.864 14360576 29102080 29102080。

出口 71784 包，数据报/视频跨度 138.059/119.894 秒，最大 RTP 1328 字节，序号缺失/回退 79/0，TS 同步或结构异常 0，视频 CC 跳变 2，抓包内核丢弃 0。最大数据报/PES 间隔 68.53/158.94 ms。遇阻/过期未提交/迟提交 28/79/0。解码 hevc,640,360,3441，错误日志 0 行，停滞计数 3。匹配分辨率快照 3 张，像素哈希 9003452A75A3、9D8BDBF3E0DF、4CBC799C00FA。

### 2 RKMPP lo cli RTP H.264 720p25 转 MPEG-TS/RTP hevc 640×360 30fps 6Mbps CBR

诊断记录，未计为完整通过。供源 120.104 秒。PID（监测、入口、抓包、VLC、ffprobe、供源控制）为 2283651、2283684、2283683、2283654 (runuser 2283653)、2301629、2285286。调用方停止 True，退出 0。CPU % 与起末峰 RSS 字节为 1.484 14372864 29110272 29110272。

出口 9747 包，数据报/视频跨度 141.395/119.904 秒，最大 RTP 25580 字节，序号缺失/回退 0/0，TS 同步或结构异常 0，视频 CC 跳变 0，抓包内核丢弃 0。最大数据报/PES 间隔 79.31/167.99 ms。遇阻/过期未提交/迟提交 0/0/0。解码 hevc,640,360,3461，错误日志 0 行，停滞计数 4。匹配分辨率快照 3 张，像素哈希 5d4ea231f458、d4c6b0447a5c、099d9e869cfe。 VLC 报文截断 2 次。

### 3 RKMPP eth0 cli RTP H.264 720p25 转 MPEG-TS/RTP h264 1280×720 30fps 6Mbps CBR

本轮功能验证通过。供源 120.1 秒。PID（监测、入口、抓包、VLC、ffprobe、供源控制）为 1875912、1875922、1875914、2020、1884654、2306855。调用方停止 True，退出 0。CPU % 与起末峰 RSS 字节为 4.564 14303232 30130176 30130176。

出口 74041 包，数据报/视频跨度 133.17/119.836 秒，最大 RTP 1328 字节，序号缺失/回退 0/0，TS 同步或结构异常 0，视频 CC 跳变 0，抓包内核丢弃 0。最大数据报/PES 间隔 69.11/962.52 ms。遇阻/过期未提交/迟提交 0/0/0。解码 h264,1280,720,3493，错误日志 0 行，停滞计数 2。匹配分辨率快照 3 张，像素哈希 6012DE89FBAE、125666BF28BD、0A92653BACD6。

### 3 RKMPP wlan0 cli RTP H.264 720p25 转 MPEG-TS/RTP h264 1280×720 30fps 6Mbps CBR

诊断记录，未计为完整通过。供源 120.099 秒。PID（监测、入口、抓包、VLC、ffprobe、供源控制）为 2305573、2305828、2305583、37372、2320882、2306855。调用方停止 True，退出 0。CPU % 与起末峰 RSS 字节为 1.909 14315520 29261824 29261824。

出口 74830 包，数据报/视频跨度 132.196/119.846 秒，最大 RTP 1328 字节，序号缺失/回退 82/0，TS 同步或结构异常 0，视频 CC 跳变 7，抓包内核丢弃 0。最大数据报/PES 间隔 76.24/329.39 ms。遇阻/过期未提交/迟提交 53/82/0。解码 h264,1280,720,3522，错误日志 14 行，停滞计数 2。匹配分辨率快照 3 张，像素哈希 DB7F73CA6BB0、6318A0F9381F、5B3C53720984。

### 3 RKMPP lo cli RTP H.264 720p25 转 MPEG-TS/RTP h264 1280×720 30fps 6Mbps CBR

诊断记录，未计为完整通过。供源 120.097 秒。PID（监测、入口、抓包、VLC、ffprobe、供源控制）为 2305798、2305917、2305916、2305830 (runuser 2305827)、2321576、2306855。调用方停止 True，退出 0。CPU % 与起末峰 RSS 字节为 1.578 14364672 28934144 28934144。

出口 9471 包，数据报/视频跨度 133.794/119.857 秒，最大 RTP 25580 字节，序号缺失/回退 0/0，TS 同步或结构异常 0，视频 CC 跳变 0，抓包内核丢弃 0。最大数据报/PES 间隔 68.13/325.68 ms。遇阻/过期未提交/迟提交 0/0/0。解码 h264,1280,720,3522，错误日志 0 行，停滞计数 2。匹配分辨率快照 3 张，像素哈希 d0413dcd668c、ecd4db2d74ec、f688825e4aae。 VLC 报文截断 1 次。

### 4 RKMPP eth0 cli RTP H.264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

本轮功能验证通过。供源 120.104 秒。PID（监测、入口、抓包、VLC、ffprobe、供源控制）为 1886400、1886489、1886421、30596、1903329、2326197。调用方停止 True，退出 0。CPU % 与起末峰 RSS 字节为 4.011 14622720 30658560 30658560。

出口 73632 包，数据报/视频跨度 134.926/120.041 秒，最大 RTP 1328 字节，序号缺失/回退 0/0，TS 同步或结构异常 0，视频 CC 跳变 0，抓包内核丢弃 0。最大数据报/PES 间隔 72.06/329.25 ms。遇阻/过期未提交/迟提交 0/0/0。解码 hevc,1280,720,3469，错误日志 0 行，停滞计数 2。匹配分辨率快照 3 张，像素哈希 65E5C5CD6176、0535B8D4667D、3D39C657C4B7。

### 4 RKMPP wlan0 cli RTP H.264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

诊断记录，未计为完整通过。供源 120.102 秒。PID（监测、入口、抓包、VLC、ffprobe、供源控制）为 2324714、2324719、2324716、11120、2342434、2326197。调用方停止 True，退出 0。CPU % 与起末峰 RSS 字节为 1.856 14127104 30642176 30642176。

出口 73662 包，数据报/视频跨度 131.097/120.046 秒，最大 RTP 1328 字节，序号缺失/回退 22/0，TS 同步或结构异常 0，视频 CC 跳变 2，抓包内核丢弃 0。最大数据报/PES 间隔 79.87/328.11 ms。遇阻/过期未提交/迟提交 42/22/0。解码 hevc,1280,720,3472，错误日志 0 行，停滞计数 2。匹配分辨率快照 3 张，像素哈希 379A82DDA45A、AFD8153CDEC1、03353688827A。

### 4 RKMPP lo cli RTP H.264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

诊断记录，未计为完整通过。供源 120.098 秒。PID（监测、入口、抓包、VLC、ffprobe、供源控制）为 2325441、2325490、2325468、2325444 (runuser 2325443)、2342579、2326197。调用方停止 True，退出 0。CPU % 与起末峰 RSS 字节为 1.566 14344192 30072832 30072832。

出口 9534 包，数据报/视频跨度 135.724/120.053 秒，最大 RTP 25580 字节，序号缺失/回退 0/0，TS 同步或结构异常 0，视频 CC 跳变 0，抓包内核丢弃 0。最大数据报/PES 间隔 69.16/323.2 ms。遇阻/过期未提交/迟提交 0/0/0。解码 hevc,1280,720,3472，错误日志 0 行，停滞计数 3。匹配分辨率快照 3 张，像素哈希 71f98fac8075、f01f6322ac70、4e66d5adcf33。 VLC 报文截断 1 次。
