// Writes a ROOT file containing one object of every class NoROOTo can
// serialize, so that generate_streamers.py can extract their TStreamerInfo.
//
// Usage (needs a ROOT installation, only when regenerating):
//   root -l -b -q 'make_reference.C("reference.root")'

void make_reference(const char *path = "reference.root")
{
    TFile file(path, "RECREATE", "NoROOTo streamer reference", 0);

    new TH1D("h1d", "", 1, 0., 1.);
    new TH1F("h1f", "", 1, 0., 1.);
    new TH1I("h1i", "", 1, 0., 1.);

    new TH2D("h2d", "", 1, 0., 1., 1, 0., 1.);
    new TH2F("h2f", "", 1, 0., 1., 1, 0., 1.);
    new TH2I("h2i", "", 1, 0., 1., 1, 0., 1.);

    new TH3D("h3d", "", 1, 0., 1., 1, 0., 1., 1, 0., 1.);
    new TH3F("h3f", "", 1, 0., 1., 1, 0., 1., 1, 0., 1.);
    new TH3I("h3i", "", 1, 0., 1., 1, 0., 1., 1, 0., 1.);

    new TProfile("profile", "", 1, 0., 1.);

    auto graph = new TGraph(1);
    graph->SetName("graph");
    graph->Write();
    auto errors = new TGraphErrors(1);
    errors->SetName("errors");
    errors->Write();
    auto asymm = new TGraphAsymmErrors(1);
    asymm->SetName("asymm");
    asymm->Write();

    // One leaf of every type NoROOTo writes: TLeafB, S, I, L, F, D, O and C.
    auto tree = new TTree("tree", "");
    Char_t b = 0;
    Short_t s = 0;
    Int_t i = 0;
    Long64_t l = 0;
    Float_t f = 0;
    Double_t d = 0;
    Bool_t o = false;
    char c[2] = "";
    tree->Branch("b", &b, "b/B");
    tree->Branch("s", &s, "s/S");
    tree->Branch("i", &i, "i/I");
    tree->Branch("l", &l, "l/L");
    tree->Branch("f", &f, "f/F");
    tree->Branch("d", &d, "d/D");
    tree->Branch("o", &o, "o/O");
    tree->Branch("c", c, "c/C");
    std::vector<int> v;
    tree->Branch("v", &v);
    tree->Fill();

    auto ntuple = new TNtuple("ntuple", "", "x");
    ntuple->Fill(0.f);

    // TNamed and the TParameter types NoROOTo writes.
    TNamed("named", "").Write();
    TParameter<Long64_t>("l", 0).Write();
    TParameter<Int_t>("i", 0).Write();
    TParameter<Double_t>("d", 0).Write();
    TParameter<Float_t>("f", 0).Write();
    TParameter<Bool_t>("b", false).Write();

    file.Write();
    file.Close();
}
