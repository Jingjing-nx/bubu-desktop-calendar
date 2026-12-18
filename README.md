# 卜卜桌面万年历

桌面使用「薄荷便笺」，把文件整理在「正在进行」「常用文件」「待归档」三个区域。也可以只更换锁屏，或在自己的桌面上摆放独立万年历。

## 版本与下载

| 使用设备 | 历页范围 | 下载 |
| --- | --- | --- |
| Mac，macOS 11 或更高版本，Intel 和 Apple 芯片通用 | 2026 年 12 月及 2027 年全年 | [Mac 完整版 v0.5.21 · DMG](https://github.com/Jingjing-nx/bubu-desktop-calendar/releases/download/2027-v0.5.21/bubu-calendar-2027-macos-v0.5.21.dmg) |
| Windows 7 或更高版本，自动选择 x86、x64 或 ARM64 | 2026 年 12 月及 2027 年全年 | [Windows 安装版 v0.5.22 · EXE](https://github.com/Jingjing-nx/bubu-desktop-calendar/releases/download/2027-v0.5.22/bubu-calendar-2027-windows-v0.5.22.exe) |
| Windows，解压到自己的文件夹或 U 盘使用 | 2026 年 12 月及 2027 年全年 | [Windows 便携版 v0.5.20 · ZIP](https://github.com/Jingjing-nx/bubu-desktop-calendar/releases/download/2027-v0.5.20/bubu-calendar-2027-windows-portable-v0.5.20.zip) |

**Mac v0.5.21** 修复了独立万年历消失、解锁后日期更新延迟和更新提示不准的问题。图片恢复后，设置预览也会一起更新。已安装旧版可直接更新，原邀请码继续有效。[查看 Mac v0.5.21 修复说明和校验值](https://github.com/Jingjing-nx/bubu-desktop-calendar/releases/tag/2027-v0.5.21)

**Windows 安装版 v0.5.22** 修复了部分电脑因主板编号重复，首次激活就被提示「这台电脑已有激活记录」的问题。遇到这条提示，请覆盖安装新版，再用原邀请码激活。[查看 Windows 安装版 v0.5.22 修复说明和校验值](https://github.com/Jingjing-nx/bubu-desktop-calendar/releases/tag/2027-v0.5.22)

**Windows 便携版 v0.5.20** 仍提供独立万年历显示和跨日更新修复，不含这次的激活修复。[查看便携版 v0.5.20 发布说明和校验值](https://github.com/Jingjing-nx/bubu-desktop-calendar/releases/tag/2027-v0.5.20)

## 邀请码怎么用

以上三个包都可免费查看 2026 年 12 月。首次查看 2027 年任意一天时，联网输入邀请码，激活后可离线使用。想提前激活，打开「独立万年历」，点「选日期」和中间的年月，选 2027 年任意一天。激活后点「回到今天」即可。

每个邀请码可绑定一台 Mac 或 Windows 电脑。Windows 安装版 v0.5.22 可以继续使用当前 Windows 账户里保存的有效旧授权。用 v0.5.22 新激活后，请从开始菜单打开安装版，便携版 v0.5.20 无法读取这份新授权。把便携版复制到其他电脑不会转移授权。

## 怎么翻页

- 选「桌面」时，点右下历页两侧的圆箭头，可以看前一天或后一天。点薄荷便笺月历上的日期，可以直接跳到那一天。实心绿圈标记今天，空心绿圈标记正在查看的其他日期。
- 选「独立万年历」时，点圆箭头逐日翻看，或点「选日期」打开月历。可以点月历两侧的箭头切换月份，或点中间的年月直接跳月。拖动纸面可移动历页，拖动四角可等比缩放。
- 点「回到今天」即可恢复当天。跨过午夜或隔天唤醒电脑，历页会跟随本地日期更新。手动翻看时，锁屏继续显示电脑当天的内容。

## 安装与使用

**Mac 完整版 v0.5.21**　打开 DMG，双击「安装或更新卜卜万年历（2027版）」，点「安装」或「更新」。无需先卸载。安装包仅做了本机签名，未经 Apple 公证。

**Mac 独立万年历检查**　只勾选「独立万年历」，点「应用选择」，再收起其他窗口查看桌面。程序会在解锁和唤醒时核对日期，并定期检查历页是否仍在屏幕内。当天手动翻看的日期会保留，跨日后回到今天。

**Mac 锁屏检查**　保留当前墙纸，勾选「锁屏」并点「应用选择」。首次出现提示时点「开始使用」。保持万年历运行，按 **Control + Command + Q** 查看刚锁住时的画面。只选锁屏时，动态墙纸暂时显示为静态图。若应用持续提示无法读取原墙纸，可在系统设置中选择一张本地照片后再试。

**Windows 安装版 v0.5.22**　从任务栏右下角的托盘图标退出旧版，双击 EXE 覆盖安装，再从开始菜单打开新版。即使旧版缺少 `ModernLock.exe`，也无需先卸载或单独下载该文件。Windows 7 更换锁屏时会请求管理员确认。ARM64 电脑需运行支持该架构的 Windows。

**Windows 便携版 v0.5.20**　退出旧版，将 ZIP 完整解压到新文件夹，双击「卜卜万年历.exe」。请保留同目录的 `bin` 和 `art` 文件夹。需要保留原来的选择和历页位置时，启动前把旧版的「便携设置.ini」复制到新文件夹。

**Windows 独立万年历检查**　只勾选「独立万年历」，点「应用选择」，再收起其他窗口查看桌面。如果今天手动翻过日期，可点「回到今天」。跨日后历页会自动回到当天。

**Windows 锁屏检查**　勾选「锁屏」并点「应用选择」，等更新完成后按 **Win + L** 查看当天的锁屏图。如果没有更换，请记录设置窗口的提示、错误码和 Windows 版本。

打开设置，勾选「桌面」「锁屏」或「独立万年历」，再点「应用选择」。选桌面后历页固定在壁纸右下角，锁屏可以单独勾选，四款锁屏图按日轮换。希望开机后自动换图，可以勾选「开机后自动打开万年历」。

## 薄荷便笺桌面预览

![12 月 9 日的薄荷便笺桌面](previews/desktop-2026-12.jpg)

[Mac v0.5.21 发布说明](https://github.com/Jingjing-nx/bubu-desktop-calendar/releases/tag/2027-v0.5.21) · [Windows 安装版 v0.5.22 发布说明](https://github.com/Jingjing-nx/bubu-desktop-calendar/releases/tag/2027-v0.5.22) · [Windows 便携版 v0.5.20 发布说明](https://github.com/Jingjing-nx/bubu-desktop-calendar/releases/tag/2027-v0.5.20) · [十二月版 v0.5.11 发布说明](https://github.com/Jingjing-nx/bubu-desktop-calendar/releases/tag/2026.12-v0.5.11) · [十二月版源码构建说明](mac/README.md) · [更新记录](CHANGELOG.md) · [卜卜电子工具总目录](https://github.com/Jingjing-nx/bubu-tools)
