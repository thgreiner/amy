"""Tests for the C feature-extraction bindings (T2).

The C library is the reference implementation of feature generation;
these tests pin its ABI and output:

- test_constants: the exported architecture constants.
- test_constants_sync: C-exported constants vs the Python constants
  (the machine-checked C-is-source-of-truth invariant).
- test_golden_bpd_test_bin: the 5-record BPD fixture through the full
  extraction, compared against a committed golden file (generated
  from the C library with tools/make_nn_extract_golden.py; the
  hand-computed cases below and the C unit tests in
  src/test_nn_extract.c are the independent anchors).
- test_attack_features_hand_computed: attack plane indices from hand
  computation, covering both feature blocks (opponent-attacks-own
  planes 0..19 and own-attacks-own planes 20..39), the piece-type-
  specific victim ranges (pawn: knight/rook only), and the
  same-type from < to deduplication.
- test_invalid_records_cross: C validation (the arbiter) and
  BpdRecord.validate() agree on a battery of invalid records.
- test_parity_with_python_features: C piece/pawn indices are
  bit-identical to the (soon retired) Python oracle on the whole
  frozen selfplay sample.
"""

import json
from pathlib import Path

import numpy as np

from amy_training_nnue import cfeatures
from amy_training_nnue.bpd import (
    RECORD_SIZE,
    BpdRecord,
    encode_board,
)
from amy_training_nnue.dataset import BpdDataset
from amy_training_nnue.features import (
    ACCUMULATOR_SIZE,
    ATTACK_PLANE_SIZE,
    N_ATTACK_FEATURES,
    N_FEATURES,
    N_PAWN_FEATURES,
    NN_PHASE_COUNT,
    feature_indices,
    pawn_feature_indices,
)
from tests.test_features import _board_from_epd

DATA = Path(__file__).parent / "data"


def _active(row):
    """The front-packed active indices of one feature row."""
    return row[row >= 0].tolist()


def test_constants():
    k = cfeatures.constants()
    assert k.n_features == 11 * 32 * 64
    assert k.n_pawn_features == 4560
    assert k.n_attack_features == 2 * 20 * ATTACK_PLANE_SIZE
    assert k.accumulator_size == 256
    assert k.max_piece_features == 36
    assert k.max_pawn_features == 128
    assert k.max_attack_features == 48
    assert k.phase_count == 8


def test_constants_sync():
    """The C-exported architecture constants must match the Python
    constants (a machine-checked invariant, replacing the doc-level
    "must match neural_net.c").  If the C architecture changes, this
    fails until the Python side is updated."""
    k = cfeatures.constants()
    assert k.n_features == N_FEATURES
    assert k.n_pawn_features == N_PAWN_FEATURES
    assert k.n_attack_features == N_ATTACK_FEATURES
    assert k.accumulator_size == ACCUMULATOR_SIZE
    assert k.phase_count == NN_PHASE_COUNT
    # Row-width caps: the Python ABI literals in cfeatures.py.
    assert k.max_piece_features == cfeatures.MAX_PIECE_FEATURES
    assert k.max_pawn_features == cfeatures.MAX_PAWN_FEATURES
    assert k.max_attack_features == cfeatures.MAX_ATTACK_FEATURES


