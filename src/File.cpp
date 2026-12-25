#include "norooto/File.h"

#include "Buffer.h"
#include "norooto/Object.h"
#include "norooto/Tree.h"

#include "Compress.h"
#include "StreamerInfoData.h"

#include <algorithm>
#include <ctime>
#include <functional>
#include <random>
#include <stdexcept>
#include <string_view>

namespace norooto {

namespace {

// Offsets at or past this point need ROOT's 64-bit records (TFile::kStartBigFile).
constexpr std::int64_t kStartBigFile = 2000000000;
// The first key starts here (fBEGIN).
constexpr std::int64_t kBegin = 100;
// The ROOT version this writer claims to be (6.24/00, as uproot does).
constexpr std::int32_t kFileVersion = 62400;
// Size of a TDirectory record, small and big format alike.
constexpr std::size_t kDirectoryRecordSize = 60;
// ROOT cuts the title in a key to this length (kTitleMax); the object keeps all of its own.
constexpr std::size_t kMaxKeyTitle = 32000;

std::uint32_t Datime()
{
    const std::time_t now = std::time(nullptr);
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &now);
#else
    localtime_r(&now, &tm);
#endif
    const auto year = static_cast<std::uint32_t>(tm.tm_year + 1900);
    return ((year - 1995) << 26) | (static_cast<std::uint32_t>(tm.tm_mon + 1) << 22) |
           (static_cast<std::uint32_t>(tm.tm_mday) << 17) | (static_cast<std::uint32_t>(tm.tm_hour) << 12) |
           (static_cast<std::uint32_t>(tm.tm_min) << 6) | static_cast<std::uint32_t>(tm.tm_sec);
}

std::array<std::uint8_t, 16> MakeUUID()
{
    // One per thread, so that threads can each write a file of their own.
    thread_local std::mt19937_64 engine{std::random_device{}()};
    std::array<std::uint8_t, 16> uuid{};
    for (std::size_t i = 0; i < uuid.size(); i += 8) {
        const std::uint64_t r = engine();
        for (std::size_t j = 0; j < 8; ++j)
            uuid[i + j] = static_cast<std::uint8_t>(r >> (8 * j));
    }
    uuid[6] = static_cast<std::uint8_t>((uuid[6] & 0x0F) | 0x40); // version 4
    uuid[8] = static_cast<std::uint8_t>((uuid[8] & 0x3F) | 0x80); // RFC 4122 variant
    return uuid;
}

// fNbytes of a serialized key header: key plus stored (possibly compressed) payload.
std::int32_t KeyNbytes(const std::vector<std::uint8_t> &header)
{
    return static_cast<std::int32_t>((std::uint32_t(header[0]) << 24) | (std::uint32_t(header[1]) << 16) |
                                     (std::uint32_t(header[2]) << 8) | std::uint32_t(header[3]));
}

std::size_t StringSize(std::string_view s) { return (s.size() < 255 ? 1 : 5) + s.size(); }

const detail::StreamerRecord *FindRecord(const std::string &name)
{
    for (const auto &record : detail::StreamerRecords()) {
        if (name == record.name)
            return &record;
    }
    return nullptr;
}

std::vector<std::string> SplitPath(const std::string &path)
{
    std::vector<std::string> parts;
    std::size_t start = 0;
    while (start <= path.size()) {
        const std::size_t end = std::min(path.find('/', start), path.size());
        if (end > start)
            parts.push_back(path.substr(start, end - start));
        start = end + 1;
    }
    return parts;
}

} // namespace

// ########################################################################

Directory::Directory(File &file, Directory *parent, std::string name, std::string title)
    : file_(file), parent_(parent), name_(std::move(name)), title_(std::move(title)), uuid_(MakeUUID())
{
}

Directory::~Directory() = default;

