#!/usr/bin/env python3
"""Assemble one RKMPP Release build into a versioned SDK release directory."""
import argparse
import hashlib
from datetime import date
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import tempfile
import sys

sys.dont_write_bytecode = True
from _package_support import (progress, create_output, digest, entry, finish, publish_directory, require_elf,
                              require_host, run, verify_manifest, verify_sdk)


def install_package_tools(out):
    scripts = Path(__file__).resolve().parent
    for name in ("package_portable.py", "_package_support.py"):
        shutil.copy2(scripts / name, out / "tools/packaging" / name)
    launcher = out / "package_portable.sh"
    shutil.copyfile(scripts / "package_portable.sh", launcher)
    launcher.chmod(0o755)
    loader_path = os.environ.get("LD_LIBRARY_PATH")
    loader_env = ("LD_LIBRARY_PATH=" + shlex.quote(os.pathsep.join(
        str(Path(directory).absolute()) for directory in loader_path.split(os.pathsep)))
        if loader_path else "-u LD_LIBRARY_PATH")
    (out / "README.md").write_text(
        "# RKMPP SDK\n\n"
        "在目标机启用与验收相同的媒体库环境，从发布目录运行四源合屏示例：\n\n"
        "```bash\n./bin/rkmpp_composition 192.168.130.229 192.168.96.122\n```\n\n"
        "依次替换输入绑定地址和接收端地址。输入源、端口、配置结构与参数含义见 "
        "[合屏示例](examples/rkmpp_composition.md)，调用源码为 examples/rkmpp_composition.c。"
        "接入自己的 C/C++ 程序时使用 include/media_transcode_beta/realtime.h 和 "
        "lib/libmedia_transcode_beta.a。验收记录见 VALIDATION.md。\n\n"
        "在发布目录使用与本次交付相同的库搜索路径生成可移植程序：\n\n"
        f"```bash\nenv -u LD_PRELOAD -u LD_AUDIT {loader_env} ./package_portable.sh\n```\n\n"
        "在同一打包环境中可直接执行 `./package_portable.sh`，从已登记的 bin/ 程序生成 "
        "dist/ 下的可移植目录、.tar.gz 和 .tar.gz.sha256。依赖环境和额外动态加载库"
        "须与验收一致。发布后新增或替换 bin/ 程序会使 SDK 校验失败。\n",
        encoding="utf-8")


def default_release(revision):
    return Path("/home/tang/packages") / (
        "media-transcode-beta-rkmpp-" + revision[:8] + "-" + date.today().strftime("%Y%m%d"))


