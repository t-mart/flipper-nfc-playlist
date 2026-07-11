# NFC Playlist

A Flipper Zero app that emulates an ordered list of saved NFC files one at a
time. Instead of opening the NFC app, drilling into Saved, navigating folders,
picking a file, and pressing Emulate for every tag, you point this app at a
playlist file and step through the whole set with one button press each.

**The original motivation is scanning amiibo into Nintendo Switch games: load a
playlist, emulate the first tag, scan it, press Right for the next one,
repeat.** Amiibo NFC files come from
[Gioman101/FlipperAmiibo](https://github.com/Gioman101/FlipperAmiibo) (or my own
fork [t-mart/FlipperAmiibo](https://github.com/t-mart/FlipperAmiibo) that adds
such a playlist file for use with Tears of the Kingdom).

## Playlist file format

A plain `.txt` file, one NFC file path per line:

```
# Lines starting with '#' are comments and are ignored.
# Blank lines are ignored too.

# Absolute paths start with '/':
/ext/nfc/amiibo/link.nfc

# Relative paths are resolved against the folder that contains THIS playlist
# file. A leading "./" is optional, and "../" climbs up a folder.
./amiibo/zelda.nfc
amiibo/ganon.nfc
../shared/mario.nfc
```

So if your playlist lives at `/ext/nfc/sets/zelda.txt`, then `./link.nfc`
resolves to `/ext/nfc/sets/link.nfc`. This makes a folder of tags plus a
playlist portable: drop the whole folder anywhere on the SD card and it still
works.

## Using the app on the Flipper

1. Put your `.nfc` files and a playlist `.txt` on the SD card (for example under
   `/ext/nfc/`).
2. On the Flipper: `Apps` > `NFC` > `NFC Playlist`.
3. Read the intro screen (scroll with Up/Down), press `Start`.
4. Pick your playlist `.txt` in the file browser (it opens at `/ext/nfc`). The
   file browser filters for `.txt` files, so you won't see other files.
5. The first tag begins emulating and the LED blinks magenta. Controls:
   - `Right` or `OK`: next tag
   - `Left`: previous tag
   - `Up`: shuffle the list into a random order and jump to the new first tag
   - `Back`: exit

## Building

[ufbt](https://pypi.org/project/ufbt/) builds a single app against a downloaded
SDK. Because this runs on Unleashed firmware, point ufbt at the Unleashed SDK so
the app's API version matches your device.

One-time setup:

```shell
uv tool install ufbt
ufbt update --index-url=https://up.unleashedflip.com/directory.json
```

Everyday use, from inside this repo:

```shell
# Output lands in dist/nfc_playlist.fap
ufbt
```

## Installing onto the Flipper

You install the app by getting the built `.fap` onto the Flipper's SD card,
under `apps/NFC/`. There are two ways to get the file there.

### Over USB (easiest)

Plug the Flipper into your computer with the USB-C cable and let ufbt do it.

```shell
# Build, copy dist/nfc_playlist.fap to apps/NFC/ over USB, and launch it
ufbt launch

# Or just copy the current build over USB without launching
ufbt install
```

Only one program can hold the USB serial port at a time, so close qFlipper (or
any other tool talking to the Flipper) before running these.

### By moving the SD card

If you would rather not use ufbt's uploader, take the microSD card out of the
Flipper, put it in your computer, and copy `dist/nfc_playlist.fap` into the
`apps/NFC/` folder on the card. Put the card back in the Flipper. (qFlipper's
file manager can do the same copy over USB without ejecting the card.)

## Project layout

- `application.fam` - app manifest (appid, category, icon, entry point)
- `nfc_playlist.c` - entry point, intro/help screen, playlist parsing,
  navigation
- `nfc_playlist_emulator.{c,h}` - load a .nfc file and start/stop the NFC
  listener
- `nfc_playlist_view.{c,h}` - the full-screen "now emulating" view
- `nfc_playlist_10px.png` - menu icon
