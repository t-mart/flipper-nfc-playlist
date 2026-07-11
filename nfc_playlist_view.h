#pragma once

#include <gui/view.h>
#include <input/input.h>

typedef struct NfcPlaylistView NfcPlaylistView;

/** Called on Left/Right/Ok short presses with the pressed key. */
typedef void (*NfcPlaylistViewCallback)(InputKey key, void* context);

NfcPlaylistView* nfc_playlist_view_alloc(void);

void nfc_playlist_view_free(NfcPlaylistView* instance);

View* nfc_playlist_view_get_view(NfcPlaylistView* instance);

void nfc_playlist_view_set_callback(
    NfcPlaylistView* instance,
    NfcPlaylistViewCallback callback,
    void* context);

/** Update what the screen shows for the currently emulated tag.
 *  `index` is zero-based; `error` marks that the tag failed to load;
 *  `shuffled` marks that the list was just reshuffled (shown until the next
 *  navigation). */
void nfc_playlist_view_update(
    NfcPlaylistView* instance,
    size_t index,
    size_t total,
    const char* name,
    bool error,
    bool shuffled);
