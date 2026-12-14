# RKMPP 两阶段打包与部署

仅针对Linux aarch64/RKMPP。**先完成合屏功能验收，再执行打包**。功能状态见[合屏计划](docs/realtime-video-composition-plan.md)。

发布路径沿用 `/home/tang/packages/media-transcode-beta-rkmpp-<提交号前8位>-<打包日期>/`。仓库入口和包内入口分别调用两个 Python 3 打包模块。

## 20261214 验证包 218e65d5

.229 上的 SDK 为 `/home/tang/packages/media-transcode-beta-rkmpp-218e65d5-20261214`，便携归档为 `dist/media-transcode-beta-rkmpp-218e65d5-20261214-portable-aarch64.tar.gz`，SHA256 为 `ce46ad8a52cb09981c5aab1dba6c25447b7c08b09040b9d9a653ead2265b623d`。包内 VALIDATION.md 记录打包前的有线预验收，打包后结果见[36 组交叉测试](docs/rkmpp-218e65d5-release-validation.md)。

摄像机 H.264 720p25 输入，CLI 与 C 示例分别输出 H.264、HEVC 三档分辨率，30 fps、6 Mbps CBR。每组供源 120 秒。36 组都取得目标分辨率的变化画面，视频 PES 跨度 119.325 至 120.429 秒。7 组同时满足出流、快照变化、出口零缺号、零过期和迟提交、离线解码无错误及未观察到接收截断的检查。其余 29 组仅作诊断。仅回环收集了 VLC 截断日志。未做整轮无卡顿保证。

| 出口（各 12 组） | 全项通过 | 出口缺号 / 过期未提交 | 迟提交 | 离线解码有错误的组数 | 最大视频 PES 间隔 |
|---|---:|---:|---:|---:|---:|
| 有线 | 6 | 424 / 424 | 17 | 0 | 3306.64 ms |
| 无线 | 1 | 903 / 903 | 3 | 7 | 3293.74 ms |
| 回环 | 0 | 0 / 0 | 0 | 0 | 3298.67 ms |

回环 VLC 共记录 15 次截断。第 10 轮 C 示例 HEVC 720p 三出口均出现约 3.3 秒的最大间隔，仅凭出口无法定位上游原因。测试已清理独立 SSRC、临时抓包、录制、快照、日志和 .232 临时解包副本，保留原业务发流。两端版本可通过各自清单核验。未覆盖本次发布的动态增删或四路合屏回归。

## 20261208 发布库 59b63204

在目标机 `192.168.130.229` 使用以下目录。

```sh
cd /home/tang/packages/media-transcode-beta-rkmpp-59b63204-20261208
```

- SDK 静态库为 `lib/libmedia_transcode_beta.a`，公共头文件为 `include/media_transcode_beta/realtime.h`。
- 单路转码、动态增删输出和四源合屏示例依次为 `bin/realtime_beta_c`、`bin/rkmpp_beta_minimal`、`bin/rkmpp_composition`。包内 `examples/` 提供对应的 C 源码和中文命令说明。
- 便携归档为 `dist/media-transcode-beta-rkmpp-59b63204-20261208-portable-aarch64.tar.gz`，SHA-256 为 `703d6f7e484e612cf1a30a952334a870e0cb622cfb01bc3fc622c5784cb2294f`。

从归档解包后，单源转码、动态增删输出、四源合屏 CLI 及同库重编的 C 合屏示例均通过实流验证。[单源与动态输出](docs/rkmpp-59b63204-sdk-examples-validation.md) · [四源合屏与主动停止](docs/rkmpp-59b63204-portable-validation.md)

## 20261208 验证包 bf96024c

目标机 `192.168.130.229` 上的 SDK 位于 `/home/tang/packages/media-transcode-beta-rkmpp-bf96024c-20261208/`。链接库使用 `lib/libmedia_transcode_beta.a`，程序、C 源码和参数说明分别在 `bin/` 和 `examples/`。

便携归档为 `dist/media-transcode-beta-rkmpp-bf96024c-20261208-portable-aarch64.tar.gz`，SHA-256 为 `f7ecc23cf7ef54ae1ad8e1cd897455787f4010f122d2ad039ca9542f43722aa3`。在 SDK 根目录执行 `./package_portable.sh` 可从发布清单生成便携包。

4K 合屏 CLI 实流通过，720p 合屏 C 示例主动停止时退出 1。[解包验收记录](docs/rkmpp-bf96024c-portable-validation.md)

