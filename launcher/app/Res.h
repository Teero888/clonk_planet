/* The original launcher's resources: dialog templates, string tables (German and English),
   bitmaps, waves and binary resources, extracted to launcher/data. */

#pragma once

#include "Font.h"
#include "Geometry.h"
#include "Animate.h"
#include "Image.h"
#include "Json.h"

#include <memory>
#include <string>
#include <vector>

namespace res {

// data_dir: launcher/data; planet_dir: the game's data (fonts of the frontend)
bool load(const std::string &data_dir, const std::string &planet_dir);
const std::string &dataDir();
const std::string &planetDir();

// "US" or "DE"
void setLanguage(const std::string &lang);
bool english();
// String table entry (the original adds 5000 for the English table)
std::string str(int id);
// The entry with its "%s" replaced one after the other
std::string format(int id, const std::vector<std::string> &args);

// Dialog templates (in dialog units of MS Sans Serif 8: 6 x 13 base units)
const ui::Json &dialog(int idd);
const ui::Json &control(int idd, int ctrl_id);
int dluX(int x);
int dluY(int y);
ui::Size dialogSize(int idd);
ui::Rect controlRect(int idd, int ctrl_id);
std::string controlText(int idd, int ctrl_id);

// Resource files: res/<type>/<id>.*
std::string path(const std::string &type, int id);
const ui::Image &bitmap(int id);
// AVI resource (frames as a strip with the frame count and delay in the PNG's text)
ui::AnimationClip animation(int id);
std::vector<uint8_t> binary(int id);
std::string text(int id);

// Fonts: the frontend font of the skinned dialogs (Comic Sans MS, General\FEFontSize points) and
// the dialog font of the templates (MS Sans Serif 8)
void setFrontendFontSize(int points);
std::shared_ptr<ui::Font> feFont(bool bold = false);
std::shared_ptr<ui::Font> sysFont(bool bold = false);
// The menu font of Windows XP (Tahoma 8: 11 pixels)
std::shared_ptr<ui::Font> menuFont();
// The menu resource (launcher/data/menu.json): popups of items with command ids, without texts
const ui::Json &menu();
// Faces of rich text: the frontend face (Comic Sans MS) and MS Sans Serif, which also stands in for
// all other faces. height is a LOGFONT height.
constexpr const char *FE_FACE = "Comic Sans MS";
constexpr const char *SYS_FACE = "MS Sans Serif";
std::shared_ptr<ui::Font> faceFont(const std::string &face, int height, int weight = 400, bool underline = false,
                                   bool strike = false);

// Windows MulDiv (rounds half away from zero)
int mulDiv(int a, int b, int c);

} // namespace res
