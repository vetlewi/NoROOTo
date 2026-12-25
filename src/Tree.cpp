#include "norooto/Tree.h"

#include "Buffer.h"
#include "norooto/File.h"

#include "Streamers.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <utility>

namespace norooto {

namespace detail {

namespace {

// TObject bits ROOT leaves set on the objects of a tree it writes.
constexpr std::uint32_t kTreeBits = 0x00000008;   // kMustCleanup
constexpr std::uint32_t kBranchBits = 0x00400000; // set on every TBranch
constexpr std::uint32_t kBranchElementBits = 0x00500000; // the same for TBranchElement
constexpr std::uint32_t kLeafBits = 0x00000000;
constexpr std::uint32_t kBranchListBits = 0x00004000; // the tree's fBranches owns them (kIsOwner)

constexpr std::int16_t kBasketVersion = 3;
// fEntryOffsetLen of a new branch with entries of varying size.
constexpr std::int32_t kDefaultEntryOffsetLen = 1000;
// fBasketBytes, fBasketEntry and fBasketSeek have at least this many slots.
constexpr std::int32_t kMinMaxBaskets = 10;

struct LeafType {
    char code;
    const char *class_name;
    std::int32_t size;
    bool is_unsigned;
    bool is_integer;
};

constexpr LeafType kLeafTypes[] = {
    {'B', "TLeafB", 1, false, true}, {'b', "TLeafB", 1, true, true},   {'S', "TLeafS", 2, false, true},
    {'s', "TLeafS", 2, true, true},  {'I', "TLeafI", 4, false, true},  {'i', "TLeafI", 4, true, true},
    {'L', "TLeafL", 8, false, true}, {'l', "TLeafL", 8, true, true},   {'F', "TLeafF", 4, false, false},
    {'D', "TLeafD", 8, false, false}, {'O', "TLeafO", 1, false, false}, {'C', "TLeafC", 1, false, false},
};

const LeafType &FindLeafType(char code, const std::string &leaflist)
{
    for (const auto &type : kLeafTypes) {
        if (type.code == code)
            return type;
    }
    throw std::invalid_argument("norooto::TTree: leaf type '" + std::string(1, code) + "' in '" + leaflist +
                                "' is not supported (use one of B b S s I i L l F D O C)");
}

// A std::vector ROOT can store in a branch. The checksum is that of its class in ROOT
// (TClass::GetCheckSum()); test/src/GoldenTree.h checks them all.
struct VectorType {
    char code; // of its elements; 'C' for std::string
    const char *class_name;
    std::uint32_t checksum;
};

constexpr VectorType kVectorTypes[] = {
    {'B', "vector<char>", 0x4065850f},      {'b', "vector<unsigned char>", 0x1bfcca54},
    {'S', "vector<short>", 0x97ee467b},     {'s', "vector<unsigned short>", 0xce3a412c},
    {'I', "vector<int>", 0x93abf0e6},       {'i', "vector<unsigned int>", 0x9c6ac019},
    {'L', "vector<Long64_t>", 0x2e005e22},  {'l', "vector<ULong64_t>", 0x5bc32fa7},
    {'F', "vector<float>", 0x63586d77},     {'D', "vector<double>", 0xd9d8a908},
    {'O', "vector<bool>", 0xbc0ddde5},      {'C', "vector<string>", 0x797b46c0},
};

const VectorType &FindVectorType(char code)
{
    for (const auto &type : kVectorTypes) {
        if (type.code == code)
            return type;
    }
    throw std::logic_error("norooto::TTree: no vector type for leaf type '" + std::string(1, code) + "'");
}

// ROOT's version of a vector branch, and of the vector class in it.
constexpr std::int16_t kBranchElementVersion = 10;
constexpr std::int16_t kVectorVersion = 6;

// One leaf of a ROOT leaf list: "name[count][2][3]/T".
struct LeafSpec {
    std::string name;
    std::string title; // the leaf list without the type
    char code = 'F';   // ROOT's default when no type is given
    std::string count; // name of the leaf giving the first dimension, if variable
    std::int32_t fixed_len = 1;
};

bool IsIdentifier(const std::string &s)
{
    if (s.empty() || std::isdigit(static_cast<unsigned char>(s[0])))
        return false;
    return std::all_of(s.begin(), s.end(), [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; });
}

LeafSpec ParseLeafList(const std::string &leaflist)
{
    const auto bad = [&](const std::string &why) {
        return std::invalid_argument("norooto::TTree: leaf list '" + leaflist + "': " + why);
    };
    if (leaflist.find(':') != std::string::npos)
        throw bad("branches of several leaves are not supported");

    LeafSpec spec;
    const auto slash = leaflist.rfind('/');
    spec.title = leaflist.substr(0, slash);
    if (slash != std::string::npos) {
        if (leaflist.size() != slash + 2)
            throw bad("the type must be one letter after '/'");
        spec.code = leaflist[slash + 1];
    }

    const auto bracket = spec.title.find('[');
    spec.name = spec.title.substr(0, bracket);
    if (spec.name.empty())
        throw bad("no leaf name");
    if (spec.name.find_first_of("]/ ") != std::string::npos)
        throw bad("invalid leaf name");

    std::size_t pos = bracket;
    std::int64_t len = 1;
    bool first = true;
    while (pos != std::string::npos && pos < spec.title.size()) {
        if (spec.title[pos] != '[')
            throw bad("expected '['");
        const auto close = spec.title.find(']', pos);
        if (close == std::string::npos)
            throw bad("missing ']'");
        const std::string dim = spec.title.substr(pos + 1, close - pos - 1);
        if (!dim.empty() && std::all_of(dim.begin(), dim.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)); })) {
            len *= std::stoll(dim);
            if (len <= 0 || len > std::numeric_limits<std::int32_t>::max())
                throw bad("invalid dimension '" + dim + "'");
        } else if (first && IsIdentifier(dim)) {
            spec.count = dim;
        } else {
            throw bad(first ? "dimension '" + dim + "' is neither a number nor a leaf name"
                            : "only the first dimension may be variable");
        }
        first = false;
        pos = close + 1;
    }
    spec.fixed_len = static_cast<std::int32_t>(len);
    if (spec.code == 'C' && bracket != std::string::npos)
        throw bad("arrays of strings are not supported");
    return spec;
}

