#include <doctest/doctest.h>
#include <noroot/NoROOTo.h>

#include "GoldenData.h"
#include "Reader.h"

#include <filesystem>
#include <random>
#include <string>

namespace {

std::vector<std::uint8_t> Serialize(const noroot::Object &object)
{
    noroot::Buffer b;
    object.Stream(b);
    return b.Data();
}

} // namespace

TEST_CASE("TNamed and TParameter have ROOT class names")
{
    CHECK(noroot::TNamed("a", "b").ClassName() == "TNamed");
    CHECK(noroot::TParameter<std::int64_t>("a", 1).ClassName() == "TParameter<Long64_t>");
    CHECK(noroot::TParameter("a", 1).ClassName() == "TParameter<int>");
    CHECK(noroot::TParameter("a", 1.).ClassName() == "TParameter<double>");
    CHECK(noroot::TParameter("a", 1.f).ClassName() == "TParameter<float>");
    CHECK(noroot::TParameter("a", true).ClassName() == "TParameter<bool>");
    CHECK(noroot::TParameter("a", 1).GetTitle().empty());
}

// The expected bytes were written by ROOT itself (see tools/make_golden.C).
TEST_CASE("TNamed and TParameter serialize exactly as ROOT does")
{
    CHECK(Serialize(noroot::TNamed("named", "a title")) == golden::named);
    CHECK(Serialize(noroot::TParameter<std::int64_t>("param_l", -1234567890123LL)) == golden::param_l);
    CHECK(Serialize(noroot::TParameter("param_i", 42)) == golden::param_i);
    CHECK(Serialize(noroot::TParameter("param_d", 2.5)) == golden::param_d);
    CHECK(Serialize(noroot::TParameter("param_f", 0.5f)) == golden::param_f);
    CHECK(Serialize(noroot::TParameter("param_b", true)) == golden::param_b);
}

TEST_CASE("A file of parameters describes them in its StreamerInfo")
{
    std::random_device rd;
    const auto path = std::filesystem::temp_directory_path() / ("noroot-test-" + std::to_string(rd()) + ".root");
    {
        noroot::File file(path.string());
        file.Mkdir("Metadata").Write(noroot::TParameter<std::int64_t>("RawEntries", 7));
        file.Mkdir("Metadata").Write(noroot::TNamed("OS.name", "macOS"));
    }
    reader::File f(path);
    std::filesystem::remove(path);
    const auto list = f.Payload(f.ReadKey(static_cast<std::size_t>(f.ReadHeader().seek_info)));
    const std::string bytes(list.begin(), list.end());
    CHECK(bytes.find("TParameter<Long64_t>") != std::string::npos);
    CHECK(bytes.find("TNamed") != std::string::npos);
    const auto keys = f.Keys(f.Subdirectory(f.Keys(f.TopDirectory()).at(0)));
    REQUIRE(keys.size() == 2);
    CHECK(keys[0].classname == "TParameter<Long64_t>");
    CHECK(keys[1].classname == "TNamed");
    CHECK(keys[1].title == "macOS");
}
