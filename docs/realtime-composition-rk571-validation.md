# rk571 RKMPP 独立 realtime CLI 四源重入验证

生产提交 75d0bac9，CLI SHA-256 为 16e8b9cef1188dcc73d97527b0a33dd91169d3323fd041e1f42885d252e8e452。沿用 [rk564 的实际命令及脚本](realtime-composition-rk564-validation.md)，运行标识改为 rk571，LD_LIBRARY_PATH 首项为 /home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavcodec。四源 RTP 输入为三路 H.264、一路 HEVC，取源 2 的 AAC。输出 MPEG-TS/RTP，H.264 1280×720p30 VBR 8–12 Mbps，AAC 192 kbps。

首轮源 PID 3762810、3762811、9704、36120，重入源 3774600、3774601、14780、35032，两轮源均自然退出 0。CLI 3762812 跨失源和重入持续输出，监控 3762814。观测结束后向 CLI 发送 TERM，退出码 0。VLC 28416 经 RC 42120 quit 退出。

VLC 原生快照 00301 四格平均亮度为 44.4、44.4、44.8、44.5；03901 和 04201 全黑，04501 尚有一格黑，04801 四格分别为 49.7、49.7、46.1、56.6，05101 四格均有画面。接收端 TS 时长 284.21 秒。ffprobe -v error -show_entries stream=codec_name,width,height,sample_rate,channels -of compact out/acceptance/composition-rk571-received.ts 确认 H.264 1280×720、AAC 44100 Hz 双声道。ffmpeg -hide_banner -nostdin -i out/acceptance/composition-rk571-received.ts -map 0:a:0 -af silencedetect=n=-60dB:d=1 -f null NUL 测得首次静音 119.6622–152.88 秒，音频随后恢复，第二轮源结束后 270.539365 秒起再次静音至录制结束。

最终 workerErrors=0、errors=0、droppedBuffers=0，graphPayloadCurrentBytes 和 CurrentObjects 均为 0，graphPayloadPressureFailures=9。平均 CPU 折合单核 154.685913%，占整机 19.335739%，峰值工作集 69300224 字节。第二代音频最后样本 sequence=4995，filtered_phase_ns=9070。FFmpeg 仍提示滤镜输入色彩范围变化。此次观察到完整音画恢复；rk569、rk570 间歇失败的根因和发布包重复验证仍待确认。