void StreamObjArray(Buffer &b, std::uint32_t bits, const std::vector<const Object *> &objects)
{
    const auto start = b.StartObject(3); // TObjArray
    StreamTObject(b, bits);
    b.WriteString(""); // fName
    b.WriteI32(static_cast<std::int32_t>(objects.size()));
    b.WriteI32(0); // fLowerBound
    for (const auto *object : objects)
        b.WriteObjectAny(object);
    b.EndObject(start);
}

// ROOT::TIOFeatures as ROOT writes it: version 0 and class checksum, then fIOBits.
void StreamIOFeatures(Buffer &b)
{
    b.WriteU32(Buffer::kByteCountMask | 7);
    b.WriteI16(0);
    b.WriteU32(0x1aa12f10);
    b.WriteU8(0);
}

bool HostIsLittleEndian()
{
    const std::uint16_t one = 1;
    std::uint8_t first;
    std::memcpy(&first, &one, 1);
    return first == 1;
}

const bool kLittleEndian = HostIsLittleEndian();

// Append n values of the given size, big-endian.
void AppendBigEndian(std::vector<std::uint8_t> &out, const void *data, std::size_t n, std::size_t size)
{
    const auto *src = static_cast<const std::uint8_t *>(data);
    const std::size_t start = out.size();
    out.resize(start + n * size);
    std::uint8_t *dst = out.data() + start;
    if (!kLittleEndian || size == 1) {
        std::memcpy(dst, src, n * size);
        return;
    }
    for (std::size_t i = 0; i < n; ++i, src += size, dst += size) {
        for (std::size_t k = 0; k < size; ++k)
            dst[k] = src[size - 1 - k];
    }
}

// Append a string with ROOT's length prefix.
void AppendString(std::vector<std::uint8_t> &out, const char *s, std::size_t n)
{
    if (n < 255) {
        out.push_back(static_cast<std::uint8_t>(n));
    } else {
        out.push_back(255);
        const auto u = static_cast<std::uint32_t>(n);
        AppendBigEndian(out, &u, 1, 4);
    }
    out.insert(out.end(), s, s + n);
}

} // namespace

// ########################################################################

//! One leaf (TLeafB, TLeafI, ...): reads its variable at Fill() and serializes it.
/*! Or a whole std::vector (TLeafElement), if made with a VectorType. */
class TreeLeaf final : public Object {
public:
    TreeLeaf(const LeafSpec &spec, const LeafType &type, const void *address, TreeLeaf *count, bool std_string)
        : spec_(spec), type_(type), address_(address), count_(count), std_string_(std_string), len_(spec.fixed_len)
    {
    }

    //! A std::vector; view is null for vector<bool> and vector<string>.
    TreeLeaf(const std::string &name, const LeafType &type, const void *address, const VectorType &vector,
             VectorViewer view)
        : type_(type), address_(address), count_(nullptr), std_string_(false), len_(1), vector_(&vector), view_(view)
    {
        spec_.name = name;
        spec_.title = name;
        spec_.code = type.code;
    }

