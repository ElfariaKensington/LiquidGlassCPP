#pragma once
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace lg {

// Zero-dependency RGBA8 PNG writer (standard RFC 1950/1951 stored DEFLATE blocks)
// used by Windows and Linux backends for headless metrology PNG captures.
inline bool writeRGBA8PNG(const std::string& path, int w, int h, const uint8_t* rgba) {
    if (w <= 0 || h <= 0 || !rgba) return false;
    FILE* fp = std::fopen(path.c_str(), "wb");
    if (!fp) return false;

    auto writeBE32 = [](std::vector<uint8_t>& dst, uint32_t v) {
        dst.push_back((uint8_t)((v >> 24) & 0xFF));
        dst.push_back((uint8_t)((v >> 16) & 0xFF));
        dst.push_back((uint8_t)((v >> 8) & 0xFF));
        dst.push_back((uint8_t)(v & 0xFF));
    };

    auto crc32 = [](const uint8_t* data, size_t len) -> uint32_t {
        uint32_t c = 0xFFFFFFFFu;
        for (size_t i = 0; i < len; ++i) {
            c ^= data[i];
            for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (uint32_t)(-(int32_t)(c & 1u)));
        }
        return c ^ 0xFFFFFFFFu;
    };

    auto writeChunk = [&](const char tag[4], const uint8_t* data, size_t len) {
        std::vector<uint8_t> buf;
        buf.reserve(4 + len);
        buf.insert(buf.end(), (const uint8_t*)tag, (const uint8_t*)tag + 4);
        if (len > 0) buf.insert(buf.end(), data, data + len);
        std::vector<uint8_t> hdr;
        writeBE32(hdr, (uint32_t)len);
        std::fwrite(hdr.data(), 1, 4, fp);
        std::fwrite(buf.data(), 1, buf.size(), fp);
        std::vector<uint8_t> crc;
        writeBE32(crc, crc32(buf.data(), buf.size()));
        std::fwrite(crc.data(), 1, 4, fp);
    };

    static const uint8_t kSig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    std::fwrite(kSig, 1, 8, fp);

    std::vector<uint8_t> ihdr;
    writeBE32(ihdr, (uint32_t)w);
    writeBE32(ihdr, (uint32_t)h);
    ihdr.push_back(8); // bit depth
    ihdr.push_back(6); // RGBA
    ihdr.push_back(0); // compression
    ihdr.push_back(0); // filter
    ihdr.push_back(0); // interlace
    writeChunk("IHDR", ihdr.data(), ihdr.size());

    // Raw scanlines with filter byte 0 per row
    const size_t rowBytes = (size_t)w * 4;
    const size_t rawLen = (size_t)h * (1 + rowBytes);
    std::vector<uint8_t> raw;
    raw.reserve(rawLen);
    for (int y = 0; y < h; ++y) {
        raw.push_back(0);
        const uint8_t* row = rgba + (size_t)y * rowBytes;
        raw.insert(raw.end(), row, row + rowBytes);
    }

    // Wrap raw scanlines in zlib stored DEFLATE blocks (max 65535 bytes per block)
    std::vector<uint8_t> zbuf;
    zbuf.reserve(raw.size() + (raw.size() / 65535 + 2) * 5 + 6);
    zbuf.push_back(0x78);
    zbuf.push_back(0x01);
    uint32_t s1 = 1, s2 = 0;
    for (size_t off = 0; off < raw.size(); ) {
        size_t chunk = std::min<size_t>(65535, raw.size() - off);
        bool last = (off + chunk == raw.size());
        zbuf.push_back(last ? 0x01 : 0x00);
        uint16_t len16 = (uint16_t)chunk;
        uint16_t nlen16 = (uint16_t)(~len16);
        zbuf.push_back((uint8_t)(len16 & 0xFF));
        zbuf.push_back((uint8_t)(len16 >> 8));
        zbuf.push_back((uint8_t)(nlen16 & 0xFF));
        zbuf.push_back((uint8_t)(nlen16 >> 8));
        zbuf.insert(zbuf.end(), raw.data() + off, raw.data() + off + chunk);
        for (size_t i = 0; i < chunk; ++i) {
            s1 = (s1 + raw[off + i]) % 65521u;
            s2 = (s2 + s1) % 65521u;
        }
        off += chunk;
    }
    writeBE32(zbuf, (s2 << 16) | s1);
    writeChunk("IDAT", zbuf.data(), zbuf.size());
    writeChunk("IEND", nullptr, 0);
    std::fclose(fp);
    return true;
}

} // namespace lg
