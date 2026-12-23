/* Copyright (C) 1998-2000  Matthes Bender  RedWolf Design */

/* Simple joystick handling, for the engine and the launcher */

const unsigned int PAD_None = 0, PAD_Up = 1, PAD_Down = 2, PAD_Left = 4, PAD_Right = 8;

// The range of the stick (0 to 65535), it grows with the positions seen
void StdSetGamepadCalibration(int iMinX, int iMaxX, int iMinY, int iMaxY);
void StdGetGamepadCalibration(int &iMinX, int &iMaxX, int &iMinY, int &iMaxY);
void StdResetGamepadCalibration();

// Direction (stick or directional pad) and buttons of the game pad with this number, false if there is none
bool StdGetGamepad(int id, unsigned int &dwPos, unsigned int &dwButtons);

int GetFirstSetBit(unsigned int dwBitArray); // Returns -1 if no bit is set
