# DJI 4G Desktop

用 Windows 电脑管理 **DJI 一代 4G 模块（QDC507）**。模块供网时就能查看信号和 SIM 状态、收发短信。通话功能按需启用，关闭窗口后应用留在系统托盘。

**[下载 Windows x64 安装包](https://github.com/hesc618/dji4g-desktop/releases/latest/download/DJI4G-Setup.msi)**　·　[校验文件](https://github.com/hesc618/dji4g-desktop/releases/latest/download/SHA256SUMS.txt)　·　[版本说明](https://github.com/hesc618/dji4g-desktop/releases/latest)　·　[更新记录](CHANGELOG.md)

![设备概览，展示模块状态、实时网速及四项信号指标](docs/images/overview.png)

> 所有截图均由客户端使用模拟数据绘制。图中的地址、信号和速度只用于展示界面。

## 第一次使用

1. **安装。** 下载 `DJI4G-Setup.msi`，双击安装到当前 Windows 账户。升级前请先结束通话和测速、保存草稿，右键托盘图标选择「退出」。安装包未签名，可用 `Get-FileHash .\DJI4G-Setup.msi -Algorithm SHA256` 与校验文件核对。
2. **连接。** 用能传输数据的 USB 线接好一台模块，从开始菜单打开「DJI 4G」。如果提示「配置这台电脑」，先准备备用网络，点击后按 Windows 提示确认。此步骤只为匹配的空闲管理口安装系统自带驱动，可能短暂重连。
3. **开始使用。** 看到「已连接」就可以进入设备概览。只看网络或收发短信，无需安装 Android 工具、导入 APK 或启用通话。之后可从「设备概览 → 使用引导」回来。

![首次使用引导，连接模块后可以跳过两个通话步骤](docs/images/guide.png)

如果电脑能上网，但应用读不到数据，请检查是否有其他软件占用了管理口。**保留 RNDIS 网卡和 USB 复合设备的原驱动。** 本项目仅在特定的一代接口布局上验证过，详见[设备前提](docs/PROJECT.md#设备前提)。

## 日常操作

| 需求 | 操作 |
| --- | --- |
| 收取短信 | 默认只提醒。在「诊断与恢复」可开启自动收取正文。消息可能出现在锁屏上，读取正文可能改变未读状态 |
| 删除短信 | 选择模块存储 ME 或 SIM 卡 SM，点击「多选」。从列表移除只影响显示，永久删除无法撤销 |
| 管理联系人 | 在「通讯录」搜索、保存号码或查看最近通话。记录加密保存在当前 Windows 账户下 |
| 改善信号 | 打开「信号优化」，每换一个位置等同一小区累积 10 次新读数，再记录摆位 |
| 设置连接优先级 | 在「频段与小区 → 优先级」按顺序添加频段、频点或小区。每次生效一个候选，失去服务后尝试下一项 |
| 撤销锁定 | 监测中选「停止并恢复原配置」，暂停或重开后选「恢复原配置」。单纯退出会保留锁定 |

<details>
<summary>查看实时信号曲线和摆位对比</summary>

![信号优化中心，显示 RSRP、RSRQ 曲线和两次模拟摆位对比](docs/images/optimization.png)

网络轮测会消耗流量，切换时可能断网。结束后程序尝试恢复并回读原配置。如果提示待核实，请在原电脑连接原模块，进入「频段与小区 → 优先级」检查恢复状态。

</details>

## 用电脑接打电话

需要支持通话的 SIM 和运营商服务、模块 USB 声卡，以及已启用且在本机获得授权的 ADB 接口。公开安装包不附带第三方语音组件，也不负责解锁设备。

- 在「使用引导」按提示选择 [Android 官方平台工具](https://developer.android.com/tools/releases/platform-tools)中的 `adb.exe`。已安装的工具会自动检测。准备自己有权使用的兼容 `DJI4G-TOOL.apk`，下载目录也支持 `.apk.1`。文件名相同不代表兼容，助手会按[组件清单](tools/VoiceRoute.ps1)核对内容并在本机缓存三个文件。
- 点击「开启自动连接」，再到「电话」选择麦克风和扬声器。用「设备测试」播放测试音或录制 5 秒再回放。测试不拨号，录音离开测试页即清除。
- 平时无需打开「高级设置」。听不到声音时可在这里查看音频诊断、调节对方音量或重建连接。详见[语音排查](docs/PROJECT.md#听不到声音时)。

![电话页，左侧拨号，右侧选择麦克风和扬声器](docs/images/phone.png)

> 启动或重建语音通道、更改网络配置及跨频段测速都可能短暂断网。电话、短信和流量可能计费。实机验证范围见[测试记录](docs/TESTING.md)。

## 从源码构建

在 Windows x64 的 PowerShell 7 中进入仓库根目录。第一条命令下载并校验固定版本的 LLVM-MinGW 和 WiX。第二条运行离线测试并生成 `build\native\DJI4G-Setup.msi`，不需要连接模块。

```powershell
.\native\toolchain.ps1
.\native\build.ps1
```

[项目介绍](docs/PROJECT.md) · [开发接手指南](docs/HANDOVER.md) · [参与贡献](CONTRIBUTING.md) · [安全与隐私](SECURITY.md) · [审计记录](docs/AUDIT.md)

本项目按作者指定署名为 **纯 AI（GPT6.3 Astra）实现**，自有代码采用 [MIT 许可](LICENSE)。这是独立社区项目，与 DJI、移远无隶属关系。外部工具、驱动及研究成果的来源和许可独立于本项目。
