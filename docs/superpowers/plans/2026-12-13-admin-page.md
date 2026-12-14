# Admin Page Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A Mac-side setup page to add/edit games in `overlays.json`, with a draggable keypad grid, a suggest-grid button and a phone-crop preview.

**Architecture:** `admin.html` served by the existing `server.py`; the server gains a raw JSON endpoint, a localhost-only `POST /admin/save` with validation and atomic write. The existing overlay watcher pushes the change to phones.

**Tech Stack:** Python 3 stdlib (`unittest`), plain HTML/JS/SVG, no build step.

**Spec:** `docs/superpowers/specs/2026-12-13-admin-page-design.md`

## Global Constraints
- Saves accepted only from `127.0.0.1` / `::1`; others get 403.
- No new dependencies. Run Python with `-I`.
- Grid: `cols` 4 ascending ints, `rows` 5 ascending ints, image pixels.

## Review Focus
- Save from the LAN (phone's IP) → 403, file unchanged. (Task 1 test)
- Malformed body / non-ascending grid / non-http url → 400 with messages, file unchanged. (Task 1 tests)
- Unknown fields and `default_grid`, `_comment` survive a save. (Task 1 test)
- A url-only game is saved without an `image` field being invented. (Task 1 test; admin uses the raw JSON)
- New game whose card isn't cached yet: editor still shows it; Suggest disabled until cached. (Task 2, manual)

---

### Task 1: Server endpoints

**Files:** Modify `server.py`; Create `tests/test_admin.py`

**Interfaces — Produces:**
- `validate_db(db: dict) -> list[str]` (empty = valid)
- `write_overlays(db: dict) -> None` (atomic, indent 2, trailing newline)
- `GET /admin` → `admin.html`; `GET /admin/overlays.json` → raw file (no url→image resolution)
- `POST /admin/save` body = whole DB JSON → `200 {"ok": true}` | `400 {"errors": [...]}` | `403`

- [ ] Tests: `test_valid_db_passes`, `test_rejects_bad_grid` (3 cols; descending rows), `test_rejects_bad_url` (`ftp://x`), `test_rejects_titles_not_list`, `test_save_keeps_unknown_fields`, `test_post_from_lan_forbidden` (handler with client_address `192.168.1.96`), `test_post_localhost_writes` (temp OVERLAY_JSON).
- [ ] Run `python3 -I -m unittest tests/test_admin.py` → FAIL.
- [ ] Implement; body limit 1 MB.
- [ ] Run → PASS. Commit.

### Task 2: admin.html

**Files:** Create `admin.html`; Modify `server.py` static whitelist (in Task 1), `README.md` (Overlays section: how to open the admin page).

**Interfaces — Consumes:** Task 1 endpoints; cached images at `/overlays/<basename of url path>`.

- [ ] Game list + add; editor with fields (titles one per line, url, url_p2, image, side top/bl/br, labels comma-separated).
- [ ] Card with SVG grid lines; drag keeps order (min 4 px gap); default grid shown scaled when the game has none, written only after a drag or Suggest.
- [ ] Suggest: background = most common quantised colour in keypad area; ink = colour distance > 120; for each default edge, the midpoint of the nearest low-ink run (≤ 10% of max) within ±12% of the dimension.
- [ ] Preview canvas: crop to outer edges with zone lines.
- [ ] Save → POST; show errors; reload list.
- [ ] Verify in headless Chrome (render) and a real save from localhost; phone receives `overlays changed`. Commit and push.
