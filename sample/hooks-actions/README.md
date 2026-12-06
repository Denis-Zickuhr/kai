# Hooks & Actions

Import this folder (**File → Import Project**) and run the commands in order.
They show the **Actions** box that appears over the Output next to the Hooks box.

| Command | What to see |
|---|---|
| 1. Actions: run, link, copy | The `[KAI:...]` lines vanish from the output and become buttons. *Open the report* opens the file, *Copy the checksum* fills the clipboard, *Say hello* runs a command in a new output |
| 2. Approve or reject | Choices from the script itself; nothing runs until a button is clicked |
| 3. Actions with variables | `{{TARGET}}` is filled in the button's command and text, like in any command |
| 4. Hooks + actions | Hooks box (Preflight, Notify, cleanup) and Actions box together; actions from hooks read `Label (hook Name)` |
| 5. Marker in pieces | A marker written in three chunks still gives one button |
| 6. Markers ignored | Same markers, but the option is off: they stay as plain text |

Syntax (one marker per line, inside the command's output):

```
[KAI:run Label|command]
[KAI:link Label|https://… or a file path]
[KAI:copy Label|text]
```

Turn it on per command in **Edit → Advanced → Terminal actions**, or `terminal_actions: true` in `kai.yml`.
