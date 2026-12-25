"""在当前平台用 Qt 6 编译 MistBridge 客户端。"""

import argparse
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys


ROOT = Path(__file__).resolve().parent


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client-only", action="store_true", help="仅编译客户端，供开发和旧版更新使用")
    args = parser.parse_args()
    system = platform.system()
    package = system in ("Darwin", "Windows") and not args.client_only
    bin_dir = "out/installer-bin" if package else "out/bin"
    # 产物名称与 mistbridge.pro 和发布流程保持一致。
    outputs = {
        "Darwin": f"{bin_dir}/MistBridge.app/Contents/MacOS/MistBridge",
        "Windows": f"{bin_dir}/MistBridge.exe",
        "Linux": "out/opt/mistbridge/bin/MistBridge",
    }
    if system not in outputs:
        sys.exit(f"不支持的平台：{system}")

    for module in ("SingleApplication", "qtkeychain"):
        if not (ROOT / "3rdparty" / module / f"{module.lower()}.pri").is_file():
            sys.exit(f"缺少 {module}，请执行 git submodule update --init --recursive")

    qmake = os.environ.get("QMAKE") or shutil.which("qmake6") or shutil.which("qmake")
    # macOS 本地安装的 Qt 可能只在项目目录中，保留显式配置和 PATH 的优先级。
    if not qmake and system == "Darwin":
        for candidate in sorted(ROOT.glob(".deps/Qt/6.*/macos/bin/qmake"), reverse=True):
            if shutil.which(str(candidate)):
                qmake = str(candidate)
                break
    if not qmake or not shutil.which(qmake):
        sys.exit("找不到 qmake，请用 QMAKE 指定 Qt 6 的 qmake 路径")
    version = subprocess.check_output([qmake, "-query", "QT_VERSION"], text=True).strip()
    if not version.startswith("6."):
        sys.exit(f"当前 Qt 版本为 {version}，请用 QMAKE 指定 Qt 6 的 qmake 路径")

    if system == "Windows":
        if not shutil.which("cl") or not shutil.which("nmake"):
            sys.exit("请在 VS 2022 的 x64 Native Tools Command Prompt 中运行")
        make = ["nmake", "/NOLOGO"]
    else:
        make = ["make", "-j", str(os.cpu_count() or 1)]

    # 安装版使用维护工具更新，必须在 qmake 生成编译参数之前指定目标。
    if package:
        os.environ["MIST_IFW_TARGET"] = "windows" if system == "Windows" else "macos-arm64"
        qt_bin = subprocess.check_output([qmake, "-query", "QT_INSTALL_BINS"], text=True).strip()
        os.environ["PATH"] = os.pathsep.join([qt_bin, str(ROOT / "build/ifw/bin"), os.environ["PATH"], str(ROOT / ".deps/go/bin")])
        # 本机已有固定版本的源码和模块时，离线构建与 CI 使用同一提交。
        if (ROOT / ".deps/sslcon-source/.git").exists():
            os.environ.setdefault("SSLCON_SOURCE", str(ROOT / ".deps/sslcon-source"))
        if (ROOT / ".deps/go-cache/pkg/mod").is_dir():
            os.environ.setdefault("GOMODCACHE", str(ROOT / ".deps/go-cache/pkg/mod"))
            os.environ.setdefault("GOCACHE", str(ROOT / ".deps/go-build"))
        # macOS 首次打包时复用 CI 的下载脚本，后续直接使用项目内的工具。
        if system == "Darwin" and not shutil.which("binarycreator"):
            ifw = ROOT / "build/ifw"
            ifw.mkdir(parents=True, exist_ok=True)
            print("正在下载 Qt Installer Framework 4.11…", flush=True)
            subprocess.run(["bash", str(ROOT / "installer/fetch-ifw.sh")], cwd=ifw,
                           env={**os.environ, "RUNNER_OS": "macOS"}, check=True)
        if not shutil.which("binarycreator"):
            sys.exit("请将 Qt Installer Framework 4.11 的 bin 目录加入 PATH")
    elif args.client_only:
        os.environ.pop("MIST_IFW_TARGET", None)

    # 分开存放两种更新模式的目标文件，防止增量构建复用旧宏。
    build = ROOT / "build" / system.lower()
    if package:
        build = build / "installer"
    build.mkdir(parents=True, exist_ok=True)
    command = [qmake, str(ROOT / "mistbridge.pro"), "CONFIG-=debug_and_release", "CONFIG+=release"]
    if package:
        command.extend(["-after", "DESTDIR=" + (ROOT / bin_dir).as_posix()])
    subprocess.run(command, cwd=build, check=True)
    subprocess.run(make, cwd=build, check=True)
    binary = ROOT / outputs[system]
    if not binary.is_file():
        sys.exit(f"未找到构建产物：{binary}")
    if package:
        # Windows 系统自带的 bash 可能指向 WSL，优先使用 Git for Windows。
        bash = "bash"
        if system == "Windows" and shutil.which("git"):
            git_bash = Path(shutil.which("git")).parents[1] / "bin/bash.exe"
            if git_bash.is_file():
                bash = str(git_bash)
        subprocess.run([bash, "installer/desktop.sh"], cwd=ROOT, check=True)
        name = "MistBridge-windows-amd64.exe" if system == "Windows" else "MistBridge-macOS-arm64.dmg"
        print("安装包构建完成", ROOT / "out" / name)
        return
    print("构建完成", binary.parents[2] if system == "Darwin" else binary)


if __name__ == "__main__":
    try:
        main()
    except subprocess.CalledProcessError as error:
        sys.exit(error.returncode)
    except OSError as error:
        sys.exit(str(error))
