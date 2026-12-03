# RKMPP 58412733 r4 包清单及开发链接验证

目标机为 192.168.130.229。SDK 路径为 `/home/tang/packages/media-transcode-beta-rkmpp-58412733-20261203-r4`。两阶段打包均退出 0。归档大小为 92,711,254 B，SHA-256 为 `c6ed2b045d2f6b779ac341bb19fa1322432f90512a2513c345e845dad78e60f9`。

~~~sh
sdk=/home/tang/packages/media-transcode-beta-rkmpp-58412733-20261203-r4
name=$(basename "$sdk")-portable-aarch64
(cd "$sdk/dist" && sha256sum -c "$name.tar.gz.sha256")
# 在调用方选定的空目录内执行
tar -xzf "$sdk/dist/$name.tar.gz"
cd "$name"
env -u LD_LIBRARY_PATH -u LD_PRELOAD -u LD_AUDIT python3 tools/packaging/package_portable.py --check .
~~~

## 按文件名核对旧包

比较基准为同机 `/home/tang/packages/media-transcode-beta-rkmpp-475eb8e2-20260910` 下的 SDK 及其 dist 可移植目录。两个 SDK 的 lib 均含 `libmedia_transcode_beta.a`，internal 均含 facade、core、realtime_application 三个静态库。两个可移植目录的 lib 均有 76 个相同文件名，双向差集为空。r4 包含 75 个动态库名称及合并静态库，同一库的文件名、SONAME 和开发链接名通过包内硬链接共享数据。r4 的 include、internal、examples 与合并库均已和 r4 SDK 逐文件比对一致。

旧包 bin 为 beta_minimal、transcoder 和 realtime CLI。r4 继承验收 SDK 中的 realtime CLI 和四源 C 示例 rkmpp_composition。调用配置结构、字段、端口和选定音频见解包目录的 `examples/rkmpp_composition.md`，源码见同目录的 `rkmpp_composition.c`。

## 依赖来源

复核原 SDK 登记的 CMakeCache.txt SHA-256 为 `5237f771d5e07fbcb4b44ce8f74d5efa6664d8995daff440defbbe5f41ce5cc6`。cache 内 libavcodec、libavformat 的安装库目录都指向目标项目 `out/dependency-work/prefix-ffmpeg-cancel-20261118/lib`。r4 使用该安装中的 libavdevice.so.62.3.102，其原始 SHA-256 为 `200cc7cfca3566b533cff30f82af4ca71779c5fc92829b23fad4dc57c5f7a496`。ffenv 默认前缀中同版本文件为 `7bac88f1feb692083639250d780a80e03c60c28e0487067a716912127ec4cb10`。r3 和 r4 的两份程序逐字节相同；lib 中仅 libavdevice 的三个硬链接名称对应的内容变化。

libavdevice 的运行依赖包括系统安装提供的 libXau、libXdmcp、libxcb、libbsd。实际验收的 libavcodec 来自 `out/dependency-work/ffmpeg-retry/libavcodec`，libavutil 来自 `out/dependency-work/rk748-pool`，MPP 来自 `out/dependency-work/mpp-lineage/build/mpp`。包内 VERSION.json 的 runtime_sources 记录每个名称对应的源路径和修改 RUNPATH 前的 SHA-256。glibc 和动态加载器由目标系统提供。

## 解包后独立编译

在目标机从 r4 归档独立解包，下面的 u4 为解包绝对路径，c4 为本轮临时编译目录。文件清单及 --check 通过。C 编译及 C++ 链接均退出 0，清除外部加载环境后 ldd 显示 libavdevice.so.62 来自本次解包的 lib。临时目录已清理。

~~~sh
cc -std=c11 -Wall -Wextra -Werror -I"$u4/include" -c "$u4/examples/rkmpp_composition.c" -o "$c4/example.o"
c++ "$c4/example.o" -L"$u4/lib" -Wl,-rpath-link,"$u4/lib" -Wl,-rpath,"$u4/lib" -lmedia_transcode_beta -lavdevice -lavfilter -lavcodec -lavformat -lavutil -lswscale -lswresample -lrga -pthread -ldl -o "$c4/example"
env -u LD_LIBRARY_PATH -u LD_PRELOAD -u LD_AUDIT ldd "$c4/example"
~~~
