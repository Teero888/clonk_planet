#include <C4Include.h>
#ifndef CLONK_SERVER
#include <GL/glew.h>
#include <GLFW/glfw3.h>
#if !defined(_WIN32) && !defined(__APPLE__)
#include <EngineIcon.h>
#define CLONK_WINDOW_ICON
#endif
#else // The server has the surfaces in memory only
typedef unsigned int GLuint;
#endif
#include <vector>
#include <iostream>
#include <fstream>
#include <string.h>
#include <thread>
#include <algorithm>
#include <math.h>
#include <limits.h>

struct CGLSurface {
  int w, h, pitch;
  uint8_t *bits;
  GLuint tex;
  GLuint fbo;
  bool dirty_cpu;
  bool dirty_gpu;
  uint8_t ColorKey;
  bool useColorKey;
  int ClipX1, ClipY1, ClipX2, ClipY2;
  bool fClipped;
};

// Global instance
CStdDDraw *lpDDraw = NULL;
#ifndef CLONK_SERVER
static GLFWwindow *g_window = NULL;
// Position and size of the window to return to from full screen
static struct {
  int iX, iY, iWdt, iHgt;
  BOOL fMaximized;
} g_windowRect;
static GLuint g_paletteTex = 0;
static GLuint g_shaderProgramScreen = 0;
static GLuint g_shaderProgramBlit = 0;
static GLuint g_shaderProgramSolid = 0;
static GLuint g_vao = 0, g_vbo = 0;
#endif
extern std::thread::id g_mainThreadId;

#ifndef CLONK_SERVER
extern "C" void *GetGLFWWindow() { return (void *)g_window; }

static void DebugLog(const char *msg) {
  std::ofstream out("/tmp/clonk_debug.log", std::ios::app);
  out << "[Thread " << std::this_thread::get_id() << "] " << msg << std::endl;
}

static void glfwErrorCallback(int error, const char *description) {
  char buf[1024];
  sprintf(buf, "GLFW Error (%d): %s", error, description);
  DebugLog(buf);
  std::cerr << buf << std::endl;
}

#ifdef CLONK_WINDOW_ICON
// The icon of the original engine (engine/res/cp.ico): its pictures with 256 colors
static void SetWindowIcon(GLFWwindow *pWindow) {
#ifdef GLFW_PLATFORM_WAYLAND
  if (glfwGetPlatform() == GLFW_PLATFORM_WAYLAND)
    return; // no window icons there
#endif
  auto Get = [](size_t iPos, int iBytes) {
    uint32_t iValue = 0;
    while (iBytes--)
      iValue = iValue << 8 | EngineIcon[iPos + iBytes];
    return iValue;
  };
  std::vector<std::vector<unsigned char>> Pixels;
  std::vector<GLFWimage> Images;
  for (uint32_t cnt = 0; cnt < Get(4, 2); cnt++) {
    // BITMAPINFOHEADER with twice the height, palette, picture and mask bottom up
    const size_t iInfo = Get(6 + 16 * cnt + 12, 4), iPalette = iInfo + 40, iBits = iPalette + 256 * 4;
    const int iWdt = Get(iInfo + 4, 4), iHgt = Get(iInfo + 8, 4) / 2;
    if (Get(iInfo + 14, 2) != 8)
      continue;
    const int iPitch = (iWdt + 3) / 4 * 4, iMaskPitch = (iWdt + 31) / 32 * 4;
    std::vector<unsigned char> RGBA;
    for (int y = iHgt - 1; y >= 0; y--)
      for (int x = 0; x < iWdt; x++) {
        const unsigned char *pColor = &EngineIcon[iPalette + 4 * EngineIcon[iBits + y * iPitch + x]];
        const bool fMasked = EngineIcon[iBits + iHgt * iPitch + y * iMaskPitch + x / 8] >> (7 - x % 8) & 1;
        RGBA.insert(RGBA.end(), {pColor[2], pColor[1], pColor[0], (unsigned char)(fMasked ? 0 : 255)});
      }
    Pixels.push_back(std::move(RGBA));
    Images.push_back({iWdt, iHgt, Pixels.back().data()});
  }
  glfwSetWindowIcon(pWindow, (int)Images.size(), Images.data());
}
#endif

static void glfwWindowSizeCallback(GLFWwindow *window, int width, int height) {
  // Not used yet, engine uses fixed ResX/ResY
}

static const char *vertexShaderSrc = R"(
#version 330 core
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aTexCoord;
out vec2 TexCoord;
uniform mat4 projection;
void main() {
    gl_Position = projection * vec4(aPos, 0.0, 1.0);
    TexCoord = aTexCoord;
}
)";

static const char *fragmentShaderScreenSrc = R"(
#version 330 core
out vec4 FragColor;
in vec2 TexCoord;
uniform usampler2D texImage;
uniform sampler1D texPalette;
uniform uint colKey;
uniform bool useColKey;
void main() {
    ivec2 size = textureSize(texImage, 0);
    ivec2 itexCoord = clamp(ivec2(TexCoord * vec2(size)), ivec2(0), size - ivec2(1));
    uint idx = texelFetch(texImage, itexCoord, 0).r;
    if (useColKey && idx == colKey) discard;
    FragColor = texelFetch(texPalette, int(idx), 0);
}
)";

static const char *fragmentShaderBlitSrc = R"(
#version 330 core
layout(location = 0) out uint Index;
in vec2 TexCoord;
uniform usampler2D texImage;
uniform uint colKey;
uniform bool useColKey;
void main() {
    ivec2 size = textureSize(texImage, 0);
    ivec2 itexCoord = clamp(ivec2(TexCoord * vec2(size)), ivec2(0), size - ivec2(1));
    uint idx = texelFetch(texImage, itexCoord, 0).r;
    if (useColKey && idx == colKey) discard;
    Index = idx;
}
)";

static const char *fragmentShaderSolidSrc = R"(
#version 330 core
layout(location = 0) out uint Index;
uniform uint color;
void main() {
    Index = color;
}
)";

static GLuint CompileShader(GLenum type, const char *source) {
  GLuint shader = glCreateShader(type);
  glShaderSource(shader, 1, &source, NULL);
  glCompileShader(shader);
  int success;
  glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
  if (!success) {
    char infoLog[512];
    glGetShaderInfoLog(shader, 512, NULL, infoLog);
    DebugLog("Shader Compile Error");
    DebugLog(infoLog);
  }
  return shader;
}

static GLuint CreateProgram(const char *vsSrc, const char *fsSrc) {
  GLuint vs = CompileShader(GL_VERTEX_SHADER, vsSrc);
  GLuint fs = CompileShader(GL_FRAGMENT_SHADER, fsSrc);
  GLuint program = glCreateProgram();
  glAttachShader(program, vs);
  glAttachShader(program, fs);
  glLinkProgram(program);
  int success;
  glGetProgramiv(program, GL_LINK_STATUS, &success);
  if (!success) {
    char infoLog[512];
    glGetProgramInfoLog(program, 512, NULL, infoLog);
    DebugLog("Program Link Error");
    DebugLog(infoLog);
  }
  glDeleteShader(vs);
  glDeleteShader(fs);
  return program;
}