## 20261204 交付版本 bc0a5dda

目标机 `192.168.130.229` 的 SDK 目录是 `/home/tang/packages/media-transcode-beta-rkmpp-bc0a5dda-20261204/`。开发使用 `lib/libmedia_transcode_beta.a`、`include/` 和 `examples/rkmpp_composition.c`，参数说明见包内 `examples/rkmpp_composition.md`。分发可使用 `dist/media-transcode-beta-rkmpp-bc0a5dda-20261204-portable-aarch64.tar.gz`。该归档解出的 realtime CLI 和 C 示例分别完成了 4K30 与 720p30 四源双轮验证。[目录、SHA-256 与依赖核验](docs/rkmpp-bc0a5dda-package-inventory.md)

## 20261203 修订包 r4

目标机 SDK 位于 /home/tang/packages/media-transcode-beta-rkmpp-58412733-20261203-r4/。其 dist/ 下提供同名 portable-aarch64 程序目录、归档和 SHA-256 文件。此版按旧包逐名补齐 76 个 lib 成员，已从归档独立解包并用包内头文件和库重新编译链接 C 示例。[库清单、来源与调用命令](docs/rkmpp-58412733-r4-package-inventory.md)

从 r4 归档解包的 realtime CLI 已通过两轮四源 4K30 实流。两次全失源期间维持黑屏静音，重入后恢复画面和所选音频。接收端 VLC 有一次 41 ms 迟显。[运行与接收记录](docs/realtime-composition-rk832-validation.md)

同一 r4 归档的 C 示例已通过双轮四源 720p30 实流验证。两轮全部停源后均输出黑屏和静音，重入后恢复；调用方停止退出 0，发送超期和工作线程错误为零。VLC 有一次 45 ms 迟显。[C 示例验收](docs/realtime-composition-rk833-validation.md)

## 20261203 首版包记录

目标机 `192.168.130.229` 上的 SDK 位于 `/home/tang/packages/media-transcode-beta-rkmpp-58412733-20261203/`。静态库是 `lib/libmedia_transcode_beta.a`，调用示例和参数表见 `examples/rkmpp_composition.c` 和 `examples/rkmpp_composition.md`。可移植程序及归档位于该 SDK 的 `dist/` 中。查看可执行程序用法和验证归档：

~~~bash
cd /home/tang/packages/media-transcode-beta-rkmpp-58412733-20261203/dist
bundle=media-transcode-beta-rkmpp-58412733-20261203-portable-aarch64
sha256sum -c "$bundle.tar.gz.sha256"
env -u LD_LIBRARY_PATH -u LD_PRELOAD -u LD_AUDIT "$bundle/bin/media_transcode_realtime_video_cli" --help
~~~

该 SDK 继承实流验收版本 `58412733`。本次重新解包后，SDK 的库、头、源码示例、程序与原包逐文件匹配；两个 portable 程序及 21 个运行库与 RK807 已验收解包逐字节一致。清空外部加载环境后的独立闭包检查通过，CLI 帮助退出 0，MPP 初始化打印 `client 12 driver is not ready!`。本次验证覆盖打包完整性与加载，实流记录见后面的 RK807、RK808。当时生成的归档 SHA-256 为 `3fa92d17260e46d9f6ab45e1f1a9adf7957e7459d19388f6cf9fda6e48e54e51`。

2026-12-03 10:24（UTC+8）复查时，同名路径下的归档为 34,456,478 B，SHA-256 为 a5a1c0287a4df20a44dc3f79ae6cbe593d699ca88d42102030c0eeaa6576d10b，与当时生成的归档不同。其随附校验文件匹配；历史实流记录不能据此转用于该文件。见 [RK831 记录](docs/realtime-composition-rk831-validation.md)。

同一目标机、同一组 SDK 程序和运行库的单次对照，第二阶段含归档从 41.57 秒缩短至 11.14 秒，归档步骤从 30.70 秒缩短至 1.95 秒。对照归档大小从 65,341,567 B 增至 68,994,800 B。正式 SDK 迁移耗时 3.28 秒，正式 dist 耗时 12.66 秒，归档为 68,995,966 B。

部署时保留原目录。仓库打包入口位于 `/home/tang/MediaTranscode-composition-09093919/tools/packaging/package_media_transcode_beta.sh`，四个原脚本已归档到该项目的 `out/packaging-backups/scripts-before-58412733-layout-20261203100330.tar.gz`，附独立校验文件。本机验证了两个并发发布者只有一个能占用新目录；在临时 SDK 注入压缩器错误后，未留下 dist 或暂存目录，恢复压缩器后同名重试成功。

