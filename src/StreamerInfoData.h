#ifndef NOROOTO_STREAMERINFODATA_H
#define NOROOTO_STREAMERINFODATA_H

#include <cstddef>
#include <vector>

namespace norooto::detail {

//! A serialized TStreamerInfo, as it appears in a file's StreamerInfo list.
struct StreamerRecord {
    const char *name;                  //!< Class name.
    int version;                       //!< Class version the record describes.
    std::vector<const char *> depends; //!< Classes whose records must also be written.
    const unsigned char *data;         //!< Self-contained object (byte count, new-class tag, body).
    std::size_t size;                  //!< Size of data in bytes.
};

//! All records known to the library (generated, see tools/generate_streamers.py).
const std::vector<StreamerRecord> &StreamerRecords();

} // namespace norooto::detail

#endif // NOROOTO_STREAMERINFODATA_H
