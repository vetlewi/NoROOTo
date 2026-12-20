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
        "matrices/large;1",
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
    large = f["matrices/large"].values(flow=True)
    expected = np.zeros((3002, 1002))
    for x in range(0, 3002, 7):
        expected[x, x % 1002] = x
    np.testing.assert_array_equal(large, expected)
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
