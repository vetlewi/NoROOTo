#ifndef NOROOTO_COMPRESS_H
#define NOROOTO_COMPRESS_H

#include "norooto/Compression.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace norooto::detail {

//! Largest uncompressed size of one compressed block (3-byte size fields).
constexpr std::size_t kMaxBlockSize = 0xffffff;

//! Objects this size or smaller are never compressed (as in ROOT's TKey).
constexpr std::size_t kMinCompressSize = 256;

//! Throw std::invalid_argument if the settings cannot be used by this build.
void CheckCompression(const Compression &compression);

//! Compress an object into ROOT's block format.
/*!
 * Each block holds at most kMaxBlockSize input bytes and starts with a 9-byte
 * header: algorithm tag (2), method (1), compressed size (3, little-endian),
 * uncompressed size (3, little-endian).
 * Blocks are independent, so an object of several blocks is compressed by up to
 * `threads` threads (0: one per core); the result is the same for any number.
 * \return The compressed bytes, or an empty vector if the object should be
 *         stored uncompressed (compression off, object small, or no gain).
 */
std::vector<std::uint8_t> CompressObject(const std::uint8_t *data, std::size_t size, const Compression &compression,
                                         unsigned threads = 1);

} // namespace norooto::detail

#endif // NOROOTO_COMPRESS_H
