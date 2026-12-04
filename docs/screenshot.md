# Screenshot

Kai captures the screen from the tray (**Screenshot**), from a global shortcut
or from the terminal. Nothing is uploaded; nothing captures on its own.

## Terminal

```
kai screenshot screen [--screen <n|name>]   the screen under the mouse (or that one)
kai screenshot full                         every screen in one image
kai screenshot last [--json]                the last saved capture
  --delay <s>        wait before capturing
  --path <file|dir>  where to save
  -c, --clipboard    copy (without --path: only copy)
  --raw              the PNG on stdout:  kai screenshot full --raw > a.png
  --format png|jpg
```

Exit codes: `0` saved or copied, `1` cancelled, `2` wrong usage, `3` capture
not available, `4` could not save. If Kai is closed it starts in the tray.

## Where it saves

**Settings → Screenshot**. The folder starts empty: Kai asks the first time it
saves and remembers it. The file name is a pattern (`%Y %m %d %H %M %S`,
`{mode}`, `{screen}`, `{w}`, `{h}`; `/` makes subfolders). In **All screens**,
areas with no monitor are transparent in PNG and black in JPG.

## Shortcuts

No global shortcut is set by default; set them in **Settings → Screenshot**.
A shortcut already taken by the system shows **In use by the system**.

## Where it works

| Session | Capture | Global shortcut |
|---|---|---|
| Windows | yes | yes |
| Linux, X11 | yes | yes |
| Linux, Wayland | not yet | use a desktop shortcut |
| WSLg | no | no |
