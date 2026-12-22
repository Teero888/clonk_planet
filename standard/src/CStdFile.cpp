#include <zlib.h>
#define _ZLIB_H
/* Copyright (C) 1998-2000  Matthes Bender  RedWolf Design */

/* A handy wrapper class to gzio files */

#include <Compat.h>
#include <stdio.h>
#include <stdlib.h>

#include <Standard.h>
#include <StdFile.h>
#include <CStdFile.h>

// Reads a gzip file. zlib's own gzread does not know the group files of the original: the first two
// bytes of these are changed
struct CStdInflate {
  z_stream Stream;
  BYTE Input[16384];
  BOOL Start, End;

  CStdInflate() {
    memset(&Stream, 0, sizeof(Stream));
    Start = TRUE;
    End = FALSE;
  }
  ~CStdInflate() { inflateEnd(&Stream); }

  BOOL Init() { return inflateInit2(&Stream, 16 + MAX_WBITS) == Z_OK; }

  void Rewind(FILE *hFile) {
    rewind(hFile);
    inflateReset(&Stream);
    Stream.avail_in = 0;
    Start = TRUE;
    End = FALSE;
  }

  int Read(FILE *hFile, BYTE *bpBuffer, int iSize) {
    Stream.next_out = bpBuffer;
    Stream.avail_out = iSize;
    while (Stream.avail_out && !End) {
      if (!Stream.avail_in) {
        Stream.next_in = Input;
        Stream.avail_in = (uInt)fread(Input, 1, sizeof(Input), hFile);
        if (!Stream.avail_in)
          break;
        if (Start && Stream.avail_in >= 2) {
          Input[0] = 0x1f;
          Input[1] = 0x8b;
        }
        Start = FALSE;
      }
      // End of the data or an error
      if (inflate(&Stream, Z_NO_FLUSH) != Z_OK)
        End = TRUE;
    }
    return iSize - Stream.avail_out;
  }
};

CStdFile::CStdFile() {
  Status = FALSE;
  hFile = NULL;
  hgzFile = NULL;
  pInflate = NULL;
  ClearBuffer();
  ModeWrite = FALSE;
  Name[0] = 0;
}

CStdFile::~CStdFile() { Close(); }

BOOL CStdFile::Create(const char *szFilename, BOOL fCompressed) {
  SCopy(szFilename, Name, _MAX_PATH);
  // Set modes
  ModeWrite = TRUE;
  // Open standard file
  if (fCompressed) {
    if (!(hgzFile = gzopen(Name, "wb1")))
      return FALSE;
  } else {
    if (!(hFile = fopen(Name, "wb")))
      return FALSE;
  }
  // Reset buffer
  ClearBuffer();
  // Set status
  Status = TRUE;
  return TRUE;
}

BOOL CStdFile::Open(const char *szFilename, BOOL fCompressed) {
  SCopy(szFilename, Name, _MAX_PATH);
  // Set modes
  ModeWrite = FALSE;
  hgzFile = NULL;
  pInflate = NULL;
  // Open file
  if (!(hFile = fopen(Name, "rb")))
    return FALSE;
  // Compressed, if it starts like that
  if (fCompressed) {
    BYTE bMagic[2] = {0, 0};
    BOOL fMagic = (fread(bMagic, 1, 2, hFile) == 2);
    rewind(hFile);
    if (fMagic && ((bMagic[0] == 0x1f && bMagic[1] == 0x8b) || (bMagic[0] == 0x1e && bMagic[1] == 0x8c))) {
      pInflate = new CStdInflate;
      if (!pInflate->Init()) {
        Close();
        return FALSE;
      }
    }
  }
  // Reset buffer
  ClearBuffer();
  // Set status
  Status = TRUE;
  return TRUE;
}

BOOL CStdFile::Close() {
  BOOL rval = TRUE;
  Status = FALSE;
  Name[0] = 0;
  // Save buffer if in write mode
  if (ModeWrite && BufferLoad)
    if (!SaveBuffer())
      rval = FALSE;
  // Close file(s)
  if (hgzFile)
    if (gzclose(hgzFile) != Z_OK)
      rval = FALSE;
  if (hFile)
    if (fclose(hFile) != 0)
      rval = FALSE;
  delete pInflate;
  pInflate = NULL;
  hgzFile = NULL;
  hFile = NULL;
  return rval;
}

