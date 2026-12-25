/*!
 * \file File.h
 * \brief Write ROOT files: directories, keys and the StreamerInfo record.
 */

#ifndef NOROOTO_FILE_H
#define NOROOTO_FILE_H

#include "norooto/Compression.h"

#include <array>
#include <cstdint>
#include <fstream>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace norooto {

namespace detail {
class Buffer;
} // namespace detail

class File;
class Object;
class TNtuple;
class TTree;

//! Options for File.
struct FileOptions {
    //! Title stored in the file's top directory.
    std::string title;
    //! Write every record in ROOT's 64-bit ("big file") format, even below 2 GB.
    /*! Files of 2 GB and more switch to it automatically; this is mainly for tests. */
    bool force_64bit = false;
    //! How objects are compressed. Directory records and key lists are never compressed.
    Compression compression = Compression::Default();
    //! Threads that compress the blocks of one large object (over 16 MB) in parallel.
    /*! 0 uses every core, 1 compresses on the calling thread. The bytes written do not depend on it. */
    unsigned compression_threads = 0;
};

//! A directory in a ROOT file (TDirectory). Owned by its File.
class Directory {
public:
    Directory(const Directory &) = delete;
    Directory &operator=(const Directory &) = delete;
    ~Directory();

    [[nodiscard]] const std::string &GetName() const { return name_; }
    [[nodiscard]] const std::string &GetTitle() const { return title_; }

    //! Get or create a subdirectory. A path like "a/b" creates every missing level.
    /*!
     * \param title Title of the last level when it is created; defaults to its name.
     * \throws std::invalid_argument if an object or tree in the way has the name of a level.
     */
    Directory &Mkdir(const std::string &path, const std::string &title = "");

    //! Write an object in this directory now, under its name.
    /*!
     * Writing the same name again adds a new cycle, as ROOT does.
     * \throws std::invalid_argument if a subdirectory has that name.
     * \throws std::length_error if the name is too long for a ROOT key (about 32 kB with the title).
     */
    void Write(const Object &object);

    //! Create a tree in this directory. The directory owns it.
    /*!
     * The tree is written when the file closes, or earlier with TTree::Write().
     * \throws std::invalid_argument if the directory already has a tree or subdirectory of that name.
     */
    TTree &MakeTree(const std::string &name, const std::string &title = "");

    //! Create an ntuple of float columns, e.g. varlist "x:y:z". The directory owns it.
    TNtuple &MakeNtuple(const std::string &name, const std::string &title, const std::string &varlist);

private:
    friend class File;
    friend class TTree;

    Directory(File &file, Directory *parent, std::string name, std::string title);

    void WriteObject(const Object &object);
    [[nodiscard]] bool HasSubdirectory(const std::string &name) const;
    // An object already written, or a tree, which may not be written yet.
    [[nodiscard]] bool HasObject(const std::string &name) const;
    void CheckTreeName(const std::string &name) const;

    File &file_;
    Directory *parent_;
    std::string name_;
    std::string title_;
    std::int64_t seek_dir_ = 0;      // position of this directory's key (or of the file's first key)
    std::int32_t nbytes_name_ = 0;   // bytes from seek_dir_ to the directory record
    std::uint32_t created_ = 0;      // TDatime
    std::array<std::uint8_t, 16> uuid_{};
    // Names and serialized keys of the contents. As in ROOT, the newest cycle of
    // a name comes before the older ones: readers take the first key they find.
    std::vector<std::pair<std::string, std::vector<std::uint8_t>>> keys_;
    std::vector<std::pair<std::string, std::int16_t>> cycles_;
    std::vector<std::unique_ptr<Directory>> subdirs_;
    std::vector<std::unique_ptr<TTree>> trees_;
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

    //! Create a tree in the top directory; see Directory::MakeTree().
    TTree &MakeTree(const std::string &name, const std::string &title = "") { return root_->MakeTree(name, title); }

    //! Create an ntuple in the top directory; see Directory::MakeNtuple().
    TNtuple &MakeNtuple(const std::string &name, const std::string &title, const std::string &varlist)
    {
        return root_->MakeNtuple(name, title, varlist);
    }

    //! Write the trees, then finish the file. Further writes throw.
    void Close();

    [[nodiscard]] bool IsOpen() const { return open_; }

private:
    friend class Directory;
    friend class TTree;

    struct Key {
        std::string class_name;
        std::string name;
        std::string title;
        std::int16_t cycle = 1;
        std::int64_t seek_pdir = 0;
        bool big = false; // 64-bit record even in a small file (as ROOT writes baskets)
    };

    // Append a key with its payload at the end of the file; returns the serialized key header.
    // With compress, the payload is compressed when that is worthwhile. extra_header is
    // appended to the key header and counted in its length (the fields of a TBasket).
    std::vector<std::uint8_t> AppendKey(const Key &key, const detail::Buffer &payload, std::int64_t *seek_key = nullptr,
                                        bool compress = false, const detail::Buffer *extra_header = nullptr);
    std::vector<std::uint8_t> MakeKeyHeader(const Key &key, std::int64_t seek_key, std::int32_t objlen,
                                            std::int32_t nbytes_payload, const detail::Buffer *extra_header = nullptr) const;
    // Length of the header of a key appended next (without extra header).
    [[nodiscard]] std::size_t NextKeyLength(const Key &key) const;
    void WriteTrees(Directory &dir);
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
    // Serializes objects written with Directory::Write(); kept between objects so large
    // histograms do not allocate (and page in) a new buffer each time. Released by Close().
    std::unique_ptr<detail::Buffer> object_buffer_;
    std::unique_ptr<Directory> root_;
};

} // namespace norooto

#endif // NOROOTO_FILE_H
