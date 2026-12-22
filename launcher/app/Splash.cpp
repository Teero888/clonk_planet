#include "Splash.h"

#include "GroupEdit.h"
#include "Sound.h"

#include <algorithm>
#include <cstdint>
#include <cstring>

// Cinepak decoder, after FFmpeg's cinepak.c (RGB24 output): a frame is split into horizontal
// strips, each with two codebooks of 2x2 pixel blocks (V1: one entry per 4x4 block, scaled up;
// V4: four entries per 4x4 block). Codebooks and the picture carry over from frame to frame.

// 4 pixels (top left, top right, bottom left, bottom right) as RGB
typedef uint8_t CodebookEntry[12];

struct Strip {
    CodebookEntry v4[256] = {};
    CodebookEntry v1[256] = {};
};

static uint32_t be16(const uint8_t *p) { return (p[0] << 8) | p[1]; }
static uint32_t le16(const uint8_t *p) { return p[0] | (p[1] << 8); }
static uint32_t be24(const uint8_t *p) { return (p[0] << 16) | (p[1] << 8) | p[2]; }
static uint32_t be32(const uint8_t *p) { return (uint32_t(p[0]) << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }
static uint32_t le32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (uint32_t(p[3]) << 24); }
static uint8_t clip(int v) { return (uint8_t)std::clamp(v, 0, 255); }

class CinepakDecoder {
public:
    CinepakDecoder(int width, int height)
        : width(width), height(height), stride(((width + 3) & ~3) * 3), rgb(size_t(stride) * ((height + 3) & ~3), 0) {}

    bool decode(const uint8_t *data, size_t size) {
        if (size < 10)
            return false;
        const uint8_t *end = data + size;
        const int frame_flags = data[0];
        const int num_strips = std::min<int>(be16(data + 8), 32);
        if (strips.size() < (size_t)num_strips)
            strips.resize(num_strips);
        data += 10;
        int y0 = 0;
        for (int i = 0; i < num_strips; i++) {
            if (data + 12 > end)
                return false;
            // zero y1: the strip follows the previous one, the field holds its height
            int y1 = be16(data + 4), y2 = be16(data + 8);
            if (!y1) {
                y1 = y0;
                y2 = y1 + be16(data + 8);
            }
            const int x1 = be16(data + 6), x2 = be16(data + 10);
            int strip_size = (int)be24(data + 1) - 12;
            if (strip_size < 0)
                return false;
            data += 12;
            strip_size = (int)std::min<ptrdiff_t>(strip_size, end - data);
            // the strips of a frame start with the codebooks of the strip above unless flag 1
            if (i > 0 && !(frame_flags & 0x01))
                strips[i] = strips[i - 1];
            if (!decodeStrip(strips[i], x1, y1, x2, y2, data, strip_size))
                return false;
            data += strip_size;
            y0 = y2;
        }
        return true;
    }

    ui::Image image() const {
        ui::Image img(width, height);
        for (int y = 0; y < height; y++) {
            const uint8_t *in = rgb.data() + size_t(y) * stride;
            ui::Color *out = img.row(y);
            for (int x = 0; x < width; x++, in += 3)
                out[x] = ui::rgb(in[0], in[1], in[2]);
        }
        return img;
    }

private:
    int width, height, stride;
    std::vector<uint8_t> rgb;
    std::vector<Strip> strips;

    bool decodeStrip(Strip &strip, int x1, int y1, int x2, int y2, const uint8_t *data, int size) {
        const uint8_t *end = data + size;
        if (x2 > stride / 3 || y2 > ((height + 3) & ~3) || x1 >= x2 || y1 >= y2)
            return false;
        while (data + 4 <= end) {
            const int chunk_id = data[0];
            int chunk_size = (int)be24(data + 1) - 4;
            if (chunk_size < 0)
                return false;
            data += 4;
            chunk_size = (int)std::min<ptrdiff_t>(chunk_size, end - data);
            switch (chunk_id) {
            case 0x20: case 0x21: case 0x24: case 0x25:
                decodeCodebook(strip.v4, chunk_id, data, chunk_size);
                break;
            case 0x22: case 0x23: case 0x26: case 0x27:
                decodeCodebook(strip.v1, chunk_id, data, chunk_size);
                break;
            case 0x30: case 0x31: case 0x32:
                return decodeVectors(strip, chunk_id, x1, y1, x2, y2, data, chunk_size);
            }
            data += chunk_size;
        }
        return false;
    }

