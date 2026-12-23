/* Copyright (C) 1998-2000  Matthes Bender  RedWolf Design */

/* Gamepad control */

class C4GamePadControl {
public:
  C4GamePadControl();

public:
  BOOL Status;
  int Plr;
  int GamePad;
  unsigned int Pos, Buttons;
  unsigned int LastPos, LastButtons;
  BOOL CallOkay;

public:
  BOOL AnyButtonDown();
  BOOL Initialize(int iPlr, int iGamepad);
  void Execute();
};
