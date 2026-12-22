#!/usr/bin/env python3
"""Collect public repository metadata for the ecosystem research documents.

Queries the GitHub REST API, public GitHub Atom feeds and the GitLab REST API
(gitlab.gnome.org, gitlab.freedesktop.org, gitlab.xfce.org, invent.kde.org),
then writes:

  * docs/references/repositories.json   raw, machine-readable results
  * the generated table in docs/references/REPOSITORIES.md, between the
    ``BEGIN GENERATED`` and ``END GENERATED`` markers

Only the Python 3 standard library is required. Fields that cannot be fetched
are stored as null and rendered as "Unknown"; values are never guessed.

Unauthenticated GitHub REST access is limited to 60 requests per hour, so the
script spends one REST request per repository and reads release and commit
dates from Atom feeds, which do not consume that quota. Language breakdowns
need one extra request each and are fetched only with --languages or when the
GITHUB_TOKEN environment variable is set.

Exit status: 0 all repositories collected, 1 some failed, 2 usage/I/O error.
"""

from __future__ import annotations

import argparse
import datetime as dt
import json
import os
import sys
import time
import urllib.error
import urllib.parse
import urllib.request
import xml.etree.ElementTree as ET
from pathlib import Path
from typing import Any

USER_AGENT = "repo-metadata-collector/1.0"
TIMEOUT_S = 30
MAX_BYTES = 8 * 1024 * 1024
ATOM = "{http://www.w3.org/2005/Atom}"
BEGIN = "<!-- BEGIN GENERATED: collect-repo-metadata.py -->"
END = "<!-- END GENERATED: collect-repo-metadata.py -->"

GH = "github.com"
GNOME = "gitlab.gnome.org"
FDO = "gitlab.freedesktop.org"
XFCE = "gitlab.xfce.org"
KDE = "invent.kde.org"

# (category, display name, host, project path)
REPOSITORIES: list[tuple[str, str, str, str]] = [
    ("Screenshot", "Flameshot", GH, "flameshot-org/flameshot"),
    ("Screenshot", "KDE Spectacle", KDE, "plasma/spectacle"),
    ("Screenshot", "gnome-screenshot", GNOME, "Archive/gnome-screenshot"),
    ("Screenshot", "GNOME Shell", GNOME, "GNOME/gnome-shell"),
    ("Screenshot", "ScreenGrab", GH, "lxqt/screengrab"),
    ("Screenshot", "xfce4-screenshooter", XFCE, "apps/xfce4-screenshooter"),
    ("Screenshot", "Shutter", GH, "shutter-project/shutter"),
    ("Screenshot", "Ksnip", GH, "ksnip/ksnip"),
    ("Screenshot", "HotShots", GH, "obiwankennedy/HotShots"),
    ("Screenshot", "gscreenshot", GH, "thenaterhood/gscreenshot"),
    ("Screenshot", "scrot", GH, "resurrecting-open-source-projects/scrot"),
    ("Screenshot", "maim", GH, "naelstrof/maim"),
    ("Screenshot", "xwd", FDO, "xorg/app/xwd"),
    ("Screenshot", "Satty", GH, "Satty-org/Satty"),
    ("Recorder", "OBS Studio", GH, "obsproject/obs-studio"),
    ("Recorder", "Kooha", GH, "SeaDve/Kooha"),
    ("Recorder", "vokoscreenNG", GH, "vkohaupt/vokoscreenNG"),
    ("Recorder", "vokoscreen", GH, "vkohaupt/vokoscreen"),
    ("Recorder", "SimpleScreenRecorder", GH, "MaartenBaert/ssr"),
    ("Recorder", "wf-recorder", GH, "ammen99/wf-recorder"),
    ("Recorder", "wl-screenrec", GH, "rosalyntg/wl-screenrec"),
    ("Recorder", "Wayfarer", GH, "stronnag/wayfarer"),
    ("Recorder", "Green Recorder", GH, "mhsabbagh/green-recorder"),
    ("Recorder", "Peek", GH, "phw/peek"),
    ("Recorder", "recordMyDesktop", GH, "Enselic/recordmydesktop"),
    ("Recorder", "Kazam", GH, "niknah/kazam"),
    ("Low level", "grim", FDO, "emersion/grim"),
    ("Low level", "slurp", GH, "emersion/slurp"),
    ("Low level", "wlroots", FDO, "wlroots/wlroots"),
    ("Low level", "Xlib (libX11)", FDO, "xorg/lib/libx11"),
    ("Low level", "XCB (libxcb)", FDO, "xorg/lib/libxcb"),
    ("Low level", "XShm client (libXext)", FDO, "xorg/lib/libxext"),
    ("Low level", "XComposite", FDO, "xorg/lib/libxcomposite"),
    ("Low level", "XDamage", FDO, "xorg/lib/libxdamage"),
    ("Low level", "XFixes", FDO, "xorg/lib/libxfixes"),
    ("Low level", "PipeWire", FDO, "pipewire/pipewire"),
    ("Low level", "wayland-protocols", FDO, "wayland/wayland-protocols"),
    ("Low level", "GStreamer", FDO, "gstreamer/gstreamer"),
    ("Low level", "FFmpeg (mirror)", GH, "FFmpeg/FFmpeg"),
    ("Portal", "xdg-desktop-portal", GH, "flatpak/xdg-desktop-portal"),
    ("Portal", "xdg-desktop-portal-gnome", GNOME, "GNOME/xdg-desktop-portal-gnome"),
    ("Portal", "xdg-desktop-portal-gtk", GH, "flatpak/xdg-desktop-portal-gtk"),
    ("Portal", "xdg-desktop-portal-kde", KDE, "plasma/xdg-desktop-portal-kde"),
    ("Portal", "xdg-desktop-portal-wlr", GH, "emersion/xdg-desktop-portal-wlr"),
    ("Portal", "xdg-desktop-portal-hyprland", GH, "hyprwm/xdg-desktop-portal-hyprland"),
    ("Portal", "xdg-desktop-portal-xapp", GH, "linuxmint/xdg-desktop-portal-xapp"),
    ("Portal", "xdg-desktop-portal-lxqt", GH, "lxqt/xdg-desktop-portal-lxqt"),
]


