# NoROOTo

Write [ROOT](https://root.cern) files from C++ without ROOT.

NoROOTo writes files that ROOT and [uproot](https://github.com/scikit-hep/uproot5)
read like any file ROOT wrote itself. It needs a C++17 compiler and zlib;
zstd is used when it is found. Build with `-DNOROOTO_ENABLE_ZLIB=OFF` or
`-DNOROOTO_ENABLE_ZSTD=OFF` to do without either.

Supported today:

- `TH1`, `TH2` and `TH3` histograms with `double`, `float` or `int32` bins
  (`TH1D`, `TH1F`, `TH1I`, …), fixed or variable bin widths, under- and overflow,
  axis titles and drawing attributes
- nested directories, and several cycles of the same name
- files larger than 2 GB (ROOT's 64-bit records are used where needed)
- zlib compression, on by default at level 1 (setting 101, as ROOT's `TFile`),
  and zstd compression (setting 505 and similar), which ROOT reads since 6.20

Not yet: LZ4 and LZMA compression, `TTree`, reading files.

## Example

```cpp
#include <noroot/NoROOTo.h>

int main()
{
    noroot::File file("spectra.root");

    noroot::TH1D energy("energy", "Energy", {1000, 0., 10000., "E [keV]"});
    energy.At(42) = 17.;   // bin 0 is underflow, bin 1001 overflow
    energy.entries = 17;
    file.Write(energy);

    noroot::TH2F matrix("matrix", "E vs t", {500, 0., 5000.}, {200, -100., 100.});
    matrix.option = "colz";
    file.Mkdir("coincidences/ge").Write(matrix);

    file.Close();          // the destructor also closes
}
```

## Compression

```cpp
noroot::FileOptions options;
options.compression = noroot::Compression::ZSTD(5);    // or ZLIB(6), None(), FromSettings(505)
noroot::File file("spectra.root", options);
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
compare the bytes with output from ROOT itself (`test/src/GoldenData.h`). Each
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
