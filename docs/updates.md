# Updates

Kai looks for a new version only when you ask:

- **Help → Check for updates…** (also linked from the *Version* help topic and
  the welcome screen);
- **Settings → General → Check now**;
- `kai version --check [--json]` (see [CLI](cli.md)).

When a newer version exists, the dialog also fetches its checksum list. The
check reads the list of releases of this repository on GitHub, over HTTPS,
through your system proxy. GitHub sees your IP address and the Kai version;
nothing else is sent. See [Privacy](privacy.md).

## What you see

When there is a newer version, the dialog shows its number and the release
notes, and offers:

- **Install** (or **Download**), depending on how Kai is installed. The file is
  checked against the release's `SHA256SUMS`; without a match nothing is
  offered or kept.

| Kai installed as | What happens on click |
|---|---|
| Windows installer | downloads the setup, then **Close Kai and install** opens it; the new Kai starts at the end |
| Windows portable zip | downloads the zip and opens its folder; your current folder is not touched |
| Linux AppImage | replaces the file (the previous one stays as `.old`), then offers **Restart now**. If the folder is read-only, the new file goes to Downloads |
| built from source / other | no button: only the notes and the release page |

Downloads go to `updates/<version>/` in Kai's data folder; what was not used is
removed on the next successful check.

- **Release page** — opens the download page in your browser.
- **Skip this version** — stops announcing it; a newer one shows up again.
  `kai version --check` ignores the skip: a script always gets the truth.

**Include betas** is on by default when the Kai you run is a beta, and off when
it is a stable release. A beta is also offered the final release of the same
version.

The skipped version and the last check are kept in `update-state.json` in your
config folder. They are not exported.