    // Bit 0 of the chunk id: only the entries flagged in 32 bit masks change. Bit 2: luma only.
    static void decodeCodebook(CodebookEntry *codebook, int chunk_id, const uint8_t *data, int size) {
        const uint8_t *end = data + size;
        const int n = (chunk_id & 0x04) ? 4 : 6;
        uint32_t flag = 0, mask = 0;
        for (int i = 0; i < 256; i++) {
            if ((chunk_id & 0x01) && !(mask >>= 1)) {
                if (data + 4 > end)
                    break;
                flag = be32(data);
                data += 4;
                mask = 0x80000000;
            }
            if ((chunk_id & 0x01) && !(flag & mask))
                continue;
            if (data + n > end)
                break;
            uint8_t *p = codebook[i];
            for (int k = 0; k < 4; k++)
                p[k * 3] = p[k * 3 + 1] = p[k * 3 + 2] = *data++;
            if (n == 6) {
                // Cinepak's colour difference: integer maths like FFmpeg
                const int u = (int8_t)*data++, v = (int8_t)*data++;
                for (int k = 0; k < 4; k++) {
                    const int y = p[k * 3];
                    p[k * 3] = clip(y + v * 2);
                    p[k * 3 + 1] = clip(y - u / 2 - v);
                    p[k * 3 + 2] = clip(y + u * 2);
                }
            }
        }
    }

    // 0x30: every block coded, a flag bit chooses V1 or V4. 0x31: first a bit whether the block
    // changes at all (inter frames). 0x32: only V1 blocks.
    bool decodeVectors(const Strip &strip, int chunk_id, int x1, int y1, int x2, int y2, const uint8_t *data, int size) {
        const uint8_t *end = data + size;
        uint32_t flag = 0, mask = 0;
        auto nextBit = [&]() {
            if (!(mask >>= 1)) {
                if (data + 4 > end)
                    return false;
                flag = be32(data);
                data += 4;
                mask = 0x80000000;
            }
            return true;
        };
        for (int y = y1; y < y2; y += 4) {
            for (int x = x1; x < x2; x += 4) {
                if (chunk_id & 0x01) {
                    if (!nextBit())
                        return false;
                    if (!(flag & mask))
                        continue; // unchanged
                }
                if (!(chunk_id & 0x02) && !nextBit())
                    return false;
                uint8_t *row[4];
                for (int r = 0; r < 4; r++)
                    row[r] = rgb.data() + size_t(y + r) * stride + size_t(x) * 3;
                if ((chunk_id & 0x02) || !(flag & mask)) {
                    // V1: each pixel of the entry fills 2x2
                    if (data >= end)
                        return false;
                    const uint8_t *p = strip.v1[*data++];
                    for (int r = 0; r < 4; r++)
                        for (int c = 0; c < 4; c++)
                            memcpy(row[r] + c * 3, p + ((r / 2) * 2 + c / 2) * 3, 3);
                } else {
                    // V4: one entry per 2x2 quarter
                    if (data + 4 > end)
                        return false;
                    for (int q = 0; q < 4; q++) {
                        const uint8_t *p = strip.v4[*data++];
                        uint8_t *top = row[(q / 2) * 2] + (q % 2) * 6, *bottom = row[(q / 2) * 2 + 1] + (q % 2) * 6;
                        memcpy(top, p, 6);
                        memcpy(bottom, p + 6, 6);
                    }
                }
            }
        }
        return true;
    }
};

namespace {

struct Chunk {
    char id[5] = {};
    const uint8_t *data = nullptr;
    uint32_t size = 0;
    char type[5] = {}; // RIFF and LIST
};

// The chunks in [p, end)
std::vector<Chunk> chunks(const uint8_t *p, const uint8_t *end) {
    std::vector<Chunk> out;
    while (end - p >= 8) {
        Chunk c;
        memcpy(c.id, p, 4);
        c.size = le32(p + 4);
        c.data = p + 8;
        if (c.size > uint32_t(end - c.data))
            c.size = uint32_t(end - c.data);
        // the chunk ends at the size of the header, padded to an even size
        p = c.data + c.size + (c.size & 1);
        if ((!strcmp(c.id, "RIFF") || !strcmp(c.id, "LIST")) && c.size >= 4) {
            memcpy(c.type, c.data, 4);
            c.data += 4;
            c.size -= 4;
        }
        out.push_back(c);
    }
    return out;
}

const Chunk *find(const std::vector<Chunk> &list, const char *id, const char *type = nullptr) {
    for (const Chunk &c : list)
        if (!strcmp(c.id, id) && (!type || !strcmp(c.type, type)))
            return &c;
    return nullptr;
}

} // namespace

