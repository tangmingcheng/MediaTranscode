#!/usr/bin/env python3
"""Copy an RKMPP release's executables and resolved ELF closure into a portable directory."""
import argparse
import fnmatch
import gzip
import uuid
import subprocess
import json
import os
from pathlib import Path
import re
import shutil
import sys
import tarfile

sys.dont_write_bytecode = True
from _package_support import (example_index, progress, create_output, digest, entry, finish, publish_directory,
                              require_elf, require_host, run, verify_manifest, verify_sdk)


def write_archive(root, stream):
    """Use gzip-compatible compression, bounded by the process CPU affinity."""
    pigz = shutil.which("pigz")
    if pigz is None:
        with gzip.GzipFile(filename="", mode="wb", fileobj=stream, compresslevel=3, mtime=0) as compressed:
            with tarfile.open(fileobj=compressed, mode="w|") as bundle:
                bundle.add(root, arcname=root.name)
        return
    workers = len(os.sched_getaffinity(0))
    command = [pigz, "-n", "-3", "-p", str(workers), "-c"]
    with subprocess.Popen(command, stdin=subprocess.PIPE, stdout=stream) as compressor:
        try:
            with compressor.stdin as compressed:
                with tarfile.open(fileobj=compressed, mode="w|") as bundle:
                    bundle.add(root, arcname=root.name)
        except BaseException:
            compressor.kill()
            raise
        if compressor.wait():
            raise subprocess.CalledProcessError(compressor.returncode, command)


def system_library(name):
    # glibc and its loader belong to the target OS, never to this bundle.
    return any(fnmatch.fnmatchcase(name, pattern) for pattern in (
        "ld-linux-aarch64.so.*", "libc.so.*", "libm.so.*", "libpthread.so.*",
        "libdl.so.*", "librt.so.*", "libresolv.so.*", "libutil.so.*",
        "libanl.so.*", "libBrokenLocale.so.*", "libthread_db.so.*",
        "libnss_dns.so.*", "libnss_files.so.*", "libnss_compat.so.*", "libnss_hesiod.so.*"))


def dependencies(elf, search=None):
    # Only use this on trusted, locally built ELF files. ldd may invoke a loader.
    env = {"LD_LIBRARY_PATH": search}
    output = run(["ldd", elf], environment=env)
    result = {}
    for line in output.splitlines():
        if "not found" in line:
            raise ValueError("Unresolved dependency: " + line.strip())
        matched = re.fullmatch(r"\s*(\S+) => (/.+) \(0x[0-9a-fA-F]+\)\s*", line)
        if matched:
            name, path = matched.groups()
            result[name] = Path(path).resolve(strict=True)
        elif re.fullmatch(r"\s*/.+ \(0x[0-9a-fA-F]+\)\s*", line):
            path = Path(line.strip().rsplit(" (", 1)[0])
            if not system_library(path.name):
                raise ValueError("Absolute DT_NEEDED or unexpected loader: " + str(path))
        elif not re.fullmatch(r"\s*linux-vdso\.so\.\d+ \(0x[0-9a-fA-F]+\)\s*", line):
            raise ValueError("Unsupported ldd result: " + line)
    return result


def program_loader(path):
    if not os.access(path, os.X_OK):
        raise ValueError("Program lacks execute permission: " + str(path))
    headers = run(["readelf", "-lW", path])
    loader = re.search(r"Requesting program interpreter: ([^\]]+)\]", headers)
    if loader:
        return loader.group(1)
    if not re.search(r"Entry point 0x[1-9a-fA-F]", headers) or "(NEEDED)" in run(["readelf", "-dW", path]):
        raise ValueError("Expected an executable ELF program: " + str(path))
    return None


