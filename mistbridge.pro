QT       += core gui network websockets widgets

CONFIG += c++14
TRANSLATIONS = i18n/mistbridge_zh_CN.ts

win32|macx|linux:!android {
    include(3rdparty/SingleApplication/singleapplication.pri)
    macx {
        # 只给构建副本应用异常退出恢复补丁，保持 Git 子模块干净。
        original = $$PWD/3rdparty/SingleApplication/singleapplication.cpp
        patched = $$OUT_PWD/build/singleapplication.cpp
        !mkpath($$OUT_PWD/build): error(Cannot create SingleApplication build directory)
        !system(patch -s -f -o $$shell_quote($$patched) $$shell_quote($$original) < $$shell_quote($$PWD/3rdparty/SingleApplication-macos.patch)): error(SingleApplication macOS patch failed)
        SOURCES -= $$original
        SOURCES += $$patched
    }
    # macOS 的记住密码功能完全使用本地文件，不链接钥匙串后端。
    macx {
        SOURCES += src/localcredentials.cpp
    } else {
        include(3rdparty/qtkeychain/qtkeychain.pri)
        SOURCES += src/keychainclass.cpp
    }
    # used by SingleApplication
    DEFINES += QAPPLICATION_CLASS=QApplication
}

# Copies the given files to the destination directory
defineTest(copyToDestDir) {
    files = $$1
    DDIR = $$DESTDIR/../

    for(FILE, files) {
        FILE = $$PWD/$$FILE
        # Replace slashes in paths with backslashes for Windows
        win32:FILE ~= s,/,\\,g
        win32:DDIR ~= s,/,\\,g

        QMAKE_POST_LINK += $$QMAKE_COPY $$quote($$FILE) $$quote($$DDIR) $$escape_expand(\\n\\t)
    }

    export(QMAKE_POST_LINK)
}

defineTest(copyIcon) {
    files = $$1
    DDIR = $$PWD/installer/config

    for(FILE, files) {
        FILE = $$PWD/$$FILE
        # Replace slashes in paths with backslashes for Windows
        win32:FILE ~= s,/,\\,g
        win32:DDIR ~= s,/,\\,g

        QMAKE_POST_LINK += $$QMAKE_COPY $$quote($$FILE) $$quote($$DDIR) $$escape_expand(\\n\\t)
    }

    export(QMAKE_POST_LINK)
}

# 发布流水线把 Git 标签写入版本号，客户端与安装包共用同一版本。
VERSION = 1.0.1
# 三个平台的主程序与安装器、更新器使用同一个名称。
TARGET = MistBridge
DEFINES += MIST_VERSION=\\\"$$VERSION\\\"
IFW_TARGET = $$(MIST_IFW_TARGET)
!isEmpty(IFW_TARGET): DEFINES += MIST_IFW_TARGET=\\\"$$(MIST_IFW_TARGET)\\\"

macx {
    # Qt 6.10.3 的 qyieldcpu.h 在 Apple Silicon 上调用 __yield 前缺少 ARM 声明。
    equals(QT_VERSION, 6.10.3): QMAKE_CXXFLAGS += -Xarch_arm64 -includearm_acle.h

    # https://doc.qt.io/qt-6/qmake-variable-reference.html#qmake-info-plist The value of QMAKE_BUNDLE should not be set directly by the project.
    QMAKE_TARGET_BUNDLE_PREFIX = pro.mistbridge

    HEADERS += src/macdockiconhandler.h
    SOURCES += src/macdockiconhandler.mm
    SOURCES += src/webauth.mm
    LIBS += -framework WebKit

    # QMAKE_APPLE_DEVICE_ARCHS = x86_64
    ICON = resource/mac/mistbridge.icns
    QMAKE_INFO_PLIST = resource/mac/Info.plist
    DESTDIR = $$PWD/out/bin

    copyIcon(resource/mac/mistbridge.icns)
}

win32 {
    # https://doc.qt.io/qt-6/qmake-variable-reference.html#version
    #RC_FILE = resource.rc
    RC_ICONS = resource\windows\mistbridge.ico
    QMAKE_TARGET_PRODUCT = "MistBridge"
    QMAKE_TARGET_COMPANY = "https://tlslink.com"
    QMAKE_TARGET_DESCRIPTION = "MistBridge"
    QMAKE_TARGET_COPYRIGHT = "Copyright 2022-2023 https://tlslink.com. All rights reserved."

    DESTDIR = $$PWD/out/bin
    copyIcon(assets/mistbridge64.png resource/windows/mistbridge.ico)
}

linux:!android {
    DESTDIR = $$PWD/out/opt/mistbridge/bin
    copyToDestDir(assets/mistbridge.png resource/linux/mistbridge.desktop)
    copyIcon(assets/mistbridge64.png)
}

# You can make your code fail to compile if it uses deprecated APIs.
# In order to do so, uncomment the following line.
DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0

SOURCES += \
    src/updater.cpp \
    src/mistbridge.cpp \
    src/common.cpp \
    src/configmanager.cpp \
    src/detaildialog.cpp \
    src/jsonrpcwebsocketclient.cpp \
    src/splittunnel.cpp \
    src/gatewayart.cpp \
    src/speedcard.cpp \
    src/main.cpp \
    src/textbrowser.cpp

HEADERS += \
    src/updater.h \
    src/mistbridge.h \
    src/common.h \
    src/configmanager.h \
    src/detaildialog.h \
    src/jsonrpcwebsocketclient.h \
    src/splittunnel.h \
    src/gatewayart.h \
    src/speedcard.h \
    src/keychainclass.h \
    src/textbrowser.h

FORMS += \
    src/mistbridge.ui \
    src/detaildialog.ui \
    src/textbrowser.ui

# Windows 托盘与 macOS 菜单栏共用头像，其他平台保留原托盘资源。
macx|win32 {
    RESOURCES += menu-mac.qrc
} else {
    RESOURCES += tray.qrc
}

RESOURCES += \
    i18n.qrc \
    resource.qrc \
    icons.qrc

DISTFILES += \
    style.qss