    [[nodiscard]] std::string ClassName() const override
    {
        return vector_ != nullptr ? "TLeafElement" : type_.class_name;
    }
    [[nodiscard]] std::string GetName() const override { return spec_.name; }
    [[nodiscard]] std::string GetTitle() const override { return spec_.title; }

    [[nodiscard]] const LeafType &Type() const { return type_; }
    [[nodiscard]] const TreeLeaf *Count() const { return count_; }
    [[nodiscard]] const VectorType *Vector() const { return vector_; } //!< Null unless a std::vector.
    [[nodiscard]] bool VariableSize() const { return vector_ != nullptr || count_ != nullptr || type_.code == 'C'; }
    [[nodiscard]] std::int32_t FixedSize() const { return spec_.fixed_len * type_.size; }

    //! Can this leaf give the size of another one?
    [[nodiscard]] bool CanCount() const { return vector_ == nullptr && type_.is_integer && count_ == nullptr && spec_.fixed_len == 1; }

    //! Mark as giving the size of another leaf; ROOT then records its maximum.
    void SetRange() { is_range_ = true; }

    //! The current value of an integer leaf.
    [[nodiscard]] std::int64_t Value() const
    {
        switch (type_.code) {
        case 'B': return Read<std::int8_t>();
        case 'b': return Read<std::uint8_t>();
        case 'S': return Read<std::int16_t>();
        case 's': return Read<std::uint16_t>();
        case 'I': return Read<std::int32_t>();
        case 'i': return Read<std::uint32_t>();
        case 'L': return Read<std::int64_t>();
        case 'l': return static_cast<std::int64_t>(std::min<std::uint64_t>(Read<std::uint64_t>(), INT64_MAX));
        default: throw std::logic_error("norooto::TTree: leaf '" + spec_.name + "' is not an integer");
        }
    }

    //! Number of elements to write now, checking the count leaf or the size of the vector.
    [[nodiscard]] std::size_t Elements() const
    {
        if (vector_ != nullptr)
            return VectorElements();
        if (count_ == nullptr)
            return static_cast<std::size_t>(spec_.fixed_len);
        const std::int64_t n = count_->Value();
        if (n < 0)
            throw std::out_of_range("norooto::TTree::Fill: leaf '" + spec_.name + "' has negative size " +
                                    std::to_string(n) + " (from '" + count_->GetName() + "')");
        return static_cast<std::size_t>(n) * static_cast<std::size_t>(spec_.fixed_len);
    }

    //! Append the current value to a basket.
    void Fill(std::vector<std::uint8_t> &out)
    {
        if (vector_ != nullptr) {
            FillVector(out);
            return;
        }
        if (type_.code == 'C') {
            FillString(out);
            return;
        }
        AppendBigEndian(out, address_, Elements(), static_cast<std::size_t>(type_.size));
        if (is_range_)
            maximum_ = std::max(maximum_, Value());
    }

    void Stream(Buffer &b) const override
    {
        const auto start = b.StartObject(1); // TLeafX
        const auto leaf = b.StartObject(2);  // TLeaf
        StreamTNamed(b, spec_.name, spec_.title, kLeafBits);
        b.WriteI32(len_);
        b.WriteI32(vector_ != nullptr ? 0 : type_.size); // fLenType
        b.WriteI32(0);          // fOffset
        b.WriteBool(is_range_);
        b.WriteBool(vector_ == nullptr && type_.is_unsigned);
        b.WriteObjectAny(count_); // fLeafCount: a reference, as the count leaf was written before
        b.EndObject(leaf);
        if (vector_ != nullptr) {
            b.WriteI32(-1); // fID
            b.WriteI32(-1); // fType
            b.EndObject(start);
            return;
        }
        // fMinimum and fMaximum, in the leaf's own type. ROOT tracks only the maximum,
        // of count leaves (their largest value) and of strings (longest length + 1).
        switch (type_.code) {
        case 'B':
        case 'b':
        case 'O':
            b.WriteI8(0);
            b.WriteI8(static_cast<std::int8_t>(maximum_));
            break;
        case 'S':
        case 's':
            b.WriteI16(0);
            b.WriteI16(static_cast<std::int16_t>(maximum_));
            break;
        case 'I':
        case 'i':
        case 'C':
            b.WriteI32(0);
            b.WriteI32(static_cast<std::int32_t>(maximum_));
            break;
        case 'L':
        case 'l':
            b.WriteI64(0);
            b.WriteI64(maximum_);
            break;
        case 'F':
            b.WriteF32(0.f);
            b.WriteF32(0.f);
            break;
        case 'D':
            b.WriteF64(0.);
            b.WriteF64(0.);
            break;
        default: throw std::logic_error("norooto::TTree: unknown leaf type");
        }
        b.EndObject(start);
    }

private:
    template <typename T>
    [[nodiscard]] T Read() const
    {
        T v;
        std::memcpy(&v, address_, sizeof(T));
        return v;
    }