def verify_runtime(root, building=False):
    if not building and (root / ".INCOMPLETE").exists():
        raise ValueError("Incomplete package")
    if not building:
        verify_manifest(root)
    for directory, rpath in (("bin", "$ORIGIN/../lib"), ("lib", "$ORIGIN")):
        for elf in sorted((root / directory).iterdir()):
            if directory == "lib" and elf.suffix == ".a":
                continue
            require_elf(elf)
            if directory == "bin" and program_loader(elf) is None:
                continue
            if run(["patchelf", "--print-rpath", elf]) != rpath:
                raise ValueError("Unexpected runtime path: " + str(elf))
            for name, actual in dependencies(elf).items():
                if not system_library(name) and actual != (root / "lib" / name).resolve():
                    raise ValueError("Dependency escaped package: " + name + " -> " + str(actual))
    if not building:
        print("Runtime closure and all file checksums verified: " + str(root))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("release_dir", nargs="?", type=Path)
    parser.add_argument("portable_dir", nargs="?", type=Path)
    parser.add_argument("--runtime-library", action="append", default=[], metavar="LOAD_NAME=PATH",
                        help="Exact dlopen basename and absolute library path; repeat as needed")
    parser.add_argument("--archive", action="store_true", help="Also create adjacent tar.gz and sha256")
    parser.add_argument("--check", type=Path, help="Check an existing portable directory without packaging")
    args = parser.parse_args()
    require_host()
    if args.check:
        if args.release_dir or args.portable_dir or args.runtime_library or args.archive:
            parser.error("--check cannot be combined with packaging arguments")
        verify_runtime(args.check.resolve(strict=True))
        return
    if not args.release_dir:
        parser.error("release_dir is required")
    release = args.release_dir.resolve(strict=True)
    if (release / ".INCOMPLETE").exists():
        raise ValueError("Release directory is incomplete")
    progress("Checking SDK manifest")
    verify_sdk(release, allow_added_programs=True)
    metadata = json.loads((release / "VERSION.json").read_text())
    if metadata.get("kind") != "rkmpp-sdk" or metadata.get("architecture") != "aarch64":
        raise ValueError("Expected a release produced by package_release.py")
    programs = sorted((release / "bin").iterdir())
    if not programs:
        raise ValueError("Release contains no executables")
    libraries = {}

    def include(name, path):
        if Path(name).name != name or name in (".", ".."):
            raise ValueError("Invalid library name: " + name)
        if system_library(name):
            return
        path = path.resolve(strict=True)
        require_elf(path)
        if name in libraries and digest(libraries[name]) != digest(path):
            raise ValueError("Conflicting libraries for SONAME " + name)
        libraries[name] = path

    # libavdevice is a supported SDK link dependency even when the bundled
    # example has no DT_NEEDED entry for device input/output.
    device = metadata.get("device_library")
    if not device or not Path(device["path"]).is_absolute():
        raise ValueError("SDK lacks its recorded FFmpeg device library; repackage the verified SDK first")
    device_path = Path(device["path"]).resolve(strict=True)
    if digest(device_path) != device["sha256"]:
        raise ValueError("Device library differs from the SDK provenance")
    directories = []
    for name, item in metadata["pinned_runtime"].items():
        origin = Path(item["path"]).resolve(strict=True)
        if digest(origin) != item["sha256"]:
            raise ValueError("SDK runtime changed: " + str(origin))
        include(name, origin)
        # Pin the system DRM library without prioritizing its entire directory.
        if item["path"] == metadata.get("drm_library"):
            continue
        directory = str(origin.parent)
        if ":" in directory or ";" in directory:
            raise ValueError("Invalid loader directory: " + directory)
        if directory not in directories:
            directories.append(directory)
    search = os.pathsep.join(directories)
    extra = [device_path]
    for specification in args.runtime_library:
        load_name, separator, location = specification.partition("=")
        if not separator or not Path(location).is_absolute() or system_library(load_name):
            raise ValueError("Expected non-system dlopen LOAD_NAME=/absolute/path")
        origin = Path(location).resolve(strict=True)
        include(load_name, origin)
        extra.append(origin)
    roots = programs + extra
    progress("Resolving executable and runtime dependencies")
    for elf in roots:
        require_elf(elf)
        if elf in programs and program_loader(elf) is None:
            continue
        if elf not in programs:
            name = run(["patchelf", "--print-soname", elf])
            if not name:
                raise ValueError("Explicit runtime library has no SONAME: " + str(elf))
            include(name, elf)
        for name, path in dependencies(elf, search).items():
            include(name, path)
    # Some installations materialize linker names and version aliases as copies.
    # Match only numeric versions of the same library family in its own directory.
    for origin in sorted(set(libraries.values())):
        include(origin.name, origin)
        stem, separator, _ = origin.name.partition(".so")
        if not separator:
            continue
        family = re.compile(re.escape(stem) + r"\.so(?:\.[0-9]+)*")
        origin_hash = None
        for alias in origin.parent.iterdir():
            if not family.fullmatch(alias.name) or not alias.is_file():
                continue
            if alias.samefile(origin):
                include(alias.name, origin)
            elif alias.stat().st_size == origin.stat().st_size:
                if origin_hash is None:
                    origin_hash = digest(origin)
                if digest(alias) == origin_hash:
                    include(alias.name, origin)
    # Preserve linker names pointing to the same file under a different stem.
    sources = set(libraries.values())
    for directory in sorted({path.parent for path in sources}):
        for link in sorted(directory.glob("*.so*")):
            if link.is_symlink() and link.resolve() in sources:
                include(link.name, link.resolve())
    # FFmpeg build trees may install the SONAME file without the linker's .so
    # or full-version name. The public version function identifies this binary.
    for component in ("avcodec", "avdevice", "avfilter", "avformat", "avutil",
                      "swscale", "swresample"):
        library = "lib" + component
        matches = {path for name, path in libraries.items()
                   if re.fullmatch(re.escape(library) + r"\.so\.\d+", name)}
        if len(matches) != 1:
            raise ValueError("Expected one FFmpeg runtime for " + library)
        path = matches.pop()
        version = int(run([sys.executable, "-I", "-c",
                           "import ctypes,sys; print(getattr(ctypes.CDLL(sys.argv[1]),sys.argv[2])())",
                           path, component + "_version"], environment={"LD_LIBRARY_PATH": search}))
        major, minor, micro = version >> 16, (version >> 8) & 255, version & 255
        if libraries.get(f"{library}.so.{major}") != path:
            raise ValueError("FFmpeg version differs from SONAME: " + str(path))
        include(library + ".so", path)
        include(f"{library}.so.{major}.{minor}.{micro}", path)
    if args.portable_dir is None:
        distribution = release / "dist"
        name = release.name + "-portable-aarch64"
        if distribution.is_dir():
            distribution = distribution / ("repack-" + uuid.uuid4().hex)
        with publish_directory(distribution) as staging:
            staging.mkdir()
            assemble(release, metadata, programs, libraries, staging / name, archive_requested=True)
        print(distribution / name)
        print(distribution / (name + ".tar.gz"))
        return
    destination = args.portable_dir.absolute()
    if destination.resolve() == release or release in destination.resolve().parents:
        raise ValueError("Portable output must be outside the immutable release directory")
    assemble(release, metadata, programs, libraries, destination, args.archive)
    print(destination)
    if args.archive:
        print(destination.with_name(destination.name + ".tar.gz"))


