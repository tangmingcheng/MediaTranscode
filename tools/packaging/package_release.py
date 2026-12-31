#!/usr/bin/env python3
"""Assemble one RKMPP Release build into a versioned SDK release directory."""
import argparse
import hashlib
from datetime import date
import json
from pathlib import Path
import re
import shlex
import shutil
import tempfile
import sys

sys.dont_write_bytecode = True
from _package_support import (SDK_EXAMPLES, example_index, progress, create_output, digest, entry, finish, publish_directory, require_elf,
                              require_host, run, verify_manifest, verify_sdk)


def install_package_tools(out):
    scripts = Path(__file__).resolve().parent
    for name in ("package_portable.py", "_package_support.py"):
        shutil.copy2(scripts / name, out / "tools/packaging" / name)
    launcher = out / "package_portable.sh"
    shutil.copyfile(scripts / "package_portable.sh", launcher)
    launcher.chmod(0o755)
    hdmi = ("使用 bin/media_transcode_hdmi_devices 查询 HDMI 端口。静态链接时在 SDK 库之后加入 -ldrm。\n\n"
            if (out / "bin/media_transcode_hdmi_devices").is_file() else "")
    (out / "README.md").write_text(
        "# RKMPP SDK\n\n"
        "启用目标机的媒体库环境，从 SDK 根目录运行示例。各说明包含参数和完整命令。\n\n"
        f"{hdmi}{example_index(out)}\n"
        "接入自己的 C/C++ 程序时使用 include/media_transcode_beta/realtime.h 和 "
        "lib/libmedia_transcode_beta.a。验收记录见 VALIDATION.md。\n\n"
        "在原构建机运行以下命令，脚本自动选择 SDK 记录的运行库，无需设置环境变量。\n\n"
        "```bash\n./package_portable.sh\n```\n\n"
        "从 bin/ 下全部 AArch64 ELF 程序生成 "
        "dist/ 下的可移植目录、.tar.gz 和 .tar.gz.sha256。依赖环境和额外动态加载库"
        "须与验收一致。可向 bin/ 加入业务程序，再次打包会在 dist/repack-*/ 下生成新包。\n",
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


def record_runtime(metadata):
    record_device_library(metadata)
    compiler = Path(metadata["compilers"]["CMAKE_CXX_COMPILER"])
    if not compiler.is_absolute():
        raise ValueError("Expected absolute SDK compiler path")
    runtime = Path(run([compiler, "-print-file-name=libstdc++.so.6"]))
    if not runtime.is_absolute():
        raise ValueError("Cannot locate SDK C++ runtime")
    prefix = Path(metadata["device_library"]["path"]).parent
    pinned = {}
    paths = [runtime] + [prefix / ("lib" + component + ".so") for component in
                         ("avcodec", "avdevice", "avformat", "avfilter", "avutil", "swscale", "swresample")]
    drm = Path(metadata["drm_library"]) if "drm_library" in metadata else None
    if drm is not None:
        paths.append(drm)
    for path in paths:
        origin = path.resolve(strict=True)
        require_elf(origin)
        name = run(["patchelf", "--print-soname", origin])
        if not name or name in pinned:
            raise ValueError("Missing or duplicate SDK SONAME: " + str(origin))
        checksum = digest(origin)
        if path == drm and (origin != drm or checksum != metadata["input_sha256"].get(str(origin))):
            raise ValueError("DRM runtime differs from the SDK build input")
        pinned[name] = {"path": str(origin), "sha256": checksum}
    if metadata.get("pinned_runtime", pinned) != pinned:
        raise ValueError("SDK runtime changed since release")
    metadata["pinned_runtime"] = pinned


def merge_archives(cache, archive_paths, destination):
    progress("Merging SDK static libraries")
    # MRI treats spaces as delimiters, so stage each archive under a numeric name.
    with tempfile.TemporaryDirectory(prefix="mt-archive-") as temporary:
        work = Path(temporary)
        commands = ["CREATE merged.a"]
        for index, path in enumerate(archive_paths):
            name = f"{index}.a"
            shutil.copy2(path, work / name)
            commands.append(f"ADDLIB {name}")
        commands.extend(["SAVE", "END", ""])
        run([cache["CMAKE_AR"], "-M"], cwd=work, input="\n".join(commands))
        run([cache["CMAKE_RANLIB"], work / "merged.a"])
        shutil.copy2(work / "merged.a", destination)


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
            record_runtime(metadata)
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
    programs = [build / "media_transcode_realtime_video_cli"]
    platform_libraries = [Path(cache["MEDIA_RGA_LIBRARY"]).resolve(strict=True)]
    drm = None
    if cache.get("MT_DRM_FOUND") == "1":
        archives.append("libmedia_transcode_drm.a")
        programs.append(build / "media_transcode_hdmi_devices")
        drm = Path(cache.get("pkgcfg_lib_MT_DRM_drm", ""))
        if not drm.is_absolute():
            raise ValueError("DRM enabled without a resolved libdrm path in the build cache")
        drm = drm.resolve(strict=True)
        platform_libraries.append(drm)
    archive_paths = [build / name for name in archives]
    header = source / "include/media_transcode_beta/realtime.h"
    examples = [source / "examples" / (name + suffix)
                for name in SDK_EXAMPLES for suffix in (".c", ".md")]
    examples.append(source / "examples/realtime_example_arguments.h")
    validation = args.validation_record.resolve(strict=True)
    inputs = archive_paths + programs + [header, *examples, source / "LICENSE.txt", validation]
    for path in inputs:
        if not path.is_file():
            raise ValueError("Missing build/source input: " + str(path))
    for program in programs:
        require_elf(program)
    for key in ("CMAKE_C_COMPILER", "CMAKE_CXX_COMPILER", "CMAKE_AR", "CMAKE_RANLIB"):
        if not Path(cache[key]).is_file():
            raise ValueError("Tool from CMake cache is unavailable: " + key)
    # FindALSA requires both the headers and the library to enable PCM capture.
    if all(cache.get(key) and not cache[key].endswith("-NOTFOUND")
           for key in ("ALSA_INCLUDE_DIR", "ALSA_LIBRARY")):
        platform_libraries.append(Path(cache["ALSA_LIBRARY"]).resolve(strict=True))
    for library in platform_libraries:
        require_elf(library)
    inputs += [*platform_libraries, build / "CMakeCache.txt"]
    packages = ["libavfilter", "libavcodec", "libavformat", "libavutil", "libswscale", "libswresample"]
    link_flags = shlex.split(run(["pkg-config", "--libs", *packages]))
    destination = args.release_dir or default_release(args.source_revision)
    if build == destination.resolve() or build in destination.resolve().parents:
        raise ValueError("New SDK must be outside the build directory")
    with publish_directory(destination) as staging:
        out = create_output(staging)
        for name in ("bin", "lib", "internal", "include/media_transcode_beta", "examples", "tools/packaging"):
            (out / name).mkdir(parents=True)
        for archive in archive_paths:
            name = "libmedia_transcode_beta_facade.a" if archive == archive_paths[0] else archive.name
            shutil.copy2(archive, out / "internal" / name)
        merge_archives(cache, archive_paths, out / "lib/libmedia_transcode_beta.a")
        for program in programs:
            shutil.copy2(program, out / "bin" / program.name)
        shutil.copy2(header, out / "include/media_transcode_beta/realtime.h")
        for path in examples:
            shutil.copy2(path, out / "examples" / path.name)
        shutil.copy2(source / "LICENSE.txt", out / "LICENSE.txt")
        shutil.copy2(validation, out / "VALIDATION.md")
        with tempfile.TemporaryDirectory(prefix="mt-example-") as temporary:
            for name in SDK_EXAMPLES:
                progress(f"Building SDK example {name}")
                obj = Path(temporary) / (name + ".o")
                program = out / "bin" / name
                run([cache["CMAKE_C_COMPILER"], "-std=c11", "-Wall", "-Wextra", "-Werror",
                     "-I" + str(out / "include"), "-c", out / "examples" / (name + ".c"), "-o", obj])
                run([cache["CMAKE_CXX_COMPILER"], obj, out / "lib/libmedia_transcode_beta.a",
                     *link_flags, *platform_libraries, "-pthread", "-ldl", "-o", program])
                require_elf(program)
        metadata = {"format": 1, "kind": "rkmpp-sdk", "declared_source_revision": args.source_revision,
                    "build_dir": str(build), "source_dir": str(source), "architecture": "aarch64",
                    "input_sha256": {str(p): digest(p) for p in inputs},
                    "pkg_config_versions": {p: run(["pkg-config", "--modversion", p]) for p in packages},
                    "compilers": {k: cache[k] for k in ("CMAKE_C_COMPILER", "CMAKE_CXX_COMPILER")}}
        if drm is not None:
            metadata["drm_library"] = str(drm)
        record_runtime(metadata)
        (out / "VERSION.json").write_text(json.dumps(metadata, indent=2) + "\n", encoding="utf-8")
        install_package_tools(out)
        progress("Verifying SDK and writing checksums")
        finish(out)
    print(destination)


if __name__ == "__main__":
    entry(main)
