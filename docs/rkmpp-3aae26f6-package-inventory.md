# RKMPP 3aae26f6 SDK 与可移植归档校验

2026-12-04 在目标机 192.168.130.229，先完成 [RK855 四源 CLI](realtime-composition-rk855-final-validation.md) 和 [RK856b C 示例](realtime-composition-rk856-final-c-validation.md) 验收，再生成新包。正式交付门禁仍未通过，解包 CLI 的停止排空失败已单列于 [RK857 包后回归](realtime-composition-rk857-unpacked-cli.md)。保留原 r4。

| 产物 | 目标机绝对路径或摘要 |
|---|---|
| SDK | /home/tang/packages/media-transcode-beta-rkmpp-3aae26f6-20261204 |
| 合并库 | /home/tang/packages/media-transcode-beta-rkmpp-3aae26f6-20261204/lib/libmedia_transcode_beta.a |
| portable 目录 | /home/tang/packages/media-transcode-beta-rkmpp-3aae26f6-20261204/dist/media-transcode-beta-rkmpp-3aae26f6-20261204-portable-aarch64 |
| portable 归档 | /home/tang/packages/media-transcode-beta-rkmpp-3aae26f6-20261204/dist/media-transcode-beta-rkmpp-3aae26f6-20261204-portable-aarch64.tar.gz |
| 归档 SHA-256 / 字节数 | 0be841720de2a3b7e01c9ff2c87f1a4d840deafe163a2e23b35fb3368c2a9726 / 93040232 |
| SDK 清单 SHA-256 | 19cf38757673ec43a8b90b98804235c294793fe82f13c18d8cfd9b67522c1b17 |

## 打包与来源

冻结提交 3aae26f64448bc6e86c171119d80ff596a1e4df0。目标源码根 /home/tang/MediaTranscode-composition-09093919，build_dir=out/build/rk-release。逐一比对 examples/rkmpp_composition.c、examples/rkmpp_composition.md、examples/realtime_example_arguments.h 与 include/media_transcode_beta/realtime.h 的 Git blob。三份现存打包 Python 脚本有差异，所以将冻结提交导出的 tools/packaging 放入私有 mount namespace，在子进程内按 CMake 记录路径执行。全局挂载、原源码脚本与旧包均保留。源环境和库路径沿用 RK855。VALIDATION.md 由两份已提交的验收记录原文构成，SHA-256 已在目标机核对。

```bash
unshare --mount --propagation private bash -ec 'mount --bind "$delivery/tools/packaging" "$base/tools/packaging"; "$base/tools/packaging/package_media_transcode_beta.sh" "$base/out/build/rk-release" "$sdk" --source-revision 3aae26f64448bc6e86c171119d80ff596a1e4df0 --validation-record "$delivery/VALIDATION.md"; "$sdk/package_portable.sh"'
```

两个阶段均退出 0。MPP 初始化打印 client 12 driver is not ready!。SDK 中 CLI、C 示例、合并库的 SHA-256 分别为 c6cad5e30b7f00e666c59b798655e205bbc9c975c3a30f13a9563ff2f61a0da4、06c23d4195fe8f5acc94796823af8265af7011a1fe97e7a904a95b7b8c19a615、12aed2fdfb9e8978041764f201781e6133dd421668af1c9e1b1a656a38deb4af，与对应功能验收字节相同。SDK internal 内含 facade、core、realtime_application 三份静态库。

## 解包后核验

校验归档后独立解包，SDK、解包文件的 SHA256SUMS 均通过。使用解包内 package_portable.py --check ，清除 LD_LIBRARY_PATH、LD_PRELOAD 和 LD_AUDIT 后动态闭包通过。两份既有 portable（r4 和 20260910）的 lib 与新 portable 按名称双向对照均无差异，共 75 个动态库名及一个静态库。CLI 的 21 个非系统运行依赖全部核对本次实际构建 CLI 的 ldd 来源与 VERSION.json 记录的原始文件 SHA-256。独立解包的示例、头文件和参数说明与登记源码一致。

以下命令在独立解包目录中实际执行，u 为解包目录，delivery 为该轮临时验证目录。C 编译、链接、清空外部库变量后的 ldd 均成功，重新链接产物的 26 个包内加载项都解析到这次独立解包的 lib。

```bash
cc -std=c11 -Wall -Wextra -Werror -I"$u/include" -c examples/rkmpp_composition.c -o "$delivery/example.o"
c++ "$delivery/example.o" -L"$u/lib" -Wl,-rpath-link,"$u/lib" -Wl,-rpath,"$u/lib" -lmedia_transcode_beta -lavdevice -lavfilter -lavcodec -lavformat -lavutil -lswscale -lswresample -lrga -pthread -ldl -o "$delivery/example"
env -u LD_LIBRARY_PATH -u LD_PRELOAD -u LD_AUDIT ldd "$delivery/example"
```

