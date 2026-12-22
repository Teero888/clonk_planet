#include "Image.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

namespace ui {

Image::Image(int width, int height, Color fill) : width_(width > 0 ? width : 0), height_(height > 0 ? height : 0) {
  pixels_.assign((size_t)width_ * height_, fill);
}

void Image::fill(Color c) { std::fill(pixels_.begin(), pixels_.end(), c); }

Image Image::copy(const Rect &r) const {
  Rect src = r.intersected(rect());
  Image out(r.width(), r.height());
  for (int y = src.top; y < src.bottom; y++)
    memcpy(out.row(y - r.top) + (src.left - r.left), row(y) + src.left, src.width() * sizeof(Color));
  return out;
}

void Image::makeTransparent(Color key) {
  for (Color &c : pixels_)
    if ((c & 0xFFFFFF) == (key & 0xFFFFFF))
      c = 0;
}

std::vector<uint8_t> readFile(const std::string &path) {
  std::vector<uint8_t> data;
  FILE *f = fopen(path.c_str(), "rb");
  if (!f)
    return data;
  if (fseek(f, 0, SEEK_END) == 0) {
    long size = ftell(f);
    if (size > 0 && fseek(f, 0, SEEK_SET) == 0) {
      data.resize((size_t)size);
      if (fread(data.data(), 1, data.size(), f) != data.size())
        data.clear();
    }
  }
  fclose(f);
  return data;
}

Image Image::load(const std::string &path) { return decode(readFile(path)); }

// BMP ------------------------------------------------------------------------------------------

namespace {

uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | (uint32_t)p[3]; }

// A channel of a bit field mask scaled to 8 bits
int maskChannel(uint32_t v, uint32_t mask) {
  if (!mask)
    return 0;
  int shift = 0, bits = 0;
  while (!(mask >> shift & 1))
    shift++;
  while (shift + bits < 32 && (mask >> (shift + bits) & 1))
    bits++;
  uint32_t c = (v & mask) >> shift, max = bits >= 32 ? 0xFFFFFFFFu : (1u << bits) - 1;
  return max ? (int)((c * 255 + max / 2) / max) : 0;
}

Image decodeBmp(const uint8_t *data, size_t size) {
  if (size < 26 || data[0] != 'B' || data[1] != 'M')
    return {};
  const uint32_t bits_offset = le32(data + 10), header_size = le32(data + 14);
  const uint8_t *h = data + 14;
  if (header_size > size - 14)
    return {};
  int width, height, bpp;
  uint32_t compression = 0, colors_used = 0, masks[4] = {0, 0, 0, 0};
  size_t palette_entry = 4;
  if (header_size == 12) {
    width = le16(h + 4);
    height = (int16_t)le16(h + 6);
    bpp = le16(h + 10);
    palette_entry = 3;
  } else if (header_size >= 40) {
    width = (int32_t)le32(h + 4);
    height = (int32_t)le32(h + 8);
    bpp = le16(h + 14);
    compression = le32(h + 16);
    colors_used = le32(h + 32);
    if (compression == 3 || compression == 6) {
      // masks follow a 40 byte header, or are part of a larger one
      const uint8_t *m = h + 40;
      if (header_size == 40 && size >= 14 + 40 + (compression == 6 ? 16u : 12u))
        for (int i = 0; i < (compression == 6 ? 4 : 3); i++)
          masks[i] = le32(m + 4 * i);
      else if (header_size >= 52)
        for (int i = 0; i < (header_size >= 56 ? 4 : 3); i++)
          masks[i] = le32(m + 4 * i);
    }
  } else
    return {};
  const bool top_down = height < 0;
  if (top_down)
    height = -height;
  if (width <= 0 || height <= 0 || width > 16384 || height > 16384)
    return {};

  // Palette
  std::vector<Color> palette;
  if (bpp <= 8) {
    size_t count = colors_used ? colors_used : (size_t)1 << bpp;
    const uint8_t *p = h + header_size + (header_size == 40 && compression == 3 ? 12 : 0);
    if (count > 256)
      count = 256;
    for (size_t i = 0; i < count && p + palette_entry * (i + 1) <= data + size; i++)
      palette.push_back(rgb(p[palette_entry * i + 2], p[palette_entry * i + 1], p[palette_entry * i]));
    palette.resize(256, rgb(0, 0, 0));
  }
  if (bits_offset >= size)
    return {};
  const uint8_t *bits = data + bits_offset;
  const size_t available = size - bits_offset;

  Image img(width, height, rgb(0, 0, 0));
  auto out_row = [&](int y) { return img.row(top_down ? y : height - 1 - y); };

  if (compression == 1 || compression == 2) {
    // RLE8 / RLE4: runs and absolute blocks, rows from the bottom
    const bool rle4 = compression == 2;
    int x = 0, y = 0;
    size_t i = 0;
    auto put = [&](int index) {
      if (x < width && y < height)
        out_row(y)[x] = palette[index & 0xFF];
      x++;
    };
    while (i + 1 < available && y < height) {
      int count = bits[i], value = bits[i + 1];
      i += 2;
      if (count) {
        for (int k = 0; k < count; k++)
          put(rle4 ? (k & 1 ? value & 0xF : value >> 4) : value);
      } else if (value == 0) {
        x = 0;
        y++;
      } else if (value == 1) {
        break;
      } else if (value == 2) {
        if (i + 1 >= available)
          break;
        x += bits[i];
        y += bits[i + 1];
        i += 2;
      } else {
        const int bytes = rle4 ? (value + 1) / 2 : value;
        for (int k = 0; k < value && i + (rle4 ? k / 2 : k) < available; k++)
          put(rle4 ? (k & 1 ? bits[i + k / 2] & 0xF : bits[i + k / 2] >> 4) : bits[i + k]);
        i += bytes + (bytes & 1);
      }
    }
    return img;
  }
  if (compression != 0 && compression != 3 && compression != 6)
    return {};
  const size_t stride = ((size_t)width * bpp + 31) / 32 * 4;
  if (stride * height > available)
    return {};
  if (compression == 0 && bpp == 16)
    masks[0] = 0x7C00, masks[1] = 0x03E0, masks[2] = 0x001F;
  for (int y = 0; y < height; y++) {
    const uint8_t *src = bits + stride * y;
    Color *dst = out_row(y);
    for (int x = 0; x < width; x++) {
      switch (bpp) {
      case 1:
        dst[x] = palette[src[x >> 3] >> (7 - (x & 7)) & 1];
        break;
      case 4:
        dst[x] = palette[x & 1 ? src[x >> 1] & 0xF : src[x >> 1] >> 4];
        break;
      case 8:
        dst[x] = palette[src[x]];
        break;
      case 16: {
        uint32_t v = le16(src + 2 * x);
        dst[x] = rgb(maskChannel(v, masks[0]), maskChannel(v, masks[1]), maskChannel(v, masks[2]));
        break;
      }
      case 24:
        dst[x] = rgb(src[3 * x + 2], src[3 * x + 1], src[3 * x]);
        break;
      case 32: {
        uint32_t v = le32(src + 4 * x);
        if (compression == 0)
          dst[x] = rgb(v >> 16 & 0xFF, v >> 8 & 0xFF, v & 0xFF);
        else
          dst[x] = argb(masks[3] ? maskChannel(v, masks[3]) : 255, maskChannel(v, masks[0]), maskChannel(v, masks[1]), maskChannel(v, masks[2]));
        break;
      }
      default:
        return {};
      }
    }
  }
  return img;
}

// PNG ------------------------------------------------------------------------------------------

const uint8_t PngSignature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};

