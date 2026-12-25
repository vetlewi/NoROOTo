#ifndef NOROOTO_STREAMERS_H
#define NOROOTO_STREAMERS_H

#include "norooto/Buffer.h"
#include "norooto/Histogram.h"

#include <cstdint>
#include <string>

namespace norooto::detail {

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

//! TAttLine, TAttFill and TAttMarker, each with its byte count.
inline void StreamAttributes(Buffer &b, const Attributes &attributes)
{
    const auto line = b.StartObject(2); // TAttLine
    b.WriteI16(attributes.line_color);
    b.WriteI16(attributes.line_style);
    b.WriteI16(attributes.line_width);
    b.EndObject(line);

    const auto fill = b.StartObject(2); // TAttFill
    b.WriteI16(attributes.fill_color);
    b.WriteI16(attributes.fill_style);
    b.EndObject(fill);

    const auto marker = b.StartObject(3); // TAttMarker
    b.WriteI16(attributes.marker_color);
    b.WriteI16(attributes.marker_style);
    b.WriteF32(attributes.marker_size);
    b.EndObject(marker);
}

} // namespace norooto::detail

#endif // NOROOTO_STREAMERS_H
