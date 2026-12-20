// Writes a ROOT file containing one object of every class NoROOTio can
// serialize, so that generate_streamers.py can extract their TStreamerInfo.
//
// Usage (needs a ROOT installation, only when regenerating):
//   root -l -b -q 'make_reference.C("reference.root")'

void make_reference(const char *path = "reference.root")
{
    TFile file(path, "RECREATE", "NoROOTio streamer reference", 0);

    new TH1D("h1d", "", 1, 0., 1.);
    new TH1F("h1f", "", 1, 0., 1.);
    new TH1I("h1i", "", 1, 0., 1.);

    new TH2D("h2d", "", 1, 0., 1., 1, 0., 1.);
    new TH2F("h2f", "", 1, 0., 1., 1, 0., 1.);
    new TH2I("h2i", "", 1, 0., 1., 1, 0., 1.);

    new TH3D("h3d", "", 1, 0., 1., 1, 0., 1., 1, 0., 1.);
    new TH3F("h3f", "", 1, 0., 1., 1, 0., 1., 1, 0., 1.);
    new TH3I("h3i", "", 1, 0., 1., 1, 0., 1., 1, 0., 1.);

    file.Write();
    file.Close();
}