int paeth(int a, int b, int c) {
  int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
  return pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
}

// Undoes the filters of one (sub)image: rows of 1 filter byte + stride bytes
bool unfilter(uint8_t *data, size_t rows, size_t stride, size_t bpp_bytes) {
  std::vector<uint8_t> prev(stride, 0);
  for (size_t y = 0; y < rows; y++) {
    uint8_t *line = data + y * (stride + 1);
    const int filter = line[0];
    uint8_t *cur = line + 1;
    for (size_t i = 0; i < stride; i++) {
      const int a = i >= bpp_bytes ? cur[i - bpp_bytes] : 0, b = prev[i], c = i >= bpp_bytes ? prev[i - bpp_bytes] : 0;
      switch (filter) {
      case 0: break;
      case 1: cur[i] = (uint8_t)(cur[i] + a); break;
      case 2: cur[i] = (uint8_t)(cur[i] + b); break;
      case 3: cur[i] = (uint8_t)(cur[i] + ((a + b) >> 1)); break;
      case 4: cur[i] = (uint8_t)(cur[i] + paeth(a, b, c)); break;
      default: return false;
      }
    }
    memcpy(prev.data(), cur, stride);
  }
  return true;
}

Image decodePng(const uint8_t *data, size_t size) {
  if (size < 8 || memcmp(data, PngSignature, 8))
    return {};
  int width = 0, height = 0, depth = 0, type = 0, interlace = 0;
  std::vector<Color> palette;
  std::vector<uint8_t> idat;
  int trns_gray = -1, trns_r = -1, trns_g = -1, trns_b = -1;
  for (size_t pos = 8; pos + 12 <= size;) {
    const uint32_t len = be32(data + pos);
    if (len > size - pos - 12)
      return {};
    const uint8_t *type_ = data + pos + 4, *chunk = data + pos + 8;
    if (!memcmp(type_, "IHDR", 4) && len >= 13) {
      width = (int)be32(chunk);
      height = (int)be32(chunk + 4);
      depth = chunk[8];
      type = chunk[9];
      interlace = chunk[12];
    } else if (!memcmp(type_, "PLTE", 4)) {
      for (uint32_t i = 0; i + 3 <= len; i += 3)
        palette.push_back(rgb(chunk[i], chunk[i + 1], chunk[i + 2]));
    } else if (!memcmp(type_, "tRNS", 4)) {
      if (type == 3)
        for (uint32_t i = 0; i < len && i < palette.size(); i++)
          palette[i] = (palette[i] & 0xFFFFFF) | (uint32_t)chunk[i] << 24;
      else if (type == 0 && len >= 2)
        trns_gray = chunk[0] << 8 | chunk[1];
      else if (type == 2 && len >= 6)
        trns_r = chunk[0] << 8 | chunk[1], trns_g = chunk[2] << 8 | chunk[3], trns_b = chunk[4] << 8 | chunk[5];
    } else if (!memcmp(type_, "IDAT", 4)) {
      idat.insert(idat.end(), chunk, chunk + len);
    } else if (!memcmp(type_, "IEND", 4))
      break;
    pos += 12 + len;
  }
  static const int channels_of[7] = {1, 0, 3, 1, 2, 0, 4};
  if (width <= 0 || height <= 0 || width > 16384 || height > 16384 || type > 6 || !channels_of[type] ||
      !(depth == 1 || depth == 2 || depth == 4 || depth == 8 || depth == 16) || (type == 3 && palette.empty()))
    return {};
  const int channels = channels_of[type], bits_pp = channels * depth;
  const size_t bpp_bytes = (size_t)(bits_pp + 7) / 8;

  // Adam7 passes (or the whole image)
  struct Pass {
    int x0, y0, dx, dy;
  };
  static const Pass adam7[7] = {{0, 0, 8, 8}, {4, 0, 8, 8}, {0, 4, 4, 8}, {2, 0, 4, 4}, {0, 2, 2, 4}, {1, 0, 2, 2}, {0, 1, 1, 2}};
  static const Pass whole[1] = {{0, 0, 1, 1}};
  const Pass *passes = interlace ? adam7 : whole;
  const int pass_count = interlace ? 7 : 1;
  size_t raw_size = 0;
  for (int p = 0; p < pass_count; p++) {
    const size_t pw = (width - passes[p].x0 + passes[p].dx - 1) / passes[p].dx, ph = (height - passes[p].y0 + passes[p].dy - 1) / passes[p].dy;
    if (pw && ph)
      raw_size += ph * (1 + (pw * bits_pp + 7) / 8);
  }
  std::vector<uint8_t> raw(raw_size);
  uLongf raw_len = (uLongf)raw.size();
  if (uncompress(raw.data(), &raw_len, idat.data(), (uLong)idat.size()) != Z_OK || raw_len != raw.size())
    return {};

  Image img(width, height);
  size_t offset = 0;
  for (int p = 0; p < pass_count; p++) {
    const int pw = (width - passes[p].x0 + passes[p].dx - 1) / passes[p].dx, ph = (height - passes[p].y0 + passes[p].dy - 1) / passes[p].dy;
    if (pw <= 0 || ph <= 0)
      continue;
    const size_t stride = ((size_t)pw * bits_pp + 7) / 8;
    uint8_t *pass = raw.data() + offset;
    if (!unfilter(pass, ph, stride, bpp_bytes))
      return {};
    offset += ph * (stride + 1);
    for (int y = 0; y < ph; y++) {
      const uint8_t *line = pass + y * (stride + 1) + 1;
      auto sample = [&](int x, int c) -> int {
        if (depth == 8)
          return line[x * channels + c];
        if (depth == 16)
          return line[2 * (x * channels + c)];
        const int bit = (x * channels + c) * depth;
        const int v = line[bit / 8] >> (8 - depth - bit % 8) & ((1 << depth) - 1);
        return type == 3 ? v : v * 255 / ((1 << depth) - 1);
      };
      auto sample16 = [&](int x, int c) -> int {
        return depth == 16 ? line[2 * (x * channels + c)] << 8 | line[2 * (x * channels + c) + 1] : -2;
      };
      for (int x = 0; x < pw; x++) {
        Color c;
        switch (type) {
        case 0: {
          const int g = sample(x, 0);
          const bool clear = trns_gray >= 0 && (depth == 16 ? sample16(x, 0) : (depth == 8 ? g : g * ((1 << depth) - 1) / 255)) == trns_gray;
          c = clear ? 0 : rgb(g, g, g);
          break;
        }
        case 2: {
          const int r = sample(x, 0), g = sample(x, 1), b = sample(x, 2);
          const bool clear = trns_r >= 0 && (depth == 16 ? sample16(x, 0) == trns_r && sample16(x, 1) == trns_g && sample16(x, 2) == trns_b
                                                         : r == trns_r && g == trns_g && b == trns_b);
          c = clear ? 0 : rgb(r, g, b);
          break;
        }
        case 3: {
          const int i = sample(x, 0);
          c = i < (int)palette.size() ? palette[i] : rgb(0, 0, 0);
          break;
        }
        case 4: c = argb(sample(x, 1), sample(x, 0), sample(x, 0), sample(x, 0)); break;
        default: c = argb(sample(x, 3), sample(x, 0), sample(x, 1), sample(x, 2)); break;
        }
        img.setPixel(passes[p].x0 + x * passes[p].dx, passes[p].y0 + y * passes[p].dy, c);
      }
    }
  }
  return img;
}

