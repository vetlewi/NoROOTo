/*!
 * \file Graph.h
 * \brief Graphs: points (x, y), written as ROOT's TGraph.
 */

#ifndef NOROOT_GRAPH_H
#define NOROOT_GRAPH_H

#include "noroot/Histogram.h"
#include "noroot/Object.h"

#include <cstddef>
#include <string>
#include <vector>

namespace noroot {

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
    [[nodiscard]] std::string GetName() const override { return name; }
    [[nodiscard]] std::string GetTitle() const override { return title; }

    //! \throws std::invalid_argument if x and y have different lengths.
    void Stream(Buffer &buffer) const override;

    void AddPoint(double px, double py);
    [[nodiscard]] std::size_t GetN() const { return x.size(); }

    std::string name;
    std::string title;
    std::vector<double> x;
    std::vector<double> y;
    std::string x_title;
    std::string y_title;
    double minimum = -1111.; //!< Lower limit in y when drawn; -1111 means automatic.
    double maximum = -1111.; //!< Upper limit in y when drawn; -1111 means automatic.
    std::string option;      //!< Default draw option, e.g. "alp".
    Attributes attributes;   //!< With ROOT's defaults for graphs: black lines, fill color 0, style 1000.

private:
    void CheckSize() const;
    [[nodiscard]] TH1F MakeFrame() const;
};

} // namespace noroot

#endif // NOROOT_GRAPH_H
