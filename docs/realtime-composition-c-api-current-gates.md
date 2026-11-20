# 合屏 C API 当前验收缺口

2026-10-26 独立只读复核未发现可直接确证的新源码缺陷，但不构成完整门禁通过。近期 realtime CLI 实流不调用 mt_beta_realtime_start_composition，不能替代 C 包装层验收；旧版本记录不作为当前构建通过依据。

| 项目 | 当前源码证据 | 必须补充的当前版本证据 |
|---|---|---|
| 入口与配置 | MediaRealtimeBetaApi.cpp 的独立入口复用 startSession；OwnedConfig 同步映射到拥有字符串和 vector 的 request | 直接 C 调用的真实媒体链路；start 返回后释放调用方配置存储 |
| 旧 ABI | 头文件使用独立合屏类型，旧 config/snapshot 布局未改；当前静态库已核实新旧 C 链接符号 | 实际布局核验与旧消费者兼容运行 |
| 输入映射 | 2–4 源、fixed grid、音频索引、正 latency、协议声明进入共同 planner | 异构源、无效声明、选中音频缺失的正负向运行 |
| 音频与存储 | 显式正码率且精确 kbps；共享准备存储值映射后由 InputPlanner 校验 | 目标输出、压力失败及资源释放 |
| 发布顺序 | session handle 发布后 publishOwnership；事件线程先等待 ownership | 启动失败空句柄、立即 stop 与事件顺序 |
| 生命周期 | 外部 release 停止并 join；事件线程内 release 拒绝删除；callback 异常记录失败并停止 | 回调内 stop/release、外部 snapshot/停止及失败回调 |
| codec 快照 | 未准备及异构输入为现有 UNKNOWN，同构映射已有枚举 | 异构输入实际快照 |

保持 realtime 范围，不运行 local CLI，不新增永久测试体系或为测试改变生产核心。直接 C 消费者的验证方式须沿用仓库构建与真实媒体要求；未实际执行前所有运行项保持未完成。该清单不替代 Windows 合屏矩阵、内容 A/V、资源压力及 Windows 后 RKMPP 的门禁。

## 当前产物链接符号核验

CMakeLists.txt 将 beta 构建为 STATIC，故本项检查 archive 链接符号，不称为 DLL 导出验证。2026-10-26 11:28:28 的 media_transcode_beta.lib 为 9838186 字节；执行以下只读命令退出0，确认 start、start_composition、request_stop、get_snapshot、release、add_output、remove_output、get_output_snapshots 八个 C 符号均存在。

```powershell
& 'D:/VisualStudio2026/VC/Tools/MSVC/14.51.36231/bin/Hostx64/x64/dumpbin.exe' /linkermember:1 'D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_beta.lib' | Select-String 'mt_beta_realtime_'; exit $LASTEXITCODE
```

同目录 realtime_beta_c.exe/obj 时间仍为2026-09-01，不是当前版本，未执行且未据此报告通过。此次未生成临时产物。后续重建后须以新产物继续验收，符号存在不证明布局、回调或真实媒体正确。

## 2026-11-16 当前源码与下一项实流

核对 git diff 038f069c HEAD -- include/media_transcode_beta/realtime.h：相对合屏前头文件，只有独立合屏类型、入口以及 snapshot 注释新增；旧类型字段和既有函数声明未改。这证明源码声明保持，不替代目标 ABI 布局实测或旧消费者运行。

rk429 已验证共享 DAG 的 caller-stop 修复，但仍由 realtime CLI 调用，不能关闭本页 C 入口门禁。下一项 rk430 使用目标机临时 C11 消费者，链接当前 beta archive，直接调用 start_composition；双路 H264/AAC 与 HEVC 使用原120秒源，start 返回后擦除并释放调用方配置，保留 callback 上下文至外部 release 完成。观察异构 UNKNOWN、实际出流、停止及释放；准备/编译不计运行通过。临时消费者不纳入版本库，完整内容与结果写入本轮记录后清理。

## rk430 正向实流结果

当前目标库的临时C消费者已直接调用合屏入口：624字节调用方配置在start成功后以volatile逐字节覆盖并释放，随后双路原120秒H264/AAC与HEVC实流正常输出；快照RKMPP、异构UNKNOWN，VLC原生快照确认双画面、单格失源黑屏及全失源黑屏，编码在全失源后继续增长。外部request_stop成功，最终COMPLETED/REQUESTED_STOP，release后句柄为空、事件/worker错误0。详细命令、源码和结果见rk430两份记录。

这关闭正向入口、调用方配置所有权、异构快照和本轮外部停止/释放证据缺口；不覆盖旧ABI实流、无效声明、准备压力失败、立即停止、回调内调用、重入或内容级A/V。公共snapshot没有ledger字段，本轮不宣称直接验证内部账本归零。

## rk431 同步拒绝边界

当前库实际调用六项非法配置：源数1/5、latency0、选中源无音频、音频码率192001bps、准备存储0，均返回INVALID_ARGUMENT且句柄为空，各进程exit0。返回及随后100ms观察无回调；未起媒体源，不称真实媒体验收或异步故障恢复通过。完整调用源码、命令、原始MPP初始化告警与精确清理见rk431记录。其他协议声明、运行时压力、立即停止与回调边界仍待验证。

## rk432 目标ABI布局

