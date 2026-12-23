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

#ifdef CLONK_SERVER
static const char *szHelp =
    "Clonk Planet dedicated server: hosts network games without a player of its own\n"
    "\n"
    "Usage: clonk_server <scenario.c4s> [definitions.c4d ...]\n"
    "\n"
    "  <scenario.c4s>        The scenario to host; it starts again after each round\n"
    "  [definitions.c4d ...] Object definitions to load\n"
    "  -h, --help            Show this help and exit\n"
    "\n"
    "Relative paths of these files start at the planet_data folder next to the program.\n"
    "Players connect to the TCP port 11111.\n"
    "\n"
    "Environment:\n"
    "  CLONK_CONFIG=<file>   Use this file (full path) instead of the clonk.ini of the user\n"
    "\n"
    "Example:\n"
    "  clonk_server Easy.c4f/Goldmine.c4s Objects.c4d\n";
#else
static const char *szHelp =
    "Clonk Planet engine\n"
    "\n"
    "Usage: clonk [options] <scenario.c4s> [player.c4p ...] [definitions.c4d ...]\n"
    "       clonk [options] --join=<address> [player.c4p ...]\n"
    "\n"
    "  <scenario.c4s>        The scenario to play (clonk_launcher has a menu to choose one)\n"
    "  [player.c4p ...]      Players that take part\n"
    "  [definitions.c4d ...] Object definitions to load\n"
    "\n"
    "Options:\n"
    "  --lobby               Host a network game and wait for players in the lobby\n"
    "  --join=<address>      Join the network game at this address\n"
    "  --headless            Run with a hidden window\n"
    "  -h, --help            Show this help and exit\n"
    "\n"
    "The spelling of the original (/Lobby, /Join:<address>) works as well.\n"
    "Relative paths of these files start at the planet_data folder next to the program.\n"
    "\n"
    "Environment:\n"
    "  CLONK_CONFIG=<file>   Use this file (full path) instead of the clonk.ini of the user\n"
    "\n"
    "Examples:\n"
    "  clonk Knights.c4f/Dunkelfels.c4s Joki.c4p Knights.c4d Objects.c4d --lobby\n"
    "  clonk Joki.c4p --join=127.0.0.1\n";
#endif

// Whether the command line has a scenario or a network game to join (see C4Game::ParseCommandLine)
static bool HasGame(int argc, char **argv) {
  for (int i = 1; i < argc; i++) {
    if (SEqualNoCase(GetExtension(argv[i]), "c4s") || SEqualNoCase(GetExtension(argv[i]), "c4f"))
      return true;
#ifndef CLONK_SERVER
    if (SEqualNoCase(argv[i], "--join") && i + 1 < argc)
      return true;
    if (SEqualNoCase(argv[i], "--join=", 7) || SEqualNoCase(argv[i], "/Join:", 6) || SSearchNoCase(argv[i], "clonk:"))
      return true;
#endif
  }
  return false;
}

int main(int argc, char **argv) {
  for (int i = 1; i < argc; i++)
    if (SEqualNoCase(argv[i], "--help") || SEqual(argv[i], "-h")) {
      fputs(szHelp, stdout);
      fflush(stdout);
      // Not return: the destructor of Application would save the settings, which are not loaded yet
      _Exit(0);
    }

  // Like the original, which has nothing to show without a scenario
  if (!HasGame(argc, argv)) {
    fprintf(stderr, "No scenario specified.\n\n%s", szHelp);
    fflush(stderr);
    _Exit(C4XRV_Failure);
  }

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
