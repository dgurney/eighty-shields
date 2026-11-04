"""Compile the tester's hot Python modules without changing their arithmetic.

The extension modules are local build products, separate from game code.
DIFFTEST_PYTHON=1 uses the source modules for comparison and debugging.
"""

from __future__ import annotations

import hashlib
import importlib
import importlib.abc
import importlib.machinery
import os
import shlex
import subprocess
import sys
import sysconfig
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from .options import default_build_dir

MODULES = ("rng", "store", "state", "ranges", "invariants", "gen_overrides", "unit_queries", "unit_move", "city_queries",
           "city_turn", "player_queries", "unit_commands", "world", "ui")
SOURCE = os.environ.get("DIFFTEST_PYTHON") == "1"
NAMES = frozenset(f"{__package__}.{name}" for name in MODULES)


class ExtensionLoader(importlib.machinery.ExtensionFileLoader):
    def exec_module(self, module):
        super().exec_module(module)
        if module.__name__ == f"{__package__}.rng":
            import random

            # C++ libraries need not use Python's MT19937 stream representation.
            if module.NativeRandom(0).getstate() == module.SOURCE_RANDOM(0).getstate():
                random.Random = module.NativeRandom


class CompiledModules(importlib.abc.MetaPathFinder):
    directory = None

    def find_spec(self, fullname, path=None, target=None):
        if fullname not in NAMES:
            return None
        if self.directory is None:
            from .heavy import jobs

            root = str(Path(__file__).resolve().parents[3])
            _build(default_build_dir(root, "difftest"), jobs())
        if fullname != f"{__package__}.rng":
            importlib.import_module(f"{__package__}.rng")
        spec = importlib.machinery.PathFinder.find_spec(fullname, [self.directory])
        if spec is None or not isinstance(spec.loader, importlib.machinery.ExtensionFileLoader):
            raise ImportError(f"compiled tester module {fullname} missing from {self.directory}")
        spec.loader = ExtensionLoader(fullname, spec.origin)
        return spec


finder = CompiledModules()


def install():
    # Package initialization precedes every tester submodule, including
    # imports through the harness or a generator's dependencies.
    if not SOURCE:
        sys.meta_path.insert(0, finder)


def prepare(build_dir: str, jobs: int):
    if not SOURCE:
        _build(build_dir, jobs)
        importlib.import_module(f"{__package__}.rng")


def _build(build_dir: str, jobs: int):
    import Cython

    start = time.monotonic()
    here = Path(__file__).resolve().parent
    out = Path(build_dir).resolve() / "python"
    out.mkdir(parents=True, exist_ok=True)
    cc = shlex.split(os.environ.get("CC", "cc"))
    flags = ["-shared", "-fPIC", "-O2", "-ffp-contract=off", "-w", "-I", sysconfig.get_path("include")]
    if sys.platform == "darwin":
        flags += ["-undefined", "dynamic_lookup"]
    version = subprocess.check_output(cc + ["--version"])
    # Safe inference specializes containers and bounded loop indices;
    # arithmetic that may overflow still uses Python integers.
    directives = ["-3", "-X", "annotation_typing=False"]
    if os.environ.get("DIFFTEST_PROFILE") == "1":
        directives += ["-X", "profile=True"]
    salt = repr((sys.version, Cython.__version__, cc, flags, directives)).encode() + version

    def compile_module(name):
        cpp = name in ("rng", "store", "state", "ranges", "invariants")
        source = here / (name + (".pyx" if name in ("rng", "store") else ".py"))
        text = source.read_text()
        # Several modules locate metadata and the game from their source
        # directory. An extension's normal __file__ is in the build instead.
        text = text.replace("from __future__ import annotations\n",
                            "from __future__ import annotations\n\n__file__ = " + repr(str(source)) + "\n", 1)
        compiler, options, cython_options = cc, flags, directives
        extra = b""
        if cpp:
            compiler = shlex.split(os.environ.get("CXX", "g++"))
            options = flags + ["-std=c++20", "-I", str(here)]
            cython_options = directives + ["--cplus"]
            store_headers = ("store.h", "store.pxd", "memory.h", "memory.pxd")
            headers = ("rng.h",) if name == "rng" else store_headers if name == "store" else \
                ("wire.h", "wire.pxd") + store_headers if name == "state" else \
                ("fields.h", "fields.pxd") + store_headers if name == "ranges" else store_headers
            extra = repr((compiler, options, cython_options)).encode() + \
                subprocess.check_output(compiler + ["--version"]) + b"".join((here / h).read_bytes() for h in headers)
        key = hashlib.sha256(salt + extra + text.encode()).hexdigest()
        extension = out / (name + sysconfig.get_config_var("EXT_SUFFIX"))
        stamp = out / (name + ".key")
        if extension.exists() and stamp.exists() and stamp.read_text() == key:
            return False
        pyx, c = out / (name + (".pyx" if cpp else ".py")), out / (name + (".cpp" if cpp else ".c"))
        pyx.write_text(text)
        commands = [[sys.executable, "-m", "cython", "-I", str(here.parent.parent)] + cython_options + ["--module-name", "recomp.tests." + name,
                     "-o", str(c), str(pyx)],
                    compiler + options + [str(c), "-o", str(extension) + ".tmp"]]
        for command in commands:
            result = subprocess.run(command, capture_output=True, text=True)
            if result.returncode:
                raise RuntimeError(f"compiling tester module {name}:\n{result.stdout}{result.stderr}")
        os.replace(str(extension) + ".tmp", extension)
        stamp.write_text(key)
        return True

    # Generated C is large. Two compilers keep the cold build below the
    # tester's memory budget, independently of its state-run parallelism.
    with ThreadPoolExecutor(min(jobs, 2)) as pool:
        compiled = sum(pool.map(compile_module, MODULES))
    finder.directory = str(out)
    print(f"tester Python: {compiled} modules compiled in {time.monotonic() - start:.1f}s", file=sys.stderr)
