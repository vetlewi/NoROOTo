#include <doctest/doctest.h>
#include <norooto/Histogram.h>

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

} // namespace

TEST_CASE("Histograms have ROOT class names")
{
    CHECK(norooto::TH1D("a", "", {1, 0., 1.}).ClassName() == "TH1D");
    CHECK(norooto::TH1F("a", "", {1, 0., 1.}).ClassName() == "TH1F");
    CHECK(norooto::TH1I("a", "", {1, 0., 1.}).ClassName() == "TH1I");
    CHECK(norooto::TH2F("a", "", {1, 0., 1.}, {1, 0., 1.}).ClassName() == "TH2F");
    CHECK(norooto::TH3I("a", "", {1, 0., 1.}, {1, 0., 1.}, {1, 0., 1.}).ClassName() == "TH3I");
}

TEST_CASE("Bins are laid out as in ROOT")
{
    norooto::TH2D h("h", "", {3, 0., 3.}, {4, 0., 4.});
    CHECK(h.Contents().size() == 5 * 6);
    CHECK(h.GetNcells() == 30);
    CHECK(h.Index(2, 3) == 2 + 5 * 3);

    norooto::TH3D c("c", "", {2, 0., 2.}, {3, 0., 3.}, {4, 0., 4.});
    CHECK(c.Contents().size() == 4 * 5 * 6);
    CHECK(c.Index(1, 2, 3) == 1 + 4 * (2 + 5 * 3));
    CHECK_THROWS_AS(c.At(4, 5, 6), std::out_of_range);
}

TEST_CASE("Invalid histograms are rejected")
{
    CHECK_THROWS_AS(norooto::TH1D("h", "", {0, 0., 1.}), std::invalid_argument);
    CHECK_NOTHROW(norooto::TH1D("h", "", {5, 1., 1.})); // ROOT accepts it too
    CHECK_THROWS_AS(norooto::TH1D("h", "", {5, 0., std::numeric_limits<double>::infinity()}), std::invalid_argument);
    CHECK_THROWS_AS(norooto::TH1D("h", "", {5, std::numeric_limits<double>::quiet_NaN(), 1.}), std::invalid_argument);
    CHECK_THROWS_AS(norooto::Axis(std::vector<double>{1.}), std::invalid_argument);
    CHECK_THROWS_AS(norooto::TH1D("h", "", norooto::Axis(std::vector<double>{0., 2., 1.})), std::invalid_argument);

    norooto::Axis edges(std::vector<double>{0., 1., 2.});
    edges.nbins = 3; // edges no longer nbins+1
    CHECK_THROWS_AS(norooto::TH1D("h", "", edges), std::invalid_argument);

    // 2002^3 cells is more than ROOT's 32-bit bin numbers hold; rejected before any allocation.
    CHECK_THROWS_AS(norooto::TH3D("h", "", {2000, 0., 1.}, {2000, 0., 1.}, {2000, 0., 1.}), std::length_error);

    norooto::TH1D h("h", "", {5, 0., 1.});
    h.Contents().pop_back();
    CHECK_THROWS_AS(Serialize(h), std::invalid_argument);

    norooto::TH1D w("w", "", {5, 0., 1.});
    w.sumw2.resize(3);
    CHECK_THROWS_AS(Serialize(w), std::invalid_argument);
}

// The expected bytes were written by ROOT itself (see tools/make_golden.C).
TEST_CASE("Histograms serialize exactly as ROOT does")
{
    SUBCASE("TH1D")
    {
        norooto::TH1D h("h1", "title one", {10, 0., 10., "x [keV]"});
        for (int i = 0; i < 12; ++i)
            h.At(i) = i * 1.5;
        h.entries = 42;
        CHECK(Serialize(h) == golden::h1);
    }
    SUBCASE("TH1I with under- and overflow")
    {
        norooto::TH1I h("h1i", "integers", {4, -2., 2.});
        h.At(0) = 3;
        h.At(5) = 9;
        h.entries = 12;
        CHECK(Serialize(h) == golden::h1i);
    }
    SUBCASE("TH1F with variable bins")
    {
        norooto::TH1F h("h1v", "variable", norooto::Axis(std::vector<double>{0., 1., 3., 7.}));
        h.At(2) = 2.5f;
        h.entries = 1;
        CHECK(Serialize(h) == golden::h1v);
    }
    SUBCASE("TH2F with draw option and contours")
    {
        norooto::TH2F h("h2", "matrix", {3, 0., 3.}, {4, -1., 1.});
        h.option = "colz";
        h.contour.assign(64, 0.);
        h.YAxis().style.title_offset = 1.3f;
        h.At(2, 3) = 7;
        h.entries = 7;
        CHECK(Serialize(h) == golden::h2);
    }
    SUBCASE("TH3D")
    {
        norooto::TH3D h("h3", "cube", {2, 0., 2.}, {2, 0., 2.}, {3, 0., 3.});
        h.At(1, 2, 3) = 5;
        h.entries = 5;
        CHECK(Serialize(h) == golden::h3);
    }
}

