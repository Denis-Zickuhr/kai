# Settings

Menu **Settings**. Pages are grouped in a tree (*Application*, *Appearance*, *Command tree*, *Output*, *Shortcuts*, *Execution*, *Screenshot*, *Integrations*, *Data*) with a search (`Ctrl+F`) that also finds the text of the controls, ignoring case and accents. The pages of one group share a single scrolling sheet, each under its own title; clicking an item jumps to it and the tree follows the scroll. Switching pages keeps what you changed. **Apply** saves and keeps the window open, **OK** saves and closes, **Cancel** (or `Esc`, or the close button) discards what was not applied, and **Reset** reverts only the current page. The `?` button opens the help for the page. The window remembers its size, position, open groups and last page. The **Storage** page is the exception: its actions are immediate. Scrolling over a list, switch or number field only scrolls the page: the mouse wheel never changes a value.

|   |   |
|---|---|
| **Application** | *System*: interface language (restart to translate the whole window) and start Kai with the system. *Window*: how it opens (fixed size, remember, maximized, fullscreen), start visible, hide on focus loss. *Documents*: load remote images. *Updates*: check automatically, include betas, check now — see [Updates](updates.md). *Notifications*: the master switch and one per event — see [Notifications & logs](notifications.md). |
| **Appearance** | *Theme and style*: the [theme](themes.md), *Import theme…*, density and corners. *Panels*: restore the [layout](layout.md) and the panel grid. *Action bars*: where each button group goes. |
| **Command tree** | *Behavior*: smart focus (selecting a command brings its Output; a folder, its Document), inline row actions and show hidden commands. *Look*: style, connector lines, folder tab position and width, background image and opacity. *Identification*: command and item badges. |
| **Output** | *Display*: line numbers, wrapping, timestamps, compact output, follow new lines and font size (the same options as the Output menu). *Tabs*: position and hide finished unfocused outputs. |
| **Shortcuts** | *Global*: show/hide, palette and [AI chat](ai.md). *In the app*: searchable table of every action — see [Keyboard shortcuts](shortcuts.md). |
| **Execution** | *Processes and log*: graceful stop timeout and max log size per command. *Languages*: Python, Node and PHP interpreters — see [Languages](languages.md). *Execution Profiles* — see [Terminals & WSL](terminal-targets-wsl.md). *Global actions*. *KIP*: wait times, remembered answers, Details on failure and window size — see [KIP](kip.md). |
| **Screenshot** | *Capture* (on/off, mode, delay), *Shortcuts*, *Saving* (folder, name, format, what happens next) and *Editor* (annotation and interface) — see [Screenshot](screenshot.md). |
| **Integrations** | *AI › Providers* (kept in `ai.json`, never exported), *AI › Assistant* (steps, instructions, history), *AI › MCP bridge* — see [AI assistant](ai.md). *Store*. |
| **Data** | *Storage*: commands, folders, collections and notes in one filterable table, with bulk duplicate and delete. Deleting a folder moves its contents up one level. Applies immediately. |

From the tray menu, **Settings**, **Import** and **Quick run** open by themselves — the main window stays hidden. **Logs** and **Notifications** are panels of the window, so they bring it up.

## Where things are stored

Settings, commands, collections, history and notifications are JSON files in your user config folder (`~/.config/kai/` on Linux, `%APPDATA%\Kai\` on Windows). AI providers (with their keys) are in `ai.json` (mode `0600`) and the chats in `ai-conversations/` — neither is ever exported or synced. A corrupted file is restored from an automatic backup and Kai tells you. Themes live in `themes/` there.

## Compact density and borders

**Appearance → Theme and style**: **Compact** also flattens the window (a thin margin, no gaps or rounded panels), like the
Terminal perspective, and hides the status bar. **No borders** removes panel frames and dividers, in either density. New installs start comfortable, without
borders and with soft corners; existing ones keep their borders.
