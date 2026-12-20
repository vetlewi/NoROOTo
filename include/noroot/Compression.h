/*!
 * \file Compression.h
 * \brief Compression settings for ROOT files.
 */

#ifndef NOROOT_COMPRESSION_H
#define NOROOT_COMPRESSION_H

namespace noroot {

//! How objects are compressed, as in ROOT's compression settings.
/*!
 * ROOT stores the settings as 100 * algorithm + level (e.g. 101 for zlib at
 * level 1). Objects of 256 bytes or less, and objects that do not shrink, are
 * stored uncompressed, as ROOT does.
 */
struct Compression {
    //! Algorithms, numbered as in ROOT's ROOT::RCompressionSetting::EAlgorithm.
    enum class Algorithm : int {
        kNone = 0,
        kZLIB = 1,
    };

    Algorithm algorithm = Algorithm::kNone;
    int level = 0; //!< 1 (fastest) to 9 (smallest) for zlib; 0 means uncompressed.

    //! No compression.
    static Compression None() { return {}; }

    //! zlib, which every ROOT version reads.
    static Compression ZLIB(int level = 1) { return {Algorithm::kZLIB, level}; }

    //! zlib at level 1 if the library was built with zlib, otherwise none.
    static Compression Default();

    //! Whether this build of NoROOTio supports the algorithm.
    static bool Available(Algorithm algorithm);

    //! True if objects will be compressed.
    [[nodiscard]] bool Enabled() const { return algorithm != Algorithm::kNone && level > 0; }

    //! The value ROOT stores in the file header (fCompress).
    [[nodiscard]] int Settings() const { return Enabled() ? 100 * static_cast<int>(algorithm) + level : 0; }
};

} // namespace noroot

#endif // NOROOT_COMPRESSION_H
