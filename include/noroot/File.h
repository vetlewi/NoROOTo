/*!
 * \file File.h
 * \brief Write ROOT files: directories, keys and the StreamerInfo record.
 */

#ifndef NOROOT_FILE_H
#define NOROOT_FILE_H

#include "noroot/Compression.h"

#include <array>
#include <cstdint>
#include <fstream>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace noroot {

class Buffer;
class File;
class Object;

//! Options for File.
struct FileOptions {
    //! Title stored in the file's top directory.
    std::string title;
    //! Write every record in ROOT's 64-bit ("big file") format, even below 2 GB.
    /*! Files of 2 GB and more switch to it automatically; this is mainly for tests. */
    bool force_64bit = false;
    //! How objects are compressed. Directory records and key lists are never compressed.
    Compression compression = Compression::Default();
};

//! A directory in a ROOT file (TDirectory). Owned by its File.
class Directory {
public:
    Directory(const Directory &) = delete;
    Directory &operator=(const Directory &) = delete;

    [[nodiscard]] const std::string &GetName() const { return name_; }
    [[nodiscard]] const std::string &GetTitle() const { return title_; }

    //! Get or create a subdirectory. A path like "a/b" creates every missing level.
    /*! \param title Title of the last level when it is created; defaults to its name. */
    Directory &Mkdir(const std::string &path, const std::string &title = "");

    //! Write an object in this directory now, under its name.
    /*! Writing the same name again adds a new cycle, as ROOT does. */
    void Write(const Object &object);

private:
    friend class File;

    Directory(File &file, Directory *parent, std::string name, std::string title);

    File &file_;
    Directory *parent_;
    std::string name_;
    std::string title_;
    std::int64_t seek_dir_ = 0;      // position of this directory's key (or of the file's first key)
    std::int32_t nbytes_name_ = 0;   // bytes from seek_dir_ to the directory record
    std::uint32_t created_ = 0;      // TDatime
    std::array<std::uint8_t, 16> uuid_{};
    std::vector<std::vector<std::uint8_t>> key_headers_; // serialized keys of the contents, in order
    std::vector<std::pair<std::string, std::int16_t>> cycles_;
    std::vector<std::unique_ptr<Directory>> subdirs_;
};

//! A ROOT file opened for writing (like TFile with "RECREATE").
/*!
 * Objects are written as they are passed to Write(); directories, the list of
 * keys and the StreamerInfo record are completed by Close(), which the
 * destructor calls if needed. Objects are compressed as FileOptions::compression says.
 */
class File {
public:
    explicit File(const std::string &path, FileOptions options = {});
    ~File();

    File(const File &) = delete;
    File &operator=(const File &) = delete;

    //! The top directory.
    Directory &Root() { return *root_; }

    //! Get or create a directory below the top directory.
    Directory &Mkdir(const std::string &path, const std::string &title = "") { return root_->Mkdir(path, title); }

    //! Write an object in the top directory.
    void Write(const Object &object);

    //! Finish the file. Further writes throw.
    void Close();

    [[nodiscard]] bool IsOpen() const { return open_; }

private:
    friend class Directory;

    struct Key {
        std::string class_name;
        std::string name;
        std::string title;
        std::int16_t cycle = 1;
        std::int64_t seek_pdir = 0;
    };

    // Append a key with its payload at the end of the file; returns the serialized key header.
    // With compress, the payload is compressed when that is worthwhile.
    std::vector<std::uint8_t> AppendKey(const Key &key, const Buffer &payload, std::int64_t *seek_key = nullptr,
                                        bool compress = false);
    std::vector<std::uint8_t> MakeKeyHeader(const Key &key, std::int64_t seek_key, std::int32_t objlen,
                                            std::int32_t nbytes_payload) const;
    void WriteAt(std::int64_t position, const std::uint8_t *data, std::size_t size);
    void CreateDirectoryRecord(Directory &dir);
    void WriteDirectoryRecord(const Directory &dir, std::int64_t seek_keys, std::int32_t nbytes_keys,
                              std::uint32_t modified);
    void CloseDirectory(Directory &dir);
    void WriteStreamerInfo();
    void WriteFreeSegments();
    void WriteHeader();
    void Register(const std::string &class_name);
    [[nodiscard]] bool Big(std::int64_t position) const;

    std::string path_;
    FileOptions options_;
    std::fstream stream_;
    bool open_ = false;
    std::int64_t end_ = 0;
    std::int64_t seek_info_ = 0;
    std::int32_t nbytes_info_ = 0;
    std::int64_t seek_free_ = 0;
    std::int32_t nbytes_free_ = 0;
    std::array<std::uint8_t, 16> uuid_{};
    std::set<std::string> classes_;
    std::unique_ptr<Directory> root_;
};

} // namespace noroot

#endif // NOROOT_FILE_H
