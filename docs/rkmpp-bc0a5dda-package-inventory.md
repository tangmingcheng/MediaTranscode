# RKMPP bc0a5dda 版本产物及可移植闭包

目标机 192.168.130.229，源码 bc0a5dda53ffae4f7e7bad6724a837ca58988b7a。Windows 和 RKMPP 的 4K30 CLI 验收、RKMPP 同库 C 示例 720p30 验收完成后生成独立目录。原 r4 与 3aae26f6 候选目录均保留。[RK860 CLI 实流](realtime-composition-rk860-drain-validation.md) · [RK861 静态库实流](realtime-composition-rk861-c-validation.md)

| 产物 | 目标机绝对路径或摘要 |
|---|---|
| SDK | /home/tang/packages/media-transcode-beta-rkmpp-bc0a5dda-20261204 |
| 合并静态库 | /home/tang/packages/media-transcode-beta-rkmpp-bc0a5dda-20261204/lib/libmedia_transcode_beta.a |
| 可移植程序目录 | /home/tang/packages/media-transcode-beta-rkmpp-bc0a5dda-20261204/dist/media-transcode-beta-rkmpp-bc0a5dda-20261204-portable-aarch64 |
| 归档 | /home/tang/packages/media-transcode-beta-rkmpp-bc0a5dda-20261204/dist/media-transcode-beta-rkmpp-bc0a5dda-20261204-portable-aarch64.tar.gz |
| 归档字节数、SHA-256 | 93045215，fb36539ec6b192e00fb3e64d2dc5c17247710447a48a99e6a07ce85328bf3050 |
| SDK 清单 SHA-256 | 3aa6ba1a2e6da8697279994c3977f4c904dce57882162676b8eb294197cf967d |
| SDK CLI、示例 SHA-256 | 50e25f602a3a4693fa0d48bab65e7ae1bfb1ae93eb882815423d062667af6b28、d4c5f0a6197a85ce7639ea5e228e3c44ba8564a468cc2b992887728ba3e56c5e |
| 合并库 SHA-256 | 57bd11c1a3615c4ab29ca9e07971ea5906e01eb4295ba8529798954d925ac4ad |

## 验证过程

从该提交重新导出打包脚本，导出件 SHA-256 为 03c16354568109a4d3727fbdb5aabecc051686b4cdb092ffa4155cf26f9f47ec；与 RK860、RK861 的完整验收记录同时进行文件哈希校验。使用私有 mount namespace 挂载冻结脚本至 CMake 的已登记源路径，原 checkout 的脚本不受影响。源根为 /home/tang/MediaTranscode-composition-09093919，环境及动态库路径与 RK860 完全一致。

```bash
unshare --mount --propagation private bash -ec 'mount --bind "$delivery/tools/packaging" "$base/tools/packaging"; "$base/tools/packaging/package_media_transcode_beta.sh" "$base/out/build/rk-release" "$sdk" --source-revision bc0a5dda53ffae4f7e7bad6724a837ca58988b7a --validation-record "$delivery/VALIDATION.md"; "$sdk/package_portable.sh"'
```

两阶段退出 0，MPP 加载时打印 client 12 driver is not ready!。归档 SHA 校验并独立解包，分别验证 SDK 的 SHA256SUMS 和解包文件清单，清除 LD_LIBRARY_PATH、LD_PRELOAD、LD_AUDIT 后，包内 package_portable.py --check 通过。lib 的 76 个名称（75 个动态库名和一个静态库）与 r4、20260910 的基准目录逐一双向比对相同。逐字节核对本轮合并库、SDK 内 CLI、SDK 内示例与 RK860/RK861 的实流实例。

重新用本次独立解包的 include、examples 和 lib 编译 C 示例，编译与链接步骤均退出 0；清除外部加载变量后 ldd 解析该程序的 26 个包内库名称。CLI 的 21 个包内运行库，逐一比对构建环境实际 ldd 所选文件 SHA-256 与 VERSION.json 的来源摘要。示例源码、参数说明及两个头文件均与登记源码相同。

```bash
cc -std=c11 -Wall -Wextra -Werror -I"$u/include" -c examples/rkmpp_composition.c -o "$delivery/example.o"
c++ "$delivery/example.o" -L"$u/lib" -Wl,-rpath-link,"$u/lib" -Wl,-rpath,"$u/lib" -lmedia_transcode_beta -lavdevice -lavfilter -lavcodec -lavformat -lavutil -lswscale -lswresample -lrga -pthread -ldl -o "$delivery/example"
env -u LD_LIBRARY_PATH -u LD_PRELOAD -u LD_AUDIT ldd "$delivery/example"
```

