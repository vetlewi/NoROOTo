#include <doctest/doctest.h>
#include <noroot/Buffer.h>
#include <noroot/Graph.h>

#include "GoldenData.h"

#include <limits>
#include <stdexcept>

namespace {

std::vector<std::uint8_t> Serialize(const noroot::Object &object)
{
    noroot::Buffer b;
    object.Stream(b);
    return b.Data();
}

const std::vector<double> kX = {1., 2., 4., 8.};
const std::vector<double> kY = {-3., 0.5, 2., 1e3};

} // namespace

// The expected bytes were written by ROOT itself (see tools/make_golden.C).
TEST_CASE("Graphs serialize exactly as ROOT does")
{
    SUBCASE("Points only")
    {
        noroot::TGraph g("graph", "points", kX, kY);
        CHECK(g.ClassName() == "TGraph");
        CHECK(g.GetN() == 4);
        CHECK(Serialize(g) == golden::graph);
    }
    SUBCASE("Points added one by one")
    {
        noroot::TGraph g("graph", "points");
        for (std::size_t i = 0; i < kX.size(); ++i)
            g.AddPoint(kX[i], kY[i]);
        CHECK(Serialize(g) == golden::graph);
    }
    SUBCASE("Axis titles and attributes")
    {
        noroot::TGraph g("graph_axes", "with axes", kX, kY, "E [keV]", "#rho");
        g.attributes.line_color = 2;
        g.attributes.marker_style = 20;
        g.option = "alp";
        CHECK(Serialize(g) == golden::graph_axes);
    }
    SUBCASE("More than 100 points, none above x = 0, and a set minimum")
    {
        noroot::TGraph g("graph_minimum", "");
        for (int i = 0; i < 150; ++i)
            g.AddPoint(i - 149., 1. + i);
        g.minimum = 0.5;
        CHECK(Serialize(g) == golden::graph_minimum);
    }
    SUBCASE("No points")
    {
        CHECK(Serialize(noroot::TGraph("graph_empty", "empty", {}, {}, "x", "y")) == golden::graph_empty);
    }
}

TEST_CASE("Points that are not finite do not affect the axes")
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    noroot::TGraph g("g", "", {1., 2., 3.}, {nan, inf, 1.}, "x");
    CHECK_NOTHROW(Serialize(g));
    CHECK_NOTHROW(Serialize(noroot::TGraph("g", "", {nan}, {-inf}, "x")));
}

TEST_CASE("Invalid graphs are rejected")
{
    CHECK_THROWS_AS(noroot::TGraph("g", "", {1., 2.}, {1.}), std::invalid_argument);
    noroot::TGraph g("g", "", kX, kY);
    g.y.pop_back();
    CHECK_THROWS_AS(Serialize(g), std::invalid_argument);
}
