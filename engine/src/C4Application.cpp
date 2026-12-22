/* Copyright (C) 1998-2000  Matthes Bender  RedWolf Design */

/* Main class to initialize configuration and execute the game */

#include <C4Include.h>
#include <thread>
#ifndef CLONK_SERVER
#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <StdKey.h>
#endif

C4Application::C4Application() {
  hInstance = NULL;
  hWindow = NULL;
  Active = FALSE;
  Fullscreen = FALSE;
}

C4Application::~C4Application() {
  Config.General.Definitions[0] = 0;
  if (!fDedicatedServer) // changes some settings for itself only
    Config.Save();
  CloseLog(Config.AtLogPath(C4CFN_Log));
}

extern std::thread::id g_mainThreadId;

BOOL C4Application::Init(HINSTANCE hInst, int nCmdShow, char *szCmdLine) {
  printf("Application::Init: %s\n", szCmdLine);
  g_mainThreadId = std::this_thread::get_id();

  // Set instance
  hInstance = hInst;

  // Config check
  Config.Init();
  Config.Load();

  // Init C4Group
  C4Group_SetMaker(Config.General.Name);
  C4Group_SetProcessCallback(&ProcessCallback);
  C4Group_SetTempPath(Config.General.TempPath);

  // Set resource for strings (and extended flag for second language)
  SetStringResource(hInstance, SEqualNoCase(Config.General.Language, "US"));

#ifdef C4SHAREWARE
  // Set external unscramble function for scrambled resource strings
  void UnscrambleString(char *szString);
  SetResourceStringUnscramble(UnscrambleString);
#endif

  // Set unregistered user name
  if (!Config.Registered())
    C4Group_SetMaker(LoadResStr(IDS_PRC_UNREGUSER));

  Fullscreen = TRUE;

  // Init carrier window
  printf("Console.Init...\n");
  if (!(hWindow = Console.Init(hInstance))) {
    Clear();
    return FALSE;
  }
  FullScreen.Init(hInstance);
  // Init engine
  printf("Engine.Init...\n");
  if (!Engine.Init(hInstance, hWindow, Fullscreen)) {
    Clear();
    return FALSE;
  }
  // The picture is always available, there are no lost DirectDraw surfaces after a task switch
  Active = TRUE;
  // Execute command line
  printf("Console.CommandLine...\n");
  if (!Console.CommandLine(szCmdLine))
    return FALSE;

  return TRUE;
}

void C4Application::Run() {
  // Main message loop
  while (TRUE)
    switch (HandleMessage()) {
    case 0:
      Execute();
      break;
    case 1:
      break;
    case 2:
      return;
    }
}

void C4Application::Clear() { Engine.Clear(); }

void C4Application::Execute() {
  // Drive engine flags on Linux
  static uint32_t lastTick = 0;
#ifdef CLONK_SERVER
  uint32_t now = time_msecs();
#else
  uint32_t now = glfwGetTime() * 1000;
#endif
  if (now - lastTick >= CRITICAL_MSEC) // ~35 FPS
  {
    Game.GameGo = TRUE;
    Game.GraphicsSystem.GraphicsGo = TRUE;
    Game.NextFrameTime = time_msecs() + CRITICAL_MSEC;
    lastTick = now;
  } else {
    std::this_thread::sleep_for(std::chrono::milliseconds(Game.WaitingForPlayers() ? 20 : 1));
  }

  // Game time (the SEC1_TIMER of the original)
  static uint32_t lastSecond = now;
  if (now - lastSecond >= 1000) {
    Game.Sec1Timer();
    lastSecond = now - (now - lastSecond) % 1000;
  }

  // Fullscreen mode
  if (Fullscreen)
    FullScreen.Execute();
  // Console mode
  else {
    Console.Execute();
    // In windowed mode on Linux, we still want the game to run and render to
    // our window
    FullScreen.Execute();
  }
}

void C4Application::Quit() { PostQuitMessage(0); }