    void FillString(std::vector<std::uint8_t> &out)
    {
        const char *s;
        std::size_t n;
        if (std_string_) {
            const auto *str = static_cast<const std::string *>(address_);
            s = str->data();
            n = str->size();
        } else {
            s = static_cast<const char *>(address_);
            n = std::strlen(s);
        }
        if (n >= static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max()))
            throw std::length_error("norooto::TTree::Fill: string in '" + spec_.name + "' is too long");
        const auto len = static_cast<std::int32_t>(n);
        // As TLeafC::FillBasket: the longest string, plus one, is kept in fLen and fMaximum.
        if (len >= maximum_)
            maximum_ = len + 1;
        if (len >= len_)
            len_ = len + 1;
        AppendString(out, s, n);
    }

    [[nodiscard]] std::size_t VectorElements() const
    {
        std::size_t n = 0;
        std::size_t size = 0;
        if (type_.code == 'C') {
            const auto &strings = *static_cast<const std::vector<std::string> *>(address_);
            n = strings.size();
            for (const auto &s : strings)
                size += s.size() + 5;
        } else {
            n = view_ != nullptr ? view_(address_).size : static_cast<const std::vector<bool> *>(address_)->size();
            size = n * static_cast<std::size_t>(type_.size);
        }
        if (size >= Buffer::kByteCountMask - 16)
            throw std::length_error("norooto::TTree::Fill: vector in '" + spec_.name + "' is larger than 1 GB");
        return n;
    }

    // As ROOT writes a vector: byte count, version of the branch, number of elements, the elements.
    void FillVector(std::vector<std::uint8_t> &out) const
    {
        const auto n = static_cast<std::uint32_t>(VectorElements());
        const std::size_t start = out.size();
        out.resize(start + 4);
        AppendBigEndian(out, &kBranchElementVersion, 1, 2);
        AppendBigEndian(out, &n, 1, 4);
        if (type_.code == 'C') {
            for (const auto &s : *static_cast<const std::vector<std::string> *>(address_))
                AppendString(out, s.data(), s.size());
        } else if (type_.code == 'O') {
            for (const bool v : *static_cast<const std::vector<bool> *>(address_))
                out.push_back(v ? 1 : 0);
        } else if (n > 0) {
            AppendBigEndian(out, view_(address_).data, n, static_cast<std::size_t>(type_.size));
        }
        const auto count = static_cast<std::uint32_t>(out.size() - start - 4) | Buffer::kByteCountMask;
        for (std::size_t i = 0; i < 4; ++i)
            out[start + i] = static_cast<std::uint8_t>(count >> (24 - 8 * i));
    }

    LeafSpec spec_;
    const LeafType &type_;
    const void *address_;
    TreeLeaf *count_;
    bool std_string_;
    bool is_range_ = false;
    std::int32_t len_;
    std::int64_t maximum_ = 0;
    const VectorType *vector_ = nullptr;
    VectorViewer view_ = nullptr;
};

// ########################################################################

//! One branch (TBranch, or TBranchElement for a std::vector) with one leaf, its basket being filled and the baskets written.
class TreeBranch final : public Object {
public:
    TreeBranch(std::string name, std::string title, std::unique_ptr<TreeLeaf> leaf, std::int32_t basket_size,
               std::int32_t compress, std::int32_t keylen)
        : name_(std::move(name)), title_(std::move(title)), leaf_(std::move(leaf)), basket_size_(basket_size),
          compress_(compress), keylen_(keylen),
          entry_offset_len_(leaf_->VariableSize() ? kDefaultEntryOffsetLen : 0), basket_entry_{0}
    {
        nevbufsize_ = NewBasketNevBufSize();
    }

    [[nodiscard]] std::string ClassName() const override
    {
        return leaf_->Vector() != nullptr ? "TBranchElement" : "TBranch";
    }
    [[nodiscard]] std::string GetName() const override { return name_; }
    [[nodiscard]] std::string GetTitle() const override { return title_; }

    [[nodiscard]] TreeLeaf &Leaf() { return *leaf_; }
    [[nodiscard]] const TreeLeaf &Leaf() const { return *leaf_; }

