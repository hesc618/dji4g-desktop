# DJI 4G Desktop

用 Windows 电脑管理 **DJI 一代 4G 模块（QDC507）**。模块供网时就能查看信号和 SIM 状态、收发短信。通话功能按需启用，关闭窗口后应用留在系统托盘。

**[下载 Windows x64 安装包](https://github.com/hesc618/dji4g-desktop/releases/latest/download/DJI4G-Setup.msi)**　·　[校验文件](https://github.com/hesc618/dji4g-desktop/releases/latest/download/SHA256SUMS.txt)　·　[版本说明](https://github.com/hesc618/dji4g-desktop/releases/latest)　·　[更新记录](CHANGELOG.md)

**[2.9.0](https://github.com/hesc618/dji4g-desktop/releases/tag/v2.9.0)** 支持在托盘接听电话。来电时响铃、弹出小窗，接通后开始计时，挂断就收起。长短信会合并到同一行。

![设备概览，展示模块状态、实时网速及四项信号指标](docs/images/overview.png)

> 所有截图均由客户端使用模拟数据绘制。图中的地址、信号和速度只用于展示界面。

## 第一次使用

1. **安装。** 下载 `DJI4G-Setup.msi`，双击安装到当前 Windows 账户。升级前请先结束通话和测速、保存草稿，右键托盘图标选择「退出」。安装包未签名，可用 `Get-FileHash .\DJI4G-Setup.msi -Algorithm SHA256` 与校验文件核对。
2. **连接。** 用能传输数据的 USB 线接好一台模块，从开始菜单打开「DJI 4G」。如果提示「配置这台电脑」，先准备备用网络，点击后按 Windows 提示确认。此步骤只为匹配的空闲管理口安装系统自带驱动，可能短暂重连。
3. **开始使用。** 看到「已连接」就可以进入设备概览。只看网络或收发短信，无需准备通话组件。之后可从「设备概览 → 使用引导」回来。

![首次使用引导，连接模块后可以跳过两个通话步骤](docs/images/guide.png)

如果电脑能上网，但应用读不到数据，请检查是否有其他软件占用了管理口。**保留 RNDIS 网卡和 USB 复合设备的原驱动。** 本项目仅在特定的一代接口布局上验证过，详见[设备前提](docs/PROJECT.md#设备前提)。

## 日常操作

| 需求 | 操作 |
| --- | --- |
| 收取短信 | 默认只提醒。在「诊断与恢复」可开启自动收取正文。消息可能出现在锁屏上，读取正文可能改变未读状态 |
| 长短信 | 开启自动收取后，同一条长短信合并显示、提醒一次。缺段 10 秒后先提醒，迟到的分段补回原消息。只提醒模式下仅合并短时间内的来信提示 |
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

| 来电时 | 接通后 |
| --- | --- |
| ![浅色悬浮窗，显示示例联系人、模拟号码、圆形接听和挂断按钮](docs/images/call.png) | ![深色悬浮窗，显示示例联系人、号码、通话时长和挂断按钮](docs/images/connected.png) |

保持「诊断与恢复」中的短信和来电监听开启。来电时，点**绿色听筒**接听，点**红色听筒**拒接或挂断。窗口跟随 Windows 的浅色或深色主题，拖动文字区就能移动。只想静音时，在「电话 → 高级设置」关闭「来电铃声」，悬浮窗仍会显示。

### 首次启用语音

**默认不下载通话组件。** 安装、打开电话页、接收来电提醒和本机录放测试都不会触发下载。首次需要电脑通话音频时，点「使用引导」或「电话」里的 **一键启用通话** 即可。

1. 准备支持通话的 SIM 卡和运营商服务。模块需有 USB 声卡，以及已在这台电脑上授权的 ADB 接口。启用音频前建议先备好其他网络，启动语音可能短暂断网。
2. 点击后，助手先用本机已有的工具、缓存或兼容 APK。缺少文件时才从 [scrcpy 的 Windows 发布包](https://github.com/Genymobile/scrcpy/releases/tag/v5.2)和 [MaVo 固定版本](https://github.com/moluncn/mavo/tree/0443dfdaf8aec086fd76ba2ee9152fd908114524/Resources/ModuleVoice)下载，全部缺少时约 13.1 MiB。可以取消或重试。校验通过并确认模块授权后才开启自动连接。
3. 看到「已就绪」后选择麦克风和扬声器，用「设备测试」播放测试音或录制 5 秒再回放。测试不拨号，录音离开测试页即清除。

**想检查直连是否正常？** 打开「电话 → 设备测试 → 测试 USB 通路」。约 6 秒就能检查三种传输方式。待机时出现「双向有帧、下行静音」很常见，通话时仍需双方确认能听见。

**接通后没声音？** 先看「电话」右上角是否显示「已就绪」，再到「高级设置 → 音频诊断」查看状态。通话使用语音桥，程序自动选择 USB 传输方式。[同一台设备的来电对照](docs/TESTING.md#同一台电脑的两次来电)中，停桥后仍有数据帧，但双方听不到声音。

无法访问 GitHub 时，可在「使用引导 → 手动配置」选择已有的官方 `adb.exe` 和兼容 APK。仅安装 ADB 不会获得设备授权。详见[通话方案和排查](docs/PROJECT.md#电话与语音)。

![电话页，左侧拨号，右侧选择麦克风和扬声器](docs/images/phone.png)

> 启动或重建语音通道、更改网络配置及跨频段测速都可能短暂断网。电话、短信和流量可能计费。实机验证范围见[测试记录](docs/TESTING.md)。

## 从源码构建

在 Windows x64 的 PowerShell 7 中进入仓库根目录。第一条命令下载并校验固定版本的 LLVM-MinGW 和 WiX。第二条运行离线测试并生成 `build\native\DJI4G-Setup.msi`，不需要连接模块。

```powershell
.\native\toolchain.ps1
.\native\build.ps1
```

[项目介绍](docs/PROJECT.md) · [开发接手指南](docs/HANDOVER.md) · [参与贡献](CONTRIBUTING.md) · [安全与隐私](SECURITY.md) · [审计记录](docs/AUDIT.md)

## 参考与致谢

感谢 [moluncn / MaVo](https://github.com/moluncn/mavo) 提供模块端语音组件，感谢 [Genymobile / scrcpy](https://github.com/Genymobile/scrcpy) 和 Android 团队提供 Windows 连接工具。感谢 [kenneth-mid / CellBridge](https://github.com/kenneth-mid/CellBridge-for-b)、[SheldonJoO / DJiPhone Kit](https://github.com/SheldonJoO/DJiPhone-Kit) 分享音频路由和通话检查经验，也感谢 DJI4G-TOOL 作者提供的项目线索。

[完整作者、参考仓库及许可说明](docs/ACKNOWLEDGMENTS.md) · 在「偏好设置 → 参考与致谢 → 完整来源与许可」也能离线查看。

本项目按作者指定署名为 **纯 AI（GPT6.3 Astra）实现**，自有代码采用 [MIT 许可](LICENSE)。这是独立社区项目，与 DJI、移远无隶属关系。外部工具、驱动及研究成果的来源和许可独立于本项目。
