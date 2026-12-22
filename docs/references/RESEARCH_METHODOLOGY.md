# Research Methodology

## 1. Goal

Collect verifiable facts about Linux screen capture software, and keep them separate from opinions and from design decisions.

## 2. Date and scope

- Research date: 2026-12-22.
- 27 applications, plus libraries, protocols, and portal backends.
- Selection: the required project list, plus three maintained tools found during the search: GPU Screen Recorder, wl-screenrec, and Satty.

## 3. Source priority

1. Source code and build files on the default branch.
2. Protocol specifications and official API documentation.
3. README files, manual pages, and release notes.
4. Official project blogs and announcements.
5. Hosting APIs for dates, releases, and licenses.

Third-party articles were not used as evidence. The Arch Linux wiki was read once as a cross-check of the portal backend table. It is not cited as a source.

## 4. Procedure

```mermaid
flowchart LR
    A[Collect metadata] --> B[Fetch primary sources]
    B --> C[Extract facts]
    C --> D{Confirmed?}
    D -->|Yes| E[Write with a citation]
    D -->|No| F[Mark as Not verified]
    E --> G[Spot-check]
    F --> G
```

1. Run `scripts/collect-repo-metadata.py`.
2. Fetch README, build, and source files through raw file URLs. No repository was cloned.
3. Read the capture, encoding, and synchronization files of the main projects.
4. Record each fact with its source.
5. Compare selected statements with the sources again.

## 5. Labels

| Label | Meaning |
| --- | --- |
| Citation number | Supported by the listed source |
| Not verified | No fetched source confirms the statement |
| Unknown | Same meaning, used in matrices |
| None found | No sign in the inspected files |
| Analysis | Reasoning by the author |

## 6. Limits

- No application was installed, built, or tested.
- No benchmark was run.
- Most citations point to the default branch, which can change after the research date.
- Default branches can contain code that is not in a release. SimpleScreenRecorder is an example: its PipeWire code is newer than its last tag.
- Feature cells depend on the files that were read. A missing feature in a README is not proof of absence.
- Issue counts on GitHub include pull requests.

Sources that could not be read:

| Source | Problem | Effect |
| --- | --- | --- |
| lxde.org | No answer | LXDE status is not verified |
| GPU Screen Recorder commit log | Anti-bot challenge, not bypassed | Commit dates are not verified |
| Kazam on Launchpad | Not examined | Data comes from a fork |

## 7. How to repeat the research

```bash
# Uses about 30 of the 60 anonymous GitHub API requests per hour
python3 scripts/collect-repo-metadata.py

# Optional: higher limit and language breakdowns
GITHUB_TOKEN=... python3 scripts/collect-repo-metadata.py

# One project only
python3 scripts/collect-repo-metadata.py --only Flameshot

# Rebuild the tables from the stored JSON without network access
python3 scripts/collect-repo-metadata.py --render-only
```

The script needs only the Python 3 standard library. It sends a generic User-Agent and no project or user data. When a request fails, it keeps the earlier record, and `collected_at` shows its age. The exit status is 1 if any repository failed.

## 8. Checklist before a major release

1. Run the script and review the difference in `repositories.json`.
2. Look for projects that changed to archived, or that have no commit for one year.
3. Check the versions of the Screenshot and ScreenCast portals.
4. Read the backend `.portal` files again, mainly xapp, lxqt, and wlr.
5. Check whether `ext-image-copy-capture-v1` left the testing phase.
6. Check the X11 plans of GNOME, KDE, and Xfce.
7. Search for new projects.
8. Update the research date and the status section in the project documentation.
9. Profiles in the ecosystem analysis are not generated. Update them by hand.

## 9. Independence

Popularity is not an argument for an architecture. Star counts are stored in the raw data but are not used in any ranking.
