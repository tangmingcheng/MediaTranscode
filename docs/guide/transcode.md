# CLI 转码

[返回目录](../README.md) · [动态输出](dynamic-output.md) · [合屏](composition.md)

## 程序入口

Windows Release 构建提供 `out/build/x64-release/media_transcode_local_video_cli.exe` 和 `media_transcode_realtime_video_cli.exe`。当前 RKMPP 合屏包提供 `bin/media_transcode_realtime_video_cli` 和 `bin/rkmpp_composition`；旧包的 transcoder 不是当前 local CLI。[构建与部署](../../deployment.md)

以下 Windows 命令在 PowerShell 执行。输入文件替换为实际文件，输出路径须可写且不要覆盖需保留的文件。本指南维护未执行 local 测试。

## 文件转码

```powershell
& 'D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_local_video_cli.exe' --input 'D:/Media/input.mp4' --output 'D:/Media/output.mp4' --metadata-queue 1 --packet-queue 256 --frame-queue 128 --mux-queue 256 --video-codec h264 --rc cbr --bitrate 6000 --width 1920 --height 1080 --fps 30 --gop 60 --no-audio
```

四个队列参数是现有 local CLI 的必填容量参数；以上是示例值，不是任意媒体的容量保证。要音频时去掉 `--no-audio`，加入 `--audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2`。硬件后端由 planner 根据能力选择。

## 单源 RTP 实时转码

先在接收机启动 VLC：

```powershell
& 'D:/VideoLAN/VLC/vlc.exe' 'rtp://@:62024'
```

本例监听 H.264 RTP 61030、RTCP 61031，输出 HEVC 1080p30 CBR 6 Mbps MPEG-TS/RTP。跨机时把输出地址替换为接收机地址，把输入绑定地址改为发送端可达的本机地址。

```powershell
& 'D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe' --media-id single-source --input-type rtp --video-rtp-url 'rtp://127.0.0.1:61030' --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 62024 --sdp 'D:/Media/output.sdp' --video-codec hevc --rc cbr --width 1920 --height 1080 --fps 30 --bitrate 6000 --gop 60 --no-audio
```

在另一终端于 30 秒启动期限内发送已有 H.264 文件：

```powershell
& 'D:/mabs/local64/bin-video/ffmpeg.exe' -hide_banner -nostdin -re -i 'D:/Media/input-h264.mp4' -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200'
```

RKMPP 使用相同 CLI 参数，换成包内可执行文件、现场地址和 Linux SDP 路径，环境见 [SDK 指南](sdk.md)。已开始编码的实时会话在裸 RTP 停源、收到当前发送方 BYE 或暂时无编码进展时继续等待。即使所有动态输出均已移除，输入会话仍保留。恢复编码需要输入提供可解码的媒体和有效时钟。CLI 使用 Ctrl+C 主动停止；标准输入 EOF 不停止会话。首次输出、显式最大时长和实际运行错误仍按各自条件处理。

## 参数单位与输出

CLI 码率单位是 kbps，`--egress-capacity-bps` 是 bit/s。CBR 使用 `--bitrate`；VBR 必须同时提供 `--min-bitrate`、`--bitrate`、`--max-bitrate`。省略出口驻留上限时由 planner 计算；部署有明确上限才传 `--maximum-wire-residence-ms`。

| 输出 | 选项 | VLC 接收 |
| --- | --- | --- |
| MPEG-TS/RTP | `--output-layout mpegts --output-transport rtp --rtp-host 地址 --rtp-port 偶数端口 --sdp 路径` | `rtp://@:端口` |
| MPEG-TS/UDP | `--output-layout mpegts --output-transport udp --output udp://地址:端口` | `udp://@:端口` |
| 分离 RTP | `--output-layout separate --output-transport rtp --rtp-host 地址 --rtp-port 偶数端口 --sdp 路径` | 打开生成的 SDP |

RTP/RTCP 相邻端口均需可达。视频省略 fmtp 时启动阶段探测参数集，codec、PT 和时钟率必须匹配真实源。AAC 必须提供真实 fmtp。探测超时、预算不足或协议冲突应处理原错误。
