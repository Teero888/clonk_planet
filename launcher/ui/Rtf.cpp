#include "Rtf.h"
#include "Font.h"

#include <ctype.h>
#include <map>
#include <stdlib.h>

namespace ui {

namespace {

uint32_t cp1252(unsigned char c) {
  const std::string s(1, (char)c);
  size_t i = 0;
  return decodeUtf8(fromWindows1252(s), i);
}

void appendUtf8(std::string &out, uint32_t c) {
  if (c < 0x80)
    out += (char)c;
  else if (c < 0x800) {
    out += (char)(0xC0 | (c >> 6));
    out += (char)(0x80 | (c & 0x3F));
  } else if (c < 0x10000) {
    out += (char)(0xE0 | (c >> 12));
    out += (char)(0x80 | ((c >> 6) & 0x3F));
    out += (char)(0x80 | (c & 0x3F));
  } else {
    out += (char)(0xF0 | (c >> 18));
    out += (char)(0x80 | ((c >> 12) & 0x3F));
    out += (char)(0x80 | ((c >> 6) & 0x3F));
    out += (char)(0x80 | (c & 0x3F));
  }
}

class RtfReader {
public:
  RtfReader(const std::string &rtf, const CharFormat &def) : s_(rtf), def_(def) {}

  RichDocument read() {
    State st;
    st.cf = def_;
    st.cf.size = 24; // RTF's default size is 12 points
    stack_.push_back(st);
    doc_.paragraphs.clear();
    while (i_ < s_.size()) {
      const char c = s_[i_];
      if (c == '{') {
        ++i_;
        stack_.push_back(stack_.back());
        stack_.back().group_start = true;
        continue;
      }
      if (c == '}') {
        ++i_;
        endGroupText();
        if (stack_.size() > 1)
          stack_.pop_back();
        else
          break; // the end of the document
        continue;
      }
      if (c == '\\') {
        controlWord();
        stack_.back().group_start = false;
        continue;
      }
      ++i_;
      if (c == '\r' || c == '\n')
        continue;
      stack_.back().group_start = false;
      if (skip_ > 0) {
        --skip_;
        continue;
      }
      character(cp1252((unsigned char)c));
    }
    // the document's final paragraph; a trailing \par is absorbed by it like in riched20
    if (!cur_.runs.empty() || doc_.paragraphs.empty()) {
      cur_.mark = stack_.back().cf;
      cur_.format = stack_.back().pf;
      doc_.paragraphs.push_back(cur_);
    }
    return doc_;
  }

private:
  enum Dest { Normal, Skip, FontTable, ColorTable };
  struct State {
    CharFormat cf;
    ParaFormat pf;
    int uc = 1;
    Dest dest = Normal;
    bool group_start = false;
  };

  void character(uint32_t ch) {
    State &st = stack_.back();
    switch (st.dest) {
    case Skip: return;
    case FontTable:
      if (ch == ';') {
        std::string name = font_name_;
        while (!name.empty() && name.back() == ' ')
          name.pop_back();
        while (!name.empty() && name.front() == ' ')
          name.erase(name.begin());
        fonts_[font_num_] = name;
        font_name_.clear();
      } else {
        appendUtf8(font_name_, ch);
      }
      return;
    case ColorTable:
      if (ch == ';') {
        colors_.push_back(color_given_ ? rgb(red_, green_, blue_) : 0);
        color_auto_.push_back(!color_given_);
        red_ = green_ = blue_ = 0;
        color_given_ = false;
      }
      return;
    case Normal: break;
    }
    const CharFormat &cf = st.cf;
    if (cur_.runs.empty() || cur_.runs.back().format != cf)
      cur_.runs.push_back({{}, cf});
    cur_.runs.back().text += (char32_t)ch;
  }

  void endParagraph() {
    if (stack_.back().dest != Normal)
      return;
    cur_.mark = stack_.back().cf;
    cur_.format = stack_.back().pf;
    doc_.paragraphs.push_back(cur_);
    cur_ = Paragraph();
  }

  void endGroupText() {
    if (stack_.back().dest == FontTable && !font_name_.empty())
      character(';');
  }

  bool skipping() const { return stack_.back().dest == Skip; }

