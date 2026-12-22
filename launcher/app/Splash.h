/* The splash video of the start: Splash.c4v, an AVI file with Cinepak video. The frames are decoded
   one at a time while it plays. */

#pragma once

#include "Window.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>

class CinepakDecoder;

class SplashVideo {
public:
    bool load(const std::string &path);
    ui::Size size() const { return size_; }
    size_t frameCount() const { return frames_.size(); }
    // Decodes the next frame. False after the last one.
    bool next(ui::Image &frame);

private:
    std::vector<uint8_t> bytes_;
    std::vector<std::pair<const uint8_t *, uint32_t>> frames_;
    std::shared_ptr<CinepakDecoder> decoder_;
    ui::Size size_;
    size_t pos_ = 0;
};

// Plays the video in a window without a frame, with its sound; returns when it has ended
void showSplash(const std::string &path);