static void GetOrthoMatrix(float *mat, float left, float right, float bottom, float top) {
  memset(mat, 0, 16 * sizeof(float));
  if (right - left == 0.0f || top - bottom == 0.0f) {
    mat[0] = 1.0f;
    mat[5] = 1.0f;
    mat[10] = 1.0f;
    mat[15] = 1.0f;
    return;
  }
  mat[0] = 2.0f / (right - left);
  mat[5] = 2.0f / (top - bottom);
  mat[10] = -1.0f;
  mat[12] = -(right + left) / (right - left);
  mat[13] = -(top + bottom) / (top - bottom);
  mat[15] = 1.0f;
}

static void SyncSurfaceGPU(CGLSurface *surf) {
  if (surf && surf->dirty_cpu && surf->tex && std::this_thread::get_id() == g_mainThreadId) {
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glBindTexture(GL_TEXTURE_2D, surf->tex);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, surf->w, surf->h, GL_RED_INTEGER, GL_UNSIGNED_BYTE, surf->bits);
    glBindTexture(GL_TEXTURE_2D, 0);
    surf->dirty_cpu = false;
  }
}

static void SyncSurfaceCPU(CGLSurface *surf) {
  if (surf && surf->dirty_gpu && surf->fbo && std::this_thread::get_id() == g_mainThreadId) {
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, surf->fbo);
    glReadPixels(0, 0, surf->w, surf->h, GL_RED_INTEGER, GL_UNSIGNED_BYTE, surf->bits);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    surf->dirty_gpu = false;
  }
}

#else
static void DebugLog(const char *msg) {}
static void SyncSurfaceCPU(CGLSurface *surf) {}
static const GLuint g_shaderProgramBlit = 0, g_shaderProgramSolid = 0;
#endif

// Blits are clipped on the back buffer and where the clipper has been applied to
static bool HasClipper(CGLSurface *surf) { return surf->fClipped || (lpDDraw && surf == (CGLSurface *)lpDDraw->lpBack); }

// Drawing is done in memory unless the surface's current picture is on the graphics card. The
// landscape is drawn this way: the polygons, patterns and clipping are the original's to the pixel,
// all players of a network game need the same landscape.
static bool DrawInMemory(CGLSurface *surf) { return !surf->dirty_gpu || !surf->fbo; }

#ifndef CLONK_SERVER
static void DrawHardwareQuad(CGLSurface *src, CGLSurface *dst, int tx, int ty, int twdt, int thgt, int sx = 0, int sy = 0, int swdt = -1, int shgt = -1, bool useScissor = true, float angle = 0.0f,
                            bool fSrcColKey = true, GLuint program = 0, uint32_t color = 0) {
  if ((!src || !src->tex) && program != g_shaderProgramSolid)
    return;
  if (twdt <= 0 || thgt <= 0) return;
  if (src) {
    if (swdt == -1)
      swdt = src->w;
    if (shgt == -1)
      shgt = src->h;
    SyncSurfaceGPU(src);
  }

  if (dst) {
    SyncSurfaceGPU(dst);
    glBindFramebuffer(GL_FRAMEBUFFER, dst->fbo);
    glViewport(0, 0, dst->w, dst->h);
    dst->dirty_gpu = true;
  } else {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    int w, h;
    glfwGetFramebufferSize(g_window, &w, &h);
    glViewport(0, 0, w, h);
  }

  if (useScissor && lpDDraw) {
    int w, h;
    if (dst) {
      w = dst->w;
      h = dst->h;
    } else
      glfwGetFramebufferSize(g_window, &w, &h);
    // The clip values reach from INT_MIN to INT_MAX if there is no clipper
    int scX = std::max(0, lpDDraw->ClipX1), scY = std::max(0, lpDDraw->ClipY1);
    int scW = std::max(0, std::min(w - 1, lpDDraw->ClipX2) - scX + 1), scH = std::max(0, std::min(h - 1, lpDDraw->ClipY2) - scY + 1);

    glEnable(GL_SCISSOR_TEST);
    glScissor(scX, dst ? scY : h - scY - scH, scW, scH);
  } else {
    glDisable(GL_SCISSOR_TEST);
  }

  if (program == 0)
    program = g_shaderProgramScreen;
  glUseProgram(program);

  float projection[16];
  if (dst) {
    GetOrthoMatrix(projection, 0.0f, (float)dst->w, 0.0f, (float)dst->h);
  } else {
    int w, h;
    glfwGetFramebufferSize(g_window, &w, &h);
    GetOrthoMatrix(projection, 0.0f, (float)w, (float)h, 0.0f);
  }
  glUniformMatrix4fv(glGetUniformLocation(program, "projection"), 1, GL_FALSE, projection);

  if (src) {
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, src->tex);
    glUniform1i(glGetUniformLocation(program, "texImage"), 0);
    bool activeColKey = src->useColorKey && fSrcColKey;
    if (program == g_shaderProgramScreen) {
      glActiveTexture(GL_TEXTURE1);
      glBindTexture(GL_TEXTURE_1D, g_paletteTex);
      glUniform1i(glGetUniformLocation(program, "texPalette"), 1);
      glUniform1ui(glGetUniformLocation(program, "colKey"), (uint32_t)src->ColorKey);
      glUniform1i(glGetUniformLocation(program, "useColKey"), activeColKey ? 1 : 0);
    } else if (program == g_shaderProgramBlit) {
      glUniform1ui(glGetUniformLocation(program, "colKey"), (uint32_t)src->ColorKey);
      glUniform1i(glGetUniformLocation(program, "useColKey"), activeColKey ? 1 : 0);
    }
  }

  if (program == g_shaderProgramSolid) {
    glUniform1ui(glGetUniformLocation(program, "color"), color);
  }

  float u1 = src ? (float)sx / src->w : 0.0f;
  float v1 = src ? (float)sy / src->h : 0.0f;
  float u2 = src ? (float)(sx + swdt) / src->w : 1.0f;
  float v2 = src ? (float)(sy + shgt) / src->h : 1.0f;

  float midX = tx + twdt / 2.0f;
  float midY = ty + thgt / 2.0f;
  float angle_rad = angle * 3.14159265f / 180.0f;
  float s = sin(angle_rad);
  float c = cos(angle_rad);

  auto rotate = [&](float x, float y, float &rx, float &ry) {
    float dx = x - midX;
    float dy = y - midY;
    rx = midX + dx * c - dy * s;
    ry = midY + dx * s + dy * c;
  };

  float rx0, ry0, rx1, ry1, rx2, ry2, rx3, ry3;
  rotate((float)tx, (float)ty, rx0, ry0);
  rotate((float)tx + twdt, (float)ty, rx1, ry1);
  rotate((float)tx + twdt, (float)ty + thgt, rx2, ry2);
  rotate((float)tx, (float)ty + thgt, rx3, ry3);

  float vertices[] = {rx0, ry0, u1, v1, rx1, ry1, u2, v1, rx2, ry2, u2, v2, rx2, ry2, u2, v2, rx3, ry3, u1, v2, rx0, ry0, u1, v1};

  glBindVertexArray(g_vao);
  glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
  glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STREAM_DRAW);
  glDrawArrays(GL_TRIANGLES, 0, 6);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  glBindVertexArray(0);
  glDisable(GL_SCISSOR_TEST);
}

