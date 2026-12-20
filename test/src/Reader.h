// A minimal, independent ROOT file reader used to check what NoROOTio writes.

#ifndef NOROOT_TEST_READER_H
#define NOROOT_TEST_READER_H

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

namespace reader {

struct Key {
    std::int32_t nbytes = 0;
    std::int16_t version = 0;
    std::int32_t objlen = 0;
    std::int16_t keylen = 0;
    std::int16_t cycle = 0;
    std::int64_t seek = 0;
    std::int64_t pdir = 0;
    std::string classname, name, title;
};

struct Header {
    std::int32_t version = 0;
    std::int32_t begin = 0;
    std::int64_t end = 0;
    std::int64_t seek_free = 0;
    std::int32_t nbytes_free = 0;
    std::int32_t nfree = 0;
    std::int32_t nbytes_name = 0;
    std::uint8_t units = 0;
    std::int32_t compress = 0;
    std::int64_t seek_info = 0;
    std::int32_t nbytes_info = 0;
};

struct DirectoryRecord {
    std::int16_t version = 0;
    std::int32_t nbytes_keys = 0;
    std::int32_t nbytes_name = 0;
    std::int64_t seek_dir = 0;
    std::int64_t seek_parent = 0;
    std::int64_t seek_keys = 0;
};

class File {
public:
    explicit File(const std::filesystem::path &path)
    {
        std::ifstream in(path, std::ios::binary);
        data.assign(std::istreambuf_iterator<char>(in), {});
        if (data.size() < 100 || std::string(data.begin(), data.begin() + 4) != "root")
            throw std::runtime_error("not a ROOT file");
    }

    std::vector<std::uint8_t> data;

    std::uint64_t U(std::size_t pos, int n) const
    {
        if (pos + n > data.size())
            throw std::out_of_range("read past end of file");
        std::uint64_t v = 0;
        for (int i = 0; i < n; ++i)
            v = (v << 8) | data[pos + i];
        return v;
    }
    std::int16_t I16(std::size_t pos) const { return static_cast<std::int16_t>(U(pos, 2)); }
    std::int32_t I32(std::size_t pos) const { return static_cast<std::int32_t>(U(pos, 4)); }
    std::int64_t I64(std::size_t pos) const { return static_cast<std::int64_t>(U(pos, 8)); }

    std::string String(std::size_t &pos) const
    {
        std::size_t n = data.at(pos++);
        if (n == 255) {
            n = static_cast<std::size_t>(U(pos, 4));
            pos += 4;
        }
        std::string s(data.begin() + pos, data.begin() + pos + n);
        pos += n;
        return s;
    }

    Header ReadHeader() const
    {
        Header h;
        h.version = I32(4);
        h.begin = I32(8);
        const bool big = h.version > 1000000;
        std::size_t p = 12;
        auto seek = [&]() { auto v = big ? I64(p) : I32(p); p += big ? 8 : 4; return v; };
        auto i32 = [&]() { auto v = I32(p); p += 4; return v; };
        h.end = seek();
        h.seek_free = seek();
        h.nbytes_free = i32();
        h.nfree = i32();
        h.nbytes_name = i32();
        h.units = data.at(p++);
        h.compress = i32();
        h.seek_info = seek();
        h.nbytes_info = i32();
        return h;
    }

    Key ReadKey(std::size_t pos, std::size_t *after = nullptr) const
    {
        Key k;
        k.nbytes = I32(pos);
        k.version = I16(pos + 4);
        k.objlen = I32(pos + 6);
        k.keylen = I16(pos + 14);
        k.cycle = I16(pos + 16);
        std::size_t p = pos + 18;
        if (k.version > 1000) {
            k.seek = I64(p);
            k.pdir = I64(p + 8);
            p += 16;
        } else {
            k.seek = I32(p);
            k.pdir = I32(p + 4);
            p += 8;
        }
        k.classname = String(p);
        k.name = String(p);
        k.title = String(p);
        if (p - pos != static_cast<std::size_t>(k.keylen))
            throw std::runtime_error("key length mismatch");
        if (after)
            *after = p;
        return k;
    }

    DirectoryRecord ReadDirectory(std::size_t pos) const
    {
        DirectoryRecord d;
        d.version = I16(pos);
        d.nbytes_keys = I32(pos + 10);
        d.nbytes_name = I32(pos + 14);
        if (d.version > 1000) {
            d.seek_dir = I64(pos + 18);
            d.seek_parent = I64(pos + 26);
            d.seek_keys = I64(pos + 34);
        } else {
            d.seek_dir = I32(pos + 18);
            d.seek_parent = I32(pos + 22);
            d.seek_keys = I32(pos + 26);
        }
        return d;
    }

    DirectoryRecord TopDirectory() const
    {
        const auto h = ReadHeader();
        return ReadDirectory(static_cast<std::size_t>(h.begin + h.nbytes_name));
    }

    std::vector<Key> Keys(const DirectoryRecord &dir) const
    {
        std::size_t p = 0;
        ReadKey(static_cast<std::size_t>(dir.seek_keys), &p);
        const auto n = I32(p);
        p += 4;
        std::vector<Key> keys;
        for (int i = 0; i < n; ++i)
            keys.push_back(ReadKey(p, &p));
        return keys;
    }

    DirectoryRecord Subdirectory(const Key &key) const
    {
        return ReadDirectory(static_cast<std::size_t>(key.seek + key.keylen));
    }

    std::vector<std::uint8_t> Payload(const Key &key) const
    {
        const auto start = data.begin() + key.seek + key.keylen;
        return {start, start + key.objlen};
    }
};

} // namespace reader

#endif // NOROOT_TEST_READER_H
