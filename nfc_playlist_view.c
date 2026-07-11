#include "nfc_playlist_view.h"

#include <furi.h>
#include <gui/elements.h>

#define NAME_LEN_MAX 64

struct NfcPlaylistView {
    View* view;
    NfcPlaylistViewCallback callback;
    void* context;
};

typedef struct {
    char name[NAME_LEN_MAX];
    size_t index;
    size_t total;
    bool error;
    bool shuffled;
} NfcPlaylistViewModel;

static void nfc_playlist_view_draw_callback(Canvas* canvas, void* _model) {
    NfcPlaylistViewModel* model = _model;

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 12, "NFC Playlist");

    FuriString* line = furi_string_alloc();
    furi_string_printf(line, "%u / %u", (unsigned)(model->index + 1), (unsigned)model->total);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 126, 12, AlignRight, AlignBottom, furi_string_get_cstr(line));

    furi_string_set(line, model->name);
    elements_string_fit_width(canvas, line, 128 - 4);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 34, furi_string_get_cstr(line));

    const char* status = model->error ? "Load error - skip with Next" :
                         model->shuffled ? "Shuffled" :
                                           "Emulating...";
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 2, 46, status);

    elements_button_left(canvas, "Prev");
    elements_button_right(canvas, "Next");
    canvas_draw_str_aligned(canvas, 64, 63, AlignCenter, AlignBottom, "^Shuffle");

    furi_string_free(line);
}

static bool nfc_playlist_view_input_callback(InputEvent* event, void* context) {
    NfcPlaylistView* instance = context;

    if(event->type != InputTypeShort) return false;

    switch(event->key) {
    case InputKeyLeft:
    case InputKeyRight:
    case InputKeyUp:
    case InputKeyOk:
        if(instance->callback) instance->callback(event->key, instance->context);
        return true;
    default:
        // Back (and anything else) falls through to the ViewDispatcher.
        return false;
    }
}

NfcPlaylistView* nfc_playlist_view_alloc(void) {
    NfcPlaylistView* instance = malloc(sizeof(NfcPlaylistView));
    instance->callback = NULL;
    instance->context = NULL;

    instance->view = view_alloc();
    view_allocate_model(instance->view, ViewModelTypeLocking, sizeof(NfcPlaylistViewModel));
    view_set_context(instance->view, instance);
    view_set_draw_callback(instance->view, nfc_playlist_view_draw_callback);
    view_set_input_callback(instance->view, nfc_playlist_view_input_callback);

    return instance;
}

void nfc_playlist_view_free(NfcPlaylistView* instance) {
    furi_assert(instance);
    view_free(instance->view);
    free(instance);
}

View* nfc_playlist_view_get_view(NfcPlaylistView* instance) {
    furi_assert(instance);
    return instance->view;
}

void nfc_playlist_view_set_callback(
    NfcPlaylistView* instance,
    NfcPlaylistViewCallback callback,
    void* context) {
    furi_assert(instance);
    instance->callback = callback;
    instance->context = context;
}

void nfc_playlist_view_update(
    NfcPlaylistView* instance,
    size_t index,
    size_t total,
    const char* name,
    bool error,
    bool shuffled) {
    furi_assert(instance);
    with_view_model(
        instance->view,
        NfcPlaylistViewModel * model,
        {
            model->index = index;
            model->total = total;
            model->error = error;
            model->shuffled = shuffled;
            strncpy(model->name, name, NAME_LEN_MAX - 1);
            model->name[NAME_LEN_MAX - 1] = '\0';
        },
        true);
}
