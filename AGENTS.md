# AGENTS.md

Guidance for AI assistants working with code in this repository.

## Project

Amy is an xboard-compatible chess engine (version 0.9.8-pre), written in C/C++
and built with autotools. It uses an opening book (PGN-based, with learning),
Nalimov-style endgame tablebases, and a quantized NNUE neural network for
evaluation. The NNUE training pipeline lives in `training-mlx/` (imported from
the `amy-training-nnue` project, with its own `AGENTS.md`). Licensed under
BSD 2-Clause (tablebase code by Eugene Nalimov is *not* BSD).

This checkout is a built working tree: it contains generated autotools files and
compiled objects/binaries (see `.gitignore`). Do not commit build artifacts.

## Build

```bash
# From scratch (regenerate autotools files if configure is missing)
autoreconf -f -i   # only needed after touching configure.ac / Makefile.am
./configure
make

# Optimized build
export CFLAGS='-O3 -march=native'
export CXXFLAGS=$CFLAGS
./configure
make

# Parallel version (simple parallel search, requires pthreads)
./configure --enable-mt
make
```

The build also produces `libamy_nn_extract.dylib` in `src/` — a ctypes
feature-extraction library for the Python NNUE training pipeline in
`training-mlx/` (see `src/nn_extract.c`).

Code style is enforced with clang-format: `make format` (runs in `src/` and `include/`).

## Test

- Unit tests: `make check` (or directly `./Amy --test`).
  Tests live in `src/test_*.c` with declarations in `include/test_*.h`, and are
  invoked from `main_run_tests()` in `src/main.c`. Add new tests to that function.
- The `nn_crosscheck` binary (`src/nn_crosscheck.c`) loads `nets/amy.net`
  (or the compressed `nets/amy.net.z`), builds positions from EPD files, and
  dumps accumulators/scores so the engine's NNUE evaluation can be verified
  bit-exact against the Python implementation in `training-mlx/`.
- **Verify with `make distcheck`** before considering a change done: it builds the project
  in a clean tree and re-runs the test suite, catching anything that only breaks from a
  pristine state.
- GitHub Actions (`.github/workflows/c-cpp.yml`) runs
  `autoreconf -f -i && ./configure && make && make check && make distcheck` on Ubuntu —
  keep the code CI-clean.

## Run

```bash
./Amy                     # start (xboard protocol)
./Amy -ht 10m             # 10 MB hashtable
./Amy -ht 10m -cpu 2      # parallel build: 2 search threads
./Amy --test              # run the unit tests
```

Configuration: options (`ht`, `tbpath`, `cpu`, `autosave`, `evallog`,
`fuzz`) are set in `.amyrc` (or `Amy.ini` on Windows) in the current
directory; see `doc/Handbook.md`.

## Key Components

- `src/`, `include/`: engine implementation.
  - **Search**: `search.c` — null-move search; simple parallel search (helper
    threads with cloned positions and shuffled move orders) when built with `--enable-mt`.
  - **Evaluation**: `neural_net.c` (NNUE, the sole evaluator);
  - **NNUE features**: `attack_map.c` (attack & defend map features),
    `nn_extract.c` (shared feature-index generation + ctypes extraction for
    training).
  - **Neural weights**: `nets/amy.net` (quantized weights; the LZAV-compressed
    `nets/amy.net.z` is the canonical artifact and what gets installed). The
    weight format and integer pipeline are documented in `training-mlx/README.md`.
  - **Opening book & ECO**: `bookup.c`, `eco.c`, `dbase.c` (AVL-tree database; BerkeleyDB was
    removed in 0.9.4). Runtime files: `Book.db`, `Eco.db`.
  - **Learning**: `learn.c`.
  - **BPD (position/eval logging)**: `bpd.c`, `bpd_stats.c` (BPD file statistics).
  - **Tablebases**: `mytb.cpp`, `tbindex.cpp`, `tbdecode.c`; tablebase files in `TB/`
    (`TB/download.sh` fetches them).
- `PGN/`: sample/tourney PGNs used to build the book (`bookup`/`eco` commands).
- `EPD/`: EPD test files.
- `nets/`: the NNUE weight file (`amy.net`, `amy.net.z`).
- `training-mlx/`: Python NNUE training app (MLX); read its `AGENTS.md` /
  `README.md` before touching the weight format or feature generation.
- `doc/Handbook.md`: user documentation.
- `CHANGELOG.md`: release notes — keep up to date.

## Conventions

- C89-ish C (except the C++ tablebase files); format with `make format`.
- Prefer self-documenting code (descriptive names, small functions) over comments.
  Don't add comments unless the code genuinely can't explain itself — e.g. a single
  line capturing non-obvious protocol or algorithm knowledge is acceptable, but no
  explanatory comment blocks.
- Verify changes with `make distcheck` (full clean-tree build + tests) before calling work complete.
- NNUE changes must stay numerically in sync with `nn_crosscheck.c` and with
  the Python training pipeline in `training-mlx/`; verify with the cross-check
  before shipping weight format changes.

### Commit messages

- Subject line: one line, imperative mood ("Add", "Fix", "Update ..."),
  under ~70 characters, no trailing period.
- Body: optional; for non-obvious changes add a short paragraph (wrapped
  at ~72 chars) saying what and why, not how.
- One logical change per commit; don't mix refactoring with behavior
  changes.
- Don't commit build artifacts or runtime files (see .gitignore).
- Don't mention AI assistance in the commit message.
