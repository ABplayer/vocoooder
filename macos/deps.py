# SPDX-License-Identifier: GPL-2.0-only
"""Fetch pinned PortAudio artifacts only. No Python runtime is needed by the app."""
import hashlib
import io
from pathlib import Path
import subprocess
from zipfile import ZipFile

dest = Path(__file__).resolve().parent / "build"
dest.mkdir(exist_ok=True)


def checked(data, digest):
    if hashlib.sha256(data).hexdigest() != digest:
        raise SystemExit("Unexpected dependency digest")
    return data


def download(url, digest):
    return checked(subprocess.check_output(["curl", "-fsSL", url]), digest)


header = dest / "portaudio.h"
lib = dest / "libportaudio.dylib"
header_sha = "0e2d81de9cd89fb93bfd7f5dc1807627884cc7fe8a5483107328215e7bd447e5"
lib_sha = "5c16982223c8a49e8aa95c11c72ef3967b4b5f997dac8d3f5fee674afeca0c7d"
if not header.exists():
    header.write_bytes(download(
        "https://raw.githubusercontent.com/PortAudio/portaudio/v19.7.0/include/portaudio.h", header_sha))
if not lib.exists():
    wheel = download(
        "https://files.pythonhosted.org/packages/3f/6f/e3dd751face4fcb5be25e8abba22f25d8e6457ebd7e9ed79068b768dc0e5/"
        "sounddevice-0.5.2-py3-none-macosx_10_6_x86_64.macosx_10_6_universal2.whl",
        "943f27e66037d41435bdd0293454072cdf657b594c9cde63cd01ee3daaac7ab3")
    with ZipFile(io.BytesIO(wheel)) as archive:
        lib.write_bytes(checked(archive.read("_sounddevice_data/portaudio-binaries/libportaudio.dylib"), lib_sha))
checked(header.read_bytes(), header_sha)
checked(lib.read_bytes(), lib_sha)
