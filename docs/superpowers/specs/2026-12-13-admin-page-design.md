# Admin page design

## Why
Adding or fixing an overlay means hand-editing `overlays.json` (or asking Claude), and the keypad grid is
pixel edges measured by eye. A setup page served by the existing server removes both.

## Goals
- Used in a browser **on the Mac** (mouse, big screen), not on the phone.
- Game list with add and edit.
- Card image with the 4 column / 5 row grid edges drawn over it, draggable.
- "Suggest grid": the ink-profile measurement used so far (find gaps between printed keys), as a start.
- Fields: titles, card URL (and P2 URL), image (local), side-button names, blank-key labels.
- Preview of the crop the phone will show.
- Save writes `overlays.json`; the existing watcher then pushes `{"overlays":"changed"}` to phones.

## Non-goals
- Live phone updates while dragging (phones update on Save).
- Editing from the phone. Multi-user or auth beyond the localhost check.
- Deleting cached images, editing OpenEmu bindings.

## Constraints
- Stdlib-only Python server, plain HTML/JS page, no build step (matches the project).
- The server listens on the LAN: **saves are accepted only from 127.0.0.1/::1**. Other clients may load the
  page read-only; their saves get 403.
- Save validates the JSON shape (titles list of strings, grid: 4 ascending cols and 5 ascending rows,
  url http(s), side/labels strings) and writes atomically. Keeps unknown fields and `default_grid`.

## Approaches
- **Chosen: `admin.html` served by the existing server + `POST /admin/save`.** Reuses the server, the
  watcher and the phone push; nothing new to install or run.
- Edit mode inside the phone page: rejected, a mouse tool crammed onto a phone the user won't use it on.
- Separate desktop app: rejected, another install and process while the server already exists.

## Decided by Claude (user approved the sketch)
- Grid edges are stored in image pixels (as today). A game without a grid shows `default_grid` scaled; it
  is only written as `grid` once the user changes it or presses Suggest.
- Suggest runs in the browser (canvas pixel data): background colour = most common colour in the card's
  keypad area; ink = pixels far from it; edges = middle of the low-ink gaps closest to the default grid.
- A new game's card is fetched by the server on save (existing downloader); the editor shows the URL
  image directly until then. Cross-origin canvas reads need the cached copy, so Suggest is enabled once
  the server has the image.
- Admin link is not added to the phone page.
