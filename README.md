# MistBridge

MistBridge 是面向 AnyLink 网关的跨平台 VPN 客户端，包含桌面客户端和 `vpnagent` 后台组件，支持 Windows、macOS 和 Linux，并提供 OTP 登录、分流隧道及连接状态查看等功能。

## 使用的第三方技术

- [Qt 6](https://www.qt.io/)：桌面界面及网络通信，使用 Core、Gui、Network、WebSockets 和 Widgets 模块。
- [SingleApplication](https://github.com/itay-grudev/SingleApplication)：实现应用单实例运行。
- [QtKeychain](https://github.com/frankosterfeld/qtkeychain)：在 Windows 和 Linux 上接入系统凭据存储；macOS 使用项目内的本地凭据实现。
- [sslcon](https://github.com/tlslink/sslcon) 与 Go：构建 `vpnagent` 后台组件，项目在其基础上实现分流隧道相关功能。
- [AnyLink Client](https://github.com/tlslink/anylink-client)：项目包含并基于其上游客户端代码，相关许可见下文。

## GitHub Actions 三平台构建

将 [构建工作流](.github/workflows/build.yml)、`build.py`、`agent/` 和客户端源码及资源提交到默认分支后，在 **Actions → Build MistBridge → Run workflow** 选择分支并运行。三个任务并行执行，可在运行页面的 **Artifacts** 分别下载成功的构建。

构建产物以未压缩的 tar 上传，不再套用额外压缩。标签发布时仍会按旧客户端更新格式生成 gzip 包。

| 产物 | 客户端入口 |
| --- | --- |
| MistBridge-macos-arm64 | 解开 tar 后打开 `MistBridge.app` |
| MistBridge-windows-x64 | 解开 tar 后运行 `bin/MistBridge.exe` |
| MistBridge-linux-x64 | 解开 tar 后运行 `opt/mistbridge/bin/MistBridge` |

每份产物包含客户端和 `vpnagent`。macOS 和 Windows 随附 Qt 运行库，Linux 需自行提供兼容的 Qt 6 运行库（包括 WebSockets、DBus）和 libsecret。构建不包含独立的 `sslcon`、Windows 的 `wintun.dll` 或服务安装步骤。需要完整安装包时使用原有的 Release 流程。

## 本机编译客户端

安装 Python 3、Qt 6（含 WebSockets）和平台编译工具，执行 `git submodule update --init --recursive`，再运行 `python3 build.py`。可用环境变量 `QMAKE` 指定 qmake 的绝对路径。Windows 使用 MSVC 版 Qt，在 VS 2022 x64 Native Tools 命令行执行 `python build.py`。

macOS 构建时，qmake 会自动将异常退出恢复补丁应用到构建目录中的源码副本，无需修改 SingleApplication 子模块。编译完成后执行 `open out/bin/MistBridge.app`。

![img](images/img.png)

## 许可证

仓库原有的 [Apache 2.0 许可证](LICENSE) 保持不变。导入的 [上游客户端](https://github.com/tlslink/anylink-client) 源码随附 [GPLv3 许可证](LICENSE.GPL-3.0)，此次导入保留原有许可声明。第三方依赖的许可证见各子模块。


Mac OS 运行程序被毁 执行下面命令
xattr -d com.apple.quarantine "App路径"
