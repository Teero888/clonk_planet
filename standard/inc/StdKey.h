/* Windows virtual key codes of GLFW keys, for the engine and the launcher: the configuration stores
   these numbers (Kbd1Key1, ...) */

#ifndef INC_StdKey
#define INC_StdKey

// Code of a key as in the original (WM_KEYDOWN): letters and signs go by their label on the current
// keyboard layout, digits by their place. 0 for an unknown key
int VirtualKey(int iGlfwKey, int iScancode);

// Label of a letter or sign key on the current keyboard layout (UTF-8), NULL if there is none
const char *VirtualKeyLabel(int iVirtualKey);

#endif
