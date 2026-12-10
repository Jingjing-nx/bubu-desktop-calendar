# 构建 2026 年 12 月完整版 v0.5.11

在 macOS 上准备 Python 3 和 Xcode Command Line Tools。从本项目发布页取得十二月 Mac 完整版，双击 DMG 挂载。下列命令从挂载的应用读取已经发行的 31 天素材，图标使用仓库中的小圆角版本。

```sh
RESOURCES="/Volumes/卜卜万年历（2026.12版）/卜卜万年历（2026.12版）.app/Contents/Resources"
python3 mac/package_december.py "$RESOURCES" --output dist
```

Windows 构建另需 Pillow、llvm-mingw 和 NSIS 3。v0.5.11 使用 llvm-mingw 20261202 的 macOS 通用工具链和 NSIS 3.13。将下面两个路径替换为本机工具的位置。脚本生成安装版和便携版，并核对旧版 Windows 所需的系统库与十二月素材清单。

```sh
python3 build.py --platform windows --resources "$RESOURCES" \
  --mingw-bin /path/to/llvm-mingw/bin --nsis /path/to/nsis/bin/makensis --output dist
```

Mac 程序包含两个芯片架构，构建时使用本地签名。Windows 包含 x86、x64 和 ARM64 三种程序。图像按各显示器布局，桌面手动翻页使用单独的浏览日期。锁屏和自动换日读取系统当地日期。

[Mac 跨日与翻页回归测试](../tools/check_mac_lock.m) · [Windows 安装版和便携版交互测试](../tools/check_windows_browsing.cpp) · [显示器布局测试](../tools/check_displays.c)
