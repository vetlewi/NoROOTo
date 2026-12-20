#include "noroot/Buffer.h"

#include "noroot/Object.h"

#include <cstring>
#include <stdexcept>
#include <string>

namespace noroot {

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

void Buffer::WriteArray(const double *v, std::size_t n)
{
    data_.reserve(data_.size() + 8 * n);
    for (std::size_t i = 0; i < n; ++i)
        WriteF64(v[i]);
}

void Buffer::WriteArray(const float *v, std::size_t n)
{
    data_.reserve(data_.size() + 4 * n);
    for (std::size_t i = 0; i < n; ++i)
        WriteF32(v[i]);
}

void Buffer::WriteArray(const std::int32_t *v, std::size_t n)
{
    data_.reserve(data_.size() + 4 * n);
    for (std::size_t i = 0; i < n; ++i)
        WriteI32(v[i]);
}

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
            throw std::length_error("noroot::Buffer: string too long");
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
        throw std::length_error("noroot::Buffer: object larger than 1 GB cannot be byte-counted");
    PatchU32(start, static_cast<std::uint32_t>(count) | kByteCountMask);
}

std::uint32_t Buffer::Tag(std::size_t position) const
{
    const std::size_t tag = displacement_ + position + kMapOffset;
    if (tag >= kByteCountMask)
        throw std::length_error("noroot::Buffer: reference beyond 1 GB");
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
    object->Stream(*this);
    const std::size_t count = data_.size() - start - 4;
    if (count >= kByteCountMask)
        throw std::length_error("noroot::Buffer: object larger than 1 GB cannot be byte-counted");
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

void Buffer::PatchU32(std::size_t position, std::uint32_t v)
{
    if (position + 4 > data_.size())
        throw std::out_of_range("noroot::Buffer::PatchU32 out of range");
    for (int i = 0; i < 4; ++i)
        data_[position + i] = static_cast<std::uint8_t>(v >> (24 - 8 * i));
}

} // namespace noroot
