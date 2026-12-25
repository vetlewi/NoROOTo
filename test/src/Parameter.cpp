#include <doctest/doctest.h>
#include <norooto/NoROOTo.h>

#include "Buffer.h"
#include "GoldenData.h"
#include "Reader.h"

#include <filesystem>
#include <random>
#include <string>

namespace {

std::vector<std::uint8_t> Serialize(const norooto::Object &object)
{
    norooto::Buffer b;
    norooto::detail::ObjectAccess::Stream(object, b);
    return b.Data();
}

} // namespace

TEST_CASE("TNamed and TParameter have ROOT class names")
{
    CHECK(norooto::TNamed("a", "b").ClassName() == "TNamed");
    CHECK(norooto::TParameter<std::int64_t>("a", 1).ClassName() == "TParameter<Long64_t>");
    CHECK(norooto::TParameter("a", 1).ClassName() == "TParameter<int>");
    CHECK(norooto::TParameter("a", 1.).ClassName() == "TParameter<double>");
    CHECK(norooto::TParameter("a", 1.f).ClassName() == "TParameter<float>");
    CHECK(norooto::TParameter("a", true).ClassName() == "TParameter<bool>");
    CHECK(norooto::TParameter("a", 1).GetTitle().empty());
}

// The expected bytes were written by ROOT itself (see tools/make_golden.C).
TEST_CASE("TNamed and TParameter serialize exactly as ROOT does")
{
    CHECK(Serialize(norooto::TNamed("named", "a title")) == golden::named);
    CHECK(Serialize(norooto::TParameter<std::int64_t>("param_l", -1234567890123LL)) == golden::param_l);
    CHECK(Serialize(norooto::TParameter("param_i", 42)) == golden::param_i);
    CHECK(Serialize(norooto::TParameter("param_d", 2.5)) == golden::param_d);
    CHECK(Serialize(norooto::TParameter("param_f", 0.5f)) == golden::param_f);
    CHECK(Serialize(norooto::TParameter("param_b", true)) == golden::param_b);
}

TEST_CASE("Names and titles can be changed")
{
    norooto::TNamed named("", "");
    named.SetName("named");
    named.SetTitle("a title");
    CHECK(named.GetName() == "named");
    CHECK(named.GetTitle() == "a title");
    CHECK(Serialize(named) == golden::named);

    norooto::TParameter parameter("", 0);
    parameter.SetName("param_i");
    parameter.value = 42;
    CHECK(Serialize(parameter) == golden::param_i);

    norooto::TGraph graph("", "", {1., 2., 4., 8.}, {-3., 0.5, 2., 1e3});
    graph.SetName("graph");
    graph.SetTitle("points");
    CHECK(Serialize(graph) == golden::graph);
}

TEST_CASE("A file of parameters describes them in its StreamerInfo")
{
    std::random_device rd;
    const auto path = std::filesystem::temp_directory_path() / ("norooto-test-" + std::to_string(rd()) + ".root");
    {
        norooto::File file(path.string());
        file.Mkdir("Metadata").Write(norooto::TParameter<std::int64_t>("RawEntries", 7));
        file.Mkdir("Metadata").Write(norooto::TNamed("OS.name", "macOS"));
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