Directory &Directory::Mkdir(const std::string &path, const std::string &title)
{
    if (!file_.IsOpen())
        throw std::logic_error("norooto::Directory::Mkdir: file is closed");
    const auto parts = SplitPath(path);
    if (parts.empty())
        throw std::invalid_argument("norooto::Directory::Mkdir: empty path");

    Directory *dir = this;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        auto it = std::find_if(dir->subdirs_.begin(), dir->subdirs_.end(),
                               [&](const auto &d) { return d->name_ == parts[i]; });
        if (it != dir->subdirs_.end()) {
            dir = it->get();
            continue;
        }
        if (dir->HasObject(parts[i]))
            throw std::invalid_argument("norooto::Directory::Mkdir: directory '" + dir->name_ +
                                        "' already has an object named '" + parts[i] + "'");
        const bool last = i + 1 == parts.size();
        auto sub = std::unique_ptr<Directory>(
            new Directory(file_, dir, parts[i], last && !title.empty() ? title : parts[i]));
        file_.CreateDirectoryRecord(*sub);
        dir->subdirs_.push_back(std::move(sub));
        dir = dir->subdirs_.back().get();
    }
    return *dir;
}

void Directory::Write(const Object &object)
{
    if (!file_.IsOpen())
        throw std::logic_error("norooto::Directory::Write: file is closed");
    WriteObject(object);
}

bool Directory::HasSubdirectory(const std::string &name) const
{
    return std::any_of(subdirs_.begin(), subdirs_.end(), [&](const auto &d) { return d->name_ == name; });
}

bool Directory::HasObject(const std::string &name) const
{
    return std::any_of(cycles_.begin(), cycles_.end(), [&](const auto &c) { return c.first == name; }) ||
           std::any_of(trees_.begin(), trees_.end(), [&](const auto &t) { return t->GetName() == name; });
}

void Directory::WriteObject(const Object &object)
{
    if (HasSubdirectory(object.GetName()))
        throw std::invalid_argument("norooto: directory '" + name_ + "' already has a subdirectory named '" +
                                    object.GetName() + "'");
    const std::string class_name = object.ClassName();
    file_.Register(class_name);

    File::Key key;
    key.class_name = class_name;
    key.name = object.GetName();
    key.title = object.GetTitle();
    key.seek_pdir = seek_dir_;
    auto it = std::find_if(cycles_.begin(), cycles_.end(), [&](const auto &c) { return c.first == key.name; });
    std::int16_t cycle = 1;
    if (it != cycles_.end()) {
        if (it->second == INT16_MAX)
            throw std::length_error("norooto: too many cycles of '" + key.name + "'");
        cycle = static_cast<std::int16_t>(it->second + 1);
    }
    key.cycle = cycle;

    // References inside the object count from the start of its key.
    Buffer &payload = *file_.object_buffer_;
    payload.Reset(file_.NextKeyLength(key));
    detail::ObjectAccess::Stream(object, payload);
    for (const auto &name : payload.ClassesWritten())
        file_.Register(name);

    auto header = file_.AppendKey(key, payload, nullptr, true);
    const auto older = std::find_if(keys_.begin(), keys_.end(), [&](const auto &k) { return k.first == key.name; });
    keys_.emplace(older, key.name, std::move(header));
    if (it == cycles_.end())
        cycles_.emplace_back(key.name, cycle);
    else
        it->second = cycle;
}

void Directory::CheckTreeName(const std::string &name) const
{
    if (!file_.IsOpen())
        throw std::logic_error("norooto::Directory::MakeTree: file is closed");
    if (HasSubdirectory(name))
        throw std::invalid_argument("norooto: directory '" + name_ + "' already has a subdirectory named '" + name + "'");
    for (const auto &tree : trees_) {
        if (tree->GetName() == name)
            throw std::invalid_argument("norooto: directory '" + name_ + "' already has a tree named '" + name + "'");
    }
}

TTree &Directory::MakeTree(const std::string &name, const std::string &title)
{
    CheckTreeName(name);
    trees_.push_back(std::unique_ptr<TTree>(new TTree(*this, name, title)));
    return *trees_.back();
}

TNtuple &Directory::MakeNtuple(const std::string &name, const std::string &title, const std::string &varlist)
{
    CheckTreeName(name);
    auto ntuple = std::unique_ptr<TNtuple>(new TNtuple(*this, name, title, varlist));
    TNtuple &result = *ntuple;
    trees_.push_back(std::move(ntuple));
    return result;
}

// ########################################################################

