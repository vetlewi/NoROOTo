#include <doctest/doctest.h>
#include <noroot/Buffer.h>
#include <noroot/Histogram.h>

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

} // namespace

TEST_CASE("Histograms have ROOT class names")
{
    CHECK(noroot::TH1D("a", "", {1, 0., 1.}).ClassName() == "TH1D");
    CHECK(noroot::TH1F("a", "", {1, 0., 1.}).ClassName() == "TH1F");
    CHECK(noroot::TH1I("a", "", {1, 0., 1.}).ClassName() == "TH1I");
    CHECK(noroot::TH2F("a", "", {1, 0., 1.}, {1, 0., 1.}).ClassName() == "TH2F");
    CHECK(noroot::TH3I("a", "", {1, 0., 1.}, {1, 0., 1.}, {1, 0., 1.}).ClassName() == "TH3I");
}

TEST_CASE("Bins are laid out as in ROOT")
{
    noroot::TH2D h("h", "", {3, 0., 3.}, {4, 0., 4.});
    CHECK(h.Contents().size() == 5 * 6);
    CHECK(h.GetNcells() == 30);
    CHECK(h.Index(2, 3) == 2 + 5 * 3);

    noroot::TH3D c("c", "", {2, 0., 2.}, {3, 0., 3.}, {4, 0., 4.});
    CHECK(c.Contents().size() == 4 * 5 * 6);
    CHECK(c.Index(1, 2, 3) == 1 + 4 * (2 + 5 * 3));
    CHECK_THROWS_AS(c.At(4, 5, 6), std::out_of_range);
}

TEST_CASE("Invalid histograms are rejected")
{
    CHECK_THROWS_AS(noroot::TH1D("h", "", {0, 0., 1.}), std::invalid_argument);
    CHECK_NOTHROW(noroot::TH1D("h", "", {5, 1., 1.})); // ROOT accepts it too
    CHECK_THROWS_AS(noroot::TH1D("h", "", {5, 0., std::numeric_limits<double>::infinity()}), std::invalid_argument);
    CHECK_THROWS_AS(noroot::TH1D("h", "", {5, std::numeric_limits<double>::quiet_NaN(), 1.}), std::invalid_argument);
    CHECK_THROWS_AS(noroot::Axis(std::vector<double>{1.}), std::invalid_argument);
    CHECK_THROWS_AS(noroot::TH1D("h", "", noroot::Axis(std::vector<double>{0., 2., 1.})), std::invalid_argument);

    noroot::Axis edges(std::vector<double>{0., 1., 2.});
    edges.nbins = 3; // edges no longer nbins+1
    CHECK_THROWS_AS(noroot::TH1D("h", "", edges), std::invalid_argument);

    // 2002^3 cells is more than ROOT's 32-bit bin numbers hold; rejected before any allocation.
    CHECK_THROWS_AS(noroot::TH3D("h", "", {2000, 0., 1.}, {2000, 0., 1.}, {2000, 0., 1.}), std::length_error);

    noroot::TH1D h("h", "", {5, 0., 1.});
    h.Contents().pop_back();
    CHECK_THROWS_AS(Serialize(h), std::invalid_argument);

    noroot::TH1D w("w", "", {5, 0., 1.});
    w.sumw2.resize(3);
    CHECK_THROWS_AS(Serialize(w), std::invalid_argument);
}

// The expected bytes were written by ROOT itself (see tools/make_golden.C).
TEST_CASE("Histograms serialize exactly as ROOT does")
{
    SUBCASE("TH1D")
    {
        noroot::TH1D h("h1", "title one", {10, 0., 10., "x [keV]"});
        for (int i = 0; i < 12; ++i)
            h.At(i) = i * 1.5;
        h.entries = 42;
        CHECK(Serialize(h) == golden::h1);
    }
    SUBCASE("TH1I with under- and overflow")
    {
        noroot::TH1I h("h1i", "integers", {4, -2., 2.});
        h.At(0) = 3;
        h.At(5) = 9;
        h.entries = 12;
        CHECK(Serialize(h) == golden::h1i);
    }
    SUBCASE("TH1F with variable bins")
    {
        noroot::TH1F h("h1v", "variable", noroot::Axis(std::vector<double>{0., 1., 3., 7.}));
        h.At(2) = 2.5f;
        h.entries = 1;
        CHECK(Serialize(h) == golden::h1v);
    }
    SUBCASE("TH2F with draw option and contours")
    {
        noroot::TH2F h("h2", "matrix", {3, 0., 3.}, {4, -1., 1.});
        h.option = "colz";
        h.contour.assign(64, 0.);
        h.YAxis().style.title_offset = 1.3f;
        h.At(2, 3) = 7;
        h.entries = 7;
        CHECK(Serialize(h) == golden::h2);
    }
    SUBCASE("TH3D")
    {
        noroot::TH3D h("h3", "cube", {2, 0., 2.}, {2, 0., 2.}, {3, 0., 3.});
        h.At(1, 2, 3) = 5;
        h.entries = 5;
        CHECK(Serialize(h) == golden::h3);
    }
}

TEST_CASE("Histograms can be built from their bins")
{
    SUBCASE("TH1D")
    {
        std::vector<double> bins(12);
        for (int i = 0; i < 12; ++i)
            bins[i] = i * 1.5;
        noroot::TH1D h("h1", "title one", {10, 0., 10., "x [keV]"}, bins);
        h.entries = 42;
        CHECK(Serialize(h) == golden::h1);
    }
    SUBCASE("TH2F")
    {
        std::vector<float> bins(5 * 6, 0.f);
        bins[2 + 5 * 3] = 7;
        noroot::TH2F h("h2", "matrix", {3, 0., 3.}, {4, -1., 1.}, bins);
        h.option = "colz";
        h.contour.assign(64, 0.);
        h.YAxis().style.title_offset = 1.3f;
        h.entries = 7;
        CHECK(Serialize(h) == golden::h2);
    }
    SUBCASE("TH3D, and its bins moved out again")
    {
        std::vector<double> bins(4 * 4 * 5, 0.);
        bins[1 + 4 * (2 + 4 * 3)] = 5;
        const double *storage = bins.data();
        noroot::TH3D h("h3", "cube", {2, 0., 2.}, {2, 0., 2.}, {3, 0., 3.}, std::move(bins));
        h.entries = 5;
        CHECK(Serialize(h) == golden::h3);
        std::vector<double> back = std::move(h.Contents());
        CHECK(back.data() == storage); // moved, not copied
    }
    SUBCASE("The wrong number of bins is rejected")
    {
        CHECK_THROWS_AS(noroot::TH1D("h", "", {10, 0., 10.}, std::vector<double>(11)), std::invalid_argument);
        CHECK_THROWS_AS(noroot::TH2D("h", "", {3, 0., 3.}, {4, 0., 4.}, std::vector<double>(5 * 6 + 1)),
                        std::invalid_argument);
        CHECK_THROWS_AS(noroot::TH3I("h", "", {1, 0., 1.}, {1, 0., 1.}, {1, 0., 1.}, std::vector<std::int32_t>(26)),
                        std::invalid_argument);
    }
}
