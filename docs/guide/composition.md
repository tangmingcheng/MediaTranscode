# 实时合屏 CLI

[返回目录](../README.md) · [C 接入](sdk.md) · [转码参数](transcode.md)

固定布局支持 2–4 路：两路横排，三或四路 2×2，三路空格为黑色。按输入顺序排列，音频只选一路，不混音。失源格位变黑，所选音频失源补静音；全部失源仍持续输出，恢复供流后重入，调用方停止才结束会话。

## 四源配置

下例 Bash 使用 [当前 RKMPP portable 包](sdk.md)，在可写工作目录执行。绑定地址为板端 192.168.130.229，接收机为 192.168.96.122，请按现场替换。每路视频时钟 90000，RTCP 为 RTP 端口加 1。

| 源/格位 | 视频 | 音频 | 允许输入等待 |
| --- | --- | --- | --- |
| 0 左上 | H.264，61030，PT96 | 无 | 100 ms |
| 1 右上 | H.264，61040，PT96 | 无 | 150 ms |
| 2 左下 | H.264，61020，PT96 | AAC，61022，PT97，44100 Hz，双声道 | 200 ms |
| 3 右下 | HEVC，61050，PT96 | 无 | 250 ms |

等待值与 2 GiB 准备存储上限是示例部署配置，不是通用默认值。准备存储不等于 RSS 或显存。AAC fmtp 必须匹配发送端，本例 config=1210 对应上述音频配置。

先开 VLC `rtp://@:62024`，再启动 CLI 并于 30 秒启动期限内发送所有源：

```bash
u=/home/tang/packages/media-transcode-beta-rkmpp-bc0a5dda-20261204/dist/media-transcode-beta-rkmpp-bc0a5dda-20261204-portable-aarch64
env -u LD_LIBRARY_PATH -u LD_PRELOAD -u LD_AUDIT "$u/bin/media_transcode_realtime_video_cli" \
  --media-id four-source \
  --inputs "--input-type rtp --input-latency-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61030 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000" \
  --inputs "--input-type rtp --input-latency-ms 150 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61040 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000" \
  --inputs "--input-type rtp --input-latency-ms 200 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210'" \
  --inputs "--input-type rtp --input-latency-ms 250 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61050 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000" \
  --preparation-storage-limit-bytes 2147483648 --grid fixed --audio-source 2 \
  --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 62024 --sdp output.sdp \
  --video-codec h264 --rc vbr --min-bitrate 8000 --bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --gop 60 \
  --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2
```

Windows 使用相同参数与 Release realtime CLI 入口，PowerShell 用单行或参数数组代替 Bash 反斜线续行。每个 `--inputs` 值必须作为单个字符串，fmtp 分号不可被 shell 拆开。

## 发送媒体

下面四条 Bash 命令分别在四个终端运行，替换真实文件路径。copy 保留编码事实：源 0/1 是 H.264，源 2 是 H.264 + AAC 44.1 kHz 双声道，源 3 是 HEVC。

```bash
ffmpeg -hide_banner -nostdin -re -i /path/source0-h264.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61030?rtcpport=61031&pkt_size=1200'
ffmpeg -hide_banner -nostdin -re -i /path/source1-h264.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61040?rtcpport=61041&pkt_size=1200'
ffmpeg -hide_banner -nostdin -re -i /path/source2-h264-aac.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200' -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye 'rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200'
ffmpeg -hide_banner -nostdin -re -i /path/source3-hevc.mp4 -map 0:v:0 -an -c:v copy -bsf:v hevc_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200'
```

结束时在 CLI 按 Ctrl+C，等待排空退出。无画面先看首个失败事件，再核对地址、PT、时钟率、fmtp、RTCP。以上是使用配置，正式验收仍遵守指定源与完整规格。
