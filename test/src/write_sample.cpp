// Writes a sample file for test/python/validate_uproot.py to check.
// Usage: write_sample <output.root> [big]

#include <noroot/NoROOTio.h>

#include <iostream>
#include <string>

int main(int argc, char **argv)
{
    if (argc < 2) {
        std::cerr << "usage: " << argv[0] << " <output.root> [big]\n";
        return 2;
    }
    noroot::FileOptions options;
    options.title = "NoROOTio sample";
    options.force_64bit = argc > 2 && std::string(argv[2]) == "big";
    noroot::File file(argv[1], options);

    noroot::TH1D h1("h1", "one dimension", {10, 0., 10., "x [keV]"});
    for (int i = 0; i < 12; ++i)
        h1.At(i) = i * 1.5;
    h1.entries = 42;
    file.Write(h1);

    noroot::TH1I hv("hv", "variable bins", noroot::Axis(std::vector<double>{0., 1., 3., 7.}));
    hv.At(1) = 1;
    hv.At(2) = 2;
    hv.At(3) = 3;
    hv.entries = 6;
    file.Write(hv);

    noroot::TH2F h2("h2", "two dimensions", {3, 0., 3., "x"}, {4, -1., 1., "y"});
    for (int y = 0; y < 6; ++y)
        for (int x = 0; x < 5; ++x)
            h2.At(x, y) = static_cast<float>(10 * y + x);
    h2.option = "colz";
    file.Mkdir("matrices/2d", "Two-dimensional").Write(h2);

    noroot::TH3D h3("h3", "three dimensions", {2, 0., 2.}, {3, 0., 3.}, {4, 0., 4.});
    for (std::size_t i = 0; i < h3.Contents().size(); ++i)
        h3.Contents()[i] = static_cast<double>(i);
    file.Mkdir("matrices").Write(h3);

    file.Close();
    return 0;
}
