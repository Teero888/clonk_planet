/* Copyright (C) 1998-2000  Matthes Bender  RedWolf Design */

/* Main program entry point */

#include <C4Include.h>
#include <string>

C4Application Application;
C4Engine Engine;
C4Console Console;
C4FullScreen FullScreen;
C4Game Game;

#ifdef C4SHAREWARE
C4ConfigShareware Config;
#else
C4Config Config;
#endif

static std::string cmdLine;

static int RunGame() {
  HINSTANCE hInst = 0;
  int nCmdShow = 1;

  // Init application
  if (!Application.Init(hInst, nCmdShow, (char *)cmdLine.c_str()))
    return C4XRV_Failure;

  // Execute application
  Application.Run();

  // Clean up resources before exiting (prevents AddressSanitizer/LeakSanitizer leak reports)
  FullScreen.Clear();
  Application.Clear();

  // Return exit code
  if (!Game.GameOver)
    return C4XRV_Aborted;
  return C4XRV_Completed;
}

int main(int argc, char **argv) {
  for (int i = 1; i < argc; i++) {
    if (i > 1)
      cmdLine += " ";
    std::string arg = argv[i];
    if (arg.find(' ') != std::string::npos && arg.find('"') == std::string::npos) {
      cmdLine += "\"" + arg + "\"";
    } else {
      cmdLine += arg;
    }
  }

#ifdef CLONK_SERVER
  return ServerMain(argc, argv, &RunGame);
#else
  return RunGame();
#endif
}
