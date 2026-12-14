#!/bin/sh
# Generate the autoconf/automake build system (configure, Makefile.in,
# config.h.in) in a fresh git checkout, or regenerate it after editing
# configure.ac or any Makefile.am.
set -e
autoreconf -f -i
