# Change Log

## [Unreleased]

* Xboard protocol: new engine option `OwnBook`, announced as
  `feature option="OwnBook -check 1"` and set with
  `option OwnBook=0` / `option OwnBook=1`, to stop Amy from playing
  moves from its opening book
* New `book` rc option: `book=false` switches the opening book off
* rc file: boolean options (autosave, evallog, fuzz, book) also
  accept `1` as true
* Build: `autogen.sh` runs `autoreconf -f -i` and now works in a fresh
  checkout (it failed with "required file 'config.h.in' not found")
* Build: fix parallel builds (`make -j`), which started `./Amy` to
  create `Eco.db` before the binary was linked; use `rm -f` for
  `Book.db`
* README: describe the complete build from a git checkout (required
  packages, Git LFS network file, `autoreconf`, `--prefix`)

## [0.9.8] 2026-12-13

* Replace the classical heuristic evaluation with a quantized neural
  network (NNUE): 256-wide accumulator network with king-bucketed
  piece framing, pawn pair features, attack and defend map features
  (per attacker/defender piece-type planes),
  and 8 per-game-phase hidden/output branches (selected by total piece
  count of knights, bishops, rooks, and queens of both sides)
* New `amy.net` weights file format in `nets/` with per-layer
  int8/int16/int32 quantization and optional LZAV compression
  (`amy.net.z`); a retrained network is required. The engine announces
  the active network to the GUI via `feature myname`
* Remove the classical evaluation, its parameter configuration
  (`conf`, `conf-save`, `-conf`) and the YAML parser
* Training pipeline support: log root position evaluations to
  `evaluation_log.bin` (new `evallog` rc option, binary BPD format,
  now including the game result), new `bpd-test` command and
  `bpd_stats` tool for the same format, `nn_crosscheck` tool and
  `nn_extract` library to verify and reproduce feature generation
  against the Python reference, Python training code imported from
  `amy-training-nnue` into `training-mlx/`
* New `self` command: play N games of selfplay, appended to
  `selfplay.pgn`
* New `fuzz` rc option: adds randomness to book move selection,
  evaluation and search
* Search: rework history scoring (gravity, int16 values, malus for
  history moves, low ply history), reduce extensions, simplify null
  move, use thread-specific random state, track MaxPos per side from
  a running average of evaluation variance
* Xboard protocol: replace the obsolete `edit` command with
  `setboard`, answer `protover` with a feature handshake, implement
  `ping`/`pong`, report mate scores on the +/-100000 scale
* Hashtables: use R/W-locks instead of mutexes, store the full
  position key in entries, fix CPU time increment in MP mode
* Use linenoise for interactive line editing on POSIX systems
* New logo
* Bug fix: xboard mode
* Bug fix: interposition generation in evasions (`next_evasion`);
  add shallow perft test covering the move generators
* Convert eco.pgn to UTF-8
* Remove obsolete `--with-dbpath` (rocksdb) configure option


## [0.9.7] 2025-01-08

* Refactor connected passed pawn scoring
* Bug fix: opposite colored bishop evaluation
* Bug fix: promotion piece parsing


## [0.9.6] 2025-01-07

* Refactored search move generation
* Replaced several lookup tables by small functions
* Fixed: "new" command should reset time ([#11](https://github.com/thgreiner/amy/issues/11))
* Fixed several bugs in the evaluation function detected by symmetry testing
* Started work on reading evaluation parameters from YAML file (unfinished)
* Changes for Windows compatibility contributed by Jim Ablett


## [0.9.5] 2024-12-10

* Fixed a lot of compiler warnings
* Refactored MP hashtable code
* Attack generation now uses magic bitboards
* Replace the docbook version of the handbook with a markdown version


## [0.9.4] 2024-11-27

* Removed BerkeleyDB and implemented AVL tree for opening book
  and ECO database


## [0.9.3] 2021-03-14

* Several bug fixes and clean ups
* Modernized autoconf / automake setup
* Refactored bitbanging code


## [0.9.2]

* Added selfplay
* Use clang-format to format code


## [0.9.1]

* Several bug fixes and clean ups
* split single mutex into multiple ones to improve MP performance


## [0.8.7]

* Bug fixes and clean up in the evaluation function
* Revert changes to search extensions made between 0.8.4 and 0.8.6


## [0.8.6]

* Try to really fix the XBoard/WinBoard bug. Thanks to Leo Dijksmann for
  pointing me in the right direction.


## [0.8.5]

* Try to work around a bug in XBoard/WinBoard related to long PV output


## [0.8.4]

* Added 'perft' command
* Added simple book learning
* Truly randomize book selection
* Add documentation in docbook format


## [0.8.3]

* Changes to evaluation function
* Removed --enable-asm option, since I am too stupid to configure 
  automake/autoconf to support it in a sensible way.


## [0.8.2]

* Merged timing changes by Allen Lake
* Use xboard "feature" command


## [0.8.1]

* Bug fix in timing code
* Bug fix in analysis mode
* README fixes


## [0.8]

* Now recognizes Amy.ini *and* .amyrc
* IMPORTANT: Copyright notice for Eugene Nalimov's tablebase code


## [0.7]

* Fixed a couple of minor glitches which were discovered by Dann Corbit when
  porting Amy to Windows
* Fixed several bugs in the parallel search (EGTB code, pawnFacts)
* Added analyze mode
* Added .amyrc
* New time allocation strategy
* Changes to book handling
* Several minor changes to the evaluation function
