"""Reject any installer dependencies before packaging the download-only UI."""
from pathlib import Path
import shutil
import subprocess
import sys

def verify(elf, executable):
    reader=shutil.which("readelf") or shutil.which("llvm-readelf")
    if not reader:
        raise ValueError("Se necesita readelf o llvm-readelf")
    report=subprocess.check_output([reader,"-W","-d","--dyn-syms",str(elf)])
    program=Path(executable).read_bytes()
    for symbol in (b"sceBgft",b"SceBgft",b"sceAppInstUtil",b"SceAppInstUtil",b"/app0/installer.self",b"/api/install",b"127.0.0.1:12800",b"127.0.0.1:8080"):
        if symbol in report or symbol in program:
            raise ValueError("Quedan dependencias del instalador en el ejecutable")
    for marker in (b"/data/pkg",b"HDD:/data/pkg/",b"Package Installer",b"Package Source",b"PKG DELETED"):
        if marker not in program:
            raise ValueError("Falta un componente de la gestión de descargas")
    print("Ejecutable verificado. Solo descarga y gestión de archivos.")

if __name__=="__main__":
    verify(*sys.argv[1:])
