# 参考与致谢

感谢以下作者和维护者分享一代 4G 模块的实测记录、代码和工具。特别感谢把通话接通后仍然无声、换设备后选错麦克风等问题记录下来的开发者，以及用真实来电验证双向声音的用户。

这里把软件运行时会用到的文件、开发时参考的资料和其他平台的作品分开列出。仓库链接中的账号是项目维护者或组织的公开署名，感谢各项目的所有贡献者。

## 可选通话组件

新安装默认不下载。点击「一键启用通话」后，程序先检查本机文件，只为缺少的部分连接下面两个 GitHub 项目。版本与校验值写在 [VoiceRoute.ps1](../tools/VoiceRoute.ps1) 中。

| 来源与作者 | 具体用途 |
| --- | --- |
| [moluncn / MaVo](https://github.com/moluncn/mavo) 和 MaVo contributors | [固定版本的语音文件](https://github.com/moluncn/mavo/tree/0443dfdaf8aec086fd76ba2ee9152fd908114524/Resources/ModuleVoice) 提供 QDC507 的两个临时内核模块和 [PCM 桥接程序](https://github.com/moluncn/mavo/blob/0443dfdaf8aec086fd76ba2ee9152fd908114524/module/mavo_pcm_bridge.c)。三个二进制与早期兼容 APK 中的文件逐一比对过 |
| [the-modem-distro / quectel_eg25_kernel](https://github.com/the-modem-distro/quectel_eg25_kernel/tree/82ed00908b3e8efc3ff0de27d2b5a7c0524ecd7f) | MaVo 在[第三方声明](https://github.com/moluncn/mavo/blob/0443dfdaf8aec086fd76ba2ee9152fd908114524/THIRD_PARTY_NOTICES.md)中列出的内核来源。感谢相关驱动和内核维护者 |
| [Genymobile / scrcpy](https://github.com/Genymobile/scrcpy) 和 scrcpy 贡献者 | [Windows x64 版 v5.2](https://github.com/Genymobile/scrcpy/releases/tag/v5.2) 提供可核对的 ADB 工具。仅取三个连接文件和压缩包内的许可文本，不安装或运行投屏程序。见[上游构建说明](https://github.com/Genymobile/scrcpy/blob/v5.2/doc/build.md) |
| [Android 开源项目](https://android.googlesource.com/platform/packages/modules/adb/) 与 Google | [Android Debug Bridge](https://developer.android.com/tools/adb) 负责与本机已获授权的模块建立连接。电脑上已有可用的[官方平台工具](https://developer.android.com/tools/releases/platform-tools)时可直接使用 |

MaVo 的[项目许可](https://github.com/moluncn/mavo/blob/0443dfdaf8aec086fd76ba2ee9152fd908114524/LICENSE)和[模块许可](https://github.com/moluncn/mavo/blob/0443dfdaf8aec086fd76ba2ee9152fd908114524/Resources/ModuleVoice/COPYING-GPL-2.0)适用范围不同。上游将两个内核模块列为 GPL-2.0。程序会一并保留 MaVo 许可、第三方声明、模块许可和构建报告。各组件按其各自条款使用，本项目的 MIT 许可仅覆盖自有内容。

## 开发时参考的项目

| 作者与仓库 | 对本项目的帮助 |
| --- | --- |
| [kenneth-mid / CellBridge-for-b](https://github.com/kenneth-mid/CellBridge-for-b) | 每次通话重建语音会话、音频流启动顺序和静音问题的排查思路 |
| [SheldonJoO / DJiPhone-Kit](https://github.com/SheldonJoO/DJiPhone-Kit) | 参考其[语音会话检查](https://github.com/SheldonJoO/DJiPhone-Kit/blob/main/voice_runtime.py)，区分通话已接通、采集和播放是否真的运行 |
| [zhu-hailin / dji4g-gen1-panel](https://github.com/zhu-hailin/dji4g-gen1-panel) | Windows 设备归组、网卡和管理口分开判断，以及不同 USB 布局的诊断样例 |
| [zhuxianghu（阿短星人）/ DJI4GToolbox](https://github.com/zhuxianghu/DJI4GToolbox) | 对照 APN、PDP 上下文与网络模式的操作界面 |
| [Godles-lab / CardDock](https://github.com/Godles-lab/usb-modem-sms) | 对照 Android 端 USB 接口、短信和电话的交互 |
| [ZenGeekLabs / DJOneHub](https://github.com/ZenGeekLabs/DJOneHub) 与 [cr-zhichen / DJOneHubNative](https://github.com/cr-zhichen/DJOneHubNative) | 模块管理界面、USB 状态、语音组件按需准备和音频设备选择 |
| [ppqing / dji-4g-notes](https://github.com/ppqing/dji-4g-notes) 与 [CdricZhang / dji-cellular-as-modem](https://github.com/CdricZhang/dji-cellular-as-modem) | 一代模块在电脑上供网的背景与接口差异 |
| [simonire / DJWebCfg](https://github.com/simonire/DJWebCfg) 与 [ywang3129-cell / ctexcel-sms-dji](https://github.com/ywang3129-cell/ctexcel-sms-dji) | 串口识别、网络状态与短信管理方式 |

也感谢 **DJI4G-TOOL** 的作者。早期测试使用了本机提供的兼容 APK，它的致谢页帮助定位了上述语音项目。尚未核实该 APK 作者的公开账号，故仅以应用名称致谢。仓库和安装包均不包含该 APK。

## 其他平台与延伸阅读

- [kenneth-mid / CellDock-for-b](https://github.com/kenneth-mid/CellDock-for-b)、[celldock / celldock-for-mac](https://github.com/celldock/celldock-for-mac) 和 [437609368 / dji-4g-connect](https://github.com/437609368/dji-4g-connect) 展示了 macOS 上的网络、短信与电话体验。
- [SheldonJoO / DontMove Kit](https://github.com/SheldonJoO/dontmove-kit) 展示了把蜂窝语音交给其他终端的网关方案。
- [maomomo-eth / dji-4g-dongle](https://github.com/maomomo-eth/dji-4g-dongle) 和 [MengMengCode / VoCat](https://github.com/MengMengCode/VoCat) 提供 Linux 网络与蜂窝设备管理方面的延伸资料。

这些项目覆盖的固件和 USB 模式各有差异。Windows 客户端不执行其他项目的设备改写脚本。

## 构建工具与系统接口

感谢 [mstorsjo / LLVM-MinGW](https://github.com/mstorsjo/llvm-mingw)、LLVM 和 MinGW-w64 社区提供编译工具与运行库，感谢 [WiX Toolset](https://github.com/wixtoolset/wix3) 提供 Windows 安装包制作工具。安装目录中的 `ThirdPartyNotices.txt` 保留所用工具链的运行库声明。

设备和音频开发参考 Microsoft 的 [WinUSB 安装文档](https://learn.microsoft.com/en-us/windows-hardware/drivers/usbcon/winusb-installation)和 [WASAPI 音频流说明](https://learn.microsoft.com/en-us/windows/win32/api/audioclient/nf-audioclient-iaudioclient-initialize)。

长短信的 8 位、16 位引用号和分片序号参考 [3GPP TS 23.040 的用户数据头定义](https://www.etsi.org/deliver/etsi_ts/123000_123099/123040/04.02.00_60/ts_123040v040200p.pdf#page=70)。合并等待时间和去重时限由本应用设置。

共享通路参考 Microsoft 的[格式转换标志](https://learn.microsoft.com/en-us/windows/win32/coreaudio/audclnt-streamflags-xxx-constants)、[采集数据包](https://learn.microsoft.com/en-us/windows/win32/api/audioclient/nf-audioclient-iaudiocaptureclient-getnextpacketsize)和[播放缓冲区余量](https://learn.microsoft.com/en-us/windows/win32/api/audioclient/nf-audioclient-iaudioclient-getcurrentpadding)。临时音频路由的研究参考移远的[通用 UAC 说明](https://forums.quectel.com/uploads/short-url/79VE3yUZiWsTQ5SQ3GnmxyH3mnW.pdf#page=10)。该资料适用的型号与本模块不同，不能作为 QDC507 已支持此功能的证据。

[返回项目首页](../README.md) · [通话与设备前提](PROJECT.md) · [开发接手指南](HANDOVER.md)
