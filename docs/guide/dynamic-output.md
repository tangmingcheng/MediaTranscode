# 动态增加与删除输出

[返回目录](../README.md) · [单源启动命令](transcode.md) · [C SDK](sdk.md)

本节用于单源实时视频会话。先按单源指南启动 realtime CLI，保持其标准输入可用；以下命令在该 CLI 内逐行输入，不是 shell 命令或合屏配置。

## CLI 操作

初始输出进入 running 后，增加 H.264 720p30 CBR 4 Mbps MPEG-TS/RTP 输出：

```text
add --video-codec h264 --rc cbr --width 1280 --height 720 --fps 30 --bitrate 4000 --gop 60 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 62026 --sdp dynamic-output.sdp
list
```

接收机 VLC 打开 `rtp://@:62026`；跨机时替换接收地址。`add_admitted output_id=N` 表示受理，保存实际 ID。假设本次返回 ID 为 2，逐行执行：

```text
status 2
remove 2
status 2
list
```

先等待新增输出 `state=running` 再操作该路；删除受理后等待 `state=retired`。preparing、waiting_for_random_access、draining 是中间状态。failed 或 rejected 应读取错误。不要猜测 ID，也不要重复提交已受理操作。删除一路不停止其他路，标准输入 EOF 不停止会话。

## C API 与示例

[完整 C 源码](../../examples/rkmpp_beta_minimal.c)及[配置、编译说明](../../examples/rkmpp_beta_minimal.md)。C 示例交互语法与 CLI 不同：

```text
list
add hevc 6202 main
add h264 6204 baseline
list
remove 2
```

示例中的绑定地址、初始输出和编码配置在源码中，按现场修改并重新编译。当前合屏 portable 包不保证含 beta_minimal 可执行文件；需要时使用上述仓库源码及同版本 SDK 编译。

调用顺序：`mt_beta_realtime_start` → 等待运行 → `mt_beta_realtime_add_output(session, &output, &output_id)` → 等待该 ID 的 RUNNING → `mt_beta_realtime_remove_output(session, output_id)` → 等待 RETIRED。新增路提交完整独立输出配置。OK 是受理，不代表已出流；BUSY 是未受理，等在途操作完成后由调用方重试。

C 示例 `output_state=3` 表示 RUNNING，`output_state=5` 表示 RETIRED；用返回值、事件或 list 获取真实 ID。回调字符串仅在回调期间有效，快照字符串仅在集合释放前有效。停止和 release 放在调用方控制线程，不能在回调中释放。
