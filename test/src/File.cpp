#include <doctest/doctest.h>
#include <norooto/NoROOTo.h>

#include "Buffer.h"
#include "Reader.h"

#include <array>
#include <filesystem>
#include <random>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

namespace fs = std::filesystem;

// A file in the temporary directory, removed afterwards.
struct TempFile {
    fs::path path;
    TempFile()
    {
        std::random_device rd;
        path = fs::temp_directory_path() / ("norooto-test-" + std::to_string(rd()) + ".root");
    }
    ~TempFile()
    {
        std::error_code ec;
        fs::remove(path, ec);
    }
};

std::vector<std::uint8_t> Serialize(const norooto::Object &object)
{
    norooto::Buffer b;
    norooto::detail::ObjectAccess::Stream(object, b);
    return b.Data();
}

void CheckLayout(const reader::File &f, bool big, int compress = norooto::Compression::Default().Settings())
{
    const auto h = f.ReadHeader();
    CHECK(h.begin == 100);
    CHECK(h.end == static_cast<std::int64_t>(f.data.size()));
    CHECK(h.version == (big ? 1062400 : 62400));
    CHECK(h.units == (big ? 8 : 4));
    CHECK(h.compress == compress);
    CHECK(h.nfree == 1);

    const auto info = f.ReadKey(static_cast<std::size_t>(h.seek_info));
    CHECK(info.classname == "TList");
    CHECK(info.name == "StreamerInfo");
    CHECK(info.nbytes == h.nbytes_info);

    const auto free = f.ReadKey(static_cast<std::size_t>(h.seek_free));
    CHECK(free.nbytes == h.nbytes_free);
    CHECK(h.seek_free + h.nbytes_free == h.end);

    const auto first = f.ReadKey(100);
    CHECK(first.classname == "TFile");
    CHECK(first.version == (big ? 1004 : 4));
}

} // namespace

TEST_CASE("A file with histograms in nested directories")
{
    TempFile tmp;
    norooto::TH1D h1("h1", "one", {10, 0., 10.});
    h1.At(3) = 4.;
    norooto::TH2F h2("h2", "two", {3, 0., 3.}, {2, 0., 2.});
    norooto::TH3I h3("h3", "three", {2, 0., 2.}, {2, 0., 2.}, {2, 0., 2.});

    for (const bool big : {false, true}) {
        CAPTURE(big);
        {
            norooto::FileOptions options;
            options.title = "test file";
            options.force_64bit = big;
            norooto::File file(tmp.path.string(), options);
            file.Write(h1);
            auto &b = file.Mkdir("a/b", "B title");
            b.Write(h2);
            CHECK(&file.Mkdir("a/b") == &b);
            CHECK(&file.Mkdir("/a/") == &file.Root().Mkdir("a"));
            file.Mkdir("a").Write(h3);
        } // closed by the destructor

        reader::File f(tmp.path);
        CheckLayout(f, big);

        CHECK(f.ReadKey(100).title == "test file");
        const auto top = f.TopDirectory();
        CHECK(top.seek_dir == 100);
        CHECK(top.seek_parent == 0);
        CHECK(top.version == (big ? 1005 : 5));
        const auto keys = f.Keys(top);
        REQUIRE(keys.size() == 2);
        CHECK(keys[0].name == "h1");
        CHECK(keys[0].classname == "TH1D");
        CHECK(keys[0].title == "one");
        CHECK(keys[0].pdir == 100);
        CHECK(f.Payload(keys[0]) == Serialize(h1));
        CHECK(keys[1].name == "a");
        CHECK(keys[1].classname == "TDirectory");

        const auto a = f.Subdirectory(keys[1]);
        CHECK(a.seek_dir == keys[1].seek);
        CHECK(a.seek_parent == 100);
        const auto akeys = f.Keys(a);
        REQUIRE(akeys.size() == 2);
        CHECK(akeys[0].name == "b");
        CHECK(akeys[0].title == "B title");
        CHECK(akeys[1].name == "h3");
        CHECK(f.Payload(akeys[1]) == Serialize(h3));

        const auto b = f.Subdirectory(akeys[0]);
        CHECK(b.seek_parent == a.seek_dir);
        const auto bkeys = f.Keys(b);
        REQUIRE(bkeys.size() == 1);
        CHECK(bkeys[0].name == "h2");
        CHECK(bkeys[0].pdir == b.seek_dir);
        CHECK(f.Payload(bkeys[0]) == Serialize(h2));
    }
}