File::File(const std::string &path, FileOptions options)
    : path_(path), options_(std::move(options)), uuid_(MakeUUID()),
      object_buffer_(std::make_unique<Buffer>())
{
    detail::CheckCompression(options_.compression);
    stream_.open(path_, std::ios::in | std::ios::out | std::ios::trunc | std::ios::binary);
    if (!stream_)
        throw std::runtime_error("norooto::File: cannot create '" + path_ + "'");
    open_ = true;

    // The header is written last, by Close(); reserve its space.
    const std::vector<std::uint8_t> zeros(kBegin, 0);
    WriteAt(0, zeros.data(), zeros.size());
    end_ = kBegin;

    root_ = std::unique_ptr<Directory>(new Directory(*this, nullptr, path_, options_.title));
    root_->uuid_ = uuid_;
    CreateDirectoryRecord(*root_);
}

File::~File()
{
    try {
        Close();
    } catch (...) {
        // Destructors must not throw; call Close() to see errors.
    }
}

void File::Write(const Object &object) { root_->Write(object); }

bool File::Big(std::int64_t position) const { return options_.force_64bit || position >= kStartBigFile; }

void File::Register(const std::string &class_name)
{
    if (FindRecord(class_name) == nullptr)
        throw std::invalid_argument("norooto: no StreamerInfo for class '" + class_name + "'");
    classes_.insert(class_name);
}

void File::WriteAt(std::int64_t position, const std::uint8_t *data, std::size_t size)
{
    stream_.seekp(static_cast<std::streamoff>(position));
    stream_.write(reinterpret_cast<const char *>(data), static_cast<std::streamsize>(size));
    if (!stream_)
        throw std::runtime_error("norooto::File: write to '" + path_ + "' failed");
}

std::vector<std::uint8_t> File::MakeKeyHeader(const Key &key, std::int64_t seek_key, std::int32_t objlen,
                                              std::int32_t nbytes_payload, const Buffer *extra_header) const
{
    const bool big = key.big || Big(seek_key) || Big(key.seek_pdir);
    const auto title = std::string_view(key.title).substr(0, kMaxKeyTitle);
    const std::size_t keylen = 18 + (big ? 16 : 8) + StringSize(key.class_name) + StringSize(key.name) +
                               StringSize(title) + (extra_header != nullptr ? extra_header->Size() : 0);
    if (keylen > static_cast<std::size_t>(INT16_MAX)) // fKeylen is 16-bit
        throw std::length_error("norooto: the name '" + key.name.substr(0, 40) + "...' is too long for a ROOT key");
    Buffer b;
    b.WriteI32(static_cast<std::int32_t>(keylen) + nbytes_payload); // fNbytes
    b.WriteI16(big ? 1004 : 4);                                     // TKey version
    b.WriteI32(objlen);                                             // fObjlen
    b.WriteU32(Datime());                                           // fDatime
    b.WriteI16(static_cast<std::int16_t>(keylen));                  // fKeylen
    b.WriteI16(key.cycle);                                          // fCycle
    if (big) {
        b.WriteI64(seek_key);
        b.WriteI64(key.seek_pdir);
    } else {
        b.WriteI32(static_cast<std::int32_t>(seek_key));
        b.WriteI32(static_cast<std::int32_t>(key.seek_pdir));
    }
    b.WriteString(key.class_name);
    b.WriteString(key.name);
    b.WriteString(title);
    if (extra_header != nullptr)
        b.WriteBytes(extra_header->Data().data(), extra_header->Size());
    return b.Data();
}

std::size_t File::NextKeyLength(const Key &key) const { return MakeKeyHeader(key, end_, 0, 0).size(); }

std::vector<std::uint8_t> File::AppendKey(const Key &key, const Buffer &payload, std::int64_t *seek_key, bool compress,
                                          const Buffer *extra_header)
{
    // TKey sizes are 32-bit; ROOT itself cannot write a larger object in one key.
    if (payload.Size() > static_cast<std::size_t>(INT32_MAX) - 1024)
        throw std::length_error("norooto: object '" + key.name + "' is too large for a ROOT key");
    std::vector<std::uint8_t> compressed;
    if (compress)
        compressed = detail::CompressObject(payload.Data().data(), payload.Size(), options_.compression,
                                              options_.compression_threads);
    const std::uint8_t *data = compressed.empty() ? payload.Data().data() : compressed.data();
    const std::size_t stored = compressed.empty() ? payload.Size() : compressed.size();

    const std::int64_t position = end_;
    auto header = MakeKeyHeader(key, position, static_cast<std::int32_t>(payload.Size()),
                                static_cast<std::int32_t>(stored), extra_header);
    WriteAt(position, header.data(), header.size());
    WriteAt(position + static_cast<std::int64_t>(header.size()), data, stored);
    end_ = position + static_cast<std::int64_t>(header.size() + stored);
    if (seek_key != nullptr)
        *seek_key = position;
    return header;
}