bool SplashVideo::load(const std::string &path) {
    if (!GroupEdit::readItem(ItemPath(path), bytes_))
        return false;
    const uint8_t *begin = bytes_.data();
    const std::vector<Chunk> top = chunks(begin, begin + bytes_.size());
    const Chunk *riff = find(top, "RIFF", "AVI ");
    if (!riff)
        return false;
    const std::vector<Chunk> avi = chunks(riff->data, riff->data + riff->size);
    const Chunk *hdrl = find(avi, "LIST", "hdrl"), *movi = find(avi, "LIST", "movi");
    if (!hdrl || !movi)
        return false;

    // The Cinepak video stream (true colour; palette videos are not supported): its number names
    // its chunks (00dc, 00db, ...)
    int stream = -1, width = 0, height = 0, n = 0;
    for (const Chunk &strl : chunks(hdrl->data, hdrl->data + hdrl->size)) {
        if (strcmp(strl.id, "LIST") || strcmp(strl.type, "strl"))
            continue;
        const std::vector<Chunk> list = chunks(strl.data, strl.data + strl.size);
        const Chunk *strh = find(list, "strh"), *strf = find(list, "strf");
        if (stream < 0 && strh && strf && strh->size >= 8 && strf->size >= 20 && !memcmp(strh->data, "vids", 4) &&
            (!memcmp(strf->data + 16, "cvid", 4) || !memcmp(strf->data + 16, "CVID", 4)) && le16(strf->data + 14) >= 24) {
            stream = n;
            width = (int)le32(strf->data + 4);
            height = std::abs((int)le32(strf->data + 8));
        }
        n++;
    }
    if (stream < 0 || width <= 0 || height <= 0 || width > 4096 || height > 4096)
        return false;
    const char prefix[3] = {char('0' + stream / 10), char('0' + stream % 10), 0};

    // Frames in file order (no need for idx1); 'rec ' lists group chunks
    std::vector<Chunk> data_chunks;
    for (const Chunk &c : chunks(movi->data, movi->data + movi->size)) {
        if (!strcmp(c.id, "LIST") && !strcmp(c.type, "rec ")) {
            const std::vector<Chunk> rec = chunks(c.data, c.data + c.size);
            data_chunks.insert(data_chunks.end(), rec.begin(), rec.end());
        } else
            data_chunks.push_back(c);
    }
    for (const Chunk &c : data_chunks)
        if (!strncmp(c.id, prefix, 2) && (!strcmp(c.id + 2, "dc") || !strcmp(c.id + 2, "db")))
            frames_.push_back({c.data, c.size});
    decoder_ = std::make_shared<CinepakDecoder>(width, height);
    size_ = {width, height};
    return !frames_.empty();
}

bool SplashVideo::next(ui::Image &frame) {
    if (pos_ >= frames_.size())
        return false;
    const auto [data, size] = frames_[pos_++];
    // empty chunk: drop frame, the picture stays
    if (size && !decoder_->decode(data, size))
        return false;
    frame = decoder_->image();
    return true;
}

namespace {

constexpr int WAVE_SPLASH = 7008, FRAME_MS = 33, HOLD_TICKS = 15;

class SplashWindow : public ui::Window {
public:
    explicit SplashWindow(SplashVideo &video) : Window(video.size(), "Clonk Planet"), video_(video) {
        setBorderless(true);
        video_.next(frame_);
    }
    void paint(ui::Canvas &c) override { c.blit(frame_, 0, 0); }
    void tick() {
        // the last frame stays for half a second
        if (video_.next(frame_))
            update();
        else if (++hold_ >= HOLD_TICKS)
            endModal(ui::IDOK);
    }

private:
    SplashVideo &video_;
    ui::Image frame_;
    int hold_ = 0;
};

} // namespace

void showSplash(const std::string &path) {
    SplashVideo video;
    if (!video.load(path))
        return;
    SplashWindow w(video);
    sound::playWave(WAVE_SPLASH);
    const int timer = ui::App::startTimer(FRAME_MS, [&w] { w.tick(); });
    w.exec();
    ui::App::stopTimer(timer);
}
