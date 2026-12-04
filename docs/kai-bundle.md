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
