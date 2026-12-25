/*!
 * \file Histogram.h
 * \brief ROOT-compatible 1D, 2D and 3D histograms (TH1x, TH2x, TH3x with x = D, F or I).
 */

#ifndef NOROOTO_HISTOGRAM_H
#define NOROOTO_HISTOGRAM_H

#include "norooto/Object.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace norooto {

//! Drawing attributes of an axis (ROOT's TAttAxis). Defaults match ROOT's.
struct AxisStyle {
    std::int32_t ndivisions = 510;
    std::int16_t axis_color = 1;
    std::int16_t label_color = 1;
    std::int16_t label_font = 42;
    float label_offset = 0.005f;
    float label_size = 0.035f;
    float tick_length = 0.03f;
    float title_offset = 1.0f;
    float title_size = 0.035f;
    std::int16_t title_color = 1;
    std::int16_t title_font = 42;
};

//! A histogram axis (ROOT's TAxis), with fixed or variable bin widths.
struct Axis {
    //! A single bin on [0, 1): the default of unused axes.
    Axis() = default;

    //! Fixed-width bins.
    Axis(int nbins, double min, double max, std::string title = "");

    //! Variable-width bins given by nbins+1 increasing edges.
    explicit Axis(std::vector<double> edges, std::string title = "");

    int nbins = 1;
    double min = 0.;
    double max = 1.;
    std::vector<double> edges; //!< Empty for fixed-width bins.
    std::string title;
    AxisStyle style;
};

//! Line, fill and marker attributes (TAttLine, TAttFill, TAttMarker). Defaults match ROOT's histograms.
struct Attributes {
    std::int16_t line_color = 602;
    std::int16_t line_style = 1;
    std::int16_t line_width = 1;
    std::int16_t fill_color = 0;
    std::int16_t fill_style = 1001;
    std::int16_t marker_color = 1;
    std::int16_t marker_style = 1;
    float marker_size = 1.0f;
};

//! Running sums ROOT keeps for mean and RMS. Leave at zero to let ROOT compute them from the bins.
struct Statistics {
    double tsumw = 0.;
    double tsumw2 = 0.;
    double tsumwx = 0.;
    double tsumwx2 = 0.;
    double tsumwy = 0.;
    double tsumwy2 = 0.;
    double tsumwxy = 0.;
    double tsumwz = 0.;
    double tsumwz2 = 0.;
    double tsumwxz = 0.;
    double tsumwyz = 0.;
};

//! Members shared by all histograms (ROOT's TH1).
class HistogramBase : public Object {
    friend class TGraph;

public:
    [[nodiscard]] std::string GetName() const override { return name_; }
    [[nodiscard]] std::string GetTitle() const override { return title_; }
    void SetName(std::string name) { name_ = std::move(name); }
    void SetTitle(std::string title) { title_ = std::move(title); }

    [[nodiscard]] int GetDimension() const { return dimension_; }

    Axis &XAxis() { return axes_[0]; }
    Axis &YAxis() { return axes_[1]; }
    Axis &ZAxis() { return axes_[2]; }
    [[nodiscard]] const Axis &XAxis() const { return axes_[0]; }
    [[nodiscard]] const Axis &YAxis() const { return axes_[1]; }
    [[nodiscard]] const Axis &ZAxis() const { return axes_[2]; }

    //! Number of bins including under- and overflow on every axis.
    [[nodiscard]] std::size_t GetNcells() const;

    double entries = 0.;
    Statistics stats;
    double maximum = -1111.; //!< -1111 means automatic.
    double minimum = -1111.; //!< -1111 means automatic.
    double norm_factor = 0.;
    std::string option;           //!< Default draw option, e.g. "colz".
    std::vector<double> contour;  //!< Contour levels; all zero lets ROOT pick them when drawing.
    std::vector<double> sumw2;    //!< Per-bin sum of squared weights; empty if not tracked.
    Attributes attributes;
    std::int16_t bar_offset = 0;
    std::int16_t bar_width = 1000;

protected:
    //! Like ROOT, sets the y axis title offset to 0 (automatic); change it afterwards if needed.
    HistogramBase(int dimension, std::string name, std::string title, Axis x, Axis y, Axis z);

