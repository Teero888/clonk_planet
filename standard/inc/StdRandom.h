/* Copyright (C) 1998-2000  Matthes Bender  RedWolf Design */

/* Some wrappers to runtime-library random */

extern int RandomCount;

// The generator of the original's runtime library (Microsoft Visual C++). The game is computed on
// every computer of a network game from the same seed: another rand() would lose the
// synchronization with the original engine and between platforms.
extern DWORD RandomHold;

inline void StdSRand(DWORD dwSeed) { RandomHold = dwSeed; }

inline int StdRand() {
  RandomHold = RandomHold * 214013u + 2531011u;
  return (RandomHold >> 16) & 0x7fff;
}

inline void Randomize() {
  StdSRand((DWORD)time(NULL));
  RandomCount = 0;
}

inline void FixedRandom(DWORD dwSeed) {
  StdSRand(dwSeed);
  RandomCount = 0;
}

inline int Random(int iRange) {
  RandomCount++;
  if (iRange == 0)
    return 0;
  return (StdRand() % iRange);
}
