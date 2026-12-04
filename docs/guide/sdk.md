# RKMPP SDK 与 C 接入

[返回目录](../README.md) · [合屏与源流](composition.md) · [动态输出](dynamic-output.md)

## 当前包与运行

当前交付为 bc0a5dda，Linux aarch64 RKMPP。SDK 在 `/home/tang/packages/media-transcode-beta-rkmpp-bc0a5dda-20261204/`；dist 下有 portable 目录及同名 tar.gz。SDK 和 portable 都包含开发文件：include、lib、internal、examples。静态 C 库不代表所有系统依赖均静态链接。[部署说明](../../deployment.md)

在自己的可写目录运行包内 C 合屏示例：

```bash
u=/home/tang/packages/media-transcode-beta-rkmpp-bc0a5dda-20261204/dist/media-transcode-beta-rkmpp-bc0a5dda-20261204-portable-aarch64
env -u LD_LIBRARY_PATH -u LD_PRELOAD -u LD_AUDIT "$u/bin/rkmpp_composition" 192.168.130.229 192.168.96.122 62024
```

第一个地址为输入绑定地址，第二个为接收地址，末尾为偶数 RTP 端口。部署明确要求最大出口驻留 100 ms 时，在端口前加 `--maximum-wire-residence-ms=100`；省略或 0 由 planner 计算，不表示已测得端到端延迟。

先开 VLC `rtp://@:62024`，运行示例后于启动期限内发送 [四源媒体](composition.md)。C 示例输出 1280×720、30fps、H.264 VBR 8–12 Mbps、AAC 192 kbps；选择源 2 音频。参数见 [示例说明](../../examples/rkmpp_composition.md)。全部失源仍输出黑屏静音，Ctrl+C 由主线程请求停止并释放。

## 编译 C 调用方

使用同包头文件、库与匹配编译器，不能混用旧 ABI。随附头文件与示例保持同目录。以下独立编译到自己的目录，不覆盖交付程序：

```bash
source /opt/mt-tools/mtenv.sh
mtenv on
u=/home/tang/packages/media-transcode-beta-rkmpp-bc0a5dda-20261204/dist/media-transcode-beta-rkmpp-bc0a5dda-20261204-portable-aarch64
example_build="$HOME/mediatranscode-example"
mkdir -p "$example_build"
cc -std=c11 -Wall -Wextra -Werror -I"$u/include" -c "$u/examples/rkmpp_composition.c" -o "$example_build/composition.o"
c++ "$example_build/composition.o" -L"$u/lib" -Wl,-rpath-link,"$u/lib" -Wl,-rpath,"$u/lib" -lmedia_transcode_beta -lavdevice -lavfilter -lavcodec -lavformat -lavutil -lswscale -lswresample -lrga -pthread -ldl -o "$example_build/composition"
env -u LD_LIBRARY_PATH -u LD_PRELOAD -u LD_AUDIT "$example_build/composition" 192.168.130.229 192.168.96.122 62024
```

此例把库路径写入自己的可执行文件 RUNPATH，移动包后需重新链接。源 SDK 的系统依赖链接方式见 deployment.md。C API 码率使用 bit/s，CLI 使用 kbps。

## API 生命周期

[公共头文件](../../include/media_transcode_beta/realtime.h) · [完整 C 示例](../../examples/rkmpp_composition.c)

配置每源协议事实、input_latency_ms、布局、audio_source、准备存储上限、输出目标及 audio_bitrate_bps，再调用 `mt_beta_realtime_start_composition`。返回 OK 是启动请求受理，通过事件和 snapshot 观察实际运行及错误。

保持回调 user_data 存活至释放，复制需长期保存的回调字符串。控制线程调用 `mt_beta_realtime_request_stop`，等待结束后 `mt_beta_realtime_release`；不能在回调中 release。示例只有 COMPLETED 且 REQUESTED_STOP 才返回成功。

单源使用 `mt_beta_realtime_start`，动态增删使用 add/remove API，见 [动态输出](dynamic-output.md)。合屏与单源动态输出是不同入口。参数和示例变化时同步维护指南，版本实测放在 [验收区](../validation/README.md)。
