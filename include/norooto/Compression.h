/*!
 * \file Compression.h
 * \brief Compression settings for ROOT files.
 */

#ifndef NOROOTO_COMPRESSION_H
#define NOROOTO_COMPRESSION_H

namespace norooto {

//! How objects are compressed, as in ROOT's compression settings.
/*!
 * ROOT stores the settings as 100 * algorithm + level: 101 is zlib at level 1
 * (TFile's default), 505 zstd at level 5. Objects of 256 bytes or less, and
 * objects that do not shrink, are stored uncompressed, as ROOT does.
 */
struct Compression {
    //! Algorithms, numbered as in ROOT's ROOT::RCompressionSetting::EAlgorithm.
    enum class Algorithm : int {
        kNone = 0,
        kZLIB = 1,
        kZSTD = 5,
    };

    Algorithm algorithm = Algorithm::kNone;
    int level = 0; //!< 1 (fastest) to 9 (smallest) for zlib, 1 to 22 for zstd; 0 means uncompressed.

    //! No compression.
    static Compression None() { return {}; }

    //! zlib, which every ROOT version reads.
    static Compression ZLIB(int level = 1) { return {Algorithm::kZLIB, level}; }

    //! zstd, which ROOT reads since 6.20. Smaller and faster than zlib.
    static Compression ZSTD(int level = 5) { return {Algorithm::kZSTD, level}; }

    //! zlib at level 1 (ROOT's TFile default) if the library was built with zlib, otherwise none.
    static Compression Default();

    //! From ROOT's settings number, e.g. 101 or 505. 0 means none; 1 to 99 mean zlib at that level.
    /*! \throws std::invalid_argument for algorithms NoROOTo does not write (LZMA, LZ4). */
    static Compression FromSettings(int settings);

    //! Whether this build of NoROOTo supports the algorithm.
    static bool Available(Algorithm algorithm);

    //! True if objects will be compressed.
    [[nodiscard]] bool Enabled() const { return algorithm != Algorithm::kNone && level > 0; }

    //! The value ROOT stores in the file header (fCompress).
    [[nodiscard]] int Settings() const { return Enabled() ? 100 * static_cast<int>(algorithm) + level : 0; }
};

} // namespace norooto

#endif // NOROOTO_COMPRESSION_H
