#include "norooto/Graph.h"

#include "Buffer.h"

#include "Streamers.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <utility>

namespace norooto {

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

//! The smallest and largest finite value of v, or from v - low_errors to v + high_errors if given; 0 and 0 if there are none.
std::pair<double, double> Range(const std::vector<double> &v, const std::vector<double> *low_errors = nullptr,
                                const std::vector<double> *high_errors = nullptr)
{
    double low = std::numeric_limits<double>::infinity();
    double high = -low;
    const auto add = [&](double value) {
        if (std::isfinite(value)) {
            low = std::min(low, value);
            high = std::max(high, value);
        }
    };
    for (std::size_t i = 0; i < v.size(); ++i) {
        add(v[i]);
        if (low_errors != nullptr) {
            add(v[i] - (*low_errors)[i]);
            add(v[i] + (*high_errors)[i]);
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

TGraph::TGraph(std::string name, std::string title) : TGraph(std::move(name), std::move(title), {}, {}) {}

TGraph::TGraph(std::string name, std::string title, std::vector<double> x_, std::vector<double> y_,
               std::string x_title_, std::string y_title_)
    : x(std::move(x_)), y(std::move(y_)), x_title(std::move(x_title_)), y_title(std::move(y_title_)),
      name_(std::move(name)), title_(std::move(title))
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

void TGraph::CheckSize(const std::vector<double> &v, const char *what) const
{
    if (v.size() != x.size())
        throw std::invalid_argument("norooto: graph '" + name_ + "' has " + std::to_string(x.size()) + " x values but " +
                                    std::to_string(v.size()) + " " + what);
}

void TGraph::CheckSize() const
{
    CheckSize(y, "y values");
    if (x.size() > static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max()) - 2)
        throw std::length_error("norooto: graph '" + name_ + "' has more points than ROOT supports");
}

std::pair<double, double> TGraph::XRange() const { return Range(x); }

std::pair<double, double> TGraph::YRange() const { return Range(y); }

// The histogram TGraph::GetHistogram() makes for the axes: 10 % of room around the
// points, but not beyond zero if they are all on one side of it.
TH1F TGraph::MakeFrame() const
{
    auto [xmin, xmax] = XRange();
    auto [ymin, ymax] = YRange();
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
    TH1F frame(name_.empty() ? "Graph" : name_, title_, {nbins, left, right, x_title});
    frame.YAxis().min = bottom;
    frame.YAxis().max = top;
    frame.YAxis().title = y_title;
    frame.minimum = bottom;
    frame.maximum = top;
    frame.graph_frame_ = true;
    return frame;
}

void TGraph::Stream(Buffer &b) const { StreamGraph(b); }

void TGraph::StreamGraph(Buffer &b) const
{
    CheckSize();
    const EmptyList functions;
    std::optional<TH1F> frame;
    if (!x_title.empty() || !y_title.empty() || minimum != kAutomatic || maximum != kAutomatic)
        frame = MakeFrame();

    b.Reserve(b.Size() + 2048 + 16 * x.size());
    const auto start = b.StartObject(5); // TGraph
    detail::StreamTNamed(b, name_, title_, kGraphBits);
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

// ########################################################################

TGraphErrors::TGraphErrors(std::string name, std::string title) : TGraph(std::move(name), std::move(title)) {}

TGraphErrors::TGraphErrors(std::string name, std::string title, std::vector<double> x_, std::vector<double> y_,
                           std::vector<double> ex_, std::vector<double> ey_, std::string x_title_,
                           std::string y_title_)
    : TGraph(std::move(name), std::move(title), std::move(x_), std::move(y_), std::move(x_title_),
             std::move(y_title_)),
      ex(std::move(ex_)), ey(std::move(ey_))
{
    if (ex.empty())
        ex.resize(x.size());
    if (ey.empty())
        ey.resize(x.size());
    CheckSize(ex, "errors in x");
    CheckSize(ey, "errors in y");
}

void TGraphErrors::AddPoint(double px, double py, double pex, double pey)
{
    TGraph::AddPoint(px, py);
    ex.push_back(pex);
    ey.push_back(pey);
}

std::pair<double, double> TGraphErrors::XRange() const { return Range(x, &ex, &ex); }

std::pair<double, double> TGraphErrors::YRange() const { return Range(y, &ey, &ey); }

void TGraphErrors::Stream(Buffer &b) const
{
    CheckSize(ex, "errors in x"); // before the ranges are worked out from them
    CheckSize(ey, "errors in y");
    const auto start = b.StartObject(3); // TGraphErrors
    StreamGraph(b);
    StreamPoints(b, ex);
    StreamPoints(b, ey);
    b.EndObject(start);
}

// ########################################################################

TGraphAsymmErrors::TGraphAsymmErrors(std::string name, std::string title) : TGraph(std::move(name), std::move(title)) {}

TGraphAsymmErrors::TGraphAsymmErrors(std::string name, std::string title, std::vector<double> x_,
                                     std::vector<double> y_, std::vector<double> ex_low_,
                                     std::vector<double> ex_high_, std::vector<double> ey_low_,
                                     std::vector<double> ey_high_, std::string x_title_, std::string y_title_)
    : TGraph(std::move(name), std::move(title), std::move(x_), std::move(y_), std::move(x_title_),
             std::move(y_title_)),
      ex_low(std::move(ex_low_)), ex_high(std::move(ex_high_)), ey_low(std::move(ey_low_)),
      ey_high(std::move(ey_high_))
{
    for (auto *errors : {&ex_low, &ex_high, &ey_low, &ey_high}) {
        if (errors->empty())
            errors->resize(x.size());
    }
    CheckErrors();
}

void TGraphAsymmErrors::AddPoint(double px, double py, double pex_low, double pex_high, double pey_low, double pey_high)
{
    TGraph::AddPoint(px, py);
    ex_low.push_back(pex_low);
    ex_high.push_back(pex_high);
    ey_low.push_back(pey_low);
    ey_high.push_back(pey_high);
}

void TGraphAsymmErrors::CheckErrors() const
{
    CheckSize(ex_low, "low errors in x");
    CheckSize(ex_high, "high errors in x");
    CheckSize(ey_low, "low errors in y");
    CheckSize(ey_high, "high errors in y");
}

std::pair<double, double> TGraphAsymmErrors::XRange() const { return Range(x, &ex_low, &ex_high); }

std::pair<double, double> TGraphAsymmErrors::YRange() const { return Range(y, &ey_low, &ey_high); }

void TGraphAsymmErrors::Stream(Buffer &b) const
{
    CheckErrors(); // before the ranges are worked out from them
    const auto start = b.StartObject(3); // TGraphAsymmErrors
    StreamGraph(b);
    StreamPoints(b, ex_low);
    StreamPoints(b, ex_high);
    StreamPoints(b, ey_low);
    StreamPoints(b, ey_high);
    b.EndObject(start);
}

} // namespace norooto