## 发布内容对照

核对交付内容时使用两份基准。RK807 的解包记录用于比对已验收程序与运行库的身份。目标机上的 /home/tang/packages/media-transcode-beta-rkmpp-475eb8e2-20260910/ 用于核对 SDK 与 portable 各自提供的文件、开发链接名和功能。20261203 的首版 portable 与 RK807 一致，但缺少旧 portable 随附的四个静态库、开发头文件及部分共享库名称。

两个打包入口将阶段进度即时写入标准错误，成功后将产物路径写入标准输出。保留两个输出流即可同时观察进度和取得发布目录。

## 构建与打包入口

从源码构建的 SDK 和便携目录在 `bin/` 下提供三个 C 示例。每个程序对应 `examples/` 下的同名源码及中文运行说明。

| 用途 | 程序 |
|---|---|
| 单源实时转码 | `realtime_beta_c` |
| 运行中添加、查看和移除输出 | `rkmpp_beta_minimal` |
| 四路视频合屏和选定音频 | `rkmpp_composition` |

~~~bash
# 在验收构建的 RKMPP 仓库根目录操作。将变量设为本次实际构建、完整提交号及验收文档。
source /opt/mt-tools/mtenv.sh
mtenv on
ffenv on
./tools/packaging/package_media_transcode_beta.sh "$build_dir" \
  --source-revision "$revision" --validation-record "$validation_record"
cd "/home/tang/packages/media-transcode-beta-rkmpp-${revision:0:8}-$(date +%Y%m%d)"
./package_portable.sh
~~~

第一步打印 SDK 的绝对路径。第二步从 SDK 的 `bin/` 收集全部 AArch64 ELF 可执行程序（包括自行加入的业务程序），包括合屏 C 示例，输出 `dist/<SDK名>-portable-aarch64/`、同名 `.tar.gz` 和 `.tar.gz.sha256`。重复执行会保留旧包，并在 dist/repack-*/ 下生成新包，实际路径由脚本输出。SDK 根目录的 README 提供调用示例入口。若已保有验证通过的 SDK，可执行 `./tools/packaging/package_media_transcode_beta.sh --from-sdk /绝对路径/已验收SDK --sdk-manifest-sha256 "$sdk_manifest_sha256"`。从已验证交付的 portable 目录读取 VERSION.json 的 release_manifest_sha256，作为可信的 sdk_manifest_sha256。脚本核对旧清单和复制品，复制原库和程序，从 VERSION.json 继承源码提交，并在新 SDK 记录原清单哈希。输出目录已存在时直接报错。

旧版 58412733 的 SDK 迁移命令如下。原清单的 SHA-256 已与解包实流通过的 portable 元数据逐项对照。新 SDK 沿用旧版本号及二进制；本次打包日期独立记录在目录名。

~~~bash
delivery=/home/tang/MediaTranscode-composition-09093919/out/delivery
sdk="$delivery/media-transcode-rkmpp-58412733-20261202"
trusted="$delivery/unpacked-rk807/media-transcode-rkmpp-58412733-20261202-portable/VERSION.json"
sdk_manifest_sha256=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["release_manifest_sha256"])' "$trusted")
~~~

58412733 打包时还须复现其已验收的 FFmpeg、MPP 与 RGA 库。下面从已验收 portable 记录读取库路径并核对每个源文件的哈希；将同一个 `LD_LIBRARY_PATH` 用于 SDK 迁移及包内第二阶段。新包 README 已记录本次目标机可直接执行的完整命令。已生成的 dist 可直接使用，再次打包同名目标会被拒绝。

~~~bash
verified_libs=$(python3 - "$trusted" <<'PY'
import hashlib, json, sys
from pathlib import Path
libs = json.loads(Path(sys.argv[1]).read_text())["runtime_sources"].values()
dirs = []
for lib in libs:
    path = Path(lib["path"])
    if hashlib.sha256(path.read_bytes()).hexdigest() != lib["sha256"]:
        raise SystemExit(f"运行库校验失败：{path}")
    if str(path.parent) not in dirs:
        dirs.append(str(path.parent))
print(":".join(dirs))
PY
) && test -n "$verified_libs" && \
  LD_LIBRARY_PATH="$verified_libs" ./tools/packaging/package_media_transcode_beta.sh \
    --from-sdk "$sdk" --sdk-manifest-sha256 "$sdk_manifest_sha256" && \
  LD_LIBRARY_PATH="$verified_libs" "/home/tang/packages/media-transcode-beta-rkmpp-58412733-$(date +%Y%m%d)/package_portable.sh"