class FetchError(RuntimeError):
    """A request failed; ``status`` is the HTTP code, or 0 for network errors."""

    def __init__(self, url: str, status: int, reason: str) -> None:
        super().__init__(f"{url}: HTTP {status} {reason}")
        self.status = status


def fetch(url: str, token: str | None = None) -> tuple[bytes, str]:
    """Return ``(body, final_url)``. Transient failures are retried."""
    headers = {"User-Agent": USER_AGENT}
    if token and urllib.parse.urlsplit(url).hostname == "api.github.com":
        headers["Authorization"] = f"Bearer {token}"
    last = FetchError(url, 0, "not attempted")
    for attempt in range(3):
        try:
            request = urllib.request.Request(url, headers=headers)
            with urllib.request.urlopen(request, timeout=TIMEOUT_S) as reply:
                return reply.read(MAX_BYTES), reply.geturl()
        except urllib.error.HTTPError as exc:
            last = FetchError(url, exc.code, str(exc.reason))
            if exc.code < 500:
                break
        except (urllib.error.URLError, TimeoutError, OSError) as exc:
            last = FetchError(url, 0, str(exc))
        time.sleep(2**attempt)
    raise last


def fetch_json(url: str, token: str | None = None) -> Any:
    return json.loads(fetch(url, token)[0])


def day(value: str | None) -> str | None:
    return value[:10] if value else None


def optional(record: dict[str, Any], label: str, func, *args) -> Any:
    """Run a secondary lookup; on failure log it in the record, return None."""
    try:
        return func(*args)
    except (FetchError, ValueError, KeyError, IndexError, ET.ParseError) as exc:
        record["warnings"].append(f"{label}: {exc}")
        return None


def atom_entries(url: str) -> list[dict[str, str | None]]:
    root = ET.fromstring(fetch(url)[0])
    entries = []
    for entry in root.iter(f"{ATOM}entry"):
        link = entry.find(f"{ATOM}link")
        entries.append(
            {
                "updated": entry.findtext(f"{ATOM}updated"),
                "href": link.get("href") if link is not None else "",
            }
        )
    return entries


def tag_from_url(url: str) -> str | None:
    marker = "/releases/tag/"
    return urllib.parse.unquote(url.split(marker, 1)[1]) if marker in url else None


