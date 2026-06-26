#pragma once

#include <stdbool.h>

typedef struct NfcPlaylistEmulator NfcPlaylistEmulator;

NfcPlaylistEmulator* nfc_playlist_emulator_alloc(void);

void nfc_playlist_emulator_free(NfcPlaylistEmulator* instance);

/** Load the .nfc file at `path` and begin emulating it. Stops any previous
 *  emulation first. Returns false if the file could not be loaded. */
bool nfc_playlist_emulator_start(NfcPlaylistEmulator* instance, const char* path);

/** Stop emulating the current tag (safe to call when nothing is running). */
void nfc_playlist_emulator_stop(NfcPlaylistEmulator* instance);
