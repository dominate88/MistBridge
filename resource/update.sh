#!/bin/sh
# 工作目录是刚解包的临时目录，等待旧实例退出后再替换文件。
set -eu
pid=$1
target=$2
stage=$PWD
case "$stage" in */.mistbridge-??????) ;; *) exit 1 ;; esac
while kill -0 "$pid" 2>/dev/null; do sleep 0.2; done
mkdir backup

if [ -d MistBridge.app ]; then
    # 整包移动，保留 Framework 的符号链接及可执行权限。
    if ! mv "$target" backup/old.app; then
        /usr/bin/open "$target" --args --update-failed
        exit 1
    fi
    if ! mv MistBridge.app "$target" || ! /usr/bin/open "$target"; then
        if [ -e "$target" ]; then mv "$target" failed.app; fi
        mv backup/old.app "$target"
        /usr/bin/open "$target" --args --update-failed
    fi
else
    # Linux 便携包只替换两个程序，保留同目录的用户文件。
    rollback() {
        trap - EXIT
        for file in MistBridge vpnagent; do
            if [ -f "backup/$file" ]; then mv -f "backup/$file" "$target/$file"; fi
        done
        cd "$target"
        ./MistBridge --update-failed &
        rm -rf "$stage"
    }
    trap rollback EXIT
    for file in MistBridge vpnagent; do
        if [ -f "$target/$file" ]; then mv "$target/$file" backup/; fi
        mv "opt/mistbridge/bin/$file" "$target/"
    done
    trap - EXIT
    cd "$target"
    ./MistBridge &
fi
cd /
rm -rf "$stage"
