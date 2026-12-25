<p align="center">
  <img src="docs/norooto_readme_banner.svg" alt="NoROOTo: write ROOT files from C++, no ROOT required" width="100%">
</p>

<p align="center">
  <a href="https://github.com/vetlewi/NoROOTo/actions/workflows/ci.yml"><img src="https://github.com/vetlewi/NoROOTo/actions/workflows/ci.yml/badge.svg?branch=main" alt="CI"></a>
  <a href="https://github.com/vetlewi/NoROOTo/releases/latest"><img src="https://img.shields.io/github/v/release/vetlewi/NoROOTo" alt="Latest release"></a>
  <a href="https://codecov.io/gh/vetlewi/NoROOTo"><img src="https://codecov.io/gh/vetlewi/NoROOTo/graph/badge.svg?branch=main" alt="Code coverage"></a>
</p>

Write [ROOT](https://root.cern) files from C++ without ROOT.

NoROOTo writes files that ROOT and [uproot](https://github.com/scikit-hep/uproot5)
read like any file ROOT wrote itself. It needs a C++17 compiler and zlib;
zstd is used when it is found. Build with `-DNOROOTO_ENABLE_ZLIB=OFF` or
`-DNOROOTO_ENABLE_ZSTD=OFF` to do without either.

Supported today:

- `TH1`, `TH2` and `TH3` histograms with `double`, `float` or `int32` bins
  (`TH1D`, `TH1F`, `TH1I`, …), and `TProfile`; fixed or variable bin widths, under- and overflow,
  axis titles and drawing attributes
- `TGraph`, `TGraphErrors` and `TGraphAsymmErrors`, with axis titles and drawing attributes
- `TTree` and `TNtuple`, filled entry by entry as in ROOT, with branches of
  numbers, fixed and variable-size arrays (`x[n]/D`, `x[n][8]/i`), strings and `std::vector`
- `TNamed` (a named string) and `TParameter<T>` (a named number) for
  `Long64_t`, `int`, `double`, `float` and `bool`
- nested directories, and several cycles of the same name
- files larger than 2 GB (ROOT's 64-bit records are used where needed)
- zlib compression, on by default at level 1 (setting 101, as ROOT's `TFile`),
  and zstd compression (setting 505 and similar), which ROOT reads since 6.20

Not yet: LZ4 and LZMA compression, and class branches in trees. NoROOTo only
writes files; use uproot or ROOT to read them.

## Example

```cpp
#include <norooto/NoROOTo.h>

int main()
{
    norooto::File file("spectra.root");

    norooto::TH1D energy("energy", "Energy", {1000, 0., 10000., "E [keV]"});
    energy.At(42) = 17.;   // bin 0 is underflow, bin 1001 overflow
    energy.entries = 17;
    file.Write(energy);

    norooto::TH2F matrix("matrix", "E vs t", {500, 0., 5000.}, {200, -100., 100.});
    matrix.option = "colz";
    file.Mkdir("coincidences/ge").Write(matrix);

    file.Close();          // the destructor also closes
}
```

## Profiles

A `TProfile` holds the sums ROOT works out the mean and its error from:

```cpp
norooto::TProfile profile("profile", "Mean y", {100, 0., 10., "x"});
for (/* each x, y; bin is the bin of x */) {
    profile.At(bin) += y;              // sum of y
    profile.sumw2[bin] += y * y;       // sum of y^2
    profile.bin_entries[bin] += 1.;    // number of values
    profile.entries += 1.;
}
file.Write(profile);
```

With weights, add `w * y`, `w * y * y` and `w`, and keep the sum of `w * w` in
`bin_sumw2`, which is empty otherwise.

## Graphs

```cpp
norooto::TGraph graph("efficiency", "Efficiency", {121.8, 344.3, 1408.0}, {0.21, 0.12, 0.04},
                      "E [keV]", "#epsilon");
graph.AddPoint(2614.5, 0.02);
graph.option = "alp";
file.Write(graph);

norooto::TGraphErrors points("points", "Measured", {1., 2.}, {10., 12.}, {}, {0.5, 0.7}); // no errors in x
points.AddPoint(3., 15., 0.1, 0.9);                                                       // x, y, ex, ey
file.Write(points);
```

`TGraphAsymmErrors` takes the low and high errors in x, then those in y.

## Trees

A tree belongs to the directory that makes it. Give each branch the address
of a variable, then call `Fill()` once per entry; the tree is written when the
file closes.

```cpp
norooto::File file("events.root");
auto &tree = file.MakeTree("events", "Events");

int mult = 0;
double energy[64];
std::uint16_t qdc[64][8];
std::int64_t timestamp = 0;
std::string label;

tree.Branch("mult", &mult);                           // mult/I, from the type
tree.Branch("timestamp", &timestamp);                 // timestamp/L
tree.Branch("label", &label);                         // label/C
tree.Branch("energy", energy, "energy[mult]/D");      // ROOT leaf lists also work
tree.Branch("qdc", qdc, "qdc[mult][8]/s");

for (/* each event */) {
    mult = ...;           // the size of energy and qdc in this entry
    tree.Fill();
}

auto &ntuple = file.Mkdir("cuts").MakeNtuple("peaks", "Peaks", "x:y:width");
ntuple.Fill(511.f, 10.f, 1.2f);
```

A branch holds one leaf, described by a ROOT leaf list `name[dims]/T`, where
`T` is one of `B b S s I i L l F D O C` (signed and unsigned 8 to 64-bit
integers, `float`, `double`, `bool`, and C strings). Dimensions are numbers,
and the first may be the name of an integer leaf added before, which gives the
number of elements in each entry. The typed `Branch(name, &variable)` works out
the leaf list for numbers, arrays (`&array`, not `array`), `std::array` and
`std::string`.

A `std::vector` of numbers, `bool` or `std::string` is a branch as in ROOT, and
may change size between entries:

```cpp
std::vector<double> times;
tree.Branch("times", &times);                         // vector<double>
```

Full baskets are written as the tree fills, so memory use stays small.
`tree.Write()` writes what is filled so far as a new cycle, readable even if
the program stops before the file is closed.

## Metadata

```cpp
auto &meta = file.Mkdir("Metadata");
meta.Write(norooto::TNamed("OS.name", "Linux"));
meta.Write(norooto::TParameter<std::int64_t>("RawEntries", entries)); // TParameter<Long64_t>
meta.Write(norooto::TParameter("ratio", 0.25));                       // TParameter<double>
```

## Compression

```cpp
norooto::FileOptions options;
options.compression = norooto::Compression::ZSTD(5);    // or ZLIB(6), None(), FromSettings(505)
norooto::File file("spectra.root", options);
```

zstd gives much smaller files than zlib at similar speed; zlib is the default
because it is what ROOT's `TFile` writes by default.

As in ROOT, objects of 256 bytes or less, and objects that would not shrink,
are stored uncompressed, and objects over 16 MiB are compressed in blocks.

## Use with CMake

```cmake
CPMAddPackage(NAME NoROOTo GIT_REPOSITORY <repository URL> GIT_TAG <tag>)
target_link_libraries(my_target PRIVATE NoROOTo::NoROOTo)
```

or, after installing it, `find_package(NoROOTo)`.

## How it works

Objects are serialized exactly as ROOT's `TBufferFile` would, and the tests
compare the bytes with output from ROOT itself: histograms in
`test/src/GoldenData.h`, and every basket and tree of a file in
`test/src/GoldenTree.h` (from `tools/make_golden_tree.C`). Each
file also stores the `TStreamerInfo` of the classes it uses; these come from
`src/StreamerInfoData.cpp`, generated from a ROOT-written file by
`tools/generate_streamers.py`. ROOT is only needed to regenerate that file or
the test references, never to build or use the library.

## Tests

```bash
cmake -S test -B build/test
cmake --build build/test
ctest --test-dir build/test
```

If Python with `uproot` is available, the tests also read the written files
back with uproot.

## License

MIT, see [LICENSE](LICENSE). `cmake/CPM.cmake` and `cmake/PackageProject.cmake`
are bundled third-party files, also under the MIT license.
