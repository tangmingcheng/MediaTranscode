# RK792 单源 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps RTP 音频编码容量诊断

基线 5f0ac4f1。沿用 RK791 的工具、输入、输出端口和参数，仅在 AudioEncodeLineageState::preflightIncomingLineage 失败路径输出各阶段共用计数器的去重键数。源 PID 7908，RKMPP CLI 1693609，VLC 21912。CLI 自行退出 1，接收文件 0 字节，无可用画面。失败确认后结束本轮源和 VLC。已恢复目标机源码，恢复文件与备份 SHA-256 相同，重新编译退出 0。

实际结果 capacity=3、fifoKeys=1、fifoPlusPending=1、beforeIncoming=3、afterIncoming=3、incomingFragments=2。FIFO 有一个键，待发帧没有增加键，等待编码器输出的已提交样本又增加两个不同键。此时新输入包含两个片段，至少一个键超出上限；不能据此断言需要五个键。编码器提交已到第 2048 个样本，已选原生 aac，帧长 1024。错误仍为 Audio canonical lineage lease capacity exhausted。

单源 mapper 将 runtime.queues.frame 作为来源租约数输入；合屏 builder 也将 outputRuntime.queues.frame 用于该选项。对本次失败的节点，帧队列的槽数没有覆盖多个内部持有阶段同时保留的不同来源，单凭此数据无法设置跨编码器常量。

RKMPP 现场 libavcodec.so.62 SHA-256 为 ab73c4c3719c26817bbe8818fa56f414354af707b26e6c104f2bb3c85434b3e7，对应构建目录 ffmpeg-retry 的 HEAD 为 92aec19cedcfc55cd5ef0a8b2fff1ca998bcb696。aacenc.c:840–850 先保存输入、首调用不出包；第 1123 行按帧移除样本，第 1191–1192 行设置 frame_size 与 initial_padding。该文件与 Windows 的哈希不同；两端 audio_frame_queue.c SHA-256 相同。编码器提交后和接收至 EAGAIN 后属于不同计数时点。详见[驻留契约调查](realtime-video-composition-encoder-retention.md)。

实际命令如下。

~~~bash
export LD_LIBRARY_PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/rk748-pool:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/mpp-lineage/build/mpp:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavutil:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavfilter:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavformat:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libswresample:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libswscale:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavcodec:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/lib:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-mpp-cancel-eos-20261118/lib:/opt/mt-tools/gcc-12.4-native/lib64
/home/tang/MediaTranscode-composition-09093919/out/build/rk-release/media_transcode_realtime_video_cli --media-id single-rk792 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42868 --sdp output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 >cli.log 2>cli-error.log & cli=$!
~~~

~~~powershell
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk792-vlc.log --extraintf=rc --rc-host=127.0.0.1:42870 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk792-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk792-received.ts}}" --sout-keep rtp://@:42868' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk792-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk792-source2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
~~~

目标机临时诊断插入如下，完成后已还原。

~~~bash
python3 - <<'PY'
from pathlib import Path
p=Path('src/internal/graph/nodes/audio/AudioEncodeNode.cpp')
s=p.read_text()
backup=Path('acceptance/rk792/AudioEncodeNode.cpp')
assert not backup.exists()
backup.write_bytes(p.read_bytes())
s=s.replace('#include <utility>','#include <utility>\n#include <cstdio>')
old='    return leases.observe(incoming);'
assert s.count(old)==1
s=s.replace('    if (!pendingFragments.empty()) {','    const auto fifoKeys=leases.leaseCount();\n    if (!pendingFragments.empty()) {',1)
s=s.replace('    if (auto status = submittedLineage.observeLineageCapacity(leases);','    const auto pendingKeys=leases.leaseCount();\n    if (auto status = submittedLineage.observeLineageCapacity(leases);',1)
s=s.replace(old,'''    const auto submittedKeys=leases.leaseCount();
    auto incomingStatus = leases.observe(incoming);
    if (!incomingStatus) std::fprintf(stderr, "rk792 capacity=%zu fifoKeys=%zu fifoPlusPending=%zu beforeIncoming=%zu afterIncoming=%zu incomingFragments=%zu\\n", capacity(),fifoKeys,pendingKeys,submittedKeys,leases.leaseCount(),incoming.size());
    return incomingStatus;''')
p.write_text(s)
PY
~~~
