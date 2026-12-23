// Which joystick is the game pad, its directions and buttons (StdJoystick with stand-ins for the
// functions of GLFW)
#include <StdJoystick.h>

#include <GLFW/glfw3.h>

#include <cstdio>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

static int failures = 0;
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                            \
            ++failures;                                                                            \
        }                                                                                          \
    } while (0)

struct Device {
    bool present = false, known = false;
    std::vector<float> axes;
    std::vector<unsigned char> buttons, hats;
};
static Device devices[GLFW_JOYSTICK_LAST + 1];

template <class T> static const T *list(const std::vector<T> &v, int *count) {
    *count = (int)v.size();
    return v.empty() ? nullptr : v.data();
}
int glfwJoystickPresent(int j) { return devices[j].present; }
int glfwJoystickIsGamepad(int j) { return devices[j].present && devices[j].known; }
const float *glfwGetJoystickAxes(int j, int *count) { return list(devices[j].axes, count); }
const unsigned char *glfwGetJoystickHats(int j, int *count) { return list(devices[j].hats, count); }
// like GLFW: the hats follow as four buttons each
const unsigned char *glfwGetJoystickButtons(int j, int *count) {
    static std::vector<unsigned char> all;
    all = devices[j].buttons;
    for (unsigned char hat : devices[j].hats)
        for (int i = 0; i < 4; i++)
            all.push_back(hat >> i & 1);
    return list(all, count);
}

static std::string state() {
    unsigned pos = 0, buttons = 0;
    if (!StdGetGamepad(0, pos, buttons))
        return "none";
    return std::to_string(pos) + "/" + std::to_string(buttons);
}

int main() {
    CHECK(state() == "none");
    // a keyboard with media keys that the system takes for a joystick, a pointer without buttons
    devices[0] = {true, false, {0}, std::vector<unsigned char>(6), {0}};
    devices[1] = {true, false, {0, 0}, {}, {}};
    CHECK(state() == "none");
    // the pad behind them, a stick that GLFW does not know
    devices[3] = {true, false, {0, 0, 0}, std::vector<unsigned char>(8), {0}};
    CHECK(state() == "0/0");
    // directions of the stick: nothing for small movements
    for (auto [x, y, pos] : {std::tuple<float, float, unsigned>{-1, 0, PAD_Left}, {1, 0, PAD_Right}, {0, -1, PAD_Up}, {0, 1, PAD_Down},
                             {-1, 1, PAD_Left | PAD_Down}, {0.3f, -0.3f, PAD_None}, {0.36f, 0, PAD_Right}}) {
        devices[3].axes = {x, y, 0};
        CHECK(state() == std::to_string(pos) + "/0");
    }
    // the directional pad moves and is no button
    devices[3].axes = {0, 0, 0};
    for (auto [hat, pos] : {std::pair<int, unsigned>{GLFW_HAT_LEFT, PAD_Left}, {GLFW_HAT_RIGHT, PAD_Right}, {GLFW_HAT_UP, PAD_Up}, {GLFW_HAT_DOWN, PAD_Down}}) {
        devices[3].hats = {(unsigned char)hat};
        CHECK(state() == std::to_string(pos) + "/0");
    }
    devices[3].hats = {0};
    devices[3].buttons[0] = devices[3].buttons[7] = GLFW_PRESS;
    CHECK(state() == "0/129");
    // a known game pad goes first
    devices[5] = {true, true, {0, 0}, std::vector<unsigned char>(11), {0}};
    devices[5].buttons[10] = GLFW_PRESS;
    CHECK(state() == "0/1024");
    unsigned pos = 0, buttons = 0;
    CHECK(StdGetGamepad(1, pos, buttons) && buttons == 129);
    CHECK(!StdGetGamepad(2, pos, buttons));

    // values of earlier versions: a stick at rest stays at rest
    for (auto [min, max] : {std::pair<int, int>{0, 0}, {0, 1}, {0, 32768}, {0, 65535}}) {
        StdSetGamepadCalibration(min, max, min, max);
        CHECK(state() == "0/1024");
    }
    // a worn stick after the reset: a third of the range it reaches
    StdResetGamepadCalibration();
    CHECK(state() == "0/1024");
    devices[5].axes = {0.6f, 0};
    CHECK(state() == std::to_string(PAD_Right) + "/1024");
    devices[5].axes = {0.25f, 0};
    CHECK(state() == std::to_string(PAD_Right) + "/1024");
    devices[5].axes = {0.15f, 0};
    CHECK(state() == "0/1024");

    CHECK(GetFirstSetBit(0) == -1 && GetFirstSetBit(1024) == 10);
    if (!failures)
        std::printf("ok\n");
    return failures != 0;
}
