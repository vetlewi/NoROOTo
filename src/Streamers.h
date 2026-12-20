#ifndef NOROOT_STREAMERS_H
#define NOROOT_STREAMERS_H

#include "noroot/Buffer.h"

#include <cstdint>
#include <string>

namespace noroot::detail {

//! TObject: version, fUniqueID and fBits.
/*! ROOT strips kIsOnHeap and kNotDeleted from the bits it writes. */
inline void StreamTObject(Buffer &b, std::uint32_t bits)
{
    b.WriteI16(1); // TObject version
    b.WriteU32(0); // fUniqueID
    b.WriteU32(bits);
}

//! TNamed, with its byte count.
inline void StreamTNamed(Buffer &b, const std::string &name, const std::string &title, std::uint32_t bits)
{
    const auto start = b.StartObject(1);
    StreamTObject(b, bits);
    b.WriteString(name);
    b.WriteString(title);
    b.EndObject(start);
}

} // namespace noroot::detail

#endif // NOROOT_STREAMERS_H
