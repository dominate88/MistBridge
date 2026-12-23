#!/usr/bin/env bash
set -eu

# 自托管 runner 会保留上次安装的 Qt，先检查构建和部署所需的工具与模块。
qt="$(dirname "$GITHUB_WORKSPACE")/Qt/$1/macos"
if [[ -x "$qt/bin/macdeployqt" && -f "$qt/plugins/platforms/libqcocoa.dylib" &&
      -f "$qt/lib/QtWebSockets.framework/QtWebSockets" &&
      -f "$qt/mkspecs/modules/qt_lib_websockets.pri" &&
      "$("$qt/bin/qmake" -query QT_VERSION)" == "$1" ]]; then
    echo "$qt/bin" >> "$GITHUB_PATH"
    echo "QMAKE=$qt/bin/qmake" >> "$GITHUB_ENV"
    echo "reuse=true" >> "$GITHUB_OUTPUT"
    echo "Using Qt $1 from $qt"
fi
