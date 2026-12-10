"""Build the December Mac DMG from the released artwork using Xcode Command Line Tools."""
import argparse
from pathlib import Path
import plistlib
import shutil
import subprocess
import tempfile


MAC = Path(__file__).resolve().parent
APP = "卜卜万年历（2026.12版）"
VERSION = "0.5.11"
BUILD = "21"
APP_ICON = MAC.parent / "素材/卜卜万年历.icns"


def resource_names():
    names = {"Calendar.icns", "art/desktop/background.png"}
    for channel in ("desktop", "lock"):
        for day in range(1, 32):
            names.add(f"art/{channel}/2026-12-{day:02d}.jpg")
    for scene in range(4):
        for aspect in range(2):
            names.add(f"art/scenes/{scene}-{aspect}.jpg")
    return names


def check_resources(resources):
    entries = list(resources.rglob("*"))
    if any(path.is_symlink() for path in entries):
        raise ValueError("Unexpected link inside the application resources")
    actual = {path.relative_to(resources).as_posix() for path in entries if path.is_file()}
    difference = actual ^ resource_names()
    if difference:
        raise ValueError(f"December resource inventory mismatch: {sorted(difference)}")


def build_mac(source_resources, output):
    output.mkdir(parents=True, exist_ok=True)
    target = output / f"{APP}-Mac-v{VERSION}.dmg"
    with tempfile.TemporaryDirectory(prefix="bubu-december-", dir=output) as temp:
        root = Path(temp)
        volume = root / "volume"
        app = volume / f"{APP}.app"
        contents = app / "Contents"
        resources = contents / "Resources"
        for name in sorted(resource_names()):
            destination = resources / name
            destination.parent.mkdir(parents=True, exist_ok=True)
            source = APP_ICON if name == "Calendar.icns" else source_resources / name
            shutil.copyfile(source, destination)
        check_resources(resources)

        binaries = contents / "MacOS"
        binaries.mkdir()
        plist = {
            "CFBundlePackageType": "APPL", "CFBundleExecutable": "WallCalendar",
            "CFBundleName": APP, "CFBundleDisplayName": APP,
            "CFBundleVersion": BUILD, "CFBundleShortVersionString": VERSION,
            "CFBundleIdentifier": "local.wallcalendar.sample2027",
            "CFBundleIconFile": "Calendar.icns", "NSHighResolutionCapable": True,
            "LSMinimumSystemVersion": "11.0", "CFBundleDevelopmentRegion": "zh_CN",
        }
        (contents / "Info.plist").write_bytes(plistlib.dumps(plist))
        subprocess.run([
            "xcrun", "clang", "-fobjc-arc", "-Os", "-Wall", "-Wextra", "-Werror",
            "-Wno-unused-parameter", "-Wno-deprecated-declarations", "-mmacosx-version-min=11.0",
            "-arch", "x86_64", "-arch", "arm64", "-I", MAC / "layout", MAC / "Wallpaper.m",
            "-framework", "Cocoa", "-framework", "CoreGraphics", "-framework", "ImageIO",
            "-o", binaries / "WallCalendar",
        ], check=True)
        subprocess.run(["codesign", "--force", "--sign", "-", "--timestamp=none", app], check=True)
        subprocess.run(["codesign", "--verify", "--strict", "--all-architectures", app], check=True)
        (volume / "Applications").symlink_to("/Applications")
        disk = root / "December.dmg"
        subprocess.run(["hdiutil", "create", "-quiet", "-fs", "HFS+", "-format", "UDZO",
                        "-srcfolder", volume, "-volname", APP, disk], check=True)
        subprocess.run(["hdiutil", "verify", "-quiet", disk], check=True)
        disk.replace(target)
    return target


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("resources", type=Path, help="Contents/Resources from the mounted Mac release")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    print(build_mac(args.resources.resolve(), args.output.resolve()))
