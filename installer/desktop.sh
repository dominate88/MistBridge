#!/usr/bin/env bash
set -euo pipefail

# 在干净目录部署 Qt，避免把旧 DLL 或本机配置打进安装包。
work="$(mktemp -d build/installer.XXXXXX)"
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/packages/root/data" "$work/payload"
cp -R installer/config "$work/"
cp -R installer/packages/root/meta "$work/packages/root/"
if [[ "$MIST_IFW_TARGET" == windows ]]; then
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
else
    app="$work/payload/MistBridge.app"
    cp -R out/installer-bin/MistBridge.app "$app"
    macdeployqt "$app" -always-overwrite
    bash agent/build.sh "$app/Contents/MacOS/vpnagent" "$app/Contents/MacOS"
    codesign --deep --force --sign - "$app"
    codesign --verify --deep --strict "$app"
    mkdir -p "$work/packages/maintenance/data"
    cp -R installer/packages/maintenance/meta "$work/packages/maintenance/"
fi

# 从载荷目录归档，安装后主程序与维护工具位于同一级。
(
    cd "$work"
    (cd payload && archivegen ../packages/root/data/mistbridge.7z ./*)
    creator=(binarycreator --hybrid -c config/config.xml -p packages)
    if [[ "$MIST_IFW_TARGET" == windows ]]; then
        "${creator[@]}" MistBridge-windows-amd64.exe
        MSYS2_ARG_CONV_EXCL=/subsystem:windows editbin /subsystem:windows MistBridge-windows-amd64.exe
        mv MistBridge-windows-amd64.exe ../../out/
    else
        "${creator[@]}" --mt
        # 与发布版一致，维护工具和安装器均使用原生 arm64。
        lipo uninstall.app/Contents/MacOS/uninstall -thin arm64 -output uninstall.app/Contents/MacOS/uninstall
        codesign --deep --force --sign - uninstall.app
        archivegen packages/maintenance/data/uninstall.7z ./uninstall.app
        "${creator[@]}" MistBridge-installer
        exe=MistBridge-installer.app/Contents/MacOS/MistBridge-installer
        lipo "$exe" -thin arm64 -output "$exe"
        codesign --deep --force --sign - MistBridge-installer.app
        hdiutil create -ov -fs HFS+ -srcfolder MistBridge-installer.app -format UDZO ../../out/MistBridge-macOS-arm64.dmg
    fi
    # 标签发布时额外生成已安装客户端使用的本地更新仓库。
    if [[ "${GITHUB_REF_TYPE:-}" == tag ]]; then
        repogen -p packages repository
        tar -cf "../../out/MistBridge-ifw-$MIST_IFW_TARGET.tar" -C repository .
    fi
)
