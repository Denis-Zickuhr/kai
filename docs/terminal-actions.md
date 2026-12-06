# Terminal actions

A command can offer buttons from its own output. A line like

```
[KAI:run Approve|echo approved]
```

leaves the Output and becomes a button in the **Actions** box, in the corner of the Output under the Hooks box. Nothing
runs until you click it.

| Marker | Click |
|---|---|
| `[KAI:run Label\|command]` | runs the command in a new output, in the folder and environment of the command that printed it |
| `[KAI:link Label\|target]` | opens an `http(s)` URL, a `mailto:` or a file or folder (relative paths start at the command's working directory) |
| `[KAI:copy Label\|text]` | copies the text |

- One marker per line; the label comes first, then `|`, then the value. `{{variables}}` are filled in as in any command.
  Square brackets inside the value are fine (`[ -f a ]`); an unclosed or unknown marker stays as plain text.
- It is **off by default**: turn on **Terminal actions** in the command's Advanced tab (`terminal_actions: true`). Output of
  a command without it never becomes buttons, so a file or a response that happens to contain a marker cannot add one. Hover a
  button to see what it will do.
- An action from a **hook** that has the option on shows in the same box as `Label (hook Name)`.
- The same marker printed twice is one button. Buttons clear when the command runs again.
- Not for interactive terminals or KIP commands; KIP is the way to build full screens.

See `sample/hooks-actions` to try it.
