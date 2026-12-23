"""Build app/index.html from app-src/template.html, phrases.json and firebase-config.json.

The template contains the placeholder /*PHRASES*/null. This script replaces it
with the phrase data and /*CLOUD*/null with the public Firebase settings, so the finished app is one self-contained HTML file.

Usage:  python3 app-src/build.py
"""
import json
import pathlib
import shutil

SRC = pathlib.Path(__file__).resolve().parent
OUT = SRC.parent / "app" / "index.html"

template = (SRC / "template.html").read_text(encoding="utf-8")
assert "/*PHRASES*/null" in template, "placeholder /*PHRASES*/null not found in template.html"

phrases = json.loads((SRC / "phrases.json").read_text(encoding="utf-8"))
data = json.dumps(phrases, ensure_ascii=False)

# Without this file the app is built without accounts and keeps everything on the device.
cloud_file = SRC / "firebase-config.json"
cloud = json.dumps(json.loads(cloud_file.read_text(encoding="utf-8"))) if cloud_file.exists() else "null"

OUT.write_text(template.replace("/*PHRASES*/null", data).replace("/*CLOUD*/null", cloud), encoding="utf-8")
print(f"Built {OUT.relative_to(SRC.parent)} ({OUT.stat().st_size // 1024} KB)")

# The start screen shows the same 3D head as the product site.
for name in ("bust.js", "bust.bin"):
    shutil.copyfile(SRC.parent / "site" / name, OUT.parent / name)
