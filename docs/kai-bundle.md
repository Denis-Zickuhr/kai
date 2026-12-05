# Project folders (`.kai`)

A project can be a single `kai.yml` or a **project folder** that spreads the
same content over several files. Requires Kai 1.1.

```
my-repo/
├── api.kai/              the project folder (any name ending in .kai, or just .kai)
│   ├── kai.yml           manifest (required)
│   └── commands/         one subdirectory = one Kai folder
│       ├── deploy.yml
│       └── Dev/
│           ├── _folder.yml
│           └── start-server.yml
└── src/
```

It is not a new format: Kai joins the files into the same `kai.yml` it already
reads ([format](kai-yml.md)).

## The manifest

The same keys as `kai.yml`, plus:

| Key | Meaning |
|---|---|
| `format: 2` | layout version |
| `root: ".."` | project root (`PROJECT_PATH`), relative to the folder. Default `".."`; `"."` for a self-contained folder you send to someone |

## `commands/`

A file holds one command (the command at the top of the file) or several
(`commands:`). The directory is the Kai folder, so **`folder:` is not allowed**
here. The file name means nothing: a command is identified by folder + `name`.
The same name twice in a folder is an error.

`_folder.yml` describes the folder of its directory (`icon`, `cli_path`,
`cli_description`, `env_vars`, `secret_env_keys`, `http_defaults`, `actions`,
`order`, `hooks`, `inherit_hooks`). Define a folder there or in the
manifest's `folders:`, not both.

Hidden files, symbolic links and files that are not `.yml` are ignored.

## Code and bodies in their own files

```yaml
name: "Report"
type: "command"
language: "python"
command_file: "report.py"      # relative to this .yml
```

```yaml
http_config:
  method: "POST"
  body_type: "json"
  body_file: "create-user.json"
```

The file is read on import and sync; editing it does not change Kai until you
sync (the amber dot shows it). **Sync Kai → File** writes the code back to the
same file; a new Python, Node or PHP command gets its own file (shell stays in
the YAML; `layout: {scripts: "inline"}` keeps everything inline). With
`body_type: "file"`, `body_file` keeps its usual meaning (bytes to upload).

## Assets

`assets/` holds any file. Refer to it with `asset:<path inside assets/>` in
`icon` (command, folder, note, collection), in a multipart file field and in a
`body_type: "file"` body; in command text use `{{KAI_ASSETS}}/x.png`. The
manifest's `logo: "assets/logo.svg"` shows in the import dialog.

A reference never leaves `assets/` (no `..`, no absolute path, no link out):
`kai validate` reports it and the request is refused. A missing icon falls back
to the default. Icons are limited to 512 KB. When you edit an item of a project
folder, the icon picker has a **Project assets** tab and offers to copy an
outside image there.

If the folder has its own `README.md`, it is the documentation of the project
folder; otherwise the repository's.

## Collections and notes

```
collections/
├── Servers.yml          schema + entries (or entries_file: "Servers.csv")
├── Servers.csv          header = field names
└── Dev/…                subdirectory = Kai folder
notes/
└── Dev/Release steps.md one file per note (md, txt, json, yml, xml)
```

Only collections marked **Part of the project** (collection editor) and notes
that are not local travel; the others stay in your Kai. Secret fields are
written empty, and your local values stay when you sync back. A CSV without a
`.yml` gets its schema from the header (first column `key`, second `value`,
the rest `text`). A note's icon, order and visibility live in `_notes.yml` of
its directory. A single `kai.yml` keeps the old rule: its sync never writes
collections.

## Sending, receiving and converting

- **File → Export…** with a folder or command: format **Project folder (.kai)**
  or **Single file (.kai.zip)**. *Bring files into the project* copies
  `file:` icons, upload files and binary bodies into `assets/` and rewrites
  them as `asset:`; missing files are listed, not fatal. The exported folder is
  self-contained (`root: "."`).
- To receive one: **File → Import** (the folder, or the `.kai.zip`), or drag it
  onto the Kai window. A zip is extracted to a folder you choose first; Kai
  never runs anything from inside it, and refuses entries that would leave that
  folder, links and oversized archives.
- On a project folder (right click): **Convert to project folder (.kai)…**,
  **Join into a kai.yml…** (the `.kai` folder is renamed to `.bak`, nothing is
  deleted) and **Bring files into the project…**.
- Terminal: `kai init --bundle`, `kai convert --bundle [dir]`.

## Variables

| Variable | Value |
|---|---|
| `{{PROJECT_PATH}}` | project root |
| `{{KAI_BUNDLE}}` | the `.kai` folder (empty in a single-file project) |
| `{{KAI_ASSETS}}` | `{{KAI_BUNDLE}}/assets` |

## Using it

- Import: **File → Import → Project folder…** on the repository or on the
  `.kai` folder; `kai import .` or `kai import api.kai`.
- Terminal: inside the repository, `kai <cli_path> <command>`. With several
  `.kai` folders in one directory, each needs its own `cli_path`.
- Check: `kai validate api.kai` reports file and line.
- If a directory has a loose `kai.yml` **and** a `.kai` folder, the folder wins.

## Sync

The same manual **Sync File → Kai** and **Sync Kai → File** of a single file,
and the same amber dot when something changed.

**Kai → File** writes only what changed:

- each item goes back to the file it came from (a file with several commands
  stays one file); a new command gets `commands/<folder>/<name>.yml`
  (`-2` when the name is taken, ignoring case);
- a file whose content is the same is not touched, so your comments stay;
- a file is deleted only if Kai read it as an item in the last sync or import
  and it has no item left. `assets/`, `README.md` and unknown files are never
  touched;
- when the folder changed since the last sync, or something would be deleted,
  Kai asks first and lists the files;
- if one file cannot be written, the sync is not recorded.

A broken file blocks the sync in both directions until it is fixed. A folder
whose name cannot be a directory is kept in the manifest.
