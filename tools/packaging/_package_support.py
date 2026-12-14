"""Shared filesystem, integrity and ELF checks for the two RKMPP packagers."""
from contextlib import contextmanager
import ctypes
import errno
import hashlib
import os
from pathlib import Path
import platform
import re
import subprocess
import sys
import tempfile


SDK_EXAMPLES = {
    "realtime_beta_c": "单源转码",
    "rkmpp_beta_minimal": "动态增删输出",
    "rkmpp_composition": "四源合屏",
}


def example_index(root):
    return "".join(
        f"- [{title}](examples/{name}.md) — `./bin/{name}`\n"
        for name, title in SDK_EXAMPLES.items()
        if (root / "bin" / name).is_file() and (root / "examples" / (name + ".md")).is_file()
    )


def progress(message):
    print(f"[packaging] {message}", file=sys.stderr, flush=True)


def run(args, **kwargs):
    env = dict(os.environ, LC_ALL="C")
    env.pop("LD_PRELOAD", None)
    env.pop("LD_AUDIT", None)
    for key, value in kwargs.pop("environment", {}).items():
        if value is None:
            env.pop(key, None)
        else:
            env[key] = value
    return subprocess.check_output([str(a) for a in args], env=env,
                                   text=True, **kwargs).strip()


def require_host():
    if platform.system() != "Linux" or platform.machine() != "aarch64":
        raise ValueError("Packaging requires the validated Linux aarch64 RKMPP host")


def digest(path):
    result = hashlib.sha256()
    with Path(path).open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            result.update(block)
    return result.hexdigest()


def files(root, exclude=None):
    result = []
    pending = list(root.iterdir())
    while pending:
        path = pending.pop()
        relative = path.relative_to(root).as_posix()
        if any(c in relative for c in "\n\r\\"):
            raise ValueError("Unsupported manifest filename: " + repr(relative))
        if path.is_symlink():
            raise ValueError("Package files must be materialized, not symlinks: " + relative)
        if path.is_dir():
            if path != exclude:
                pending.extend(path.iterdir())
        elif path.is_file() and relative not in ("SHA256SUMS", ".INCOMPLETE"):
            result.append(path)
        elif not path.is_file() and not path.is_dir():
            raise ValueError("Unsupported package member: " + relative)
    return sorted(result)


def write_manifest(root):
    with (root / "SHA256SUMS").open("w", encoding="utf-8", newline="\n") as manifest:
        for path in files(root):
            manifest.write(digest(path) + "  " + path.relative_to(root).as_posix() + "\n")


def verify_manifest(root, exclude=None, allow_added_programs=False):
    if (root / "SHA256SUMS").is_symlink():
        raise ValueError("Package manifest must be a regular file")
    expected = set()
    for line in (root / "SHA256SUMS").read_text(encoding="utf-8").splitlines():
        checksum, name = line.split("  ", 1)
        if name in expected:
            raise ValueError("Duplicate manifest member: " + name)
        if len(checksum) != 64 or any(c not in "0123456789abcdef" for c in checksum):
            raise ValueError("Invalid SHA-256 for manifest member: " + name)
        expected.add(name)
    actual = {p.relative_to(root).as_posix() for p in files(root, exclude)}
    if allow_added_programs:
        actual -= {name for name in actual - expected if Path(name).parent == Path("bin")
                   and os.access(root / name, os.X_OK)}
    if not actual or expected != actual:
        raise ValueError("Package manifest mismatch (missing, changed or extra files)")
    run(["sha256sum", "--strict", "--check", "--quiet", "SHA256SUMS"], cwd=root)


def verify_sdk(root, allow_added_programs=False):
    import json
    distribution = root / "dist"
    if not distribution.exists() and not distribution.is_symlink():
        verify_manifest(root, allow_added_programs=allow_added_programs)
        return
    if distribution.is_symlink() or not distribution.is_dir():
        raise ValueError("Invalid SDK dist directory")
    portable = distribution / (root.name + "-portable-aarch64")
    archive = distribution / (portable.name + ".tar.gz")
    checksum = distribution / (archive.name + ".sha256")
    expected = {portable, archive, checksum}
    members = set(distribution.iterdir())
    repacks = {p for p in members if re.fullmatch(r"repack-[0-9a-f]{32}", p.name)
               and not p.is_symlink() and p.is_dir()}
    if members - repacks != expected or any(path.is_symlink() for path in expected):
        raise ValueError("Unexpected or incomplete SDK dist contents")
    verify_manifest(root, exclude=distribution, allow_added_programs=allow_added_programs)
    if (portable / ".INCOMPLETE").exists():
        raise ValueError("Incomplete portable directory")
    verify_manifest(portable)
    metadata = json.loads((portable / "VERSION.json").read_text(encoding="utf-8"))
    if metadata.get("release_manifest_sha256") != digest(root / "SHA256SUMS"):
        raise ValueError("Portable directory belongs to a different SDK")
    if checksum.read_text(encoding="utf-8") != digest(archive) + "  " + archive.name + "\n":
        raise ValueError("Portable archive checksum mismatch")


@contextmanager
def publish_directory(destination):
    """Build beside the destination and atomically publish without replacing a concurrent release."""
    destination = Path(destination).absolute()
    if destination.exists() or destination.is_symlink():
        raise FileExistsError(errno.EEXIST, os.strerror(errno.EEXIST), str(destination))
    libc = ctypes.CDLL(None, use_errno=True)
    rename = getattr(libc, "renameat2", None)
    if rename is None:
        raise OSError(errno.ENOSYS, "Atomic no-replace publication requires Linux renameat2")
    rename.argtypes = [ctypes.c_int, ctypes.c_char_p, ctypes.c_int, ctypes.c_char_p, ctypes.c_uint]
    rename.restype = ctypes.c_int
    with tempfile.TemporaryDirectory(prefix=".mt-package-", dir=destination.parent) as temporary:
        staged = Path(temporary) / destination.name
        yield staged
        if staged.is_symlink() or not staged.is_dir():
            raise ValueError("Expected a complete staged package directory: " + str(staged))
        at_fdcwd = -100
        rename_noreplace = 1
        if rename(at_fdcwd, os.fsencode(staged), at_fdcwd, os.fsencode(destination), rename_noreplace):
            error = ctypes.get_errno()
            raise OSError(error, os.strerror(error), str(destination))


def create_output(path):
    # mkdir is exclusive even if another invocation races this one.
    path = Path(path).absolute()
    path.parent.resolve(strict=True)
    path.mkdir()
    (path / ".INCOMPLETE").write_text("Packaging has not completed.\n", encoding="utf-8")
    return path


def finish(root, validate=None):
    write_manifest(root)
    verify_manifest(root)
    if validate is not None:
        validate(root)
    (root / ".INCOMPLETE").unlink()


def require_elf(path):
    header = run(["readelf", "-h", path])
    if "AArch64" not in header or "ELF64" not in header:
        raise ValueError("Expected AArch64 ELF64: " + str(path))


def entry(main):
    try:
        main()
    except (OSError, ValueError, KeyError, subprocess.SubprocessError) as error:
        raise SystemExit("Packaging failed; any .INCOMPLETE directory is not a release: " + str(error))
