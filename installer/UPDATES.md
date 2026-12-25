# MistBridge 应用内更新

客户端启动约 3 秒后检查公开仓库 `dominate88/MistBridge` 的最新正式 Release，也可以点击窗口右下角或托盘菜单中的「检查更新」。旧版 macOS 客户端首次切换到原生安装方式时，请先退出客户端，手动下载 DMG 并双击 `MistBridge.pkg`。安装器将应用放入 `/Applications`，保留旧版用户目录，并重新注册 VPN 服务。安装后从「应用程序」启动。

## 发布

1. 推送高于上一正式版的三段数字标签，例如 `v1.0.1`。等待 **Build MistBridge** 创建草稿，检查 DMG、Windows EXE 和 Linux tar.gz。
2. 如需签名，在发布前用相同标签运行 **Release**。macOS 的 P12 需包含 Developer ID Application 和 Developer ID Installer 两种证书及私钥，并配置公证凭据。该流程的桌面附件名带版本标签。
3. 新版 macOS 客户端可识别 `MistBridge-macOS-arm64.dmg` 和 `MistBridge-<标签>-macOS-arm64.dmg`。旧版 IFW 客户端无法使用 DMG 更新。

## 更新行为

仅提示比当前版本高且匹配当前构建的正式版。下载通过 HTTPS，按 GitHub Release 附件的大小和 SHA-256 摘要校验，不做独立发布者签名验证。仓库发布权限也就是分发更新的权限。下载阶段可以取消，确认安装会退出客户端并断开 VPN。

macOS 原生安装版校验后打开 DMG，双击其中的 PKG，按系统提示授权。

便携版由独立脚本替换应用文件并重启，首次启动时，若 MistBridge 配置目录不存在，会将含有 `config.json` 的旧配置目录改名并保留本地密码文件。Windows 和 Linux 的系统凭据服务名已更换，需重新输入一次密码。正在使用的独立 vpnagent 服务可能需要手动重启。Windows 需要系统 tar.exe 和 Windows PowerShell，Linux 和 macOS 需要 /usr/bin/tar。IFW 安装版需要独立的更新仓库，交给 Qt MaintenanceTool 从已下载的本地仓库更新，按向导确认权限，完成后重启。服务安装和移除沿用原组件脚本。

## 发布前验证

用前一版和新版本分别验证便携版及安装版。检查取消下载、网络中断、摘要不符时旧版仍能运行。确认升级后版本号、保存的网关和 VPN 连接正常，再次检查时应显示已是最新版。
