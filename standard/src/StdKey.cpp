/* Windows virtual key codes of GLFW keys, for the engine and the launcher */

#include <GLFW/glfw3.h>
#include <Compat.h>
#include <StdKey.h>

#ifdef _WIN32
extern "C" __declspec(dllimport) unsigned int __stdcall MapVirtualKeyA(unsigned int uCode, unsigned int uMapType);
#endif

// The sign keys: GLFW names them by their place on a US keyboard. Windows gives them other codes on
// a German one, and the default controls of keyboard 3 are made for that
static const struct {
  int Key;
  char Sign;
  int Code;
  int GermanCode;
  const char *GermanSign;
} SignKeys[] = {
    {GLFW_KEY_SEMICOLON, ';', VK_OEM_1, VK_OEM_3, "\xC3\x96"},
    {GLFW_KEY_EQUAL, '=', VK_OEM_PLUS, VK_OEM_6, "\xC2\xB4"},
    {GLFW_KEY_COMMA, ',', VK_OEM_COMMA, VK_OEM_COMMA, ","},
    {GLFW_KEY_MINUS, '-', VK_OEM_MINUS, VK_OEM_4, "\xC3\x9F"},
    {GLFW_KEY_PERIOD, '.', VK_OEM_PERIOD, VK_OEM_PERIOD, "."},
    {GLFW_KEY_SLASH, '/', VK_OEM_2, VK_OEM_MINUS, "-"},
    {GLFW_KEY_GRAVE_ACCENT, '`', VK_OEM_3, VK_OEM_5, "^"},
    {GLFW_KEY_LEFT_BRACKET, '[', VK_OEM_4, VK_OEM_1, "\xC3\x9C"},
    {GLFW_KEY_BACKSLASH, '\\', VK_OEM_5, VK_OEM_2, "#"},
    {GLFW_KEY_RIGHT_BRACKET, ']', VK_OEM_6, VK_OEM_PLUS, "+"},
    {GLFW_KEY_APOSTROPHE, '\'', VK_OEM_7, VK_OEM_7, "\xC3\x84"},
};

const int SignKeyCount = sizeof(SignKeys) / sizeof(SignKeys[0]);
const int LayoutKeyCount = 26 + SignKeyCount;

// Letters, then signs
static int LayoutKey(int iIndex) { return iIndex < 26 ? GLFW_KEY_A + iIndex : SignKeys[iIndex - 26].Key; }

// A keyboard with an O umlaut to the right of the L
static bool GermanLayout() {
  const char *szLabel = glfwGetKeyName(GLFW_KEY_SEMICOLON, 0);
  return szLabel && !strcmp(szLabel, "\xC3\xB6");
}

// Code of each letter and sign key on the current keyboard layout
static void GetLayoutCodes(int *ipCodes) {
#ifdef _WIN32
  for (int cnt = 0; cnt < LayoutKeyCount; cnt++)
    ipCodes[cnt] = MapVirtualKeyA(glfwGetKeyScancode(LayoutKey(cnt)) & 0xFF, 1 /* MAPVK_VSC_TO_VK */);
#else
  const bool fGerman = GermanLayout();
  int iPlaceCodes[LayoutKeyCount];
  bool fUsed[256] = {};
  auto Take = [&](int iKey, int iCode) {
    if (!iCode || ipCodes[iKey] || fUsed[iCode])
      return;
    ipCodes[iKey] = iCode;
    fUsed[iCode] = true;
  };
  // By the label
  for (int cnt = 0; cnt < LayoutKeyCount; cnt++) {
    ipCodes[cnt] = 0;
    iPlaceCodes[cnt] = cnt < 26 ? 'A' + cnt : fGerman ? SignKeys[cnt - 26].GermanCode : SignKeys[cnt - 26].Code;
    const char *szLabel = glfwGetKeyName(LayoutKey(cnt), 0);
    if (!szLabel || !szLabel[0] || szLabel[1])
      continue;
    const char c = szLabel[0];
    if (c >= 'a' && c <= 'z')
      Take(cnt, c - 'a' + 'A');
    else if (c >= 'A' && c <= 'Z')
      Take(cnt, c);
    else if (!fGerman)
      for (int iSign = 0; iSign < SignKeyCount; iSign++)
        if (SignKeys[iSign].Sign == c)
          Take(cnt, SignKeys[iSign].Code);
  }
  // Other labels by the place, and never two keys with the same code
  for (int cnt = 0; cnt < LayoutKeyCount; cnt++)
    Take(cnt, iPlaceCodes[cnt]);
  for (int cnt = 0; cnt < LayoutKeyCount; cnt++)
    for (int iCode : iPlaceCodes)
      Take(cnt, iCode);
#endif
}

