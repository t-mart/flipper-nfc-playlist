#include "nfc_playlist_emulator.h"
#include "nfc_playlist_view.h"

#include <furi.h>
#include <furi_hal_random.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/widget.h>
#include <dialogs/dialogs.h>
#include <storage/storage.h>
#include <notification/notification_messages.h>
#include <toolbox/path.h>
#include <toolbox/stream/stream.h>
#include <toolbox/stream/buffered_file_stream.h>

#define NFC_PLAYLIST_BASE_PATH "/ext"
#define NFC_PLAYLIST_START_PATH "/ext/nfc"
#define NFC_PLAYLIST_EXTENSION ".txt"

typedef enum {
    NfcPlaylistViewIntro,
    NfcPlaylistViewPlayer,
} NfcPlaylistViewId;

typedef enum {
    NfcPlaylistCustomEventStart,
} NfcPlaylistCustomEvent;

static const char* nfc_playlist_help_text =
    "Emulates saved NFC tags one\n"
    "at a time so you can scan a\n"
    "whole set without menu diving.\n"
    "\n"
    "Playlist file (.txt):\n"
    "- One file path per line\n"
    "- Absolute paths start with /\n"
    "  e.g. /ext/nfc/link.nfc\n"
    "- Other paths are relative to\n"
    "  the playlist's own folder\n"
    "  e.g. ./amiibo/zelda.nfc\n"
    "- Blank lines are ignored\n"
    "- Lines starting with # are\n"
    "  ignored (use for comments)\n"
    "\n"
    "Controls:\n"
    "- Right / OK: next tag\n"
    "- Left: previous tag\n"
    "- Up: shuffle the list\n"
    "- Back: exit";

typedef struct {
    Gui* gui;
    DialogsApp* dialogs;
    Storage* storage;
    NotificationApp* notifications;
    ViewDispatcher* view_dispatcher;
    Widget* intro;
    NfcPlaylistView* view;
    NfcPlaylistEmulator* emulator;

    // The playlist file stays open for the whole player session. Instead of
    // holding every resolved path in RAM (heavy for ~1000-entry sets), we keep
    // only the byte offset of each valid line and read/resolve one on demand.
    Stream* stream;
    FuriString* base_dir;
    uint32_t* offsets;
    size_t count;
    size_t index;
    bool intro_confirmed;
} NfcPlaylistApp;

static void nfc_playlist_clear(NfcPlaylistApp* app) {
    free(app->offsets);
    app->offsets = NULL;
    app->count = 0;
    app->index = 0;

    if(app->stream) {
        buffered_file_stream_close(app->stream);
        stream_free(app->stream);
        app->stream = NULL;
    }
    if(app->base_dir) {
        furi_string_free(app->base_dir);
        app->base_dir = NULL;
    }
}

static void nfc_playlist_add_offset(NfcPlaylistApp* app, uint32_t offset) {
    app->offsets = realloc(app->offsets, sizeof(uint32_t) * (app->count + 1)); //-V701
    app->offsets[app->count] = offset;
    app->count++;
}

// Collapse "." and ".." components in an absolute path, in place. Trusted
// input, so this is a correctness helper, not a sandbox: ".." that would climb
// above the root is simply clamped to the root. The SDK's path.h has no
// equivalent, so we do it by hand.
static void nfc_playlist_normalize(FuriString* path) {
    FuriString* out = furi_string_alloc();
    FuriString* comp = furi_string_alloc();
    size_t len = furi_string_size(path);

    // The trailing i == len iteration flushes the final component.
    for(size_t i = 0; i <= len; i++) {
        char c = (i < len) ? furi_string_get_char(path, i) : '/';
        if(c != '/') {
            furi_string_push_back(comp, c);
            continue;
        }
        if(furi_string_empty(comp) || furi_string_equal_str(comp, ".")) {
            // Repeated slash or "." - nothing to add.
        } else if(furi_string_equal_str(comp, "..")) {
            size_t slash = furi_string_search_rchar(out, '/');
            if(slash != FURI_STRING_FAILURE) furi_string_left(out, slash);
        } else {
            furi_string_push_back(out, '/');
            furi_string_cat(out, comp);
        }
        furi_string_reset(comp);
    }

    if(furi_string_empty(out)) furi_string_push_back(out, '/');
    furi_string_set(path, out);
    furi_string_free(comp);
    furi_string_free(out);
}

