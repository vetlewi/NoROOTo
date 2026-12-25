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

    // Variable arrays counted by every other integer leaf type.
    auto counts = new TTree("counts", "count leaves of every integer type");
    Char_t cb = 0;
    UChar_t cub = 0;
    Short_t cs = 0;
    UShort_t cus = 0;
    UInt_t cui = 0;
    Long64_t cl = 0;
    ULong64_t cul = 0;
    Float_t ab[3], aub[3], as[3], aus[3], aui[3], al[3], aul[3];
    counts->Branch("cb", &cb, "cb/B");
    counts->Branch("ab", ab, "ab[cb]/F");
    counts->Branch("cub", &cub, "cub/b");
    counts->Branch("aub", aub, "aub[cub]/F");
    counts->Branch("cs", &cs, "cs/S");
    counts->Branch("as", as, "as[cs]/F");
    counts->Branch("cus", &cus, "cus/s");
    counts->Branch("aus", aus, "aus[cus]/F");
    counts->Branch("cui", &cui, "cui/i");
    counts->Branch("aui", aui, "aui[cui]/F");
    counts->Branch("cl", &cl, "cl/L");
    counts->Branch("al", al, "al[cl]/F");
    counts->Branch("cul", &cul, "cul/l");
    counts->Branch("aul", aul, "aul[cul]/F");
    for (int i = 0; i < 6; ++i) {
        const int c = i % 4;
        cb = cub = cs = cus = cui = cl = cul = c;
        for (int j = 0; j < c; ++j)
            ab[j] = aub[j] = as[j] = aus[j] = aui[j] = al[j] = aul[j] = i + 0.25f * j;
        counts->Fill();
    }

    // More entries in a basket than its entry offsets hold at first (1000): ROOT
    // sizes the offsets of the next baskets from it.
    auto many = new TTree("many", "many entries per basket");
    char word[4];
    many->Branch("word", word, "word/C", 12000);
    for (int i = 0; i < 1300; ++i) {
        snprintf(word, sizeof word, "%c", 'a' + i % 26);
        many->Fill();
    }

    // Vectors of every type, the first in small baskets.
    auto vectors = new TTree("vectors", "std::vector branches");
    std::vector<Char_t> vc;
    std::vector<UChar_t> vuc;
    std::vector<Short_t> vs;
    std::vector<UShort_t> vus;
    std::vector<Int_t> vi;
    std::vector<UInt_t> vui;
    std::vector<Long64_t> vl;
    std::vector<ULong64_t> vul;
    std::vector<Float_t> vf;
    std::vector<Double_t> vd;
    std::vector<bool> vo;
    std::vector<std::string> vstr;
    vectors->Branch("vc", &vc, 1200);
    vectors->Branch("vuc", &vuc);
    vectors->Branch("vs", &vs);
    vectors->Branch("vus", &vus);
    vectors->Branch("vi", &vi);
    vectors->Branch("vui", &vui);
    vectors->Branch("vl", &vl);
    vectors->Branch("vul", &vul);
    vectors->Branch("vf", &vf);
    vectors->Branch("vd", &vd);
    vectors->Branch("vo", &vo);
    vectors->Branch("vstr", &vstr, 1200);
    for (int i = 0; i < 60; ++i) {
        const std::size_t size = i % 4;
        vc.assign(size, -i);
        vuc.assign(size, i);
        vs.assign(size, -i);
        vus.assign(size, i);
        vi.assign(size, i);
        vui.assign(size, i);
        vl.assign(size, -i);
        vul.assign(size, i);
        vf.assign(size, -i);
        vd.assign(size, i);
        vo.assign(size, i % 3 == 0);
        vstr.assign(size, std::string(i == 50 ? 300 : i % 5, 'x'));
        vectors->Fill();
    }

    file.Write();
    file.Close();
}
