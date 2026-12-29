#include "nextui_h700.h"

#include "audio_system.h"
#include "ma_audio_system.h"
#include "stdio_compat.h"

#include <stdio.h>
#include <stdlib.h>

#define H700_HALLKEY_PATH "/sys/class/power_supply/axp2202-battery/hallkey"
#define H700_FB_BLANK_PATH "/sys/class/graphics/fb0/blank"
#define H700_SUSPEND_PATH "/mnt/SDCARD/.system/h700/bin/suspend"

static void nextui_h700_audio_callback(ma_device* device, void* output,
                                       const void* input, ma_uint32 frameCount) {
    (void)input;
    ma_engine* engine = (ma_engine*)device->pUserData;
    ma_engine_read_pcm_frames(engine, output, frameCount, NULL);
}

static void nextui_h700_audio_suspend(AudioSystem* audio) {
    MaAudioSystem* ma = (MaAudioSystem*)audio;
    ma_engine_stop(&ma->engine);
    ma_device_stop(ma_engine_get_device(&ma->engine));
}

static void nextui_h700_audio_resume(AudioSystem* audio) {
    MaAudioSystem* ma = (MaAudioSystem*)audio;
    ma_device* device = ma_engine_get_device(&ma->engine);

    ma_engine_stop(&ma->engine);
    ma_device_uninit(device);

    ma_device_config deviceConfig = ma_device_config_init(ma_device_type_playback);
    deviceConfig.playback.format = ma_format_f32;
    deviceConfig.playback.channels = 2;
    deviceConfig.periods = 3;
    deviceConfig.periodSizeInMilliseconds = 10;
    deviceConfig.dataCallback = nextui_h700_audio_callback;
    deviceConfig.pUserData = &ma->engine;

    ma_result deviceResult = ma_device_init(NULL, &deviceConfig, device);
    if (deviceResult != MA_SUCCESS) {
        logError("Audio: H700 failed to reinitialize playback device (error %d)\n",
            (int)deviceResult);
        return;
    }

    ma_result engineResult = ma_engine_start(&ma->engine);
    if (engineResult == MA_SUCCESS) {
        repeat(MAX_SOUND_INSTANCES, i) {
            SoundInstance* inst = &ma->instances[i];
            if (inst->active && inst->soundIndex >= 0)
                ma_sound_start(&inst->maSound);
        }
        logInfo("Audio: H700 reconstructed playback device and restarted sounds\n");
    } else {
        logError("Audio: H700 failed to restart engine (error %d)\n",
            (int)engineResult);
    }
}

void nextui_h700_audio_install(AudioSystem* audio) {
    if (!audio || !audio->vtable) return;
    audio->vtable->suspend = nextui_h700_audio_suspend;
    audio->vtable->resume = nextui_h700_audio_resume;
}

static bool h700_lid_open = true;
static bool h700_lid_initialized = false;

bool nextui_h700_menu_event(const SDL_Event* event) {
    if (!event) return false;

    if (event->type == SDL_JOYBUTTONDOWN)
        return event->jbutton.button == 8;

    if (event->type == SDL_CONTROLLERBUTTONDOWN)
        return event->cbutton.button == SDL_CONTROLLER_BUTTON_GUIDE ||
               event->cbutton.button == SDL_CONTROLLER_BUTTON_BACK;

    return false;
}

static bool nextui_h700_read_lid_open(bool* outOpen) {
    FILE* lid = fopen(H700_HALLKEY_PATH, "r");
    if (!lid) return false;

    int value = 1;
    if (fscanf(lid, "%d", &value) != 1) {
        fclose(lid);
        return false;
    }

    fclose(lid);
    *outOpen = value != 0;
    return true;
}

static void nextui_h700_set_fb_blank(bool blank) {
    FILE* fbBlank = fopen(H700_FB_BLANK_PATH, "w");
    if (!fbBlank) return;

    fprintf(fbBlank, "%d", blank ? 1 : 0);
    fclose(fbBlank);
}

void nextui_h700_lid_poll(Runner* runner) {
    if (runner && runner->audioSystem)
        nextui_h700_audio_install(runner->audioSystem);
    bool lidOpen = true;
    if (!nextui_h700_read_lid_open(&lidOpen)) return;

    if (!h700_lid_initialized) {
        h700_lid_open = lidOpen;
        h700_lid_initialized = true;
        return;
    }

    if (lidOpen == h700_lid_open) return;
    h700_lid_open = lidOpen;

    if (lidOpen) return;

    if (runner && runner->audioSystem && runner->audioSystem->vtable) {
        runner->audioSystem->vtable->pauseAll(runner->audioSystem);
        runner->audioSystem->vtable->suspend(runner->audioSystem);
    }

    nextui_h700_set_fb_blank(true);
    system(H700_SUSPEND_PATH);
    nextui_h700_set_fb_blank(false);
    SDL_Delay(500);

    if (runner && runner->audioSystem && runner->audioSystem->vtable) {
        runner->audioSystem->vtable->resume(runner->audioSystem);
        runner->audioSystem->vtable->resumeAll(runner->audioSystem);
    }
}
