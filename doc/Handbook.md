# Installation

Amy is distributed as source code and must be built on every platform.
Release tarballs are available from the
[GitHub releases page](https://github.com/thgreiner/amy/releases).

Amy uses the autoconf utility to configure operating system dependent
details. The standard procedure to build Amy is to issue the commands
`./configure && make && make install`. This will configure Amy for your
platform, compile and install it in `/usr/local`.

A git checkout does not contain the `configure` script; run
`autoreconf -f -i` once to generate it. The network file is stored with
Git LFS. See the `README.md` for the complete procedure.

| Option | Description |
|----|----|
| `--enable-mt` | Enable multithreaded search. |
| `--prefix=DIR` | Install into `DIR` instead of `/usr/local`. No root is needed for a directory of your own, and Amy finds its books and network in `DIR/share/amy` from any working directory. |

# Configuration

Several runtime options of Amy can be configured by a resource file. Amy
looks for the resource file in the current directory. The resource file
is named `.amyrc` (typically used on Unix/Linux platforms) or `Amy.ini`
(typically used on Windows).

A typical resource file might look like this:

```ini
#
# Sample .amyrc
#
# Use 20 MB of hashtables:
ht=20m
#
# Look for tablebases on /space/TB
tbpath=/space/TB
#
# Use 2 processors for parallel search
cpu=2
#
# Enable game autosaving to allow booklearning
autosave=true
#
# Log root position evaluations (see table below)
evallog=true
#
# Add randomness to book move selection and evaluation (default: false)
fuzz=false
#
# Play moves from the opening book (default: true)
book=true
```

| Option | Description |
|----|----|
| autosave | If set to `true` games played by Amy will be automatically saved. This also enables booklearning. |
| book | If set to anything other than `true`, Amy does not play moves from its opening book. Default is `true`. A graphical user interface can override this with the `OwnBook` option. |
| cpu | Specifies the number of cpu to use for parallel search. |
| evallog | If set to `true`, Amy logs the evaluation of each searched root position to `evaluation_log.bin` (binary BPD format) in all modes. During selfplay, evaluations are logged unconditionally. |
| fuzz | Adds randomness to book move selection and evaluation if set to `true` |
| ht | Determines the size of the hashtable. Use the suffixes `k` to specify the size in kilobytes or `m` to specify the size in megabytes. |
| tbpath | Specifies the path where the endgame tablebases are located. |

# Neural network weights

Since version 0.9.8 Amy evaluates positions with a quantized neural
network (NNUE). The trained network is loaded at startup. The
compressed format is preferred, so the following paths are tried in
order:

1. `nets/amy.net.z` in the working directory — dev workflow, and an
   override for installed binaries;
2. `nets/amy.net` in the working directory (uncompressed);
3. the installed `amy.net.z` in `$(pkgdatadir)` (e.g.
   `/usr/local/share/amy/amy.net.z` after `make install`);
4. the installed `amy.net` in `$(pkgdatadir)`.

If no net is found, Amy prints "No net found." and keeps running, but
with zeroed weights the evaluation is a constant (bias only) that does
not depend on the position.

The training pipeline (Python/MLX) lives in `training-mlx/` — see
`training-mlx/README.md` for setup, usage, and the bit-exact
verification against the C engine.

# Interactive commands

## Introduction

Several features of Amy (e.g. opening book creation, running test
suites) are accessible only via the interactive command interface.

## Creating an opening book

Opening books are created or updated using the `bookup` command. It
expects the filename of a PGN file containing one or more games in the
PGN format. While parsing the PGN file Amy will output a dot for every
hundred games read as a progress indicator:

```console
White(1): bookup ClassicGames.pgn
   Parsing PGN file PGN/ClassicGames.pgn. '.'= 100 Games
......................................................................(7000)
...........................................................(12936)
```

The opening book created is stored in a file name `Book.db`.

## Flattening an opening book

An opening book created from a PGN file will contain many lines which
will never be played by Amy since they occur only once in the book. You
can remove these lines by flattening the book. This process removes all
entries which occur less frequently than some threshold:

```console
White(1): flatten 5
Flattening book with threshold 5
Read 183189 entries, wrote 5272 entries
```

The `flatten` command produces a file `Book2.db`. This file can be used
instead of the standard opening book `Book.db`.

## Running test suites

You can run a test suite in EPD format with the `test` command.
Typically you will first set a time limit using the `level` as in the
following example:

```console
White(1): level fixed/1
White(1): test EPD/wacnew.epd
…
solved 295 out of 300  (BT2630 = 2615, LCT2 = 10750, BS2830 = 2814)
-----------------------------------------------
```

The output reproduced above is from a real test run on an Intel
Core i7-1165G7 @ 2.80GHz laptop. Out of the 300 test positions
included in the "Win At Chess" test suite Amy solved 295 at 1 second per
test.

To simplify the evaluation of several standard test suites Amy outputs
the scores as calculated by the formulae given for the test suites
BT2630, LCT2 and BS2830.

## Selfplay

Amy can play a game against itself using the `self` command. It
optionally takes the number of games to play, as in the following
example which plays two games:

```console
White(1): self 2
```

Finished selfplay games are appended to `selfplay.pgn`.

## Creating BPD test data

The `bpd-test` command writes a set of test positions in the binary
position (BPD) format, the same format used for `evaluation_log.bin`,
to a file:

```console
White(1): bpd-test bpd_test.bin
```

## BPD files statistics

The `bpd_stats` tool is part of the source distribution (built in
`src/` but not installed). It reads a BPD file
(such as `evaluation_log.bin`) and reports statistics about the logged
positions and evaluations:

```console
./bpd_stats evaluation_log.bin
```

## Running the engine unit tests

Amy ships with an internal unit test suite covering the engine's
internal components (position database, attack maps, BPD format, NNUE,
and more). It is aimed at engine development; do not confuse it with
the `test` command above, which plays EPD test suites to measure
playing strength.

Run all suites with the `--test` command line option:

```console
Amy --test
```

Amy executes the suites, prints `All tests passed.` on success, and
exits.

# Using a graphical user interface

Amy supports the `xboard` chess engine interface which is used by
`xboard` and `winboard`. Amy answers the xboard `protover` command
with a feature handshake, and supports the `setboard`, `ping` and
`feature` commands.

Amy announces one engine option, the checkbox `OwnBook` (default: on).
A graphical user interface that supports xboard engine options shows it
in its engine settings and sends `option OwnBook=0` to stop Amy from
playing moves from its opening book.

To use Amy with `xboard` use the `-fcp` like this: `xboard -fcp Amy`.
This example assumes that your `PATH` variable contains the path to the
Amy executable.
