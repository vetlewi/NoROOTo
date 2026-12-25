#include "norooto/Histogram.h"

#include "Buffer.h"

#include "Streamers.h"

#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>

namespace norooto {

namespace {

// TObject bits ROOT leaves set on objects it writes.
constexpr std::uint32_t kHistogramBits = 0x00000008; // kMustCleanup
constexpr std::uint32_t kGraphFrameBits = 0x00000200; // TH1::kNoStats
constexpr std::uint32_t kAxisBits = 0x00000000;
constexpr std::uint32_t kFunctionListBits = 0x00014000;
// The same for a histogram in a TGraph, which is not in a directory.
constexpr std::uint32_t kGraphFrameFunctionListBits = 0x00004000;

using detail::StreamTNamed;
using detail::StreamTObject;

void StreamTArrayD(Buffer &b, const std::vector<double> &v)
{
    b.WriteI32(static_cast<std::int32_t>(v.size()));
    b.WriteArray(v.data(), v.size());
}

void StreamAxis(Buffer &b, const char *name, const Axis &axis)
{
    const auto start = b.StartObject(10); // TAxis
    StreamTNamed(b, name, axis.title, kAxisBits);

    const auto att = b.StartObject(4); // TAttAxis
    const AxisStyle &s = axis.style;
    b.WriteI32(s.ndivisions);
    b.WriteI16(s.axis_color);
    b.WriteI16(s.label_color);
    b.WriteI16(s.label_font);
    b.WriteF32(s.label_offset);
    b.WriteF32(s.label_size);
    b.WriteF32(s.tick_length);
    b.WriteF32(s.title_offset);
    b.WriteF32(s.title_size);
    b.WriteI16(s.title_color);
    b.WriteI16(s.title_font);
    b.EndObject(att);

    b.WriteI32(axis.nbins);
    b.WriteF64(axis.min);
    b.WriteF64(axis.max);
    StreamTArrayD(b, axis.edges); // fXbins
    b.WriteI32(0);                // fFirst
    b.WriteI32(0);                // fLast
    b.WriteU16(0);                // fBits2
    b.WriteBool(false);           // fTimeDisplay
    b.WriteString("");            // fTimeFormat
    b.WriteObjectAny(nullptr);    // fLabels
    b.WriteObjectAny(nullptr);    // fModLabs
    b.EndObject(start);
}

template <typename T>
void StreamContents(Buffer &b, const std::vector<T> &contents)
{
    b.WriteI32(static_cast<std::int32_t>(contents.size()));
    b.WriteArray(contents.data(), contents.size());
}

void CheckAxis(const Axis &axis, const char *which)
{
    const std::string where = std::string("norooto: ") + which + "-axis: ";
    if (axis.nbins < 1)
        throw std::invalid_argument(where + "needs at least one bin");
    if (axis.edges.empty()) {
        // ROOT accepts min >= max (its histograms then set the range when filled),
        // and writes such an axis as it is.
        if (!std::isfinite(axis.min) || !std::isfinite(axis.max))
            throw std::invalid_argument(where + "edges must be finite");
        return;
    }
    if (axis.edges.size() != static_cast<std::size_t>(axis.nbins) + 1)
        throw std::invalid_argument(where + "needs nbins+1 edges");
    for (std::size_t i = 1; i < axis.edges.size(); ++i) {
        if (!(axis.edges[i - 1] < axis.edges[i]))
            throw std::invalid_argument(where + "edges must be increasing");
    }
}

} // namespace

// ########################################################################

Axis::Axis(int nbins_, double min_, double max_, std::string title_)
    : nbins(nbins_), min(min_), max(max_), title(std::move(title_))
{
}

Axis::Axis(std::vector<double> edges_, std::string title_)
    : edges(std::move(edges_)), title(std::move(title_))
{
    if (edges.size() < 2)
        throw std::invalid_argument("norooto::Axis: variable binning needs at least two edges");
    nbins = static_cast<int>(edges.size() - 1);
    min = edges.front();
    max = edges.back();
}

// ########################################################################

HistogramBase::HistogramBase(int dimension, std::string name, std::string title, Axis x, Axis y, Axis z)
    : name_(std::move(name)), title_(std::move(title)), dimension_(dimension),
      axes_{std::move(x), std::move(y), std::move(z)}
{
    // ROOT's default style gives the y axis an automatic title offset (0).
    axes_[1].style.title_offset = 0.f;
    for (int i = 0; i < dimension_; ++i)
        CheckAxis(axes_[i], i == 0 ? "x" : i == 1 ? "y" : "z");
    if (GetNcells() > static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max()))
        throw std::length_error("norooto: histogram '" + name_ + "' has more bins than ROOT supports");
}

