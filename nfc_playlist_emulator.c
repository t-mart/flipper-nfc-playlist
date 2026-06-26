#include "nfc_playlist_emulator.h"

#include <furi.h>
#include <nfc/nfc.h>
#include <nfc/nfc_device.h>
#include <nfc/nfc_listener.h>
#include <nfc/protocols/nfc_protocol.h>

struct NfcPlaylistEmulator {
    Nfc* nfc;
    NfcDevice* device;
    NfcListener* listener;
};

NfcPlaylistEmulator* nfc_playlist_emulator_alloc(void) {
    NfcPlaylistEmulator* instance = malloc(sizeof(NfcPlaylistEmulator));
    instance->nfc = nfc_alloc();
    instance->device = NULL;
    instance->listener = NULL;
    return instance;
}

void nfc_playlist_emulator_stop(NfcPlaylistEmulator* instance) {
    furi_assert(instance);

    if(instance->listener) {
        nfc_listener_stop(instance->listener);
        nfc_listener_free(instance->listener);
        instance->listener = NULL;
    }
    if(instance->device) {
        nfc_device_free(instance->device);
        instance->device = NULL;
    }
}

bool nfc_playlist_emulator_start(NfcPlaylistEmulator* instance, const char* path) {
    furi_assert(instance);
    furi_assert(path);

    nfc_playlist_emulator_stop(instance);

    instance->device = nfc_device_alloc();
    if(!nfc_device_load(instance->device, path)) {
        nfc_device_free(instance->device);
        instance->device = NULL;
        return false;
    }

    // The listener configures the NFC transport (mode/technology) for us based
    // on the loaded protocol, so no explicit nfc_config() call is needed.
    NfcProtocol protocol = nfc_device_get_protocol(instance->device);
    const NfcDeviceData* data = nfc_device_get_data(instance->device, protocol);

    instance->listener = nfc_listener_alloc(instance->nfc, protocol, data);
    // NULL callback: passive emulation only, no write-back to the file.
    nfc_listener_start(instance->listener, NULL, NULL);

    return true;
}

void nfc_playlist_emulator_free(NfcPlaylistEmulator* instance) {
    furi_assert(instance);
    nfc_playlist_emulator_stop(instance);
    nfc_free(instance->nfc);
    free(instance);
}
