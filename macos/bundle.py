# SPDX-License-Identifier: GPL-2.0-only
from pathlib import Path
import plistlib
import shutil

root = Path(__file__).resolve().parent.parent
build = root / "macos/build"
contents = build / "Vocoooder.app/Contents"
version = (root / "VERSION").read_text().strip().removeprefix("beta")
for d in ("MacOS", "Frameworks", "Resources"):
    (contents / d).mkdir(parents=True, exist_ok=True)
with (contents / "Info.plist").open("wb") as f:
    plistlib.dump(dict(
        CFBundleDevelopmentRegion="zh_CN", CFBundleExecutable="Vocoooder",
        CFBundleIdentifier="com.github.abplayer.vocoooder",
        CFBundleInfoDictionaryVersion="6.0", CFBundleName="Vocoooder",
        CFBundleDisplayName="Vocoooder Studio", CFBundlePackageType="APPL",
        CFBundleShortVersionString=version, CFBundleVersion=version,
        NSPrincipalClass="NSApplication", NSHighResolutionCapable=True,
        LSMinimumSystemVersion="12.0",
        NSMicrophoneUsageDescription="读取声卡上的吉他输入，进行实时音高跟踪和本地录音。"
    ), f)
for src, dst in [(build / "Vocoooder", "MacOS/Vocoooder"),
                 (build / "libportaudio.dylib", "Frameworks/libportaudio.dylib"),
                 (root / "sampler/art/pavilion.jpg", "Resources/pavilion.jpg")]:
    shutil.copyfile(src, contents / dst)
    (contents / dst).chmod(0o644 if dst.startswith("Resources") else 0o755)