std::size_t HistogramBase::GetNcells() const
{
    std::size_t n = 1;
    for (int i = 0; i < dimension_; ++i)
        n *= static_cast<std::size_t>(axes_[i].nbins) + 2;
    return n;
}

void HistogramBase::CheckSize(std::size_t contents_size) const
{
    if (contents_size != GetNcells())
        throw std::invalid_argument("norooto: histogram '" + name_ + "' was given " + std::to_string(contents_size) +
                                    " bins, expected " + std::to_string(GetNcells()));
}

void HistogramBase::Check(std::size_t contents_size) const
{
    for (int i = 0; i < dimension_; ++i)
        CheckAxis(axes_[i], i == 0 ? "x" : i == 1 ? "y" : "z");
    const std::size_t ncells = GetNcells();
    if (contents_size != ncells)
        throw std::invalid_argument("norooto: histogram '" + name_ + "' has " + std::to_string(contents_size) +
                                    " bins, expected " + std::to_string(ncells));
    if (!sumw2.empty() && sumw2.size() != ncells)
        throw std::invalid_argument("norooto: histogram '" + name_ + "' sumw2 must be empty or have one entry per bin");
}

void HistogramBase::StreamTH1(Buffer &b) const
{
    const auto start = b.StartObject(8); // TH1
    StreamTNamed(b, name_, title_, graph_frame_ ? kGraphFrameBits : kHistogramBits);
    detail::StreamAttributes(b, attributes);

    b.WriteI32(static_cast<std::int32_t>(GetNcells()));
    StreamAxis(b, "xaxis", axes_[0]);
    StreamAxis(b, "yaxis", axes_[1]);
    StreamAxis(b, "zaxis", axes_[2]);

    b.WriteI16(bar_offset);
    b.WriteI16(bar_width);
    b.WriteF64(entries);
    b.WriteF64(stats.tsumw);
    b.WriteF64(stats.tsumw2);
    b.WriteF64(stats.tsumwx);
    b.WriteF64(stats.tsumwx2);
    b.WriteF64(maximum);
    b.WriteF64(minimum);
    b.WriteF64(norm_factor);
    StreamTArrayD(b, contour);
    StreamTArrayD(b, sumw2);
    b.WriteString(option);

    const auto functions = b.StartObject(5); // TList fFunctions, always empty
    StreamTObject(b, graph_frame_ ? kGraphFrameFunctionListBits : kFunctionListBits);
    b.WriteString(""); // fName
    b.WriteI32(0);     // number of objects
    b.EndObject(functions);

    b.WriteI32(0); // fBufferSize
    b.WriteU8(0);  // fBuffer: no array
    b.WriteI32(0); // fBinStatErrOpt (kNormal)
    b.WriteI32(2); // fStatOverflows (kNeutral)
    b.EndObject(start);
}

// ########################################################################

template <typename T>
H1<T>::H1(std::string name, std::string title, Axis x)
    : HistogramBase(1, std::move(name), std::move(title), std::move(x), Axis(), Axis()), contents_(GetNcells(), T())
{
}

template <typename T>
H1<T>::H1(std::string name, std::string title, Axis x, std::vector<T> contents)
    : HistogramBase(1, std::move(name), std::move(title), std::move(x), Axis(), Axis()), contents_(std::move(contents))
{
    CheckSize(contents_.size());
}

template <typename T>
std::string H1<T>::ClassName() const
{
    return std::string("TH1") + detail::HistogramTraits<T>::suffix;
}

template <typename T>
void H1<T>::Stream(Buffer &b) const
{
    Check(contents_.size());
    b.Reserve(b.Size() + 1024 + sizeof(T) * contents_.size() + 8 * (sumw2.size() + contour.size()));
    const auto start = b.StartObject(3); // TH1x
    StreamTH1(b);
    StreamContents(b, contents_);
    b.EndObject(start);
}

template <typename T>
H2<T>::H2(std::string name, std::string title, Axis x, Axis y)
    : HistogramBase(2, std::move(name), std::move(title), std::move(x), std::move(y), Axis()), contents_(GetNcells(), T())
{
}