    //! Append the current value as a new entry of the open basket.
    void Fill()
    {
        if (entry_offset_len_ > 0) {
            // As TBasket::Update: double the entry offsets when full, and in the first ten
            // baskets let the branch's offset length follow.
            if (static_cast<std::int32_t>(offsets_.size()) + 1 >= nevbufsize_) {
                nevbufsize_ = std::max<std::int32_t>(10, 2 * nevbufsize_);
                if (basket_bytes_.size() < 10)
                    entry_offset_len_ = nevbufsize_;
            }
            offsets_.push_back(static_cast<std::int32_t>(keylen_ + data_.size()));
        }
        const std::size_t before = data_.size();
        leaf_->Fill(data_);
        last_entry_ = data_.size() - before;
        ++entries_;
        if (static_cast<std::size_t>(keylen_) + data_.size() > static_cast<std::size_t>(INT32_MAX) - 1024)
            throw std::length_error("norooto::TTree::Fill: basket of '" + name_ + "' exceeds 2 GB");
    }

    //! Should the open basket be written before the next entry? As TBranch::FillImpl: expect the
    //! next entry as large as the last, and count the entry offsets twice.
    [[nodiscard]] bool BasketFull() const
    {
        std::size_t size = static_cast<std::size_t>(keylen_) + data_.size() + last_entry_;
        if (entry_offset_len_ > 0)
            size += 2 * 4 * offsets_.size();
        return size >= static_cast<std::size_t>(basket_size_);
    }

    [[nodiscard]] std::int32_t BasketEntries() const { return static_cast<std::int32_t>(entries_ - basket_entry_.back()); }

    //! The TBasket fields that follow the key header.
    [[nodiscard]] Buffer BasketHeader() const
    {
        Buffer b;
        b.WriteI16(kBasketVersion);
        b.WriteI32(basket_size_);                                  // fBufferSize
        b.WriteI32(nevbufsize_);                                   // fNevBufSize
        b.WriteI32(BasketEntries());                               // fNevBuf
        b.WriteI32(static_cast<std::int32_t>(keylen_ + data_.size())); // fLast
        b.WriteU8(0);                                              // flag
        return b;
    }

    //! The basket's contents: the entries, then (for entries of varying size) where each starts.
    [[nodiscard]] Buffer BasketPayload() const
    {
        Buffer b;
        b.Reserve(data_.size() + 4 * (offsets_.size() + 2));
        b.WriteBytes(data_.data(), data_.size());
        if (entry_offset_len_ > 0) {
            b.WriteI32(static_cast<std::int32_t>(offsets_.size() + 1));
            b.WriteArray(offsets_.data(), offsets_.size());
            b.WriteI32(0);
        }
        return b;
    }

    //! Record a basket written at seek, of nbytes on disk and objlen uncompressed, and open a new one.
    void BasketWritten(std::int64_t seek, std::int32_t nbytes, std::int32_t objlen)
    {
        basket_bytes_.push_back(nbytes);
        basket_seek_.push_back(seek);
        basket_entry_.push_back(entries_);
        tot_bytes_ += keylen_ + objlen;
        zip_bytes_ += nbytes;

        // As TBranch::WriteBasketImpl: size the entry offsets after the last basket.
        const std::int32_t nevbuf = static_cast<std::int32_t>(offsets_.size());
        if (entry_offset_len_ > 10 && 4 * nevbuf < entry_offset_len_)
            entry_offset_len_ = nevbuf < 3 ? 10 : 4 * nevbuf;
        else if (entry_offset_len_ > 0 && nevbuf > entry_offset_len_)
            entry_offset_len_ = 2 * nevbuf;

        data_.clear();
        offsets_.clear();
        last_entry_ = 0;
        nevbufsize_ = NewBasketNevBufSize();
    }

    [[nodiscard]] std::int32_t Keylen() const { return keylen_; }
    [[nodiscard]] std::int32_t WriteBasket() const { return static_cast<std::int32_t>(basket_bytes_.size()); }
    [[nodiscard]] std::int64_t TotBytes() const { return tot_bytes_; }
    [[nodiscard]] std::int64_t ZipBytes() const { return zip_bytes_; }

