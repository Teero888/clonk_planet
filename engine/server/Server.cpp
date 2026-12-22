/* The dedicated server (clonk_server): hosts network games without a player, window or sound of its
   own. This file has its main loop and takes the place of the modules it is built without. */

#include <C4Include.h>
#include <DSoundX.h>

#include <errno.h>
#include <signal.h>
#include <string>
#include <vector>
#ifdef _WIN32
#include <process.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif
#endif

//--------------------------------- Rounds --------------------------------------------------------

static volatile sig_atomic_t g_fQuit = 0;
static volatile sig_atomic_t g_iRound = 0; // process of the running round

static void OnQuitSignal(int iSignal) {
  g_fQuit = 1;
#ifndef _WIN32
  if (g_iRound > 0)
    kill((pid_t)g_iRound, SIGTERM);
#endif
}

BOOL ServerQuit() { return g_fQuit; }

// Every round has its own process, as in the original, where the engine ends with the round. So a
// round always starts from scratch and nothing that happens in it can stop the server.
int ServerMain(int argc, char **argv, int (*fnRound)()) {
  setvbuf(stdout, NULL, _IOLBF, BUFSIZ); // the log is read while the server runs
  signal(SIGINT, OnQuitSignal);
  signal(SIGTERM, OnQuitSignal);
#ifdef _WIN32
  if (getenv("CLONK_SERVER_ROUND"))
    return fnRound();
  _putenv("CLONK_SERVER_ROUND=1");
  std::vector<std::string> Quoted;
  for (int i = 0; i < argc; i++)
    Quoted.push_back(std::string("\"") + argv[i] + "\"");
  std::vector<const char *> Args;
  for (const std::string &sArg : Quoted)
    Args.push_back(sArg.c_str());
  Args.push_back(NULL);
  char szProgram[_MAX_PATH + 1];
  if (!GetModuleFileName(NULL, szProgram, _MAX_PATH))
    return C4XRV_Failure;
#endif
  while (!g_fQuit) {
#ifdef _WIN32
    const int iResult = (int)_spawnv(_P_WAIT, szProgram, Args.data());
#else
    const pid_t iProcess = fork();
    if (iProcess == 0) {
#ifdef __linux__
      prctl(PR_SET_PDEATHSIG, SIGTERM); // no round without its server
#endif
      return fnRound();
    }
    if (iProcess < 0)
      return C4XRV_Failure;
    g_iRound = iProcess;
    if (g_fQuit)
      kill(iProcess, SIGTERM);
    int iStatus = 0;
    while (waitpid(iProcess, &iStatus, 0) < 0 && errno == EINTR)
      ;
    g_iRound = 0;
    const int iResult = WIFEXITED(iStatus) ? WEXITSTATUS(iStatus) : -1;
#endif
    if (g_fQuit)
      break;
    // The round could not start: it would not be different the next time
    if (iResult == C4XRV_Failure)
      return iResult;
    if (iResult != 0) {
      printf("Server: the round ended unexpectedly (%d)\n", iResult);
      Sleep(2000);
    }
    printf("Server: next round\n");
  }
  return 0;
}

//--------------------------------- No text -------------------------------------------------------

CStdFont::CStdFont() { Default(); }
CStdFont::~CStdFont() {}
void CStdFont::Default() {}
void CStdFont::Clear() {}
BOOL CStdFont::Init(HDC hDC, const char *szFontname, int iSize) { return TRUE; }
BOOL CStdFont::TextExtent(const char *szText, int &rWdt, int &rHgt) {
  rWdt = rHgt = 1;
  return TRUE;
}
BOOL CStdFont::TextOut(const char *szText, SURFACE sfcDest, int iTx, int iTy, int iFCol, int iBCol, BYTE byForm) { return TRUE; }
BOOL CStdFont::StringOut(const char *szText, SURFACE sfcDest, int iTx, int iTy, int iFCol, int iBCol, BYTE byForm) { return TRUE; }
int CStdFont::GetTextHeight(const char *szText) { return 1; }
int CStdFont::GetTextWidth(const char *szText) { return 1; }

//--------------------------------- No sound ------------------------------------------------------

BOOL InitDirectSound(HWND hwnd) { return FALSE; }
void DeInitDirectSound() {}
CSoundObject *DSndObjCreate(BYTE *bpWaveBuf, int iWaveSize, int iConcurrent) { return NULL; }
void DSndObjDestroy(CSoundObject *pSO) {}
BOOL DSndObjPlay(CSoundObject *pSO, DWORD dwPlayFlags) { return FALSE; }
BOOL DSndObjStop(CSoundObject *pSO) { return FALSE; }
BOOL DSndObjPlaying(CSoundObject *pSO) { return FALSE; }
BOOL DSndObjSetVolume(CSoundObject *pSO, intptr_t lVolume) { return FALSE; }
BOOL DSndObjGetVolume(CSoundObject *pSO, intptr_t *plVolume) { return FALSE; }

struct MidiPlayer::State {};
MidiPlayer::MidiPlayer() {}
MidiPlayer::~MidiPlayer() {}
void MidiPlayer::Open(const std::string &instruments) {}
void MidiPlayer::Close() {}
bool MidiPlayer::Ready() { return false; }
bool MidiPlayer::Play(const void *data, size_t size, bool loop) { return false; }
void MidiPlayer::Stop() {}
bool MidiPlayer::Finished() { return true; }

//--------------------------------- No input ------------------------------------------------------

BOOL StdSetGamepadCalibration(int iMinX, int iMaxX, int iMinY, int iMaxY) { return FALSE; }
BOOL StdGetGamepadCalibration(int &iMinX, int &iMaxX, int &iMinY, int &iMaxY) { return FALSE; }
BOOL StdGetGamepad(int id, BOOL fExtended, DWORD &dwPos, DWORD &dwButtons) { return FALSE; }
BOOL StdGetJoyPos(int id, BOOL fExtended, DWORD &dwXPos, DWORD &dwYPos, DWORD &dwButtons) { return FALSE; }
int GetFirstSetBit(DWORD dwBitArray) { return -1; }