def _phase_masks(board: np.ndarray) -> tuple[list[int], int]:
    """Python oracle for nn_phase_masks()/nn_phase_index(): total
    non-pawn pieces (both sides), buckets of two (count / 2, clamped
    to 7), plus the adjacent phase at a bucket boundary (counts
    1..15: the higher phase for odd counts, the lower one for even
    counts).  Returns (masks, phase_index)."""
    count = int(np.sum((np.abs(board) >= 2) & (np.abs(board) <= 5)))
    phase = min(count // 2, NN_PHASE_COUNT - 1)
    masks = [0] * NN_PHASE_COUNT
    masks[phase] = 1
    if phase < NN_PHASE_COUNT - 1 and count % 2 == 1:
        masks[phase + 1] = 1
    if phase > 0 and count % 2 == 0:
        masks[phase - 1] = 1
    return masks, phase


def test_phase_masks_cross():
    """The C library's per-record active-phase masks and phase index
    must match the Python oracle on a battery of positions covering
    every phase, both boundary orientations, and the count clamp
    (EPDs verified against the C pipeline)."""
    specs = [
        # (epd, expected count, expected masks, expected phase_index)
        ("8/8/8/8/8/8/8/K6k w - -", 0, [1, 0, 0, 0, 0, 0, 0, 0], 0),
        ("r7/8/8/8/8/8/4K2k/8 w - -", 1, [1, 1, 0, 0, 0, 0, 0, 0], 0),
        ("3r1r2/8/8/8/8/8/4K2k/8 w - -", 2, [1, 1, 0, 0, 0, 0, 0, 0], 1),
        ("2R1r1r1/8/8/8/8/8/4K2k/8 w - -", 3, [0, 1, 1, 0, 0, 0, 0, 0], 1),
        ("3rr3/8/8/8/8/8/2RRR3/K6k w - -", 5, [0, 0, 1, 1, 0, 0, 0, 0], 2),
        ("3rr3/8/8/8/8/8/2RRRR2/K6k w - -", 6, [0, 0, 1, 1, 0, 0, 0, 0], 3),
        ("3rrrr1/8/8/8/8/8/2RRRR2/K6k w - -", 8, [0, 0, 0, 1, 1, 0, 0, 0], 4),
        ("rrrrrrrr/8/8/8/8/8/4RR2/K6k w - -", 10, [0, 0, 0, 0, 1, 1, 0, 0], 5),
        ("rrrrrrrr/8/8/8/8/8/2RRRR2/K6k w - -", 12, [0, 0, 0, 0, 0, 1, 1, 0], 6),
        (
            "rrrrrrrr/8/8/8/8/8/1RRRRRR/K6k w - -",
            14,
            [0, 0, 0, 0, 0, 0, 1, 1],
            7,
        ),
        (
            "rrrrrrrr/8/8/8/8/8/RRRRRRR1/K6k w - -",
            15,
            [0, 0, 0, 0, 0, 0, 0, 1],
            7,
        ),
        (
            "rrrrrrrr/8/8/8/8/8/RRRRRRRR/K6k w - -",
            16,
            [0, 0, 0, 0, 0, 0, 1, 1],
            7,
        ),
    ]
    for epd, count, expected, expected_index in specs:
        board = _board_from_epd(epd)
        assert int(np.sum((np.abs(board) >= 2) & (np.abs(board) <= 5))) == count, epd
        rec = encode_board(board, 0, 0)
        ex = cfeatures.extract(rec.encode(), 1)
        assert ex.valid[0] == 1, epd
        assert ex.phase[0].tolist() == expected, (epd, ex.phase[0].tolist())
        assert ex.phase[0].tolist() == _phase_masks(board)[0], epd
        assert ex.phase_index[0] == expected_index, epd
        assert ex.phase_index[0] == _phase_masks(board)[1], epd


def test_phase_masks_invalid_zero():
    """Invalid records carry an all-zero phase row and phase_index 0
    (like their all -1 feature rows)."""
    board = _board_from_epd("4K3/8/8/8/8/8/8/8 w - -")  # no black king
    rec = encode_board(board, 0, 0)
    ex = cfeatures.extract(rec.encode(), 1)
    assert ex.valid[0] == 0
    assert (ex.phase[0] == 0).all()
    assert ex.phase_index[0] == 0


def test_golden_bpd_test_bin():
    data = (DATA / "bpd_test.bin").open("rb").read()
    ex = cfeatures.extract(data, len(data) // RECORD_SIZE)
    golden = json.load((DATA / "nn_extract_golden.json").open())
    assert len(golden["records"]) == len(ex.valid)
    for i, rec in enumerate(golden["records"]):
        assert ex.valid[i] == rec["valid"], i
        assert ex.phase_index[i] == rec["phase_index"], i
        if not rec["valid"]:
            continue
        assert ex.turn[i] == rec["turn"]
        assert ex.score[i] == rec["score"]
        for field in (
            "feat_w",
            "feat_b",
            "pfeat_w",
            "pfeat_b",
            "afeat_w",
            "afeat_b",
        ):
            assert _active(getattr(ex, field)[i]) == rec[field], (i, field)


def test_attack_features_hand_computed():
    def extract_epd(epd, turn, score):
        board = _board_from_epd(epd)
        rec = encode_board(board, turn, score)
        return cfeatures.extract(rec.encode(), 1)

    # Black B c5 attacks white P b4: a feature of the WHITE side
    # (opponent-attacks-own block, planes 0..19), in the white
    # canonical frame (K e1 -> mirror 7): the (Bishop, Pawn) plane 7,
    # attack-pair index 338 (the enumeration index of the mirrored
    # pair c5^7 = 37, b4^7 = 30 within the bishop's attack set).
    ex = extract_epd("4k3/8/8/2b5/1P6/8/8/4K3 w - -", 0, 7)
    assert ex.valid[0] == 1
    assert (ex.feat_w[0] >= 0).sum() == 3
    assert (ex.feat_b[0] >= 0).sum() == 3
    assert (ex.pfeat_w[0] >= 0).sum() == 0
    # (Bishop, Pawn): plane 2 + 5 (knight's five defenders) + 0 = 7.
    assert _active(ex.afeat_w[0]) == [ATTACK_PLANE_SIZE * 7 + 338]
    # The reverse direction (P b4 "attacking" B c5) is not a feature:
    # a pawn's victim range is knight/rook only.
    assert (ex.afeat_b[0] == -1).all()

    # White N f3 attacks black P g5: a feature of the BLACK side
    # (opponent-attacks-own block), in the black canonical frame
    # (k e8 -> flip 0x38 + mirror 7, i.e. 0x3f): the (Knight, Pawn)
    # plane 2, attack-pair index 230 (mirrored pair f3^0x3f = 42,
    # g5^0x3f = 25).
    ex = extract_epd("4k3/8/8/6p3/8/5N2/8/4K3 w - -", 0, -12)
    assert ex.valid[0] == 1
    # (Knight, Pawn): plane 2 (knight's first defender is the pawn).
    assert _active(ex.afeat_b[0]) == [ATTACK_PLANE_SIZE * 2 + 230]
    # The black pawn g5 attacks the empty squares f4/h4: no feature.
    assert (ex.afeat_w[0] == -1).all()

    # White B c1 attacks black N f4 unblocked: a sliding (magic
    # bitboard) attack, the path that needs the engine's precomputed
    # tables (init_all) — it is empty if the library forgot to init.
    # Black side's set, the (Bishop, Knight) plane 8 (bishop's second
    # defender), black frame (0x3f): attack-pair index 541 for the
    # mirrored pair c1^0x3f = 61, f4^0x3f = 34.
    ex = extract_epd("4k3/8/8/8/5n2/8/8/2B1K3 w - -", 0, 3)
    assert ex.valid[0] == 1
    assert _active(ex.afeat_b[0]) == [ATTACK_PLANE_SIZE * 8 + 541]
    # The bishop's path reaches no white piece; nothing else attacks.
    assert (ex.afeat_w[0] == -1).all()

    # Own pieces attacking own pieces (AM_OFFSET_DEFENDER block,
    # planes 20..39): R a1's east ray ends on the friendly R e1 (the
    # first blocker square is part of atkTo); the (Rook, Rook) plane
    # is 14, plus the 20-plane offset = 34, attack-pair index 101
    # for the mirrored pair a1^7 = 7, e1^7 = 3, white frame.
    # Same-type attacks are deduplicated to from < to, so the e1->a1
    # and h1->e1 directions are dropped (the h1->e1 ray is blocked
    # by the king on f1 anyway).
    ex = extract_epd("4k3/8/8/8/8/8/8/R3RK1R w - -", 0, 0)
    assert ex.valid[0] == 1
    assert _active(ex.afeat_w[0]) == [ATTACK_PLANE_SIZE * 34 + 101]
    assert (ex.afeat_b[0] == -1).all()


def _records():
    """(name, epd, turn, score, ep_sq_or_-1) of the validation battery."""
    return [
        ("startpos", "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq -", 0, 0, -1),
        ("pawn rank 8", "P3k3/8/8/8/8/8/8/4K3 w - -", 0, 0, -1),
        ("pawn rank 1", "R3K2P/8/8/8/8/8/8/4k3 w - -", 0, 0, -1),
        ("no black king", "4K3/8/8/8/8/8/8/8 w - -", 0, 0, -1),
        ("two white kings", "3Kk3/8/8/8/8/8/8/4K3 w - -", 0, 0, -1),
        ("EP rank 4", "4k3/8/8/8/8/4P3/8/4K3 b - -", 1, 0, 28),
        ("EP rank 3", "4k3/8/8/8/4P3/8/4P3/4K3 b - -", 1, 0, 20),
    ]


def test_invalid_records_cross():
    expected_invalid = {
        "pawn rank 8",
        "pawn rank 1",
        "no black king",
        "two white kings",
        "EP rank 4",
    }
    for name, epd, turn, score, ep in _records():
        board = _board_from_epd(epd)
        rec = encode_board(board, turn, score, ep=ep)
        ex = cfeatures.extract(rec.encode(), 1)
        problems = rec.validate()
        assert ex.valid[0] == (0 if name in expected_invalid else 1), name
        assert bool(problems) == (name in expected_invalid), (
            name,
            problems,
        )
        if name in expected_invalid:
            # Invalid rows are all -1 on every side.
            for field in (
                "feat_w",
                "feat_b",
                "pfeat_w",
                "pfeat_b",
                "afeat_w",
                "afeat_b",
            ):
                assert (getattr(ex, field)[0] == -1).all(), (name, field)


def test_parity_with_python_features():
    """C and the Python oracle must agree bit-for-bit on piece and
    pawn indices (order-insensitive: accumulator sums are
    commutative)."""
    raw = (DATA / "selfplay_sample.bin").read_bytes()
    n = len(raw) // RECORD_SIZE
    ex = cfeatures.extract(raw, n)
    assert ex.valid.all()
    for i in range(n):
        rec = BpdRecord.decode(raw, i * RECORD_SIZE)
        board = rec.board()
        w, b = feature_indices(board)
        pw, pb = pawn_feature_indices(board)
        assert sorted(_active(ex.feat_w[i])) == sorted(w.tolist()), i
        assert sorted(_active(ex.feat_b[i])) == sorted(b.tolist()), i
        assert sorted(_active(ex.pfeat_w[i])) == sorted(pw.tolist()), i
        assert sorted(_active(ex.pfeat_b[i])) == sorted(pb.tolist()), i


def test_dataset_smoke():
    ds = BpdDataset([str(DATA / "selfplay_sample.bin")])
    k = cfeatures.constants()
    assert ds.n == 59980
    assert ds.n_invalid == 0
    assert ds.feat_w.shape == (ds.n, k.max_piece_features)
    assert ds.pfeat_w.shape == (ds.n, k.max_pawn_features)
    assert ds.afeat_w.shape == (ds.n, k.max_attack_features)
    assert (ds.target == ds.score.astype(np.float32) / 10000.0).all()
    tr, va = ds.split()
    assert len(tr) + len(va) == ds.n