#else
// Without a graphics card: a plain copy, neither stretched nor turned. That is all the game itself
// needs (the solid masks of the objects), everything else is for the picture only.
static void DrawHardwareQuad(CGLSurface *src, CGLSurface *dst, int tx, int ty, int twdt, int thgt, int sx, int sy, int swdt, int shgt, bool useScissor, float angle, bool fSrcColKey, GLuint program = 0,
                            uint32_t color = 0) {
  if (!src || !dst || twdt != swdt || thgt != shgt || angle != 0.0f)
    return;
  int x1 = 0, y1 = 0, x2 = dst->w - 1, y2 = dst->h - 1;
  if (useScissor && lpDDraw) {
    x1 = std::max(x1, lpDDraw->ClipX1);
    y1 = std::max(y1, lpDDraw->ClipY1);
    x2 = std::min(x2, lpDDraw->ClipX2);
    y2 = std::min(y2, lpDDraw->ClipY2);
  }
  for (int y = std::max(ty, y1); y <= std::min(ty + thgt - 1, y2); y++)
    for (int x = std::max(tx, x1); x <= std::min(tx + twdt - 1, x2); x++) {
      // Outside of the source: its edge, as on the graphics card (GL_CLAMP_TO_EDGE)
      const int fx = std::min(std::max(sx + x - tx, 0), src->w - 1), fy = std::min(std::max(sy + y - ty, 0), src->h - 1);
      const uint8_t c = src->bits[fy * src->pitch + fx];
      if (!fSrcColKey || !src->useColorKey || c != src->ColorKey)
        dst->bits[y * dst->pitch + x] = c;
    }
}
#endif

CStdDDraw::CStdDDraw() {
  lpPrimary = NULL;
  lpBack = NULL;
  lpDirectDraw = NULL;
  lpPalette = NULL;
  lpClipper = NULL;
  lpWindowClipper = NULL;
  fBackAttached = FALSE;
  fPageLock = FALSE;
  Pattern = NULL;
  PatWdt = PatHgt = PatWdtMod = PatHgtMod = 0;
  PatQuickMod = FALSE;
  Default();
  lpDDraw = this;
}

CStdDDraw::~CStdDDraw() {
  Clear();
  if (lpDDraw == this)
    lpDDraw = NULL;
}

void CStdDDraw::Default() {
  ClipX1 = ClipY1 = StoreClipX1 = StoreClipY1 = INT_MIN;
  ClipX2 = ClipY2 = StoreClipX2 = StoreClipY2 = INT_MAX;
}

void CStdDDraw::Clear() {
  if (std::this_thread::get_id() != g_mainThreadId)
    return;
  DebugLog("DDraw Clear");
#ifndef CLONK_SERVER
  if (g_window) {
    glfwDestroyWindow(g_window);
    g_window = NULL;
  }
  glfwTerminate();
#endif
}

BOOL CStdDDraw::Init(HWND hWnd, BOOL Fullscreen, int iResX, int iResY, BOOL fUsePageLock) {
  g_mainThreadId = std::this_thread::get_id();
  DebugLog("DDraw Init Start");

  if (iResX <= 0 || iResX > 4096)
    iResX = 640;
  if (iResY <= 0 || iResY > 4096)
    iResY = 480;

#ifndef CLONK_SERVER
  glfwSetErrorCallback(glfwErrorCallback);

  if (!glfwInit())
    return FALSE;
  printf("glfwInit successful\n");
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
  if (getenv("CLONK_TEST_HEADLESS"))
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
  else
    glfwWindowHint(GLFW_VISIBLE, GLFW_TRUE);
  glfwWindowHint(GLFW_DOUBLEBUFFER, GLFW_TRUE);

  // Full screen: the monitor keeps its mode, the picture is scaled
  GLFWmonitor *pMonitor = Fullscreen && !getenv("CLONK_TEST_HEADLESS") ? glfwGetPrimaryMonitor() : NULL;
  const GLFWvidmode *pMode = pMonitor ? glfwGetVideoMode(pMonitor) : NULL;
  if (pMode) {
    glfwWindowHint(GLFW_RED_BITS, pMode->redBits);
    glfwWindowHint(GLFW_GREEN_BITS, pMode->greenBits);
    glfwWindowHint(GLFW_BLUE_BITS, pMode->blueBits);
    glfwWindowHint(GLFW_REFRESH_RATE, pMode->refreshRate);
    printf("glfwCreateWindow(%dx%d, full screen)...\n", pMode->width, pMode->height);
    g_window = glfwCreateWindow(pMode->width, pMode->height, "Clonk Planet", pMonitor, NULL);
    // The window after leaving full screen: in the middle of the monitor
    int iX = 0, iY = 0, iWdt = 0, iHgt = 0;
    glfwGetMonitorWorkarea(pMonitor, &iX, &iY, &iWdt, &iHgt);
    g_windowRect = {iX + std::max(0, (iWdt - iResX) / 2), iY + std::max(0, (iHgt - iResY) / 2), iResX, iResY, FALSE};
  }
  if (!g_window) {
    printf("glfwCreateWindow(%dx%d)...\n", iResX, iResY);
    g_window = glfwCreateWindow(iResX, iResY, "Clonk Planet", NULL, NULL);
  }
  if (!g_window)
    return FALSE;
  printf("glfwCreateWindow successful\n");
#ifdef CLONK_WINDOW_ICON
  SetWindowIcon(g_window);
#endif

  glfwMakeContextCurrent(g_window);
  glfwSetWindowSizeCallback(g_window, glfwWindowSizeCallback);
  glfwSwapInterval(1);

  printf("glewInit...\n");
  glewExperimental = GL_TRUE;
  if (glewInit() != GLEW_OK)
    return FALSE;
  printf("glewInit successful\n");
  glGetError();

  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

  glGenTextures(1, &g_paletteTex);
  glBindTexture(GL_TEXTURE_1D, g_paletteTex);
  glTexImage1D(GL_TEXTURE_1D, 0, GL_RGB8, 256, 0, GL_RGB, GL_UNSIGNED_BYTE, NULL);
  glTexParameteri(GL_TEXTURE_1D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_1D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_1D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  uint8_t dummyPal[768] = {0};
  glTexSubImage1D(GL_TEXTURE_1D, 0, 0, 256, GL_RGB, GL_UNSIGNED_BYTE, dummyPal);
  glBindTexture(GL_TEXTURE_1D, 0);

  g_shaderProgramScreen = CreateProgram(vertexShaderSrc, fragmentShaderScreenSrc);
  g_shaderProgramBlit = CreateProgram(vertexShaderSrc, fragmentShaderBlitSrc);
  g_shaderProgramSolid = CreateProgram(vertexShaderSrc, fragmentShaderSolidSrc);

  glGenVertexArrays(1, &g_vao);
  glGenBuffers(1, &g_vbo);
  glBindVertexArray(g_vao);
  glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
  glEnableVertexAttribArray(0);
  glEnableVertexAttribArray(1);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void *)0);
  glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void *)(2 * sizeof(float)));
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  glBindVertexArray(0);

#endif
  lpPrimary = CreateSurface(iResX, iResY);
  lpBack = CreateSurface(iResX, iResY);

  DebugLog("DDraw Init Successful");
  return TRUE;
}

