# Screenshot

Kai captures the screen from the tray (**Screenshot**), from a global shortcut
or from the terminal. Nothing is uploaded; nothing captures on its own.

## Region capture

The screen is frozen first, then Kai covers it with the frozen image.

| Do | Keys / mouse |
|---|---|
| select | drag; handles resize, drag inside moves; Shift = square |
| nudge / resize | arrows / Shift+arrows |
| main action | **Enter** or double click (Settings: save, copy, both or Save as…) |
| copy / save / save as | Ctrl+C / Ctrl+S / Ctrl+Shift+S |
| clear the selection / cancel | right click / Esc |

### Drawing on it

| Tool | Key | Tool | Key |
|---|---|---|---|
| pencil | P | text | T |
| line | L | counter | N |
| arrow | A | pixelate | X |
| rectangle | R | blur | B |
| filled rectangle | F | invert | I |
| ellipse | E | pick a color | K |
| highlighter | M | color/thickness panel | Space |
| stamp (icons, Kai logo) | S | pin to screen | Ctrl+P |

A stamp is placed with a click (default size) or drawn with a drag. A **pinned**
capture stays on top: drag to move, wheel to zoom, Ctrl+wheel for opacity, Esc
or double click to close; it is not restored next time. **Open in default app**
saves the file (in your folder, or a temporary one) and opens it.

The chosen tool is highlighted and the pointer shows its icon. Press its key
again to go back to selecting (the magnifier only shows then, and with the
color picker). The mouse wheel changes the thickness; Shift keeps squares,
circles and 15° lines. Undo with Ctrl+Z, redo with Ctrl+Shift+Z or Ctrl+Y.
Pixelate and blur hide content from a casual look; to hide a secret for good
use the filled rectangle.

### Images

The image button opens a menu: paste from the clipboard (also Ctrl+V; a copied
image file works too), pick a file, choose the **frame** (original, 1:1, 4:3,
16:9, 9:16, circle) and resize (fit to selection, original size). The image
lands centered in the selection, selected: drag to move, drag a corner to
resize, wheel to scale, Delete to remove. The image covers its frame, cropped
from the center. Changing the frame with an image selected reframes that image;
with none, it applies to the next one.

### Text

With **T**, click and type in the box; Enter breaks the line, Ctrl+Enter or a
click elsewhere places it, Esc drops the change. A placed text stays editable:
drag it to move, click it (text tool) or double click it to edit, Delete removes
it. Font and size are in the bar under the tools (the wheel also changes the
size) and the color palette applies to the selected text.

Without a selection the action takes the whole screen. In **All screens** one
window covers each monitor and a selection can cross them. If saving fails the
image stays on screen so you can choose another place.

## Wayland

Kai asks the desktop portal (`xdg-desktop-portal`) for the image, so GNOME may
show a permission dialog. Apps cannot register global shortcuts there: create a
custom shortcut in your desktop that runs `kai screenshot gui` (Settings shows
the command with a copy button). In **Current screen** mode the screen is the
one you move the mouse over first. Without the portal, Kai says capture is
unavailable. Under WSLg capture is not supported.

## Terminal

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

Exit codes: `0` saved or copied, `1` cancelled, `2` wrong usage, `3` capture
not available, `4` could not save. If Kai is closed it starts in the tray.

## Where it saves

**Settings → Screenshot**. The folder starts empty: Kai asks the first time it
saves and remembers it. The file name is a pattern (`%Y %m %d %H %M %S`,
`{mode}`, `{screen}`, `{w}`, `{h}`; `/` makes subfolders). In **All screens**,
areas with no monitor are transparent in PNG and black in JPG.

## Shortcuts

No global shortcut is set by default; set them in **Settings → Screenshot**.
PrintScreen can be bound by pressing it in the field. On Windows, turn off
"Use the Print screen key to open screen capture" first.
A shortcut already taken by the system shows **In use by the system**.

## Capture text (OCR)

**Capture text** (tray, command palette or its own shortcut): drag over the
text and release. The text goes to the clipboard and a notification shows what
was copied, even with notifications off. In a normal capture, the **Copy text**
button (Ctrl+T) reads the selection.

Recognition runs on your machine. Windows uses its built-in OCR with your
profile languages; Linux needs `tesseract` installed (Portuguese and English
are used when present). What you covered or blurred is not read.

## Where it works

| Session | Capture | Global shortcut |
|---|---|---|
| Windows | yes | yes |
| Linux, X11 | yes | yes |
| Linux, Wayland | yes, through the portal | use a desktop shortcut |
| WSLg | no | no |
