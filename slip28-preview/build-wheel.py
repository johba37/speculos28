"""Build the developer wheel from the adjacent patched Speculos source and launcher."""

import shutil
import subprocess
import sys
import tempfile
import tomllib
from pathlib import Path

HERE = Path(__file__).resolve().parent
SOURCE = HERE.parent / "speculos"
VERSION = "0.27.9.dev2+slip28.g7c7b4e1"


def main():
    upstream = tomllib.loads((SOURCE / "pyproject.toml").read_text())["project"]
    with tempfile.TemporaryDirectory() as tmp:
        stage = Path(tmp)
        pkg = stage / "speculos"
        shutil.copytree(SOURCE / "speculos", pkg, ignore=shutil.ignore_patterns(
            "__pycache__", "*.pyc", "vnc_server", "*.local", ".DS_Store"))
        if not (pkg / "resources/launcher").is_file():
            sys.exit("Build the patched Speculos launcher first.")
        (pkg / "__version__.py").write_text(f'__version__ = "{VERSION}"\n')
        check = stage / "slip28_preview"
        check.mkdir()
        (check / "__init__.py").write_text("")
        for file in ("check.py", "probe.elf", "probe.c", "probe.ld", "slip28_preview.h"):
            shutil.copy2(HERE / file, check)
        for file in ("COPYING", "COPYING.LESSER"):
            shutil.copy2(SOURCE / file, stage)
        for file in ("LICENSE.openssl", "LICENSE.blst"):
            shutil.copy2(HERE / file, stage)
        config = {
            "name": "speculos", "version": VERSION,
            "description": "Unofficial SLIP-0028 developer preview of Ledger Speculos",
            "python_requires": upstream["requires-python"],
            "install_requires": upstream["dependencies"],
            "license_files": ["COPYING", "COPYING.LESSER", "LICENSE.*"],
            "package_data": {
                "speculos": ["resources/launcher", "fonts/*", "cxlib/*.elf",
                             "sharedlib/*.elf", "api/resources/*", "api/static/*",
                             "api/static/swagger/*", "api/swagger.yaml",
                             "mcu/resources/*", "mcu/icon.png", "mcu/tunes/*"],
                "slip28_preview": ["*.elf", "*.h", "*.ld", "*.c"],
            },
            "entry_points": {"console_scripts": [
                "speculos=speculos.main:main", "speculos-slip28-check=slip28_preview.check:main"
            ]},
        }
        (stage / "setup.py").write_text(
            "from setuptools import find_packages, setup\n"
            f"setup(packages=find_packages(), **{config!r})\n")
        subprocess.run([sys.executable, "setup.py", "bdist_wheel", "--dist-dir",
                        str(HERE.parent / "dist")], cwd=stage, check=True)


if __name__ == "__main__":
    main()
