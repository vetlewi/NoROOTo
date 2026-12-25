// Writes the histograms and parameters that the tests rebuild with NoROOTo, so the
// test can check that NoROOTo serializes them exactly as ROOT does.
//
// Usage (needs ROOT, only when regenerating test/src/GoldenData.h):
//   root -l -b -q 'tools/make_golden.C("golden.root")'
//   python3 tools/generate_golden.py golden.root test/src/GoldenData.h

void make_golden(const char *path = "golden.root")
{
    TFile file(path, "RECREATE", "", 0); // uncompressed

    auto h1 = new TH1D("h1", "title one", 10, 0., 10.);
    h1->GetXaxis()->SetTitle("x [keV]");
    for (int i = 0; i < 12; ++i)
        h1->SetBinContent(i, i * 1.5);
    h1->SetEntries(42);

    auto h1i = new TH1I("h1i", "integers", 4, -2., 2.);
    h1i->SetBinContent(0, 3);
    h1i->SetBinContent(5, 9);
    h1i->SetEntries(12);

    const double edges[] = {0., 1., 3., 7.};
    auto h1v = new TH1F("h1v", "variable", 3, edges);
    h1v->SetBinContent(2, 2.5);
    h1v->SetEntries(1);

    auto h2 = new TH2F("h2", "matrix", 3, 0., 3., 4, -1., 1.);
    h2->SetOption("colz");
    h2->SetContour(64);
    h2->GetYaxis()->SetTitleOffset(1.3);
    h2->SetBinContent(2, 3, 7);
    h2->SetEntries(7);

    auto h3 = new TH3D("h3", "cube", 2, 0., 2., 2, 0., 2., 3, 0., 3.);
    h3->SetBinContent(1, 2, 3, 5);
    h3->SetEntries(5);

    // Filled with under- and overflow, and once with weights.
    auto profile = new TProfile("profile", "a profile;x;y", 4, 0., 4.);
    profile->Fill(0.5, 1.);
    profile->Fill(0.5, 3.);
    profile->Fill(1.5, 2.);
    profile->Fill(-1., 7.);
    profile->Fill(9., 5.);
    auto profile_w = new TProfile("profile_w", "with weights", 3, edges, -1., 5., "s");
    profile_w->Sumw2();
    profile_w->Fill(0.5, 2., 3.);
    profile_w->Fill(2., 4., 0.5);

    file.Write();

    TNamed("named", "a title").Write();
    TParameter<Long64_t>("param_l", -1234567890123LL).Write();
    TParameter<Int_t>("param_i", 42).Write();
    TParameter<Double_t>("param_d", 2.5).Write();
    TParameter<Float_t>("param_f", 0.5f).Write();
    TParameter<Bool_t>("param_b", true).Write();

    const double gx[] = {1., 2., 4., 8.};
    const double gy[] = {-3., 0.5, 2., 1e3};
    TGraph g(4, gx, gy);
    g.SetNameTitle("graph", "points");
    g.Write();

    // Axis titles are kept in a histogram, which ROOT makes with room around the points.
    TGraph ga(4, gx, gy);
    ga.SetNameTitle("graph_axes", "with axes;E [keV];#rho");
    ga.SetLineColor(2);
    ga.SetMarkerStyle(20);
    ga.SetOption("alp");
    ga.Write();

    // More points than the histogram's usual 100 bins, all x <= 0, and a set minimum.
    TGraph gm(150);
    for (int i = 0; i < 150; ++i)
        gm.SetPoint(i, i - 149., 1. + i);
    gm.SetName("graph_minimum");
    gm.SetTitle("");
    gm.SetMinimum(0.5);
    gm.Write();

    // No points, but axis titles.
    TGraph ge;
    ge.SetNameTitle("graph_empty", "empty;x;y");
    ge.Write();

    // The axes make room for the error bars; without errors in x they are 0.
    const double gex[] = {2., 0.1, 0.2, 3.};
    const double gey[] = {1., 0.25, 5., 100.};
    TGraphErrors gr(4, gx, gy, gex, gey);
    gr.SetNameTitle("graph_errors", "with errors;E [keV];#rho");
    gr.SetMarkerStyle(20);
    gr.Write();
    TGraphErrors gry(4, gx, gy, nullptr, gey);
    gry.SetNameTitle("graph_errors_y", "errors in y");
    gry.Write();

    const double glow[] = {0.5, 0.3, 0.1, 4.};
    TGraphAsymmErrors gas(4, gx, gy, glow, gex, gey, glow);
    gas.SetNameTitle("graph_asymm", "asymmetric errors;E [keV];#rho");
    gas.Write();
    TGraphAsymmErrors gasy(4, gx, gy, nullptr, nullptr, glow, gey);
    gasy.SetNameTitle("graph_asymm_y", "errors in y");
    gasy.Write();

    file.Close();
}
