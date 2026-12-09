# Auto-replies

An **auto-reply** (auto-responder) answers a prompt in a command's output **for you**: when the output matches a pattern, Kai types the response into the command's input. Use it for tools that ask *Continue? [y/N]* and have no flag to skip it. Add them in the command editor's **Auto-replies** tab.

## Fields

|   |   |
|---|---|
| **Name** | required — a responder without a name is neither saved nor activated |
| **Enabled** | switch one off without deleting it |
| **Condition (regex)** | a regular expression tested against the output; captured groups are available as `\1`, `\2`… |
| **Response** | the text sent, as if you had typed it. Use `\1` to reuse a captured group and `{{VAR}}` to interpolate variables |
| **Limit triggers** / **Max triggers** | fire at most N times per run, so a repeated prompt can't loop forever |

## Example

```
Condition: Type the name of the database \((\w+)\) to confirm:
Response:  \1
```

Every automatic answer is echoed in the output so you can see who typed it.

## Good to know

- It reads the live output, so it works with background commands too.
- Not available on [KIP](kip.md) commands (the program already talks to Kai through the protocol).
- In [kai.yml](kai-yml.md) they are the `responders` list.

**Show as action** (`as_action: true`): nothing is sent by itself. When the pattern matches, a button with the responder's
name appears in the [Actions box](terminal-actions.md) and clicking it sends the response. The response may use
`{?Name}` (text box) or `{?Name=a,b,c}` (up to three chips, each optionally `value::Label`). The command needs no markers in its output.

**Keys**, for arrow menus: `{down}`, `{up}`, `{left}`, `{right}`, `{space}`, `{tab}`, `{esc}`, `{enter}`; `{down:3}` repeats.
A response with keys sends exactly those, so end it with `{enter}`. The editor's **Insert** menu writes any of this, and
**Test** shows what a sample output would get back. The pattern ignores terminal colors.