#ifndef CLONK_SERVER
BOOL CStdDDraw::PageFlip() {
  if (std::this_thread::get_id() != g_mainThreadId)
    return FALSE;
  if (!g_window || !lpBack)
    return FALSE;

  CGLSurface *surf = (CGLSurface *)lpBack;
  if (surf->w <= 0 || surf->h <= 0)
    return FALSE;

  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glClearColor(0, 0, 0, 1);
  glClear(GL_COLOR_BUFFER_BIT);

  int win_w, win_h;
  glfwGetFramebufferSize(g_window, &win_w, &win_h);

  if (win_w > 0 && win_h > 0) {
    float aspect_src = (float)surf->w / surf->h;
    float aspect_dst = (float)win_w / win_h;

    int draw_w = win_w;
    int draw_h = win_h;
    int draw_x = 0;
    int draw_y = 0;

    if (aspect_dst > aspect_src) {
      // Window is wider than source, pillarbox
      draw_w = (int)(win_h * aspect_src);
      draw_x = (win_w - draw_w) / 2;
    } else {
      // Window is taller than source, letterbox
      draw_h = (int)(win_w / aspect_src);
      draw_y = (win_h - draw_h) / 2;
    }

    DrawHardwareQuad(surf, nullptr, draw_x, draw_y, draw_w, draw_h, 0, 0, -1, -1, false, 0.0f, false, g_shaderProgramScreen);
  }

  glfwSwapBuffers(g_window);
  glfwPollEvents();

  if (glfwWindowShouldClose(g_window)) {
    DebugLog("Window close requested");
    exit(0);
  }

  return TRUE;
}

BOOL CStdDDraw::SetPrimaryPalette(BYTE *pBuf) {
  if (std::this_thread::get_id() != g_mainThreadId)
    return FALSE;
  if (!g_paletteTex || !pBuf)
    return FALSE;
  glBindTexture(GL_TEXTURE_1D, g_paletteTex);
  glTexSubImage1D(GL_TEXTURE_1D, 0, 0, 256, GL_RGB, GL_UNSIGNED_BYTE, pBuf);
  glBindTexture(GL_TEXTURE_1D, 0);
  return TRUE;
}

BOOL CStdDDraw::SetPrimaryPaletteQuad(BYTE *pBuf) {
  if (std::this_thread::get_id() != g_mainThreadId)
    return FALSE;
  if (!g_paletteTex || !pBuf)
    return FALSE;
  BYTE rgb[768];
  for (int i = 0; i < 256; i++) {
    rgb[i * 3 + 0] = pBuf[i * 4 + 2];
    rgb[i * 3 + 1] = pBuf[i * 4 + 1];
    rgb[i * 3 + 2] = pBuf[i * 4 + 0];
  }
  glBindTexture(GL_TEXTURE_1D, g_paletteTex);
  glTexSubImage1D(GL_TEXTURE_1D, 0, 0, 256, GL_RGB, GL_UNSIGNED_BYTE, rgb);
  glBindTexture(GL_TEXTURE_1D, 0);
  return TRUE;
}

#else
BOOL CStdDDraw::PageFlip() { return TRUE; }
BOOL CStdDDraw::SetPrimaryPalette(BYTE *pBuf) { return TRUE; }
BOOL CStdDDraw::SetPrimaryPaletteQuad(BYTE *pBuf) { return TRUE; }
#endif

BOOL CStdDDraw::AttachPrimaryPalette(SURFACE sfcSurface) { return TRUE; }
BOOL CStdDDraw::GetPrimaryClipper(int &rX1, int &rY1, int &rX2, int &rY2) {
  rX1 = ClipX1;
  rY1 = ClipY1;
  rX2 = ClipX2;
  rY2 = ClipY2;
  return TRUE;
}
BOOL CStdDDraw::SetPrimaryClipper(int iX1, int iY1, int iX2, int iY2) {
  ClipX1 = iX1;
  ClipY1 = iY1;
  ClipX2 = iX2;
  ClipY2 = iY2;
  return TRUE;
}
BOOL CStdDDraw::SubPrimaryClipper(int iX1, int iY1, int iX2, int iY2) {
  // Store current primary clipper
  GetPrimaryClipper(StoreClipX1, StoreClipY1, StoreClipX2, StoreClipY2);
  // Set sub primary clipper
  return SetPrimaryClipper(std::max(iX1, StoreClipX1), std::max(iY1, StoreClipY1), std::min(iX2, StoreClipX2), std::min(iY2, StoreClipY2));
}
BOOL CStdDDraw::RestorePrimaryClipper() { return SetPrimaryClipper(StoreClipX1, StoreClipY1, StoreClipX2, StoreClipY2); }
BOOL CStdDDraw::NoPrimaryClipper() {
  ClipX1 = ClipY1 = INT_MIN;
  ClipX2 = ClipY2 = INT_MAX;
  return TRUE;
}

BOOL CStdDDraw::ApplyPrimaryClipper(SURFACE sfcSurface) {
  if (!sfcSurface)
    return FALSE;
  CGLSurface *s = (CGLSurface *)sfcSurface;
  s->fClipped = true;
  return TRUE;
}

BOOL CStdDDraw::DetachPrimaryClipper(SURFACE sfcSurface) {
  if (!sfcSurface)
    return FALSE;
  CGLSurface *s = (CGLSurface *)sfcSurface;
  s->fClipped = false;
  return TRUE;
}

BYTE *CStdDDraw::LockSurface(SURFACE sfcSurface, int &lPitch, int *lpSfcWdt, int *lpSfcHgt) {
  if (!sfcSurface)
    return NULL;
  CGLSurface *s = (CGLSurface *)sfcSurface;
  lPitch = s->pitch;
  if (lpSfcWdt)
    *lpSfcWdt = s->w;
  if (lpSfcHgt)
    *lpSfcHgt = s->h;
  
  SyncSurfaceCPU(s);
  s->dirty_cpu = true;
  return s->bits;
}

void CStdDDraw::UnLockSurface(SURFACE sfcSurface) {}

BOOL CStdDDraw::GetSurfaceSize(SURFACE sfcSurface, int &iWdt, int &iHgt) {
  if (!sfcSurface)
    return FALSE;
  CGLSurface *s = (CGLSurface *)sfcSurface;
  iWdt = s->w;
  iHgt = s->h;
  return TRUE;
}

HDC CStdDDraw::GetSurfaceDC(SURFACE sfcSurface) { return NULL; }

BOOL CStdDDraw::WipeSurface(SURFACE sfcSurface) {
  if (!sfcSurface)
    return FALSE;
  CGLSurface *s = (CGLSurface *)sfcSurface;
#ifndef CLONK_SERVER
  if (s->fbo && std::this_thread::get_id() == g_mainThreadId) {
    glBindFramebuffer(GL_FRAMEBUFFER, s->fbo);
    GLuint clearIdx = 0;
    glClearBufferuiv(GL_COLOR, 0, &clearIdx);
    s->dirty_gpu = true;
  } else
#endif
  {
    memset(s->bits, 0, s->pitch * s->h);
    s->dirty_cpu = true;
  }
  return TRUE;
}