int VirtualKey(int iGlfwKey, int iScancode) {
  if (iGlfwKey >= GLFW_KEY_0 && iGlfwKey <= GLFW_KEY_9)
    return '0' + (iGlfwKey - GLFW_KEY_0);
  if (iGlfwKey >= GLFW_KEY_F1 && iGlfwKey <= GLFW_KEY_F24)
    return VK_F1 + (iGlfwKey - GLFW_KEY_F1);
  if (iGlfwKey >= GLFW_KEY_KP_0 && iGlfwKey <= GLFW_KEY_KP_9)
    return VK_NUMPAD0 + (iGlfwKey - GLFW_KEY_KP_0);
  for (int cnt = 0; cnt < LayoutKeyCount; cnt++)
    if (LayoutKey(cnt) == iGlfwKey) {
      int iCodes[LayoutKeyCount];
      GetLayoutCodes(iCodes);
      return iCodes[cnt];
    }
  switch (iGlfwKey) {
  case GLFW_KEY_SPACE: return VK_SPACE;
  // The key between the left Shift and the Y or Z: its name depends on the system
  case GLFW_KEY_WORLD_1: return VK_OEM_102;
  case GLFW_KEY_WORLD_2: return VK_OEM_102;
  case GLFW_KEY_ESCAPE: return VK_ESCAPE;
  case GLFW_KEY_ENTER: return VK_RETURN;
  case GLFW_KEY_KP_ENTER: return VK_RETURN;
  case GLFW_KEY_TAB: return VK_TAB;
  case GLFW_KEY_BACKSPACE: return VK_BACK;
  case GLFW_KEY_INSERT: return VK_INSERT;
  case GLFW_KEY_DELETE: return VK_DELETE;
  case GLFW_KEY_RIGHT: return VK_RIGHT;
  case GLFW_KEY_LEFT: return VK_LEFT;
  case GLFW_KEY_DOWN: return VK_DOWN;
  case GLFW_KEY_UP: return VK_UP;
  case GLFW_KEY_PAGE_UP: return VK_PRIOR;
  case GLFW_KEY_PAGE_DOWN: return VK_NEXT;
  case GLFW_KEY_HOME: return VK_HOME;
  case GLFW_KEY_END: return VK_END;
  case GLFW_KEY_CAPS_LOCK: return VK_CAPITAL;
  case GLFW_KEY_SCROLL_LOCK: return VK_SCROLL;
  case GLFW_KEY_NUM_LOCK: return VK_NUMLOCK;
  case GLFW_KEY_PRINT_SCREEN: return VK_SNAPSHOT;
  case GLFW_KEY_PAUSE: return VK_PAUSE;
  case GLFW_KEY_KP_DECIMAL: return VK_DECIMAL;
  case GLFW_KEY_KP_DIVIDE: return VK_DIVIDE;
  case GLFW_KEY_KP_MULTIPLY: return VK_MULTIPLY;
  case GLFW_KEY_KP_SUBTRACT: return VK_SUBTRACT;
  case GLFW_KEY_KP_ADD: return VK_ADD;
  case GLFW_KEY_KP_EQUAL: return VK_OEM_PLUS;
  case GLFW_KEY_LEFT_SHIFT: return VK_LSHIFT;
  case GLFW_KEY_RIGHT_SHIFT: return VK_RSHIFT;
  case GLFW_KEY_LEFT_CONTROL: return VK_LCONTROL;
  case GLFW_KEY_RIGHT_CONTROL: return VK_RCONTROL;
  case GLFW_KEY_LEFT_ALT: return VK_LMENU;
  case GLFW_KEY_RIGHT_ALT: return VK_RMENU;
  case GLFW_KEY_LEFT_SUPER: return VK_LWIN;
  case GLFW_KEY_RIGHT_SUPER: return VK_RWIN;
  case GLFW_KEY_MENU: return VK_APPS;
  default: return 0;
  }
}

const char *VirtualKeyLabel(int iVirtualKey) {
  if (iVirtualKey == VK_OEM_102) {
    const char *szLabel = glfwGetKeyName(GLFW_KEY_WORLD_1, 0);
    return szLabel ? szLabel : glfwGetKeyName(GLFW_KEY_WORLD_2, 0);
  }
  int iCodes[LayoutKeyCount];
  GetLayoutCodes(iCodes);
  for (int cnt = 0; cnt < LayoutKeyCount; cnt++)
    if (iCodes[cnt] == iVirtualKey) {
      const char *szLabel = glfwGetKeyName(LayoutKey(cnt), 0);
      // (GLFW has no names for dead keys)
      return szLabel || cnt < 26 || !GermanLayout() ? szLabel : SignKeys[cnt - 26].GermanSign;
    }
  return NULL;
}
