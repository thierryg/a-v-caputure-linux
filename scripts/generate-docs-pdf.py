#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Generates docs/pdf/*.pdf from the Markdown files, which stay the only source.

  generate-docs-pdf.py [NAME...]      build all or the named documents
  generate-docs-pdf.py --check        validate links, images, and diagrams' presence only
  generate-docs-pdf.py --list         show the documents and their chapters

Needs pandoc, WeasyPrint, and, for Mermaid diagrams, mermaid-cli with a Chrome or Chromium
browser. mermaid-cli is installed below .cache/ with npm when it is missing. Diagrams are
rendered on this computer; nothing is sent to a service. Exit code 1 = an error was reported.
"""
from __future__ import annotations

import argparse
import concurrent.futures
import datetime
import hashlib
import html
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path
from urllib.parse import unquote

ROOT = Path(__file__).resolve().parent.parent
DOCS = ROOT / "docs"
CACHE = ROOT / ".cache" / "docs"
TITLE = "Linux Capture Studio"
ADRS = [f"docs/adr/{p.name}" for p in sorted((DOCS / "adr").glob("ADR-*.md"))]
ARCHITECTURE = [
    "ARCHITECTURE", "COMPONENT_DIAGRAMS", "CLASS_DIAGRAMS", "SEQUENCE_DIAGRAMS", "DESIGN_PATTERNS",
    "CAPTURE_BACKENDS", "X11_ARCHITECTURE", "WAYLAND_ARCHITECTURE", "XDG_PORTALS",
    "PIPEWIRE_ARCHITECTURE", "IMAGE_CAPTURE", "VIDEO_RECORDING", "AUDIO_CAPTURE", "ENCODING",
    "HARDWARE_ACCELERATION"]
DOCUMENTS = {
    "linux-capture-studio-technical-documentation": ("Technical Documentation", [
        "README.md", "REQUIREMENTS", "SPECIFICATIONS", "TECHNICAL_FEASIBILITY", *ARCHITECTURE,
        "DESKTOP_INTEGRATION", "INTERNATIONALIZATION", "CONFIGURATION", "INSTALLATION",
        "UNINSTALLATION", "SECURITY", "PERFORMANCE", "TESTING", "TROUBLESHOOTING", "DEVELOPMENT",
        "API_REFERENCE", "PROJECT_STATUS.md"]),
    "linux-capture-studio-architecture": ("Architecture", [
        *ARCHITECTURE, "SECURITY", "ARCHITECTURE_DECISIONS", *ADRS]),
    "linux-capture-studio-user-guide": ("User Guide", [
        "USER_GUIDE", "INSTALLATION", "CONFIGURATION", "DESKTOP_INTEGRATION", "TROUBLESHOOTING",
        "UNINSTALLATION"]),
    "linux-capture-studio-developer-guide": ("Developer Guide", [
        "DEVELOPMENT", "CONTRIBUTING.md", "ARCHITECTURE", "COMPONENT_DIAGRAMS", "DESIGN_PATTERNS",
        "API_REFERENCE", "TESTING", "INTERNATIONALIZATION", "ARCHITECTURE_DECISIONS",
        "CHANGELOG.md"]),
    "linux-screen-capture-ecosystem-analysis": ("Linux Screen Capture: Ecosystem Analysis", [
        "ECOSYSTEM_ANALYSIS", "WAYLAND_ECOSYSTEM_ANALYSIS", "X11_ECOSYSTEM_ANALYSIS",
        "CAPTURE_TOOLS_AND_LIBRARIES", "docs/references/REPOSITORIES.md",
        "docs/references/OFFICIAL_DOCUMENTATION.md", "docs/references/RESEARCH_METHODOLOGY.md"]),
    "linux-screen-capture-competitive-analysis": ("Linux Screen Capture: Competitive Analysis", [
        "COMPETITIVE_ANALYSIS", "APPLICATION_COMPARISON", "OPEN_SOURCE_LICENSE_ANALYSIS"]),
    "linux-screen-capture-technology-comparison": ("Linux Screen Capture: Technology Comparison", [
        "ARCHITECTURE_COMPARISON", "PROGRAMMING_LANGUAGE_COMPARISON", "PERFORMANCE_COMPARISON",
        "RECOMMENDED_TECHNOLOGY_STACK", "TECHNICAL_FEASIBILITY"]),
}
CSS = """
@page { size: A4; margin: 22mm 18mm 20mm;
  @top-left { content: "%(title)s"; font: 8pt sans-serif; color: #667; }
  @top-right { content: string(chapter); font: 8pt sans-serif; color: #667; }
  @bottom-left { content: "Version %(version)s, %(date)s"; font: 8pt sans-serif; color: #667; }
  @bottom-right { content: counter(page) " / " counter(pages); font: 8pt sans-serif; color: #667; } }
@page :first { @top-left { content: none } @top-right { content: none }
  @bottom-left { content: none } @bottom-right { content: none } }
@page wide { size: A4 landscape; }
html { font: 9.5pt/1.45 "Noto Sans", "DejaVu Sans", sans-serif; color: #1c2430; }
.cover { height: 230mm; } .cover h1 { font-size: 30pt; padding-top: 75mm; margin: 0; color: #1f5fbf; }
.cover p { font-size: 14pt; color: #556; }
nav { break-before: page; } nav ul { list-style: none; padding-left: 4mm; }
nav > ul { padding: 0; } nav > ul > li { margin-top: 1.5mm; font-weight: bold; }
nav > ul > li li { font-weight: normal; } nav a { color: inherit; text-decoration: none; }
nav a::after { content: leader(".") target-counter(attr(href), page); color: #889; font-weight: normal; }
h1.chapter { break-before: page; string-set: chapter content(); }
h1 { font-size: 20pt; color: #1f5fbf; } h2 { font-size: 14pt; margin-top: 7mm; } h3 { font-size: 11.5pt; }
h1, h2, h3, h4 { break-after: avoid; line-height: 1.2; }
table { border-collapse: collapse; width: 100%%; font-size: 8pt; margin: 3mm 0; }
th, td { border: 0.3pt solid #b8c0cc; padding: 1.2mm 1.6mm; text-align: left; vertical-align: top;
  overflow-wrap: anywhere; } th { background: #e8eef7; overflow-wrap: normal; } tr { break-inside: avoid; }
table.wide { font-size: 6pt; page: wide; }
code { font: 0.88em "DejaVu Sans Mono", monospace; background: #f1f3f6; }
pre { background: #f1f3f6; padding: 2.5mm; white-space: pre-wrap; break-inside: avoid; font-size: 8.5pt; }
img { max-width: 100%%; max-height: 215mm; } figure { margin: 4mm 0; text-align: center; break-inside: avoid; }
figcaption { font-size: 8pt; color: #667; } a { color: #1f5fbf; text-decoration: none; }
"""
MERMAID = re.compile(r"^```mermaid\n(.*?)^```$", re.M | re.S)
FENCE = re.compile(r"^```.*?^```$", re.M | re.S)
LINK = re.compile(r"(!?)\[((?:[^\[\]]|\[[^\]]*\])*)\]\(([^)\s]+)(?:\s+\"[^\"]*\")?\)")
errors: list[str] = []


def error(message: str) -> None:
    errors.append(message)
    print(f"error: {message}", file=sys.stderr)


def path_of(chapter: str) -> Path:
    if chapter.endswith(".md"):
        return ROOT / chapter
    return DOCS / f"{chapter}.md"


def slug(text: str) -> str:
    """GitHub's identifier for a heading."""
    text = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", text).replace("`", "").strip().lower()
    return re.sub(r"[^\w\- ]", "", text).replace(" ", "-")


def headings(source: str) -> set[str]:
    return {slug(m) for m in re.findall(r"^#{1,6}\s+(.+?)\s*#*$", FENCE.sub("", source), re.M)}


def validate() -> None:
    """Reports links and images whose target does not exist."""
    files = [*ROOT.glob("*.md"), *DOCS.rglob("*.md")]
    for file in files:
        source = file.read_text(encoding="utf-8")
        for _, _, target in LINK.findall(re.sub(r"`[^`\n]*`", "", FENCE.sub("", source))):
            if re.match(r"[a-z]+:", target):
                continue
            name, _, anchor = target.partition("#")
            other = (file.parent / unquote(name)).resolve() if name else file
            if not other.exists():
                # The PDF files are what this script produces.
                if other.parent != DOCS / "pdf" or other.stem not in DOCUMENTS:
                    error(f"{file.relative_to(ROOT)}: missing target {target}")
            elif anchor and other.suffix == ".md" and anchor not in headings(other.read_text(encoding="utf-8")):
                error(f"{file.relative_to(ROOT)}: missing heading {target}")


def mermaid_command() -> list[str]:
    found = os.environ.get("MMDC") or shutil.which("mmdc")
    local = CACHE / "node_modules" / ".bin" / "mmdc"
    if not found and not local.exists():
        if not shutil.which("npm"):
            raise SystemExit("error: Mermaid diagrams need mermaid-cli or npm (try: make deps)")
        print("Installing mermaid-cli below .cache/docs ...")
        CACHE.mkdir(parents=True, exist_ok=True)
        subprocess.run(["npm", "install", "--no-audit", "--no-fund", "--prefix", str(CACHE), "@mermaid-js/mermaid-cli@11"],
                       check=True, env={**os.environ, "PUPPETEER_SKIP_DOWNLOAD": "1"}, stdout=subprocess.DEVNULL)
    return [found or str(local)]


def render_diagram(source: str, command: list[str], settings: Path) -> Path | None:
    """Renders to PNG: the SVG text of Mermaid relies on browser-only HTML labels."""
    target = CACHE / "diagrams" / (hashlib.sha256(source.encode()).hexdigest()[:20] + ".png")
    if target.exists():
        return target
    target.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as directory:
        text = Path(directory) / "diagram.mmd"
        text.write_text(source, encoding="utf-8")
        image = Path(directory) / "diagram.png"
        result = subprocess.run([*command, "-q", "-i", str(text), "-o", str(image), "-s", "2", "-b", "white",
                                 "-p", str(settings)], capture_output=True, text=True, timeout=120)
        if result.returncode or not image.exists():
            error(f"diagram '{source.splitlines()[0]} ...': {(result.stderr or result.stdout).strip()[:400]}")
            return None
        shutil.copy(image, target)
    return target


def render_diagrams(chapters: set[Path]) -> dict[str, Path | None]:
    sources = {m for c in chapters for m in MERMAID.findall(c.read_text(encoding="utf-8"))}
    if not sources:
        return {}
    browser = next(filter(None, map(shutil.which, ("google-chrome", "chromium", "chromium-browser", "chrome"))), None)
    missing = [s for s in sources
               if not (CACHE / "diagrams" / (hashlib.sha256(s.encode()).hexdigest()[:20] + ".png")).exists()]
    command = mermaid_command() if missing else []
    CACHE.mkdir(parents=True, exist_ok=True)
    settings = CACHE / "puppeteer.json"
    settings.write_text(json.dumps({"executablePath": browser} if browser else {}))
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        return dict(zip(sources, pool.map(lambda s: render_diagram(s, command, settings), sources)))


def chapter_html(file: Path, included: dict[Path, str], diagrams: dict[str, Path | None]) -> str:
    prefix = included[file]
    source = file.read_text(encoding="utf-8")

    def diagram(match: re.Match[str]) -> str:
        image = diagrams.get(match.group(1))
        return f"\n![]({image})\n" if image else "\n*This diagram could not be rendered.*\n"

    source = MERMAID.sub(diagram, source)

    def link(match: re.Match[str]) -> str:
        bang, text, target = match.groups()
        if re.match(r"[a-z]+:|/", target):
            return match.group(0)
        name, _, anchor = target.partition("#")
        other = (file.parent / unquote(name)).resolve() if name else file
        if bang:
            return f"![{text}]({other})"
        if other in included:
            return f"[{text}](#{included[other]}{'--' + anchor if anchor else ''})"
        return f"{text} (`{os.path.relpath(other, ROOT)}`)"

    parts = re.split(r"(^```.*?^```$)", source, flags=re.M | re.S)
    source = "".join(p if p.startswith("```") else LINK.sub(link, p) for p in parts)
    result = subprocess.run(["pandoc", "-f", "gfm", "-t", "html5"], input=source,
                            capture_output=True, text=True)
    if result.returncode:
        error(f"{file.relative_to(ROOT)}: pandoc: {result.stderr.strip()}")
    page = re.sub(r'(<h[1-6][^>]* id=")([^"]*)"', lambda m: f'{m.group(1)}{prefix}--{m.group(2)}"', result.stdout)
    page = re.sub(r'<h1[^>]*>', f'<h1 class="chapter" id="{prefix}">', page, count=1)
    page = re.sub(r"<h1 id=", "<h2 id=", page)
    # Tables with many columns get a landscape page.
    return re.sub(r"<table>.*?</thead>",
                  lambda m: m.group(0).replace("<table>", '<table class="wide">') if m.group(0).count("<th") > 9 else m.group(0),
                  page, flags=re.S)


def contents(body: str) -> str:
    entries = re.findall(r'<h([12])[^>]* id="([^"]*)"[^>]*>(.*?)</h[12]>', body, re.S)
    out, opened = ["<nav><h1>Contents</h1><ul>"], False
    for level, anchor, text in entries:
        text = re.sub(r"<[^>]+>", "", text)
        if level == "1":
            out.append(("</ul></li>" if opened else "") + f'<li><a href="#{anchor}">{text}</a><ul>')
            opened = True
        else:
            out.append(f'<li><a href="#{anchor}">{text}</a></li>')
    return "".join(out) + ("</ul></li>" if opened else "") + "</ul></nav>"


def build(name: str, diagrams: dict[str, Path | None], version: str) -> None:
    title, chapters = DOCUMENTS[name]
    files = [path_of(c).resolve() for c in chapters]
    included = {f: re.sub(r"\W", "-", f.stem.lower()) for f in files if f.exists()}
    body = "".join(chapter_html(f, included, diagrams) for f in included)
    date = datetime.date.today().isoformat()
    full = title if title.startswith("Linux") else f"{TITLE}: {title}"
    cover = title if title.startswith("Linux") else f"{TITLE}<br>{title}"
    page = (f'<!DOCTYPE html><html lang="en"><head><meta charset="utf-8"><title>{html.escape(full)}</title>'
            f'<meta name="author" content="{TITLE} project"><meta name="description" content="{html.escape(full)}">'
            f'<meta name="keywords" content="Linux, screen capture, Wayland, X11, PipeWire">'
            f'<style>{CSS % {"title": full, "version": version, "date": date}}</style></head><body>'
            f'<section class="cover"><h1>{cover}</h1><p>Version {version}<br>{date}</p></section>'
            f"{contents(body)}{body}</body></html>")
    target = DOCS / "pdf" / f"{name}.pdf"
    target.parent.mkdir(exist_ok=True)
    with tempfile.NamedTemporaryFile("w", suffix=".html", encoding="utf-8") as file:
        file.write(page)
        file.flush()
        result = subprocess.run(["weasyprint", "--base-url", str(DOCS) + "/", "--optimize-images", file.name, str(target)],
                                capture_output=True, text=True)
    for line in result.stderr.splitlines():
        if re.search(r"ERROR|No anchor|Failed to load", line):
            error(f"{name}: {line.strip()}")
    if result.returncode:
        error(f"{name}: weasyprint failed: {result.stderr.strip()[-400:]}")
    else:
        print(f"{target.relative_to(ROOT)}  {target.stat().st_size // 1024} KiB")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("names", nargs="*", metavar="NAME")
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--list", action="store_true")
    options = parser.parse_args()
    names = options.names or list(DOCUMENTS)
    if unknown := set(names) - set(DOCUMENTS):
        parser.error(f"unknown document: {', '.join(sorted(unknown))}")
    if options.list:
        for name in names:
            print(name, *(f"  {c}" for c in DOCUMENTS[name][1]), sep="\n")
        return 0
    for name in names:
        for chapter in DOCUMENTS[name][1]:
            if not path_of(chapter).exists():
                error(f"{name}: missing chapter {chapter}")
    validate()
    if options.check:
        print("The references are valid." if not errors else f"{len(errors)} errors")
        return bool(errors)
    for tool in ("pandoc", "weasyprint"):
        if not shutil.which(tool):
            raise SystemExit(f"error: {tool} is not installed (try: make deps)")
    chapters = {path_of(c) for n in names for c in DOCUMENTS[n][1] if path_of(c).exists()}
    diagrams = render_diagrams(chapters)
    version = re.search(r"^\s*VERSION ([\d.]+)$", (ROOT / "CMakeLists.txt").read_text(), re.M).group(1)
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        list(pool.map(lambda n: build(n, diagrams, version), names))
    if errors:
        print(f"{len(errors)} errors", file=sys.stderr)
    return bool(errors)


if __name__ == "__main__":
    sys.exit(main())