template <typename T>
H2<T>::H2(std::string name, std::string title, Axis x, Axis y, std::vector<T> contents)
    : HistogramBase(2, std::move(name), std::move(title), std::move(x), std::move(y), Axis()),
      contents_(std::move(contents))
{
    CheckSize(contents_.size());
}

template <typename T>
std::string H2<T>::ClassName() const
{
    return std::string("TH2") + detail::HistogramTraits<T>::suffix;
}

template <typename T>
void H2<T>::Stream(Buffer &b) const
{
    Check(contents_.size());
    b.Reserve(b.Size() + 1024 + sizeof(T) * contents_.size() + 8 * (sumw2.size() + contour.size()));
    const auto start = b.StartObject(4); // TH2x
    const auto th2 = b.StartObject(5);   // TH2
    StreamTH1(b);
    b.WriteF64(scale_factor);
    b.WriteF64(stats.tsumwy);
    b.WriteF64(stats.tsumwy2);
    b.WriteF64(stats.tsumwxy);
    b.EndObject(th2);
    StreamContents(b, contents_);
    b.EndObject(start);
}

template <typename T>
H3<T>::H3(std::string name, std::string title, Axis x, Axis y, Axis z)
    : HistogramBase(3, std::move(name), std::move(title), std::move(x), std::move(y), std::move(z)),
      contents_(GetNcells(), T())
{
}

template <typename T>
H3<T>::H3(std::string name, std::string title, Axis x, Axis y, Axis z, std::vector<T> contents)
    : HistogramBase(3, std::move(name), std::move(title), std::move(x), std::move(y), std::move(z)),
      contents_(std::move(contents))
{
    CheckSize(contents_.size());
}

template <typename T>
std::string H3<T>::ClassName() const
{
    return std::string("TH3") + detail::HistogramTraits<T>::suffix;
}

template <typename T>
void H3<T>::Stream(Buffer &b) const
{
    Check(contents_.size());
    b.Reserve(b.Size() + 1024 + sizeof(T) * contents_.size() + 8 * (sumw2.size() + contour.size()));
    const auto start = b.StartObject(4); // TH3x
    const auto th3 = b.StartObject(6);   // TH3
    StreamTH1(b);
    const auto att3d = b.StartObject(1); // TAtt3D, no members
    b.EndObject(att3d);
    b.WriteF64(stats.tsumwy);
    b.WriteF64(stats.tsumwy2);
    b.WriteF64(stats.tsumwxy);
    b.WriteF64(stats.tsumwz);
    b.WriteF64(stats.tsumwz2);
    b.WriteF64(stats.tsumwxz);
    b.WriteF64(stats.tsumwyz);
    b.EndObject(th3);
    StreamContents(b, contents_);
    b.EndObject(start);
}

// ########################################################################

TProfile::TProfile(std::string name, std::string title, Axis x)
    : HistogramBase(1, std::move(name), std::move(title), std::move(x), Axis(), Axis()), bin_entries(GetNcells()),
      contents_(GetNcells())
{
    sumw2.resize(GetNcells());
}

void TProfile::Stream(Buffer &b) const
{
    Check(contents_.size());
    const std::size_t ncells = GetNcells();
    if (sumw2.size() != ncells || bin_entries.size() != ncells || (!bin_sumw2.empty() && bin_sumw2.size() != ncells))
        throw std::invalid_argument("norooto: profile '" + name_ + "' sumw2 and bin_entries must have one entry per bin, " +
                                    "and bin_sumw2 too or be empty");
    b.Reserve(b.Size() + 1024 + 8 * (4 * ncells + contour.size()));
    const auto start = b.StartObject(7); // TProfile
    const auto th1d = b.StartObject(3);  // TH1D
    StreamTH1(b);
    StreamContents(b, contents_);
    b.EndObject(th1d);
    StreamTArrayD(b, bin_entries);
    b.WriteI32(static_cast<std::int32_t>(error_mode));
    b.WriteF64(y_min);
    b.WriteF64(y_max);
    b.WriteF64(stats.tsumwy);
    b.WriteF64(stats.tsumwy2);
    StreamTArrayD(b, bin_sumw2);
    b.EndObject(start);
}

template class H1<double>;
template class H1<float>;
template class H1<std::int32_t>;
template class H2<double>;
template class H2<float>;
template class H2<std::int32_t>;
template class H3<double>;
template class H3<float>;
template class H3<std::int32_t>;

} // namespace norooto