TEST_CASE("Profiles serialize exactly as ROOT does")
{
    // The sums ROOT keeps when TProfile::Fill(x, y, w) is called.
    const auto fill = [](norooto::TProfile &p, int bin, double x, double y, double w) {
        const auto i = static_cast<std::size_t>(bin);
        p.At(bin) += w * y;
        p.sumw2[i] += w * y * y;
        p.bin_entries[i] += w;
        if (!p.bin_sumw2.empty())
            p.bin_sumw2[i] += w * w;
        p.entries += 1;
        if (bin == 0 || bin == p.XAxis().nbins + 1)
            return;
        p.stats.tsumw += w;
        p.stats.tsumw2 += w * w;
        p.stats.tsumwx += w * x;
        p.stats.tsumwx2 += w * x * x;
        p.stats.tsumwy += w * y;
        p.stats.tsumwy2 += w * y * y;
    };
    SUBCASE("With under- and overflow")
    {
        norooto::TProfile p("profile", "a profile", {4, 0., 4., "x"});
        CHECK(p.ClassName() == "TProfile");
        p.YAxis().title = "y";
        fill(p, 1, 0.5, 1., 1.);
        fill(p, 1, 0.5, 3., 1.);
        fill(p, 2, 1.5, 2., 1.);
        fill(p, 0, -1., 7., 1.);
        fill(p, 5, 9., 5., 1.);
        // bin_sumw2 stays empty: ROOT makes it only when a weight is not 1.
        CHECK(Serialize(p) == golden::profile);
    }
    SUBCASE("With weights, limits in y and variable bins")
    {
        norooto::TProfile p("profile_w", "with weights", norooto::Axis(std::vector<double>{0., 1., 3., 7.}));
        p.bin_sumw2.resize(p.GetNcells());
        p.error_mode = norooto::ProfileErrors::kSpread;
        p.y_min = -1.;
        p.y_max = 5.;
        fill(p, 1, 0.5, 2., 3.);
        fill(p, 2, 2., 4., 0.5);
        CHECK(Serialize(p) == golden::profile_w);
    }
}

TEST_CASE("Invalid profiles are rejected")
{
    norooto::TProfile p("p", "", {4, 0., 4.});
    CHECK_NOTHROW(Serialize(p));
    p.bin_sumw2.resize(3);
    CHECK_THROWS_AS(Serialize(p), std::invalid_argument);
    p.bin_sumw2.clear();
    p.bin_entries.pop_back();
    CHECK_THROWS_AS(Serialize(p), std::invalid_argument);
    p.bin_entries.resize(p.GetNcells());
    p.sumw2.clear();
    CHECK_THROWS_AS(Serialize(p), std::invalid_argument);
}

TEST_CASE("Histograms can be built from their bins")
{
    SUBCASE("TH1D")
    {
        std::vector<double> bins(12);
        for (int i = 0; i < 12; ++i)
            bins[i] = i * 1.5;
        norooto::TH1D h("h1", "title one", {10, 0., 10., "x [keV]"}, bins);
        h.entries = 42;
        CHECK(Serialize(h) == golden::h1);
    }
    SUBCASE("TH2F")
    {
        std::vector<float> bins(5 * 6, 0.f);
        bins[2 + 5 * 3] = 7;
        norooto::TH2F h("h2", "matrix", {3, 0., 3.}, {4, -1., 1.}, bins);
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
        norooto::TH3D h("h3", "cube", {2, 0., 2.}, {2, 0., 2.}, {3, 0., 3.}, std::move(bins));
        h.entries = 5;
        CHECK(Serialize(h) == golden::h3);
        std::vector<double> back = std::move(h.Contents());
        CHECK(back.data() == storage); // moved, not copied
    }
    SUBCASE("The wrong number of bins is rejected")
    {
        CHECK_THROWS_AS(norooto::TH1D("h", "", {10, 0., 10.}, std::vector<double>(11)), std::invalid_argument);
        CHECK_THROWS_AS(norooto::TH2D("h", "", {3, 0., 3.}, {4, 0., 4.}, std::vector<double>(5 * 6 + 1)),
                        std::invalid_argument);
        CHECK_THROWS_AS(norooto::TH3I("h", "", {1, 0., 1.}, {1, 0., 1.}, {1, 0., 1.}, std::vector<std::int32_t>(26)),
                        std::invalid_argument);
    }
}