// Resolve one raw playlist line into an absolute path. Paths starting with '/'
// are used as-is; all others are treated as relative to base_dir (a leading
// "./" is stripped first). "." and ".." components are then collapsed so that
// e.g. "../foo.nfc" climbs out of the playlist's folder as expected. `line` is
// trimmed in place.
static void
    nfc_playlist_resolve(const char* base_dir, FuriString* line, FuriString* resolved) {
    furi_string_trim(line);
    if(furi_string_get_char(line, 0) == '/') {
        furi_string_set(resolved, line);
    } else {
        if(furi_string_start_with_str(line, "./")) {
            furi_string_right(line, 2);
        }
        path_concat(base_dir, furi_string_get_cstr(line), resolved);
    }
    nfc_playlist_normalize(resolved);
}

// Index a .txt playlist without holding it in RAM: scan once and record the
// byte offset of each valid entry line. Blank lines and lines starting with '#'
// are ignored. The stream stays open so entries can be read on demand. Returns
// true if at least one entry was found.
static bool nfc_playlist_load(NfcPlaylistApp* app, const char* path) {
    nfc_playlist_clear(app);

    app->base_dir = furi_string_alloc();
    path_extract_dirname(path, app->base_dir);

    app->stream = buffered_file_stream_alloc(app->storage);
    if(!buffered_file_stream_open(app->stream, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        nfc_playlist_clear(app);
        return false;
    }

    FuriString* line = furi_string_alloc();
    uint32_t offset = (uint32_t)stream_tell(app->stream);
    while(stream_read_line(app->stream, line)) {
        uint32_t next = (uint32_t)stream_tell(app->stream);
        furi_string_trim(line);
        if(!furi_string_empty(line) && furi_string_get_char(line, 0) != '#') {
            nfc_playlist_add_offset(app, offset);
        }
        offset = next;
    }
    furi_string_free(line);

    if(app->count == 0) {
        nfc_playlist_clear(app);
        return false;
    }
    return true;
}

// Read and resolve the entry at `index` by seeking to its recorded offset.
static bool nfc_playlist_path_at(NfcPlaylistApp* app, size_t index, FuriString* resolved) {
    if(!stream_seek(app->stream, app->offsets[index], StreamOffsetFromStart)) return false;

    FuriString* line = furi_string_alloc();
    bool ok = stream_read_line(app->stream, line);
    if(ok) {
        nfc_playlist_resolve(furi_string_get_cstr(app->base_dir), line, resolved);
    }
    furi_string_free(line);
    return ok;
}

// Fisher-Yates over the offset array using the hardware RNG.
static void nfc_playlist_shuffle(NfcPlaylistApp* app) {
    for(size_t i = app->count; i > 1; i--) {
        size_t j = furi_hal_random_get() % i;
        uint32_t tmp = app->offsets[i - 1];
        app->offsets[i - 1] = app->offsets[j];
        app->offsets[j] = tmp;
    }
}

static void nfc_playlist_emulate_current(NfcPlaylistApp* app, bool shuffled) {
    FuriString* path = furi_string_alloc();
    bool ok = nfc_playlist_path_at(app, app->index, path);
    if(ok) {
        ok = nfc_playlist_emulator_start(app->emulator, furi_string_get_cstr(path));
    }

    FuriString* name = furi_string_alloc();
    path_extract_filename_no_ext(furi_string_get_cstr(path), name);
    nfc_playlist_view_update(
        app->view, app->index, app->count, furi_string_get_cstr(name), !ok, shuffled);
    furi_string_free(name);
    furi_string_free(path);
}

static void nfc_playlist_input_callback(InputKey key, void* context) {
    NfcPlaylistApp* app = context;
    bool shuffled = false;

    if(key == InputKeyRight || key == InputKeyOk) {
        app->index = (app->index + 1) % app->count;
    } else if(key == InputKeyLeft) {
        app->index = (app->index + app->count - 1) % app->count;
    } else if(key == InputKeyUp) {
        nfc_playlist_shuffle(app);
        app->index = 0;
        shuffled = true;
        notification_message(app->notifications, &sequence_single_vibro);
    } else {
        return;
    }

    nfc_playlist_emulate_current(app, shuffled);
}

static bool nfc_playlist_navigation_callback(void* context) {
    NfcPlaylistApp* app = context;
    view_dispatcher_stop(app->view_dispatcher);
    return true;
}

static bool nfc_playlist_custom_event_callback(void* context, uint32_t event) {
    NfcPlaylistApp* app = context;
    if(event == NfcPlaylistCustomEventStart) {
        app->intro_confirmed = true;
        view_dispatcher_stop(app->view_dispatcher);
    }
    return true;
}

static void nfc_playlist_intro_button_callback(
    GuiButtonType button_type,
    InputType input_type,
    void* context) {
    NfcPlaylistApp* app = context;
    if(button_type == GuiButtonTypeCenter && input_type == InputTypeShort) {
        view_dispatcher_send_custom_event(app->view_dispatcher, NfcPlaylistCustomEventStart);
    }
}

static void nfc_playlist_show_message(NfcPlaylistApp* app, const char* header, const char* text) {
    DialogMessage* message = dialog_message_alloc();
    dialog_message_set_header(message, header, 64, 4, AlignCenter, AlignTop);
    dialog_message_set_text(message, text, 64, 32, AlignCenter, AlignCenter);
    dialog_message_set_buttons(message, NULL, "OK", NULL);
    dialog_message_show(app->dialogs, message);
    dialog_message_free(message);
}

static NfcPlaylistApp* nfc_playlist_app_alloc(void) {
    NfcPlaylistApp* app = malloc(sizeof(NfcPlaylistApp));

    app->gui = furi_record_open(RECORD_GUI);
    app->dialogs = furi_record_open(RECORD_DIALOGS);
    app->storage = furi_record_open(RECORD_STORAGE);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);

    app->stream = NULL;
    app->base_dir = NULL;
    app->offsets = NULL;
    app->count = 0;
    app->index = 0;

    app->intro_confirmed = false;
    app->emulator = nfc_playlist_emulator_alloc();
    app->view = nfc_playlist_view_alloc();
    nfc_playlist_view_set_callback(app->view, nfc_playlist_input_callback, app);

    app->intro = widget_alloc();
    widget_add_text_scroll_element(app->intro, 0, 0, 128, 52, nfc_playlist_help_text);
    widget_add_button_element(
        app->intro, GuiButtonTypeCenter, "Start", nfc_playlist_intro_button_callback, app);

    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_add_view(
        app->view_dispatcher, NfcPlaylistViewIntro, widget_get_view(app->intro));
    view_dispatcher_add_view(
        app->view_dispatcher, NfcPlaylistViewPlayer, nfc_playlist_view_get_view(app->view));
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_navigation_event_callback(
        app->view_dispatcher, nfc_playlist_navigation_callback);
    view_dispatcher_set_custom_event_callback(
        app->view_dispatcher, nfc_playlist_custom_event_callback);

    return app;
}

