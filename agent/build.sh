#!/usr/bin/env bash
set -euo pipefail

# 使用固定版本的 sslcon，在临时副本中打补丁，保留原始依赖和运行中的服务。
root="$(cd "$(dirname "$0")" && pwd)"
revision=a2f4692ad69d57ba4b2174755b663e5201cd0747
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
if [[ -n "${SSLCON_SOURCE:-}" ]]; then
    git -C "$SSLCON_SOURCE" archive "$revision" | tar -x -C "$work"
else
    git -C "$work" init -q
    git -C "$work" fetch --depth=1 https://github.com/tlslink/sslcon.git "$revision"
    git -C "$work" checkout -q --detach FETCH_HEAD
fi
output="$PWD/${1:-vpnagent}"
# 安装版同时携带同一版本的命令行工具和 Windows 驱动。
tools_dir="$PWD/${2:-}"
cd "$work"
git apply "$root/sslcon.patch"
cp "$root"/split*.go session/
cp "$root"/routes_darwin_test.go utils/vpnc/
go test ./session ./utils/vpnc
go build -trimpath -ldflags="-s -w" -o "$output" vpnagent.go

if [[ -n "${2:-}" ]]; then
    if [[ "$(go env GOOS)" == windows ]]; then
        cp wintun/amd64/wintun.dll "$tools_dir/"
        go build -trimpath -ldflags="-s -w" -o "$tools_dir/sslcon.exe" sslcon.go
    else
        go build -trimpath -ldflags="-s -w" -o "$tools_dir/sslcon" sslcon.go
    fi
fi
