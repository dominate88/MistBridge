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
cd "$work"
git apply "$root/sslcon.patch"
cp "$root"/split*.go session/
cp "$root"/routes_darwin_test.go utils/vpnc/
go test ./session ./utils/vpnc
go build -trimpath -ldflags="-s -w" -o "$output" vpnagent.go
