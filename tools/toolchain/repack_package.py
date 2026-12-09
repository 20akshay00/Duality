"""Replaces files in a pacman package (.pkg.tar.xz or .pkg.tar.zst), keeping every other entry, its
order and its metadata, and updates those files' lines in the package's .MTREE (size, time and
digests), so `pacman -Qkk` still agrees with what is installed. Used to put BlocksDS's tools built
from their tag into blocksds-toolchain (docs/toolchain-plan.md, D4).

    python3 repack_package.py PACKAGE FOLDER PATH...

Each PATH is a path inside the package (as in its file list, without ./); its new content is
FOLDER/<the part after thirdparty/blocksds/core/tools/>. The package is rewritten in place.
"""
import gzip, hashlib, io, os, re, subprocess, sys, tarfile, time

TOOLS = "thirdparty/blocksds/core/tools/"


def compressor(package):
    if package.endswith(".zst"):
        return ["zstd", "-q", "-19", "-T0"], ["zstd", "-q", "-dc"]
    if package.endswith(".xz"):
        return ["xz", "-T0"], ["xz", "-dc"]
    sys.exit(f"repack_package: unknown compression: {package}")


def mtree_line(line, path, data, mtime):
    """The .MTREE line for PATH with DATA's size and digests; other lines unchanged."""
    if line.split(" ", 1)[0] != "./" + path:
        return line
    fields = {"size": str(len(data)), "time": f"{mtime}.0",
              "md5digest": hashlib.md5(data).hexdigest(),
              "sha256digest": hashlib.sha256(data).hexdigest()}
    for key, value in fields.items():
        line = re.sub(rf"\b{key}=\S+", f"{key}={value}", line)
    return line


def main():
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    package, folder, paths = sys.argv[1], sys.argv[2], sys.argv[3:]
    pack, unpack = compressor(package)
    raw = subprocess.run(unpack + [package], check=True, stdout=subprocess.PIPE).stdout
    mtime = int(time.time())
    new = {}
    for path in paths:
        if not path.startswith(TOOLS):
            sys.exit(f"repack_package: {path} is not under {TOOLS}")
        with open(os.path.join(folder, path[len(TOOLS):]), "rb") as f:
            new[path] = f.read()

    out = io.BytesIO()
    found = set()
    with tarfile.open(fileobj=io.BytesIO(raw)) as src, \
         tarfile.open(fileobj=out, mode="w", format=src.format) as dst:
        for info in src:
            data = src.extractfile(info).read() if info.isfile() else None
            if info.name in new:
                data = new[info.name]
                info.mtime = mtime
                found.add(info.name)
            elif info.name == ".MTREE":
                lines = gzip.decompress(data).decode().split("\n")
                for path, content in new.items():
                    lines = [mtree_line(l, path, content, mtime) for l in lines]
                data = gzip.compress("\n".join(lines).encode(), mtime=0)
            if data is not None:
                info.size = len(data)
                dst.addfile(info, io.BytesIO(data))
            else:
                dst.addfile(info)
    missing = set(new) - found
    if missing:
        sys.exit(f"repack_package: not in {package}: {', '.join(sorted(missing))}")
    packed = subprocess.run(pack, input=out.getvalue(), check=True, stdout=subprocess.PIPE).stdout
    with open(package, "wb") as f:
        f.write(packed)


if __name__ == "__main__":
    main()
