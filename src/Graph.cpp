#include "noroot/Graph.h"

#include "noroot/Buffer.h"

#include "Streamers.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <utility>

namespace noroot {

namespace {

constexpr std::uint32_t kGraphBits = 0x00000400; // TGraph::kClipFrame
constexpr double kAutomatic = -1111.;

//! An empty TList, as the graph's list of functions.
class EmptyList final : public Object {
public:
    [[nodiscard]] std::string ClassName() const override { return "TList"; }
    [[nodiscard]] std::string GetName() const override { return ""; }
    [[nodiscard]] std::string GetTitle() const override { return ""; }
    void Stream(Buffer &b) const override
    {
        const auto start = b.StartObject(5);
        detail::StreamTObject(b, 0);
        b.WriteString(""); // fName
        b.WriteI32(0);     // number of objects
        b.EndObject(start);
    }
};

//! The smallest and largest finite value; 0 and 0 if there are none.
std::pair<double, double> Range(const std::vector<double> &v)
{
    double low = std::numeric_limits<double>::infinity();
    double high = -low;
    for (const double value : v) {
        if (std::isfinite(value)) {
            low = std::min(low, value);
            high = std::max(high, value);
        }
    }
    if (low > high)
        return {0., 0.};
    return {low, high};
}

void StreamPoints(Buffer &b, const std::vector<double> &v)
{
    b.WriteU8(v.empty() ? 0 : 1); // is there an array?
    b.WriteArray(v.data(), v.size());
}

} // namespace

TGraph::TGraph(std::string name_, std::string title_) : TGraph(std::move(name_), std::move(title_), {}, {}) {}

TGraph::TGraph(std::string name_, std::string title_, std::vector<double> x_, std::vector<double> y_,
               std::string x_title_, std::string y_title_)
    : name(std::move(name_)), title(std::move(title_)), x(std::move(x_)), y(std::move(y_)),
      x_title(std::move(x_title_)), y_title(std::move(y_title_))
{
    attributes.line_color = 1;
    attributes.fill_style = 1000;
    CheckSize();
}

void TGraph::AddPoint(double px, double py)
{
    x.push_back(px);
    y.push_back(py);
}

void TGraph::CheckSize() const
{
    if (x.size() != y.size())
        throw std::invalid_argument("noroot: graph '" + name + "' has " + std::to_string(x.size()) + " x and " +
                                    std::to_string(y.size()) + " y values");
    if (x.size() > static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max()) - 2)
        throw std::length_error("noroot: graph '" + name + "' has more points than ROOT supports");
}

// The histogram TGraph::GetHistogram() makes for the axes: 10 % of room around the
// points, but not beyond zero if they are all on one side of it.
TH1F TGraph::MakeFrame() const
{
    auto [xmin, xmax] = Range(x);
    auto [ymin, ymax] = Range(y);
    if (xmin == xmax)
        xmax += 1.;
    if (ymin == ymax)
        ymax += 1.;
    const double dx = 0.1 * (xmax - xmin);
    const double dy = 0.1 * (ymax - ymin);

    double left = xmin - dx;
    double right = xmax + dx;
    if (left < 0. && xmin >= 0.)
        left = 0.;
    if (right > 0. && xmax <= 0.)
        right = 0.;
    double bottom = minimum != kAutomatic ? minimum : ymin - dy;
    const double top = maximum != kAutomatic ? maximum : ymax + dy;
    if (bottom < 0. && ymin >= 0.)
        bottom = 0.9 * ymin;

    const int nbins = static_cast<int>(std::max<std::size_t>(100, x.size()));
    TH1F frame(name.empty() ? "Graph" : name, title, {nbins, left, right, x_title});
    frame.YAxis().min = bottom;
    frame.YAxis().max = top;
    frame.YAxis().title = y_title;
    frame.minimum = bottom;
    frame.maximum = top;
    frame.graph_frame_ = true;
    return frame;
}

void TGraph::Stream(Buffer &b) const
{
    CheckSize();
    const EmptyList functions;
    std::optional<TH1F> frame;
    if (!x_title.empty() || !y_title.empty() || minimum != kAutomatic || maximum != kAutomatic)
        frame = MakeFrame();

    b.Reserve(b.Size() + 2048 + 16 * x.size());
    const auto start = b.StartObject(5); // TGraph
    detail::StreamTNamed(b, name, title, kGraphBits);
    detail::StreamAttributes(b, attributes);
    b.WriteI32(static_cast<std::int32_t>(x.size()));
    StreamPoints(b, x);
    StreamPoints(b, y);
    b.WriteObjectAny(&functions);
    b.WriteObjectAny(frame ? &*frame : nullptr);
    b.WriteF64(minimum);
    b.WriteF64(maximum);
    b.WriteString(option);
    b.EndObject(start);
}

} // namespace noroot