TEST_CASE("StreamerInfo lists exactly the classes needed")
{
    TempFile tmp;
    {
        norooto::File file(tmp.path.string());
        file.Write(norooto::TH1D("h", "", {1, 0., 1.}));
    }
    reader::File f(tmp.path);
    const auto h = f.ReadHeader();
    const auto list = f.Payload(f.ReadKey(static_cast<std::size_t>(h.seek_info)));
    // TList: byte count (4), version (2), TObject (10), name (1), size (4)
    REQUIRE(list.size() > 21);
    CHECK(((list[4] << 8) | list[5]) == 5);
    // TH1D, TH1, TNamed, TObject, TString, TAttLine, TAttFill, TAttMarker,
    // TAxis, TAttAxis, THashList, TList, TSeqCollection, TCollection
    CHECK(((list[17] << 24) | (list[18] << 16) | (list[19] << 8) | list[20]) == 14);
}

TEST_CASE("Writing a name twice adds a cycle")
{
    TempFile tmp;
    {
        norooto::File file(tmp.path.string());
        norooto::TH1D h("h", "", {1, 0., 1.});
        file.Write(h);
        h.At(1) = 1.;
        file.Write(h);
    }
    reader::File f(tmp.path);
    const auto keys = f.Keys(f.TopDirectory());
    REQUIRE(keys.size() == 2);
    // ROOT reads the first key of a name, so the newest cycle comes first.
    CHECK(keys[0].cycle == 2);
    CHECK(keys[1].cycle == 1);
    CHECK(keys[0].seek > keys[1].seek);
}

TEST_CASE("An empty file is valid")
{
    TempFile tmp;
    norooto::File(tmp.path.string()).Close();
    reader::File f(tmp.path);
    CheckLayout(f, false);
    CHECK(f.Keys(f.TopDirectory()).empty());
}

TEST_CASE("Misuse is reported")
{
    TempFile tmp;
    norooto::File file(tmp.path.string());

    struct Unknown : norooto::Object {
        std::string ClassName() const override { return "TUnknown"; }
        std::string GetName() const override { return "t"; }
        std::string GetTitle() const override { return ""; }
        void Stream(norooto::Buffer &) const override {}
    };
    CHECK_THROWS_AS(file.Write(Unknown()), std::invalid_argument);
    CHECK_THROWS_AS(file.Mkdir(""), std::invalid_argument);
    CHECK_THROWS_AS(file.Mkdir("//"), std::invalid_argument);

    auto &dir = file.Mkdir("d");
    file.Close();
    CHECK_FALSE(file.IsOpen());
    CHECK_THROWS_AS(file.Write(norooto::TH1D("h", "", {1, 0., 1.})), std::logic_error);
    CHECK_THROWS_AS(dir.Mkdir("e"), std::logic_error);
    CHECK_NOTHROW(file.Close());

    CHECK_THROWS_AS(norooto::File("/nonexistent-directory/x.root"), std::runtime_error);
}

TEST_CASE("A name is either a directory or an object")
{
    TempFile tmp;
    {
        norooto::File file(tmp.path.string());
        file.Write(norooto::TNamed("object", ""));
        file.MakeTree("tree");
        file.Mkdir("dir/sub");
        CHECK_THROWS_AS(file.Mkdir("object"), std::invalid_argument);
        CHECK_THROWS_AS(file.Mkdir("object/sub"), std::invalid_argument);
        CHECK_THROWS_AS(file.Mkdir("tree"), std::invalid_argument);
        CHECK_THROWS_AS(file.Write(norooto::TNamed("dir", "")), std::invalid_argument);
        CHECK_THROWS_AS(file.MakeTree("dir"), std::invalid_argument);
        CHECK_THROWS_AS(file.MakeNtuple("dir", "", "x"), std::invalid_argument);
        CHECK_NOTHROW(file.Mkdir("dir"));                             // still found
        CHECK_NOTHROW(file.Mkdir("dir").Write(norooto::TNamed("dir", ""))); // another directory
        file.Close();
    }
    reader::File f(tmp.path);
    CHECK(f.Keys(f.TopDirectory()).size() == 3);
}

