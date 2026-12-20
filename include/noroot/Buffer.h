/*!
 * \file Buffer.h
 * \brief Big-endian serialization buffer following ROOT's TBufferFile conventions.
 */

#ifndef NOROOT_BUFFER_H
#define NOROOT_BUFFER_H

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace noroot {

class Object;

//! Growable byte buffer that writes values the way ROOT's TBufferFile does.
/*!
 * All numbers are written big-endian. Objects are written with a byte count
 * and version header (see StartObject() / EndObject()). Objects referenced by
 * pointer are always written in full with a new-class tag (WriteObjectAny());
 * back-references are never used, so a serialized object does not depend on
 * where in the file it ends up.
 */
class Buffer {
public:
    //! Bit set in a byte count to mark it as such.
    static constexpr std::uint32_t kByteCountMask = 0x40000000;
    //! Tag announcing a class name in WriteObjectAny().
    static constexpr std::uint32_t kNewClassTag = 0xFFFFFFFF;

    void WriteBool(bool v) { WriteU8(v ? 1 : 0); }
    void WriteI8(std::int8_t v) { WriteU8(static_cast<std::uint8_t>(v)); }
    void WriteU8(std::uint8_t v) { data_.push_back(v); }
    void WriteI16(std::int16_t v) { WriteU16(static_cast<std::uint16_t>(v)); }
    void WriteU16(std::uint16_t v);
    void WriteI32(std::int32_t v) { WriteU32(static_cast<std::uint32_t>(v)); }
    void WriteU32(std::uint32_t v);
    void WriteI64(std::int64_t v) { WriteU64(static_cast<std::uint64_t>(v)); }
    void WriteU64(std::uint64_t v);
    void WriteF32(float v);
    void WriteF64(double v);

    void WriteArray(const double *v, std::size_t n);
    void WriteArray(const float *v, std::size_t n);
    void WriteArray(const std::int32_t *v, std::size_t n);

    //! Write raw bytes.
    void WriteBytes(const void *data, std::size_t n);

    //! Write a string with ROOT's length prefix (1 byte, or 255 followed by 4 bytes).
    void WriteString(std::string_view s);

    //! Write a null-terminated C string (used for class names).
    void WriteCString(std::string_view s);

    //! Write a placeholder byte count and the class version.
    /*! \return The position to pass to EndObject(). */
    std::size_t StartObject(std::int16_t version);

    //! Fill in the byte count reserved by StartObject().
    void EndObject(std::size_t start);

    //! Write an object referenced by pointer: null, or new-class tag, class name and the object.
    void WriteObjectAny(const Object *object);

    //! Overwrite four bytes at a position already written.
    void PatchU32(std::size_t position, std::uint32_t v);

    [[nodiscard]] std::size_t Size() const { return data_.size(); }
    [[nodiscard]] const std::vector<std::uint8_t> &Data() const { return data_; }
    void Reserve(std::size_t n) { data_.reserve(n); }
    void Clear() { data_.clear(); }

private:
    std::vector<std::uint8_t> data_;
};

} // namespace noroot

#endif // NOROOT_BUFFER_H
