/* Copyright (C) 1998-2000  Matthes Bender  RedWolf Design */

/* Simple joystick handling, for the engine and the launcher */

#include <StdJoystick.h>

#include <GLFW/glfw3.h>

#include <algorithm>

// The rest position of the stick and the smallest distance from it that counts as a direction
static const int StickCenter = 32768, StickMinRange = 3277;

static int iStdGamepadMinX = 0, iStdGamepadMaxX = 65535, iStdGamepadMinY = 0, iStdGamepadMaxY = 65535;

void StdSetGamepadCalibration(int iMinX, int iMaxX, int iMinY, int iMaxY) {
  iStdGamepadMinX = iMinX;
  iStdGamepadMaxX = iMaxX;
  iStdGamepadMinY = iMinY;
  iStdGamepadMaxY = iMaxY;
}

void StdGetGamepadCalibration(int &iMinX, int &iMaxX, int &iMinY, int &iMaxY) {
  iMinX = iStdGamepadMinX;
  iMaxX = iStdGamepadMaxX;
  iMinY = iStdGamepadMinY;
  iMaxY = iStdGamepadMaxY;
}

void StdResetGamepadCalibration() { StdSetGamepadCalibration(StickCenter, StickCenter, StickCenter, StickCenter); }

// The buttons without the directional pad, which GLFW puts behind them
static int GetButtonCount(int iJoystick) {
  int iButtons = 0, iHats = 0;
  glfwGetJoystickButtons(iJoystick, &iButtons);
  glfwGetJoystickHats(iJoystick, &iHats);
  return std::max(iButtons - 4 * iHats, 0);
}

// Some keyboards and mice are joysticks for the system as well: known game pads come first, then
// everything with a stick and buttons
static int FindGamepad(int id) {
  for (const bool fKnown : {true, false})
    for (int cnt = GLFW_JOYSTICK_1; cnt <= GLFW_JOYSTICK_LAST; cnt++) {
      if (!glfwJoystickPresent(cnt) || (glfwJoystickIsGamepad(cnt) == GLFW_TRUE) != fKnown)
        continue;
      int iAxes = 0;
      glfwGetJoystickAxes(cnt, &iAxes);
      if (iAxes >= 2 && GetButtonCount(cnt) >= 2 && id-- == 0)
        return cnt;
    }
  return -1;
}

// -1, 0 or 1: a third of the range in one direction, like the original
static int GetDirection(float fAxis, int &iMin, int &iMax) {
  const int iPos = (int)((fAxis + 1.0f) * 32767.5f + 0.5f);
  iMin = std::min(iMin, iPos);
  iMax = std::max(iMax, iPos);
  const int iRange = std::max(std::max(iMax - StickCenter, StickCenter - iMin) / 3, StickMinRange);
  return iPos < StickCenter - iRange ? -1 : iPos > StickCenter + iRange ? 1 : 0;
}

bool StdGetGamepad(int id, unsigned int &dwPos, unsigned int &dwButtons) {
  dwPos = PAD_None;
  dwButtons = 0;
  const int iJoystick = FindGamepad(id);
  if (iJoystick < 0)
    return false;

  int iCount = 0;
  if (const float *pAxes = glfwGetJoystickAxes(iJoystick, &iCount); pAxes && iCount >= 2) {
    const int iX = GetDirection(pAxes[0], iStdGamepadMinX, iStdGamepadMaxX);
    const int iY = GetDirection(pAxes[1], iStdGamepadMinY, iStdGamepadMaxY);
    dwPos |= (iX < 0 ? PAD_Left : iX > 0 ? PAD_Right : PAD_None) | (iY < 0 ? PAD_Up : iY > 0 ? PAD_Down : PAD_None);
  }

  // The directional pad moves as well
  const unsigned char *pHats = glfwGetJoystickHats(iJoystick, &iCount);
  if (pHats && iCount > 0 && !dwPos)
    dwPos = (pHats[0] & GLFW_HAT_LEFT ? PAD_Left : PAD_None) | (pHats[0] & GLFW_HAT_RIGHT ? PAD_Right : PAD_None) |
            (pHats[0] & GLFW_HAT_UP ? PAD_Up : PAD_None) | (pHats[0] & GLFW_HAT_DOWN ? PAD_Down : PAD_None);

  const int iButtons = std::min(GetButtonCount(iJoystick), 32);
  if (const unsigned char *pButtons = glfwGetJoystickButtons(iJoystick, &iCount))
    for (int cnt = 0; cnt < iButtons; cnt++)
      if (pButtons[cnt] == GLFW_PRESS)
        dwButtons |= 1u << cnt;
  return true;
}

int GetFirstSetBit(unsigned int dwBitArray) {
  for (int bitn = 0; bitn < 32; bitn++)
    if (dwBitArray & (1u << bitn))
      return bitn;

  return -1;
}
