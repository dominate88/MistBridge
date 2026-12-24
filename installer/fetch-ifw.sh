#!/usr/bin/env bash
set -eo pipefail
# Qt 会更新归档文件名，按当前平台的 4.11 元数据解析完整下载地址。
case "$MIST_IFW_TARGET" in
  linux-arm64) host=linux_arm64 ;;
  linux*) host=linux_x64 ;;
  windows) host=windows_x86 ;;
  macos-arm64) host=mac_x64 ;;
esac
base="https://download.qt.io/online/qtsdkrepository/$host/ifw/tools_ifw_411"
curl -fsSL --retry 3 "$base/Updates.xml" -o ifw.xml
archive=$(python3 - <<'PYTHON'
import xml.etree.ElementTree as ET
package = ET.parse("ifw.xml").find("./PackageUpdate[Name='qt.tools.ifw.411']")
print(package.findtext("Version") + package.findtext("DownloadableArchives").split(",")[0].strip())
PYTHON
)
curl -fsSL --retry 3 "$base/qt.tools.ifw.411/$archive" -o ifw.7z
# macOS 镜像可能只提供新版 7zz，缺少时再安装。
if [[ "$RUNNER_OS" == macOS ]] && ! command -v 7z >/dev/null; then
  command -v 7zz >/dev/null || brew install sevenzip
  7zz x -y ifw.7z
else
  7z x -y ifw.7z
fi
