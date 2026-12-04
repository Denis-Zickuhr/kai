# Updates

Kai looks for a new version only when you ask:

- **Help → Check for updates…** (also linked from the *Version* help topic and
  the welcome screen);
- **Settings → General → Check now**;
- `kai version --check [--json]` (see [CLI](cli.md)).

The check reads the list of releases of this repository on GitHub, over HTTPS,
through your system proxy. GitHub sees your IP address and the Kai version;
nothing else is sent. See [Privacy](privacy.md).

## What you see

When there is a newer version, the dialog shows its number and the release
notes, and offers:

- **Release page** — opens the download page in your browser.
- **Skip this version** — stops announcing it; a newer one shows up again.
  `kai version --check` ignores the skip: a script always gets the truth.

**Include betas** is on by default when the Kai you run is a beta, and off when
it is a stable release. A beta is also offered the final release of the same
version.

The skipped version and the last check are kept in `update-state.json` in your
config folder. They are not exported.