def github_release(path: str) -> dict[str, Any]:
    """Latest published release, else the first tag of the tag feed."""
    base = f"https://github.com/{path}"
    tag = tag_from_url(fetch(f"{base}/releases/latest")[1])
    if tag:
        for entry in atom_entries(f"{base}/releases.atom"):
            if tag_from_url(entry["href"] or "") == tag:
                return {"tag": tag, "date": day(entry["updated"]), "kind": "release"}
        return {"tag": tag, "date": None, "kind": "release"}
    for entry in atom_entries(f"{base}/tags.atom"):
        return {
            "tag": tag_from_url(entry["href"] or ""),
            "date": day(entry["updated"]),
            "kind": "tag",
        }
    return {"tag": None, "date": None, "kind": "none"}


def collect_github(record: dict[str, Any], path: str, token: str | None, langs: bool) -> None:
    repo = fetch_json(f"https://api.github.com/repos/{path}", token)
    branch = repo["default_branch"]
    record.update(
        url=repo["html_url"],
        homepage=repo.get("homepage") or None,
        default_branch=branch,
        archived=repo["archived"],
        license=(repo.get("license") or {}).get("spdx_id"),
        open_issues=repo["open_issues_count"],
        open_issues_scope="issues + pull requests",
        stars=repo["stargazers_count"],
        languages=[repo["language"]] if repo.get("language") else [],
    )
    quoted = urllib.parse.quote(branch)
    commits = optional(
        record, "commits", atom_entries, f"https://github.com/{path}/commits/{quoted}.atom"
    )
    record["last_commit"] = day(commits[0]["updated"]) if commits else None
    record["latest_release"] = optional(record, "release", github_release, path)
    if langs:
        data = optional(
            record, "languages", fetch_json, f"https://api.github.com/repos/{path}/languages", token
        )
        if data:
            total = sum(data.values())
            record["languages"] = [
                f"{name} {100 * size / total:.1f}%" for name, size in list(data.items())[:4]
            ]


def collect_gitlab(record: dict[str, Any], host: str, path: str) -> None:
    api = f"https://{host}/api/v4/projects/{urllib.parse.quote(path, safe='')}"
    repo = fetch_json(f"{api}?license=true")
    record.update(
        url=repo["web_url"],
        homepage=None,
        default_branch=repo.get("default_branch"),
        archived=repo.get("archived"),
        license=(repo.get("license") or {}).get("name"),
        open_issues=repo.get("open_issues_count"),
        open_issues_scope="issues",
        stars=repo.get("star_count"),
        languages=[],
    )
    commits = optional(record, "commits", fetch_json, f"{api}/repository/commits?per_page=1")
    record["last_commit"] = day(commits[0]["committed_date"]) if commits else None
    languages = optional(record, "languages", fetch_json, f"{api}/languages")
    if languages:
        record["languages"] = [f"{k} {v:.1f}%" for k, v in list(languages.items())[:4]]
    # Tags cover projects that never create GitLab "release" objects.
    tags = optional(record, "tags", fetch_json, f"{api}/repository/tags?per_page=1&order_by=updated")
    if tags:
        record["latest_release"] = {
            "tag": tags[0]["name"],
            "date": day(tags[0]["commit"]["committed_date"]),
            "kind": "tag",
        }


