#!/usr/bin/env python3
"""Check with uproot that files written by write_sample are read correctly.

Usage: validate_uproot.py <path to write_sample> <output directory>
"""

import os
import subprocess
import sys

import numpy as np
import uproot


def check(path):
    f = uproot.open(path)
    assert set(f.keys()) == {
        "h1;1", "hv;1", "matrices;1", "matrices/2d;1", "matrices/2d/h2;1", "matrices/h3;1",
        "matrices/profile;1",
        "matrices/large;1", "trees;1", "trees/events;1", "ntuple;1", "Metadata;1",
        "Metadata/OS.name;1", "Metadata/RawEntries;1", "Metadata/ratio;1", "Metadata/ok;1",
        "graphs;1", "graphs/graph;1", "graphs/plain;1", "graphs/errors;1", "graphs/asymm;1",
    }, f.keys()

    h1 = f["h1"]
    assert h1.classname == "TH1D"
    assert h1.title == "one dimension"
    np.testing.assert_array_equal(h1.values(flow=True), np.arange(12) * 1.5)
    np.testing.assert_array_equal(h1.axis().edges(), np.arange(11.0))
    assert h1.axis().member("fTitle") == "x [keV]"
    assert h1.member("fEntries") == 42

    hv = f["hv"]
    assert hv.classname == "TH1I"
    np.testing.assert_array_equal(hv.axis().edges(), [0.0, 1.0, 3.0, 7.0])
    np.testing.assert_array_equal(hv.values(), [1, 2, 3])

    h2 = f["matrices/2d/h2"]
    assert h2.classname == "TH2F"
    assert str(h2.member("fOption")) == "colz"
    expected = np.array([[10 * y + x for y in range(6)] for x in range(5)], dtype=np.float32)
    np.testing.assert_array_equal(h2.values(flow=True), expected)
    assert h2.axis(1).member("fTitle") == "y"
    assert f.key("matrices/2d").title() == "Two-dimensional"

    h3 = f["matrices/h3"]
    assert h3.classname == "TH3D"
    flat = np.arange(4 * 5 * 6, dtype=np.float64).reshape(6, 5, 4)  # z, y, x
    np.testing.assert_array_equal(h3.values(flow=True), flat.transpose(2, 1, 0))
    profile = f["matrices/profile"]
    assert profile.classname == "TProfile"
    assert profile.values()[0] == 2.0
    np.testing.assert_allclose(profile.errors()[0], 1 / np.sqrt(2))
    large = f["matrices/large"].values(flow=True)
    expected = np.zeros((3002, 1002))
    for x in range(0, 3002, 7):
        expected[x, x % 1002] = x
    np.testing.assert_array_equal(large, expected)

    graph = f["graphs/graph"]
    assert graph.classname == "TGraph"
    assert graph.member("fTitle") == "a graph"
    np.testing.assert_array_equal(graph.values("x"), [1.0, 2.0, 4.0, 8.0])
    np.testing.assert_array_equal(graph.values("y"), [-1.0, 0.5, 3.0, 2.0])
    frame = graph.member("fHistogram")
    assert frame.classname == "TH1F"
    assert frame.member("fXaxis").member("fTitle") == "E [keV]"
    assert frame.member("fYaxis").member("fTitle") == "#rho"
    plain = f["graphs/plain"]
    np.testing.assert_array_equal(plain.values("y"), [3.0, 4.0])
    assert plain.member("fHistogram") is None
    errors = f["graphs/errors"]
    assert errors.classname == "TGraphErrors"
    np.testing.assert_array_equal(errors.member("fY"), [3.0, 4.0, 5.0])
    np.testing.assert_array_equal(errors.member("fEX"), [0.1, 0.2, 0.3])
    np.testing.assert_array_equal(errors.member("fEY"), [0.3, 0.4, 0.5])

    asymm = f["graphs/asymm"]
    assert asymm.classname == "TGraphAsymmErrors"
    for member, expected in {"fEXlow": [0.1, 0.2], "fEXhigh": [0.3, 0.4], "fEYlow": [0.5, 0.6], "fEYhigh": [0.7, 0.8]}.items():
        np.testing.assert_array_equal(asymm.member(member), expected)

    tree = f["trees/events"]
    assert tree.classname == "TTree"
    assert tree.title == "Events"
    assert tree.num_entries == 100000
    assert len(tree["mult"].member("fBasketSeek")) > 10  # many baskets
    t = tree.arrays(library="np")
    i = np.arange(100000)
    np.testing.assert_array_equal(t["mult"], i % 8)
    for k in (0, 1, 7, 12345, 99999):
        m = k % 8
        np.testing.assert_array_equal(t["energy"][k], k + 0.5 * np.arange(m))
        np.testing.assert_array_equal(t["qdc"][k], np.array([[(k + j) % 65536, j] for j in range(m)]).reshape(m, 2))
        assert t["label"][k] == f"event {k}"
        np.testing.assert_array_equal(t["vector"][k], t["energy"][k])
        np.testing.assert_array_equal(t["bools"][k], np.full(m, k % 2 == 0))
        assert list(t["strings"][k]) == [f"event {k}"] * (k % 3)
    np.testing.assert_array_equal(t["timestamp"], 1000000000000 + 10 * i)
    np.testing.assert_array_equal(t["flag"], i % 3 == 0)
    np.testing.assert_array_equal(t["fixed"][:, 1], -i.astype(np.float32))
    assert t["fixed"].dtype == np.float32 and t["qdc"][3].dtype == np.uint16

    ntuple = f["ntuple"]
    assert ntuple.classname == "TNtuple"
    n = ntuple.arrays(library="np")
    np.testing.assert_array_equal(n["y"], 2 * np.arange(1000, dtype=np.float32))
    assert f["Metadata/OS.name"].member("fTitle") == "an operating system"
    assert f["Metadata/RawEntries"].member("fVal") == 1234567890123
    assert f["Metadata/ratio"].member("fVal") == 0.25
    assert f["Metadata/ok"].member("fVal") is True or f["Metadata/ok"].member("fVal") == 1
    print(f"{path}: ok")


def main(writer, outdir):
    os.makedirs(outdir, exist_ok=True)
    variants = [["small"], ["big"], ["none"], ["big", "none"]]
    has_zstd = subprocess.run([writer, "--has-zstd"], check=True, capture_output=True, text=True).stdout.strip()
    if has_zstd == "yes":
        variants += [["zstd"], ["big", "zstd"]]
    for variant in variants:
        path = os.path.join(outdir, f"sample-{'-'.join(variant)}.root")
        args = [writer, path] + [v for v in variant if v != "small"]
        subprocess.run(args, check=True)
        check(path)


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])
