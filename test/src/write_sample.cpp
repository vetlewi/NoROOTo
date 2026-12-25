// Writes a sample file for test/python/validate_uproot.py to check.
// Usage: write_sample <output.root> [big] [none|zstd]
//        write_sample --has-zstd

#include <norooto/NoROOTo.h>

#include <array>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

int main(int argc, char **argv)
{
    if (argc < 2) {
        std::cerr << "usage: " << argv[0] << " <output.root> [big] [none|zstd]\n";
        return 2;
    }
    if (std::string(argv[1]) == "--has-zstd") {
        std::cout << (norooto::Compression::Available(norooto::Compression::Algorithm::kZSTD) ? "yes" : "no") << "\n";
        return 0;
    }
    norooto::FileOptions options;
    options.title = "NoROOTo sample";
    for (int i = 2; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "big")
            options.force_64bit = true;
        else if (arg == "none")
            options.compression = norooto::Compression::None();
        else if (arg == "zstd")
            options.compression = norooto::Compression::ZSTD();
    }
    norooto::File file(argv[1], options);

    norooto::TH1D h1("h1", "one dimension", {10, 0., 10., "x [keV]"});
    for (int i = 0; i < 12; ++i)
        h1.At(i) = i * 1.5;
    h1.entries = 42;
    file.Write(h1);

    norooto::TH1I hv("hv", "variable bins", norooto::Axis(std::vector<double>{0., 1., 3., 7.}));
    hv.At(1) = 1;
    hv.At(2) = 2;
    hv.At(3) = 3;
    hv.entries = 6;
    file.Write(hv);

    norooto::TH2F h2("h2", "two dimensions", {3, 0., 3., "x"}, {4, -1., 1., "y"});
    for (int y = 0; y < 6; ++y)
        for (int x = 0; x < 5; ++x)
            h2.At(x, y) = static_cast<float>(10 * y + x);
    h2.option = "colz";
    file.Mkdir("matrices/2d", "Two-dimensional").Write(h2);

    norooto::TH3D h3("h3", "three dimensions", {2, 0., 2.}, {3, 0., 3.}, {4, 0., 4.});
    for (std::size_t i = 0; i < h3.Contents().size(); ++i)
        h3.Contents()[i] = static_cast<double>(i);
    file.Mkdir("matrices").Write(h3);

    norooto::TProfile profile("profile", "a profile", {2, 0., 2., "x"});
    profile.At(1) = 4.; // y = 1 and 3
    profile.sumw2[1] = 10.;
    profile.bin_entries[1] = 2.;
    profile.entries = 2;
    file.Mkdir("matrices").Write(profile);

    norooto::TGraph graph("graph", "a graph", {1., 2., 4.}, {-1., 0.5, 3.}, "E [keV]", "#rho");
    graph.AddPoint(8., 2.);
    file.Mkdir("graphs").Write(graph);
    file.Mkdir("graphs").Write(norooto::TGraph("plain", "no axis titles", {1., 2.}, {3., 4.}));

    norooto::TGraphErrors errors("errors", "with errors", {1., 2.}, {3., 4.}, {0.1, 0.2}, {0.3, 0.4}, "x", "y");
    errors.AddPoint(3., 5., 0.3, 0.5);
    file.Mkdir("graphs").Write(errors);

    file.Mkdir("graphs").Write(
        norooto::TGraphAsymmErrors("asymm", "asymmetric errors", {1., 2.}, {3., 4.}, {0.1, 0.2}, {0.3, 0.4}, {0.5, 0.6}, {0.7, 0.8}));

    // Over 16 MiB uncompressed: stored in several compressed blocks.
    norooto::TH2D large("large", "large", {3000, 0., 3000.}, {1000, 0., 1000.});
    for (int x = 0; x < 3002; x += 7)
        large.At(x, x % 1002) = x;
    file.Mkdir("matrices").Write(large);

    // A tree of many baskets, with variable-size arrays and strings.
    auto &tree = file.Mkdir("trees").MakeTree("events", "Events");
    int mult = 0;
    double energy[8];
    std::uint16_t qdc[8][2];
    std::int64_t timestamp = 0;
    bool flag = false;
    std::string label;
    std::array<float, 3> fixed{};
    tree.Branch("mult", &mult);
    tree.Branch("energy", energy, "energy[mult]/D");
    tree.Branch("qdc", qdc, "qdc[mult][2]/s");
    tree.Branch("timestamp", &timestamp);
    tree.Branch("flag", &flag);
    tree.Branch("label", &label);
    tree.Branch("fixed", &fixed);
    std::vector<double> vector;
    std::vector<bool> bools;
    std::vector<std::string> strings;
    tree.Branch("vector", &vector);
    tree.Branch("bools", &bools);
    tree.Branch("strings", &strings);
    for (int i = 0; i < 100000; ++i) {
        mult = i % 8;
        for (int j = 0; j < mult; ++j) {
            energy[j] = i + 0.5 * j;
            qdc[j][0] = static_cast<std::uint16_t>(i + j);
            qdc[j][1] = static_cast<std::uint16_t>(j);
        }
        timestamp = 1000000000000LL + 10 * i;
        flag = i % 3 == 0;
        label = "event " + std::to_string(i);
        fixed = {static_cast<float>(i), -1.f * static_cast<float>(i), 0.5f};
        vector.assign(energy, energy + mult);
        bools.assign(static_cast<std::size_t>(mult), i % 2 == 0);
        strings.assign(static_cast<std::size_t>(i % 3), label);
        tree.Fill();
    }

    auto &meta = file.Mkdir("Metadata");
    meta.Write(norooto::TNamed("OS.name", "an operating system"));
    meta.Write(norooto::TParameter<std::int64_t>("RawEntries", 1234567890123LL));
    meta.Write(norooto::TParameter("ratio", 0.25));
    meta.Write(norooto::TParameter("ok", true));

    auto &ntuple = file.MakeNtuple("ntuple", "An ntuple", "x:y");
    for (int i = 0; i < 1000; ++i)
        ntuple.Fill(i, 2 * i);

    file.Close();
    return 0;
}
