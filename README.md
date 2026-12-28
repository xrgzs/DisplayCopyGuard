# DisplayCopyGuard

[![CI](https://github.com/xrgzs/DisplayCopyGuard/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/xrgzs/DisplayCopyGuard/actions/workflows/ci.yml)
[![Release](https://github.com/xrgzs/DisplayCopyGuard/actions/workflows/release.yml/badge.svg)](https://github.com/xrgzs/DisplayCopyGuard/actions/workflows/release.yml)
[![License](https://img.shields.io/badge/license-MITNC--1.1-blue)](LICENSE)
![Platform](https://img.shields.io/badge/platform-Windows%2010%20%7C%2011-0078D6)

一个常驻托盘的 Windows 小工具：无论你接上多少台显示器，它都会自动把显示拓扑切成**复制模式**，并把分辨率与刷新率强制到指定值（默认 1920×1080 @ 60Hz）。

## 功能

- **自动复制模式** —— 检测到显示器数量或拓扑变化时，调用 `SetDisplayConfig` 切换为复制模式。
- **强制分辨率** —— 在显示器支持的 32 位模式中挑选最接近目标的分辨率与刷新率。
- **周期校验** —— 默认每 5 秒复查一次，被其他程序改掉也能自动纠正。
- **托盘常驻** —— 左键单击打开设置，右键弹出菜单；启动时不显示窗口。
- **开机自启动** —— 写入 `HKCU\...\CurrentVersion\Run`，以 `--tray` 静默启动。
- **原生界面** —— 纯 Win32 对话框 + Common Controls v6 视觉样式，跟随系统主题与 DPI。

## 系统要求

- Windows 10 1703（Creators Update）或更高版本，Windows 11 推荐
- Microsoft Visual C++ 2015-2026 运行库（x64），绝大多数系统上已经装好
- 无需 .NET 运行时

## 使用

从 [Releases](https://github.com/xrgzs/DisplayCopyGuard/releases) 下载 `DisplayCopyGuard-v*-win-x64.zip`，解压后运行 `DisplayCopyGuard.exe`。

首次运行会弹出设置窗口；之后开机自启时以 `--tray` 静默启动，只在托盘显示图标。

### 托盘菜单

| 菜单项 | 说明 |
| --- | --- |
| 打开设置... | 打开配置窗口 |
| 立即应用 | 立刻执行一次复制模式 + 分辨率强制 |
| 启用守护 | 开关周期校验 |
| 开机自启动 | 开关开机自启 |
| 关于 | 版本信息 |
| 退出 | 结束程序 |

### 设置项

| 项目 | 默认值 | 范围 | 说明 |
| --- | --- | --- | --- |
| 宽度 | 1920 | 640–16384 | 目标分辨率宽度 |
| 高度 | 1080 | 480–16384 | 目标分辨率高度 |
| 刷新率 | 60 | 0–500 | 0 表示不限制 |
| 校验间隔 | 5 秒 | 1–3600 | 周期复查间隔 |
| 启用守护 | 开 | | 关闭后不再自动纠正 |
| 开机自启动 | 开 | | 写入 HKCU Run 键 |

设置保存在 `HKCU\Software\DisplayCopyGuard`。

## 工作原理

1. `QueryDisplayConfig` 读取活动显示路径，统计不同显示源数量：多路径 + 单源 = 复制模式。
2. 不是复制模式时，用 `SetDisplayConfig(SDC_TOPOLOGY_CLONE)` 切换。
3. 分辨率或刷新率不符时，用 `EnumDisplaySettingsEx` 找到最接近的模式，再 `ChangeDisplaySettingsEx` 应用（驱动拒绝刷新率时退化为只改分辨率）。
4. 监听 `WM_DISPLAYCHANGE` 与 `WM_DEVICECHANGE`，变化后延迟 1.5 秒再统一处理，避免驱动尚未就绪。

## 从源码构建

需要 Visual Studio 2026（v145 工具集）与 Windows 10 SDK。

```powershell
msbuild DisplayCopyGuard.vcxproj /m /p:Configuration=Release /p:Platform=x64
```

产物在 `x64\Release\DisplayCopyGuard.exe`。也可以直接用 Visual Studio 打开 `DisplayCopyGuard.slnx`。

## 持续集成与发布

- `.github/workflows/ci.yml` —— push / PR 到 `main` 时构建 Debug 与 Release（x64），并上传产物。
- `.github/workflows/release.yml` —— 推送 `v*` 标签时构建 Release，打包 zip 并创建 GitHub Release。

发版只需打标签：

```bash
git tag v1.0.0
git push origin v1.0.0
```

## 许可

本项目采用 [MIT + No Capture License 1.1（MITNC-1.1）](LICENSE)。

这是一份 **source-available** 许可（非 OSI 开源）：在 MIT 的基础上，保留文本与数据挖掘权利，并排除那些「用公开作品训练基础模型、却对公众实施不对称研究限制或 VIP 门控」的实体。普通个人与公司可以自由使用、修改、分发本项目。

托盘图标来自 [Icons8](https://icons8.com)，遵循其免费许可（仅限非商业用途）。
