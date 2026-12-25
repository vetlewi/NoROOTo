/*!
 * \file Graph.h
 * \brief Graphs: points (x, y), with or without errors, written as ROOT's TGraph, TGraphErrors and TGraphAsymmErrors.
 */

#ifndef NOROOTO_GRAPH_H
#define NOROOTO_GRAPH_H

#include "norooto/Histogram.h"
#include "norooto/Object.h"

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace norooto {

//! A graph of points (x, y) (ROOT's TGraph).
/*!
 * ROOT keeps the axes of a graph in a histogram inside it, made when it is first
 * needed. As ROOT does, that histogram is written only if an axis title or a
 * limit in y is set; otherwise ROOT makes it when the graph is drawn.
 *
 * Unlike in ROOT, titles are taken as they are: "title;x;y" is not split.
 */
class TGraph : public Object {
public:
    //! An empty graph; add points with AddPoint() or to x and y.
    TGraph(std::string name, std::string title);

    //! With the given points; throws std::invalid_argument unless x and y have the same length.
    TGraph(std::string name, std::string title, std::vector<double> x, std::vector<double> y,
           std::string x_title = "", std::string y_title = "");

    [[nodiscard]] std::string ClassName() const override { return "TGraph"; }
    [[nodiscard]] std::string GetName() const override { return name_; }
    [[nodiscard]] std::string GetTitle() const override { return title_; }
    void SetName(std::string name) { name_ = std::move(name); }
    void SetTitle(std::string title) { title_ = std::move(title); }

    void AddPoint(double px, double py);
    [[nodiscard]] std::size_t GetN() const { return x.size(); }

    // x and y must have the same length when the graph is written, or that throws std::invalid_argument.
    std::vector<double> x;
    std::vector<double> y;
    std::string x_title;
    std::string y_title;
    double minimum = -1111.; //!< Lower limit in y when drawn; -1111 means automatic.
    double maximum = -1111.; //!< Upper limit in y when drawn; -1111 means automatic.
    std::string option;      //!< Default draw option, e.g. "alp".
    Attributes attributes;   //!< With ROOT's defaults for graphs: black lines, fill color 0, style 1000.

protected:
    // The part of the object that derived graphs write as their base class.
    void StreamGraph(detail::Buffer &buffer) const;
    // Throw std::invalid_argument unless v has one value per point.
    void CheckSize(const std::vector<double> &v, const char *what) const;

    // The smallest and largest finite value to show, error bars included; 0 and 0 if there are none.
    [[nodiscard]] virtual std::pair<double, double> XRange() const;
    [[nodiscard]] virtual std::pair<double, double> YRange() const;

private:
    void Stream(detail::Buffer &buffer) const override;
    void CheckSize() const;
    [[nodiscard]] TH1F MakeFrame() const;

    std::string name_;
    std::string title_;
};

//! A graph of points with symmetric errors in x and y (ROOT's TGraphErrors).
class TGraphErrors : public TGraph {
public:
    //! An empty graph; add points with AddPoint() or to x, y, ex and ey.
    TGraphErrors(std::string name, std::string title);

    //! With the given points and errors. An empty ex or ey means errors of 0.
    /*! \throws std::invalid_argument unless the others have the same length. */
    TGraphErrors(std::string name, std::string title, std::vector<double> x, std::vector<double> y,
                 std::vector<double> ex, std::vector<double> ey, std::string x_title = "", std::string y_title = "");

    [[nodiscard]] std::string ClassName() const override { return "TGraphErrors"; }

    void AddPoint(double px, double py, double pex = 0., double pey = 0.);

    // As x and y, these must have one value per point when the graph is written.
    std::vector<double> ex;
    std::vector<double> ey;

protected:
    [[nodiscard]] std::pair<double, double> XRange() const override;
    [[nodiscard]] std::pair<double, double> YRange() const override;

private:
    void Stream(detail::Buffer &buffer) const override;
};

//! A graph of points with asymmetric errors in x and y (ROOT's TGraphAsymmErrors).
/*! Low errors are given as positive numbers too: a point reaches from x - ex_low to x + ex_high. */
class TGraphAsymmErrors : public TGraph {
public:
    //! An empty graph; add points with AddPoint() or to x, y and the errors.
    TGraphAsymmErrors(std::string name, std::string title);

    //! With the given points and errors. Empty errors mean errors of 0.
    /*! \throws std::invalid_argument unless the others have the same length. */
    TGraphAsymmErrors(std::string name, std::string title, std::vector<double> x, std::vector<double> y,
                      std::vector<double> ex_low, std::vector<double> ex_high, std::vector<double> ey_low,
                      std::vector<double> ey_high, std::string x_title = "", std::string y_title = "");

    [[nodiscard]] std::string ClassName() const override { return "TGraphAsymmErrors"; }

    void AddPoint(double px, double py, double pex_low = 0., double pex_high = 0., double pey_low = 0.,
                  double pey_high = 0.);

    // As x and y, these must have one value per point when the graph is written.
    std::vector<double> ex_low;
    std::vector<double> ex_high;
    std::vector<double> ey_low;
    std::vector<double> ey_high;

protected:
    [[nodiscard]] std::pair<double, double> XRange() const override;
    [[nodiscard]] std::pair<double, double> YRange() const override;

private:
    void Stream(detail::Buffer &buffer) const override;
    void CheckErrors() const;
};

} // namespace norooto

#endif // NOROOTO_GRAPH_H
