## GitHub Actions 三平台构建

将 [构建工作流](.github/workflows/build.yml)、`build.py`、`agent/` 和客户端源码及资源提交到默认分支后，在 **Actions → Build MistBridge → Run workflow** 选择分支并运行。三个任务并行执行，可在运行页面的 **Artifacts** 分别下载成功的构建。

| 产物 | 客户端入口 |
| --- | --- |
| MistBridge-macos-arm64 | 解开 tar.gz 后打开 `MistBridge.app` |
| MistBridge-windows-x64 | `MistBridge.exe` |
| MistBridge-linux-x64 | 解开 tar.gz 后运行 `opt/anylink/bin/MistBridge` |

每份产物包含客户端和 `vpnagent`。macOS 和 Windows 随附 Qt 运行库，Linux 需自行提供兼容的 Qt 6 运行库（包括 WebSockets、DBus）和 libsecret。构建不包含独立的 `sslcon`、Windows 的 `wintun.dll` 或服务安装步骤。需要完整安装包时使用原有的 Release 流程。

## 本机编译客户端

安装 Python 3、Qt 6（含 WebSockets）和平台编译工具，执行 `git submodule update --init --recursive`，再运行 `python3 build.py`。可用环境变量 `QMAKE` 指定 qmake 的绝对路径。Windows 使用 MSVC 版 Qt，在 VS 2022 x64 Native Tools 命令行执行 `python build.py`。

macOS 首次检出子模块后，在编译前执行一次 `git -C 3rdparty/SingleApplication apply ../SingleApplication-macos.patch`，以便程序异常退出后能重新启动。编译完成后执行 `open out/bin/MistBridge.app`。

![img](images/img.png)

## 许可证

仓库原有的 [Apache 2.0 许可证](LICENSE) 保持不变。导入的 AnyLink 客户端源码随附 [GPLv3 许可证](LICENSE.GPL-3.0)，此次导入保留原有许可声明。第三方依赖的许可证见各子模块。


Mac OS 运行程序被毁 执行下面命令
xattr -d com.apple.quarantine "App路径"