    void Stream(Buffer &b) const override
    {
        const auto *vector = leaf_->Vector();
        if (vector == nullptr) {
            StreamBranch(b);
            return;
        }
        const auto start = b.StartObject(kBranchElementVersion);
        StreamBranch(b);
        b.WriteString(vector->class_name);
        b.WriteString("");              // fParentName
        b.WriteString("");              // fClonesName
        b.WriteU32(vector->checksum);   // fCheckSum
        b.WriteI16(kVectorVersion);     // fClassVersion
        b.WriteI32(-1);                 // fID
        b.WriteI32(0);                  // fType
        b.WriteI32(-1);                 // fStreamerType
        b.WriteI32(0);                  // fMaximum
        b.WriteObjectAny(nullptr);      // fBranchCount
        b.WriteObjectAny(nullptr);      // fBranchCount2
        b.EndObject(start);
    }

private:
    //! The TBranch part of the object.
    void StreamBranch(Buffer &b) const
    {
        const bool element = leaf_->Vector() != nullptr;
        const auto write_basket = static_cast<std::int32_t>(basket_bytes_.size());
        // As TBranch::Streamer: the arrays are written with fWriteBasket + 1 slots, at least 10.
        const std::int32_t max_baskets = std::max(kMinMaxBaskets, write_basket + 1);

        const auto start = b.StartObject(13); // TBranch
        StreamTNamed(b, name_, title_, element ? kBranchElementBits : kBranchBits);
        const auto fill = b.StartObject(2); // TAttFill
        b.WriteI16(0);                      // fFillColor
        b.WriteI16(1001);                   // fFillStyle
        b.EndObject(fill);
        b.WriteI32(compress_);
        b.WriteI32(basket_size_);
        b.WriteI32(entry_offset_len_);
        b.WriteI32(write_basket);
        b.WriteI64(entries_); // fEntryNumber
        StreamIOFeatures(b);
        b.WriteI32(0); // fOffset
        b.WriteI32(max_baskets);
        b.WriteI32(element ? 99 : 0); // fSplitLevel, ROOT's default for objects
        b.WriteI64(entries_);
        b.WriteI64(0); // fFirstEntry
        b.WriteI64(tot_bytes_);
        b.WriteI64(zip_bytes_);
        StreamObjArray(b, 0, {});            // fBranches
        StreamObjArray(b, 0, {leaf_.get()}); // fLeaves
        // fBaskets: every basket is on disk, so only empty slots up to the next basket;
        // none if the branch never had a basket.
        const std::size_t slots = entries_ > 0 ? static_cast<std::size_t>(write_basket) + 1 : 0;
        StreamObjArray(b, 0, std::vector<const Object *>(slots, nullptr));

        b.WriteU8(1); // fBasketBytes[fMaxBaskets]
        for (std::int32_t i = 0; i < max_baskets; ++i)
            b.WriteI32(i < write_basket ? basket_bytes_[static_cast<std::size_t>(i)] : 0);
        b.WriteU8(1); // fBasketEntry[fMaxBaskets]
        for (std::int32_t i = 0; i < max_baskets; ++i)
            b.WriteI64(i <= write_basket ? basket_entry_[static_cast<std::size_t>(i)] : 0);
        b.WriteU8(1); // fBasketSeek[fMaxBaskets]
        for (std::int32_t i = 0; i < max_baskets; ++i)
            b.WriteI64(i < write_basket ? basket_seek_[static_cast<std::size_t>(i)] : 0);
        b.WriteString(""); // fFileName
        b.EndObject(start);
    }

    [[nodiscard]] std::int32_t NewBasketNevBufSize() const
    {
        return entry_offset_len_ > 0 ? entry_offset_len_ : leaf_->FixedSize();
    }

    std::string name_;
    std::string title_;
    std::unique_ptr<TreeLeaf> leaf_;
    std::int32_t basket_size_;
    std::int32_t compress_;
    std::int32_t keylen_; // of this branch's basket keys
    std::int32_t entry_offset_len_;

    // The open basket.
    std::vector<std::uint8_t> data_;
    std::vector<std::int32_t> offsets_;
    std::size_t last_entry_ = 0;
    std::int32_t nevbufsize_ = 0;

    // Baskets written.
    std::vector<std::int32_t> basket_bytes_;
    std::vector<std::int64_t> basket_entry_; // first entry of each basket, and of the next
    std::vector<std::int64_t> basket_seek_;
    std::int64_t entries_ = 0;
    std::int64_t tot_bytes_ = 0;
    std::int64_t zip_bytes_ = 0;
};

} // namespace detail

// ########################################################################

TTree::TTree(Directory &directory, std::string name, std::string title)
    : directory_(directory), name_(std::move(name)), title_(std::move(title))
{
    if (name_.empty())
        throw std::invalid_argument("norooto::TTree: empty name");
}

TTree::~TTree() = default;

void TTree::Branch(const std::string &name, const void *address, const std::string &leaflist, int basket_size)
{
    AddBranch(name, address, leaflist, basket_size, false, "");
}

