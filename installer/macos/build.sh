#!/usr/bin/env bash
set -euo pipefail

# 只在暂存副本中部署依赖，保证本地构建和发布使用相同的应用布局。
work="$(mktemp -d build/macos.XXXXXX)"
trap 'rm -rf "$work"' EXIT
mkdir "$work/root" "$work/image"
app="$work/root/MistBridge.app"
cp -R out/installer-bin/MistBridge.app "$app"
macdeployqt "$app" -always-overwrite
bash agent/build.sh "$app/Contents/MacOS/vpnagent" "$app/Contents/MacOS"
signature=(--sign -)
options=(--identifier pro.mistbridge.pkg)
if [[ "${SIGN_MAC:-}" == yes ]]; then
    # 应用签名和安装包签名需要不同类型的 Developer ID 证书。
    identity=$(security find-identity -v -p codesigning | awk -F'"' '/Developer ID Application:/ {print $2; exit}')
    installer=$(security find-identity -v | awk -F'"' '/Developer ID Installer:/ {print $2; exit}')
    [[ -n "$identity" && -n "$installer" ]] || { echo "缺少 Developer ID Application 或 Installer 证书" >&2; exit 1; }
    signature=(--options runtime --timestamp --sign "$identity")
    options+=(--sign "$installer" --timestamp)
fi
codesign --deep --force "${signature[@]}" "$app"
codesign --verify --deep --strict "$app"

# 禁止系统跟随旧版或开发目录里的同名应用，升级时整体替换应用包。
version=$(awk '/^VERSION = / { print $3 }' mistbridge.pro)
pkg="$work/image/MistBridge.pkg"
pkgbuild --root "$work/root" --install-location /Applications \
    --component-plist installer/macos/components.plist --scripts installer/macos/scripts \
    --version "$version" "${options[@]}" "$pkg"
if [[ "${SIGN_MAC:-}" == yes ]]; then
    xcrun notarytool submit "$pkg" --apple-id "$APPLE_ID" --team-id "$TEAM_ID" --password "$APP_PASSWORD" --wait
    xcrun stapler staple "$pkg"
fi
hdiutil create -ov -fs HFS+ -volname MistBridge -srcfolder "$work/image" -format UDZO out/MistBridge-macOS-arm64.dmg
