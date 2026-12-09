![main branch](https://github.com/thgreiner/amy/actions/workflows/c-cpp.yml/badge.svg)
![License](https://img.shields.io/github/license/thgreiner/amy)

What is Amy?
============

Amy is a chess engine. It speaks the xboard protocol and uses endgame
tablebases and an opening book. Since version 0.9.8 Amy uses a neural net
for evaluation.

Amy is distributed as source code; release tarballs are available from the
[GitHub releases page](https://github.com/thgreiner/amy/releases). Build
instructions, usage, and the full command reference are in the
[handbook](doc/Handbook.md).

Copyright
=========

Amy is distributed under the BSD 2-Clause License. You should find a file
`LICENSE` in the Amy distribution containing this license.

Please note that Amy uses tablebase code developed and copyrighted by
Eugene Nalimov. This code is *not* under the BSD License.

Building Amy
============

On Un*x or Linux systems this is very simple:

	./configure
	make

Specify optimization when configuring: compile with `-O3` (ideally together
with `-march=native`) so that the neural net arithmetic can be vectorized to
AVX (x86) / NEON (ARM) instructions; otherwise performance will be much
lower:

	export CFLAGS='-O3 -march=native'
	export CXXFLAGS=$CFLAGS
	./configure
	make

On Windows systems, thanks to Dann Corbit (dcorbit@solutionsiq.com) Amy
compiles as well. I am afraid I cannot give any details about how to get
this going.

Building a parallel version
===========================

Amy uses ABDADA as a parallel search algorithm; see `search.c` for
reference. To enable ABDADA pass `--enable-mt` to configure.

Note that you need POSIX threads (pthreads) on your system to use the parallel search.

Invoking Amy
============

Just type `Amy`. To use a 10 MB hashtable:

	Amy -ht 10m

If you build a parallel version, you can supply the number of threads
Amy should use:

	Amy -ht 10m -cpu 2

These options can also be set in an `.amyrc` file in the current
directory; see the handbook for all available options.

NNUE evaluation
===============

The trained network file (`amy.net` or its compressed form
`amy.net.z`) is loaded at startup; see the handbook for the search
paths and what happens when no net is found.

The training pipeline (Python/MLX) lives in `training-mlx/` — see
`training-mlx/README.md` and `training-mlx/AGENTS.md` for setup, usage,
and the bit-exact verification against the C engine.

Thanks
======

- to Dann Corbit for porting Amy to Win32

- to Allen Lake for tuning Amy's timing algorithm