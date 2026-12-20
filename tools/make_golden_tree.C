// Writes the trees that test/src/Tree.cpp rebuilds with NoROOTo, so the test can
// check that NoROOTo writes every basket and tree exactly as ROOT does.
//
// Usage (needs ROOT, only when regenerating test/src/GoldenTree.h). Run it in an
// empty directory: the file name is stored in the file and must stay "tree.root".
//   root -l -b -q 'path/to/make_golden_tree.C'
//   python3 path/to/generate_golden_tree.py tree.root path/to/test/src/GoldenTree.h

void make_golden_tree()
{
    TFile file("tree.root", "RECREATE", "", 0); // uncompressed

    // Count leaf, variable arrays, a 2D array, a string and every other leaf type.
    auto t = new TTree("t", "a tree");
    Int_t n = 0;
    Double_t d[4];
    UInt_t q[4][2];
    char str[16];
    Char_t b = 0;
    UChar_t ub = 0;
    Short_t s = 0;
    UShort_t us = 0;
    Long64_t l = 0;
    ULong64_t ul = 0;
    Float_t f = 0;
    Bool_t o = false;
    Short_t fixed[3];
    t->Branch("n", &n, "n/I");
    t->Branch("d", d, "d[n]/D");
    t->Branch("q", q, "q[n][2]/i");
    t->Branch("str", str, "str/C");
    t->Branch("b", &b, "b/B");
    t->Branch("ub", &ub, "ub/b");
    t->Branch("s", &s, "s/S");
    t->Branch("us", &us, "us/s");
    t->Branch("l", &l, "l/L");
    t->Branch("ul", &ul, "ul/l");
    t->Branch("f", &f, "f/F");
    t->Branch("o", &o, "o/O");
    t->Branch("fixed", fixed, "fixed[3]/S");
    for (int i = 0; i < 4; ++i) {
        n = i;
        for (int j = 0; j < i; ++j) {
            d[j] = i + 0.5 * j;
            q[j][0] = j;
            q[j][1] = 10 * j;
        }
        snprintf(str, sizeof str, "e%d", i * 7);
        b = -i;
        ub = 200 + i;
        s = -300 * i;
        us = 60000 + i;
        l = -5000000000LL * i;
        ul = 10000000000ULL * i;
        f = 0.25f * i;
        o = i % 2;
        fixed[0] = i;
        fixed[1] = -i;
        fixed[2] = 2 * i;
        t->Fill();
    }

    // Small baskets: several per branch.
    auto multi = new TTree("multi", "several baskets");
    Int_t m = 0;
    Double_t v[8];
    multi->Branch("m", &m, "m/I", 128);
    multi->Branch("v", v, "v[m]/D", 1100);
    for (int i = 0; i < 40; ++i) {
        m = i % 5;
        for (int j = 0; j < m; ++j)
            v[j] = i * 10 + j;
        multi->Fill();
    }

    auto empty = new TTree("empty", "no entries");
    Int_t e = 0;
    empty->Branch("e", &e, "e/I");

    auto nt = new TNtuple("nt", "ntuple", "x:y");
    nt->Fill(1, 2);
    nt->Fill(3, 4);

    file.Write();
    file.Close();
}