TEST_CASE("Long titles are cut in the key, and names that do not fit are rejected")
{
    TempFile tmp;
    const norooto::TNamed config("config", std::string(40000, 'x'));
    {
        norooto::File file(tmp.path.string());
        file.Write(config);
        file.Mkdir("dir", std::string(40000, 'y'));
        CHECK_THROWS_AS(file.Write(norooto::TNamed(std::string(33000, 'n'), "")), std::length_error);
        CHECK_THROWS_AS(file.Mkdir(std::string(33000, 'n')), std::length_error);
        file.Write(norooto::TNamed("after", ""));
        file.Close();
    }
    reader::File f(tmp.path);
    CheckLayout(f, false);
    const auto keys = f.Keys(f.TopDirectory());
    REQUIRE(keys.size() == 3);
    CHECK(keys[0].title == std::string(32000, 'x')); // as ROOT does
    CHECK(keys[1].title == std::string(32000, 'y'));
    CHECK(keys[2].name == "after");
#ifdef NOROOTO_TEST_HAVE_ZLIB
    CHECK(f.Payload(keys[0]) == Serialize(config)); // the object has its whole title
#endif
}

TEST_CASE("Threads can each write a file of their own")
{
    std::array<TempFile, 4> files;
    std::vector<std::thread> threads;
    for (auto &tmp : files) {
        threads.emplace_back([&tmp] {
            norooto::File file(tmp.path.string());
            for (int i = 0; i < 50; ++i)
                file.Mkdir("dir" + std::to_string(i)).Write(norooto::TNamed("n", ""));
        });
    }
    for (auto &thread : threads)
        thread.join();
    for (auto &tmp : files) {
        reader::File f(tmp.path);
        CHECK(f.Keys(f.TopDirectory()).size() == 50);
    }
}

TEST_CASE("Uncompressed files")
{
    TempFile tmp;
    norooto::TH1D h("h", "", {1000, 0., 1.});
    {
        norooto::FileOptions options;
        options.compression = norooto::Compression::None();
        norooto::File file(tmp.path.string(), options);
        file.Write(h);
    }
    reader::File f(tmp.path);
    CheckLayout(f, false, 0);
    const auto keys = f.Keys(f.TopDirectory());
    REQUIRE(keys.size() == 1);
    CHECK_FALSE(f.Compressed(keys[0]));
    CHECK(f.Payload(keys[0]) == Serialize(h));
}

TEST_CASE("Invalid compression settings are rejected")
{
    TempFile tmp;
    norooto::FileOptions options;
    options.compression = norooto::Compression::ZLIB(10);
    if (norooto::Compression::Available(norooto::Compression::Algorithm::kZLIB)) {
        CHECK_THROWS_AS(norooto::File(tmp.path.string(), options), std::invalid_argument);
    } else {
        options.compression.level = 1;
        CHECK_THROWS_AS(norooto::File(tmp.path.string(), options), std::invalid_argument);
    }

    // An algorithm ROOT knows but NoROOTo does not write (4 is LZ4).
    const auto lz4 = static_cast<norooto::Compression::Algorithm>(4);
    CHECK_FALSE(norooto::Compression::Available(lz4));
    options.compression = {lz4, 1};
    CHECK_THROWS_AS(norooto::File(tmp.path.string(), options), std::invalid_argument);
}

namespace {

// The algorithms this build can both write and (in the test reader) read back.
std::vector<norooto::Compression> TestedCompressions()
{
    std::vector<norooto::Compression> out;
#ifdef NOROOTO_TEST_HAVE_ZLIB
    if (norooto::Compression::Available(norooto::Compression::Algorithm::kZLIB)) {
        out.push_back(norooto::Compression::ZLIB(1));
        out.push_back(norooto::Compression::ZLIB(9));
    }
#endif
#ifdef NOROOTO_TEST_HAVE_ZSTD
    if (norooto::Compression::Available(norooto::Compression::Algorithm::kZSTD)) {
        out.push_back(norooto::Compression::ZSTD(5));
        out.push_back(norooto::Compression::ZSTD(19));
    }
#endif
    return out;
}

} // namespace