~~~

## 新候选包 58412733

目标机 `192.168.130.229` 的交付根目录为 `/home/tang/MediaTranscode-composition-09093919/out/delivery/`。以下路径均相对于该目录。

| 用途 | 路径 |
|---|---|
| SDK 静态库 | `media-transcode-rkmpp-58412733-20261202/lib/libmedia_transcode_beta.a` |
| C 公共头 | `media-transcode-rkmpp-58412733-20261202/include/media_transcode_beta/realtime.h` |
| 调用示例与参数 | `media-transcode-rkmpp-58412733-20261202/examples/rkmpp_composition.c` 及同目录 `rkmpp_composition.md` |
| 可移植归档 | `media-transcode-rkmpp-58412733-20261202-portable.tar.gz` |
| 解包实流验证目录 | `unpacked-rk807/media-transcode-rkmpp-58412733-20261202-portable/` |

SDK 静态库 SHA-256 为 `59c8c31dbd48e044d219772cd2e833181ee38460150a7cec716ca2a28ad52cc7`，发布目录 `SHA256SUMS` 复核通过。两阶段脚本均退出 0。归档 SHA-256 为 `832cb8fe151e378e3dcf419f1ff464d4f5d90a82a615da3ddea7bc37791f97cc`。新目录解包后清除外部库环境，文件清单和运行库依赖检查通过。解包 C 示例（720p30）及独立 CLI（4K30）均完成双轮四源、全失源黑屏静音及重入，包内库映射已核对。两轮接收录像和网卡 TS 均通过严格音视频解码，有效匹配区间未检出约 200 ms 以上额外冻结；VLC 各记录一次迟显，分别为 43 ms、45 ms。[C 示例](docs/realtime-composition-rk807-validation.md) · [独立 CLI](docs/realtime-composition-rk808-validation.md) · [4K 接收记录](docs/realtime-composition-rk808-receiver.md)

## 上一候选包 9e6b081e

目标机 192.168.130.229，交付根目录为 `/home/tang/MediaTranscode-composition-09093919/out/delivery/`。该候选版本为 `9e6b081e`。

| 用途 | 相对交付根目录的路径 |
|---|---|
| SDK 静态库 | `media-transcode-rkmpp-9e6b081e-20261130/lib/libmedia_transcode_beta.a` |
| 公共头 | `media-transcode-rkmpp-9e6b081e-20261130/include/media_transcode_beta/realtime.h` |
| 调用示例与参数 | `media-transcode-rkmpp-9e6b081e-20261130/examples/rkmpp_composition.c` 和同目录的 `rkmpp_composition.md` |
| 可移植归档 | `media-transcode-rkmpp-9e6b081e-20261130-portable.tar.gz` |
| 已验证的解压目录 | `unpacked-rk788/media-transcode-rkmpp-9e6b081e-20261130-portable/` |

归档 SHA-256 为 `11978cb059b06ee0b171ff43a2b76b4cabe6f11678e0a21d58c5f698a32e331c`。清除外部动态库环境后，解压版 C 示例通过两轮四源输入、1280×720p30 合屏输出的实流验证，包括全失源黑屏静音、重入恢复和逐格卡顿检查。[解压包验收记录](docs/realtime-composition-rk788-validation.md)

解压包内的独立 realtime CLI 已完成两轮四源输入、3840×2160p30 合屏输出的实流验证，全失源后持续输出，重入后恢复。[解压 CLI 验收记录](docs/realtime-composition-rk789-validation.md) 一次 HEVC 格持帧与输入 RTP 缺号同时出现；另一次 C 会话遇到 RTCP 时间回退后退出，其原因仍未定位。[独立 CLI 记录](docs/realtime-composition-rk785-validation.md) · [RTCP 失败记录](docs/realtime-composition-rk786-validation.md)

## 历史候选包 e39935b9

