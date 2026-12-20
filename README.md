# NoROOTio

Write [ROOT](https://root.cern) files from C++ without ROOT.

NoROOTio writes files that ROOT and [uproot](https://github.com/scikit-hep/uproot5)
read like any file ROOT wrote itself. Its only dependency is a C++17 compiler.

Supported today:

- `TH1`, `TH2` and `TH3` histograms with `double`, `float` or `int32` bins
  (`TH1D`, `TH1F`, `TH1I`, …), fixed or variable bin widths, under- and overflow,
  axis titles and drawing attributes
- nested directories, and several cycles of the same name
- files larger than 2 GB (ROOT's 64-bit records are used where needed)

Not yet: compression (files are written uncompressed), `TTree`, reading files.

## Example

```cpp
#include <noroot/NoROOTio.h>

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

## Use with CMake

```cmake
CPMAddPackage(NAME NoROOTio GIT_REPOSITORY <repository URL> GIT_TAG <tag>)
target_link_libraries(my_target PRIVATE NoROOTio::NoROOTio)
```

or, after installing it, `find_package(NoROOTio)`.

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