BOOL C4Application::ProcessCallback(const char *szMessage, int iProcess) {
  Console.Out(szMessage);
  return TRUE;
}

#ifndef CLONK_SERVER
// Forward declare internal window handle from StdDDraw.cpp
extern "C" void *GetGLFWWindow();

// Was the last key an answer to the quit prompt or the end of the game? Then it is not for the chat, too
static bool g_keyForPrompt = false;

// Text for the chat line (WM_CHAR of the original)
static void ChatChar(char c) {
  if (!g_keyForPrompt)
    Game.GraphicsSystem.MessageBoard.CharIn(c);
}

static void glfw_char_callback(GLFWwindow *window, unsigned int codepoint) {
  // The characters that the game's 8 bit texts and its font have in common with Unicode
  if (Inside((int)codepoint, 0x20, 0x7E) || Inside((int)codepoint, 0xA0, 0xFF))
    ChatChar((char)codepoint);
}

static void glfw_key_callback(GLFWwindow *window, int key, int scancode, int action, int mods) {
  // Alt+Enter: full screen or window, also for the next games
  if (key == GLFW_KEY_ENTER && (mods & GLFW_MOD_ALT)) {
    if (action == GLFW_PRESS) {
      Engine.DDraw.SetFullscreen(!Engine.DDraw.IsFullscreen());
      Config.Graphics.Fullscreen = Engine.DDraw.IsFullscreen();
    }
    return;
  }
  if (action == GLFW_PRESS || action == GLFW_REPEAT) {
    g_keyForPrompt = FullScreen.HoldAbort || FullScreen.HoldGameOver;
    int vk = VirtualKey(key, scancode);
    switch (vk) {
    // Part of a combination
    case VK_LSHIFT:
    case VK_RSHIFT:
    case VK_LCONTROL:
    case VK_RCONTROL:
    case VK_LMENU:
    case VK_RMENU:
    case VK_LWIN:
    case VK_RWIN:
      return;
    // No answer to a prompt
    case VK_CAPITAL:
    case VK_NUMLOCK:
    case VK_SNAPSHOT:
      if (g_keyForPrompt)
        return;
      break;
    }
    // A key that is still held down does not answer a prompt or pause the game again
    if (action == GLFW_REPEAT && (g_keyForPrompt || vk == VK_PAUSE))
      return;
    if (vk)
      Game.KeyboardInput(vk, (mods & GLFW_MOD_ALT) != 0);
    // GLFW sends no characters for these keys
    if (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER)
      ChatChar('\r');
    else if (key == GLFW_KEY_BACKSPACE)
      ChatChar('\b');
  }
}

static void ScaleMouseCoordinate(GLFWwindow *window, double &xpos, double &ypos) {
  int win_w, win_h;
  glfwGetFramebufferSize(window, &win_w, &win_h);
  if (win_w <= 0 || win_h <= 0)
    return;

  // The cursor position is in units of the window, these are not pixels on a scaled display
  int unit_w, unit_h;
  glfwGetWindowSize(window, &unit_w, &unit_h);
  if (unit_w > 0 && unit_h > 0) {
    xpos = xpos * win_w / unit_w;
    ypos = ypos * win_h / unit_h;
  }

  float aspect_src = (float)Config.Graphics.ResX / Config.Graphics.ResY;
  float aspect_dst = (float)win_w / win_h;

  int draw_w = win_w;
  int draw_h = win_h;
  int draw_x = 0;
  int draw_y = 0;

  if (aspect_dst > aspect_src) {
    draw_w = (int)(win_h * aspect_src);
    draw_x = (win_w - draw_w) / 2;
  } else {
    draw_h = (int)(win_w / aspect_src);
    draw_y = (win_h - draw_h) / 2;
  }

  xpos = (xpos - draw_x) * Config.Graphics.ResX / draw_w;
  ypos = (ypos - draw_y) * Config.Graphics.ResY / draw_h;
}

