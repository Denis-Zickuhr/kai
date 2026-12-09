# Terminal actions

A command can offer buttons from its own output. A line like

```
[KAI:run Approve|echo approved]
```

leaves the Output and becomes a button in the **Actions** box, in the bottom-right corner of the Output. Nothing
runs until you click it.

| Marker | Click |
|---|---|
| `[KAI:run Label\|command]` | runs the command in a new output, in the folder and environment of the command that printed it |
| `[KAI:link Label\|target]` | opens an `http(s)` URL, a `mailto:` or a file or folder (relative paths start at the command's working directory) |
| `[KAI:copy Label\|text]` | copies the text |
| `[KAI:send Label\|reply]` | types the reply (plus Enter) into the process that printed it, while it is running |

A reply is **ephemeral**: once you answer (clicking it or typing in the Output), it leaves along with the other replies,
and when the process ends every reply is gone. `[KAI:send:keep …]` stays while the process runs, for a prompt you answer
many times. `run`, `link` and `copy` stay; `[KAI:run:once …]` (also `link:once`, `copy:once`) disappears after a click,
together with the other ephemeral actions of that command, which suits an Approve / Reject choice.

`{?Name}` in a value adds a small text box above the button, e.g. `[KAI:send Answer|{?Name}]`; Enter in the box clicks the
button. `{?Name=a,b,c}` shows up to three **chips** instead; write `value::Label` to show a label and use the value
(`{?Env=dev::Development,prod::Production}`). When it is the only thing to fill in, clicking a chip runs the action;
otherwise the chip is selected and the button runs it. An [auto-reply](responders.md) can also show up here as a button.

In the command field, **Ctrl+Space** lists these markers and the variables.

- One marker per line; the label comes first, then `|`, then the value. `{{variables}}` are filled in as in any command.
  Square brackets inside the value are fine (`[ -f a ]`); an unclosed or unknown marker stays as plain text.
- It is **off by default**: turn on **Terminal actions** in the command's Advanced tab (`terminal_actions: true`). Output of
  a command without it never becomes buttons, so a file or a response that happens to contain a marker cannot add one. Hover a
  button to see what it will do.
- An action from a **hook** that has the option on shows in the same box as `Label (hook Name)`.
- The same marker printed twice is one button. Buttons clear when the command runs again.
- Not for interactive terminals or KIP commands; KIP is the way to build full screens.

See `sample/hooks-actions` to try it.