目标机 192.168.130.229，根目录 `/home/tang/MediaTranscode-composition-09093919/out/delivery/`。源码 e39935b9 的 [C 调用](docs/realtime-composition-rk612-validation.md) 与 [独立 CLI](docs/realtime-composition-rk617-validation.md) 均通过构建产物双轮四源实流验证。两阶段脚本已生成以下文件，SDK 清单、归档哈希与新解包目录的动态依赖闭包均已核验。[解包 CLI 实流复验](docs/realtime-composition-rk618-validation.md) 在四源重入时复现发送超期，[同包重编 SDK 调用者](docs/realtime-composition-rk619-validation.md) 亦在重入时发生发送期限错误，正式交付门禁未通过。

| 用途 | 相对根目录的路径 |
|---|---|
| SDK 静态库 | `media-transcode-rkmpp-e39935b9-20261124/lib/libmedia_transcode_beta.a` |
| 公共头 | `media-transcode-rkmpp-e39935b9-20261124/include/media_transcode_beta/realtime.h` |
| C 调用示例与参数 | `media-transcode-rkmpp-e39935b9-20261124/examples/rkmpp_composition.c`、同目录 `rkmpp_composition.md` |
| 可移植归档 | `media-transcode-rkmpp-e39935b9-20261124-portable.tar.gz` |
| 解包运行目录 | `unpacked-e39935b9-20261124/media-transcode-rkmpp-e39935b9-20261124-portable/` |

归档 SHA-256 为 `f49781af0f691384e883f110aab39e1482e36179d209649da9e7c381c1d7a6bf`。

## 旧候选包与回退路径

目标机 `192.168.130.229` 的交付根目录为 `/home/tang/MediaTranscode-composition-09093919/out/delivery/`。表中候选包对应源码版本 `55af0d2d`。目标机已用 `sha256sum -c --quiet SHA256SUMS` 核验该 SDK 清单，并单独核对了下列可移植归档的 SHA-256。

| 用途 | 相对交付根目录的路径 |
|---|---|
| 链接 C API | `media-transcode-rkmpp-55af0d2d-20261123/lib/libmedia_transcode_beta.a` |
| 同包公共头 | `media-transcode-rkmpp-55af0d2d-20261123/include/media_transcode_beta/realtime.h` |
| 调用示例及参数说明 | `media-transcode-rkmpp-55af0d2d-20261123/examples/rkmpp_composition.c`、同目录 `rkmpp_composition.md` |
| 可移植运行包 | `media-transcode-rkmpp-55af0d2d-20261123-portable.tar.gz` |

归档 SHA-256 为 `e9e6cf1aa5d4487a23fdbf151c0c6402b3341411dda3a505a6e030e51c4ce919`。解包后的 C 示例通过四源双轮音画验证；独立 realtime CLI 在重入时未能满足 RTP 发送期限，完整发布验收待通过。[解包 C 示例实测](docs/realtime-composition-rk567-portable-validation.md) · [解包 CLI 失败记录](docs/realtime-composition-rk568-portable-cli-validation.md)

## 第一阶段：构建结果 → 发布目录

[package_release.py](tools/packaging/package_release.py)读取现有CMake Release构建，不重新编译媒体引擎；使用缓存中的源目录及C/C++编译器编译同包调用示例，不执行程序。

```bash
source /opt/mt-tools/mtenv.sh
mtenv on
# 启用与验收构建完全一致的FFmpeg、pkg-config和运行库环境。
python3 tools/packaging/package_release.py \
  /absolute/build/rk-release /absolute/releases/media-transcode-REVISION \
  --source-revision FULL_40_CHARACTER_GIT_COMMIT \
  --validation-record /absolute/completed-validation.md
```

从CMake缓存指定的源码目录运行脚本。完整提交号及验收记录须由交付者核实；脚本记录声明及输入哈希，不以文档存在代替验收，不自动证明旧构建与提交一致。

| 发布内容 | 来源/用途 |
|---|---|
| `lib/libmedia_transcode_beta.a` | GNU ar MRI合并Beta facade、realtime application、core |
| `internal/*.a` | 保留三个原始archive，facade单独命名 |
| `include/media_transcode_beta/realtime.h` | 构建源码目录的匹配头文件 |
| `bin/media_transcode_realtime_video_cli` | 已构建实时CLI，不混入历史二进制 |
| `examples/rkmpp_composition.c/.md` | C调用示例及逐参数说明 |
| `bin/rkmpp_composition` | 用同包头、合并库和CMake编译器生成的示例 |
| `README.md / VALIDATION.md / VERSION.json / LICENSE.txt` | 使用说明、验收、版本/编译器/pkg-config/输入哈希、项目许可 |
| `tools/packaging/` | 两个入口和共享模块的同源副本 |
| `SHA256SUMS` | 覆盖全部正式文件，清单自身除外 |

