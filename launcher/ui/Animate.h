/* The animation control (SysAnimate32): plays a clip, frame by frame. The clips are the AVI
   resources, given as a strip of equally wide frames. */

#pragma once

#include "Control.h"

namespace ui {

// Animation control styles
enum : uint32_t { ACS_CENTER = 0x1, ACS_TRANSPARENT = 0x2, ACS_AUTOPLAY = 0x4, ACS_TIMER = 0x8 };

struct AnimationClip {
  Image strip;      // the frames side by side
  int frames = 1;
  int delay_ms = 33; // per frame (the AVI's microseconds per frame)
  int frameWidth() const { return frames > 0 ? strip.width() / frames : 0; }
};

class Animate : public Control {
public:
  Animate(Widget *parent, uint32_t style = WS_CHILD | WS_VISIBLE | ACS_CENTER, uint32_t exstyle = 0);
  ~Animate() override;

  // ACM_OPEN: shows the first frame; ACS_AUTOPLAY starts playing it
  void open(const AnimationClip &clip);
  void close();
  // ACM_PLAY from the first to the last frame: repeated, or once, staying on the last frame
  void play(bool repeat = true);
  // ACM_STOP: keeps the current frame
  void stop();
  bool isPlaying() const { return timer_ != 0; }
  int frame() const { return frame_; }

  // The control is transparent for the mouse (HTTRANSPARENT): the dialog handles clicks on it.
  // Here they come as a callback with the button and the release point (local coordinates).
  std::function<void(MouseButton, Point)> onClick;

  void paintClient(Canvas &c, const Rect &client) override;
  void mouseDown(const MouseEvent &e) override;
  void mouseUp(const MouseEvent &e) override;

private:
  void step();

  AnimationClip clip_;
  int frame_ = 0;
  bool repeat_ = true;
  int timer_ = 0;
  bool down_[3] = {false, false, false}; // the buttons pressed on the control
};

} // namespace ui
