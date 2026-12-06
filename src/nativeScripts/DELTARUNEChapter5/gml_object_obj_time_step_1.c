#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

#include "chapter5_native_common.h"

#include "runner_gamepad.h"
#include "runner_keyboard.h"

// ownership ids as the data.win sets them in obj_time for input_held, input_pressed, and input_released
enum {
    TIME_INPUT_COUNT = 10,
    TIME_HELD_OWNER = 233798,
    TIME_PRESSED_OWNER = 233797,
    TIME_RELEASED_OWNER = 234378,
};

static struct {
    int32_t paused, quitTimer, fullscreenToggle, gamepadCheckTimer, quicksaved;
    int32_t gamepadActive, gamepadId, axisValue, returnValue;
    int32_t kbdBlocked, time, isConsole, debug, inputK, inputG, inputHeld, inputPressed, inputReleased;
    int32_t controllerObject;
} cache;

static bool timeEqual(RValue value, GMLReal number, GMLReal epsilon) {
    return (value.type == RVALUE_REAL || value.type == RVALUE_INT32 || value.type == RVALUE_BOOL) &&
        NativeScript_compareReals(RValue_toReal(value), number, epsilon) == 0;
}

static GMLArray* timeInputArray(RValue value, intptr_t owner) {
    if (value.type != RVALUE_ARRAY || value.array == nullptr) return nullptr;
    if (owner != 0 && value.array->owner != (void*)owner) return nullptr;
    return GMLArray_length1D(value.array) >= TIME_INPUT_COUNT ? value.array : nullptr;
}

static bool timeStep(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    if (self == nullptr) return false;
    Instance* global = ctx->globalScopeInstance;
    if (RValue_toBool(Instance_getSelfVar(self, cache.paused))) {
        Instance_setSelfVar(global, cache.kbdBlocked, RValue_makeInt32(0));
        *outResult = RValue_makeUndefined();
        return true;
    }

    Runner* runner = ctx->runner;
    GMLReal epsilon = runner->mathEpsilon;
    if (RValue_toBool(Instance_getSelfVar(global, cache.isConsole))) return false;
    if (timeEqual(Instance_getSelfVar(global, cache.debug), 1, epsilon)) return false;
    if (RunnerKeyboard_check(runner->keyboard, VK_ESCAPE)) return false;
    if (RunnerKeyboard_checkPressed(runner->keyboard, VK_F4)) return false;
    if (timeEqual(Instance_getSelfVar(self, cache.fullscreenToggle), 1, epsilon)) return false;

    RValue time = Instance_getSelfVar(global, cache.time);
    RValue quit = Instance_getSelfVar(self, cache.quitTimer);
    RValue timer = Instance_getSelfVar(self, cache.gamepadCheckTimer);
    if (time.type != RVALUE_REAL || quit.type != RVALUE_REAL || timer.type != RVALUE_REAL) return false;

    Instance* controller = Chapter5_firstInstance(ctx, cache.controllerObject);
    if (controller == nullptr) return false;
    GMLArray* keys = timeInputArray(Instance_getSelfVar(global, cache.inputK), 0);
    GMLArray* held = timeInputArray(Instance_getSelfVar(global, cache.inputHeld), TIME_HELD_OWNER);
    GMLArray* pressed = timeInputArray(Instance_getSelfVar(global, cache.inputPressed), TIME_PRESSED_OWNER);
    GMLArray* released = timeInputArray(Instance_getSelfVar(global, cache.inputReleased), TIME_RELEASED_OWNER);
    if (keys == nullptr || held == nullptr || pressed == nullptr || released == nullptr ||
        held == pressed || held == released || pressed == released) return false;

    GMLReal nextTimer = timer.real + 1;
    bool gamepad = false;
    GMLArray* buttons = nullptr;
    if (NativeScript_compareReals(nextTimer, 90, epsilon) < 0) {
        gamepad = timeEqual(Instance_getSelfVar(controller, cache.gamepadActive), 1, epsilon) &&
            !timeEqual(Instance_getSelfVar(self, cache.quicksaved), 2, epsilon);
        if (gamepad) {
            buttons = timeInputArray(Instance_getSelfVar(global, cache.inputG), 0);
            if (buttons == nullptr) return false;
        }
    }

    Instance_setSelfVar(global, cache.kbdBlocked, RValue_makeInt32(0));
    Instance_setSelfVar(global, cache.time, RValue_makeReal(time.real + 1));
    Instance_setSelfVar(self, cache.quitTimer, RValue_makeReal(quit.real - 2));

    if (NativeScript_compareReals(nextTimer, 90, epsilon) >= 0) {
        RunnerGamepadState* pads = runner->gamepads;
        int32_t device = RValue_toInt32(Instance_getSelfVar(controller, cache.gamepadId));
        if (pads == nullptr || !RunnerGamepad_isConnected(pads, device)) {
            int32_t count = pads == nullptr ? 0 : RunnerGamepad_getDeviceCount(pads);
            bool connected = false;
            for (int32_t i = 0; i < count; i++) {
                if (RunnerGamepad_isConnected(pads, i)) {
                    Instance_setSelfVar(controller, cache.gamepadActive, RValue_makeReal(1));
                    Instance_setSelfVar(controller, cache.gamepadId, RValue_makeReal(i));
                    connected = true;
                    break;
                }
            }
            if (!connected) Instance_setSelfVar(controller, cache.gamepadActive, RValue_makeReal(0));
        }
        nextTimer = 0;
        gamepad = timeEqual(Instance_getSelfVar(controller, cache.gamepadActive), 1, epsilon) &&
            !timeEqual(Instance_getSelfVar(self, cache.quicksaved), 2, epsilon);
        if (gamepad) buttons = timeInputArray(Instance_getSelfVar(global, cache.inputG), 0);
    }
    Instance_setSelfVar(self, cache.gamepadCheckTimer, RValue_makeReal(nextTimer));

    int32_t device = gamepad ? RValue_toInt32(Instance_getSelfVar(controller, cache.gamepadId)) : -1;
    RunnerGamepadState* pads = gamepad ? runner->gamepads : nullptr;
    for (int32_t i = 0; i < TIME_INPUT_COUNT; i++) {
        bool down = RunnerKeyboard_check(runner->keyboard, RValue_toInt32(GMLArray_get(keys, i)));
        if (!down && gamepad) {
            if (buttons != nullptr) {
                down = pads != nullptr && RunnerGamepad_buttonCheck(pads, device, RValue_toInt32(GMLArray_get(buttons, i)));
            }
            if (!down && i < 4) {
                GMLReal threshold = RValue_toReal(Instance_getSelfVar(self, cache.axisValue));
                GMLReal axis = pads == nullptr ? 0 : RunnerGamepad_axisValue(pads, device, (i & 1) ? GP_AXIS_LH : GP_AXIS_LV);
                down = i < 2
                    ? NativeScript_compareReals(axis, threshold, epsilon) >= 0
                    : NativeScript_compareReals(axis, -threshold, epsilon) <= 0;
                Instance_setSelfVar(self, cache.returnValue, RValue_makeReal(down ? 1 : 0));
            }
        }
        RValue previous = GMLArray_get(held, i);
        bool press = down && timeEqual(previous, 0, epsilon);
        bool release = !down && timeEqual(previous, 1, epsilon);
        // just weird VM shit i hate gml DIE DIE DIE i will annihilate toby fox and his entire family and all of his friends and all of his pets and all of his neighbors and all of his coworkers and all of his acquaintances and all of his enemies and all of his allies and all of his fans and all of his haters and all of his critics and all of his supporters and all of his detractors and all of his admirers and all of his detractors' admirers and all of their admirers' admirers and so on until the end of time
        // ok i genuinely just let vscode complete the above comment like hello bro
        RValue_copyIntoSlot(GMLArray_slot(pressed, i), RValue_makeInt32(press ? 1 : 0));
        RValue_copyIntoSlot(GMLArray_slot(released, i), RValue_makeInt32(release ? 1 : 0));
        RValue_copyIntoSlot(GMLArray_slot(held, i), RValue_makeInt32(down ? 1 : 0));
    }
    ctx->currentArrayOwner = (void*)(intptr_t)TIME_HELD_OWNER;
    *outResult = RValue_makeUndefined();
    return true;
}

