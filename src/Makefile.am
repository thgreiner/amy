bin_PROGRAMS = Amy
noinst_PROGRAMS = nn_crosscheck bpd_stats

# NB: these lists cannot use $(wildcard)/$(filter): automake 1.19 tries to
# extract concrete file names from _SOURCES values (for the dist list and
# object list) and mangles nested make functions.
# Adding a .c file here is the price of using automake for this.
amy_core_sources = attack_map.c bitboard.c bpd.c bookup.c commands.c dbase.c \
                   eco.c hashtable.c heap.c intset.c init.c learn.c \
                   magic.c mates.c movedata.c mytb.cpp neural_net.c next.c \
                   nn_extract.c outlier.c pgn_read.c pgn_write.c probe.c random.c \
                   running_average.c recog.c search.c search_io.c \
                   state_machine.c strbuf.c swap.c time_ctl.c tree.c utils.c

amy_test_sources = test_attack_map.c test_bpd.c \
                   test_dbase.c test_intset.c test_neural_net.c \
                   test_next.c test_nn_extract.c test_pgn_write.c \
                   test_running_average.c test_strbuf.c test_utils.c

Amy_SOURCES = $(amy_core_sources) $(amy_test_sources) main.c
nn_crosscheck_SOURCES = $(amy_core_sources) $(amy_test_sources) nn_crosscheck.c
bpd_stats_SOURCES = bpd_stats.c tree.c

if HAVE_LINENOISE
Amy_SOURCES += linenoise.c
nn_crosscheck_SOURCES += linenoise.c
endif

# ctypes feature-extraction library for the Python training pipeline
# (see nn_extract.c).  Links the
# already-compiled core objects (without the test code) into a shared
# library that the Python side loads with ctypes.  Hand-rolled instead
# of libtool so the same objects can feed both the Amy binary and the
# library; on macOS arm64 plain objects are position-independent.
# Built only on macOS Apple Silicon (see BUILD_NN_EXTRACT in configure.ac).
if BUILD_NN_EXTRACT
nn_extract_objects = $(addsuffix .o, \
	$(basename $(filter-out test_%.c, $(amy_core_sources))))

if HAVE_LINENOISE
nn_extract_objects += linenoise.o
endif

libamy_nn_extract.dylib: $(nn_extract_objects)
	$(CXX) $(CXXFLAGS) $(AM_CFLAGS) -shared -o $@ $(nn_extract_objects)

all-local: libamy_nn_extract.dylib
endif

AM_CFLAGS=-I$(top_srcdir)/include

pkgdata_DATA = Eco.db Book.db

EXTRA_Amy_SOURCES = tbindex.cpp tbdecode.c

# The databases are created by running Amy itself, so the binary must be
# linked first.  The order-only prerequisite keeps parallel builds
# (make -j) from starting ./Amy before it exists, without rebuilding the
# databases on every relink.
Eco.db: ${srcdir}/../PGN/eco.pgn | Amy$(EXEEXT)
	echo "eco ${srcdir}/../PGN/eco.pgn" | ./Amy

Book.db: Eco.db ${srcdir}/../PGN/ClassicGames.pgn | Amy$(EXEEXT)
	rm -f Book.db
	echo "bookup ${srcdir}/../PGN/ClassicGames.pgn" | ./Amy

bookup.o: ${srcdir}/bookup.c
	$(CC) $(CFLAGS) $(AM_CFLAGS) $(DEFAULT_INCLUDES) -DBOOKDIR=\"${pkgdatadir}\" \
        ${srcdir}/bookup.c -c -o bookup.o

eco.o: ${srcdir}/eco.c
	$(CC) $(CFLAGS) $(AM_CFLAGS) $(DEFAULT_INCLUDES) -DECODIR=\"${pkgdatadir}\" \
        ${srcdir}/eco.c -c -o eco.o

neural_net.o: ${srcdir}/neural_net.c
	$(CC) $(CFLAGS) $(AM_CFLAGS) $(DEFAULT_INCLUDES) -DNETDIR=\"${pkgdatadir}\" \
        ${srcdir}/neural_net.c -c -o neural_net.o

-include Makefile.deps

# Note: in out-of-tree builds make vpath-qualifies the source names on
# the command line, so -MM emits qualified targets (src/foo.o); the sed
# normalizes them back to plain object names.
Makefile.deps: $(Amy_SOURCES) nn_crosscheck.c
	$(CC) $(CFLAGS) $(AM_CFLAGS) $(DEFAULT_INCLUDES) $(Amy_SOURCES) \
        nn_crosscheck.c -MM | sed 's|^[^ ]*/\([^:]*\):|\1:|' > Makefile.deps

$(OBJS): Makefile

.PHONY: format
format:
	clang-format -i $(Amy_SOURCES) nn_crosscheck.c $(EXTRA_Amy_SOURCES) $(bpd_stats_SOURCES)

.PHONY: clean-local
clean-local:
	rm -f Makefile.deps libamy_nn_extract.dylib

.PHONY: distclean-local
distclean-local:
	rm -f Eco.db Book.db Amy.log Makefile.deps

.PHONY: check-local
check-local:
	@bad=$$(cd $(srcdir) && grep -nE '(strcat|sprintf)[[:space:]]*\(' $(amy_core_sources) $(amy_test_sources) main.c || true); \
	bad_strcpy=$$(cd $(srcdir) && grep -nE 'strcpy[[:space:]]*\(' $(amy_core_sources) $(amy_test_sources) main.c | grep -vE 'strcpy[[:space:]]*\([^,]*,[[:space:]]*"' || true); \
	if [ -n "$$bad" ] || [ -n "$$bad_strcpy" ]; then \
		echo "unsafe string functions - use StrBuf or snprintf instead:" >&2; \
		[ -n "$$bad" ] && echo "$$bad" >&2; \
		[ -n "$$bad_strcpy" ] && echo "$$bad_strcpy" >&2; \
		exit 1; \
	fi
	./Amy --test