static void glfw_mouse_button_callback(GLFWwindow *window, int button, int action, int mods) {
  // Game over: quit
  if (FullScreen.HoldGameOver && button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS) {
    FullScreen.Clear();
    return;
  }

  double xpos, ypos;
  glfwGetCursorPos(window, &xpos, &ypos);
  ScaleMouseCoordinate(window, xpos, ypos);

  WORD flags = 0;
  if (mods & GLFW_MOD_CONTROL)
    flags |= MK_CONTROL;
  if (mods & GLFW_MOD_SHIFT)
    flags |= MK_SHIFT;

  static double last_click_time = 0.0;
  static int last_button = -1;
  static double last_x = -1.0;
  static double last_y = -1.0;

  int c4button = C4MC_Button_None;
  if (button == GLFW_MOUSE_BUTTON_LEFT) {
    if (action == GLFW_PRESS) {
      double current_time = glfwGetTime();
      double dx = xpos - last_x;
      double dy = ypos - last_y;
      if (last_button == button && (current_time - last_click_time < 0.3) &&
          (dx < 5.0 && dx > -5.0) && (dy < 5.0 && dy > -5.0)) {
        c4button = C4MC_Button_LeftDouble;
      } else {
        c4button = C4MC_Button_LeftDown;
      }
      last_click_time = current_time;
      last_button = button;
      last_x = xpos;
      last_y = ypos;
    } else if (action == GLFW_RELEASE) {
      c4button = C4MC_Button_LeftUp;
    }
  } else if (button == GLFW_MOUSE_BUTTON_RIGHT) {
    if (action == GLFW_PRESS) {
      double current_time = glfwGetTime();
      double dx = xpos - last_x;
      double dy = ypos - last_y;
      if (last_button == button && (current_time - last_click_time < 0.3) &&
          (dx < 5.0 && dx > -5.0) && (dy < 5.0 && dy > -5.0)) {
        c4button = C4MC_Button_RightDouble;
      } else {
        c4button = C4MC_Button_RightDown;
      }
      last_click_time = current_time;
      last_button = button;
      last_x = xpos;
      last_y = ypos;
    } else if (action == GLFW_RELEASE) {
      c4button = C4MC_Button_RightUp;
    }
  }

  if (c4button != C4MC_Button_None) {
    Game.GraphicsSystem.MouseMove(c4button, (int)xpos, (int)ypos, flags);
  }
}

static void glfw_cursor_pos_callback(GLFWwindow *window, double xpos, double ypos) {
  ScaleMouseCoordinate(window, xpos, ypos);

  WORD flags = 0;
  if (glfwGetKey(window, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS || glfwGetKey(window, GLFW_KEY_RIGHT_CONTROL) == GLFW_PRESS)
    flags |= MK_CONTROL;
  if (glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS || glfwGetKey(window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS)
    flags |= MK_SHIFT;

  Game.GraphicsSystem.MouseMove(C4MC_Button_None, (int)xpos, (int)ypos, flags);
}

#endif
int C4Application::HandleMessage() {
#ifdef CLONK_SERVER
  if (ServerQuit()) {
    FullScreen.Clear();
    return 2;
  }
#else
  GLFWwindow *window = (GLFWwindow *)GetGLFWWindow();
  if (window) {
    if (glfwWindowShouldClose(window)) {
      printf("HandleMessage: glfwWindowShouldClose is TRUE\n");
      FullScreen.Clear();
      return 2;
    }
    static bool callbacksSet = false;
    if (!callbacksSet) {
      glfwSetKeyCallback(window, glfw_key_callback);
      glfwSetCharCallback(window, glfw_char_callback);
      glfwSetMouseButtonCallback(window, glfw_mouse_button_callback);
      glfwSetCursorPosCallback(window, glfw_cursor_pos_callback);
      callbacksSet = true;
    }
  }
  glfwPollEvents();
#endif

  // Process our message queue
  MSG msg;
  while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
    TranslateMessage(&msg);
    DispatchMessage(&msg);
  }

  return 0; // Drive Execute()
}
