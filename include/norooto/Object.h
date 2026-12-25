/*!
 * \file Object.h
 * \brief Interface for anything that can be stored under a key in a ROOT file.
 */

#ifndef NOROOTO_OBJECT_H
#define NOROOTO_OBJECT_H

#include <string>

namespace norooto {

namespace detail {
class Buffer;
struct ObjectAccess;
} // namespace detail

//! An object that can be written to a ROOT file.
/*!
 * The classes of NoROOTo that derive from it are the ones that can be written;
 * it is not meant to be derived from elsewhere.
 */
class Object {
public:
    virtual ~Object() = default;

    //! ROOT class name, e.g. "TH1D".
    [[nodiscard]] virtual std::string ClassName() const = 0;

    //! Object name, used as the key name.
    [[nodiscard]] virtual std::string GetName() const = 0;

    //! Object title, used as the key title.
    [[nodiscard]] virtual std::string GetTitle() const = 0;

private:
    friend struct detail::ObjectAccess;

    // Serialize the object, including its byte count and version header.
    virtual void Stream(detail::Buffer &buffer) const = 0;
};

} // namespace norooto

#endif // NOROOTO_OBJECT_H