    //! Write the TH1 part of the object.
    void StreamTH1(detail::Buffer &buffer) const;

    //! Validate axes and other sizes before writing.
    void Check(std::size_t contents_size) const;
    // Throw std::invalid_argument unless there is one bin per cell.
    void CheckSize(std::size_t contents_size) const;

    std::string name_;
    std::string title_;
    int dimension_;
    bool graph_frame_ = false; // set by TGraph for the histogram that holds its axes
    std::array<Axis, 3> axes_;
};

namespace detail {
template <typename T> struct HistogramTraits;
template <> struct HistogramTraits<double> { static constexpr char suffix = 'D'; };
template <> struct HistogramTraits<float> { static constexpr char suffix = 'F'; };
template <> struct HistogramTraits<std::int32_t> { static constexpr char suffix = 'I'; };
} // namespace detail

//! 1D histogram, written as TH1D, TH1F or TH1I.
/*! Bin 0 is the underflow bin and bin nbins+1 the overflow bin, as in ROOT. */
template <typename T>
class H1 : public HistogramBase {
public:
    using value_type = T;

    H1(std::string name, std::string title, Axis x);

    //! With the given bins, in the order Contents() has them; one per cell, or this throws std::invalid_argument.
    /*! Lets a caller fill a buffer of its own and move it in (and out again with Contents()). */
    H1(std::string name, std::string title, Axis x, std::vector<T> contents);

    [[nodiscard]] std::string ClassName() const override;

    [[nodiscard]] std::size_t Index(int x) const { return static_cast<std::size_t>(x); }
    T &At(int x) { return contents_.at(Index(x)); }
    [[nodiscard]] const T &At(int x) const { return contents_.at(Index(x)); }

    //! All bins in ROOT's order, under- and overflow included.
    std::vector<T> &Contents() { return contents_; }
    [[nodiscard]] const std::vector<T> &Contents() const { return contents_; }

private:
    void Stream(detail::Buffer &buffer) const override;

    std::vector<T> contents_;
};

//! 2D histogram, written as TH2D, TH2F or TH2I.
template <typename T>
class H2 : public HistogramBase {
public:
    using value_type = T;

    H2(std::string name, std::string title, Axis x, Axis y);

    //! With the given bins, in the order Contents() has them; one per cell, or this throws std::invalid_argument.
    /*! Lets a caller fill a buffer of its own and move it in (and out again with Contents()). */
    H2(std::string name, std::string title, Axis x, Axis y, std::vector<T> contents);

    [[nodiscard]] std::string ClassName() const override;

    [[nodiscard]] std::size_t Index(int x, int y) const
    {
        return static_cast<std::size_t>(x) + static_cast<std::size_t>(axes_[0].nbins + 2) * static_cast<std::size_t>(y);
    }
    T &At(int x, int y) { return contents_.at(Index(x, y)); }
    [[nodiscard]] const T &At(int x, int y) const { return contents_.at(Index(x, y)); }

    //! All bins in ROOT's order (x fastest), under- and overflow included.
    std::vector<T> &Contents() { return contents_; }
    [[nodiscard]] const std::vector<T> &Contents() const { return contents_; }

    double scale_factor = 1.; //!< TH2::fScalefactor

private:
    void Stream(detail::Buffer &buffer) const override;

    std::vector<T> contents_;
};

//! 3D histogram, written as TH3D, TH3F or TH3I.
template <typename T>
class H3 : public HistogramBase {
public:
    using value_type = T;

    H3(std::string name, std::string title, Axis x, Axis y, Axis z);

    //! With the given bins, in the order Contents() has them; one per cell, or this throws std::invalid_argument.
    /*! Lets a caller fill a buffer of its own and move it in (and out again with Contents()). */
    H3(std::string name, std::string title, Axis x, Axis y, Axis z, std::vector<T> contents);

