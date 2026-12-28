"""Builds and previews duality's docs site (docs/docs-site-plan.md).

    py site/make.py setup       once: a Python environment in site/.venv with Sphinx and the theme
    py site/make.py serve       live preview at http://127.0.0.1:8000, rebuilt on every change
    py site/make.py build       the whole site into build/site/html
    py site/make.py reference   only the class reference: the site's pages (site/reference/) and the plain
                                ones for coding agents (reference/), both generated

Any Python 3 starts it; it reruns itself in site/.venv. The reference needs dldoc
(build/tools/dldoc.exe, built by any game's build) and a game's registry.json: the newest
examples/*/build/registry.json, or --registry FILE.
"""

import argparse
import os
import subprocess
import sys
import venv
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
SITE = REPO / "site"
VENV = SITE / ".venv"
VENV_PYTHON = VENV / ("Scripts/python.exe" if os.name == "nt" else "bin/python")
OUT = REPO / "build" / "site"
DOCS_JSON = OUT / "docs.json"
DLDOC = REPO / "build" / "tools" / ("dldoc.exe" if os.name == "nt" else "dldoc")
UCRT64 = Path("C:/msys64/ucrt64/bin")  # libclang's DLLs, for dldoc


def run(cmd, **kw):
    print("  " + " ".join(str(c) for c in cmd))
    return subprocess.run([str(c) for c in cmd], **kw).returncode


def setup():
    if not VENV_PYTHON.exists():
        print(f"creating {VENV}")
        venv.create(VENV, with_pip=True)
    return run([VENV_PYTHON, "-m", "pip", "install", "-q", "-r", SITE / "requirements.txt"])


def newest(paths):
    return max((p.stat().st_mtime for p in paths), default=0)


def docs_json():
    """The engine's docs.json, remade by dldoc when a header or dldoc itself is newer."""
    if not DLDOC.exists():
        sys.exit(f"make.py: {DLDOC} is missing: build any game once (it builds dldoc)")
    sources = [p for p in (REPO / "duality").rglob("*") if p.suffix in (".h", ".cpp")]
    if DOCS_JSON.exists() and DOCS_JSON.stat().st_mtime >= newest(sources + [DLDOC]):
        return 0
    OUT.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ)
    if UCRT64.exists():
        env["PATH"] = str(UCRT64) + os.pathsep + env["PATH"]
    # Relative paths, so docs.json names files as duality/nodes/...
    code = run([DLDOC, "--out", DOCS_JSON.relative_to(REPO).as_posix(), "--engine-root", "duality"], cwd=REPO, env=env)
    if code == 0:
        DOCS_JSON.touch()  # dldoc leaves an unchanged file alone; mark it checked
    return code


def registry_json(chosen):
    if chosen:
        return Path(chosen)
    found = sorted(REPO.glob("examples/*/build/registry.json"), key=lambda p: p.stat().st_mtime)
    if not found:
        sys.exit("make.py: no examples/*/build/registry.json: build an example game once")
    return found[-1]


def reference(registry):
    code = docs_json()
    if code:
        return code
    reg = registry_json(registry)
    print(f"  registry: {reg.relative_to(REPO).as_posix()}")
    inputs = ["--docs", DOCS_JSON, "--registry", reg]
    return run([sys.executable, REPO / "tools" / "make_reference.py", *inputs, "--out", SITE / "reference"]) or \
        run([sys.executable, REPO / "tools" / "plain_reference.py", *inputs, "--out", REPO / "reference"])


def main():
    ap = argparse.ArgumentParser(description="Builds and previews duality's docs site.")
    ap.add_argument("command", choices=["setup", "serve", "build", "reference"])
    ap.add_argument("--registry", help="a game's build/registry.json (default: the newest example's)")
    ap.add_argument("--port", type=int, default=8000)
    args = ap.parse_args()

    if args.command == "setup":
        return setup()
    # Everything else runs in the site's environment.
    if Path(sys.prefix).resolve() != VENV.resolve():
        if not VENV_PYTHON.exists():
            sys.exit("make.py: run `py site/make.py setup` first")
        return subprocess.run([str(VENV_PYTHON), __file__, *sys.argv[1:]]).returncode

    code = reference(args.registry)
    if code or args.command == "reference":
        return code
    html = OUT / "html"
    # -a: write every page each time. The sidebar is baked into each page's HTML, so a page Sphinx
    # didn't rewrite would keep an old sidebar without the chapters added since. Sources are still
    # read only when they change, so this costs little.
    if args.command == "build":
        return run([sys.executable, "-m", "sphinx", "-b", "html", "-a", "-q", "--keep-going", SITE, html])
    # serve: rebuilds on a change to the site's pages or to the engine's headers (the
    # reference is remade first; its own files are ignored so writing them doesn't loop).
    pre = f'"{sys.executable}" "{__file__}" reference' + (f' --registry "{args.registry}"' if args.registry else "")
    return run([sys.executable, "-m", "sphinx_autobuild", SITE, html, "-a", "-q", "--port", args.port,
                "--watch", REPO / "duality", "--ignore", SITE / "reference", "--ignore", VENV,
                "--pre-build", pre])


if __name__ == "__main__":
    sys.exit(main())
