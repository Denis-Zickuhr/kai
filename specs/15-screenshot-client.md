# 15 — Screenshot client

Shipped in 1.1.0. The design history is in
`planning/1.1.0-screenshot-client.md`; this is what exists in the code. User
documentation: `docs/screenshot.md`.

## Layers

| Layer | Files | Contents |
|---|---|---|
| core | `screenshot-settings`, `screenshot-filename`, `screenshot-history`, `virtual-desktop-layout`, `capture-selection` | pure data and geometry |
| engine/screenshot | `session-detect`, `capture-backend` (QScreen, portal, fake), `portal-response`, `annotation-document`, `annotation-renderer`, `image-export-job`, `text-recognizer` | capture, drawing, encoding, OCR |
| ui/features/screenshot | `screenshot-controller`, `capture-session`, `capture-overlay`, `capture-toolbar`, `stamp-picker-popup`, `stamps`, `pin-window` | one overlay per screen |
| cli | `cli-screenshot-verb` | `kai screenshot` over IPC |

## Rules

- One entry point: `ScreenshotController::start`, one capture at a time.
- Coordinates are the **canvas**: physical pixels of every captured screen.
- Only the grab runs on the GUI thread; composing, encoding and writing run in
  a worker. The portal is asynchronous.
- Overlay and exported file are painted by the same renderer.
- OCR reads the annotated selection (covered content stays covered), pipes the
  PNG to the system engine's stdin and writes nothing to disk.
- Buffers are released when the capture ends; pinned windows keep their own
  image until closed.
- Backend per session type (never per Qt platform): X11 and Windows use
  `grabWindow`, Wayland uses `xdg-desktop-portal`, WSLg and offscreen are
  unavailable.
- `KAI_SCREENSHOT_FAKE_IMAGE` / `KAI_SCREENSHOT_FAKE_SCREENS` replace the
  screens (tests, development).