  void controlWord() {
    ++i_; // backslash
    if (i_ >= s_.size())
      return;
    const char c = s_[i_];
    if (!isalpha((unsigned char)c)) {
      ++i_;
      controlSymbol(c);
      return;
    }
    std::string word;
    while (i_ < s_.size() && isalpha((unsigned char)s_[i_]))
      word += s_[i_++];
    bool has_param = false;
    int param = 0;
    if (i_ < s_.size() && (s_[i_] == '-' || isdigit((unsigned char)s_[i_]))) {
      const size_t start = i_;
      if (s_[i_] == '-')
        ++i_;
      while (i_ < s_.size() && isdigit((unsigned char)s_[i_]))
        ++i_;
      param = atoi(s_.substr(start, i_ - start).c_str());
      has_param = true;
    }
    if (i_ < s_.size() && s_[i_] == ' ')
      ++i_;
    if (skip_ > 0 && word != "bin") {
      // a control word stands for one character of the \uN fallback
      --skip_;
      return;
    }
    keyword(word, has_param, param);
  }

  void controlSymbol(char c) {
    State &st = stack_.back();
    switch (c) {
    case '*':
      // an optional destination we don't know: the whole group is skipped
      if (st.group_start)
        st.dest = Skip;
      return;
    case '\'': {
      if (i_ + 2 > s_.size())
        return;
      const int v = (int)strtol(s_.substr(i_, 2).c_str(), nullptr, 16);
      i_ += 2;
      if (skip_ > 0) {
        --skip_;
        return;
      }
      character(cp1252((unsigned char)v));
      return;
    }
    case '~': character(0xA0); return;
    case '_': character('-'); return;
    case '-': return; // optional hyphen
    case '\r':
    case '\n': endParagraph(); return; // \<newline> is \par
    default:
      if (skip_ > 0) {
        --skip_;
        return;
      }
      character((unsigned char)c); // \\ \{ \}
      return;
    }
  }

  void keyword(const std::string &w, bool has_param, int param) {
    State &st = stack_.back();
    const bool on = !has_param || param != 0;
    // destinations
    if (w == "fonttbl") {
      st.dest = FontTable;
      return;
    }
    if (w == "colortbl") {
      st.dest = ColorTable;
      return;
    }
    static const char *const skipped[] = {"stylesheet", "info", "pict", "object", "header", "headerl", "headerr", "headerf",
                                          "footer", "footerl", "footerr", "footerf", "footnote", "annotation", "xe", "tc",
                                          "listtable", "listoverridetable", "revtbl", "rsidtbl", "pntext", "fldinst", "themedata",
                                          "colorschememapping", "latentstyles", "datastore", "xmlnstbl", "mmathPr"};
    for (const char *d : skipped)
      if (w == d) {
        st.dest = Skip;
        return;
      }
    if (st.dest == FontTable) {
      if (w == "f") {
        font_num_ = param;
        font_name_.clear();
      }
      return;
    }
    if (st.dest == ColorTable) {
      if (w == "red")
        red_ = param, color_given_ = true;
      else if (w == "green")
        green_ = param, color_given_ = true;
      else if (w == "blue")
        blue_ = param, color_given_ = true;
      return;
    }
    if (st.dest == Skip)
      return;

    CharFormat &cf = st.cf;
    ParaFormat &pf = st.pf;
    if (w == "par" || w == "sect" || w == "page")
      endParagraph();
    else if (w == "line")
      character('\v');
    else if (w == "tab")
      character('\t');
    else if (w == "plain") {
      const std::string face = fonts_.count(deff_) ? fonts_[deff_] : def_.face;
      cf = def_;
      cf.face = face;
      cf.size = 24;
    } else if (w == "pard")
      pf = ParaFormat();
    else if (w == "b")
      cf.bold = on;
    else if (w == "i")
      cf.italic = on;
    else if (w == "ul" || w == "uld" || w == "uldb" || w == "ulw" || w == "uldash" || w == "ulth")
      cf.underline = on;
    else if (w == "ulnone")
      cf.underline = false;
    else if (w == "strike")
      cf.strike = on;
    else if (w == "fs") {
      if (has_param && param > 0)
        cf.size = param;
    } else if (w == "f") {
      auto f = fonts_.find(param);
      if (f != fonts_.end())
        cf.face = f->second;
    } else if (w == "deff") {
      deff_ = param;
    } else if (w == "cf") {
      if (param > 0 && param < (int)colors_.size() && !color_auto_[param]) {
        cf.auto_color = false;
        cf.color = colors_[param];
      } else {
        cf.auto_color = true;
      }
    } else if (w == "ql")
      pf.align = PFA_LEFT;
    else if (w == "qr")
      pf.align = PFA_RIGHT;
    else if (w == "qc")
      pf.align = PFA_CENTER;
    else if (w == "qj")
      pf.align = PFA_JUSTIFY;
    else if (w == "li")
      pf.start_indent = param;
    else if (w == "ri")
      pf.right_indent = param;
    else if (w == "fi")
      pf.first_offset = param;
    else if (w == "sb")
      pf.space_before = param;
    else if (w == "sa")
      pf.space_after = param;
    else if (w == "tx")
      pf.tabs.push_back(param);
    else if (w == "uc")
      st.uc = param;
    else if (w == "u") {
      character((uint32_t)(param < 0 ? param + 65536 : param));
      skip_ = st.uc;
    } else if (w == "lquote")
      character(0x2018);
    else if (w == "rquote")
      character(0x2019);
    else if (w == "ldblquote")
      character(0x201C);
    else if (w == "rdblquote")
      character(0x201D);
    else if (w == "bullet")
      character(0x2022);
    else if (w == "endash")
      character(0x2013);
    else if (w == "emdash")
      character(0x2014);
    else if (w == "emspace" || w == "enspace" || w == "qmspace")
      character(' ');
    else if (w == "bin") {
      // binary data: skipped
      i_ = std::min(s_.size(), i_ + (size_t)std::max(0, param));
    }
  }

