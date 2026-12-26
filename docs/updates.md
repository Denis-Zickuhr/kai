# Updates

Kai looks for a new version when you ask:

- **Help → Check for updates…** (also linked from the *Version* help topic and
  the welcome screen);
- **Settings → General → Check now**;
- `kai version --check [--json]` (see [CLI](cli.md)).

When a newer version exists, the dialog also fetches its checksum list. The
check reads the list of releases of this repository on GitHub, over HTTPS,
through your system proxy. GitHub sees your IP address and the Kai version;
nothing else is sent. See [Privacy](privacy.md).

## Automatic check (off by default)

**Settings → General → Check automatically** makes Kai look once a day (the
first time a minute after it starts). When there is a newer version, the tray
icon gets a dot and its menu an **Update available** item; a notification shows
only if notifications are on. It never opens a window, downloads or installs
anything on its own. Importing a settings file never turns it on.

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

## Integrity

The releases are not code-signed. What Kai checks before offering **Install**:

1. `SHA256SUMS.sig`, an **ed25519** signature of the release's `SHA256SUMS`,
   against the public key built into Kai (`src/engine/update-signing-key.h`);
2. the SHA-256 of the downloaded file against that list.

A release without a valid signature gets no button, only the release page.

### The signing key (maintainer)

The private key is a PEM file that only the maintainer has
(`~/kai-update-signing-key.pem` by default). `packaging/release.py` asks for it
and signs with `packaging/sign-checksums.sh`, which refuses a key that does not
match the one in the source. Keep a backup. If it is lost or replaced, the
versions already installed cannot verify the next release: users download once
by hand.

The skipped version and the last check are kept in `update-state.json` in your
config folder. They are not exported.

## What's new

After a version bump, the next time you open the window it shows **What's new**, with a Help link per item. Close it with the `x`; reopen it from *Help*. The last version seen is kept in `boot-state.json` in the config folder.