void putBe32(std::vector<uint8_t> &out, uint32_t v) {
  out.push_back(v >> 24);
  out.push_back(v >> 16 & 0xFF);
  out.push_back(v >> 8 & 0xFF);
  out.push_back(v & 0xFF);
}

void putChunk(std::vector<uint8_t> &out, const char *type, const uint8_t *data, size_t len) {
  putBe32(out, (uint32_t)len);
  const size_t start = out.size();
  out.insert(out.end(), type, type + 4);
  out.insert(out.end(), data, data + len);
  putBe32(out, (uint32_t)crc32(0, out.data() + start, (uInt)(out.size() - start)));
}

} // namespace

Image Image::decode(const uint8_t *data, size_t size) {
  if (!data || size < 8)
    return {};
  if (!memcmp(data, PngSignature, 8))
    return decodePng(data, size);
  return decodeBmp(data, size);
}

std::vector<uint8_t> Image::encodePng() const {
  std::vector<uint8_t> out(PngSignature, PngSignature + 8);
  uint8_t ihdr[13] = {0};
  for (int i = 0; i < 4; i++)
    ihdr[i] = (uint8_t)(width_ >> (24 - 8 * i)), ihdr[4 + i] = (uint8_t)(height_ >> (24 - 8 * i));
  ihdr[8] = 8; // depth
  ihdr[9] = 6; // RGBA
  putChunk(out, "IHDR", ihdr, sizeof ihdr);
  std::vector<uint8_t> raw;
  raw.reserve((size_t)height_ * (1 + 4 * width_));
  for (int y = 0; y < height_; y++) {
    raw.push_back(0);
    for (const Color *p = row(y), *end = p + width_; p != end; p++) {
      raw.push_back((uint8_t)red(*p));
      raw.push_back((uint8_t)green(*p));
      raw.push_back((uint8_t)blue(*p));
      raw.push_back((uint8_t)alpha(*p));
    }
  }
  uLongf len = compressBound((uLong)raw.size());
  std::vector<uint8_t> z(len);
  if (compress2(z.data(), &len, raw.data(), (uLong)raw.size(), 6) != Z_OK)
    return {};
  putChunk(out, "IDAT", z.data(), len);
  putChunk(out, "IEND", nullptr, 0);
  return out;
}

bool Image::savePng(const std::string &path) const {
  std::vector<uint8_t> png = encodePng();
  FILE *f = png.empty() ? nullptr : fopen(path.c_str(), "wb");
  if (!f)
    return false;
  const bool ok = fwrite(png.data(), 1, png.size(), f) == png.size();
  return fclose(f) == 0 && ok;
}

std::vector<std::pair<std::string, std::string>> Image::pngText(const std::vector<uint8_t> &png) {
  std::vector<std::pair<std::string, std::string>> out;
  const uint8_t *data = png.data();
  const size_t size = png.size();
  if (size < 8 || memcmp(data, PngSignature, 8))
    return out;
  for (size_t pos = 8; pos + 12 <= size;) {
    const uint32_t len = be32(data + pos);
    if (len > size - pos - 12)
      break;
    const char *chunk = (const char *)data + pos + 8;
    if (!memcmp(data + pos + 4, "tEXt", 4)) {
      const char *sep = (const char *)memchr(chunk, 0, len);
      if (sep)
        out.emplace_back(std::string(chunk, sep), std::string(sep + 1, chunk + len));
    } else if (!memcmp(data + pos + 4, "IEND", 4)) {
      break;
    }
    pos += 12 + len;
  }
  return out;
}

} // namespace ui