BOOL CStdFile::Read(void *pBuffer, int iSize, BOOL fPacked, int *ipFSize) {
  int transfer;
  if (!pBuffer)
    return FALSE;
  if (ModeWrite)
    return FALSE;
  BYTE *bypBuffer = (BYTE *)pBuffer;
  while (iSize > 0) {
    // Valid data in the buffer: Transfer as much as possible
    if (BufferLoad > BufferPtr) {
      transfer = Min(BufferLoad - BufferPtr, iSize);
      MemCopy(Buffer + BufferPtr, bypBuffer, transfer);
      BufferPtr += transfer;
      bypBuffer += transfer;
      iSize -= transfer;
    }

    // Buffer empty: Load
    else if (!LoadBuffer())
      return FALSE;
  }
  return TRUE;
}

int CStdFile::LoadBuffer() {
  if (pInflate)
    BufferLoad = pInflate->Read(hFile, Buffer, CStdFileBufSize);
  else if (hFile)
    BufferLoad = fread(Buffer, 1, CStdFileBufSize, hFile);
  else
    BufferLoad = 0;
  BufferPtr = 0;
  return BufferLoad;
}

BOOL CStdFile::SaveBuffer() {
  int saved = 0;
  if (hFile)
    saved = fwrite(Buffer, 1, BufferLoad, hFile);
  else if (hgzFile)
    saved = gzwrite(hgzFile, Buffer, BufferLoad);
  if (saved != BufferLoad)
    return FALSE;
  BufferLoad = 0;
  return TRUE;
}

void CStdFile::ClearBuffer() { BufferLoad = BufferPtr = 0; }

BOOL CStdFile::Write(void *pBuffer, int iSize, BOOL fPacked, int *ipFSize) {
  int transfer;
  if (!pBuffer)
    return FALSE;
  if (!ModeWrite)
    return FALSE;
  BYTE *bypBuffer = (BYTE *)pBuffer;
  while (iSize > 0) {
    // Space in buffer: Transfer as much as possible
    if (BufferLoad < CStdFileBufSize) {
      transfer = Min(CStdFileBufSize - BufferLoad, iSize);
      memcpy(Buffer + BufferLoad, bypBuffer, transfer);
      BufferLoad += transfer;
      bypBuffer += transfer;
      iSize -= transfer;
    }
    // Buffer full: Save
    else if (!SaveBuffer())
      return FALSE;
  }
  return TRUE;
}

BOOL CStdFile::WriteString(const char *szStr) {
  BYTE nl[2] = {0x0D, 0x0A};
  if (!szStr)
    return FALSE;
  int size = SLen(szStr);
  if (!Write((void *)szStr, size))
    return FALSE;
  if (!Write(nl, 2))
    return FALSE;
  return TRUE;
}

BOOL CStdFile::Rewind() {
  if (ModeWrite)
    return FALSE;
  ClearBuffer();
  if (pInflate)
    pInflate->Rewind(hFile);
  else if (hFile)
    rewind(hFile);
  return TRUE;
}

BOOL CStdFile::Advance(int iOffset, BOOL fPacked) {
  BYTE buf;
  while (iOffset > 0) {
    if (!Read(&buf, 1, fPacked))
      return FALSE;
    iOffset--;
  }
  return TRUE;
}

BOOL CStdFile::Save(const char *szFilename, BYTE *bpBuf, int iSize, BOOL fCompressed) {
  if (!bpBuf || (iSize < 1))
    return FALSE;
  if (!Create(szFilename, fCompressed))
    return FALSE;
  if (!Write(bpBuf, iSize))
    return FALSE;
  if (!Close())
    return FALSE;
  return TRUE;
}

BOOL CStdFile::Load(const char *szFilename, BYTE **lpbpBuf, int *ipSize, int iAppendZeros, BOOL fCompressed) {
  int iSize = fCompressed ? UncompressedFileSize(szFilename) : FileSize(szFilename);
  if (!lpbpBuf || (iSize < 1))
    return FALSE;
  if (!Open(szFilename, fCompressed))
    return FALSE;
  if (!(*lpbpBuf = new BYTE[iSize + iAppendZeros]))
    return FALSE;
  if (!Read(*lpbpBuf, iSize)) {
    delete[] *lpbpBuf;
    return FALSE;
  }
  if (iAppendZeros)
    ZeroMem((*lpbpBuf) + iSize, iAppendZeros);
  if (ipSize)
    *ipSize = iSize;
  Close();
  return TRUE;
}

int UncompressedFileSize(const char *szFilename) {
  int rval = 0;
  BYTE buf;
  CStdFile hFile;
  if (!hFile.Open(szFilename, TRUE))
    return 0;
  while (hFile.Read(&buf, 1))
    rval++;
  return rval;
}
