/* Copyright (C) 1998-2000  Matthes Bender  RedWolf Design */

/* Handles Music.c4g and randomly plays songs */

#include <C4Include.h>

C4MusicSystem::C4MusicSystem() { Default(); }

C4MusicSystem::~C4MusicSystem() {}

BOOL C4MusicSystem::Init() {
  // The instruments (Windows: the system's synthesizer has them)
  Player.Open(Config.AtExePath(C4CFN_MidiInstruments));
  // Local music file
  if (Game.ScenarioFile.FindEntry(C4CFN_Music)) {
    if (!MusicFile.OpenAsChild(&Game.ScenarioFile, C4CFN_Music))
      return FALSE;
    sprintf(OSTR, LoadResStr(IDS_PRC_LOCALMUSIC), GetFilename(Game.ScenarioFile.GetName()), GetFilename(MusicFile.GetName()));
    Log(OSTR);
    pMusicFile = &MusicFile;
    return TRUE;
  }
  // Local midi files
  if (Game.ScenarioFile.FindEntry(C4CFN_MusicFiles)) {
    pMusicFile = &Game.ScenarioFile;
    return TRUE;
  }
  // Global music file
  if (MusicFile.Open(Config.AtExePath(C4CFN_Music))) {
    pMusicFile = &MusicFile;
    return TRUE;
  }
  // No music
  return FALSE;
}

void C4MusicSystem::Default() {
  pMusicFile = NULL;
  fPlaying = FALSE;
}

void C4MusicSystem::Clear() {
  // The instruments stay loaded for the next round
  Player.Stop();
  MusicFile.Close();
  pMusicFile = NULL;
}

void C4MusicSystem::Execute() {
  if (!Tick35) {
    // Song played to its end (MM_MCINOTIFY of the original): the next one is chosen at random
    if (fPlaying && Player.Finished())
      NotifySuccess();
    if (Config.Sound.RXMusic)
      if (!fPlaying)
        Play();
  }
}

BOOL C4MusicSystem::Play(const char *szSongname) {
  char songname[_MAX_FNAME + 1];

  // No music file: init
  if (!pMusicFile)
    if (!Init())
      return FALSE;

  // No instruments (no gm.dls) or no audio device: no song to load
  if (!Player.Ready())
    return FALSE;

  // Specific song
  if (szSongname && szSongname[0]) {
    SCopy(szSongname, songname);
    DefaultExtension(songname, "mid");
  }

  // Random song
  else {
    int song_num = pMusicFile->EntryCount(C4CFN_MusicFiles);
    if (!song_num)
      return FALSE;
    pMusicFile->ResetSearch();
    for (int cnt = SafeRandom(song_num); cnt >= 0; cnt--)
      if (!pMusicFile->FindNextEntry(C4CFN_MusicFiles, songname))
        return FALSE;
  }

  // Load song
  BYTE *song;
  int size;
  if (!pMusicFile->LoadEntry(songname, &song, &size))
    return FALSE;

  // Play song
  BOOL fSuccess = Player.Play(song, size, false);
  delete[] song;
  if (fSuccess)
    fPlaying = TRUE;
  return fSuccess;
}

void C4MusicSystem::NotifySuccess() { fPlaying = FALSE; }

BOOL C4MusicSystem::Stop() {
  Player.Stop();
  return TRUE;
}