void TTree::CheckBranch(const std::string &name, const std::string &leaf, const void *address, int basket_size) const
{
    if (!directory_.file_.IsOpen())
        throw std::logic_error("norooto::TTree::Branch: file is closed");
    if (entries_ > 0)
        throw std::logic_error("norooto::TTree::Branch: '" + name + "' added after the first Fill()");
    if (name.empty())
        throw std::invalid_argument("norooto::TTree::Branch: empty branch name");
    if (address == nullptr)
        throw std::invalid_argument("norooto::TTree::Branch: null address for '" + name + "'");
    if (basket_size <= 0)
        throw std::invalid_argument("norooto::TTree::Branch: invalid basket size for '" + name + "'");
    for (const auto &branch : branches_) {
        if (branch->GetName() == name)
            throw std::invalid_argument("norooto::TTree::Branch: tree '" + name_ + "' already has a branch '" + name + "'");
        if (branch->Leaf().GetName() == leaf)
            throw std::invalid_argument("norooto::TTree::Branch: tree '" + name_ + "' already has a leaf '" + leaf + "'");
    }
}

void TTree::AddBranch(const std::string &name, const void *address, const std::string &leaflist, int basket_size,
                      bool std_string, const std::string &title)
{
    const auto spec = detail::ParseLeafList(leaflist);
    const auto &type = detail::FindLeafType(spec.code, leaflist);
    CheckBranch(name, spec.name, address, basket_size);

    detail::TreeLeaf *count = nullptr;
    if (!spec.count.empty()) {
        for (auto &branch : branches_) {
            if (branch->Leaf().GetName() == spec.count)
                count = &branch->Leaf();
        }
        if (count == nullptr || !count->CanCount())
            throw std::invalid_argument("norooto::TTree::Branch: the size of '" + spec.name + "' must be an integer leaf '" +
                                        spec.count + "' added to the tree before it");
    }

    auto leaf = std::make_unique<detail::TreeLeaf>(spec, type, address, count, std_string);
    MakeBranch(name, title.empty() ? leaflist : title, std::move(leaf), basket_size);
    if (count != nullptr)
        count->SetRange();
}

void TTree::AddVectorBranch(const std::string &name, const void *address, char code, detail::VectorViewer view,
                            int basket_size)
{
    CheckBranch(name, name, address, basket_size);
    MakeBranch(name, name,
               std::make_unique<detail::TreeLeaf>(name, detail::FindLeafType(code, name), address,
                                                  detail::FindVectorType(code), view),
               basket_size);
}

void TTree::MakeBranch(const std::string &name, const std::string &title, std::unique_ptr<detail::TreeLeaf> leaf,
                       int basket_size)
{
    File &file = directory_.file_;
    // As ROOT, a basket must have room for its header and entry offsets.
    basket_size = std::max(basket_size, 100 + (leaf->VariableSize() ? detail::kDefaultEntryOffsetLen : 0));

    File::Key key;
    key.class_name = "TBasket";
    key.name = name;
    key.title = name_;
    key.big = true;
    const auto keylen = static_cast<std::int32_t>(file.NextKeyLength(key) + 19); // + TBasket fields

    branches_.push_back(std::make_unique<detail::TreeBranch>(name, title, std::move(leaf), basket_size,
                                                             file.options_.compression.Settings(), keylen));
    saved_ = false;
}

void TTree::Fill()
{
    if (!directory_.file_.IsOpen())
        throw std::logic_error("norooto::TTree::Fill: file is closed");
    // Check every size first, so that a bad one leaves the tree as it was.
    for (const auto &branch : branches_)
        (void)branch->Leaf().Elements();
    for (auto &branch : branches_)
        branch->Fill();
    ++entries_;
    saved_ = false;
    for (auto &branch : branches_) {
        if (branch->BasketFull())
            WriteBasket(*branch);
    }
}

void TTree::WriteBasket(detail::TreeBranch &branch)
{
    if (branch.BasketEntries() == 0)
        return;
    File &file = directory_.file_;
    const Buffer header = branch.BasketHeader();
    const Buffer payload = branch.BasketPayload();

    File::Key key;
    key.class_name = "TBasket";
    key.name = branch.GetName();
    key.title = name_;
    // As ROOT, the cycle is the number of the basket in its branch.
    key.cycle = static_cast<std::int16_t>(std::min<std::int32_t>(branch.WriteBasket(), INT16_MAX));
    key.seek_pdir = directory_.seek_dir_;
    key.big = true;
    std::int64_t seek = 0;
    const auto key_header = file.AppendKey(key, payload, &seek, true, &header);
    if (static_cast<std::int32_t>(key_header.size()) != branch.Keylen())
        throw std::logic_error("norooto::TTree: unexpected basket key length");
    const auto nbytes = static_cast<std::int32_t>((std::uint32_t(key_header[0]) << 24) | (std::uint32_t(key_header[1]) << 16) |
                                                  (std::uint32_t(key_header[2]) << 8) | std::uint32_t(key_header[3]));
    const auto objlen = static_cast<std::int32_t>(payload.Size());

    branch.BasketWritten(seek, nbytes, objlen);
    tot_bytes_ += branch.Keylen() + objlen;
    zip_bytes_ += nbytes;
}

