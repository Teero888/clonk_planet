/* Rich text: paragraphs of formatted runs, read from RTF as the RichEdit control (riched20 of
   Windows XP) understands it. Covers what WordPad and the launcher write: groups, the font and
   color tables, character formatting (\b \i \ul \strike \fs \f \cf), paragraph formatting
   (\pard \ql \qr \qc \qj \li \ri \fi \sb \sa \tx), \par \line \tab, \'hh, \uN and the special
   characters. Unknown destinations ({\* ...}, \info, \stylesheet, \pict, ...) are skipped. */

#pragma once

#include "Color.h"

#include <string>
#include <vector>

namespace ui {

struct CharFormat {
  std::string face;     // empty: the control's default face
  int size = 20;        // half points (\fs)
  bool bold = false, italic = false, underline = false, strike = false;
  bool auto_color = true; // the window text color
  Color color = 0xFF000000;

  bool operator==(const CharFormat &o) const {
    return face == o.face && size == o.size && bold == o.bold && italic == o.italic && underline == o.underline &&
           strike == o.strike && auto_color == o.auto_color && (auto_color || color == o.color);
  }
  bool operator!=(const CharFormat &o) const { return !(*this == o); }
};

enum { PFA_LEFT = 1, PFA_RIGHT = 2, PFA_CENTER = 3, PFA_JUSTIFY = 4 };

struct ParaFormat {
  int align = PFA_LEFT;
  int start_indent = 0, right_indent = 0, first_offset = 0; // twips; first line: start + first_offset
  int space_before = 0, space_after = 0;                     // twips
  std::vector<int> tabs;                                     // twips

  bool operator==(const ParaFormat &o) const {
    return align == o.align && start_indent == o.start_indent && right_indent == o.right_indent &&
           first_offset == o.first_offset && space_before == o.space_before && space_after == o.space_after && tabs == o.tabs;
  }
};

struct TextRun {
  std::u32string text; // '\t' tab, '\v' line break (\line)
  CharFormat format;
};

struct Paragraph {
  std::vector<TextRun> runs;
  CharFormat mark; // the format of the paragraph mark (height of an empty paragraph)
  ParaFormat format;
};

struct RichDocument {
  std::vector<Paragraph> paragraphs; // at least one

  RichDocument();
  // Plain text: one paragraph per line (CR LF, LF or CR)
  static RichDocument fromText(const std::string &utf8, const CharFormat &format = {});
  // RTF; not RTF ("{\rtf" missing) is read as plain text
  static RichDocument fromRtf(const std::string &rtf, const CharFormat &default_format = {});

  // EM_SETCHARFORMAT(SCF_ALL) with CFM_FACE
  void setFaceForAll(const std::string &face);
  // Text with CR LF between paragraphs (WM_GETTEXT), UTF-8
  std::string text() const;
  // The characters as one string with '\r' between paragraphs (positions of the control)
  std::u32string flatText() const;
};

} // namespace ui