TEST_CASE("Compression")
{
    TempFile tmp;

    norooto::TH1D sparse("sparse", "mostly empty", {10000, 0., 1.});
    sparse.At(10) = 3.;
    norooto::TH1D tiny("tiny", "", {1, 0., 1.});
    norooto::TH1D noise("noise", "", {1000, 0., 1.});
    std::mt19937_64 rng(1);
    for (auto &v : noise.Contents())
        v = std::uniform_real_distribution<double>(0., 1.)(rng);
    // Over 16 MiB, so it needs two blocks.
    norooto::TH1F large("large", "", {5000000, 0., 1.});
    for (std::size_t i = 0; i < large.Contents().size(); i += 3)
        large.Contents()[i] = static_cast<float>(i % 97);

    for (const auto &compression : TestedCompressions()) {
        CAPTURE(compression.Settings());
        const std::string tag = compression.algorithm == norooto::Compression::Algorithm::kZLIB ? "ZL" : "ZS";
        for (const bool big : {false, true}) {
            CAPTURE(big);
            {
                norooto::FileOptions options;
                options.compression = compression;
                options.force_64bit = big;
                norooto::File file(tmp.path.string(), options);
                file.Write(sparse);
                file.Write(tiny);
                file.Write(noise);
                file.Mkdir("d").Write(large);
            }
            reader::File f(tmp.path);
            CheckLayout(f, big, compression.Settings());

            const auto keys = f.Keys(f.TopDirectory());
            REQUIRE(keys.size() == 4);
            CHECK(f.Compressed(keys[0]));
            CHECK(keys[0].nbytes - keys[0].keylen < keys[0].objlen / 10);
            CHECK(f.Payload(keys[0]) == Serialize(sparse));
            CHECK(f.last_tag == tag);
            CHECK(f.Payload(keys[1]) == Serialize(tiny));
            // Random doubles hardly shrink, but the TH1 header does; either way the object must survive.
            CHECK(f.Payload(keys[2]) == Serialize(noise));

            const auto d = f.Keys(f.Subdirectory(keys[3]));
            REQUIRE(d.size() == 1);
            CHECK(f.Compressed(d[0]));
            f.blocks_read = 0;
            CHECK(f.Payload(d[0]) == Serialize(large));
            CHECK(f.blocks_read == 2);

            // Records ROOT never compresses stay uncompressed.
            const auto free = f.ReadKey(static_cast<std::size_t>(f.ReadHeader().seek_free));
            CHECK_FALSE(f.Compressed(free));
            CHECK(f.Compressed(f.ReadKey(static_cast<std::size_t>(f.ReadHeader().seek_info))));
        }
    }
}

TEST_CASE("Compressed bytes do not depend on the number of compression threads")
{
    TempFile tmp;
    // About 80 MB, so five blocks.
    norooto::TH1F large("large", "", {20000000, 0., 1.});
    for (std::size_t i = 0; i < large.Contents().size(); i += 7)
        large.Contents()[i] = static_cast<float>(i % 101);

    for (const auto &compression : TestedCompressions()) {
        CAPTURE(compression.Settings());
        std::vector<std::uint8_t> reference;
        for (const unsigned threads : {1u, 3u, 0u}) {
            CAPTURE(threads);
            {
                norooto::FileOptions options;
                options.compression = compression;
                options.compression_threads = threads;
                norooto::File file(tmp.path.string(), options);
                file.Write(large);
            }
            reader::File f(tmp.path);
            const auto keys = f.Keys(f.TopDirectory());
            REQUIRE(keys.size() == 1);
            REQUIRE(f.Compressed(keys[0]));
            const auto begin = f.data.begin() + keys[0].seek + keys[0].keylen;
            const std::vector<std::uint8_t> stored(begin, begin + (keys[0].nbytes - keys[0].keylen));
            if (reference.empty()) {
                reference = stored;
                f.blocks_read = 0;
                CHECK(f.Payload(keys[0]) == Serialize(large));
                CHECK(f.blocks_read == 5);
            } else {
                CHECK(stored == reference);
            }
        }
    }
}

