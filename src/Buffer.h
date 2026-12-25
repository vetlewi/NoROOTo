/*!
 * \file Buffer.h
 * \brief Big-endian serialization buffer following ROOT's TBufferFile conventions.
 */

#ifndef NOROOTO_BUFFER_H
#define NOROOTO_BUFFER_H

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace norooto {

class Object;

namespace detail {

class Buffer;

//! Lets the library (and its tests) call Object::Stream(), which users do not see.
struct ObjectAccess {
    static void Stream(const Object &object, Buffer &buffer);
};

//! Growable byte buffer that writes values the way ROOT's TBufferFile does.
/*!
 * All numbers are written big-endian. Objects are written with a byte count
 * and version header (see StartObject() / EndObject()). Objects referenced by
 * pointer are written with WriteObjectAny(), which, as ROOT does, writes a
 * class name only the first time and an object only the first time it is
 * seen; later occurrences refer back to the first one.
 *
 * Back-references are offsets from the start of the object's key, so a buffer
 * that will hold them must be told the key length (the displacement).
 */
class Buffer {
public:
    //! Bit set in a byte count to mark it as such.
    static constexpr std::uint32_t kByteCountMask = 0x40000000;
    //! Tag announcing a class name in WriteObjectAny().
    static constexpr std::uint32_t kNewClassTag = 0xFFFFFFFF;
    //! Bit set in a reference to a class already written.
    static constexpr std::uint32_t kClassMask = 0x80000000;
    //! Added to buffer offsets in references (ROOT's kMapOffset).
    static constexpr std::uint32_t kMapOffset = 2;

    //! \param displacement Bytes in front of the buffer in its key (the key length).
    explicit Buffer(std::size_t displacement = 0) : displacement_(displacement) {}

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

    //! Write an object referenced by pointer.
    /*!
     * Null is written as 0. An object already written to this buffer is written
     * as a reference to it. Otherwise: byte count, the class (its name the first
     * time, then a reference), and the object.
     */
    void WriteObjectAny(const Object *object);

    //! Classes written by WriteObjectAny() so far.
    [[nodiscard]] std::vector<std::string> ClassesWritten() const;

    //! Overwrite four bytes at a position already written.
    void PatchU32(std::size_t position, std::uint32_t v);

    [[nodiscard]] std::size_t Size() const { return data_.size(); }
    [[nodiscard]] const std::vector<std::uint8_t> &Data() const { return data_; }
    void Reserve(std::size_t n) { data_.reserve(n); }
    //! Forget the contents, and the objects and classes written.
    void Clear();

    //! Clear(), keeping the memory, and set a new displacement (see the constructor).
    /*! For reusing one buffer for many objects without allocating it again. */
    void Reset(std::size_t displacement);

private:
    [[nodiscard]] std::uint32_t Tag(std::size_t position) const;

    std::vector<std::uint8_t> data_;
    std::size_t displacement_ = 0;
    std::map<std::string, std::uint32_t, std::less<>> classes_; // class name -> tag
    std::map<const Object *, std::uint32_t> objects_;           // object -> tag
};

} // namespace detail

using detail::Buffer; // for the library's own sources; this header is not installed

} // namespace norooto

#endif // NOROOTO_BUFFER_H
