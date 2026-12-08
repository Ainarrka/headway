"""Build app/index.html from app-src/template.html and app-src/phrases.json.

The template contains the placeholder /*PHRASES*/null. This script replaces it
with the phrase data, so the finished app is one self-contained HTML file.

Usage:  python3 app-src/build.py
"""
import json
import pathlib

SRC = pathlib.Path(__file__).resolve().parent
OUT = SRC.parent / "app" / "index.html"

template = (SRC / "template.html").read_text(encoding="utf-8")
assert "/*PHRASES*/null" in template, "placeholder /*PHRASES*/null not found in template.html"

phrases = json.loads((SRC / "phrases.json").read_text(encoding="utf-8"))
data = json.dumps(phrases, ensure_ascii=False)

OUT.write_text(template.replace("/*PHRASES*/null", data), encoding="utf-8")
print(f"Built {OUT.relative_to(SRC.parent)} ({OUT.stat().st_size // 1024} KB)")
