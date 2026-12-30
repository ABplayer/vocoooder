# SPDX-License-Identifier: GPL-2.0-only
"""Bundle the local editor with its fonts, license texts and an optional test signal."""
from argparse import ArgumentParser
from base64 import b64encode
from pathlib import Path

here = Path(__file__).resolve().parent
parser = ArgumentParser(description=__doc__)
parser.add_argument("output", type=Path)
parser.add_argument("--demo", action="store_true", help="Include desktop/fixtures.py's sequence.wav")
args = parser.parse_args()
template = here / "editor.html"
if args.output.resolve() == template:
    parser.error("Choose an output other than the source template")
page = template.read_text(encoding="utf8")
art = here.parent / "sampler/art"
for file in sorted(art.iterdir()):
    if file.suffix in (".ttf", ".jpg"):
        mime = "font/ttf" if file.suffix == ".ttf" else "image/jpeg"
        encoded = b64encode(file.read_bytes()).decode("ascii")
        page = page.replace("../sampler/art/" + file.name, f"data:{mime};base64,{encoded}")
    elif file.name.endswith("-OFL.txt"):
        page += "\n<!-- " + file.name + "\n" + file.read_text(encoding="utf8") + " -->\n"
if args.demo:
    wav = here.parent / "desktop/build/fixtures/sequence.wav"
    page = page.replace("__DEMO__", b64encode(wav.read_bytes()).decode("ascii"))
args.output.write_text(page, encoding="utf8")
