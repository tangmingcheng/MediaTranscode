# RK836 单源 H.264/AAC RTP 双代重入至 3840×2160p30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP

2026-12-03，目标提交 a9415190。在 WIN835 同规格线端跨代时钟证实后，RKMPP 复用项目构建目录八核增量编译。提交涉及的 30 个源文件按 Git blob 核对，更新前保存回退副本。首次链接选中系统 MPP，缺少 mpp_user_data_unref 等六个接口。恢复此前 RK792 验证用库路径后，剩余一个链接动作退出 0。此前的 r4 交付未更新。

## 跨代时钟通过，完整媒体及收尾未通过

- 两次独立发送同一 120 秒 720p30 H.264 / 44.1 kHz 双声道 AAC 原片，进程 32956、31124 均自然退出 0。视频输入 SSRC 为 4020748962、3897191780 的集合，音频为 3776614968、4191350109 的集合。输出 SSRC 60264300。两份重叠抓包各报网卡丢包 0，通过完整帧内容的唯一重叠锚逐包接续，共 457036 帧。
- 输出 233080 个 RTP，承载 287242756 字节 MPEG-TS，全部序号连续、TS 包长度及同步字正确；56 个 RTCP SR 的包数和负载字节数全部吻合。重入时 RTP 序号 30088→30089，线端间隔 1.173673 秒。PCR 从 3160199994 到 3191007096（27 MHz），跨代前进 1.141004 秒，全程无倒退或重复。视频 PTS/DTS 从 10724460 到 10830421，音频从 10722473 到 10830421（90 kHz），分别前进 1.177344 秒和 1.199422 秒。
- 第 1 代发送端取消时最后物化/提交序号为 116687/116670。编码器退出时的当前/上一 AU 为 68498/68439 字节，codec PTS 233658/233657。线上最后两个视频 PES 的解复用负载为 68439、47642 字节，最后一个不完整。最后一个视频 PES 位于偏移 143675052。全代严格解码报 H.264 MB 108 81 bytestream -8，截在该 PES 前，余下视频严格解码退出 0。项目内 codec PTS 和线端 PTS 使用不同时间基，按相邻 AU 顺序和前一 AU 字节数对应。
- 第 2 代物化/提交序号为 116467/116466。编码器退出时的当前/上一 AU 为 29718/28566 字节，codec PTS 702583/702582。线端最后完整视频 AU 正好为 28566 字节；该代完整视频及截去最后一个完整视频 AU 的对照均严格解码退出 0。两代网卡 AAC 分段严格解码均退出 0。
- VLC 进程 29304 记录到 57 张原生场景快照，相邻灰度绝对差中位数 17.81/255。重入附近 3451、3601、3751 三次采样灰度差 16.8、23.3、24.4/255，可见画面发生变化。五秒级采样无法排除短卡顿。VLC 录像视频严格解码同样报 MB 108 81；录像 AAC 解码退出 0，null 封装层报告非单调 DTS。
- CLI 3815963，资源采样进程 3815965。整机折算进程平均 CPU 10.518944%，峰值 20.555556%，峰值工作集 41345024 字节，丢弃缓冲 0，两代发送记录均零期限超限；末次滤波 A/V 相位 11338 ns。两次 AAC 编码器关闭各有 2 帧剩余；最后停源后 CLI 自行退出 1，原因为 `NotInitialized: realtime runtime made no progress before timeout`。

## 实际命令

两份抓包分别于首源前和首源传输期间启动，均在观察结束后以 Ctrl+C 正常请求停止，dumpcap 各返回 1。

~~~powershell
& 'D:/Wireshark/dumpcap.exe' -i '\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}' -s 0 -f 'udp and (dst portrange 42886-42887 or dst portrange 61020-61023)' -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk836.pcapng -a duration:330
& 'D:/Wireshark/dumpcap.exe' -i '\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}' -s 0 -f 'udp and (dst portrange 42886-42887 or dst portrange 61020-61023)' -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk836-follow.pcapng -a duration:270
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk836-vlc.log --extraintf=rc --rc-host=127.0.0.1:42888 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk836-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=150 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-rk836-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk836-received.ts}}" --sout-keep rtp://@:42886' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
foreach ($generation in 1,2) {$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput ('D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk836-source{0}.out' -f $generation) -RedirectStandardError ('D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk836-source{0}.log' -f $generation) -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; if ($p.ExitCode -ne 0) {break}}
~~~

目标侧在项目目录运行。先启动 CLI，随后运行上面的 FFmpeg。

~~~bash
source /opt/mt-tools/mtenv.sh
mtenv on
ffenv on
export LD_LIBRARY_PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/rk748-pool:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/mpp-lineage/build/mpp:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavutil:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavfilter:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavformat:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libswresample:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libswscale:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavcodec:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/lib:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-mpp-cancel-eos-20261118/lib:/opt/mt-tools/gcc-12.4-native/lib64
cd out/acceptance/rk836; mkfifo control; exec 9<>control; /home/tang/MediaTranscode-composition-09093919/out/build/rk-release/media_transcode_realtime_video_cli --media-id single-rk836 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42886 --sdp output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 <control >cli.log 2>cli-error.log & cli=$!; echo CLI_PID=$cli; (while test -d /proc/$cli; do ps -p $cli -o pid=,pcpu=,rss=; sleep 2; done) >resources.log & mon=$!; echo MON_PID=$mon; wait $cli; echo CLI_EXIT=$?; tail -c 1000 cli-error.log
~~~

网卡分段及 VLC 录像依次以 v、a 作严格解码，将测试输入的第一、二代完整 TS 或截至最后视频 PES 前的 TS 代入。第二代末次完整 AU 前的绝对 TS 偏移为 287212864。

~~~powershell
& 'D:/mabs/local64/bin-video/ffmpeg.exe' -hide_banner -nostdin -v error -xerror -threads 3 -i $segment -map "0:${kind}:0" -f null NUL
~~~

本轮本机抓包、VLC 快照与录像、剥离媒体和日志已清除，目标机本轮验收目录已删除，CLI 和采样 PID 均已退出。目标机保留源码回退包 out/source-backups/rk836-c8c86996.tar.gz。