SURFACE CStdDDraw::DuplicateSurface(SURFACE sfcSurface) {
  if (!sfcSurface)
    return NULL;
  CGLSurface *s = (CGLSurface *)sfcSurface;
  SURFACE ns = CreateSurface(s->w, s->h);
  if (!ns)
    return NULL;
  CGLSurface *ns2 = (CGLSurface *)ns;
  
  SyncSurfaceCPU(s);
  
  memcpy(ns2->bits, s->bits, s->pitch * s->h);
  ns2->dirty_cpu = true;
  return ns;
}

void CStdDDraw::DestroySurface(SURFACE sfcSurface) {
  if (!sfcSurface)
    return;
  CGLSurface *s = (CGLSurface *)sfcSurface;
#ifndef CLONK_SERVER
  if (std::this_thread::get_id() == g_mainThreadId) {
    if (s->tex) glDeleteTextures(1, &s->tex);
    if (s->fbo) glDeleteFramebuffers(1, &s->fbo);
  }
#endif
  if (s->bits)
    delete[] s->bits;
  delete s;
}

SURFACE CStdDDraw::CreateSurface(int iWdt, int iHgt) {
  if (iWdt <= 0)
    iWdt = 1;
  if (iHgt <= 0)
    iHgt = 1;
  CGLSurface *s = new CGLSurface();
  s->w = iWdt;
  s->h = iHgt;
  s->pitch = iWdt;
  s->bits = new uint8_t[s->pitch * s->h + 32]; // Padding for driver block-writes
  memset(s->bits, 0, s->pitch * s->h + 32);
  s->ColorKey = 0;
  s->useColorKey = true;
  s->fClipped = false;

#ifndef CLONK_SERVER
  if (std::this_thread::get_id() == g_mainThreadId && g_window) {
    glGenTextures(1, &s->tex);
    glBindTexture(GL_TEXTURE_2D, s->tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8UI, s->w, s->h, 0, GL_RED_INTEGER, GL_UNSIGNED_BYTE, s->bits);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);

    glGenFramebuffers(1, &s->fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, s->fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s->tex, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
  } else {
    s->tex = 0;
    s->fbo = 0;
  }
#else
  s->tex = 0;
  s->fbo = 0;
#endif
  s->dirty_cpu = false;
  s->dirty_gpu = false;
  return (SURFACE)s;
}

void CStdDDraw::SurfaceShiftColor(SURFACE sfcSfc, int iShift) {
  SurfaceShiftColorRange(sfcSfc, 0, 255, iShift);
}

void CStdDDraw::SurfaceShiftColorRange(SURFACE sfcSfc, int iRngLo, int iRngHi, int iShift) {
  if (!sfcSfc)
    return;
  CGLSurface *s = (CGLSurface *)sfcSfc;
  SyncSurfaceCPU(s);
  for (int i = 0; i < s->pitch * s->h; i++) {
    if (Inside((int)s->bits[i], iRngLo, iRngHi)) {
      s->bits[i] += iShift; // wraps around as in the original
    }
  }
  s->dirty_cpu = true;
}

void CStdDDraw::SurfaceAllowColor(SURFACE sfcSfc, BYTE iRngLo, BYTE iRngHi, BOOL fAllowZero) {
  BYTE *sfcbuf, *lbuf;
  int xcnt, ycnt, pitch, wdt, hgt;
  if (iRngHi < iRngLo) return;
  if (!(sfcbuf = LockSurface(sfcSfc, pitch, &wdt, &hgt))) return;
  for (ycnt = 0; ycnt < hgt; ycnt++) {
    lbuf = sfcbuf + pitch * ycnt;
    for (xcnt = 0; xcnt < wdt; xcnt++, lbuf++) {
      if ((*lbuf != 0) || !fAllowZero) {
        if ((*lbuf < iRngLo) || (*lbuf > iRngHi)) {
          *lbuf = iRngLo + *lbuf % (iRngHi - iRngLo + 1);
        }
      }
    }
  }
  UnLockSurface(sfcSfc);
}

BOOL CStdDDraw::BlitFast(SURFACE sfcSource, int fx, int fy, SURFACE sfcTarget, int tx, int ty, int wdt, int hgt) { 
  return Blit(sfcSource, fx, fy, wdt, hgt, sfcTarget, tx, ty, wdt, hgt, TRUE); 
}

BOOL CStdDDraw::Blit(SURFACE sfcSource, int fx, int fy, int fwdt, int fhgt, SURFACE sfcTarget, int tx, int ty, int twdt, int thgt, BOOL fSrcColKey) {
  if (!sfcSource || !sfcTarget)
    return FALSE;
  CGLSurface *src = (CGLSurface *)sfcSource;
  CGLSurface *dst = (CGLSurface *)sfcTarget;
  if (twdt <= 0 || thgt <= 0) return FALSE;

  DrawHardwareQuad(src, dst, tx, ty, twdt, thgt, fx, fy, fwdt, fhgt, HasClipper(dst), 0.0f, fSrcColKey != 0, g_shaderProgramBlit);
  return TRUE;
}

BOOL CStdDDraw::BlitRotate(SURFACE sfcSource, int fx, int fy, int fwdt, int fhgt, SURFACE sfcTarget, int tx, int ty, int twdt, int thgt, int iAngle) {
  if (!sfcSource || !sfcTarget)
    return FALSE;
  CGLSurface *src = (CGLSurface *)sfcSource;
  CGLSurface *dst = (CGLSurface *)sfcTarget;

  DrawHardwareQuad(src, dst, tx, ty, twdt, thgt, fx, fy, fwdt, fhgt, HasClipper(dst), (float)iAngle / 100.0f, true, g_shaderProgramBlit);
  return TRUE;
}

BOOL CStdDDraw::BlitRotateOriginal(SURFACE sfcSource, int fx, int fy, int fwdt, int fhgt, SURFACE sfcTarget, int tx, int ty, int twdt, int thgt, int iAngle) {
  return BlitRotate(sfcSource, fx, fy, fwdt, fhgt, sfcTarget, tx, ty, twdt, thgt, iAngle);
}

BOOL CStdDDraw::BlitSurface(SURFACE sfcSurface, SURFACE sfcTarget, int tx, int ty) {
  int w, h;
  if (!GetSurfaceSize(sfcSurface, w, h))
    return FALSE;
  return Blit(sfcSurface, 0, 0, w, h, sfcTarget, tx, ty, w, h, TRUE);
}