以038f069c旧头与当前头，在同一aarch64/GCC12.4上实际编译运行：13旧struct与13enum的大小/对齐、132字段路径偏移/大小、73枚举值共231行一致；10旧函数精确指针赋值严格编译通过。完整覆盖与命令见rk432记录，临时头/源码/对象/可执行文件已清理。这关闭该目标、该基线的布局声明对照，不替代旧头消费者链接当前库后的真实媒体运行，也不外推Windows ABI。

## rk433 旧消费者运行边界

旧头038f069c编译原realtime_beta_c.c并链接当前库，完整120秒H264720p30→MPEG-TS/RTP HEVC720p30/8Mbps CBR实际出图，VLC原生快照确认。但源结束约10秒后controller报告ProgressTimeout，消费者FAILED/RUNTIME_FAILURE、exit1；不是SOURCE_LOSS或正常完成，不能记整项通过。旧头调用/真实输出兼容已观察，自然终态行为须独立审查，不能仅由此推断ABI破坏。所有临时文件和精确PID均清理，详见rk433记录。

## rk434 启动回调边界

两个无媒体源补充会话实际验证STARTING回调内request_stop，以及回调内release防误用拒绝后request_stop。两次请求返回OK，后者局部句柄保持不变；外部release后句柄为空。两次均观察当前既有准备前取消语义：FAILED、REQUESTED_STOP，恰一CANCELLED/STOP错误事件，未编码、无worker错误。消费者检查进程均exit0只表示该精确边界符合预期，不代表媒体会话正常COMPLETED。

合屏固定输出不支持以remove_output触发回调；该假设方案已在执行前撤销，未改生产代码。运行期间回调、准备压力及完整可靠性门禁仍未闭合，详见rk434记录。

## rk446：正预算不足通过，RUNNING回调停止失败

正预算1字节实际触发root准备存储准入错误；ERROR回调读取FAILED快照成功，外部release句柄为空，修正临时消费者漏识别精确错误文本后复验exit0。仅关闭早期容量不足边界，非深层部分准备回滚。RUNNING回调内get_snapshot/request_stop均成功，但共享stop先取消credit、后发布worker停止标志，导致Cancelled误计首错，FAILED/REQUESTED_STOP、workerErrors5、encoded0、exit1。该门禁仍FAIL，不能改判据接受失败。详见realtime-composition-rk446-c-boundaries.md；临时产物已清理。

## rk447 早停复验仍FAIL

8a6f8af1修复后RUNNING回调内两API成功，workerErrors0，原credit竞态未复现；但未绑定mux在stop时被要求正常finish，进入FAILED/SHUTDOWN_FAILURE、encoded0、exit1。需区分未激活准备取消与已激活严格收尾，不能以未绑定判成功掩盖原错。详见realtime-composition-rk447-c-callback.md；本轮临时项与进程已清理。

## rk448 RUNNING回调早停通过

ce71265d经双独立SOURCE PASS、目标增量构建成功，同一C消费者/原双源声明复验：RUNNING回调读取与request_stop成功，COMPLETED/REQUESTED_STOP、workerErrors0/event_errors0、release句柄为空、exit0。encoded0，仅关闭运行状态早停边界，非持续出流后停止或内容A/V。rk446预算不足边界与本项已补齐；共享Windows、已激活输出停止及整体可靠性仍待最新版本复验。详见realtime-composition-rk448-c-callback.md，临时消费者及日志已清理。

## rk536 当前 Release 调用方编译核验

目标机和本机 examples/rkmpp_composition.c 的 SHA-256 一致，为 462c6b41c35cc9ec19973f24b3fbc42e00686d91abfd22aa752e517854e893f0。目标机直接使用构建目录中的三个静态库进行开发验证：

```bash
d=acceptance/rk536
b=out/build/rk-release
f=$PWD/out/dependency-work/prefix-ffmpeg-cancel-20261118
m=$PWD/out/dependency-work/prefix-mpp-cancel-eos-20261118
export PKG_CONFIG_PATH="$f/lib/pkgconfig"
export LD_LIBRARY_PATH="$f/lib:$m/lib:/opt/mt-tools/gcc-12.4-native/lib64"
gcc=/opt/mt-tools/gcc-12.4-native/bin
libs=$(pkg-config --libs libavfilter libavcodec libavformat libavutil libswscale libswresample)
"$gcc/gcc" -std=c11 -Wall -Wextra -Werror -Iinclude -c examples/rkmpp_composition.c -o "$d/example.o"
"$gcc/g++" "$d/example.o" -Wl,--start-group "$b/libmedia_transcode_beta.a" "$b/libmedia_transcode_realtime_application.a" "$b/libmedia_transcode_core.a" -Wl,--end-group $libs /usr/local/lib/aarch64-linux-gnu/librga.so -pthread -ldl -o "$d/example"
"$d/example"
"$d/example" '' 192.168.96.122
```

示例链接成功，ldd 解析到指定候选目录的 libavcodec.so.62 与 librockchip_mpp.so.1。无参数 PID 2151501 显示用法并按约定退出 2；空绑定地址 PID 2153485 实际调用合屏 C 入口，start_status=1，进程退出 1。两次加载均出现 MPP 的 client 12 driver is not ready 提示。本项只覆盖开发构建的调用方链接、装载和参数拒绝；四源成功运行与打包 SDK 仍须单独验收。
