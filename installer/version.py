"""从正式标签同步客户端和 IFW 组件版本，分支构建沿用项目版本。"""
import os
from pathlib import Path
import re
from datetime import date

project = Path("mistbridge.pro")
source = project.read_text()
current = re.search(r"^VERSION = (.+)$", source, re.M).group(1)
version = current
if os.getenv("GITHUB_REF_TYPE") == "tag":
    tag = os.environ["GITHUB_REF_NAME"]
    if not re.fullmatch(r"v?[0-9]+\.[0-9]+\.[0-9]+", tag):
        raise SystemExit("请使用 1.2.3 或 v1.2.3 格式的正式版本标签")
    version = tag.lstrip("v")
    project.write_text(source.replace("VERSION = " + current, "VERSION = " + version))

for path in [Path("installer/config/config.xml"), *Path("installer/packages").glob("*/meta/package.xml")]:
    xml = re.sub(r"<Version>.*?</Version>", f"<Version>{version}</Version>", path.read_text())
    xml = re.sub(r"<ReleaseDate>.*?</ReleaseDate>", f"<ReleaseDate>{date.today()}</ReleaseDate>", xml)
    path.write_text(xml)