BOOL CStdDDraw::BlitSurfaceTile(SURFACE sfcSurface, SURFACE sfcTarget, int iToX, int iToY, int iToWdt, int iToHgt, int iOffsetX, int iOffsetY, BOOL fSrcColKey) {
  int iSourceWdt, iSourceHgt;
  if (!sfcTarget || !GetSurfaceSize(sfcSurface, iSourceWdt, iSourceHgt))
    return FALSE;
  CGLSurface *src = (CGLSurface *)sfcSurface;
  CGLSurface *dst = (CGLSurface *)sfcTarget;
  bool fMemory = DrawInMemory(dst) && !HasClipper(dst);
  if (fMemory)
    SyncSurfaceCPU(src);
  // Vertical blits
  for (int iY = iToY + iOffsetY; iY < iToY + iToHgt - 1; iY += iSourceHgt)
    if (iY + iSourceHgt >= iToY) {
      // Vertical blit size
      int iBlitY = std::max(iToY - iY, 0), iBlitHgt = std::min(iSourceHgt, iToY + iToHgt - 1 - iY + 1) - iBlitY;
      // Horizontal blits
      for (int iX = iToX + iOffsetX; iX < iToX + iToWdt - 1; iX += iSourceWdt)
        if (iX + iSourceWdt >= iToX) {
          // Horizontal blit size
          int iBlitX = std::max(iToX - iX, 0), iBlitWdt = std::min(iSourceWdt, iToX + iToWdt - 1 - iX + 1) - iBlitX;
          if (iBlitWdt <= 0 || iBlitHgt <= 0)
            continue;
          if (!fMemory) {
            if (!Blit(sfcSurface, iBlitX, iBlitY, iBlitWdt, iBlitHgt, sfcTarget, iX + iBlitX, iY + iBlitY, iBlitWdt, iBlitHgt, fSrcColKey))
              return FALSE;
            continue;
          }
          for (int cy = iBlitY; cy < iBlitY + iBlitHgt; cy++)
            for (int cx = iBlitX; cx < iBlitX + iBlitWdt; cx++) {
              int tx = iX + cx, ty = iY + cy;
              BYTE c = src->bits[cy * src->pitch + cx];
              if ((c || !fSrcColKey) && tx >= 0 && tx < dst->w && ty >= 0 && ty < dst->h)
                dst->bits[ty * dst->pitch + tx] = c;
            }
        }
    }
  if (fMemory)
    dst->dirty_cpu = true;
  return TRUE;
}

BOOL CStdDDraw::BlitSurface2Window(SURFACE sfcSource, int fX, int fY, int fWdt, int fHgt, HWND hWnd, int tX, int tY, int tWdt, int tHgt) { return TRUE; }

BOOL CStdDDraw::InitFont(const char *szFontName, int iSize) { return Font.Init(NULL, szFontName, iSize); }
BOOL CStdDDraw::TextExtent(const char *szString, int &rWdt, int &rHgt) { return Font.TextExtent(szString, rWdt, rHgt); }
int CStdDDraw::TextHeight(const char *szText) { return Font.GetTextHeight(szText); }
int CStdDDraw::TextWidth(const char *szText) { return Font.GetTextWidth(szText); }
BOOL CStdDDraw::TextOut(const char *szText, SURFACE sfcDest, int iTx, int iTy, int iFCol, int iBCol, BYTE byForm) { return Font.TextOut(szText, sfcDest, iTx, iTy, iFCol, iBCol, byForm); }
BOOL CStdDDraw::StringOut(const char *szText, SURFACE sfcDest, int iTx, int iTy, int iFCol, int iBCol, BYTE byForm) { return Font.StringOut(szText, sfcDest, iTx, iTy, iFCol, iBCol, byForm); }

BOOL CStdDDraw::SetPixel(SURFACE sfcDest, int tx, int ty, BYTE col) {
  if (!sfcDest)
    return FALSE;
  if (!Inside(tx, ClipX1, ClipX2) || !Inside(ty, ClipY1, ClipY2))
    return FALSE;
  CGLSurface *dst = (CGLSurface *)sfcDest;
  SyncSurfaceCPU(dst);
  if (tx >= 0 && tx < dst->w && ty >= 0 && ty < dst->h) {
    dst->bits[ty * dst->pitch + tx] = col;
    dst->dirty_cpu = true;
  }
  return TRUE;
}

BYTE CStdDDraw::GetPixel(SURFACE sfcSource, int fx, int fy) {
  if (!sfcSource)
    return 0;
  CGLSurface *src = (CGLSurface *)sfcSource;
  SyncSurfaceCPU(src);
  if (fx >= 0 && fx < src->w && fy >= 0 && fy < src->h) {
    return src->bits[fy * src->pitch + fx];
  }
  return 0;
}

void CStdDDraw::DrawBox(SURFACE sfcDest, int x1, int y1, int x2, int y2, BYTE col) {
  if (!sfcDest)
    return;
  CGLSurface *dst = (CGLSurface *)sfcDest;
  if (x2 < x1 || y2 < y1) return;

  if (Pattern || DrawInMemory(dst)) {
    SyncSurfaceCPU(dst);
    if (x1 < std::max(0, ClipX1)) x1 = std::max(0, ClipX1);
    if (x2 > std::min(dst->w - 1, ClipX2)) x2 = std::min(dst->w - 1, ClipX2);
    if (y1 < std::max(0, ClipY1)) y1 = std::max(0, ClipY1);
    if (y2 > std::min(dst->h - 1, ClipY2)) y2 = std::min(dst->h - 1, ClipY2);
    if (x1 > x2 || y1 > y2) return;

    for (int y = y1; y <= y2; y++) {
      uint8_t *pLine = dst->bits + y * dst->pitch;
      uint8_t *bypPatLine;
      if (!Pattern) {
        memset(pLine + x1, col, x2 - x1 + 1);
      } else if (PatQuickMod) {
        bypPatLine = Pattern + PatWdt * (y & PatHgtMod);
        for (int x = x1; x <= x2; x++) {
          pLine[x] = col + bypPatLine[x & PatWdtMod];
        }
      } else {
        bypPatLine = Pattern + PatWdt * (y % PatHgt);
        for (int x = x1; x <= x2; x++) {
          pLine[x] = col + bypPatLine[x % PatWdt];
        }
      }
    }
    dst->dirty_cpu = true;
    return;
  }

  DrawHardwareQuad(nullptr, dst, x1, y1, x2 - x1 + 1, y2 - y1 + 1, 0, 0, -1, -1, true, 0.0f, false, g_shaderProgramSolid, (uint32_t)col);
}

void CStdDDraw::DrawBoxColorTable(SURFACE sfcDest, int x1, int y1, int x2, int y2, BYTE *bypColorTable) {
  if (!sfcDest || !bypColorTable)
    return;
  CGLSurface *dst = (CGLSurface *)sfcDest;
  SyncSurfaceCPU(dst);
  if (x1 < std::max(0, ClipX1)) x1 = std::max(0, ClipX1);
  if (x2 > std::min(dst->w - 1, ClipX2)) x2 = std::min(dst->w - 1, ClipX2);
  if (y1 < std::max(0, ClipY1)) y1 = std::max(0, ClipY1);
  if (y2 > std::min(dst->h - 1, ClipY2)) y2 = std::min(dst->h - 1, ClipY2);
  if (x1 > x2 || y1 > y2) return;

  for (int y = y1; y <= y2; y++) {
    uint8_t *pLine = dst->bits + y * dst->pitch;
    for (int x = x1; x <= x2; x++) {
      pLine[x] = bypColorTable[pLine[x]];
    }
  }
  dst->dirty_cpu = true;
}

void CStdDDraw::DrawCircle(SURFACE sfcDest, int x, int y, int r, BYTE col) {
  for (int ycnt = -r; ycnt < r; ycnt++) {
    int lwdt = (int)sqrt((double)(r * r - ycnt * ycnt));
    DrawHorizontalLine(sfcDest, x - lwdt, x + lwdt - 1, y + ycnt, col);
  }
}

