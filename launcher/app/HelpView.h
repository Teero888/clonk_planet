/* The text of a help topic (launcher/data/help/<lang>/t*.html): the HTML that the conversion of Planet.hlp
   wrote, that is paragraphs with inline formats, pictures and hotspots, and tables with fixed
   column widths. */

#pragma once

#include "Control.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

class HelpView : public ui::Control {
public:
  // dir: where the pictures are
  HelpView(ui::Widget *parent, const std::string &dir, uint32_t style, uint32_t exstyle);

  void setHtml(const std::string &html);
  // The width of the laid out text at this width, and its height
  ui::Size measure(int width);
  std::string plainText() const;

  std::function<void(const std::string &href)> onLink;
  // a click beside the hotspots
  std::function<void()> onClickText;

  void paintClient(ui::Canvas &c, const ui::Rect &client) override;
  void resized() override;
  void scrolled(int bar, int code, int pos) override;
  void mouseDown(const ui::MouseEvent &e) override;
  void mouseUp(const ui::MouseEvent &e) override;
  void mouseMove(const ui::MouseEvent &e) override;
  void mouseWheel(ui::Point p, int delta) override;
  bool keyDown(const ui::KeyEvent &e) override;
  unsigned wantedKeys() const override { return WANT_ARROWS; }

private:
  struct Run {
    std::string text;
    std::shared_ptr<ui::Image> image; // a picture, or with a text the symbol drawn for it
    std::shared_ptr<ui::Font> font;
    ui::Color color = 0xFF000000;
    std::string href;
  };
  struct Block;
  struct Cell {
    int width = 0, padding = 0; // width 0: the rest
    std::vector<Block> blocks;
  };
  struct Block {
    int left = 0, top = 0, bottom = 0, align = 0; // 0 left, 1 center, 2 right
    std::vector<Run> runs;
    std::vector<std::vector<Cell>> rows; // a table
  };
  struct Drawn {
    ui::Rect rect;
    const Run *run;
    std::string text;
  };
  std::vector<Block> parse(const std::string &html, size_t &pos, const char *end_tag);
  int layoutBlocks(const std::vector<Block> &blocks, int x, int width, int y);
  int layoutParagraph(const Block &b, int x, int width, int y);
  void relayout();
  void scrollTo(int y);
  const Drawn *linkAt(ui::Point client) const;

  std::string dir_;
  std::vector<Block> blocks_;
  std::vector<Drawn> drawn_;
  int height_ = 0, scroll_ = 0;
  bool in_layout_ = false;
  const Run *pressed_ = nullptr;
};
