#include <doctest/doctest.h>
#include <noroot/NoROOTio.h>

#include "Reader.h"

#include <filesystem>
#include <random>
#include <stdexcept>

namespace {

namespace fs = std::filesystem;

// A file in the temporary directory, removed afterwards.
struct TempFile {
    fs::path path;
    TempFile()
    {
        std::random_device rd;
        path = fs::temp_directory_path() / ("noroot-test-" + std::to_string(rd()) + ".root");
    }
    ~TempFile()
    {
        std::error_code ec;
        fs::remove(path, ec);
    }
};

std::vector<std::uint8_t> Serialize(const noroot::Object &object)
{
    noroot::Buffer b;
    object.Stream(b);
    return b.Data();
}

void CheckLayout(const reader::File &f, bool big)
{
    const auto h = f.ReadHeader();
    CHECK(h.begin == 100);
    CHECK(h.end == static_cast<std::int64_t>(f.data.size()));
    CHECK(h.version == (big ? 1062400 : 62400));
    CHECK(h.units == (big ? 8 : 4));
    CHECK(h.compress == 0);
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
    noroot::TH1D h1("h1", "one", {10, 0., 10.});
    h1.At(3) = 4.;
    noroot::TH2F h2("h2", "two", {3, 0., 3.}, {2, 0., 2.});
    noroot::TH3I h3("h3", "three", {2, 0., 2.}, {2, 0., 2.}, {2, 0., 2.});

    for (const bool big : {false, true}) {
        CAPTURE(big);
        {
            noroot::FileOptions options;
            options.title = "test file";
            options.force_64bit = big;
            noroot::File file(tmp.path.string(), options);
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
        noroot::File file(tmp.path.string());
        file.Write(noroot::TH1D("h", "", {1, 0., 1.}));
    }
    reader::File f(tmp.path);
    const auto h = f.ReadHeader();
    std::size_t p = 0;
    f.ReadKey(static_cast<std::size_t>(h.seek_info), &p);
    // TList: byte count (4), version (2), TObject (10), name (1), size (4)
    CHECK(f.I16(p + 4) == 5);
    // TH1D, TH1, TNamed, TObject, TString, TAttLine, TAttFill, TAttMarker,
    // TAxis, TAttAxis, THashList, TList, TSeqCollection, TCollection
    CHECK(f.I32(p + 17) == 14);
}

TEST_CASE("Writing a name twice adds a cycle")
{
    TempFile tmp;
    {
        noroot::File file(tmp.path.string());
        noroot::TH1D h("h", "", {1, 0., 1.});
        file.Write(h);
        h.At(1) = 1.;
        file.Write(h);
    }
    reader::File f(tmp.path);
    const auto keys = f.Keys(f.TopDirectory());
    REQUIRE(keys.size() == 2);
    CHECK(keys[0].cycle == 1);
    CHECK(keys[1].cycle == 2);
}

TEST_CASE("An empty file is valid")
{
    TempFile tmp;
    noroot::File(tmp.path.string()).Close();
    reader::File f(tmp.path);
    CheckLayout(f, false);
    CHECK(f.Keys(f.TopDirectory()).empty());
}

TEST_CASE("Misuse is reported")
{
    TempFile tmp;
    noroot::File file(tmp.path.string());

    struct Unknown : noroot::Object {
        std::string ClassName() const override { return "TTree"; }
        std::string GetName() const override { return "t"; }
        std::string GetTitle() const override { return ""; }
        void Stream(noroot::Buffer &) const override {}
    };
    CHECK_THROWS_AS(file.Write(Unknown()), std::invalid_argument);
    CHECK_THROWS_AS(file.Mkdir(""), std::invalid_argument);
    CHECK_THROWS_AS(file.Mkdir("//"), std::invalid_argument);

    auto &dir = file.Mkdir("d");
    file.Close();
    CHECK_FALSE(file.IsOpen());
    CHECK_THROWS_AS(file.Write(noroot::TH1D("h", "", {1, 0., 1.})), std::logic_error);
    CHECK_THROWS_AS(dir.Mkdir("e"), std::logic_error);
    CHECK_NOTHROW(file.Close());

    CHECK_THROWS_AS(noroot::File("/nonexistent-directory/x.root"), std::runtime_error);
}