def collect(entry: tuple[str, str, str, str], token: str | None, langs: bool) -> dict[str, Any]:
    category, name, host, path = entry
    record: dict[str, Any] = {
        "category": category,
        "name": name,
        "host": host,
        "path": path,
        "url": f"https://{host}/{path}",
        "collected_at": dt.datetime.now(dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "latest_release": None,
        "error": None,
        "warnings": [],
    }
    try:
        if host == GH:
            collect_github(record, path, token, langs)
        else:
            collect_gitlab(record, host, path)
    except (FetchError, ValueError, KeyError) as exc:
        record["error"] = str(exc)
    return record


def cell(value: Any) -> str:
    if value is None or value == "" or value == []:
        return "Unknown"
    return str(value).replace("|", "\\|").replace("\n", " ")


def table(rows: list[dict[str, Any]], header: list[str], render) -> list[str]:
    lines = ["| " + " | ".join(header) + " |", "|" + " --- |" * len(header)]
    lines += ["| " + " | ".join(render(row)) + " |" for row in rows]
    return lines


def render_markdown(records: list[dict[str, Any]]) -> str:
    """Render two narrow tables per category (at most seven columns each)."""
    out = [BEGIN, ""]
    for category in dict.fromkeys(r["category"] for r in records):
        rows = [r for r in records if r["category"] == category]

        def activity(r: dict[str, Any]) -> list[str]:
            release = r.get("latest_release") or {}
            unreleased = release.get("kind") == "none"
            archived = r.get("archived")
            return [
                f"[{cell(r['name'])}]({r['url']})",
                "None" if unreleased else cell(release.get("tag")),
                "None" if unreleased else cell(release.get("date")),
                cell(r.get("last_commit")),
                "Unknown" if archived is None else ("Yes" if archived else "No"),
                cell(r.get("open_issues")),
            ]

        def identity(r: dict[str, Any]) -> list[str]:
            return [
                cell(r["name"]),
                cell(r["host"]),
                cell(r.get("default_branch")),
                cell(", ".join(r.get("languages") or [])),
                cell(r.get("license")),
            ]

        out += [f"### {category}: activity", ""]
        out += table(
            rows,
            ["Project", "Latest release/tag", "Release date", "Last commit", "Archived", "Open issues"],
            activity,
        )
        out += ["", f"### {category}: identity", ""]
        out += table(
            rows, ["Project", "Host", "Default branch", "Languages", "License (API-detected)"], identity
        )
        out.append("")
    out.append(END)
    return "\n".join(out)


def update_markdown(path: Path, block: str) -> None:
    text = path.read_text(encoding="utf-8")
    start, end = text.find(BEGIN), text.find(END)
    if start < 0 or end < start:
        raise ValueError(f"{path}: generated-block markers not found")
    path.write_text(text[:start] + block + text[end + len(END):], encoding="utf-8")


def parse_args() -> argparse.Namespace:
    docs = Path(__file__).resolve().parent.parent / "docs" / "references"
    parser = argparse.ArgumentParser(description="Collect repository metadata for the ecosystem research.")
    parser.add_argument("--json", type=Path, default=docs / "repositories.json", help="JSON output file")
    parser.add_argument("--markdown", type=Path, default=docs / "REPOSITORIES.md", help="Markdown file to refresh")
    parser.add_argument("--only", action="append", metavar="NAME", help="collect only this project (repeatable)")
    parser.add_argument("--languages", action="store_true", help="fetch GitHub language breakdowns (extra requests)")
    parser.add_argument("--render-only", action="store_true", help="rebuild the table from the JSON, no network")
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    token = os.environ.get("GITHUB_TOKEN") or None
    order = {name: i for i, (_, name, _, _) in enumerate(REPOSITORIES)}
    records: dict[str, dict[str, Any]] = {}
    try:
        if args.json.exists():
            for old in json.loads(args.json.read_text(encoding="utf-8"))["repositories"]:
                if old["name"] in order:
                    records[old["name"]] = old
    except (OSError, ValueError, KeyError) as exc:
        print(f"error: cannot read {args.json}: {exc}", file=sys.stderr)
        return 2

    failures = 0
    if not args.render_only:
        wanted = set(args.only or order)
        unknown = wanted - set(order)
        if unknown:
            print(f"error: unknown project(s): {', '.join(sorted(unknown))}", file=sys.stderr)
            return 2
        for entry in REPOSITORIES:
            name = entry[1]
            if name not in wanted:
                continue
            record = collect(entry, token, args.languages or bool(token))
            if record["error"]:
                failures += 1
                print(f"FAIL {name}: {record['error']}", file=sys.stderr)
                # Keep earlier good data; its collected_at shows its age.
                if records.get(name, {}).get("error", True) is None:
                    continue
            else:
                print(f"ok   {name}", file=sys.stderr)
            records[name] = record

    ordered = sorted(records.values(), key=lambda r: order[r["name"]])
    document = {
        "generator": "scripts/collect-repo-metadata.py",
        "generated_at": dt.datetime.now(dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "repositories": ordered,
    }
    try:
        if not args.render_only:
            args.json.parent.mkdir(parents=True, exist_ok=True)
            args.json.write_text(json.dumps(document, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
        if args.markdown.exists():
            update_markdown(args.markdown, render_markdown(ordered))
    except (OSError, ValueError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
