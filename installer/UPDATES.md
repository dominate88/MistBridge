# MistBridge 应用内更新

客户端启动约 3 秒后检查公开仓库 `dominate88/MistBridge` 的最新正式 Release，也可以点击窗口右下角或托盘菜单中的「检查更新」。首次切换需要先安装或解压一次包含更新器的版本。便携版放在可写目录中，macOS 需要能写入应用所在的文件夹。

## 发布

1. 将代码合并到默认分支，推送高于上一正式版的三段数字标签，例如 `v1.0.1` 或 `1.0.1`。不要给同一个版本同时打两种标签。
2. 等待 **Build MistBridge** 完成。流水线用标签同步版本，创建 Release 草稿并上传 macOS、Windows 安装包、对应的 IFW 仓库和三个平台的便携更新包。分支构建只生成安装包和 Linux tar，不发布更新。
3. 如需额外发布 Linux 安装版或使用 Apple 证书签名，在草稿创建后用同一个标签运行 **Release** 工作流，例如 `gh workflow run release.yml --ref v1.0.1`。该流程会替换同名的桌面安装包和更新仓库。无 Apple 证书时 macOS 可能阻止首次打开未经公证的安装包。
4. 检查 GitHub 草稿中的文件、版本号和更新说明，再发布为最新正式版。不要改附件名。若相同标签已发布，重新运行工作流将替换同名附件，客户端不会重复安装同版本。

| 来源 | 更新附件 |
| --- | --- |
| Build MistBridge | `MistBridge-{macos-arm64,windows-x64,linux-x64}.tar.gz` |
| Build MistBridge | `MistBridge-ifw-{macos-arm64,windows}.tar.gz` |
| Release | `MistBridge-ifw-{macos-arm64,windows,linux,linux-latest,linux-arm64}.tar.gz` |

旧版 Windows 和 Linux 便携客户端会检查更新包中的程序名和目录。首次切换程序名或 Linux 的 `opt/mistbridge` 目录时，请手动解压新版到新目录并从新程序启动。

## 更新行为

仅提示比当前版本高且匹配当前构建的正式版。下载通过 HTTPS，按 GitHub Release 附件的大小和 SHA-256 摘要校验，不做独立发布者签名验证。仓库发布权限也就是分发更新的权限。下载阶段可以取消，确认安装会退出客户端并断开 VPN。

便携版由独立脚本替换应用文件并重启，首次启动时，若 MistBridge 配置目录不存在，会将含有 `config.json` 的旧配置目录改名并保留本地密码文件。Windows 和 Linux 的系统凭据服务名已更换，需重新输入一次密码。正在使用的独立 vpnagent 服务可能需要手动重启。Windows 需要系统 tar.exe 和 Windows PowerShell，Linux 和 macOS 需要 /usr/bin/tar。安装版交给 Qt MaintenanceTool 从已下载的本地仓库更新，按向导确认权限，完成后重启。服务安装和移除沿用原组件脚本。

## 发布前验证

用前一版和新版本分别验证便携版及安装版。检查取消下载、网络中断、摘要不符时旧版仍能运行。确认升级后版本号、保存的网关和 VPN 连接正常，再次检查时应显示已是最新版。