void File::CreateDirectoryRecord(Directory &dir)
{
    dir.created_ = Datime();
    Key key;
    Buffer payload;
    if (dir.parent_ == nullptr) {
        // The file's own key: TNamed name and title, then the directory record.
        key.class_name = "TFile";
        payload.WriteString(dir.name_);
        payload.WriteString(dir.title_);
        key.seek_pdir = 0;
    } else {
        key.class_name = "TDirectory";
        key.seek_pdir = dir.parent_->seek_dir_;
    }
    key.name = dir.name_;
    key.title = dir.title_;
    const std::size_t names = payload.Size();
    const std::vector<std::uint8_t> placeholder(kDirectoryRecordSize, 0);
    payload.WriteBytes(placeholder.data(), placeholder.size());

    std::int64_t seek = 0;
    auto header = AppendKey(key, payload, &seek);
    dir.seek_dir_ = seek;
    dir.nbytes_name_ = static_cast<std::int32_t>(header.size() + names);
    WriteDirectoryRecord(dir, 0, 0, dir.created_);
    if (dir.parent_ != nullptr)
        dir.parent_->keys_.emplace_back(dir.name_, std::move(header));
}

void File::WriteDirectoryRecord(const Directory &dir, std::int64_t seek_keys, std::int32_t nbytes_keys,
                                std::uint32_t modified)
{
    const std::int64_t seek_parent = dir.parent_ == nullptr ? 0 : dir.parent_->seek_dir_;
    const bool big = Big(dir.seek_dir_) || Big(seek_parent) || Big(seek_keys);
    Buffer b;
    b.WriteI16(big ? 1005 : 5); // TDirectory version
    b.WriteU32(dir.created_);   // fDatimeC
    b.WriteU32(modified);       // fDatimeM
    b.WriteI32(nbytes_keys);
    b.WriteI32(dir.nbytes_name_);
    if (big) {
        b.WriteI64(dir.seek_dir_);
        b.WriteI64(seek_parent);
        b.WriteI64(seek_keys);
    } else {
        b.WriteI32(static_cast<std::int32_t>(dir.seek_dir_));
        b.WriteI32(static_cast<std::int32_t>(seek_parent));
        b.WriteI32(static_cast<std::int32_t>(seek_keys));
    }
    b.WriteU16(1); // TUUID version
    b.WriteBytes(dir.uuid_.data(), dir.uuid_.size());
    while (b.Size() < kDirectoryRecordSize)
        b.WriteU8(0); // room to grow into the 64-bit format
    WriteAt(dir.seek_dir_ + dir.nbytes_name_, b.Data().data(), b.Size());
}

void File::WriteTrees(Directory &dir)
{
    for (auto &tree : dir.trees_) {
        if (tree->Unsaved())
            tree->WriteTree();
    }
    for (auto &sub : dir.subdirs_)
        WriteTrees(*sub);
}

void File::CloseDirectory(Directory &dir)
{
    for (auto &sub : dir.subdirs_)
        CloseDirectory(*sub);

    Buffer payload;
    payload.WriteI32(static_cast<std::int32_t>(dir.keys_.size()));
    for (const auto &key : dir.keys_)
        payload.WriteBytes(key.second.data(), key.second.size());

    Key key;
    key.class_name = dir.parent_ == nullptr ? "TFile" : "TDirectory";
    key.name = dir.name_;
    key.title = dir.title_;
    key.seek_pdir = dir.seek_dir_;
    std::int64_t seek_keys = 0;
    const auto header = AppendKey(key, payload, &seek_keys);
    WriteDirectoryRecord(dir, seek_keys, static_cast<std::int32_t>(header.size() + payload.Size()), Datime());
}

