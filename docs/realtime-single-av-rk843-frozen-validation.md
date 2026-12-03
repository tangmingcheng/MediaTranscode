# RK843 冻结版本单源 RTP H.264/AAC 至 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps TS/RTP

2026-12-03，Windows WIN842 媒体检查结束后，在 RK836 原工作目录 `/home/tang/MediaTranscode-composition-09093919` 验证冻结提交 `13566891`。不修改外部依赖或正式 r4 包。

## 准备证据

目标无 `.git`；待同步 58 个文件均为修改，按实际字节归一化 CRLF 后计算 Git blob，全部与原 RK836 基线 `a9415190` 对应文件一致，无覆盖范围内独立改动。归档 `rk843-source-13566891.tar` 为 1,064,960 字节，SHA-256 为 `2FB8A4FC7570929CA9F66F18ADBADF9764924821CC193844694FD05F47ECFEFE`。先将原 58 文件及 CLI 备份到 `out/source-backups/rk843-before-a9415190.tar.gz`（6,223,201 字节），再解包并逐文件字节核对成功；既有 RK836 回退包保留。

预检根文件系统可用 35 GiB，源码 15 MiB，既有 Release 构建目录 115 MiB，无媒体或构建进程。使用 `mtenv on`、`ffenv on` 及 RK836 已记录的依赖路径；`ldd` 确认 libavutil 来自 rk748-pool、其他 FFmpeg 库来自 ffmpeg-retry、MPP 来自 mpp-lineage/build/mpp、libstdc++ 来自 GCC 12.4。未修改系统或依赖文件。

八核增量构建 PID 678840，触发 441 项。441/441 已完成链接。远端 CLI SHA-256 为 cd7d216e1ecda41c29f83c61eb93a8301f0b9dc1fc9ba559f917836dd5775ff5。

## 实流结果

**双代未通过。** 首代完整输出，次代编码器已接受 token 3601、返回 key_flag=1，但线端仅发送 PAT、PMT、PCR 三个包，没有第二代可播放的音视频。16:13:36.798，节点 34 FileMuxNode 在维护前缀发布前发现过期，CLI 自然退出 1。与 WIN842 的末次停源 ProgressTimeout 原因不同。

| 证据 | 结果 |
|---|---|
| 两次 Windows FFmpeg PID | 31816、31376，首源自然退出 0，次源在 CLI 已失败后结束，退出 -1 |
| RKMPP CLI / 资源监控 PID | 1977151 / 1977152 |
| Windows dumpcap / VLC PID | 20304 / 15572，独立 RTP 端口 42906，VLC RC 42908 |
| 输入 RTP 视频 / 音频 | 首代 106671 / 5229；次代 92120 / 4513 |
| 网卡捕获 | 326015 包，网卡丢包 0。输出 117361 个 RTP、144600764 B，序号中断 0；29 个 RTCP SR 的发送计数均吻合 |
| 代际边界 | 117358 个首代数据报后，RTP 序号 12760→12761，间隔 4.3674355 秒。次代发送 564 B（PID 0、256、257 各一个 TS 包）。两代 PCR 边界 3181799994→3298830126 |
| 运行资源 | 8 核，495 次采样，进程平均占整机 12.219588%、峰值 23.529412%；初始/最终/峰值工作集 28545024/42364928/42364928 B。workerErrors=1 |

## 首个失败的时序

首代视频编码器 16:13:31.758 报 received_eof=1，reset=reopen。首代发送器完成 purge 时 deadline_misses=0。第二代 16:13:36.776 接受首帧并返回关键包；16:13:36.777 调度器等待音频；16:13:36.796 AAC 编码器交付首包（submitted_frames=3、priming_packets=1）。首个音频 AU 交付给 mux 时 ready=124592411487 ns，比 emit=124495587541 ns 晚 96.823946 ms。维护前缀 release=124522497556 ns、deadline=124589164224 ns、observed=124592511531 ns。到达 mux 的时刻已过截止 3.247263 ms，报错时已过 3.347307 ms。该时序证实逾期在发布前出现；各准备阶段分别消耗的预算仍待定位。次代 mux 共生产三个 TS 数据报，pending=752 B，access_units=1。

