"""Build the Mac, Windows and Linux KDE packages."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
from zipfile import ZIP_DEFLATED, ZipFile

from PIL import Image
from mac.package_december import APP, APP_ICON, VERSION, build_mac as mac, resource_names

ROOT = Path(__file__).resolve().parent
WINDOWS_VERSION = VERSION
WINDOWS_PORTABLE_NAME = f"{APP}-Windows-便携版-v{WINDOWS_VERSION}.zip"


def run(*args):
    subprocess.run([str(x) for x in args], check=True)


def icon(stage):
    with Image.open(APP_ICON) as image:
        master = image.convert("RGBA")
    frames = []
    for side in (16, 24, 32, 48, 64, 128, 256):
        frame = master.resize((side, side), Image.Resampling.LANCZOS)
        # Keep the four transparent corner pixels in the small Explorer and tray icons.
        for corner in ((0, 0), (side-1, 0), (0, side-1), (side-1, side-1)):
            frame.putpixel(corner, (0, 0, 0, 0))
        frames.append(frame)
    master.save(stage / "app.ico", sizes=[frame.size for frame in frames], append_images=frames)


def check_art(stage):
    with Image.open(stage/"art/desktop/background.png") as image:
        if image.size != (3200, 2000):
            raise ValueError("Invalid desktop background")
    days = {f"2026-12-{d:02d}.jpg" for d in range(1,32)}
    expected={name for name in resource_names() if name.startswith("art/")}
    actual={p.relative_to(stage).as_posix() for p in (stage/"art").rglob("*") if p.is_file()}
    if expected != actual:
        raise ValueError(f"December artwork inventory mismatch: {sorted(expected ^ actual)}")
    return sorted(days)


def portable_zip(stage, output, artwork):
    folder = "卜卜万年历便携版/"
    with ZipFile(output / WINDOWS_PORTABLE_NAME,"w",compression=ZIP_DEFLATED,compresslevel=6) as archive:
        archive.write(stage/"portable-bin/x86/卜卜万年历.exe",folder+"卜卜万年历.exe")
        for arch in ("x86","x64","arm64"):
            for exe in ("WallCalendar.exe","ModernLock.exe","LegacyLock.exe"):
                binaries = stage if exe=="ModernLock.exe" else stage/"portable-bin"
                archive.write(binaries/arch/exe,folder+f"bin/{arch}/{exe}")
        for channel,name in [("desktop","background.png"), *artwork]:
            relative=f"art/{channel}/{name}"
            archive.write(stage/relative,folder+relative)
        archive.writestr(folder+"便携设置.ini","[Calendar]\r\n".encode("utf-16"))
        guide=(ROOT/"windows/便携版使用说明.txt").read_text(encoding="utf-8")
        archive.writestr(folder+"使用说明.txt",guide.replace("\n","\r\n").encode("utf-8-sig"))


def windows(stage, output, compilers, nsis, days):
    version_tuple = WINDOWS_VERSION.replace(".", ",") + ",0"
    (stage/"app.rc").write_text(f'''1 24 "app.manifest"
101 ICON "app.ico"
LANGUAGE 4, 2
1 VERSIONINFO
FILEVERSION {version_tuple}
PRODUCTVERSION {version_tuple}
FILEOS 0x40004
FILETYPE 1
BEGIN
  BLOCK "StringFileInfo"
  BEGIN
    BLOCK "080404B0"
    BEGIN
      VALUE "FileDescription", "{APP}"
      VALUE "ProductName", "{APP}"
      VALUE "FileVersion", "{WINDOWS_VERSION}"
      VALUE "ProductVersion", "{WINDOWS_VERSION}"
    END
  END
  BLOCK "VarFileInfo"
  BEGIN
    VALUE "Translation", 0x0804, 1200
  END
END
''', encoding="utf-8")
    template=(ROOT/"windows/app.manifest").read_text()
    (stage/"app.manifest").write_text(template.replace("@VERSION@",WINDOWS_VERSION), encoding="utf-8")
    for arch, target, builtins in (("x86","i686","i386"),("x64","x86_64","x86_64"),("arm64","aarch64","aarch64")):
        out = stage/arch
        out.mkdir(exist_ok=True)
        prefix = compilers/f"{target}-w64-mingw32"
        obj = out/"resources.o"
        run(f"{prefix}-windres","--codepage=65001","-I",stage,"-i",stage/"app.rc","-o",obj)
        builtin = next(compilers.parent.glob(f"lib/clang/*/lib/windows/libclang_rt.builtins-{builtins}.a"))
        portable = stage/"portable-bin"/arch
        portable.mkdir(parents=True,exist_ok=True)
        targets = [("modern","ModernLock",out),("legacy","LegacyLock",out),("window","WallCalendar",out),
                   ("legacy","LegacyLock",portable),("window","WallCalendar",portable)]
        if arch=="x86":
            targets.append(("portable_launcher","卜卜万年历",portable))
        for src, exe, dest in targets:
            modern = src=="modern"
            floor = "0x0602" if modern else "0x0601"
            osver = 2 if modern else 1
            if arch == "arm64":
                floor = "0x0A00"
            args = [f"{prefix}-clang++","-std=c++17","-Os","-Wall","-Wextra","-Werror","-Wno-missing-field-initializers",
                "-Wno-unused-parameter","-DNOMINMAX","-DUNICODE","-D_UNICODE",f"-D_WIN32_WINNT={floor}",
                f"-DWINVER={floor}",f'-DBUBU_APP_NAME=L"{APP}"',"-nostdlib","-fno-exceptions","-fno-rtti","-fno-threadsafe-statics",
                "-fno-stack-protector", "-ffreestanding", "-mwindows", "-Wl,--entry,appEntry",
                f"-Wl,--major-os-version,6,--minor-os-version,{osver},--major-subsystem-version,6,--minor-subsystem-version,{osver}",
                "-I",stage,ROOT/"windows"/f"{src}.cpp",obj,builtin,"-lgdiplus","-luser32","-lgdi32","-ladvapi32","-lkernel32",
                "-lshell32","-lshlwapi","-lcomctl32","-lole32","-luuid","-lwtsapi32"]
            if modern:
                args.append("-lruntimeobject")
            if dest==portable:
                args.append("-DBUBU_PORTABLE")
            # Only memory primitives from the in-box CRT; no UCRT or VC runtime prerequisite on Windows 7.
            program=dest/f"{exe}.exe"
            args.extend(["-lmsvcrt-os" if arch!="arm64" else "-lucrtbase","-Wl,--dynamicbase,--nxcompat","-s","-o",program])
            run(*args)
            report=subprocess.check_output([compilers/"llvm-readobj","--coff-imports",program],text=True).lower()
            if arch!="arm64" and not modern and ("ucrt" in report or "api-ms-win" in report or "combase.dll" in report):
                raise ValueError(f"Unexpected Windows 7 dependency for {exe}")
    artwork=[(c,d) for c in ("desktop","lock") for d in days]
    artwork.extend(("scenes",p.name) for p in sorted((stage/"art/scenes").glob("*.jpg")))
    (stage/"remove-art.nsh").write_text("".join(f'  !insertmacro RemoveOwnedFile "$INSTDIR\\art\\{c}\\{d}"\n'
        for c,d in artwork),encoding="utf-8")
    nsis_env = os.environ.copy()
    nsis_env["LC_ALL"] = "en_US.UTF-8"
    nsis_data = Path(nsis).resolve().parent.parent/"share/nsis"
    if nsis_data.is_dir():
        nsis_env.setdefault("NSISDIR", str(nsis_data))
    subprocess.run([nsis,"-V2","-INPUTCHARSET","UTF8",f"-DSTAGE={stage}",f"-DPRODUCT_NAME={APP}",f"-DVERSION={WINDOWS_VERSION}",ROOT/"windows/installer.nsi"],
                   env=nsis_env,check=True)
    shutil.copyfile(stage/"WallCalendar-Setup.exe",output/f"{APP}-Windows-v{WINDOWS_VERSION}.exe")
    portable_zip(stage, output, artwork)


def check_displays(stage):
    with tempfile.TemporaryDirectory(prefix="wallcalendar-check-") as folder:
        program = Path(folder)/"check-displays"
        run("cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", stage, ROOT/"tools/check_displays.c", "-lm", "-o", program)
        run(program)
        clock = Path(folder)/"check-daily-updates"
        run("c++", "-std=c++17", "-Wall", "-Wextra", "-Werror", ROOT/"tools/check_daily_updates.cpp", "-o", clock)
        run(clock)


def build(stage, output, which, binpath, nsis, resources):
    output.mkdir(parents=True, exist_ok=True)
    if which!="windows":
        mac(resources, output)
    if which!="mac":
        if not binpath or not nsis:
            raise SystemExit("Set MINGW_BIN and MAKENSIS, or pass --mingw-bin and --nsis.")
        stage.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(prefix="december-windows-", dir=stage) as work:
            work=Path(work)
            for name in resource_names():
                if name.startswith("art/"):
                    dest=work/name
                    dest.parent.mkdir(exist_ok=True,parents=True)
                    shutil.copyfile(resources/name,dest)
            for header in ("desktop_layout.h","lock_layout.h"):
                shutil.copyfile(ROOT/"mac/layout"/header,work/header)
            days=check_art(work)
            check_displays(work)
            icon(work)
            windows(work,output,Path(binpath).resolve(),nsis,days)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stage",type=Path)
    parser.add_argument("--output",type=Path,default=ROOT/"安装包")
    has_linux_builder=(ROOT/"linux/package.py").is_file()
    platforms=("both","mac","windows","linux") if has_linux_builder else ("both","mac","windows")
    parser.add_argument("--platform",choices=platforms,default="both")
    parser.add_argument("--mingw-bin",default=os.getenv("MINGW_BIN"))
    parser.add_argument("--nsis",default=os.getenv("MAKENSIS",shutil.which("makensis")))
    parser.add_argument("--resources",type=Path,help="December-only source, Contents/Resources from the published Mac DMG.")
    if has_linux_builder:
        parser.add_argument("--linux-art-from",type=Path,help="Published Windows portable ZIP or extracted art directory for the Linux edition.")
    args=parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="wallcalendar-") as temp:
        if args.platform=="linux":
            from linux.package import build_linux
            source=args.linux_art_from
            if source is None:
                package_dir=ROOT/"安装包"
                source=package_dir/WINDOWS_PORTABLE_NAME
                if not source.is_file():
                    source=package_dir/f"{APP}-Windows.zip"
            build_linux((args.stage or Path(temp)).resolve(),args.output.resolve(),source.resolve())
        else:
            if not args.resources:
                parser.error("Mac and Windows builds require --resources from the December release.")
            build((args.stage or Path(temp)).resolve(),args.output.resolve(),args.platform,args.mingw_bin,args.nsis,args.resources.resolve())
