# 开发接手指南

当前版本是 **2.6.0**，面向 Windows x64 和一代 QDC507。默认分支为 `main`，正式版本用 `v主版本.次版本.修订号` 标签定位。维护时从 [README](../README.md) 开始，涉及设备写入时先看[恢复规则](#本地数据与恢复)。

## 先跑离线验证

在 Windows x64、PowerShell 7 里进入仓库根目录。编译器和 WiX 安装在当前用户的开发工具目录。运行语音助手的兼容性测试还需要 Windows PowerShell 5.1。没有模块、SIM 卡、ADB 或 APK 也能运行这组测试。

仓库会保留 LF 换行。若要逐字节复核早于此设置的版本（含 `v2.6.0`），可以用 `git clone -c core.autocrlf=false --branch v2.6.0 https://github.com/hesc618/dji4g-desktop.git` 在新目录检出。这样 Windows 版 Git 不会改写随安装包分发的语音助手和许可文件。重新构建的 MSI 还会包含不同的时间和包标识，下载文件请用该版本的校验清单核对。

```powershell
.\native\toolchain.ps1
.\native\build.ps1
.\build\native\DesktopRegression.exe --popup-smoke
```

| 入口 | 覆盖范围 |
| --- | --- |
| `tests/VoiceRoute.Tests.ps1` | 用合成 APK 测试缓存、校验、状态解析和隐藏进程启动 |
| `native/check.cpp` | 参数、恢复记录、短信、通讯录、音频队列和静音阈值 |
| `tests/AudioSimulation.cpp` | 模拟通话、静音、播放、五秒录放和资源回收 |
| `tests/DesktopRegression.cpp` | 真实 Win32 控件配合模拟设备，覆盖菜单、快捷键、选择状态、迟到回调和循环切页 |

构建脚本自动跑前四项。最后一条命令另外检查四个 Windows 菜单的实际弹出与关闭。仅测试代码时可用 `-NoInstaller`。单独编译 `tests/UiFixture.cpp` 能用合成数据预览页面。它创建屏幕外窗口，以 WM_CLOSE 退出。不要把真实短信截图、录音或调试日志当测试样本。测试基线见[测试记录](TESTING.md)。

## 先看这几处

| 文件 | 职责 |
| --- | --- |
| `native/main.cpp`、`window.hpp`、`paint.hpp` | 窗口、控件编号、事件和绘制。程序使用单翻译单元 |
| `actions.hpp`、`monitor.hpp` | 任务提交、后台监听、来电与短信事件、完成回调 |
| `device_setup.hpp`、`guide_ui.hpp` | Windows 接口枚举、首次使用、管理口驱动配置和重新连接 |
| `device.hpp`、`model.hpp`、`radio.hpp` | WinUSB 访问、设备状态、掩码和小区锁指令 |
| `sms.hpp`、`sms_store.hpp`、`messages_ui.hpp` | PDU、长短信、存储区切换与多选删除 |
| `contacts.hpp`、`people_ui.hpp` | 通讯录、通话记录、DPAPI 和本地文件替换 |
| `voice.hpp`、`usb_audio.hpp`、`voice_ui.hpp` | 呼叫、WASAPI 独占流、WinMM 设备及共享回退、峰值和播放计数 |
| `voice_route.hpp`、`voice_route_ui.hpp` | 进程等待、事件合并、通话关联、超时和一次性恢复 |
| `tools/VoiceRoute.ps1` | 按需执行的语音助手，负责本地组件、已授权 ADB 和临时会话 |
| `native/setup.wxs`、`tools/StageRelease.ps1` | MSI 安装范围、升级标识、解包校验和发布附件准备 |
| `audio_test.hpp`、`audio_ui.hpp` | 手动设备检测和五秒录放测试 |
| `optimizer.hpp`、`benchmark.hpp`、`priority_ui.hpp` | 驻留判断、配置恢复、测速与优先级策略 |

主线程拥有界面与联系人数据，后台线程串行访问管理口。通过 Job 和窗口消息传递结果。开发新命令时，避免从 UI 线程再开一条 AT 连接。注意枚举区间对应分发逻辑，新增控件需同时核对创建时机、可见性和事件分派。无窗口的托盘模式下控件尚未创建。升级时先确认没有通话、测试、未保存的草稿或优先级恢复任务。

## 首次使用与换设备

- 使用引导在首次启动时显示，离开引导时记录 `GuideSeen`。默认短信只提醒，语音自动连接关闭。只有本机明确保存的 `AutoBridge` 和 `AutoBody` 偏好可以启用它们。已有缓存不会开启这些开关。
- 驱动配置只适用于项目介绍中列出的缺驱动状态。常规客户端保持普通用户权限，用户点击并确认后才运行系统的管理员确认流程。配置助手只接收本次连接的比对值，自行重新枚举和验证目标。不能把任意设备路径、驱动路径或通用脚本作为输入。
- 管理口状态依赖专用接口 GUID 的实际枚举。设备实例或插入时间发生变化时，清空旧显示、暂停优先级监测并丢弃旧窗口消息。不能用“相同型号”推断同一块模块。
- 连接工具和音频端点偏好在当前用户的 `PlatformToolsDir`、`MicEndpoint`、`SpeakerEndpoint` 项中。切换电脑应重新选择，不迁移用户注册表或授权密钥。

## 语音排查顺序

- 在「电话 → 高级设置 → 音频诊断」看状态。助手的 `Status` 只读状态。`Probe` 不写入模块，可能更新本机缓存。`Start` 会复用已有正常通道，`Renew` 会重建本工具的临时会话。二者和 `Stop` 实机测试前均需告知使用者可能短暂断网。
- 助手通过 `-Client` 返回状态码。0 表示已就绪，10 表示可启动，11 表示连接不可用，12 表示组件问题，13 表示占用或非本工具管理，14 表示启停异常，15 表示操作中，16 至 18 分别表示已缓存、已停止和取消，19 表示找不到 ADB，20 表示外部路由就绪。21 和 22 是客户端的超时和启动错误。23 表示选择的平台工具不完整、签名无法确认或路径未能保存。
- 应用启动、热插拔和唤醒会触发一次检测。通过 Windows 进程等待回调通知主线程。辅助进程退出后注销等待，关闭进程句柄。常驻时不轮询 ADB。
- 拨号和接听会并行准备语音桥。仅当设备报告语音通话已接通，通话代次和对端仍匹配时才打开电脑音频。自动重建后复查通话，保持原麦克风静音状态。挂断和对端变化会丢弃旧任务。
- 模块端首选独占 8 kHz、16 位单声道，先开采集再开播放。电脑端用 WinMM。独占打开失败回退共享模式。模块发送时钟独立于电脑麦克风，短缺时补零，队列最多 120 毫秒。驱动返回缓冲区只证明 Windows 播放流程有进展。
- 本机语音组件缓存在 `%LOCALAPPDATA%\DJI4G\VoiceRuntime\v1`，每次使用前校验。自动启动和下行倍数保存在桌面偏好项 `AutoBridge`、`VoiceGain`。用户不再需要缓存时先关闭自动启动，退出客户端，再移除该缓存目录。不要将 APK、缓存或模块日志加入仓库。

## 本地数据与恢复

- `%LOCALAPPDATA%\DJI4G\Contacts.dat` 保存联系人与通话记录，绑定当前 Windows 账户。备份后在同一账户恢复。卸载程序不会主动清理该文件。
- `Bands-*.txt` 保存首次读取的频段池。它可能是当时的手动配置，不能直接当作出厂设置。
- `SpeedTest.pending` 记录原制式、频段掩码和小区锁。新记录带有 `SURVEY` 或 `PRIORITY` 标记。前者仅允许恢复，后者在匹配时可继续监测。旧格式缺少标记，需同时核对设备、配置、频段范围和候选目标，仍需手动启用。换 USB 口可能影响识别。避免手工删除。备份和报告仅供本机使用。
- 优先级顺序存于当前用户注册表 `Software\DJI4G\Radio`，应用偏好存于 `Software\DJI4G\Desktop`。后台监测只在显式启用后运行。
- 若模块重启后电话无声，先确认语音助手状态，再按项目介绍重新加载。需要撤销 ADB 时，先退出客户端、切备用网络并结束通话。单独构建的 `build\native\CloseVoiceUsb.exe --close-adb-and-reboot` 仅接受已知 QDC507GLEFM21 固件及特定完整接口布局，会关闭调试接口、写入 USB 组合并重启模块。此操作会中断网络和模块语音桥。该工具未执行实机写入测试，请核对设备前提。

## 发布流程

1. **确认版本。** 同步 `native/app.rc`、`client.manifest`、`paint.hpp` 和 `setup.wxs`。为新版本生成新的 Product Id，保留 UpgradeCode、组件 GUID 和安装位置。MSI 比较前三段版本号，单改 EXE 的第四段不能用于常规升级。不要覆盖已发布标签和附件。安装包内的脚本、许可和声明是主程序的伴随文件。保留它们的 `CompanionFile="DJI4G"`，否则 Windows Installer 可能保留旧脚本。参见 [Microsoft 的伴随文件规则](https://learn.microsoft.com/en-us/windows/win32/msi/companion-files)。
2. **检查提交。** 核对 `origin/main..HEAD` 的每个提交、提交者信息及 `git ls-files`。执行 `git diff --cached --check` 和 `.\tools\Test-PublicTree.ps1 -History`。该脚本核查索引与本机可达提交，扫描 Git 元数据及图片附加块。仍需人工逐图和逐项检查 Release。私有研究材料、设备标识、个人路径、测试报告原件、密钥、缓存和日志都不进入 Git。对误入未发布历史的资料，应在推送前从相应提交移除。只在最后的文件版本里删掉仍会保留旧内容。
3. **从干净目录构建。** 用 `git archive` 解出拟发布提交，在解出的目录执行离线验证。WiX 的 ICE91 是按用户安装的预期提示。验证升级时先退出应用并保留原设置。源码相同也可能因为 PE 时间戳、MSI 包标识等产生不同的文件摘要。
4. **准备附件。** 在经核对的构建目录上运行下方脚本。脚本使用本机 WiX 解包，比较版本、产品标识、权限、文件清单以及程序、语音助手、MIT 许可、运行库声明和图标的内容。输出新的 `assets` 目录，仅含安装包和对应校验清单。它不会联网、启动模块或创建 Release。
5. **发布与复核。** 先确认目标仓库、分支和拟公开的内容，只推送审核过的提交和对应标签。创建正式版草稿，附上两个文件，逐项核对摘要和版本说明后发布。重新下载附件并与本地文件逐字节比较，确认标签与发布提交一致。独立维护工具可改变 USB 配置，不随常规版发布。

```powershell
$release = .\tools\StageRelease.ps1
Get-ChildItem -LiteralPath $release.Assets
Get-Content -LiteralPath (Join-Path $release.Assets 'SHA256SUMS.txt')
```

`StageRelease.ps1` 默认检查 `build\native`，可用 `-BuildDirectory` 指向指定构建目录。请只从输出的 `assets` 取附件，不能上传整个构建目录。解包产生的 WiX 文件可能含本机路径，留在本机。

## 下一步建议

- 优先在另一台全新 Windows x64 电脑验证首次配置、取消权限请求、安装后重连和手动恢复。现有工作机不适合靠卸载驱动模拟首次安装。
- 在用户同意的前提下补测呼出、连续来电、接听后切换设备及多块同名声卡。来电双向有声已有一次实机确认。只记录听感、峰值和帧数。
- 准备专用测试短信验证 ME、SM、长短信和删除中途断开。不要动用户真实收件箱。
- 延长后台观察，核对电脑休眠唤醒、模块断电重连和不同固件下的多目标回退。需要写配置或中断连接时，先告知用户并准备备用网络。
