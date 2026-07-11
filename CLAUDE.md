# CLAUDE.md - NFC Playlist (Flipper Zero app)

Context for an agent picking up this project fresh. Pair this with README.md
(user-facing docs) and the inline code.

## What this is

A standalone Flipper Zero external application (FAP) that emulates an ordered
list of saved `.nfc` files one at a time. The user steps through the list with
single button presses instead of navigating the stock NFC app's Saved menu for
each tag. Primary use case: scanning amiibo into Nintendo Switch games.

The app was originally developed inside an Unleashed firmware clone under
`applications_user/`, then extracted into this repo for resilience.

## Build and run

Primary tool is ufbt, pointed at the Unleashed SDK (the user runs Unleashed
firmware, so the FAP API version must match):

```nu
uv tool install ufbt
ufbt update --index-url=https://up.unleashedflip.com/directory.json
ufbt              # build -> dist/nfc_playlist.fap
ufbt launch       # build + upload over USB + run
```

Always rebuild after edits. A clean build ends with `APPCHK` succeeding, which
also validates that only public SDK APIs are used. The Unleashed API version
seen during development was 87.10.

## Referencing the Unleashed firmware source (important)

This app only uses public SDK APIs, but writing it correctly depended heavily on
reading the firmware source: example apps, the stock NFC app, and toolbox
utilities show the right way to call these APIs. A session working only inside
this repo is flying blind. Keep a firmware checkout available and search it.

- Keep the checkout at `unleashed-firmware/` in this repo's root. It is
  git-ignored (see `.gitignore`), so it is never tracked, committed, or pushed;
  it exists only as a local reference for reading SDK call sites. Create or
  refresh it with `sh scripts/fetch-firmware-ref.sh`, which shallow-clones the
  `dev` branch and its submodules from
  https://github.com/DarkFlippers/unleashed-firmware.
- It is deliberately a plain ignored clone, not a git submodule. A submodule
  would pin a commit and add tracked `.gitmodules` metadata, turning a huge
  firmware tree into a dependency of this small app; we only want a throwaway
  local mirror. A clone-within-a-clone is fine here precisely because the path
  is git-ignored, so the outer repo never descends into it (no "embedded
  repository" warning, no accidental gitlink). The app builds against the
  ufbt-downloaded SDK and does not need this tree to compile.
- The SDK headers that ufbt downloads (under the ufbt home, typically
  `~/.ufbt/current/...`) are the authoritative list of what symbols exist, but
  they do not include example/app sources. Prefer the local clone for "how do
  other apps do X"; use the SDK headers to confirm a symbol or signature.

### Key firmware reference files (what each one taught us)

Paths are relative to the `unleashed-firmware/` clone root.

- `applications/examples/example_view_dispatcher/example_view_dispatcher.c` -
  canonical app skeleton: alloc/run/free, ViewDispatcher, custom + navigation
  event callbacks, button callbacks.
- `applications/examples/example_number_input/application.fam` - manifest fields
  (stack_size, fap_icon, fap_category).
- `applications/main/nfc/helpers/protocol_support/mf_ultralight/mf_ultralight.c` -
  the exact emulate sequence we copied (listener_alloc + listener_start(NULL)).
- `applications/main/nfc/nfc_app.c` - `dialog_file_browser_show` usage
  (~line 413) and the `nfc_blink_*` LED helpers (~line 240).
- `lib/nfc/nfc.h`, `lib/nfc/nfc_device.h`, `lib/nfc/nfc_listener.h` - the NFC
  transport / device-load / listener APIs this app is built on.
- `applications/main/bad_usb/views/bad_usb_view.c` - a simple custom View with
  draw + input callbacks and `with_view_model`; the model for nfc_playlist_view.
- `applications/services/gui/modules/widget.h` - Widget module, including
  `widget_add_text_scroll_element` (scrollable text) and button elements.
- `applications/services/dialogs/dialogs.h` - file browser and DialogMessage.
- `lib/toolbox/stream/buffered_file_stream.h`, `lib/toolbox/stream/stream.h` -
  line-based file reading (`stream_read_line`).
- `lib/toolbox/path.h` - `path_extract_dirname`, `path_concat`,
  `path_extract_filename_no_ext` (relative path resolution, basenames).
- `furi/core/string.h` - FuriString (trim, start_with, right, printf).
- `applications/services/notification/notification_messages.h` - the
  `sequence_blink_*` LED sequences.
- `applications/services/storage/storage.h` and `filesystem_api_defines.h` -
  Storage record and FS access/open mode flags.
- `documentation/AppManifests.md`, `documentation/fbt.md` - manifest and build
  reference.

When unsure how to use an API, grep the firmware checkout for existing call
sites before writing new code. That is how every pattern in this app was chosen.

## Architecture

Four source units plus a manifest and icon:

- `application.fam` - manifest. appid `nfc_playlist`, EXTERNAL, category NFC,
  entry point `nfc_playlist_app`, requires gui, 4 KB stack, icon
  `nfc_playlist_10px.png`.
- `nfc_playlist.c` - app lifecycle (alloc/run/free), ViewDispatcher with two
  views, intro/help widget, playlist parsing, navigation, LED blink, dialogs.
- `nfc_playlist_emulator.{c,h}` - thin wrapper that loads one `.nfc` file and
  starts/stops the NFC listener.
- `nfc_playlist_view.{c,h}` - the full-screen "now emulating" view (custom
  draw + input callbacks).

### Emulation (nfc_playlist_emulator.c)

Keeps a single `Nfc*` (from `nfc_alloc()`) alive for the whole session. Per tag:
`nfc_device_alloc()` -> `nfc_device_load(path)` -> `nfc_device_get_protocol` ->
`nfc_device_get_data` -> `nfc_listener_alloc(nfc, protocol, data)` ->
`nfc_listener_start(listener, NULL, NULL)`. The NULL callback means passive,
read-only emulation (no write-back). The listener configures the NFC transport
itself, so we do NOT call `nfc_config()`. This is exactly how the stock NFC
emulate scene does it (see firmware
`applications/main/nfc/helpers/protocol_support/mf_ultralight/mf_ultralight.c`).
Because it is protocol-agnostic, it emulates any saved NFC type, not just
amiibo.

### Playlist parsing (nfc_playlist.c, nfc_playlist_load)

Indexes the chosen `.txt` without holding it in RAM. One pass with
`buffered_file_stream` + `stream_read_line` records the byte offset
(`stream_tell` before each read) of every valid entry line, skipping blanks and
`#` comments. Offsets are stored as a `uint32_t*` array grown with realloc (~4
bytes/entry vs a full `FuriString` path each), and the stream stays open for the
whole player session. Entries are read on demand by `nfc_playlist_path_at`
(`stream_seek` to the offset, `stream_read_line`, then resolve). Resolution:
lines starting with `/` are absolute; everything else is resolved against the
playlist file's own directory (`path_extract_dirname` + `path_concat`), with a
leading `./` stripped first. `nfc_playlist_normalize` then collapses `.` and
`..` components (the SDK has no such helper), so `../foo.nfc` climbs out of the
playlist's folder; `..` above the root is clamped, not a sandbox (input is
trusted).