    [[nodiscard]] std::string ClassName() const override;

    [[nodiscard]] std::size_t Index(int x, int y, int z) const
    {
        const auto nx = static_cast<std::size_t>(axes_[0].nbins + 2);
        const auto ny = static_cast<std::size_t>(axes_[1].nbins + 2);
        return static_cast<std::size_t>(x) + nx * (static_cast<std::size_t>(y) + ny * static_cast<std::size_t>(z));
    }
    T &At(int x, int y, int z) { return contents_.at(Index(x, y, z)); }
    [[nodiscard]] const T &At(int x, int y, int z) const { return contents_.at(Index(x, y, z)); }

    //! All bins in ROOT's order (x fastest, then y), under- and overflow included.
    std::vector<T> &Contents() { return contents_; }
    [[nodiscard]] const std::vector<T> &Contents() const { return contents_; }

private:
    void Stream(detail::Buffer &buffer) const override;

    std::vector<T> contents_;
};

//! How ROOT works out the error of a profile's bins (ROOT's EErrorType).
enum class ProfileErrors : std::int32_t {
    kMean = 0,    //!< Error of the mean: spread / sqrt(entries) (ROOT's default).
    kSpread = 1,  //!< Spread of y (option "s").
    kSpreadI = 2, //!< As kMean, but 1/sqrt(12 N) where the spread is 0, for integer y (option "i").
    kSpreadG = 3, //!< 1/sqrt(sum of weights) (option "g").
};

//! Profile histogram (ROOT's TProfile): the mean of y, and its spread, in bins of x.
/*!
 * As in ROOT, a bin holds sums over the values y with weights w (1 if there are none):
 *  - At(bin), Contents(): the sum of w*y, so ROOT shows At(bin) / bin_entries[bin];
 *  - sumw2[bin]: the sum of w*y*y;
 *  - bin_entries[bin]: the sum of w;
 *  - bin_sumw2[bin]: the sum of w*w; leave empty without weights.
 *
 * Bin 0 is the underflow bin and bin nbins+1 the overflow bin. stats.tsumwy and
 * stats.tsumwy2 are written too. All the vectors must have one value per bin when the
 * profile is written, or that throws std::invalid_argument.
 */
class TProfile : public HistogramBase {
public:
    TProfile(std::string name, std::string title, Axis x);

    [[nodiscard]] std::string ClassName() const override { return "TProfile"; }

    double &At(int x) { return contents_.at(static_cast<std::size_t>(x)); }
    [[nodiscard]] const double &At(int x) const { return contents_.at(static_cast<std::size_t>(x)); }

    //! The sum of w*y in every bin, under- and overflow included.
    std::vector<double> &Contents() { return contents_; }
    [[nodiscard]] const std::vector<double> &Contents() const { return contents_; }

    std::vector<double> bin_entries; //!< Sum of w in every bin.
    std::vector<double> bin_sumw2;   //!< Sum of w*w in every bin; empty if there are no weights.
    ProfileErrors error_mode = ProfileErrors::kMean;
    double y_min = 0.; //!< Range of y accepted when filling in ROOT; no limits if y_min == y_max.
    double y_max = 0.;

private:
    void Stream(detail::Buffer &buffer) const override;

    std::vector<double> contents_;
};

using TH1D = H1<double>;
using TH1F = H1<float>;
using TH1I = H1<std::int32_t>;
using TH2D = H2<double>;
using TH2F = H2<float>;
using TH2I = H2<std::int32_t>;
using TH3D = H3<double>;
using TH3F = H3<float>;
using TH3I = H3<std::int32_t>;

extern template class H1<double>;
extern template class H1<float>;
extern template class H1<std::int32_t>;
extern template class H2<double>;
extern template class H2<float>;
extern template class H2<std::int32_t>;
extern template class H3<double>;
extern template class H3<float>;
extern template class H3<std::int32_t>;

} // namespace norooto

#endif // NOROOTO_HISTOGRAM_H
