#include <doctest/doctest.h>
#include <norooto/Graph.h>

#include "Buffer.h"
#include "GoldenData.h"

#include <limits>
#include <stdexcept>

namespace {

std::vector<std::uint8_t> Serialize(const norooto::Object &object)
{
    norooto::Buffer b;
    norooto::detail::ObjectAccess::Stream(object, b);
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
        norooto::TGraph g("graph", "points", kX, kY);
        CHECK(g.ClassName() == "TGraph");
        CHECK(g.GetN() == 4);
        CHECK(Serialize(g) == golden::graph);
    }
    SUBCASE("Points added one by one")
    {
        norooto::TGraph g("graph", "points");
        for (std::size_t i = 0; i < kX.size(); ++i)
            g.AddPoint(kX[i], kY[i]);
        CHECK(Serialize(g) == golden::graph);
    }
    SUBCASE("Axis titles and attributes")
    {
        norooto::TGraph g("graph_axes", "with axes", kX, kY, "E [keV]", "#rho");
        g.attributes.line_color = 2;
        g.attributes.marker_style = 20;
        g.option = "alp";
        CHECK(Serialize(g) == golden::graph_axes);
    }
    SUBCASE("More than 100 points, none above x = 0, and a set minimum")
    {
        norooto::TGraph g("graph_minimum", "");
        for (int i = 0; i < 150; ++i)
            g.AddPoint(i - 149., 1. + i);
        g.minimum = 0.5;
        CHECK(Serialize(g) == golden::graph_minimum);
    }
    SUBCASE("No points")
    {
        CHECK(Serialize(norooto::TGraph("graph_empty", "empty", {}, {}, "x", "y")) == golden::graph_empty);
    }
}

TEST_CASE("Graphs with errors serialize exactly as ROOT does")
{
    const std::vector<double> ex = {2., 0.1, 0.2, 3.};
    const std::vector<double> ey = {1., 0.25, 5., 100.};
    SUBCASE("Axes that make room for the error bars")
    {
        norooto::TGraphErrors g("graph_errors", "with errors", kX, kY, ex, ey, "E [keV]", "#rho");
        g.attributes.marker_style = 20;
        CHECK(g.ClassName() == "TGraphErrors");
        CHECK(Serialize(g) == golden::graph_errors);
    }
    SUBCASE("Points added one by one")
    {
        norooto::TGraphErrors g("graph_errors", "with errors");
        for (std::size_t i = 0; i < kX.size(); ++i)
            g.AddPoint(kX[i], kY[i], ex[i], ey[i]);
        g.x_title = "E [keV]";
        g.y_title = "#rho";
        g.attributes.marker_style = 20;
        CHECK(Serialize(g) == golden::graph_errors);
    }
    SUBCASE("Errors in y only")
    {
        CHECK(Serialize(norooto::TGraphErrors("graph_errors_y", "errors in y", kX, kY, {}, ey)) == golden::graph_errors_y);
    }
}

TEST_CASE("Graphs with asymmetric errors serialize exactly as ROOT does")
{
    const std::vector<double> ex = {2., 0.1, 0.2, 3.};
    const std::vector<double> ey = {1., 0.25, 5., 100.};
    const std::vector<double> low = {0.5, 0.3, 0.1, 4.};
    SUBCASE("Axes that make room for the error bars")
    {
        norooto::TGraphAsymmErrors g("graph_asymm", "asymmetric errors", kX, kY, low, ex, ey, low, "E [keV]", "#rho");
        CHECK(g.ClassName() == "TGraphAsymmErrors");
        CHECK(Serialize(g) == golden::graph_asymm);
    }
    SUBCASE("Points added one by one")
    {
        norooto::TGraphAsymmErrors g("graph_asymm", "asymmetric errors");
        for (std::size_t i = 0; i < kX.size(); ++i)
            g.AddPoint(kX[i], kY[i], low[i], ex[i], ey[i], low[i]);
        g.x_title = "E [keV]";
        g.y_title = "#rho";
        CHECK(Serialize(g) == golden::graph_asymm);
    }
    SUBCASE("Errors in y only")
    {
        norooto::TGraphAsymmErrors g("graph_asymm_y", "errors in y", kX, kY, {}, {}, low, ey);
        CHECK(Serialize(g) == golden::graph_asymm_y);
    }
    SUBCASE("The wrong number of errors is rejected")
    {
        CHECK_THROWS_AS(norooto::TGraphAsymmErrors("g", "", kX, kY, {1.}, {}, {}, {}), std::invalid_argument);
        norooto::TGraphAsymmErrors g("g", "", kX, kY, low, ex, ey, low, "x");
        for (auto *errors : {&g.ex_low, &g.ex_high, &g.ey_low, &g.ey_high}) {
            errors->pop_back();
            CHECK_THROWS_AS(Serialize(g), std::invalid_argument);
            errors->push_back(0.);
        }
        CHECK_NOTHROW(Serialize(g));
    }
}

TEST_CASE("Points that are not finite do not affect the axes")
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    norooto::TGraph g("g", "", {1., 2., 3.}, {nan, inf, 1.}, "x");
    CHECK_NOTHROW(Serialize(g));
    CHECK_NOTHROW(Serialize(norooto::TGraph("g", "", {nan}, {-inf}, "x")));
    CHECK_NOTHROW(Serialize(norooto::TGraphErrors("g", "", {1., 2.}, {1., 2.}, {nan, 0.}, {inf, 0.}, "x")));
}

TEST_CASE("Invalid graphs are rejected")
{
    CHECK_THROWS_AS(norooto::TGraph("g", "", {1., 2.}, {1.}), std::invalid_argument);
    norooto::TGraph g("g", "", kX, kY);
    g.y.pop_back();
    CHECK_THROWS_AS(Serialize(g), std::invalid_argument);

    CHECK_THROWS_AS(norooto::TGraphErrors("g", "", kX, kY, {1.}, {}), std::invalid_argument);
    CHECK_THROWS_AS(norooto::TGraphErrors("g", "", kX, kY, {}, {1.}), std::invalid_argument);
    norooto::TGraphErrors e("g", "", kX, kY, {}, {}, "x");
    e.ex.pop_back();
    CHECK_THROWS_AS(Serialize(e), std::invalid_argument);
    e.ex = kX;
    e.ey.clear();
    CHECK_THROWS_AS(Serialize(e), std::invalid_argument);
}
