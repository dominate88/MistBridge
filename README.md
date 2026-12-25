## GitHub Actions 三平台构建

将 [构建工作流](.github/workflows/build.yml)、`build.py`、`agent/` 和客户端源码及资源提交到默认分支后，在 **Actions → Build MistBridge → Run workflow** 选择分支并运行。三个任务并行执行，可在运行页面的 **Artifacts** 分别下载成功的构建。

macOS 和 Windows 默认生成带安装向导的安装包。下载后按提示授权安装 VPN 服务。

| 产物 | 使用方式 |
| --- | --- |
| `MistBridge-macOS-arm64.dmg` | Apple Silicon Mac 打开磁盘映像，双击 `MistBridge.pkg`，按系统安装向导授权，安装完成后从「应用程序」启动 |
| `MistBridge-windows-amd64.exe` | Windows x64 双击运行安装向导，安装后从开始菜单或桌面启动 |
| `MistBridge-linux-x64.tar` | 解开 tar 后运行 `opt/mistbridge/bin/MistBridge` |

桌面安装包包含 Qt 运行库、`vpnagent` 和 `sslcon`，Windows 还包含卸载工具和 `wintun.dll`。默认构建未使用发行证书，系统可能提示未知发布者。Linux 需自行提供兼容的 Qt 6 运行库（包括 WebSockets、DBus）和 libsecret。参见[应用内更新说明](installer/UPDATES.md)。

## 本机构建

安装 Python 3、Qt 6（含 WebSockets）和平台编译工具，执行 `git submodule update --init --recursive`。可用环境变量 `QMAKE` 指定 qmake 的绝对路径。

macOS 和 Windows 打包还需 Git、Bash、Go 1.26.2 或更高版本。仅 Windows 需要 Qt Installer Framework 4.11。将 IFW 的 `bin` 加入 PATH，或将工具放在 `build/ifw/bin`。首次构建需下载固定版本的 sslcon 源码和 Go 依赖。

- macOS 在项目根目录运行 `python3 build.py`，使用系统自带的 `pkgbuild` 和 `hdiutil`。
- Windows 使用 MSVC 版 Qt 和 Git Bash，在 VS 2022 x64 Native Tools 命令行执行 `python build.py`。

安装包输出到 `out/`。开发时可加 `--client-only` 仅生成 `out/bin/` 下的客户端。Linux 仍按原路径编译。

![img](images/img.png)

## 许可证

仓库原有的 [Apache 2.0 许可证](LICENSE) 保持不变。导入的 [上游客户端](https://github.com/tlslink/anylink-client) 源码随附 [GPLv3 许可证](LICENSE.GPL-3.0)，此次导入保留原有许可声明。第三方依赖的许可证见各子模块。


Mac OS 运行程序被毁 执行下面命令
xattr -d com.apple.quarantine "App路径"

![img.png](img.png)