需要Python 3、readelf、sha256sum、pkg-config及缓存指定的GNU ar/ranlib、编译器和RGA库。示例显式链接构建实际使用的RGA库，FFmpeg链接使用当前已验收pkg-config环境；不能混用不同版本头文件和库。此阶段是SDK，仍依赖现场动态库。

## 第二阶段：发布目录 → 可移植程序目录

[package_portable.py](tools/packaging/package_portable.py)先核验发布目录完整清单，再收集`bin/`全部AArch64 ELF程序及其真实动态依赖。输出必须是发布目录以外的新目录。

```bash
python3 tools/packaging/package_portable.py \
  /absolute/releases/media-transcode-REVISION \
  /absolute/deploy/media-transcode-REVISION-portable \
  --archive
```

通过ldd收集实际FFmpeg、MPP、RGA、C++运行库等依赖闭包，不硬编码旧版本SONAME。仅对可信本机构建运行ldd，并保持与验收相同的运行库环境。通过dlopen加载的库以可重复的`--runtime-library libfoo.so=/absolute/libfoo.so.1.2`加入，脚本实体保留加载名和SONAME并收集依赖。maps仅提供实际文件，加载名须另从调用/平台配置核实；绝对路径dlopen不能仅靠搬迁库解决。缺库、非AArch64 ELF或同名不同内容库立即失败。

输出同时包含运行与开发文件：`bin/`、`lib/`、参数文档、验收记录、版本与依赖来源/原始哈希、许可和检查入口；合并静态库复制到 `lib/`，匹配头文件、三个原始静态库和源示例分别随 `include/`、`internal/`、`examples/` 一并复制。动态库以所需SONAME实体复制，不产生悬空或指向包外的符号链接。

只修改包内复制品：bin RUNPATH=`$ORIGIN/../lib`，共享库RUNPATH=`$ORIGIN`。移除LD_LIBRARY_PATH、LD_PRELOAD、LD_AUDIT后核对非系统依赖全部来自包内。glibc及loader不打包；目标仍需匹配aarch64 Linux、glibc、内核、RKMPP/RGA驱动及设备权限。不会修改系统安装或外部FFmpeg。

额外需要ldd、patchelf、getconf。包内RUNPATH替代旧env/run-in-sdk环境脚本；统一使用下面的检查入口，避免多套重复逻辑。正常运行程序不依赖Python或检查工具。

## 完整性与交付验证

- 默认 SDK 根目录及其 dist/ 使用同文件系统的私有临时目录构建，校验通过后原子发布，拒绝覆盖。失败清除本次暂存，可原路径重试。显式指定外部 portable 目录时仍使用 .INCOMPLETE 标记，失败目录仅供诊断。
- 所有正式文件写入SHA256SUMS并执行`sha256sum -c`，同时比对完整文件集合，额外文件也会失败。发布目录禁止符号链接，部署库实体化后校验。
- `--archive`可选生成同级tar.gz及独立sha256，拒绝覆盖现有归档。归档先写带`.INCOMPLETE`后缀的文件，完整写入后才发布；归档失败不能凭目录存在宣称归档交付完成。
- 脚本不安装系统、不切换运行服务。先核验构建产物的 CLI 与 C 入口，再执行两阶段打包，最后从新解包目录运行实流复验。

正式交付必须从新目录解包，然后执行：

```bash
env -u LD_LIBRARY_PATH -u LD_PRELOAD -u LD_AUDIT \
  python3 tools/packaging/package_portable.py --check /absolute/unpacked/program-directory
```

检查需要Python 3、readelf、patchelf、ldd、sha256sum。通过后按VALIDATION.md执行真实源→realtime CLI/C调用→VLC链路，核对进程maps、画面/音频、退出和清理；SDK示例须用同包头与库重新编译。哈希、ELF检查和示例编译不能替代功能验收。

## 边界与依据

本轮不实现Windows打包；Windows构建继续使用[VS2026技能](.agents/skills/building-with-vs2026/SKILL.md)，本机FFmpeg保持不变。

[旧Beta交付](docs/dynamic-video-beta-package.md)与[旧依赖部署](docs/dynamic-video-rkmpp-dependency-deployment.md)仅代表历史产物。脚本复用[GNU ar MRI](https://sourceware.org/binutils/docs/binutils/ar-scripts.html)和[patchelf](https://github.com/NixOS/patchelf)机制，不改变媒体DAG或时序策略。