void TTree::Write()
{
    if (!directory_.file_.IsOpen())
        throw std::logic_error("norooto::TTree::Write: file is closed");
    WriteTree();
}

void TTree::WriteTree()
{
    for (auto &branch : branches_)
        WriteBasket(*branch);
    directory_.WriteObject(*this);
    saved_ = true;
}

void TTree::StreamTree(Buffer &b) const
{
    const auto start = b.StartObject(20); // TTree
    detail::StreamTNamed(b, name_, title_, detail::kTreeBits);

    const auto line = b.StartObject(2); // TAttLine
    b.WriteI16(602);
    b.WriteI16(1);
    b.WriteI16(1);
    b.EndObject(line);
    const auto fill = b.StartObject(2); // TAttFill
    b.WriteI16(0);
    b.WriteI16(1001);
    b.EndObject(fill);
    const auto marker = b.StartObject(3); // TAttMarker
    b.WriteI16(1);
    b.WriteI16(1);
    b.WriteF32(1.f);
    b.EndObject(marker);

    b.WriteI64(entries_);
    b.WriteI64(tot_bytes_);
    b.WriteI64(zip_bytes_);
    b.WriteI64(0);    // fSavedBytes
    b.WriteI64(0);    // fFlushedBytes
    b.WriteF64(1.);   // fWeight
    b.WriteI32(0);    // fTimerInterval
    b.WriteI32(25);   // fScanField
    b.WriteI32(0);    // fUpdate
    b.WriteI32(detail::kDefaultEntryOffsetLen);
    b.WriteI32(0);                  // fNClusterRange
    b.WriteI64(1000000000000);      // fMaxEntries
    b.WriteI64(1000000000000);      // fMaxEntryLoop
    b.WriteI64(0);                  // fMaxVirtualSize
    b.WriteI64(-300000000);         // fAutoSave
    b.WriteI64(-30000000);          // fAutoFlush
    b.WriteI64(1000000);            // fEstimate
    b.WriteU8(0);                   // fClusterRangeEnd[fNClusterRange]
    b.WriteU8(0);                   // fClusterSize[fNClusterRange]
    detail::StreamIOFeatures(b);

    std::vector<const Object *> branches;
    std::vector<const Object *> leaves;
    for (const auto &branch : branches_) {
        branches.push_back(branch.get());
        leaves.push_back(&branch->Leaf());
    }
    detail::StreamObjArray(b, detail::kBranchListBits, branches);
    detail::StreamObjArray(b, 0, leaves); // references to the leaves just written

    b.WriteObjectAny(nullptr); // fAliases
    b.WriteI32(0);             // fIndexValues (TArrayD)
    b.WriteI32(0);             // fIndex (TArrayI)
    b.WriteObjectAny(nullptr); // fTreeIndex
    b.WriteObjectAny(nullptr); // fFriends
    b.WriteObjectAny(nullptr); // fUserInfo
    b.WriteObjectAny(nullptr); // fBranchRef
    b.EndObject(start);
}

// ########################################################################

TNtuple::TNtuple(Directory &directory, std::string name, std::string title, const std::string &varlist)
    : TTree(directory, std::move(name), std::move(title))
{
    std::vector<std::string> names;
    std::size_t start = 0;
    while (true) {
        const auto end = varlist.find(':', start);
        names.push_back(varlist.substr(start, end - start));
        if (names.back().empty())
            throw std::invalid_argument("norooto::TNtuple: empty column name in '" + varlist + "'");
        if (end == std::string::npos)
            break;
        start = end + 1;
    }
    values_.resize(names.size()); // never resized again: the branches point into it
    // As TNtuple, each branch is titled by its column name alone.
    for (std::size_t i = 0; i < names.size(); ++i)
        AddBranch(names[i], &values_[i], names[i] + "/F", kDefaultBasketSize, false, names[i]);
}

void TNtuple::Fill(const float *values)
{
    std::copy(values, values + values_.size(), values_.begin());
    TTree::Fill();
}

void TNtuple::Fill(std::initializer_list<float> values)
{
    if (values.size() != values_.size())
        throw std::invalid_argument("norooto::TNtuple::Fill: " + std::to_string(values.size()) + " values for " +
                                    std::to_string(values_.size()) + " columns");
    Fill(values.begin());
}

void TNtuple::Stream(Buffer &b) const
{
    const auto start = b.StartObject(2); // TNtuple
    StreamTree(b);
    b.WriteI32(GetNvar()); // fNvar
    b.EndObject(start);
}

} // namespace norooto
