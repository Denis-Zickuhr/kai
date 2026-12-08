# Hooks & Actions

Import this folder (**File → Import Project**) and run the commands in order.
They show the **Actions** box that appears in the bottom-right corner of the Output.

| Command | What to see |
|---|---|
| 1. Actions: run, link, copy | The `[KAI:...]` lines vanish from the output and become buttons. *Open the report* opens the file, *Copy the checksum* fills the clipboard, *Say hello* runs a command in a new output |
| 2. Approve or reject | Choices from the script itself; nothing runs until a button is clicked, and picking one removes all three (`run:once`) |
| 3. Actions with variables | `{{TARGET}}` is filled in the button's command and text, like in any command |
| 4. Hooks + actions | Hooks box (Preflight, Notify, cleanup) and Actions box together; actions from hooks read `Label (hook Name)` |
| 5. Marker in pieces | A marker written in three chunks still gives one button |
| 6. Reply to the terminal | *Yes*/*No* answer the question and leave; the next one takes an optional note (empty is just Enter). *Say hi* and *Leave* are `send:keep`: they stay until the command ends |
| 7. Actions with text boxes | Boxes above the buttons (Enter clicks the button): two for *Send my data*, one each for run, copy and link |
| 8. Hook that asks for a reply | The buttons, marked `(hook Ask the version)`, answer the hook; the main command runs afterwards |
| 10. Choice chips | Clicking *dev*, *staging* or *prod* answers at once; in the second question the chip is selected and the button sends it with the ticket |
| 11. Responders as actions | No markers in the script: the buttons appear when the prompts match the command's auto-replies |
| 12. Responder on an arrow menu | *Pick production* presses ↓ ↓ Enter in the menu |
| 9. Markers ignored | Same markers, but the option is off: they stay as plain text |

Syntax (one marker per line, inside the command's output):

```
[KAI:run Label|command]
[KAI:link Label|https://… or a file path]
[KAI:copy Label|text]
[KAI:send Label|reply to the running process]
```

Replies leave once answered. `send:keep` stays; `run:once` / `link:once` / `copy:once` leave after a click.

`{?Name}` in any value adds a text box above the button; `{?Name=a,b,c}` adds up to three chips.

Turn it on per command in **Edit → Advanced → Terminal actions**, or `terminal_actions: true` in `kai.yml`.