## 逐帧与 A/V

首代网卡 TS 视频严格解码 3600 帧、AAC 严格解码退出 0。首末视频 PTS −0.006/119.960667 秒，AAC −0.002989/119.974511 秒。视频和音频的最大相邻 PTS 间隔分别 33.334 和 23.223 ms。按 30 秒窗口，交织音频相对视频 PTS 差中位值为 55.00/54.91/54.98/54.87 ms。次代视频、音频均无法输出解码样本。

VLC 录像视频严格解码 3595 帧、退出 0，rawvideo 输出提示 DTS 非单调；录像 AAC 严格解码失败（-1094995529）。首代网卡与录像各自缩至 64×36，与原片五处对齐偏移均为 0。各有 28 个相邻灰度差 ≤0.25/255 且持续至少六个间隔的区段，对应原片最大平均差 0.1973/255，未见首代额外持续 200 ms 冻结。VLC 出现一次 47 ms 迟显及 14/1/1 ms 可能迟显。现场 34 张原生快照，末尾连续八对相同，次代未恢复运动。首代线端结果与播放器录像中的 AAC 失败分别记录。

## 本轮实际命令

```powershell
$p=Start-Process 'D:/Wireshark/dumpcap.exe' -ArgumentList '-i "\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}" -s 0 -f "udp and (dst portrange 42906-42907 or dst portrange 61020-61023)" -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk843.pcapng -a duration:300 -q' -WindowStyle Hidden -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk843-capture.log' -PassThru; "CAP=$($p.Id)";$cap=$p
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk843-vlc.log --extraintf=rc --rc-host=127.0.0.1:42908 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk843-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=150 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-rk843-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk843-received.ts}}" --sout-keep rtp://@:42906' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
foreach ($generation in 1,2) {$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput ('D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk843-source{0}.out' -f $generation) -RedirectStandardError ('D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk843-source{0}.log' -f $generation) -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; if ($p.ExitCode -ne 0) {break}}
```

```bash
cd /home/tang/MediaTranscode-composition-09093919
source /opt/mt-tools/mtenv.sh && mtenv on && ffenv on
mkdir -p out/acceptance/rk843
export LD_LIBRARY_PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/rk748-pool:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/mpp-lineage/build/mpp:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavutil:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavfilter:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavformat:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libswresample:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libswscale:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavcodec:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/lib:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-mpp-cancel-eos-20261118/lib:/opt/mt-tools/gcc-12.4-native/lib64
cd out/acceptance/rk843; mkfifo control; exec 9<>control; /home/tang/MediaTranscode-composition-09093919/out/build/rk-release/media_transcode_realtime_video_cli --media-id single-rk843 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42906 --sdp output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 <control >cli.log 2>cli-error.log & cli=$!; echo CLI_PID=$cli; (while test -d /proc/$cli; do ps -p $cli -o pid=,pcpu=,rss=; sleep 2; done) >resources.log & mon=$!; echo MON_PID=$mon; wait $cli; echo CLI_EXIT=$?; tail -c 1000 cli-error.log
```

现场观测结束后，将 FILE 分别替换为线端两代 TS、VLC 录像，并使用原片作为灰度画面对照。

```text
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -v error -xerror -err_detect explode -threads 6 -i FILE -map 0:v:0 -filter_threads 2 -vf scale=64:36:flags=area,format=gray -fps_mode passthrough -f rawvideo -
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -v error -xerror -err_detect explode -threads 6 -i FILE -map 0:a:0 -f null -
D:/mabs/local64/bin-video/ffprobe.exe -v quiet -show_streams -show_packets -show_entries stream=index,codec_type:packet=stream_index,pts_time,dts_time -of json FILE
```

本机清理 44 个实流文件，composition-rk843 前缀残留 0；四个本地媒体/抓包 PID 均已退出。目标机确认 CLI 与监控 PID 退出后删除五个本轮文件及空验收目录。源同步清单、归档和回退包保留供修复接续。
