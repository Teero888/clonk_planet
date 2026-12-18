#pragma once
#include <QImage>
#include <QString>
#include <vector>

// Frames of Splash.c4v: an AVI with Cinepak video (24 bit). Empty if the file cannot be read or
// is not such a video. Drop frames (empty chunks) repeat the previous frame.
std::vector<QImage> loadSplashVideo(const QString &path);