  const std::string &s_;
  CharFormat def_;
  size_t i_ = 0;
  std::vector<State> stack_;
  RichDocument doc_;
  Paragraph cur_;
  int skip_ = 0; // characters of a \uN fallback still to skip
  std::map<int, std::string> fonts_;
  int font_num_ = 0, deff_ = 0;
  std::string font_name_;
  std::vector<Color> colors_;
  std::vector<bool> color_auto_;
  int red_ = 0, green_ = 0, blue_ = 0;
  bool color_given_ = false;
};

} // namespace

RichDocument::RichDocument() { paragraphs.emplace_back(); }

RichDocument RichDocument::fromText(const std::string &utf8, const CharFormat &format) {
  RichDocument doc;
  doc.paragraphs.clear();
  Paragraph p;
  p.mark = format;
  auto flush = [&] {
    doc.paragraphs.push_back(p);
    p = Paragraph();
    p.mark = format;
  };
  for (size_t i = 0; i < utf8.size();) {
    const uint32_t c = decodeUtf8(utf8, i);
    if (c == '\r') {
      if (i < utf8.size() && utf8[i] == '\n')
        ++i;
      flush();
    } else if (c == '\n') {
      flush();
    } else {
      if (p.runs.empty())
        p.runs.push_back({{}, format});
      p.runs.back().text += (char32_t)c;
    }
  }
  flush();
  return doc;
}

RichDocument RichDocument::fromRtf(const std::string &rtf, const CharFormat &default_format) {
  size_t start = 0;
  while (start < rtf.size() && isspace((unsigned char)rtf[start]))
    ++start;
  if (rtf.compare(start, 5, "{\\rtf") != 0)
    return fromText(rtf, default_format);
  return RtfReader(rtf.substr(start), default_format).read();
}

void RichDocument::setFaceForAll(const std::string &face) {
  for (Paragraph &p : paragraphs) {
    p.mark.face = face;
    for (TextRun &r : p.runs)
      r.format.face = face;
  }
}

std::string RichDocument::text() const {
  std::string out;
  for (size_t i = 0; i < paragraphs.size(); ++i) {
    if (i)
      out += "\r\n";
    for (const TextRun &r : paragraphs[i].runs)
      for (char32_t c : r.text)
        appendUtf8(out, c == '\v' ? '\r' : (uint32_t)c);
  }
  return out;
}

std::u32string RichDocument::flatText() const {
  std::u32string out;
  for (size_t i = 0; i < paragraphs.size(); ++i) {
    if (i)
      out += U'\r';
    for (const TextRun &r : paragraphs[i].runs)
      out += r.text;
  }
  return out;
}

} // namespace ui
