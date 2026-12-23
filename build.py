"""在当前平台用 Qt 6 编译 MistBridge 客户端。"""

import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys


ROOT = Path(__file__).resolve().parent


def main():
    system = platform.system()
    # 产物名称与 mistbridge.pro 和发布流程保持一致。
    outputs = {
        "Darwin": "out/bin/MistBridge.app/Contents/MacOS/MistBridge",
        "Windows": "out/bin/MistBridge.exe",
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

    # 分平台存放中间文件，避免在源码目录生成 Makefile。
    build = ROOT / "build" / system.lower()
    build.mkdir(parents=True, exist_ok=True)
    subprocess.run([qmake, str(ROOT / "mistbridge.pro"), "CONFIG-=debug_and_release",
                    "CONFIG+=release"], cwd=build, check=True)
    subprocess.run(make, cwd=build, check=True)
    binary = ROOT / outputs[system]
    if not binary.is_file():
        sys.exit(f"未找到构建产物：{binary}")
    print("构建完成", binary.parents[2] if system == "Darwin" else binary)


if __name__ == "__main__":
    try:
        main()
    except subprocess.CalledProcessError as error:
        sys.exit(error.returncode)
    except OSError as error:
        sys.exit(str(error))