def assemble(release, metadata, programs, libraries, destination, archive_requested):
    archive = destination.with_name(destination.name + ".tar.gz")
    checksum = archive.with_name(archive.name + ".sha256")
    if archive_requested and (archive.exists() or archive.is_symlink() or checksum.exists() or checksum.is_symlink()):
        raise ValueError("Archive/checksum destination already exists")
    out = create_output(destination)
    for name in ("bin", "lib", "tools/packaging", "examples"):
        (out / name).mkdir(parents=True)
    progress(f"Copying {len(programs)} executables and {len(libraries)} libraries")
    for program in programs:
        shutil.copy2(program, out / "bin" / program.name)
    expected = {libraries[name]: item["sha256"] for name, item in metadata["pinned_runtime"].items()}
    expected[Path(metadata["device_library"]["path"])] = metadata["device_library"]["sha256"]
    materialized = {}
    for name, origin in sorted(libraries.items()):
        member = out / "lib" / name
        if origin in materialized:
            os.link(materialized[origin], member)
        else:
            shutil.copy2(origin, member)
            if origin in expected and digest(member) != expected[origin]:
                raise ValueError("Copied runtime differs from the SDK provenance: " + name)
            run(["patchelf", "--set-rpath", "$ORIGIN", member])
            materialized[origin] = member
    for program in programs:
        if program_loader(program):
            run(["patchelf", "--set-rpath", "$ORIGIN/../lib", out / "bin" / program.name])
    for archive_input in (release / "lib").iterdir():
        if archive_input.suffix != ".a":
            raise ValueError("Unexpected SDK library: " + str(archive_input))
        shutil.copy2(archive_input, out / "lib" / archive_input.name)
    for directory in ("include", "internal", "examples"):
        shutil.copytree(release / directory, out / directory, dirs_exist_ok=True)
    shutil.copy2(release / "VERSION.json", out / "RELEASE_VERSION.json")
    for name in ("VALIDATION.md", "LICENSE.txt"):
        shutil.copy2(release / name, out / name)
    for name in ("package_portable.py", "_package_support.py"):
        shutil.copy2(Path(__file__).resolve().parent / name, out / "tools/packaging" / name)
    (out / "VERSION.json").write_text(json.dumps({
        "format": 1, "kind": "rkmpp-portable", "architecture": "aarch64",
        "release_manifest_sha256": digest(release / "SHA256SUMS"),
        "declared_source_revision": metadata["declared_source_revision"],
        "runtime_sources": {name: {"path": str(p), "sha256": digest(p)} for name, p in libraries.items()},
        "loader": program_loader(release / "bin/media_transcode_realtime_video_cli"),
        "host_glibc": run(["getconf", "GNU_LIBC_VERSION"]),
    }, indent=2) + "\n", encoding="utf-8")
    (out / "README.md").write_text(
        "# RKMPP 可移植程序目录\n\nbin内程序通过包内RUNPATH加载lib，"
        "无需启用ffenv。目标仍须匹配aarch64 Linux、glibc、内核及RKMPP/RGA驱动/设备权限。\n\n"
        "先清除LD_LIBRARY_PATH、LD_PRELOAD、LD_AUDIT，运行：\n"
        "`python3 tools/packaging/package_portable.py --check .`\n\n"
        f"示例与运行命令\n\n{example_index(out)}\n"
        "按 VALIDATION.md 复验实时链路。"
        "开发头文件位于 include/，静态库位于 lib/ 和 internal/。静态依赖检查不替代媒体验收。\n",
        encoding="utf-8")
    progress("Validating portable runtime and writing checksums")
    finish(out, lambda root: verify_runtime(root, building=True))
    if archive_requested:
        pending_archive = archive.with_name(archive.name + ".INCOMPLETE")
        pending_checksum = checksum.with_name(checksum.name + ".INCOMPLETE")
        progress("Compressing portable archive")
        with pending_archive.open("xb") as stream:
            write_archive(out, stream)
        progress("Computing archive SHA-256")
        with pending_checksum.open("x", encoding="utf-8") as stream:
            stream.write(digest(pending_archive) + "  " + archive.name + "\n")
        # Publish only complete files, atomically and without replacing a race winner.
        os.link(pending_archive, archive)
        os.link(pending_checksum, checksum)
        pending_archive.unlink()
        pending_checksum.unlink()


if __name__ == "__main__":
    entry(main)
