# 构建 2026 年 12 月 Mac 安装包

在 macOS 上准备 Python 3 和 Xcode Command Line Tools。双击本版 DMG 挂载磁盘映像，在仓库根目录运行以下命令。打包程序从已发布应用中取出 31 天的桌面和锁屏图，以及共用底图和图标，编译 Intel 和 Apple 芯片通用程序，签名并校验 DMG。

```sh
python3 mac/package_december.py "/Volumes/卜卜万年历（2026.12版）/卜卜万年历（2026.12版）.app/Contents/Resources" --output dist
```

程序按电脑当地日期取图。这一版从 12 月 1 日开始，12 月 31 日结束。[锁屏跨日回归测试](../tools/check_mac_lock.m)
