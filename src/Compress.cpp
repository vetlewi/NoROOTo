#include "Compress.h"

#include <algorithm>
#include <stdexcept>
#include <string>

#ifdef NOROOTO_HAVE_ZLIB
#include <zlib.h>
#endif
#ifdef NOROOTO_HAVE_ZSTD
#include <zstd.h>
#endif

namespace noroot {

Compression Compression::Default()
{
#ifdef NOROOTO_HAVE_ZLIB
    return ZLIB(1);
#else
    return None();
#endif
}

Compression Compression::FromSettings(int settings)
{
    if (settings < 0)
        throw std::invalid_argument("noroot: invalid compression settings " + std::to_string(settings));
    if (settings == 0)
        return None();
    if (settings < 100)
        return ZLIB(settings); // ROOT: no algorithm given means the default, zlib
    const int algorithm = settings / 100;
    const int level = settings % 100;
    switch (algorithm) {
    case static_cast<int>(Algorithm::kZLIB):
        return ZLIB(level);
    case static_cast<int>(Algorithm::kZSTD):
        return ZSTD(level);
    default:
        throw std::invalid_argument("noroot: compression settings " + std::to_string(settings) +
                                    " use an algorithm NoROOTo does not write (only zlib, 1xx, and zstd, 5xx)");
    }
}

bool Compression::Available(Algorithm algorithm)
{
    switch (algorithm) {
    case Algorithm::kNone:
        return true;
    case Algorithm::kZLIB:
#ifdef NOROOTO_HAVE_ZLIB
        return true;
#else
        return false;
#endif
    case Algorithm::kZSTD:
#ifdef NOROOTO_HAVE_ZSTD
        return true;
#else
        return false;
#endif
    }
    return false;
}

namespace detail {

namespace {

#if defined(NOROOTO_HAVE_ZLIB) || defined(NOROOTO_HAVE_ZSTD)
constexpr std::size_t kHeaderSize = 9;

void PutSize(std::uint8_t *p, std::size_t v)
{
    p[0] = static_cast<std::uint8_t>(v);
    p[1] = static_cast<std::uint8_t>(v >> 8);
    p[2] = static_cast<std::uint8_t>(v >> 16);
}
#endif

// Append one compressed block to out; false if the block does not shrink.
bool CompressBlock(const std::uint8_t *data, std::size_t size, const Compression &compression,
                   std::vector<std::uint8_t> &out)
{
#ifdef NOROOTO_HAVE_ZLIB
    if (compression.algorithm == Compression::Algorithm::kZLIB) {
        const std::size_t start = out.size();
        uLongf capacity = compressBound(static_cast<uLong>(size));
        out.resize(start + kHeaderSize + capacity);
        const int status = compress2(out.data() + start + kHeaderSize, &capacity, data, static_cast<uLong>(size),
                                     compression.level);
        if (status != Z_OK)
            throw std::runtime_error("noroot: zlib compression failed (" + std::to_string(status) + ")");
        if (capacity >= size) {
            out.resize(start);
            return false;
        }
        out.resize(start + kHeaderSize + capacity);
        std::uint8_t *header = out.data() + start;
        header[0] = 'Z';
        header[1] = 'L';
        header[2] = Z_DEFLATED;
        PutSize(header + 3, capacity);
        PutSize(header + 6, size);
        return true;
    }
#endif
#ifdef NOROOTO_HAVE_ZSTD
    if (compression.algorithm == Compression::Algorithm::kZSTD) {
        const std::size_t start = out.size();
        out.resize(start + kHeaderSize + ZSTD_compressBound(size));
        const std::size_t n =
            ZSTD_compress(out.data() + start + kHeaderSize, out.size() - start - kHeaderSize, data, size, compression.level);
        if (ZSTD_isError(n))
            throw std::runtime_error(std::string("noroot: zstd compression failed: ") + ZSTD_getErrorName(n));
        if (n >= size) {
            out.resize(start);
            return false;
        }
        out.resize(start + kHeaderSize + n);
        std::uint8_t *header = out.data() + start;
        header[0] = 'Z';
        header[1] = 'S';
        header[2] = 1; // method byte ROOT writes for zstd
        PutSize(header + 3, n);
        PutSize(header + 6, size);
        return true;
    }
#endif
    (void)data;
    (void)size;
    (void)out;
    throw std::logic_error("noroot: compression algorithm " + std::to_string(static_cast<int>(compression.algorithm)) +
                           " is not available");
}

} // namespace

void CheckCompression(const Compression &compression)
{
    if (!Compression::Available(compression.algorithm))
        throw std::invalid_argument("noroot: compression algorithm " +
                                    std::to_string(static_cast<int>(compression.algorithm)) +
                                    " is not available in this build");
    if (compression.algorithm == Compression::Algorithm::kZLIB && (compression.level < 0 || compression.level > 9))
        throw std::invalid_argument("noroot: zlib compression level must be between 0 and 9");
    if (compression.algorithm == Compression::Algorithm::kZSTD && (compression.level < 0 || compression.level > 22))
        throw std::invalid_argument("noroot: zstd compression level must be between 0 and 22");
}

std::vector<std::uint8_t> CompressObject(const std::uint8_t *data, std::size_t size, const Compression &compression)
{
    std::vector<std::uint8_t> out;
    if (!compression.Enabled() || size <= kMinCompressSize)
        return out;
    out.reserve(size / 2);
    for (std::size_t offset = 0; offset < size; offset += kMaxBlockSize) {
        const std::size_t n = std::min(kMaxBlockSize, size - offset);
        if (!CompressBlock(data + offset, n, compression, out))
            return {}; // like ROOT: if any block does not shrink, store the object as is
    }
    if (out.size() >= size)
        return {};
    return out;
}

} // namespace detail

} // namespace noroot