void CStdDDraw::DrawHorizontalLine(SURFACE sfcDest, int x1, int x2, int y, BYTE col) { 
  if (x1 > x2) std::swap(x1, x2);
  DrawBox(sfcDest, x1, y, x2, y, col); 
}

void CStdDDraw::DrawVerticalLine(SURFACE sfcDest, int x, int y1, int y2, BYTE col) { 
  if (y1 > y2) std::swap(y1, y2);
  DrawBox(sfcDest, x, y1, x, y2, col); 
}

void CStdDDraw::DrawFrame(SURFACE sfcDest, int x1, int y1, int x2, int y2, BYTE col) {
  DrawHorizontalLine(sfcDest, x1, x2, y1, col);
  DrawHorizontalLine(sfcDest, x1, x2, y2, col);
  DrawVerticalLine(sfcDest, x1, y1, y2, col);
  DrawVerticalLine(sfcDest, x2, y1, y2, col);
}

void CStdDDraw::DrawInline(SURFACE sfcDest, int iX1, int iY1, int iX2, int iY2, BYTE byCol, BYTE byOnCol, BYTE byAdjacentCol) {
  if (!sfcDest) return;
  CGLSurface *dst = (CGLSurface *)sfcDest;
  SyncSurfaceCPU(dst);
  
  if ((iX2 < std::max(0, ClipX1)) || (iX1 > std::min(dst->w - 1, ClipX2)) 
   || (iY2 < std::max(0, ClipY1)) || (iY1 > std::min(dst->h - 1, ClipY2))) {
    return;
  }
  
  if (iX1 < std::max(0, ClipX1)) iX1 = std::max(0, ClipX1); 
  if (iX2 > std::min(dst->w - 1, ClipX2)) iX2 = std::min(dst->w - 1, ClipX2); 
  if (iY1 < std::max(0, ClipY1)) iY1 = std::max(0, ClipY1); 
  if (iY2 > std::min(dst->h - 1, ClipY2)) iY2 = std::min(dst->h - 1, ClipY2);
  
  for (int cx = iX1; cx <= iX2; cx++) {
    for (int cy = iY1; cy <= iY2; cy++) {
      if (dst->bits[dst->pitch * cy + cx] == byOnCol) {
        if ((cx == iX1) || (dst->bits[dst->pitch * cy + cx - 1] == byAdjacentCol)
         || (cx == iX2) || (dst->bits[dst->pitch * cy + cx + 1] == byAdjacentCol)
         || (cy == iY1) || (dst->bits[dst->pitch * (cy - 1) + cx] == byAdjacentCol)
         || (cy == iY2) || (dst->bits[dst->pitch * (cy + 1) + cx] == byAdjacentCol)) {
          dst->bits[dst->pitch * cy + cx] = byCol;
        }
      }
    }
  }
  dst->dirty_cpu = true;
}

// Target of the running DrawLine for its callback
static SURFACE DLineSurface = NULL;

static BOOL DLineSPix(int x, int y, int col) {
  lpDDraw->SetPixel(DLineSurface, x, y, (BYTE)col);
  return TRUE;
}

BOOL CStdDDraw::DrawLine(SURFACE sfcTarget, int x1, int y1, int x2, int y2, BYTE byCol) {
  if (!sfcTarget)
    return FALSE;
  DLineSurface = sfcTarget;
  ForLine(x1, y1, x2, y2, &DLineSPix, byCol);
  return TRUE;
}

/* Polygon drawing code extracted from ALLEGRO by Shawn Hargreaves */

struct CPolyEdge // An edge for the polygon drawer
{
  int y;                  // Current (starting at the top) y position
  int bottom;             // bottom y position of this edge
  int x;                  // Fixed point x position
  int dx;                 // Fixed point x gradient
  int w;                  // Width of line segment
  struct CPolyEdge *prev; // Doubly linked list
  struct CPolyEdge *next;
};

#define POLYGON_FIX_SHIFT 16

static void fill_edge_structure(CPolyEdge *edge, int *i1, int *i2) {
  if (i2[1] < i1[1]) // Swap
  {
    int *t = i1;
    i1 = i2;
    i2 = t;
  }
  edge->y = i1[1];
  edge->bottom = i2[1] - 1;
  edge->dx = ((i2[0] - i1[0]) << POLYGON_FIX_SHIFT) / (i2[1] - i1[1]);
  edge->x = (i1[0] << POLYGON_FIX_SHIFT) + (1 << (POLYGON_FIX_SHIFT - 1)) - 1;
  edge->prev = NULL;
  edge->next = NULL;
  if (edge->dx < 0)
    edge->x += Min(edge->dx + (1 << POLYGON_FIX_SHIFT), 0);
  edge->w = Max(Abs(edge->dx) - (1 << POLYGON_FIX_SHIFT), 0);
}

static CPolyEdge *add_edge(CPolyEdge *list, CPolyEdge *edge, int sort_by_x) {
  CPolyEdge *pos = list;
  CPolyEdge *prev = NULL;
  if (sort_by_x) {
    while ((pos) && (pos->x + pos->w / 2 < edge->x + edge->w / 2)) {
      prev = pos;
      pos = pos->next;
    }
  } else {
    while ((pos) && (pos->y < edge->y)) {
      prev = pos;
      pos = pos->next;
    }
  }
  edge->next = pos;
  edge->prev = prev;
  if (pos)
    pos->prev = edge;
  if (prev) {
    prev->next = edge;
    return list;
  } else
    return edge;
}

static CPolyEdge *remove_edge(CPolyEdge *list, CPolyEdge *edge) {
  if (edge->next)
    edge->next->prev = edge->prev;
  if (edge->prev) {
    edge->prev->next = edge->next;
    return list;
  } else
    return edge->next;
}

// Global polygon quick buffer
const int QuickPolyBufSize = 20;
CPolyEdge QuickPolyBuf[QuickPolyBufSize];

