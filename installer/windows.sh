#!/usr/bin/env bash
set -euo pipefail

# 在干净目录部署 Qt，避免把旧 DLL 或本机配置打进安装包。
work="$(mktemp -d build/installer.XXXXXX)"
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/packages/root/data" "$work/payload"
cp -R installer/config "$work/"
cp -R installer/packages/root/meta "$work/packages/root/"
payload="$work/payload"
cp out/installer-bin/MistBridge.exe "$payload/"
windeployqt --release --no-translations --compiler-runtime "$payload/MistBridge.exe"
# 避免打入仅支持新版 Windows 的 ICU 转发库。
rm -f "$payload/icuuc.dll"
# 部分 Qt 版本只复制运行库 DLL，安装脚本还需要 VS 提供的运行库安装程序。
if [[ ! -f "$payload/vc_redist.x64.exe" ]]; then
    cp "$(cygpath -u "$VCToolsRedistDir")/vc_redist.x64.exe" "$payload/"
fi
bash agent/build.sh "$payload/vpnagent.exe" "$payload"

# 从载荷目录归档，安装后主程序与维护工具位于同一级。
(
    cd "$work"
    (cd payload && archivegen ../packages/root/data/mistbridge.7z ./*)
    creator=(binarycreator --hybrid -c config/config.xml -p packages)
    "${creator[@]}" MistBridge-windows-amd64.exe
    MSYS2_ARG_CONV_EXCL=/subsystem:windows editbin /subsystem:windows MistBridge-windows-amd64.exe
    mv MistBridge-windows-amd64.exe ../../out/
)
