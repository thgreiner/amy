"""Regenerate tests/data/nn_extract_golden.json from the C library.

Usage: python tools/make_nn_extract_golden.py [BPD_FILE]

The default input is tests/data/bpd_test.bin (the frozen 5-record
cross-implementation fixture).  The golden file is the complete
output of the C extraction library (nn_extract_features, via
cfeatures) for that input: it freezes the ABI (row widths, the
phase masks' width, the per-record phase_index) and the index
values for the whole batch.  The hand-computed tests in
tests/test_cfeatures.py and the C unit tests in src/test_nn_extract.c
are the independent anchors; this file just makes drift in the
middle (e.g. a changed plane layout) visible.
"""

import json
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO))
from amy_training_nnue import cfeatures  # noqa: E402

FEATURE_FIELDS = ("feat_w", "feat_b", "pfeat_w", "pfeat_b", "afeat_w", "afeat_b")


def main() -> None:
    bpd_path = (
        Path(sys.argv[1])
        if len(sys.argv) > 1
        else REPO / "tests" / "data" / "bpd_test.bin"
    )
    raw = bpd_path.read_bytes()
    n = len(raw) // cfeatures.RECORD_SIZE
    assert n * cfeatures.RECORD_SIZE == len(raw), "trailing partial record"
    ex = cfeatures.extract(raw, n)

    records = []
    for i in range(n):
        rec = {
            "valid": int(ex.valid[i]),
            "turn": int(ex.turn[i]) if ex.valid[i] else None,
            "score": int(ex.score[i]) if ex.valid[i] else None,
            "phase_index": int(ex.phase_index[i]),
        }
        for field in FEATURE_FIELDS:
            row = getattr(ex, field)[i]
            rec[field] = row[row >= 0].tolist()
        records.append(rec)

    out = REPO / "tests" / "data" / "nn_extract_golden.json"
    out.write_text(json.dumps({"records": records}, indent=1) + "\n")
    print(f"wrote {out} ({n} records, {int(ex.valid.sum())} valid)")


if __name__ == "__main__":
    main()
