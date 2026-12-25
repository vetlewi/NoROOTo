#include "Buffer.h"

#include "norooto/Object.h"

#include <cstring>
#include <stdexcept>
#include <string>

namespace norooto {

void detail::ObjectAccess::Stream(const Object &object, Buffer &buffer) { object.Stream(buffer); }

void Buffer::WriteU16(std::uint16_t v)
{
    data_.push_back(static_cast<std::uint8_t>(v >> 8));
    data_.push_back(static_cast<std::uint8_t>(v));
}

void Buffer::WriteU32(std::uint32_t v)
{
    for (int shift = 24; shift >= 0; shift -= 8)
        data_.push_back(static_cast<std::uint8_t>(v >> shift));
}

void Buffer::WriteU64(std::uint64_t v)
{
    for (int shift = 56; shift >= 0; shift -= 8)
        data_.push_back(static_cast<std::uint8_t>(v >> shift));
}

void Buffer::WriteF32(float v)
{
    std::uint32_t bits;
    static_assert(sizeof(bits) == sizeof(v));
    std::memcpy(&bits, &v, sizeof(bits));
    WriteU32(bits);
}

void Buffer::WriteF64(double v)
{
    std::uint64_t bits;
    static_assert(sizeof(bits) == sizeof(v));
    std::memcpy(&bits, &v, sizeof(bits));
    WriteU64(bits);
}

namespace {

// Store values big-endian. Written byte by byte so it does not depend on the host's
// byte order; compilers turn each store into a single byte swap.
void StoreBigEndian(std::uint8_t *p, std::uint32_t v)
{
    p[0] = static_cast<std::uint8_t>(v >> 24);
    p[1] = static_cast<std::uint8_t>(v >> 16);
    p[2] = static_cast<std::uint8_t>(v >> 8);
    p[3] = static_cast<std::uint8_t>(v);
}

void StoreBigEndian(std::uint8_t *p, std::uint64_t v)
{
    StoreBigEndian(p, static_cast<std::uint32_t>(v >> 32));
    StoreBigEndian(p + 4, static_cast<std::uint32_t>(v));
}

// Append n values of T, each as its bit pattern U, big-endian.
template <typename U, typename T>
void AppendBigEndian(std::vector<std::uint8_t> &data, const T *v, std::size_t n)
{
    static_assert(sizeof(U) == sizeof(T));
    const std::size_t start = data.size();
    data.resize(start + sizeof(U) * n);
    std::uint8_t *out = data.data() + start;
    for (std::size_t i = 0; i < n; ++i) {
        U bits;
        std::memcpy(&bits, v + i, sizeof(bits));
        StoreBigEndian(out + sizeof(U) * i, bits);
    }
}

} // namespace

void Buffer::WriteArray(const double *v, std::size_t n) { AppendBigEndian<std::uint64_t>(data_, v, n); }

void Buffer::WriteArray(const float *v, std::size_t n) { AppendBigEndian<std::uint32_t>(data_, v, n); }

void Buffer::WriteArray(const std::int32_t *v, std::size_t n) { AppendBigEndian<std::uint32_t>(data_, v, n); }

void Buffer::WriteBytes(const void *data, std::size_t n)
{
    const auto *p = static_cast<const std::uint8_t *>(data);
    data_.insert(data_.end(), p, p + n);
}

void Buffer::WriteString(std::string_view s)
{
    if (s.size() < 255) {
        WriteU8(static_cast<std::uint8_t>(s.size()));
    } else {
        if (s.size() > 0x7FFFFFFF)
            throw std::length_error("norooto::Buffer: string too long");
        WriteU8(255);
        WriteU32(static_cast<std::uint32_t>(s.size()));
    }
    WriteBytes(s.data(), s.size());
}

void Buffer::WriteCString(std::string_view s)
{
    WriteBytes(s.data(), s.size());
    WriteU8(0);
}

std::size_t Buffer::StartObject(std::int16_t version)
{
    const std::size_t start = data_.size();
    WriteU32(0);
    WriteI16(version);
    return start;
}

void Buffer::EndObject(std::size_t start)
{
    const std::size_t count = data_.size() - start - 4;
    if (count >= kByteCountMask)
        throw std::length_error("norooto::Buffer: object larger than 1 GB cannot be byte-counted");
    PatchU32(start, static_cast<std::uint32_t>(count) | kByteCountMask);
}

std::uint32_t Buffer::Tag(std::size_t position) const
{
    const std::size_t tag = displacement_ + position + kMapOffset;
    if (tag >= kByteCountMask)
        throw std::length_error("norooto::Buffer: reference beyond 1 GB");
    return static_cast<std::uint32_t>(tag);
}

void Buffer::WriteObjectAny(const Object *object)
{
    if (object == nullptr) {
        WriteU32(0);
        return;
    }
    if (const auto it = objects_.find(object); it != objects_.end()) {
        WriteU32(it->second);
        return;
    }
    const std::size_t start = data_.size();
    objects_.emplace(object, Tag(start));
    WriteU32(0);
    const std::string class_name = object->ClassName();
    if (const auto it = classes_.find(class_name); it != classes_.end()) {
        WriteU32(it->second | kClassMask);
    } else {
        classes_.emplace(class_name, Tag(data_.size()));
        WriteU32(kNewClassTag);
        WriteCString(class_name);
    }
    ObjectAccess::Stream(*object, *this);
    const std::size_t count = data_.size() - start - 4;
    if (count >= kByteCountMask)
        throw std::length_error("norooto::Buffer: object larger than 1 GB cannot be byte-counted");
    PatchU32(start, static_cast<std::uint32_t>(count) | kByteCountMask);
}

std::vector<std::string> Buffer::ClassesWritten() const
{
    std::vector<std::string> names;
    for (const auto &entry : classes_)
        names.push_back(entry.first);
    return names;
}

void Buffer::Clear()
{
    data_.clear();
    classes_.clear();
    objects_.clear();
}

void Buffer::Reset(std::size_t displacement)
{
    Clear();
    displacement_ = displacement;
}

void Buffer::PatchU32(std::size_t position, std::uint32_t v)
{
    if (position + 4 > data_.size())
        throw std::out_of_range("norooto::Buffer::PatchU32 out of range");
    for (int i = 0; i < 4; ++i)
        data_[position + i] = static_cast<std::uint8_t>(v >> (24 - 8 * i));
}

} // namespace norooto