static void nfc_playlist_app_free(NfcPlaylistApp* app) {
    view_dispatcher_remove_view(app->view_dispatcher, NfcPlaylistViewIntro);
    view_dispatcher_remove_view(app->view_dispatcher, NfcPlaylistViewPlayer);
    view_dispatcher_free(app->view_dispatcher);
    widget_free(app->intro);
    nfc_playlist_view_free(app->view);
    nfc_playlist_emulator_free(app->emulator);
    nfc_playlist_clear(app);

    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_DIALOGS);
    furi_record_close(RECORD_GUI);
    free(app);
}

static void nfc_playlist_app_run(NfcPlaylistApp* app) {
    // Scrollable help/intro screen; proceeds only if the user presses Start.
    app->intro_confirmed = false;
    view_dispatcher_switch_to_view(app->view_dispatcher, NfcPlaylistViewIntro);
    view_dispatcher_run(app->view_dispatcher);
    if(!app->intro_confirmed) return;

    FuriString* path = furi_string_alloc_set(NFC_PLAYLIST_START_PATH);

    DialogsFileBrowserOptions options;
    dialog_file_browser_set_basic_options(&options, NFC_PLAYLIST_EXTENSION, NULL);
    options.base_path = NFC_PLAYLIST_BASE_PATH;
    options.hide_dot_files = true;

    if(dialog_file_browser_show(app->dialogs, path, path, &options)) {
        if(nfc_playlist_load(app, furi_string_get_cstr(path))) {
            app->index = 0;
            nfc_playlist_emulate_current(app, false);
            // Fast magenta LED blink while emulating, same as the stock NFC app.
            notification_message(app->notifications, &sequence_blink_start_magenta);
            view_dispatcher_switch_to_view(app->view_dispatcher, NfcPlaylistViewPlayer);
            view_dispatcher_run(app->view_dispatcher);
            notification_message(app->notifications, &sequence_blink_stop);
            nfc_playlist_emulator_stop(app->emulator);
        } else {
            nfc_playlist_show_message(app, "NFC Playlist", "No valid entries\nin playlist file");
        }
    }

    furi_string_free(path);
}

int32_t nfc_playlist_app(void* arg) {
    UNUSED(arg);
    NfcPlaylistApp* app = nfc_playlist_app_alloc();
    nfc_playlist_app_run(app);
    nfc_playlist_app_free(app);
    return 0;
}