Shuffle (`nfc_playlist_shuffle`) is a Fisher-Yates permutation of the offset
array seeded from `furi_hal_random_get()` (hardware RNG). It resets the index to
0 and the view shows a transient "Shuffled" status plus a `sequence_single_vibro`
buzz.

### UI (nfc_playlist.c flow + nfc_playlist_view.c)

ViewDispatcher with two views:

- `NfcPlaylistViewIntro` - a `Widget` with a scrollable text element
  (`widget_add_text_scroll_element`) holding the help text, plus a center
  "Start" button. This is the idiom for showing more text than fits one screen.
  Start sends a custom event that sets `intro_confirmed` and stops the
  dispatcher; Back leaves `intro_confirmed` false and the app exits.
- `NfcPlaylistViewPlayer` - custom `View` with draw/input callbacks. Shows
  "index / total", the current tag basename, status, and Prev/Next/^Shuffle
  hints. Right/OK = next, Left = previous (both wrap via modulo), Up = shuffle,
  Back exits.

`nfc_playlist_app_run` runs the dispatcher once for the intro, then (if
confirmed) shows the file browser (`dialog_file_browser_show`, `.txt` filter,
base path `/ext`, start path `/ext/nfc`), then runs the dispatcher again for the
player. A magenta blink (`sequence_blink_start_magenta` / `sequence_blink_stop`
via RECORD_NOTIFICATION) runs while the player is up, matching the stock app.
Empty/invalid playlists show a one-line `DialogMessage`.

## Design decisions and constraints

- Read-only emulation by deliberate choice. Some amiibo are writable and a few
  games write back; the stock app handles that with shadow files. This app does
  not, for simplicity and safety. If write-back is ever wanted, model it on the
  stock emulate-scene stop handler.
- Playlists are streamed, not held in RAM. Only a `uint32_t` byte offset per
  entry is kept; each path is read and resolved on demand from the still-open
  file. This replaced an earlier design that held every path as a `FuriString`,
  which could OOM the Flipper heap on large sets (the user has an amiibo set of
  ~950 entries). If memory ever becomes a concern again, the offset array itself
  is the next thing to page out, but at ~4 bytes/entry that is far off.
- Conventions: plain ASCII in code and docs, no em/en-dashes or unicode. Favor
  pure functions, early returns. The user handles all git operations and
  dependency installs themselves; prepare files and hand over commands, do not
  run git or uv.