void File::WriteStreamerInfo()
{
    // Every registered class and everything it depends on, each once, parents first.
    std::vector<const detail::StreamerRecord *> records;
    std::set<std::string> seen;
    std::function<void(const std::string &)> visit = [&](const std::string &name) {
        if (!seen.insert(name).second)
            return;
        const auto *record = FindRecord(name);
        if (record == nullptr)
            throw std::logic_error("norooto: missing StreamerInfo dependency '" + name + "'");
        records.push_back(record);
        for (const char *dep : record->depends)
            visit(dep);
    };
    for (const auto &name : classes_)
        visit(name);

    Buffer payload;
    const auto start = payload.StartObject(5); // TList
    payload.WriteI16(1);                       // TObject version
    payload.WriteU32(0);                       // fUniqueID
    payload.WriteU32(0);                       // fBits
    payload.WriteString("");                   // fName
    payload.WriteI32(static_cast<std::int32_t>(records.size()));
    for (const auto *record : records) {
        payload.WriteBytes(record->data, record->size);
        payload.WriteU8(0); // empty option string
    }
    payload.EndObject(start);

    Key key;
    key.class_name = "TList";
    key.name = "StreamerInfo";
    key.title = "Doubly linked list";
    key.seek_pdir = root_->seek_dir_;
    const auto header = AppendKey(key, payload, &seek_info_, true);
    nbytes_info_ = KeyNbytes(header);
}

void File::WriteFreeSegments()
{
    // One free segment: everything from the end of the file onwards.
    Key key;
    key.class_name = "TFile";
    key.name = root_->name_;
    key.title = root_->title_;
    key.seek_pdir = root_->seek_dir_;

    const std::int64_t position = end_;
    const bool big = Big(position);
    const std::size_t payload_size = big ? 18 : 10;
    const auto keylen = MakeKeyHeader(key, position, 0, 0).size();
    const std::int64_t first = position + static_cast<std::int64_t>(keylen + payload_size);
    std::int64_t last = kStartBigFile;
    while (last <= first)
        last *= 2;

    Buffer payload;
    if (big) {
        payload.WriteI16(1001);
        payload.WriteI64(first);
        payload.WriteI64(last);
    } else {
        payload.WriteI16(1);
        payload.WriteI32(static_cast<std::int32_t>(first));
        payload.WriteI32(static_cast<std::int32_t>(last));
    }
    const auto header = AppendKey(key, payload, &seek_free_);
    nbytes_free_ = static_cast<std::int32_t>(header.size() + payload.Size());
}

void File::WriteHeader()
{
    const bool big = Big(end_) || Big(seek_info_) || Big(seek_free_);
    Buffer b;
    b.WriteBytes("root", 4);
    b.WriteI32(big ? kFileVersion + 1000000 : kFileVersion);
    b.WriteI32(static_cast<std::int32_t>(kBegin));
    if (big) {
        b.WriteI64(end_);
        b.WriteI64(seek_free_);
    } else {
        b.WriteI32(static_cast<std::int32_t>(end_));
        b.WriteI32(static_cast<std::int32_t>(seek_free_));
    }
    b.WriteI32(nbytes_free_);
    b.WriteI32(1); // nfree
    b.WriteI32(root_->nbytes_name_);
    b.WriteU8(big ? 8 : 4); // fUnits
    b.WriteI32(options_.compression.Settings()); // fCompress
    if (big)
        b.WriteI64(seek_info_);
    else
        b.WriteI32(static_cast<std::int32_t>(seek_info_));
    b.WriteI32(nbytes_info_);
    b.WriteU16(1); // TUUID version
    b.WriteBytes(uuid_.data(), uuid_.size());
    WriteAt(0, b.Data().data(), b.Size());
}

void File::Close()
{
    if (!open_)
        return;
    open_ = false; // also on failure: the file cannot be continued
    *object_buffer_ = Buffer(); // frees its memory; the trees still need a buffer
    WriteTrees(*root_);
    CloseDirectory(*root_);
    WriteStreamerInfo();
    WriteFreeSegments();
    WriteHeader();
    stream_.flush();
    stream_.close();
    if (stream_.fail())
        throw std::runtime_error("norooto::File: closing '" + path_ + "' failed");
}

} // namespace norooto