BOOL CStdDDraw::DrawPolygon(SURFACE sfcTarget, int iNum, int *ipVtx, int iCol) {

  // Variables for polygon drawer
  int c, x1, x2, y;
  int top = INT_MAX;
  int bottom = INT_MIN;
  int *i1, *i2;
  CPolyEdge *edge, *next_edge, *edgebuf;
  CPolyEdge *active_edges = NULL;
  CPolyEdge *inactive_edges = NULL;
  BOOL use_qpb = FALSE;

  // Poly Buf
  if (iNum <= QuickPolyBufSize) {
    edgebuf = QuickPolyBuf;
    use_qpb = TRUE;
  } else if (!(edgebuf = new CPolyEdge[iNum])) {
    return FALSE;
  }

  // Fill the edge table
  edge = edgebuf;
  i1 = ipVtx;
  i2 = ipVtx + (iNum - 1) * 2;
  for (c = 0; c < iNum; c++) {
    if (i1[1] != i2[1]) {
      fill_edge_structure(edge, i1, i2);
      if (edge->bottom >= edge->y) {
        if (edge->y < top)
          top = edge->y;
        if (edge->bottom > bottom)
          bottom = edge->bottom;
        inactive_edges = add_edge(inactive_edges, edge, FALSE);
        edge++;
      }
    }
    i2 = i1;
    i1 += 2;
  }

  // For each scanline in the polygon...
  for (c = top; c <= bottom; c++) {
    // Check for newly active edges
    edge = inactive_edges;
    while ((edge) && (edge->y == c)) {
      next_edge = edge->next;
      inactive_edges = remove_edge(inactive_edges, edge);
      active_edges = add_edge(active_edges, edge, TRUE);
      edge = next_edge;
    }

    // Draw horizontal line segments
    edge = active_edges;
    while ((edge) && (edge->next)) {
      x1 = edge->x >> POLYGON_FIX_SHIFT;
      x2 = (edge->next->x + edge->next->w) >> POLYGON_FIX_SHIFT;
      y = c;
      DrawHorizontalLine(sfcTarget, x1, x2, y, iCol);
      edge = edge->next->next;
    }

    // Update edges, sorting and removing dead ones
    edge = active_edges;
    while (edge) {
      next_edge = edge->next;
      if (c >= edge->bottom) {
        active_edges = remove_edge(active_edges, edge);
      } else {
        edge->x += edge->dx;
        while ((edge->prev) && (edge->x + edge->w / 2 < edge->prev->x + edge->prev->w / 2)) {
          if (edge->next)
            edge->next->prev = edge->prev;
          edge->prev->next = edge->next;
          edge->next = edge->prev;
          edge->prev = edge->prev->prev;
          edge->next->prev = edge;
          if (edge->prev)
            edge->prev->next = edge;
          else
            active_edges = edge;
        }
      }
      edge = next_edge;
    }
  }

  // Clear scratch memory
  if (!use_qpb)
    delete[] edgebuf;

  return TRUE;
}

BOOL CStdDDraw::DefinePattern(SURFACE sfcSource) {
  int lPitch, lWdt, lHgt;
  BYTE *sfcbuf;
  if (!sfcSource) return FALSE;
  NoPattern();
  if (!(sfcbuf = LockSurface(sfcSource, lPitch, &lWdt, &lHgt))) return FALSE;
  PatWdt = lWdt; PatHgt = lHgt;
  int twdt, thgt;
  for (twdt = 1; twdt < lWdt; twdt <<= 1);
  for (thgt = 1; thgt < lHgt; thgt <<= 1);
  if ((twdt == lWdt) && (thgt == lHgt)) {
    PatQuickMod = TRUE; PatWdtMod = PatWdt - 1; PatHgtMod = PatHgt - 1;
  }
  if (!(Pattern = new BYTE[PatWdt * PatHgt])) {
    UnLockSurface(sfcSource);
    return FALSE;
  }
  for (int cy = 0; cy < PatHgt; cy++)
    memcpy(Pattern + cy * PatWdt, sfcbuf + cy * lPitch, PatWdt);
  UnLockSurface(sfcSource);
  return TRUE;
}

void CStdDDraw::NoPattern() {
  if (Pattern) delete[] Pattern;
  Pattern = NULL;
  PatQuickMod = FALSE;
}

BOOL CStdDDraw::CreatePrimaryPalette(SURFACE sfcAttachTo) { return TRUE; }
BOOL CStdDDraw::CreatePrimaryClipper() { return TRUE; }
BOOL CStdDDraw::CreatePrimarySurfaces(BOOL fFlipAttach) { return TRUE; }
BOOL CStdDDraw::Error(const char *szMsg) { return FALSE; }
#ifndef CLONK_SERVER
BOOL CStdDDraw::SetDisplayMode(int iResX, int iResY, int iColorDepth) {
  if (std::this_thread::get_id() != g_mainThreadId)
    return FALSE;
  if (!g_window)
    return FALSE;
  glfwSetWindowSize(g_window, iResX, iResY);
  return TRUE;
}

// The monitor with the largest part of the window
static GLFWmonitor *WindowMonitor() {
  int iX = 0, iY = 0, iWdt = 0, iHgt = 0, iCount = 0, iBest = 0;
  glfwGetWindowPos(g_window, &iX, &iY);
  glfwGetWindowSize(g_window, &iWdt, &iHgt);
  GLFWmonitor *pResult = glfwGetPrimaryMonitor();
  GLFWmonitor **ppMonitors = glfwGetMonitors(&iCount);
  for (int cnt = 0; cnt < iCount; cnt++) {
    int iMonX, iMonY;
    glfwGetMonitorPos(ppMonitors[cnt], &iMonX, &iMonY);
    const GLFWvidmode *pMode = glfwGetVideoMode(ppMonitors[cnt]);
    if (!pMode)
      continue;
    const int iVisWdt = std::min(iX + iWdt, iMonX + pMode->width) - std::max(iX, iMonX);
    const int iVisHgt = std::min(iY + iHgt, iMonY + pMode->height) - std::max(iY, iMonY);
    if (iVisWdt > 0 && iVisHgt > 0 && iVisWdt * iVisHgt > iBest) {
      iBest = iVisWdt * iVisHgt;
      pResult = ppMonitors[cnt];
    }
  }
  return pResult;
}

BOOL CStdDDraw::IsFullscreen() { return g_window && glfwGetWindowMonitor(g_window); }

BOOL CStdDDraw::SetFullscreen(BOOL fFullscreen) {
  if (std::this_thread::get_id() != g_mainThreadId)
    return FALSE;
  if (!g_window)
    return FALSE;
  if (!fFullscreen == !IsFullscreen())
    return TRUE;
  if (fFullscreen) {
    GLFWmonitor *pMonitor = WindowMonitor();
    const GLFWvidmode *pMode = pMonitor ? glfwGetVideoMode(pMonitor) : NULL;
    if (!pMode)
      return FALSE;
    // Remember the window for the way back
    g_windowRect.fMaximized = glfwGetWindowAttrib(g_window, GLFW_MAXIMIZED);
    if (g_windowRect.fMaximized)
      glfwRestoreWindow(g_window);
    glfwGetWindowPos(g_window, &g_windowRect.iX, &g_windowRect.iY);
    glfwGetWindowSize(g_window, &g_windowRect.iWdt, &g_windowRect.iHgt);
    glfwSetWindowMonitor(g_window, pMonitor, 0, 0, pMode->width, pMode->height, pMode->refreshRate);
  } else {
    glfwSetWindowMonitor(g_window, NULL, g_windowRect.iX, g_windowRect.iY, g_windowRect.iWdt, g_windowRect.iHgt, GLFW_DONT_CARE);
    if (g_windowRect.fMaximized)
      glfwMaximizeWindow(g_window);
  }
  return TRUE;
}

#else
BOOL CStdDDraw::SetDisplayMode(int iResX, int iResY, int iColorDepth) { return TRUE; }
BOOL CStdDDraw::IsFullscreen() { return FALSE; }
BOOL CStdDDraw::SetFullscreen(BOOL fFullscreen) { return FALSE; }
#endif

BOOL CStdDDraw::CreateDirectDraw() { return TRUE; }
int CStdDDraw::SfcCall(HRESULT ddrval) { return 0; }

BOOL CStdDDraw::SurfaceSetColorKey(SURFACE sfcSurface, BYTE byCol) {
  if (!sfcSurface)
    return FALSE;
  CGLSurface *s = (CGLSurface *)sfcSurface;
  s->ColorKey = byCol;
  s->useColorKey = true;
  return TRUE;
}