void NativeChapter5Time_register(VMContext* ctx) {
    cache.controllerObject = Chapter3_findObject(ctx, "obj_gamecontroller");
    if (cache.controllerObject < 0) return;
    if (!VM_registerNativeScript(ctx, "gml_Object_obj_time_Step_1", timeStep)) return;
    cache.paused = NativeScript_getSelfVarID(ctx, "paused");
    cache.quitTimer = NativeScript_getSelfVarID(ctx, "quit_timer");
    cache.fullscreenToggle = NativeScript_getSelfVarID(ctx, "fullscreen_toggle");
    cache.gamepadCheckTimer = NativeScript_getSelfVarID(ctx, "gamepad_check_timer");
    cache.quicksaved = NativeScript_getSelfVarID(ctx, "quicksaved");
    cache.gamepadActive = NativeScript_getSelfVarID(ctx, "gamepad_active");
    cache.gamepadId = NativeScript_getSelfVarID(ctx, "gamepad_id");
    cache.axisValue = NativeScript_getSelfVarID(ctx, "axis_value");
    cache.returnValue = NativeScript_getSelfVarID(ctx, "__returnvalue");
    cache.kbdBlocked = NativeScript_getGlobalVarID(ctx, "kbdBlocked");
    cache.time = NativeScript_getGlobalVarID(ctx, "time");
    cache.isConsole = NativeScript_getGlobalVarID(ctx, "is_console");
    cache.debug = NativeScript_getGlobalVarID(ctx, "debug");
    cache.inputK = NativeScript_getGlobalVarID(ctx, "input_k");
    cache.inputG = NativeScript_getGlobalVarID(ctx, "input_g");
    cache.inputHeld = NativeScript_getGlobalVarID(ctx, "input_held");
    cache.inputPressed = NativeScript_getGlobalVarID(ctx, "input_pressed");
    cache.inputReleased = NativeScript_getGlobalVarID(ctx, "input_released");
}