#ifdef NOROOTO_TEST_HAVE_ZLIB
TEST_CASE("Objects that do not shrink are stored as they are")
{
    // An object whose serialized form is random bytes.
    struct Random : norooto::Object {
        std::string ClassName() const override { return "TH1D"; }
        std::string GetName() const override { return "r"; }
        std::string GetTitle() const override { return ""; }
        void Stream(norooto::Buffer &b) const override
        {
            std::mt19937 rng(7);
            for (int i = 0; i < 5000; ++i)
                b.WriteU8(static_cast<std::uint8_t>(rng()));
        }
    };
    if (!norooto::Compression::Available(norooto::Compression::Algorithm::kZLIB))
        return;
    struct Small : Random {
        std::string GetName() const override { return "s"; }
        void Stream(norooto::Buffer &b) const override
        {
            for (int i = 0; i < 256; ++i)
                b.WriteU8(0);
        }
    };
    TempFile tmp;
    {
        norooto::File file(tmp.path.string(), {"", false, norooto::Compression::ZLIB(9)});
        file.Write(Random());
        file.Write(Small());
    }
    reader::File f(tmp.path);
    const auto keys = f.Keys(f.TopDirectory());
    REQUIRE(keys.size() == 2);
    CHECK_FALSE(f.Compressed(keys[0]));
    CHECK(keys[0].objlen == 5000);
    CHECK_FALSE(f.Compressed(keys[1])); // 256 bytes: too small to compress, as in ROOT
}
#endif

TEST_CASE("Large objects that do not shrink are stored as they are, with any algorithm and threads")
{
    // About 20 MB of random bytes: two compression blocks, neither of which shrinks.
    struct Noise : norooto::Object {
        std::string ClassName() const override { return "TH1D"; }
        std::string GetName() const override { return "noise"; }
        std::string GetTitle() const override { return ""; }
        void Stream(norooto::Buffer &b) const override
        {
            std::mt19937 rng(11);
            for (int i = 0; i < 5000000; ++i)
                b.WriteU32(static_cast<std::uint32_t>(rng()));
        }
    };
    const Noise noise;
    const auto bytes = Serialize(noise);
    REQUIRE(bytes.size() > 0xffffff);

    for (const auto compression : {norooto::Compression::ZLIB(1), norooto::Compression::ZSTD(3)}) {
        if (!norooto::Compression::Available(compression.algorithm))
            continue;
        for (const unsigned threads : {1u, 3u}) {
            CAPTURE(compression.Settings());
            CAPTURE(threads);
            TempFile tmp;
            {
                norooto::FileOptions options;
                options.compression = compression;
                options.compression_threads = threads;
                norooto::File file(tmp.path.string(), options);
                file.Write(noise);
            }
            reader::File f(tmp.path);
            const auto keys = f.Keys(f.TopDirectory());
            REQUIRE(keys.size() == 1);
            CHECK_FALSE(f.Compressed(keys[0]));
            CHECK(keys[0].objlen == static_cast<std::int32_t>(bytes.size()));
            CHECK(f.Payload(keys[0]) == bytes);
        }
    }
}

TEST_CASE("Compression settings as ROOT numbers them")
{
    using A = norooto::Compression::Algorithm;
    CHECK(norooto::Compression::FromSettings(0).algorithm == A::kNone);
    CHECK(norooto::Compression::FromSettings(0).Settings() == 0);
    CHECK(norooto::Compression::FromSettings(101).algorithm == A::kZLIB);
    CHECK(norooto::Compression::FromSettings(101).level == 1);
    CHECK(norooto::Compression::FromSettings(6).Settings() == 106);
    CHECK(norooto::Compression::FromSettings(505).algorithm == A::kZSTD);
    CHECK(norooto::Compression::FromSettings(505).level == 5);
    CHECK(norooto::Compression::ZSTD().Settings() == 505);
    CHECK(norooto::Compression::FromSettings(100).Settings() == 0); // level 0: uncompressed
    CHECK_THROWS_AS(norooto::Compression::FromSettings(207), std::invalid_argument); // LZMA
    CHECK_THROWS_AS(norooto::Compression::FromSettings(404), std::invalid_argument); // LZ4
    CHECK_THROWS_AS(norooto::Compression::FromSettings(-1), std::invalid_argument);
    if (norooto::Compression::Available(A::kZLIB))
        CHECK(norooto::Compression::Default().Settings() == 101);

    TempFile tmp;
    norooto::FileOptions options;
    options.compression = norooto::Compression::ZSTD(23);
    CHECK_THROWS_AS(norooto::File(tmp.path.string(), options), std::invalid_argument);
}