def record_device_library(metadata):
    if "device_library" in metadata:
        return
    cache_path = Path(metadata["build_dir"]) / "CMakeCache.txt"
    contents = cache_path.read_bytes()
    if hashlib.sha256(contents).hexdigest() != metadata["input_sha256"].get(str(cache_path)):
        raise ValueError("FFmpeg library provenance requires the recorded build cache")
    matches = re.findall(r"^FFMPEG_libav(?:codec|format)_LIBDIR:INTERNAL=(.+)$",
                         contents.decode("utf-8"), re.MULTILINE)
    directories = {Path(value.strip()) for value in matches}
    if len(matches) != 2 or len(directories) != 1 or not next(iter(directories)).is_absolute():
        raise ValueError("Build cache lacks a unique FFmpeg device-library installation")
    path = (directories.pop() / "libavdevice.so").resolve(strict=True)
    require_elf(path)
    metadata["device_library"] = {"path": str(path), "sha256": digest(path)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build_dir", type=Path, nargs="?")
    parser.add_argument("release_dir", type=Path, nargs="?")
    parser.add_argument("--from-sdk", type=Path, help="Repackage an existing verified SDK without rebuilding its binaries")
    parser.add_argument("--sdk-manifest-sha256", help="Trusted source SDK manifest digest")
    parser.add_argument("--destination", type=Path, help="New output directory for --from-sdk")
    parser.add_argument("--source-revision",
                        help="Full source Git commit verified against this build")
    parser.add_argument("--validation-record", type=Path,
                        help="Completed validation record for this exact build")
    args = parser.parse_args()
    require_host()
    if args.from_sdk:
        if args.build_dir or args.release_dir or args.source_revision or args.validation_record:
            parser.error("--from-sdk takes only the existing SDK directory")
        sdk = args.from_sdk.resolve(strict=True)
        if (sdk / ".INCOMPLETE").exists():
            raise ValueError("Source SDK is incomplete")
        if not args.sdk_manifest_sha256 or not re.fullmatch(r"[0-9a-f]{64}", args.sdk_manifest_sha256):
            parser.error("--from-sdk requires --sdk-manifest-sha256 from the verified delivery")
        if digest(sdk / "SHA256SUMS") != args.sdk_manifest_sha256:
            raise ValueError("Source SDK manifest differs from the trusted delivery")
        progress("Checking source SDK")
        verify_sdk(sdk)
        metadata = json.loads((sdk / "VERSION.json").read_text(encoding="utf-8"))
        revision = metadata.get("declared_source_revision", "")
        if (metadata.get("kind") != "rkmpp-sdk" or metadata.get("architecture") != "aarch64"
                or not re.fullmatch(r"[0-9a-f]{40}", revision)):
            raise ValueError("Expected an aarch64 SDK with a full source revision")
        destination = args.destination.absolute() if args.destination else default_release(revision)
        if sdk == destination.resolve() or sdk in destination.resolve().parents:
            raise ValueError("New SDK must be outside the source SDK")
        progress("Copying verified SDK into staging")
        with publish_directory(destination) as staging:
            out = create_output(staging)
            for path in sdk.iterdir():
                if path.name == "dist":
                    continue
                if path.is_dir():
                    shutil.copytree(path, out / path.name)
                else:
                    shutil.copy2(path, out / path.name)
            if digest(out / "SHA256SUMS") != args.sdk_manifest_sha256:
                raise ValueError("Copied manifest differs from the trusted delivery")
            verify_manifest(out)
            metadata = json.loads((out / "VERSION.json").read_text(encoding="utf-8"))
            if (metadata.get("declared_source_revision") != revision or metadata.get("kind") != "rkmpp-sdk"
                    or metadata.get("architecture") != "aarch64"):
                raise ValueError("Staged SDK identity differs from the selected release")
            (out / "tools/packaging").mkdir(parents=True, exist_ok=True)
            install_package_tools(out)
            metadata["source_sdk_manifest_sha256"] = args.sdk_manifest_sha256
            record_device_library(metadata)
            (out / "VERSION.json").write_text(json.dumps(metadata, indent=2) + "\n", encoding="utf-8")
            finish(out)
        print(destination)
        return
    if args.sdk_manifest_sha256:
        parser.error("--sdk-manifest-sha256 requires --from-sdk")
    if args.destination:
        parser.error("--destination requires --from-sdk")
    if not args.build_dir or not args.validation_record or not args.source_revision:
        parser.error("build_dir, --source-revision and --validation-record are required when using a build")
    if not re.fullmatch(r"[0-9a-f]{40}", args.source_revision):
        raise ValueError("source-revision must be a full Git SHA-1")
    build = args.build_dir.resolve(strict=True)
    cache = {}
    for line in (build / "CMakeCache.txt").read_text().splitlines():
        match = re.match(r"([^:#]+):[^=]+=(.*)", line)
        if match:
            cache[match[1]] = match[2]
    if cache.get("CMAKE_BUILD_TYPE") != "Release":
        raise ValueError("Expected an existing Release CMake build")
    source = Path(cache["CMAKE_HOME_DIRECTORY"]).resolve(strict=True)
    # Use the scripts that belong to the same source tree as the build.
    if Path(__file__).resolve().parent != source / "tools/packaging":
        raise ValueError("Run the packager from the CMake source checkout")
    archives = ["libmedia_transcode_beta.a", "libmedia_transcode_realtime_application.a",
                "libmedia_transcode_core.a"]
    inputs = [build / name for name in archives]
    inputs += [build / "media_transcode_realtime_video_cli",
               source / "include/media_transcode_beta/realtime.h",
               source / "examples/rkmpp_composition.c", source / "examples/rkmpp_composition.md",
               source / "LICENSE.txt", args.validation_record.resolve(strict=True)]
    example_arguments = source / "examples/realtime_example_arguments.h"
    for path in [*inputs, example_arguments]:
        if not path.is_file():
            raise ValueError("Missing build/source input: " + str(path))
    require_elf(inputs[3])
    for key in ("CMAKE_C_COMPILER", "CMAKE_CXX_COMPILER", "CMAKE_AR", "CMAKE_RANLIB"):
        if not Path(cache[key]).is_file():
            raise ValueError("Tool from CMake cache is unavailable: " + key)
    rga = Path(cache["MEDIA_RGA_LIBRARY"]).resolve(strict=True)
    require_elf(rga)
    inputs += [rga, build / "CMakeCache.txt"]
    packages = ["libavfilter", "libavcodec", "libavformat", "libavutil", "libswscale", "libswresample"]
    link_flags = shlex.split(run(["pkg-config", "--libs", *packages]))
    destination = args.release_dir or default_release(args.source_revision)
    if build == destination.resolve() or build in destination.resolve().parents:
        raise ValueError("New SDK must be outside the build directory")
    with publish_directory(destination) as staging:
        out = create_output(staging)
        for name in ("bin", "lib", "internal", "include/media_transcode_beta", "examples", "tools/packaging"):
            (out / name).mkdir(parents=True)
        for name in archives:
            archive_name = "libmedia_transcode_beta_facade.a" if name == archives[0] else name
            shutil.copy2(build / name, out / "internal" / archive_name)
        # Relative fixed MRI names avoid treating spaces in build paths as commands.
        progress("Merging SDK static libraries")
        with tempfile.TemporaryDirectory(prefix="mt-archive-") as temporary:
            work = Path(temporary)
            for index, path in enumerate(inputs[:3]):
                shutil.copy2(path, work / (str(index) + ".a"))
            run([cache["CMAKE_AR"], "-M"], cwd=work,
                input="CREATE merged.a\nADDLIB 0.a\nADDLIB 1.a\nADDLIB 2.a\nSAVE\nEND\n")
            run([cache["CMAKE_RANLIB"], work / "merged.a"])
            shutil.copy2(work / "merged.a", out / "lib/libmedia_transcode_beta.a")
        shutil.copy2(inputs[3], out / "bin" / inputs[3].name)
        shutil.copy2(inputs[4], out / "include/media_transcode_beta/realtime.h")
        for path in [*inputs[5:7], example_arguments]:
            shutil.copy2(path, out / "examples" / path.name)
        shutil.copy2(inputs[7], out / "LICENSE.txt")
        shutil.copy2(inputs[8], out / "VALIDATION.md")
        progress("Linking SDK composition example")
        with tempfile.TemporaryDirectory(prefix="mt-example-") as temporary:
            obj = Path(temporary) / "composition.o"
            run([cache["CMAKE_C_COMPILER"], "-std=c11", "-Wall", "-Wextra", "-Werror",
                 "-I" + str(out / "include"), "-c", out / "examples/rkmpp_composition.c", "-o", obj])
            run([cache["CMAKE_CXX_COMPILER"], obj, out / "lib/libmedia_transcode_beta.a",
                 *link_flags, rga, "-pthread", "-ldl", "-o", out / "bin/rkmpp_composition"])
        require_elf(out / "bin/rkmpp_composition")
        metadata = {"format": 1, "kind": "rkmpp-sdk", "declared_source_revision": args.source_revision,
                    "build_dir": str(build), "source_dir": str(source), "architecture": "aarch64",
                    "input_sha256": {str(p): digest(p) for p in [*inputs, example_arguments]},
                    "pkg_config_versions": {p: run(["pkg-config", "--modversion", p]) for p in packages},
                    "compilers": {k: cache[k] for k in ("CMAKE_C_COMPILER", "CMAKE_CXX_COMPILER")}}
        record_device_library(metadata)
        (out / "VERSION.json").write_text(json.dumps(metadata, indent=2) + "\n", encoding="utf-8")
        install_package_tools(out)
        progress("Verifying SDK and writing checksums")
        finish(out)
    print(destination)


if __name__ == "__main__":
    entry(main)
