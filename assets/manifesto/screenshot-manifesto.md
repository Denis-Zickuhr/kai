# Kai Screenshot manifesto: what the screenshot client is and what an agent can do with it

Kai has a light screenshot client (region capture with drawing tools, whole screen, text capture/OCR). It is for the **person at the
keyboard**. Read this before answering questions about it or before writing commands that call it.

## 1. What an agent can and cannot do

1. **No MCP or chat tool takes a screenshot.** Capturing needs the user to choose the area on screen, so an agent never sees a screen
   unless the user hands it a file.
2. The capture settings (shortcuts, folder, file name pattern, format, quality, delay, history) live in `settings.json` under
   `screenshot` and are **not** reachable through `kai_settings_*`. Tell the user where to change them: **Settings → Screenshot**.
3. A command in a `kai.yml` **can** call the capture from the terminal (§3). That is the supported way to automate it.
4. Captures stay on the machine: nothing is uploaded, nothing captures on its own, and no global shortcut is set by default.

## 2. Ways to start a capture

| From | How |
|---|---|
| Tray | **Screenshot** submenu: region, current screen, full, text capture; recent captures are listed there |
| Global shortcut | set per mode in Settings → Screenshot (PrintScreen can be bound by pressing it). Wayland has no app-level global shortcuts: use a desktop shortcut that runs `kai screenshot gui` |
| Command palette | the capture entries |
| Terminal | `kai screenshot ...` (§3) |

Region capture freezes the screen first. Enter or double click does the main action (save, copy, both or Save as…, per setting);
Ctrl+C copies, Ctrl+S saves, Esc cancels, right click clears the selection. Drawing tools: pencil, line, arrow, rectangle, filled
rectangle, ellipse, highlighter, stamp, text, counter, pixelate, blur, invert, color picker; a capture can be pinned on screen.
Pixelate and blur only hide content from a casual look: to hide a secret use the filled rectangle.

**Capture text (OCR)** copies the recognized text of the dragged area to the clipboard. Recognition runs locally (Windows built-in
OCR; Linux needs `tesseract`).

## 3. From the terminal (what a command can call)

```
kai screenshot [gui] [--current|--all]      pick a region
kai screenshot screen [--screen <n|name>]   the screen under the mouse (or that one)
kai screenshot full                         every screen in one image
kai screenshot last [--json]                the last saved capture
  --delay <s>        wait before capturing
  --path <file|dir>  where to save
  -c, --clipboard    copy (without --path: only copy)
  --raw              the PNG on stdout:  kai screenshot full --raw > a.png
  --format png|jpg
```

Exit codes: `0` saved or copied, `1` cancelled, `2` wrong usage, `3` capture not available, `4` could not save. If Kai is closed it
starts in the tray. `region` modes need the user to drag; `screen`, `full` and `last` do not.

A useful pattern in a `kai.yml`: a command that runs `kai screenshot full --path ./shots`, and a `terminal_actions` line that opens
the result: `echo "[KAI:link Open the capture|$(kai screenshot last)]"` (see the kai manifesto, §9.6).

## 4. Where it works

| Session | Capture | Global shortcut |
|---|---|---|
| Windows | yes | yes |
| Linux, X11 | yes | yes |
| Linux, Wayland | yes, through the desktop portal (may ask permission) | use a desktop shortcut |
| WSLg | no | no |

## 5. Checklist for an answer about screenshots

- [ ] Did not promise a capture the agent cannot make; pointed to Settings → Screenshot or `kai screenshot`.
- [ ] For automation used `screen`/`full`/`last` (no dragging) and handled the exit codes.
- [ ] Never put the path of a capture somewhere public without saying so: captures can show secrets.
