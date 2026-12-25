#include <doctest/doctest.h>
#include <norooto/NoROOTo.h>

#include "GoldenTree.h"
#include "Reader.h"

#include <array>
#include <cstdio>
#include <filesystem>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;

// An empty directory in the temporary directory, removed afterwards.
struct TempDirectory {
    fs::path path;
    TempDirectory()
    {
        std::random_device rd;
        path = fs::temp_directory_path() / ("norooto-test-" + std::to_string(rd()));
        fs::create_directories(path);
    }
    ~TempDirectory()
    {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

// Work in another directory for a while.
struct WorkingDirectory {
    fs::path previous = fs::current_path();
    explicit WorkingDirectory(const fs::path &path) { fs::current_path(path); }
    ~WorkingDirectory() { fs::current_path(previous); }
};

struct FileKey {
    reader::Key key;
    std::vector<std::uint8_t> header; // fDatime zeroed
};

// Every key in file order, baskets included.
std::vector<FileKey> AllKeys(const reader::File &f)
{
    std::vector<FileKey> keys;
    const auto end = static_cast<std::size_t>(f.ReadHeader().end);
    for (std::size_t pos = 100; pos < end;) {
        FileKey k;
        k.key = f.ReadKey(pos);
        k.header.assign(f.data.begin() + static_cast<std::ptrdiff_t>(pos),
                        f.data.begin() + static_cast<std::ptrdiff_t>(pos) + k.key.keylen);
        std::fill(k.header.begin() + 10, k.header.begin() + 14, 0);
        keys.push_back(k);
        pos += static_cast<std::size_t>(k.key.nbytes);
    }
    return keys;
}

std::vector<FileKey> TreeKeys(const reader::File &f)
{
    std::vector<FileKey> keys;
    for (auto &k : AllKeys(f)) {
        if (k.key.classname == "TBasket" || k.key.classname == "TTree" || k.key.classname == "TNtuple")
            keys.push_back(k);
    }
    return keys;
}

// The trees of tools/make_golden_tree.C, mostly through the typed Branch().
void WriteGoldenTrees(norooto::File &file)
{
    auto &t = file.MakeTree("t", "a tree");
    int n = 0;
    double d[4];
    unsigned q[4][2];
    char str[16];
    std::int8_t b = 0;
    std::uint8_t ub = 0;
    short s = 0;
    std::uint16_t us = 0;
    std::int64_t l = 0;
    std::uint64_t ul = 0;
    float f = 0;
    bool o = false;
    std::array<short, 3> fixed{};
    t.Branch("n", &n);
    t.Branch("d", d, "d[n]/D");
    t.Branch("q", q, "q[n][2]/i");
    t.Branch("str", str, "str/C");
    t.Branch("b", &b);
    t.Branch("ub", &ub);
    t.Branch("s", &s);
    t.Branch("us", &us);
    t.Branch("l", &l);
    t.Branch("ul", &ul);
    t.Branch("f", &f);
    t.Branch("o", &o);
    t.Branch("fixed", &fixed);
    for (int i = 0; i < 4; ++i) {
        n = i;
        for (int j = 0; j < i; ++j) {
            d[j] = i + 0.5 * j;
            q[j][0] = j;
            q[j][1] = 10 * j;
        }
        std::snprintf(str, sizeof str, "e%d", i * 7);
        b = static_cast<std::int8_t>(-i);
        ub = static_cast<std::uint8_t>(200 + i);
        s = static_cast<short>(-300 * i);
        us = static_cast<std::uint16_t>(60000 + i);
        l = -5000000000LL * i;
        ul = 10000000000ULL * i;
        f = 0.25f * i;
        o = i % 2;
        fixed = {static_cast<short>(i), static_cast<short>(-i), static_cast<short>(2 * i)};
        t.Fill();
    }

    auto &multi = file.MakeTree("multi", "several baskets");
    int m = 0;
    double v[8];
    multi.Branch("m", &m, "m/I", 128);
    multi.Branch("v", v, "v[m]/D", 1100);
    for (int i = 0; i < 40; ++i) {
        m = i % 5;
        for (int j = 0; j < m; ++j)
            v[j] = i * 10 + j;
        multi.Fill();
    }

    auto &empty = file.MakeTree("empty", "no entries");
    int e = 0;
    empty.Branch("e", &e);

    auto &nt = file.MakeNtuple("nt", "ntuple", "x:y");
    nt.Fill(1, 2);
    nt.Fill(3.f, 4.f);

    auto &counts = file.MakeTree("counts", "count leaves of every integer type");
    std::int8_t cb = 0;
    std::uint8_t cub = 0;
    short cs = 0;
    std::uint16_t cus = 0;
    std::uint32_t cui = 0;
    std::int64_t cl = 0;
    std::uint64_t cul = 0;
    float ab[3], aub[3], as[3], aus[3], aui[3], al[3], aul[3];
    counts.Branch("cb", &cb);
    counts.Branch("ab", ab, "ab[cb]/F");
    counts.Branch("cub", &cub);
    counts.Branch("aub", aub, "aub[cub]/F");
    counts.Branch("cs", &cs);
    counts.Branch("as", as, "as[cs]/F");
    counts.Branch("cus", &cus);
    counts.Branch("aus", aus, "aus[cus]/F");
    counts.Branch("cui", &cui);
    counts.Branch("aui", aui, "aui[cui]/F");
    counts.Branch("cl", &cl);
    counts.Branch("al", al, "al[cl]/F");
    counts.Branch("cul", &cul);
    counts.Branch("aul", aul, "aul[cul]/F");
    for (int i = 0; i < 6; ++i) {
        const int c = i % 4;
        cb = static_cast<std::int8_t>(c);
        cub = static_cast<std::uint8_t>(c);
        cs = static_cast<short>(c);
        cus = static_cast<std::uint16_t>(c);
        cui = static_cast<std::uint32_t>(c);
        cl = c;
        cul = static_cast<std::uint64_t>(c);
        for (int j = 0; j < c; ++j)
            ab[j] = aub[j] = as[j] = aus[j] = aui[j] = al[j] = aul[j] = static_cast<float>(i) + 0.25f * static_cast<float>(j);
        counts.Fill();
    }

    // Over 1000 entries in the first basket: the entry offsets of the next one grow.
    auto &many = file.MakeTree("many", "many entries per basket");
    char word[4];
    many.Branch("word", word, "word/C", 12000);
    for (int i = 0; i < 1300; ++i) {
        std::snprintf(word, sizeof word, "%c", 'a' + i % 26);
        many.Fill();
    }

    auto &vectors = file.MakeTree("vectors", "std::vector branches");
    std::vector<std::int8_t> vc;
    std::vector<std::uint8_t> vuc;
    std::vector<std::int16_t> vs;
    std::vector<std::uint16_t> vus;
    std::vector<std::int32_t> vi;
    std::vector<std::uint32_t> vui;
    std::vector<std::int64_t> vl;
    std::vector<std::uint64_t> vul;
    std::vector<float> vf;
    std::vector<double> vd;
    std::vector<bool> vo;
    std::vector<std::string> vstr;
    vectors.Branch("vc", &vc, 1200);
    vectors.Branch("vuc", &vuc);
    vectors.Branch("vs", &vs);
    vectors.Branch("vus", &vus);
    vectors.Branch("vi", &vi);
    vectors.Branch("vui", &vui);
    vectors.Branch("vl", &vl);
    vectors.Branch("vul", &vul);
    vectors.Branch("vf", &vf);
    vectors.Branch("vd", &vd);
    vectors.Branch("vo", &vo);
    vectors.Branch("vstr", &vstr, 1200);
    for (int i = 0; i < 60; ++i) {
        const std::size_t size = i % 4;
        vc.assign(size, static_cast<std::int8_t>(-i));
        vuc.assign(size, static_cast<std::uint8_t>(i));
        vs.assign(size, static_cast<std::int16_t>(-i));
        vus.assign(size, static_cast<std::uint16_t>(i));
        vi.assign(size, static_cast<std::int32_t>(i));
        vui.assign(size, static_cast<std::uint32_t>(i));
        vl.assign(size, static_cast<std::int64_t>(-i));
        vul.assign(size, static_cast<std::uint64_t>(i));
        vf.assign(size, static_cast<float>(-i));
        vd.assign(size, static_cast<double>(i));
        vo.assign(size, i % 3 == 0);
        vstr.assign(size, std::string(i == 50 ? 300 : i % 5, 'x'));
        vectors.Fill();
    }
}

} // namespace

// The expected bytes were written by ROOT itself (see tools/make_golden_tree.C).
TEST_CASE("Trees are written exactly as ROOT writes them")
{
    TempDirectory dir;
    {
        // The file name is stored in the file and moves everything after it.
        WorkingDirectory cd(dir.path);
        norooto::File file("tree.root", {"", false, norooto::Compression::None()});
        WriteGoldenTrees(file);
    }
    reader::File f(dir.path / "tree.root");
    const auto keys = TreeKeys(f);
    REQUIRE(keys.size() == golden_tree::keys.size());
    for (std::size_t i = 0; i < keys.size(); ++i) {
        const auto &expected = golden_tree::keys[i];
        CAPTURE(i);
        CAPTURE(expected.name);
        CHECK(keys[i].key.classname == expected.classname);
        CHECK(keys[i].key.name == expected.name);
        CHECK(keys[i].header == expected.header);
        CHECK(f.Payload(keys[i].key) == expected.payload);
    }
}

#if defined(NOROOTO_TEST_HAVE_ZLIB) || defined(NOROOTO_TEST_HAVE_ZSTD)
TEST_CASE("Baskets are compressed")
{
    for (const auto compression : {norooto::Compression::ZLIB(), norooto::Compression::ZSTD()}) {
        if (!norooto::Compression::Available(compression.algorithm))
            continue;
#ifndef NOROOTO_TEST_HAVE_ZSTD
        if (compression.algorithm == norooto::Compression::Algorithm::kZSTD)
            continue;
#endif
#ifndef NOROOTO_TEST_HAVE_ZLIB
        if (compression.algorithm == norooto::Compression::Algorithm::kZLIB)
            continue;
#endif
        CAPTURE(compression.Settings());
        TempDirectory dir;
        {
            norooto::File file((dir.path / "c.root").string(), {"", false, compression});
            auto &t = file.MakeTree("t");
            int x = 0;
            t.Branch("x", &x);
            for (x = 0; x < 5000; ++x)
                t.Fill();
        }
        reader::File f(dir.path / "c.root");
        int compressed = 0;
        std::int32_t expected = 0;
        for (const auto &k : TreeKeys(f)) {
            if (k.key.classname != "TBasket")
                continue;
            compressed += f.Compressed(k.key);
            const auto payload = f.Payload(k.key);
            REQUIRE(payload.size() % 4 == 0);
            for (std::size_t i = 0; i < payload.size(); i += 4) {
                const auto x = static_cast<std::int32_t>((payload[i] << 24) | (payload[i + 1] << 16) |
                                                         (payload[i + 2] << 8) | payload[i + 3]);
                REQUIRE(x == expected++);
            }
        }
        CHECK(compressed > 0);
        CHECK(expected == 5000);
    }
}
#endif

TEST_CASE("A std::string branch is written as a C string")
{
    TempDirectory dir;
    const std::vector<std::string> values = {"", "a", std::string(300, 'x'), "last"};
    for (const bool std_string : {true, false}) {
        norooto::File file((dir.path / (std_string ? "s.root" : "c.root")).string(), {"", false, norooto::Compression::None()});
        auto &t = file.MakeTree("t");
        std::string s;
        char c[400];
        if (std_string)
            t.Branch("s", &s);
        else
            t.Branch("s", c, "s/C");
        for (const auto &value : values) {
            s = value;
            std::snprintf(c, sizeof c, "%s", value.c_str());
            t.Fill();
        }
    }
    const auto with_string = TreeKeys(reader::File(dir.path / "s.root"));
    const auto with_chars = TreeKeys(reader::File(dir.path / "c.root"));
    REQUIRE(with_string.size() == 2);
    REQUIRE(with_chars.size() == 2);
    for (std::size_t i = 0; i < 2; ++i) {
        CHECK(reader::File(dir.path / "s.root").Payload(with_string[i].key) ==
              reader::File(dir.path / "c.root").Payload(with_chars[i].key));
    }
}

TEST_CASE("Writing a tree early adds a cycle, the newest first")
{
    TempDirectory dir;
    {
        norooto::File file((dir.path / "w.root").string());
        auto &t = file.Mkdir("d").MakeTree("t");
        int x = 0;
        t.Branch("x", &x);
        t.Fill();
        t.Write();
        t.Fill();
        CHECK(t.GetEntries() == 2);

        auto &saved = file.MakeTree("saved");
        saved.Branch("x", &x);
        saved.Write(); // nothing changes afterwards: the file adds no cycle
    }
    reader::File f(dir.path / "w.root");
    const auto top = f.Keys(f.TopDirectory());
    REQUIRE(top.size() == 2);
    CHECK(top[1].name == "saved");
    CHECK(top[1].cycle == 1);
    const auto keys = f.Keys(f.Subdirectory(top[0]));
    REQUIRE(keys.size() == 2);
    CHECK(keys[0].cycle == 2);
    CHECK(keys[1].cycle == 1);
    CHECK(keys[0].pdir == f.Subdirectory(top[0]).seek_dir);
}

TEST_CASE("Invalid vector branches are rejected")
{
    TempDirectory tmp;
    norooto::File file((tmp.path / "f.root").string());
    auto &tree = file.MakeTree("t");
    std::vector<int> v;
    double x[4];
    tree.Branch("v", &v);
    CHECK_THROWS_AS(tree.Branch("v", &v), std::invalid_argument);
    CHECK_THROWS_AS(tree.Branch("w", static_cast<std::vector<int> *>(nullptr)), std::invalid_argument);
    CHECK_THROWS_AS(tree.Branch("w", &v, 0), std::invalid_argument);
    CHECK_THROWS_AS(tree.Branch("x", x, "x[v]/D"), std::invalid_argument); // a vector is not a size
    CHECK(tree.GetNbranches() == 1);
}

TEST_CASE("Invalid branches are rejected")
{
    TempDirectory dir;
    norooto::File file((dir.path / "x.root").string());
    auto &t = file.MakeTree("t");
    int n = 0;
    float x[4] = {};
    double d = 0;

    CHECK_THROWS_AS(file.MakeTree("t"), std::invalid_argument);
    CHECK_THROWS_AS(t.Branch("a", &n, "a/I:b/I"), std::invalid_argument);   // several leaves
    CHECK_THROWS_AS(t.Branch("a", &n, "a/Q"), std::invalid_argument);       // unknown type
    CHECK_THROWS_AS(t.Branch("a", &n, "a/II"), std::invalid_argument);
    CHECK_THROWS_AS(t.Branch("a", &n, "/I"), std::invalid_argument);        // no name
    CHECK_THROWS_AS(t.Branch("a", &n, "a[0]/I"), std::invalid_argument);    // empty dimension
    CHECK_THROWS_AS(t.Branch("a", &n, "a[4/I"), std::invalid_argument);
    CHECK_THROWS_AS(t.Branch("a", &n, "a[4]x/I"), std::invalid_argument);
    CHECK_THROWS_AS(t.Branch("a", &n, "a[n]/F"), std::invalid_argument);    // n not yet a leaf
    CHECK_THROWS_AS(t.Branch("a", &n, "a[4][n]/F"), std::invalid_argument); // only the first may vary
    CHECK_THROWS_AS(t.Branch("a", &n, "a[2]/C"), std::invalid_argument);    // string arrays
    CHECK_THROWS_AS(t.Branch("a", static_cast<int *>(nullptr), "a/I"), std::invalid_argument);
    CHECK_THROWS_AS(t.Branch("", &n), std::invalid_argument);
    CHECK_THROWS_AS(t.Branch("a", &n, "a b/I"), std::invalid_argument);     // invalid leaf names
    CHECK_THROWS_AS(t.Branch("a", &n, "a]/I"), std::invalid_argument);
    CHECK_THROWS_AS(t.Branch("a", x, "a[1n]/F"), std::invalid_argument);   // count name starts with a digit
    CHECK_THROWS_AS(t.Branch("a", &n, "a/I", 0), std::invalid_argument);   // basket size
    CHECK_THROWS_AS(t.Branch("a", &n, "a/I", -1), std::invalid_argument);
    CHECK_THROWS_AS(file.MakeTree(""), std::invalid_argument);

    t.Branch("n", &n);
    t.Branch("d", &d);
    CHECK_THROWS_AS(t.Branch("n", &n), std::invalid_argument);              // same branch name
    CHECK_THROWS_AS(t.Branch("other", &n, "n/I"), std::invalid_argument);   // same leaf name
    CHECK_THROWS_AS(t.Branch("a", x, "a[d]/F"), std::invalid_argument);     // count is not an integer
    t.Branch("x", x, "x[n]/F");
    CHECK_THROWS_AS(t.Branch("y", x, "y[x]/F"), std::invalid_argument);     // count is an array

    n = -1;
    CHECK_THROWS_AS(t.Fill(), std::out_of_range);
    CHECK(t.GetEntries() == 0);
    n = 4;
    t.Fill();
    CHECK(t.GetEntries() == 1);
    CHECK_THROWS_AS(t.Branch("late", &d), std::logic_error);

    auto &nt = file.MakeNtuple("nt", "", "a:b");
    CHECK(nt.GetNvar() == 2);
    CHECK_THROWS_AS(nt.Fill({1.f}), std::invalid_argument);
    CHECK_THROWS_AS(nt.Fill(1, 2, 3), std::invalid_argument);
    CHECK_THROWS_AS(file.MakeNtuple("bad", "", "a::b"), std::invalid_argument);

    file.Close();
    CHECK_THROWS_AS(t.Fill(), std::logic_error);
    CHECK_THROWS_AS(t.Write(), std::logic_error);
    CHECK_THROWS_AS(file.MakeTree("u"), std::logic_error);
}

TEST_CASE("StreamerInfo describes the tree classes used")
{
    TempDirectory dir;
    {
        norooto::File file((dir.path / "s.root").string());
        auto &t = file.MakeTree("t");
        double x = 0;
        t.Branch("x", &x);
    }
    reader::File f(dir.path / "s.root");
    const auto h = f.ReadHeader();
    const auto list = f.Payload(f.ReadKey(static_cast<std::size_t>(h.seek_info)));
    const std::string bytes(list.begin(), list.end());
    for (const char *name : {"TTree", "TBranch", "TLeafD", "TLeaf", "TObjArray", "ROOT::TIOFeatures"})
        CHECK_MESSAGE(bytes.find(name) != std::string::npos, name);
    CHECK(bytes.find("TLeafI") == std::string::npos);
    CHECK(bytes.find("TNtuple") == std::string::npos);
}
