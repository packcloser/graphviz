#!/usr/bin/env bash
# Build Graphviz and expat for wasm32-wasip1 as one static library, with the
# headers a program compiled against it reads.
#   build.sh <graphviz tree> <expat tree> <graphviz version> <expat version> <wasi-sdk directory> <output directory>
# The trees are the release tarballs pins.yaml pins, fetched, verified and
# unpacked anew by the recipe that calls this: this script edits them, and a
# tree kept from an earlier build would carry that build's edits. The wasi-sdk
# is the pinned one, unpacked.
#
# The output directory gets:
#   lib/libgraphviz.a   every object of Graphviz's libraries, its three
#                       built-in plugins and expat
#   include/graphviz/   config.h and every header under lib/ and plugin/, at
#                       the paths of Graphviz's tree, as these fixes left them
#   include/expat/      expat_config.h and expat's lib/ headers
#   BUILD               what the library was compiled from and with, and the
#                       flags a program linked against it has to share
#
# No configure run: the two configuration headers beside this script stand in
# for its output, so the result does not depend on the host that built it.
# Graphviz's asserts embed __FILE__, so the trees are mapped to fixed names,
# and the sources are ordered under the C locale.
set -euo pipefail
export LC_ALL=C

gv=${1:?graphviz tree}
expat=${2:?expat tree}
graphviz_version=${3:?graphviz version}
expat_version=${4:?expat version}
sdk=${5:?wasi-sdk directory}
out=${6:?output directory}

here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
# shellcheck source=scripts/jobs.sh
. "${here}/../scripts/jobs.sh"
gv=$(cd "${gv}" && pwd)
expat=$(cd "${expat}" && pwd)
sdk=$(cd "${sdk}" && pwd)
[ -x "${sdk}/bin/clang" ] || { echo "wasm: no clang in ${sdk}/bin" >&2; exit 1; }
[ ! -e "${gv}/.packcloser-edited" ] || { echo "wasm: ${gv} was already edited by a build: unpack it anew" >&2; exit 1; }
: > "${gv}/.packcloser-edited"

# Configure's two outputs are replaced by the headers beside this script, with
# the versions where configure would have put them.
sed "s/@GRAPHVIZ_VERSION@/${graphviz_version}/g" "${here}/config.h" > "${gv}/config.h"
sed "s/@EXPAT_VERSION@/${expat_version}/g" "${here}/expat_config.h" > "${expat}/expat_config.h"

# edit <file> <sed expression> <what the file holds afterwards> <what it is>:
# one line of a source changed in place, and the build stopped when the line
# is not there to change: a Graphviz that moved it needs the fix read again.
edit() {
  local file=$1 expression=$2 after=$3 what=$4 count=${5:-1}
  sed -i.orig "${expression}" "${file}"
  rm -f "${file}.orig"
  [ "$(grep -c -e "${after}" "${file}")" = "${count}" ] || {
    echo "${file#"${gv}/"}: ${what} does not look like the one this fix is for" >&2
    exit 1
  }
}

# apply <patch> <file> <sha256 of the file it was written against> <its marker>:
# a patch applied only to the file it was written against, by digest. patch
# applies a hunk with fuzz without failing, and macOS's says nothing when it
# does, so after a Graphviz bump a fuzzed hunk could land on changed code. A
# new Graphviz means reading the patch and its digest again.
apply() {
  local patch=$1 file=$2 base=$3 marker=$4
  echo "${base}  ${file}" | sha256sum -c - > /dev/null || {
    echo "${file#"${gv}/"}: not the file ${patch} was written against; read the patch again for this Graphviz" >&2
    exit 1
  }
  # POSIX options only: -p0 for the paths the patch names, -N to refuse a
  # patch already applied.
  (cd "${gv}" && patch -p0 -N) < "${here}/patches/${patch}"
  grep -q "${marker}" "${file}" || { echo "${file#"${gv}/"}: ${patch} did not apply" >&2; exit 1; }
}

# The sources are Graphviz's release with the fixes below, each for a fault
# that a program holding the library in one long-lived process meets and
# upstream's dot, which lays out and exits, does not, or that corrupts memory
# where a native process would go on. UPSTREAM.md says what each is for.

# storeline (lib/common/labels.c) tells gv_recalloc that one more span existed
# than did, so the span it is about to fill is never zeroed, and a label whose
# first line is empty frees a garbage layout pointer.
edit "${gv}/lib/common/labels.c" \
  's/size_t oldsz = lp->u.txt.nspans + 1;/size_t oldsz = lp->u.txt.nspans;/' \
  'size_t oldsz = lp->u.txt.nspans;' storeline

# late_int (lib/common/utils.c) reads an integer into a long and takes one
# past INT_MAX for unset. wasm32's long is an int: strtol stops at INT_MAX,
# the test never holds, and a weight of 4294967296 is 2147483647 where
# upstream's dot has 1; network simplex then finds the weights' sum past an
# int and exits. Read into a long long, it is unset here too.
edit "${gv}/lib/common/utils.c" \
  's/^  long rv = strtol(p, &endp, 10);$/  long long rv = strtoll(p, \&endp, 10);/' \
  '^  long long rv = strtoll(p, &endp, 10);$' late_int

# late_int then takes an integer past a million for unset, where it took
# one past INT_MAX: a node of 2147483647 peripheries, or an edge of that
# weight in a cluster, sent the library to read outside what it allocated.
edit "${gv}/lib/common/utils.c" \
  's/^  if (p == endp || rv > INT_MAX)$/  if (p == endp || rv > 1000000)/' \
  '^  if (p == endp || rv > 1000000)$' late_int

# xlhdxload (lib/label/xlabels.c) asserts that the middle of what a label is
# placed for fits an int, and a node whose height is 4294967296 has its
# middle past one: neato and fdp, which place an edge's label there, stopped.
# The middle only orders the labels, so one past an int is the int nearest.
xlabels="${gv}/lib/label/xlabels.c"
edit "${xlabels}" \
  's/^    assert(x >= INT_MIN && x <= INT_MAX);$/    const double px = fmax(INT_MIN, fmin(INT_MAX, x));/' \
  '^    const double px = fmax(INT_MIN, fmin(INT_MAX, x));$' xlhdxload
edit "${xlabels}" \
  's/^    assert(y >= INT_MIN && y <= INT_MAX);$/    const double py = fmax(INT_MIN, fmin(INT_MAX, y));/' \
  '^    const double py = fmax(INT_MIN, fmin(INT_MAX, y));$' xlhdxload
edit "${xlabels}" \
  's/^    const point pi = {.x = (int)x, .y = (int)y};$/    const point pi = {.x = (int)px, .y = (int)py};/' \
  '^    const point pi = {.x = (int)px, .y = (int)py};$' xlhdxload

# Graphviz keeps every image file it sizes open for the life of the process;
# gvusershape_file_release always closes it, and gvusershape_file_access
# opens it again when anything reads it. The changed line then reads as one
# gvusershape_file_access already has: two of them, not one.
usershape="${gv}/lib/gvc/gvusershape.c"
edit "${usershape}" 's/^  if (us->nocache) {$/  if (us->f) {/' '^  if (us->f) {$' gvusershape_file_release 2

# webp_size reads a WebP's size from where only a plain lossy one keeps it.
apply webp-size.patch "${usershape}" 1af7a25ce49beda3222bd12dac1adbf67ffa11301a6112588a755138b5400e67 \
  'go-graphviz: the canvas size of each of the three WebP layouts'

# Graphviz sizes an image once, by name, for as long as the process lives: a
# file that changed between two layouts kept the size it had at the first,
# and every name a graph ever gave an image stayed. The patch counts layouts
# and sizes an image again when its size is of another layout; gvLayoutJobs,
# which every layout goes through, counts. It frees an image's name with the
# image, and closes the dictionary when no layout is left (below).
gvcproc="${gv}/lib/gvc/gvcproc.h"
gvlayout="${gv}/lib/gvc/gvlayout.c"
apply image-size.patch "${usershape}" 046997239f311a80c3c8e49e1d5f149d7536ca87c241b431f15165e00bc33a9e \
  'go-graphviz: an image is sized once a layout'
edit "${gvcproc}" \
  's/^    usershape_t \*gvusershape_find(const char \*name);$/& void gvusershape_layout_begins(void); void gvusershape_no_layout_left(void);/' \
  'void gvusershape_layout_begins(void); void gvusershape_no_layout_left(void);$' "gvusershape_find's declaration"
edit "${gvlayout}" 's/^    int rc;$/& gvusershape_layout_begins();/' \
  '^    int rc; gvusershape_layout_begins();$' gvLayoutJobs

# What Graphviz keeps for the life of the process can go when no layout is
# left, and not before: a layout is drawn, and freed, from what was kept for
# it, and more than one can be alive (two subgraphs of one root, a layout
# made from a callback of another). The patch has gvlayout.c keep the graphs
# that have a layout, and gvFreeLayout empty what is kept when it frees the
# last; the images are the first of these. gvLayoutJobs leaves a subgraph's
# drawing on its root, where freeing the root freed it again: gvFreeLayout
# takes it off. Applied to gvlayout.c as the edit above left it.
apply layouts.patch "${gvlayout}" 7af66a6903668e97c988dd6cd70a3841e0ad76930f91c37c70b3374cffba0454 \
  'go-graphviz: the graphs that have a layout'
# gvevent.c frees a drawing too, for a window that reads another file, which
# no device of this library is. Any other file is one the patch does not know.
[ "$(grep -rl 'graph_init(\|graph_cleanup(' "${gv}/lib" | sort | tr '\n' ' ')" = "${gv}/lib/common/input.c ${gv}/lib/common/render.h ${gv}/lib/gvc/gvevent.c ${gv}/lib/gvc/gvlayout.c " ] || {
  echo "a layout's drawing is made or freed in a file layouts.patch does not know" >&2
  exit 1
}

# What Graphviz warns of once, a colour it does not know for one, it keeps
# until its context is freed (emit_once, lib/common/emit.c): a later graph
# naming the same colour was not warned, and every message stayed.
# gvLayoutJobs forgets them when a layout begins. The declaration is the one
# common/render.h has, which gvlayout.c does not include.
edit "${gvcproc}" 's/ void gvusershape_no_layout_left(void);$/& void emit_once_reset(void);/' \
  'void gvusershape_no_layout_left(void); void emit_once_reset(void);$' "the declaration of the layout's start"
edit "${gvlayout}" 's/^    int rc; gvusershape_layout_begins();$/& emit_once_reset();/' \
  '^    int rc; gvusershape_layout_begins(); emit_once_reset();$' gvLayoutJobs

# A context keeps every font it has met, by name, colour, style and size
# together, in a table it frees with itself (textfont_dt), and a layout's
# texts are sized and drawn through their entries. layouts.patch keeps with
# each layout the context that made it, and gvFreeLayout empties a context's
# table when it frees that context's last layout. A context freed before its
# layouts says so (gvlayout_context_gone).
grep -q 'made_one(made_by)' "${gvlayout}" || {
  echo "lib/gvc/gvlayout.c: layouts.patch does not keep a layout's context" >&2
  exit 1
}
edit "${gvcproc}" 's/ void emit_once_reset(void);$/& void gvlayout_context_gone(const GVC_t *gvc);/' \
  'void emit_once_reset(void); void gvlayout_context_gone(const GVC_t \*gvc);$' "the declaration of the layout's start"
edit "${gv}/lib/gvc/gvcontext.c" 's/^    emit_once_reset();$/    gvlayout_context_gone(gvc); emit_once_reset();/' \
  '^    gvlayout_context_gone(gvc); emit_once_reset();$' gvFreeContext

# When bison runs out of its own stack it returns without the grammar's error
# rule, which is where the parser frees what it holds: agconcat runs that
# rule's clean-up for any parse bison reports failed.
edit "${gv}/lib/cgraph/grammar.c" \
  's/^	aagparse(scanner);$/	if (aagparse(scanner) != 0) graph_error(scanner);/' \
  '^	if (aagparse(scanner) != 0) graph_error(scanner);$' agconcat

# agrelabel_node (lib/cgraph/node.c) re-keyed the root's set of nodes once for
# every graph that has the node, and nothing else that is keyed by the node's
# ID: a subgraph kept the node under the ID it no longer had, and the nodes at
# the other end of its edges kept those edges where the old ID had put them
# (lib/cgraph/edge.c orders a node's edges by the ID of the node at their
# other end). An edge was then not found, and agclose or agdeledge asserted.
# The two patches take the node, and its edges in its neighbours' sets, out of
# each graph that has it, change the ID, and put them back.
apply relabel-edges.patch "${gv}/lib/cgraph/edge.c" 02a1222970de7debb2a1e71f870855848c5795bae15937dc5730a27fc85998a5 \
  'packcloser: for agrelabel_node'
apply relabel-subgraphs.patch "${gv}/lib/cgraph/node.c" 4034181bc387bef5cab42855409766c115244169d80bde758cd6b0940aa91eab \
  "packcloser: a node's ID is its own, shared by every graph that has it"

# subedge (lib/cgraph/edge.c) puts a root's edge into a subgraph for agidedge
# and agedge, and wrote the edge into the sets of its two nodes as the
# subgraph has them: a subgraph that lacks one has none, and the write went
# through a null pointer. The nodes are taken in first, as agsubedge does.
edit "${gv}/lib/cgraph/edge.c" \
  's/^  installedge(g, e);$/  (void)agsubnode(g, agtail(e), 1); (void)agsubnode(g, aghead(e), 1); installedge(g, e);/' \
  '^  (void)agsubnode(g, agtail(e), 1); (void)agsubnode(g, aghead(e), 1); installedge(g, e);$' \
  "subedge's putting of a root's edge into a subgraph"

# agidedge (lib/cgraph/edge.c) looks for the edge of an ID in the graph it is
# given as (tail, head) and, when the graph is undirected, as (head, tail).
# When the edge is to be made and the graph is a subgraph, it then asked the
# root as (tail, head) alone: for `graph { subgraph s { x } a -- b }`,
# agidedge(s, b, a, id, 1) answered NULL and took nothing in, where agedge, by
# name, takes the edge in either way. The root is asked both ways when the
# graph is undirected; in a directed graph (head, tail) stays another edge.
edit "${gv}/lib/cgraph/edge.c" \
  's/^    if (g != root \&\& (e = agfindedge_by_id(root, t, h, id))) {$/    if (g != root \&\& ((e = agfindedge_by_id(root, t, h, id)) || (agisundirected(g) \&\& (e = agfindedge_by_id(root, h, t, id))))) {/' \
  '^    if (g != root && ((e = agfindedge_by_id(root, t, h, id)) || (agisundirected(g) && (e = agfindedge_by_id(root, h, t, id))))) {$' \
  "agidedge's lookup of a root's edge"

# agnodebefore (lib/cgraph/node.c) moves nodes one sequence number up, the
# last of them past the last number given out, and left the count of numbers
# given out where it was: the next node made, or the next call, got a number
# a node already had, and a graph's set of nodes keeps one node a number.
# The count is moved up by the one number the call uses.
edit "${gv}/lib/cgraph/node.c" \
  's/^\(		uint64_t seq = \)g->clos->seq\[AGNODE\] + 2;$/\1++g->clos->seq[AGNODE] + 1;/' \
  '^		uint64_t seq = ++g->clos->seq\[AGNODE\] + 1;$' \
  "agnodebefore's parking of the node it moves"
# Given one node twice it went on to move the node before itself: the graph
# then counted a node more than it walks, and the next agnode asserted. A node
# is before itself where it is.
edit "${gv}/lib/cgraph/node.c" \
  's/^	if (AGSEQ(fst) > AGSEQ(snd)) return SUCCESS;$/	if (AGSEQ(fst) >= AGSEQ(snd)) return SUCCESS;/' \
  '^	if (AGSEQ(fst) >= AGSEQ(snd)) return SUCCESS;$' \
  "agnodebefore's test that there is nothing to move"

# agcopyattr (lib/cgraph/attr.c) returns what the last attribute's copy
# returned, and started from 1, its answer for a failure: that is what it
# returned when no attribute of the objects' kind was declared.
edit "${gv}/lib/cgraph/attr.c" \
  '/^int agcopyattr(void \*oldobj, void \*newobj)$/,/^}$/s/^    int r = 1;$/    int r = 0;/' \
  '^    int r = 0;$' "agcopyattr's result before any attribute is copied"

# install_in_rank (lib/dotgen/mincross.c) put a node into a rank that was
# full, past its end, and asserted after: a graph whose clusters overlap can
# give a rank more nodes than its room was counted for. The patch refuses the
# node with an error, which build_ranks and mincross already pass up, so the
# layout fails and the process goes on. It refuses a node of a rank the graph
# does not have the same way, before the rank is read: Graphviz tests that
# after it has written the node.
apply rank-full.patch "${gv}/lib/dotgen/mincross.c" a2015f0f65950422645ced5a90a4f917c51ea174886435ba600080639b3697c6 \
  'packcloser: a rank that is full takes no node'

# parse_reclbl (lib/common/shapes.c) frees what it built, when a record label
# cannot be read, by a count of fields it sets only once it is done.
apply reclbl-free.patch "${gv}/lib/common/shapes.c" 78370a37daef0003c4a00bd303b744f811dd240668fee57e3e7d6b06321aa82c \
  'go-graphviz: the fields built so far are counted'

# A node whose shape is none of Graphviz's own is bound to a description made
# for the name (user_shape), kept in a table that drops none: it grew by one
# for every new name, and a name an earlier graph had given was not warned
# of. The patch counts the nodes bound to a description and frees it with the
# last; the two places that free a node's layout tell it so, and gvLayoutJobs
# has each layout warned anew. Applied to shapes.c as reclbl-free.patch left
# it.
apply user-shape-free.patch "${gv}/lib/common/shapes.c" eb7574530e17f40e8c3ae3717b5deca95d04be6ccfd55466637b104ca2f11595 \
  'go-graphviz: the node that was bound to the shape is no longer'
edit "${gv}/lib/common/render.h" \
  's/^    RENDER_API shape_desc \*bind_shape(char \*name, node_t \*);$/& RENDER_API void shape_unbound(shape_desc *);/' \
  'RENDER_API void shape_unbound(shape_desc \*);$' "bind_shape's declaration"
edit "${gvcproc}" 's/ void gvlayout_context_gone(const GVC_t \*gvc);$/& void user_shapes_layout_begins(void);/' \
  'void gvlayout_context_gone(const GVC_t \*gvc); void user_shapes_layout_begins(void);$' "the declaration of the layout's start"
edit "${gvlayout}" 's/^    int rc; gvusershape_layout_begins(); emit_once_reset();$/& user_shapes_layout_begins();/' \
  '^    int rc; gvusershape_layout_begins(); emit_once_reset(); user_shapes_layout_begins();$' gvLayoutJobs
for unbinds in "${gv}/lib/common/utils.c" "${gv}/lib/dotgen/dotinit.c"; do
  edit "${unbinds}" 's/ND_shape(n)->fns->freefn(n);$/ND_shape(n)->fns->freefn(n), shape_unbound(ND_shape(n));/' \
    'ND_shape(n)->fns->freefn(n), shape_unbound(ND_shape(n));$' "where a node's shape is freed"
done
# The count holds only while every node bound is unbound and nothing else
# binds one: a freefn called from a third place, or a shape set in a third,
# would free a description under a node, or keep it for good.
[ "$(grep -rl 'fns->freefn(' "${gv}/lib" "${gv}/plugin" | sort | tr '\n' ' ')" = "${gv}/lib/common/utils.c ${gv}/lib/dotgen/dotinit.c " ] || {
  echo "a shape's freefn is called from a file user-shape-free.patch does not know" >&2
  exit 1
}
[ "$(grep -rh 'ND_shape([a-z]*) = ' "${gv}/lib" "${gv}/plugin" | wc -l | tr -d ' ')" = 2 ] || {
  echo "a node's shape is set somewhere user-shape-free.patch does not know" >&2
  exit 1
}

# Graphviz draws from C's rand() before it seeds it: sfdp orders the nodes it
# coarsens by a permutation drawn ahead of its own srand, neato's mode=hier
# picks its pivots with none. A process's first layout drew from the state C
# starts with and every later one from where the one before had left it: one
# graph, two drawings. gvLayoutJobs puts that state back where a layout
# begins, which is what a process that lays out one graph has.
edit "${gvlayout}" 's/^    int rc; gvusershape_layout_begins(); emit_once_reset(); user_shapes_layout_begins();$/& srand(1);/' \
  '^    int rc; gvusershape_layout_begins(); emit_once_reset(); user_shapes_layout_begins(); srand(1);$' gvLayoutJobs

# fdp gives a layout up when a node is in two clusters, neither inside the
# other, and returned with what it had built: about 14 KiB a layout. Each
# return frees what its level built, as the function's end does. fdp_layout,
# returning on the same failure, left the scale of input positions
# (PSinputscale) as that graph had it for every layout after: it puts it
# back, as it does when a layout succeeds.
fdp_layout="${gv}/lib/fdpgen/layout.c"
edit "${fdp_layout}" 's/^        return NULL;$/        freeDerivedGraph(dg, \&(graphs_t){0}); return NULL;/' \
  '^        freeDerivedGraph(dg, &(graphs_t){0}); return NULL;$' deriveGraph
edit "${fdp_layout}" 's/^          return r;$/          freeDerivedGraph(dg, \&cc); LIST_FREE(\&cc); return r;/' \
  '^          freeDerivedGraph(dg, &cc); LIST_FREE(&cc); return r;$' "layout's return of a cluster's failure"
edit "${fdp_layout}" 's/^  if (fdpLayout(g) != 0) {$/& PSinputscale = save_scale;/' \
  '^  if (fdpLayout(g) != 0) { PSinputscale = save_scale;$' fdp_layout
# Every way out of deriveGraph and of layout is one of these, or one that was
# there: a seventh is a return these edits do not know.
[ "$(grep -c 'return NULL;\|return -1;\|return r;' "${fdp_layout}")" = 6 ] || {
  echo "lib/fdpgen/layout.c: a return the fdp fix does not know" >&2
  exit 1
}

# fdp works on a graph it derives from the one it is given, and decided three
# things by comparing the addresses of that graph's nodes: which end of a
# derived edge is its tail, the same for the edge to a port, and the direction
# the ports of an edge are laid around a node. So the same graph was drawn two
# ways, by where the allocator had put those nodes, which is what the process
# did before. Each node of the derived graph is numbered as it is made
# (ND_id): the three comparisons are of those numbers.
edit "${fdp_layout}" 's/^      if (hd > tl)$/      if (ND_id(hd) > ND_id(tl))/' \
  '^      if (ND_id(hd) > ND_id(tl))$' "the tail of a derived edge"
edit "${fdp_layout}" 's/^        if (dn > m)$/        if (ND_id(dn) > ND_id(m))/' \
  '^        if (ND_id(dn) > ND_id(m))$' "the tail of the edge to a port"
edit "${fdp_layout}" 's/^  if (n < other) {$/  if (ND_id(n) < ND_id(other)) {/' \
  '^  if (ND_id(n) < ND_id(other)) {$' "the direction of an edge's ports"
# A node made without its number would compare as 0: there are three places
# that make one, each numbering it on the line after.
[ "$(grep -c 'ND_id(dn) = id++;' "${fdp_layout}")" = 3 ] && [ "$(grep -c 'mkDeriveNode(dg, ' "${fdp_layout}")" = 3 ] || {
  echo "lib/fdpgen/layout.c: a derived node the fdp fix does not know is numbered" >&2
  exit 1
}

# fdp lays a cluster out as one node of the graph round it, and keeps for
# each node the one standing for it in the graph being laid out (DNODE). It
# gives a layout up when a node is in two clusters, neither inside the
# other, but found that only on reaching the node's second cluster, with
# the first laid out and its graph freed: the node, and the ports of edges
# to it, still pointed into the freed graph, and fdp read a freed node
# (deriveGraph), read through a null (agedge, under deriveGraph), or stopped
# on an assertion (findCComp) before it got there. The patch has fdpLayout
# look for such a node before anything is laid out, and give the layout up
# with the same error.
apply fdp-clusters-nest.patch "${fdp_layout}" 756c43102e2017da2b43c04f89a861e50ba44b19e63c7c156f369cb41c91998c \
  'packcloser: false, with the error said, for a node in two clusters, neither'

# Edges that share an end by samehead or sametail meet the node at one
# point, which sameport (lib/dotgen/sameport.c) sets where the average of
# their directions leaves the node. It makes each direction a unit vector by
# dividing by its length, and the sum one the same way: an edge from a node
# at the same place has no length, and edges from opposite sides sum to
# nothing. Either division by nought put a NaN in the point, in every edge
# that shares it, and in what was drawn, and dot stopped on an assertion
# further on: miter_shape's about an arrowhead's angle, or xlhdxload's that
# an xlabel's place fits an int. The edits leave a
# direction with no length out of the sum, and edges whose directions sum to
# nothing with the ends they had.
edit "${gv}/lib/dotgen/sameport.c" \
  's/^	r = hypot(x1, y1);$/& if (r == 0) continue;/' \
  '^	r = hypot(x1, y1); if (r == 0) continue;$' \
  "sameport's length of an edge's direction"
edit "${gv}/lib/dotgen/sameport.c" \
  's/^    r = hypot(x, y);$/& if (r == 0) return;/' \
  '^    r = hypot(x, y); if (r == 0) return;$' \
  "sameport's length of the summed directions"

# dot's clean-up frees the label of a graph that is not a root and leaves the
# pointer; graph_cleanup, which gvFreeLayout runs next, frees what the pointer
# says. That is a subgraph laid out by itself with a label of its own: freed
# twice, and the allocator's lists with it. The pointer is cleared.
edit "${gv}/lib/dotgen/dotinit.c" 's/^\tfree_label (GD_label(g));$/& GD_label(g) = NULL;/' \
  'free_label (GD_label(g)); GD_label(g) = NULL;$' "dot_cleanup_graph's freeing of a label"

# With newrank, dot gives a cluster a node of its own in each rank it has
# none in, and keeps those nodes in a subgraph it makes for them. removeFill
# deletes the nodes, then takes the subgraph out of the root with agdelsubg,
# which unlinks it and frees nothing. agclose frees it, and unlinks it too.
edit "${gv}/lib/dotgen/dotinit.c" 's/^    agdelsubg (g, sg);$/    agclose(sg);/' \
  '^    agclose(sg);$' "removeFill's taking of its subgraph out of the root"

# With concentrate, mergevirtual (lib/dotgen/conc.c) merges the virtual nodes
# of edges that run together, and takes the nodes merged away and their
# edges out of the graph's lists. dot's clean-up finds a virtual node by the
# graph's list and an edge by its nodes: these were never freed. They cannot
# be freed where they are taken out, since ED_to_virt of another edge still
# names such an edge and is followed later. The patch keeps them in a record
# of the root graph, and the line in dot_cleanup frees what the record holds.
apply merged-free.patch "${gv}/lib/dotgen/conc.c" 5d6f5362c8671b2e450d721e80aeef55d07913e810924e123f5d036947d2eaea \
  'packcloser: what mergevirtual takes out of the graph'
edit "${gv}/lib/dotgen/dotinit.c" \
  's/^    free_virtual_node_list(GD_nlist(g));$/    extern void dot_free_merged(graph_t *g); dot_free_merged(g); free_virtual_node_list(GD_nlist(g));/' \
  '^    extern void dot_free_merged(graph_t \*g); dot_free_merged(g); free_virtual_node_list(GD_nlist(g));$' \
  "dot_cleanup's freeing of the virtual nodes"

# dot lays out a graph that sets pack a component at a time (doDot, same
# file), and each component's nodes and edges are given what dot keeps for
# them as its turn comes. When a component fails doDot returns with the
# components still in the graph, what dot made for those it reached not
# freed, and the nodes and edges of those it did not reach without dot's
# record: dot_cleanup then read an edge's splines in whatever record the edge
# had. The patch has doDot, at each of its three failures, free the virtual
# nodes of the component that failed and each component's ranks, and take
# every component out of the graph, and dot_cleanup pass over a node or an
# edge that has no record of dot's. The virtual nodes of the components laid
# out before stay, as after a layout that succeeds: a node in two components
# links their lists, and walking each would walk freed nodes.
# Applied to dotinit.c as the edits above left it.
apply pack-failed.patch "${gv}/lib/dotgen/dotinit.c" d3a0330bafc3a607863e280584d32d86ae0c86dcdfd1ff5476fdf995f60f53e7 \
  'packcloser: a failed layout of a packed graph leaves the components it did not reach unprepared'

# concentrate's rebuild_vlists (same file) counts each cluster's ranks again
# from its nodes (dot_scan_ranks, lib/dotgen/rank.c). A cluster whose nodes a
# rank set or another cluster took has none: its ranks became INT_MAX to -1,
# and dot_compute_bb read the root's rank -1 for its box. dot_scan_ranks
# leaves a graph with no node the ranks it had, and rebuild_vlists, which
# fails a rank with no leader, gives such a cluster's ranks no nodes instead.
# A cluster that still has nodes can have a rank with none as well: a rank
# set took its node of that rank, or the rank is one an edge's label stands
# in. `digraph { concentrate=true; subgraph cluster_1 { n3; n2; n3 -> n6; }
# { rank=same; n1; n2; } n2 -> n1; n5 -> n3; n1 -> n5 [label="L"]; n2 -> n3
# [label="L"]; }` failed there, in upstream's dot too. Any rank of a cluster
# with no leader has no nodes.
# After merged-free.patch, which is applied to conc.c by digest.
edit "${gv}/lib/dotgen/rank.c" \
  's/^  node_t \*n, \*leader = NULL;$/& if (agfstnode(g) == NULL) return;/' \
  '^  node_t \*n, \*leader = NULL; if (agfstnode(g) == NULL) return;$' \
  "dot_scan_ranks' start"
edit "${gv}/lib/dotgen/conc.c" \
  's/^    if (lead == NULL) {$/    if (lead == NULL) { GD_rank(g)[r].n = 0; continue; } if (lead == NULL) {/' \
  '^    if (lead == NULL) { GD_rank(g)\[r\]\.n = 0; continue; } if (lead == NULL) {$' \
  "rebuild_vlists' test of a rank's leader"

# With concentrate, class2 (lib/dotgen/class2.c) marks an edge it merges into
# another as IGNORED, and the edge it is merged into as carrying its opposite.
# A graph that sets pack is laid out a component at a time, and clusters that
# share nodes make components that share edges: an edge kept the mark the
# component before gave it, and where the next one made it a chain of virtual
# edges, mincross and the splines, which follow a chain back to an edge that
# is not marked, read on through NULL. dot_init_edge, which makes an edge
# ready for each component it is in, takes both marks off.
# After pack-failed.patch, which is applied to dotinit.c by digest.
edit "${gv}/lib/dotgen/dotinit.c" \
  's/^    common_init_edge(e);$/& ED_edge_type(e) = NORMAL; ED_conc_opp_flag(e) = false;/' \
  '^    common_init_edge(e); ED_edge_type(e) = NORMAL; ED_conc_opp_flag(e) = false;$' \
  "dot_init_edge's start"

# The record merged-free.patch keeps is the component's while a graph that
# sets pack is laid out, and nothing freed it for a component: it was lost
# with each one laid out, and read after a free when a layout was given up.
# Clusters that share nodes make components that share edges, and the next
# component's ranking (cleanup1, lib/dotgen/rank.c) frees the virtual edge
# such an edge still names, when it is that edge's own, as the layout
# before's: when concentrate had merged that edge away it was in the record
# too, which doDot's clean-up of a failed layout then walked. As each
# component is laid out doDot takes such edges out of its record, for the
# next component to free, and it frees the records when all are laid out:
# a later component still reads what an earlier one merged away.
# After pack-failed.patch, which is applied to dotinit.c by digest.
edit "${gv}/lib/dotgen/dotinit.c" \
  's/^	for (size_t i = 0; i < ncc; i++) {$/& extern void dot_free_merged(graph_t *g); dot_free_merged(ccs[i]);/' \
  '^	for (size_t i = 0; i < ncc; i++) { extern void dot_free_merged(graph_t \*g); dot_free_merged(ccs\[i\]);$' \
  "doDot's clean-up of the components laid out"
edit "${gv}/lib/dotgen/dotinit.c" \
  's/^		const int rc = dotLayout (sg);$/& { extern void dot_merged_disowned(graph_t *g); dot_merged_disowned(sg); }/' \
  '^		const int rc = dotLayout (sg); { extern void dot_merged_disowned(graph_t \*g); dot_merged_disowned(sg); }$' \
  "doDot's layout of a packed graph's component"

# Edges with ports between two nodes side by side in a rank get their splines
# from a layout of those two nodes alone (make_flat_adj_edges,
# lib/dotgen/dotsplines.c), an edge there for each. Concentrate is one flag
# for the process: with it set, that layout merged the edges with the same
# ports into one and drew only that one, and the spline of each of the others
# was read through NULL. It merged away, too, the edge of weight 10000 that
# holds the two nodes in line there, when the edge before it has no head port
# and no label. The patch has that layout run with the flag off, and puts it
# back: such edges are drawn as without concentrate, which moves some of them
# from where dot draws them.
apply flat-adjacent.patch "${gv}/lib/dotgen/dotsplines.c" 7d991f7d3d0906b0cbf3ff561c5c1888c52d7ffcd2ea8ae5d8ab5f288fd20261 \
  'packcloser: the layout of the two nodes merges no edge away'

# An edge between a cluster and a node outside it that spans more than one
# rank is a chain of edges to the cluster's stand-in. map_path, which ends the
# chain on the node the cluster really has, makes the new first or last edge
# and took the old one off both its nodes without freeing it: 280 bytes (an
# Agedgepair_t and its Agedgeinfo_t) a layout for each such edge. Its
# original is given the new one, but another edge can still name the one
# freed: class2.c gives an edge parallel to the original the same chain
# without counting it (merge_chain, update_count false), so ED_count is 1 and
# that edge's ED_to_virt is left on freed memory. It is never read there.
# cgraph orders a node's edges by the node at their other end, then by
# sequence, so interclexp meets the parallel edge next after the original, and
# its mergeable branch writes that ED_to_virt before reading it. The free is
# safe for as long as that holds, which is in code these edits do not touch:
# the two files are the ones this was read in, by digest.
for pinned in "c3bfc1fe9484da143f3d3f9f93eb4171e08b03303db4d632445b5583369d69af  ${gv}/lib/dotgen/cluster.c" \
  "2240642dadd01c5f78809c34b6204b3db2a56a32d82349b87a23c49f77e9caf8  ${gv}/lib/dotgen/class2.c"; do
  echo "${pinned}" | sha256sum -c - > /dev/null || {
    echo "lib/dotgen/${pinned##*/}: not the file the frees in map_path were read against; read interclexp and class2 again for this Graphviz" >&2
    exit 1
  }
done
edit "${gv}/lib/dotgen/cluster.c" 's/^        delete_fast_edge(ve);$/& free(ve->base.data); free(ve);/' \
  '^        delete_fast_edge(ve); free(ve->base.data); free(ve);$' "map_path's taking an edge of the chain off" 2
# dot stands a cluster in for its nodes with one node a rank, and removes
# those when it puts the cluster's own in: the edges out of one were freed
# whole, the edges into one without what they hold (an Agedgeinfo_t, 184 bytes
# under wasm32). That is an edge whose head is in a cluster its tail is not
# in, a layout: freed as the edges out are.
edit "${gv}/lib/dotgen/cluster.c" \
  '/^    while ((e = ND_in(v).list\[0\])) {$/,/^    }$/s/^      delete_fast_edge(e);$/& free(e->base.data);/' \
  '^      delete_fast_edge(e); free(e->base.data);$' "remove_rankleaders' freeing of the edges into a leader"
# Four places in the file take an edge off, each freeing it now; a fifth is
# one these fixes do not know.
[ "$(grep -c 'delete_fast_edge(' "${gv}/lib/dotgen/cluster.c")" = 4 ] || {
  echo "lib/dotgen/cluster.c: an edge taken off that the leak fix does not know" >&2
  exit 1
}
# make_slots (same file) makes room in a root's rank for a cluster's nodes by
# moving the nodes after them up, with no look at how much room the rank has:
# Graphviz has the bound as an assertion, commented out. A graph whose clusters
# overlap can move in more than were counted, and the nodes were written past
# the end of the rank. The patch has make_slots refuse with an error, and the
# two paths to it (merge_ranks, and map_path through clone_vn) pass that up to
# expand_cluster, whose failure mincross already takes. expand_cluster, on
# that failure and on build_ranks', hands the nodes still in the cluster's
# list to the root's, where dot's clean-up frees a layout's virtual nodes and
# their edges: a layout given up there kept them. Applied to cluster.c as the
# edits above left it.
apply cluster-slots.patch "${gv}/lib/dotgen/cluster.c" 5a2df11fc325c683d15c3006f225c1bc6ed7f8e7ec48ef5f1989365e2ce275b1 \
  'packcloser: a rank with no room for the slots takes none'

# A cluster's ranks are those its nodes had when it was ranked by itself,
# moved by the rank its leader ends on. A rank set that takes one of its nodes
# afterwards moves that node without the others, and mark_clusters (same
# file) takes it out of the cluster: a node left in the cluster can then
# stand on a rank the cluster does not have, and build_skeleton read the
# cluster's leader for that rank, past the leaders it made or null. The patch
# has mark_clusters count such a cluster's ranks again from the nodes it
# still has. Applied to cluster.c as cluster-slots.patch left it.
# newrank puts a cluster in its parent's list and then takes from it the
# nodes a cluster before it in that list has (set_parent, lib/dotgen/rank.c).
# One whose nodes are all taken stayed in the list with none: its ranks came
# out INT_MAX to -1, which merge_ranks asserts against. dot's older ranking
# lists a cluster only after that, if it has a node left: the edit has
# set_parent take an emptied cluster off the list, where it is the last.
edit "${gv}/lib/dotgen/rank.c" \
  's/^  node_induce(p, g);$/& if (agfstnode(g) == NULL) GD_n_cluster(p)--;/' \
  '^  node_induce(p, g); if (agfstnode(g) == NULL) GD_n_cluster(p)--;$' \
  "set_parent's end"

apply cluster-ranks.patch "${gv}/lib/dotgen/cluster.c" e621c99315bf80dd65ebc0db0b52e9f233349d4b41cbad80fc40a0aea3436fb3 \
  'packcloser: a node left on a rank the cluster does not have'

# ordering makes edges of its own between the nodes it orders (FLATORDER),
# which hold their order while crossings are counted and are freed after
# (cleanup2). flat_reorder turns round a flat edge that the order it settled
# on runs against, and turned these round as it does an edge of the graph:
# flat_rev left the one it reversed among its tail's other edges, where
# cleanup2 does not look, and the splines took it for an edge of the graph,
# one with no attribute. flat_search, the other caller of flat_rev, drops
# such an edge instead; the edit has flat_reorder drop it too, and free it.
edit "${gv}/lib/dotgen/mincross.c" \
  's/^              flat_rev(g, e);$/              if (ED_edge_type(e) == FLATORDER) { free(e->base.data); free(e); } else flat_rev(g, e);/' \
  '^              if (ED_edge_type(e) == FLATORDER) { free(e->base.data); free(e); } else flat_rev(g, e);$' \
  "flat_reorder's reversal of a flat edge"

# ortho stands a cell of its maze in each node's ND_alg (mkMaze,
# lib/ortho/maze.c) and frees the maze with the pointers still there. To dot
# a node whose ND_alg is set is the stand-in of a flat edge's label, the
# edge being what it points to. A graph that sets pack is laid out a
# component at a time, and clusters that share nodes make components that
# share them: the next component read an edge through the freed cell
# (checkLabelOrder, make_LR_constraints), and newrank, which keeps a block
# of its own there, freed the cell again (readout_levels). The maze is freed
# in two places, by orthoEdges when it is done and by mkMaze itself when it
# cannot partition the maze, orthoEdges then returning early: the edits have
# orthoEdges clear each node's ND_alg at both.
edit "${gv}/lib/ortho/ortho.c" \
  's/^  freeMaze(mp);$/& for (node_t *n = agfstnode(g); n; n = agnxtnode(g, n)) ND_alg(n) = NULL;/' \
  '^  freeMaze(mp); for (node_t \*n = agfstnode(g); n; n = agnxtnode(g, n)) ND_alg(n) = NULL;$' \
  "orthoEdges' freeing of its maze"
edit "${gv}/lib/ortho/ortho.c" \
  's/^  if (mp == NULL) {$/& for (node_t *n = agfstnode(g); n; n = agnxtnode(g, n)) ND_alg(n) = NULL;/' \
  '^  if (mp == NULL) { for (node_t \*n = agfstnode(g); n; n = agnxtnode(g, n)) ND_alg(n) = NULL;$' \
  "orthoEdges' return when mkMaze made no maze"

# A graph that sets pack is laid out a component at a time, and an empty
# cluster is a component with no node. ortho made a maze for it all the
# same, mkMaze had nothing to partition, and dot gave up there a layout it
# makes without splines=ortho; the other components' nodes were left with
# nothing of a layout. ortho said so on stderr and reported no error, so
# `dot` went on to render, and read past the first node it met (init_bb_node,
# lib/common/emit.c). The edits have orthoEdges return at once, with nothing
# to route, for a graph with no node, and dot report an error where
# orthoEdges made no maze of a graph that has some, its one failure. dot
# alone: the neato engines call orthoEdges too, ignore what it returns and
# draw every edge straight, which is a whole layout.
edit "${gv}/lib/ortho/ortho.c" \
  's/^int orthoEdges(Agraph_t \*g, bool useLbls) {$/& if (agnnodes(g) == 0) return 0;/' \
  '^int orthoEdges(Agraph_t \*g, bool useLbls) { if (agnnodes(g) == 0) return 0;$' \
  "orthoEdges' start"
edit "${gv}/lib/dotgen/dotsplines.c" \
  's/^      const int rc = orthoEdges(g, true);$/& if (rc != 0) agerrorf("ortho: no maze could be made for %s, and its edges have no route\\n", agnameof(g));/' \
  '^      const int rc = orthoEdges(g, true); if (rc != 0) agerrorf("ortho: no maze could be made for %s, and its edges have no route\\n", agnameof(g));$' \
  "dot's call of orthoEdges with useLbls true"
edit "${gv}/lib/dotgen/dotsplines.c" \
  's/^      const int rc = orthoEdges(g, false);$/& if (rc != 0) agerrorf("ortho: no maze could be made for %s, and its edges have no route\\n", agnameof(g));/' \
  '^      const int rc = orthoEdges(g, false); if (rc != 0) agerrorf("ortho: no maze could be made for %s, and its edges have no route\\n", agnameof(g));$' \
  "dot's call of orthoEdges with useLbls false"

# make_flat_labeled_edge (lib/dotgen/dotsplines.c) routes a labelled edge
# between two nodes of one rank round the node that stands for its label in
# the rank above, which it takes from the tail of the last of the edge's
# stand-ins. flat_node gives the edge that stand-in only when it has none: a
# labelled edge that stands behind another between the same two nodes has
# that one, and the node taken was the edge's own tail. The boxes were then
# built round the tail, routesplines refused them ("illegal values of prev 1
# and next 1"), and the edge was lost. The edit takes, when the node found is
# not the label's, the one in the rank above that is.
edit "${gv}/lib/dotgen/dotsplines.c" \
  's/^  ln = agtail(f);$/& if (!(ND_node_type(ln) == VIRTUAL \&\& ND_label(ln) == ED_label(e))) { const rank_t *const over = \&GD_rank(dot_root(tn))[ND_rank(tn) - 1]; for (int k = 0; k < over->n; k++) { if (over->v[k] != NULL \&\& ND_node_type(over->v[k]) == VIRTUAL \&\& ND_label(over->v[k]) == ED_label(e)) { ln = over->v[k]; break; } } }/' \
  '^  ln = agtail(f); if (!(ND_node_type(ln) == VIRTUAL && ND_label(ln) == ED_label(e))) { const rank_t \*const over = ' \
  "make_flat_labeled_edge's taking of the label's node"

# checkFlatAdjacent (lib/dotgen/flat.c) marks an edge whose ends stand side
# by side in a rank (ED_adjacent), and takes the mark off none. A graph that
# sets pack is laid out a component at a time, and clusters that share nodes
# make components that share edges: an edge marked in one component was
# still marked in the next, where its ends stood apart. An unlabelled one
# was drawn straight through the nodes between its ends. For a labelled one
# in the first rank, flat_edges made no rank over the first for its label,
# and flat_node read the rank before the first. The edit has
# checkFlatAdjacent start from no mark.
edit "${gv}/lib/dotgen/flat.c" \
  's/^  if (ND_order(tn) < ND_order(hn)) {$/  ED_adjacent(e) = 0; &/' \
  '^  ED_adjacent(e) = 0;   if (ND_order(tn) < ND_order(hn)) {$' \
  "checkFlatAdjacent's start"

# A label on an edge between two nodes of one rank is given a node in the
# rank above: make_vn_slot (lib/dotgen/flat.c) grows that rank of the root
# by one, which moves it. A cluster's part of a rank is a pointer into the
# root's, and rec_reset_vlists points it into the new one from the cluster's
# leader there. A cluster with no node of its own in the rank has no leader
# (save_vlist's edit, above) and is passed over: its part still pointed into
# the rank that was freed, and contain_nodes read it. The patch has
# make_vn_slot empty the part of every cluster with no leader in the rank it
# grows.
apply flat-rank-regrown.patch "${gv}/lib/dotgen/flat.c" e6784c41c4e17a670e8006eda1c597206f60f026e2b9a6d76f2b14dc19874bac \
  "packcloser: the root's rank r has moved"

# An edge with lhead or ltail is cut where it crosses its cluster's box
# (makeCompoundEdge, lib/dotgen/compound.c). Where no part of its spline
# crosses the box, the end is set where the line from its arrow's tip
# through its last point leaves the box (boxIntersectf), which takes the tip
# to be in the box. concentrate leaves an edge merged with others a stub at
# its far end, whose tip is nowhere near the cluster: the line missed the
# box, and boxIntersectf reported an error and asserted. dot without
# assertions went on with a point half set. The edits have it warn and
# return the point it was given, which leaves the end where it was.
edit "${gv}/lib/dotgen/compound.c" \
  's/^  agerrorf("segment \[(%.5g, %.5g),(%.5g,%.5g)\] does not intersect box "$/  agwarningf("segment [(%.5g, %.5g),(%.5g,%.5g)] does not intersect box "/' \
  '^  agwarningf("segment \[(%.5g, %.5g),(%.5g,%.5g)\] does not intersect box "$' \
  "boxIntersectf's report of a segment that misses the box"
edit "${gv}/lib/dotgen/compound.c" \
  's/^  assert(0);$/  return pp;/' \
  '^  return pp;$' \
  "boxIntersectf's assertion"

# fdp lays a graph out through a graph derived from it (deriveGraph,
# lib/fdpgen/layout.c), with a node for each cluster, named as the cluster,
# and one for each node outside them, named as the node. An edge to a
# cluster is written as an edge to a node of the cluster's name, and that
# node is taken out again; where the edge is refused, as from a node inside
# the cluster, the node stays. It was then given the cluster's derived node
# for its own, with the next number: the derived graph had a node numbered
# past its count, and findCComp's marks were read out of bounds (an
# assertion in bitarray_get). The same for the node fdp derives for an
# edge's port on a cluster, named from the cluster and the edge's ends, where
# the graph has a node of that name. The edit has mkDeriveNode, which makes
# all three kinds, give a derived node whose name is taken no name.
edit "${gv}/lib/fdpgen/layout.c" \
  's/^  dn = agnode(dg, name, 1);$/  dn = agnode(dg, agnode(dg, name, 0) ? NULL : name, 1);/' \
  '^  dn = agnode(dg, agnode(dg, name, 0) ? NULL : name, 1);$' \
  "mkDeriveNode's making of a derived node"

# The xdot renderer (plugin/core/gvrender_core_dot.c) declares an edge's
# _hdraw_, _tdraw_, _ldraw_, _hldraw_ and _tldraw_ only for a graph that
# attach_attrs_and_arrows found an arrow or a label of that kind in, and
# xdot_end_edge sets each one an edge has a drawing for. The two do not
# always agree: with pack, concentrate and splines=ortho an edge had a tail
# drawn in a graph counted as having none, and agxset was handed a null for
# the attribute, a crash in a process and a read of low memory under wasm.
# The edits have xdot_end_edge declare an attribute it finds undeclared, as
# xdot_end_graph does the graph's _draw_.
edit "${gv}/plugin/core/gvrender_core_dot.c" \
  's/^	agxset(e, xd->t_draw, agxbuse(xbufs\[EMIT_TDRAW\]));$/	{ if (!xd->t_draw) xd->t_draw = safe_dcl(agroot(agraphof(aghead(e))), AGEDGE, "_tdraw_", ""); agxset(e, xd->t_draw, agxbuse(xbufs[EMIT_TDRAW])); }/' \
  '^	{ if (!xd->t_draw) xd->t_draw = safe_dcl(agroot(agraphof(aghead(e))), AGEDGE, "_tdraw_", ""); agxset(e, xd->t_draw, agxbuse(xbufs\[EMIT_TDRAW\])); }$' \
  "xdot_end_edge's setting of _tdraw_"
edit "${gv}/plugin/core/gvrender_core_dot.c" \
  's/^	agxset(e, xd->h_draw, agxbuse(xbufs\[EMIT_HDRAW\]));$/	{ if (!xd->h_draw) xd->h_draw = safe_dcl(agroot(agraphof(aghead(e))), AGEDGE, "_hdraw_", ""); agxset(e, xd->h_draw, agxbuse(xbufs[EMIT_HDRAW])); }/' \
  '^	{ if (!xd->h_draw) xd->h_draw = safe_dcl(agroot(agraphof(aghead(e))), AGEDGE, "_hdraw_", ""); agxset(e, xd->h_draw, agxbuse(xbufs\[EMIT_HDRAW\])); }$' \
  "xdot_end_edge's setting of _hdraw_"
edit "${gv}/plugin/core/gvrender_core_dot.c" \
  's/^	agxset(e, xd->tl_draw, agxbuse(xbufs\[EMIT_TLABEL\]));$/	{ if (!xd->tl_draw) xd->tl_draw = safe_dcl(agroot(agraphof(aghead(e))), AGEDGE, "_tldraw_", ""); agxset(e, xd->tl_draw, agxbuse(xbufs[EMIT_TLABEL])); }/' \
  '^	{ if (!xd->tl_draw) xd->tl_draw = safe_dcl(agroot(agraphof(aghead(e))), AGEDGE, "_tldraw_", ""); agxset(e, xd->tl_draw, agxbuse(xbufs\[EMIT_TLABEL\])); }$' \
  "xdot_end_edge's setting of _tldraw_"
edit "${gv}/plugin/core/gvrender_core_dot.c" \
  's/^	agxset(e, xd->hl_draw, agxbuse(xbufs\[EMIT_HLABEL\]));$/	{ if (!xd->hl_draw) xd->hl_draw = safe_dcl(agroot(agraphof(aghead(e))), AGEDGE, "_hldraw_", ""); agxset(e, xd->hl_draw, agxbuse(xbufs[EMIT_HLABEL])); }/' \
  '^	{ if (!xd->hl_draw) xd->hl_draw = safe_dcl(agroot(agraphof(aghead(e))), AGEDGE, "_hldraw_", ""); agxset(e, xd->hl_draw, agxbuse(xbufs\[EMIT_HLABEL\])); }$' \
  "xdot_end_edge's setting of _hldraw_"
edit "${gv}/plugin/core/gvrender_core_dot.c" \
  's/^	put_escaping_backslashes(&e->base, xd->e_l_draw, agxbuse(xbufs\[EMIT_ELABEL\]));$/	{ if (!xd->e_l_draw) xd->e_l_draw = safe_dcl(agroot(agraphof(aghead(e))), AGEDGE, "_ldraw_", ""); put_escaping_backslashes(\&e->base, xd->e_l_draw, agxbuse(xbufs[EMIT_ELABEL])); }/' \
  '^	{ if (!xd->e_l_draw) xd->e_l_draw = safe_dcl(agroot(agraphof(aghead(e))), AGEDGE, "_ldraw_", ""); put_escaping_backslashes(&e->base, ' \
  "xdot_end_edge's setting of _ldraw_"

# With splines=curved, dot draws the edges between two nodes through
# makeStraightEdges (lib/common/routespl.c), a group at a time (dot_splines_,
# lib/dotgen/dotsplines.c): the main edge of the group's first edge, then
# the others as they are. The main edge is the one the first stands behind,
# as c -> a does behind a -> c. Where that one comes later in the group, or
# sits in another group because its ports or its label differ, it was
# installed twice and the first not at all ("lost c a edge"), and no
# drawing. The patch lists each edge of the group itself, once, and none
# that is drawn already.
apply curved-each-edge.patch "${gv}/lib/dotgen/dotsplines.c" a4237305fbc6aedb47de70532c16ead3303d8c2d01143e68a098c910c404ebf5 \
  'packcloser: the edges of the group themselves, each once and none'

# makeStraightEdges gives each edge its points from its tail to its head.
# What installs them (clip_and_install, arrow_clip, lib/common/splines.c)
# is told by dot that an edge running up the ranks, or leftward in one, has
# its ends swapped, as dot's own routes are made: it clipped such an edge at
# the wrong ends and set its arrow at its tail's end, and edge_normalize
# then turned the edge round, so that it was written from its head to its
# tail with the arrowhead on its tail. The patch has curved edges installed
# as they are given, and turns each edge edge_normalize will turn once
# beforehand.
apply curved-as-given.patch "${gv}/lib/dotgen/dotsplines.c" c96a0d32eb5f6cc555389dac263f5a103cf9cf6cf076da15b806fd44d3dab4ba \
  'packcloser: makeStraightEdges gives each edge its points from its'

# position widens a node with self loops to make room for them and keeps
# its width aside; dot_splines_ puts the width back as it gathers the edges.
# With splines=curved it had put it back once already (resetRW), so the
# second time widened the node again: its edges were clipped at the widened
# outline, short of the node. And the loops themselves went to
# makeStraightEdges with the other edges, which drew each as one point. The
# edits leave the width to the gathering, and send a group of loops to
# makeSelfEdge as for every other kind of spline.
edit "${gv}/lib/dotgen/dotsplines.c" \
  '/^  if (et == EDGETYPE_CURVED) {$/{n;s/^    resetRW(g);$/    \/* packcloser: no resetRW, the widths are put back as the edges are gathered *\//;}' \
  '^    resetRW(g);$' \
  "dot_splines_' reset of the widths for curved edges"
edit "${gv}/lib/dotgen/dotsplines.c" \
  's/^    if (et == EDGETYPE_CURVED) {$/    if (et == EDGETYPE_CURVED \&\& agtail(e0) != aghead(e0)) {/' \
  '^    if (et == EDGETYPE_CURVED && agtail(e0) != aghead(e0)) {$' \
  "dot_splines_' choice of the curved edges"

# dot lays every graph out top to bottom and turns the result for rankdir=LR
# or RL, so in such a graph a label's width is its height to the layout.
# makeSimpleFlatLabels (lib/dotgen/dotsplines.c), which routes the edges
# between two neighbours in a rank when one has a label, took the label's
# size as written: with a label wider than the room left for its height it
# built a polygon that crosses itself for the next edge, pathplan printed
# "triangulation failed", and that edge and those after it got no route of
# their own. The sort it orders the labels by (edgelblcmpfn), widest first,
# read them as written too, and the room round each stack is sized from its
# first label: with labels of different heights an edge was routed through
# a label. The patch has both read the size turned, as the rest of dot does.
apply flat-label-turned.patch "${gv}/lib/dotgen/dotsplines.c" bdbfe73f281ab0b65fd44232f893b5e4d2c490272bd3ce5db2f47e7b1f471395 \
  'packcloser: the size of an edge.s label as the layout sees it'

# make_flat_labeled_edge (lib/dotgen/dotsplines.c) routes a labelled edge
# between two nodes of one rank that are not neighbours, by the label's
# place in the rank above. For splines=line it bends the edge at the
# label's side, half the label's height from its centre, and took the
# height as written: under rankdir=LR or RL, where the layout has the label
# turned, the bend was inside the label. The edit has it read the size
# turned, by the function flat-label-turned.patch adds.
edit "${gv}/lib/dotgen/dotsplines.c" \
  's|^    lp.y -= ED_label(e)->dimen.y / 2.0;$|    lp.y -= size_of(e).y / 2.0;|' \
  '^    lp.y -= size_of(e).y / 2.0;$' \
  "make_flat_labeled_edge's bend of a line at its label"

# sameport (lib/dotgen/sameport.c) puts the end edges share on the node's
# outline, by clipping a line from the node's centre at its shape. It runs
# before the edges are routed, when a node with self loops still has the
# width dot gave it to keep room for them (make_LR_constraints, position.c;
# put back as dot_splines_ starts, dotsplines.c), and a shape is sized by
# its node's width: the shared end was set on an outline wider than the
# node's, 19 points off the node in the issue's graph. The edits have
# sameport read the node at its own width, which position keeps in ND_mval,
# and put the wide one back for dot_splines_ to find. The length of the line
# it clips is taken before, from the wide node as it was: the clip ends
# where it did for a shape that does not go by the node's width.
edit "${gv}/lib/dotgen/sameport.c" \
  's|^\(    r = fmax(ND_lw(u) + ND_rw(u), ND_ht(u) + GD_ranksep(agraphof(u)));\) // far away$|\1 const double wide = ND_rw(u); if (ND_other(u).list) ND_rw(u) = ND_mval(u);|' \
  '^    r = fmax(ND_lw(u) + ND_rw(u), ND_ht(u) + GD_ranksep(agraphof(u))); const double wide = ND_rw(u); if (ND_other(u).list) ND_rw(u) = ND_mval(u);$' \
  "sameport's reach past the node"
edit "${gv}/lib/dotgen/sameport.c" \
  's|^    prt.constrained = false;$|    ND_rw(u) = wide; &|' \
  '^    ND_rw(u) = wide;     prt.constrained = false;$' \
  "sameport's port, once placed"

# make_flat_adj_edges (lib/dotgen/dotsplines.c) routes the edges between two
# neighbours in a rank, when one has a port, by laying the two nodes out
# alone and copying the splines, each written from the first node of that
# layout to the second. edge_normalize, when dot is done, takes an edge
# within a rank to be written from the left node to the right and turns
# round those whose tail is the right one. For rankdir=LR or RL
# make_flat_adj_edges swaps the two nodes first, so its copies were written
# from the right node: every such edge ended up written from its head to
# its tail, with its headlabel at its tail and its taillabel at its head.
# The patch turns each copy round in a graph turned by rankdir. Applied to
# dotsplines.c as the edits above left it.
apply flat-port-turned.patch "${gv}/lib/dotgen/dotsplines.c" 42fe4445f4e2436db4e2c2b377b92d6fb3d1ef6ae46117bcfc5e1a624615f8e5 \
  'packcloser: the layout of the two nodes routes every edge from its'

# The layout make_flat_adj_edges makes of two neighbours in a rank copies
# their edges with their attributes, and an end sameport gave an edge is no
# attribute: the copy was routed without it, and of the edges that share an
# end by samehead or sametail the one between two neighbours ended
# elsewhere on the node, 25 points from the others in the issue's graph.
# The patch gives each copy the end sameport made, which is the one with no
# name, turned a quarter as that layout is, and takes the copy out of its
# samehead or sametail, for the sameport of that layout to leave it be.
# Applied to dotsplines.c as flat-port-turned.patch left it.
apply sameport-flat-neighbours.patch "${gv}/lib/dotgen/dotsplines.c" f5888b59d84499f25f2e7907dea7bdc8e04b36bda52d47f9496d8d662322707d \
  'packcloser: an end sameport gave an edge of the graph, given to the edge.s'

# interclexp (lib/dotgen/cluster.c) goes through the edges that leave a
# cluster. One that runs within a rank beside the edge before it, with the
# same ends, is marked as standing behind that edge and passed over as "an
# internal edge", in no list of its node: it is listed when the loop meets it
# again from its other end. Where the other end is not gone through, a node
# in no cluster or one dot took out of its cluster for being in another
# already, the edge was in no list at all, so it was never routed: "lost n0 n3 edge" and no drawing,
# or a drawing without it. The edit lists the edge where it is marked.
edit "${gv}/lib/dotgen/cluster.c" \
  's|^          continue; /\* internal edge \*/$|          { if (ED_to_virt(e) == prev) safe_other_edge(e); continue; } /* internal edge */|' \
  '^          { if (ED_to_virt(e) == prev) safe_other_edge(e); continue; } /\* internal edge \*/$' \
  "interclexp's passing over an edge beside the one before"

# ortho cuts the room round the nodes into rectangles (partition,
# lib/ortho/partition.c), which takes two coordinates for one when they are
# within C_EPS of each other, or when adding C_EPS to the lower rounds up to
# the higher, and builds its maze of them (mkMaze, lib/ortho/maze.c) by
# matching their sides exactly. twopi and circo set nodes round circles, and
# the sides of two nodes' boxes are then often a rounding apart: the
# rectangles came back overlapping or apart by that much, the maze's cells
# did not fit together, and ortho stopped on an assertion (chanSearch), read
# through a null (convertSPtoRoute), or routed an edge between points on
# neither of its nodes. The patch has mkMaze give the sides of its nodes'
# boxes that the partition would take for one a single value before the
# partition sees them, by the partition's own tests. A graph with no two
# sides that close is routed as it was, and so is one with a side that is no
# number, which fdp makes of two nodes pinned at one point.
apply ortho-coords.patch "${gv}/lib/ortho/maze.c" 8701cadf6508007701a6be022996d787064ac1623e81c6fca85182cb2405902e \
  'packcloser: one value for coordinates the partition takes for equal'

# mkMazeGraph ends by checking that each side in its maze has a cell on both
# hands (chkSgraph), with an assertion. Nodes that overlap, which neato is
# given by pinned positions and dot makes of a node in two clusters, can
# leave the partition returning rectangles that are no partition, and a
# side with one cell: the library stopped there. Which rectangles come back
# depends on the order the partition takes the nodes' sides in, drawn from
# the C library's generator, so the same graph has `dot` say the partition
# failed and draw straight edges. The patch has chkSgraph say whether the
# maze is whole, and mkMaze free a maze that is not and return none, which
# is the failure its callers know: dot reports the error, and the neato
# engines draw the edges straight.
apply maze-check.patch "${gv}/lib/ortho/maze.c" daa149bc54b8fbb05bbe8ce7d2753d0cb1aa726cf21a243ed380bc902aeed87d \
  'packcloser: false for a maze with a side that has no cell on one hand'

# clip_and_install (lib/common/splines.c) clips a route at its two nodes by
# stepping its start forward and its end back to the piece that leaves each
# node. Between nodes that touch, the start passes the end: the drawing is
# given a size counted from the wrong side, larger than what was allocated
# for it, and whatever sizes the drawing next reads outside it, or neato and
# fdp, placing a label on it, reach the code they say cannot be reached.
# The start stops at the end: one piece is drawn.
edit "${gv}/lib/common/splines.c" \
  's/^  arrow_clip(fe, hn, ps, &start, &end, newspl, info);$/  if (start > end) start = end; arrow_clip(fe, hn, ps, \&start, \&end, newspl, info);/' \
  '^  if (start > end) start = end; arrow_clip(fe, hn, ps, &start, &end, newspl, info);$' clip_and_install

# neato, fdp and sfdp keep the number of dimensions they lay out in as an
# unsigned short, and bound it by ten only once it is stored: a dim or dimen
# of 65536 is 0 there, and the layout reads and writes outside arrays made
# for no dimension. It is bounded before it is stored.
edit "${gv}/lib/neatogen/neatoinit.c" \
  's/^\([[:space:]]*\)GD_ndim(agroot(g)) = \(late_int(.*)\);$/\1GD_ndim(agroot(g)) = MIN(\2, MAXDIM);/' \
  '^[[:space:]]*GD_ndim(agroot(g)) = MIN(late_int(.*), MAXDIM);$' neato_init_graph
edit "${gv}/lib/sfdpgen/sfdpinit.c" \
  's/^\([[:space:]]*\)GD_ndim(agroot(g)) = \(late_int(.*)\);$/\1GD_ndim(agroot(g)) = MIN(\2, MAXDIM);/' \
  '^[[:space:]]*GD_ndim(agroot(g)) = MIN(late_int(.*), MAXDIM);$' sfdp_init_graph
edit "${gv}/lib/fdpgen/layout.c" \
  's/^\([[:space:]]*\)GD_ndim(agroot(g)) = \(late_int(.*)\);$/\1GD_ndim(agroot(g)) = MIN(\2, MAXDIM);/' \
  '^[[:space:]]*GD_ndim(agroot(g)) = MIN(late_int(.*), MAXDIM);$' fdp_init_graph

# neato takes a maxiter below 0 as it is written and then lays nothing out:
# every node stays where it started, on one point, for what draws the edges.
# A maxiter below 0 is not set.
edit "${gv}/lib/neatogen/neatoinit.c" \
  's/^    if ((str = agget(g, "maxiter")))$/    if ((str = agget(g, "maxiter")) \&\& atoi(str) >= 0)/' \
  '^    if ((str = agget(g, "maxiter")) && atoi(str) >= 0)$' neatoLayout

# voro_margin is how far past the nodes the box reaches that neato's Voronoi
# adjustment works in, as a share of their extent. Below 0 the box is inside
# out, the nodes get places that are no numbers, and what places a label on
# an edge reaches code it says cannot be reached. Below 0 is 0, the least
# the attribute is documented to be.
edit "${gv}/lib/neatogen/adjust.c" \
  's/^    const double margin = (marg && \*marg != .\\0.) ? atof(marg) : 0.05;$/    const double margin = (marg \&\& *marg != 0) ? fmax(atof(marg), 0) : 0.05;/' \
  '^    const double margin = (marg && \*marg != 0) ? fmax(atof(marg), 0) : 0.05;$' chkBoundBox

# fdp takes K, the length it gives a spring, as it is written, and 0 or less
# as 0: every force is then 0 over 0, no node has a place that is a number,
# and what removes overlaps afterwards (newpos, lib/neatogen/adjust.c) reads
# far outside its arrays. K that is no length is the default.
edit "${gv}/lib/fdpgen/tlayout.c" \
  's/^  D_K = T_K = late_double(g, agattr_text(g, AGRAPH, "K", NULL), DFLT_K, 0.0);$/& if (T_K <= 0) D_K = T_K = DFLT_K;/' \
  '^  D_K = T_K = late_double(g, agattr_text(g, AGRAPH, "K", NULL), DFLT_K, 0.0); if (T_K <= 0) D_K = T_K = DFLT_K;$' fdp_initParams

# A graph with a labelled edge is ranked with every edge twice as long and
# half the rank separation, so that a label has a rank of its own between
# its edge's ends; dot_rank does it for a graph whose own flag says it has
# such a label (GD_has_labels), and position and splines go by the root's.
# A graph that sets pack is laid out a component at a time, and a component
# has no flag: the root's is set as each edge is initialised. So a packed
# graph with a labelled edge was ranked singly and positioned and routed as
# if doubly, and make_flat_edge, for a flat edge in rank 1, read the rank two
# above it, which is before the first. The edits have doDot set the root's
# flag before the first component is laid out, by the test common_init_edge
# makes, and initSubg give it to each component: a packed graph's components
# are ranked as the same graph is without pack.
edit "${gv}/lib/dotgen/dotinit.c" \
  's/^	    pinfo.doSplines = true;$/& { Agsym_t *const label = agattr_text(g, AGEDGE, "label", NULL); for (Agnode_t *n = label ? agfstnode(g) : NULL; n; n = agnxtnode(g, n)) for (Agedge_t *e = agfstout(g, n); e; e = agnxtout(g, e)) if (agxget(e, label)[0]) GD_has_labels(g) |= EDGE_LABEL; }/' \
  '^	    pinfo.doSplines = true; { Agsym_t \*const label = agattr_text(g, AGEDGE, "label", NULL); for (Agnode_t \*n = label ? agfstnode(g) : NULL; n; n = agnxtnode(g, n)) for (Agedge_t \*e = agfstout(g, n); e; e = agnxtout(g, e)) if (agxget(e, label)\[0\]) GD_has_labels(g) |= EDGE_LABEL; }$' \
  "doDot's start on a packed graph's components"
edit "${gv}/lib/dotgen/dotinit.c" \
  's/^    GD_fontnames(sg) = GD_fontnames(g);$/& GD_has_labels(sg) = GD_has_labels(g);/' \
  '^    GD_fontnames(sg) = GD_fontnames(g); GD_has_labels(sg) = GD_has_labels(g);$' \
  "initSubg's copying of the root's settings"

# dot notes which nodes of a rank a flat edge orders in a matrix a rank, made
# for the graph and for each cluster as its crossings are counted, and freed
# for the graph alone: a cluster's stayed, 13 bytes and up a rank a layout.
# Nothing reads a cluster's after its own crossings are counted (left2right,
# for the graph mincross is given): it is freed there.
edit "${gv}/lib/dotgen/mincross.c" \
  's/^  int64_t nc = mincross(g, 2);$/& for (int r = GD_minrank(g); r <= GD_maxrank(g); r++) { free_matrix(GD_rank(g)[r].flat); GD_rank(g)[r].flat = NULL; }/' \
  '^  int64_t nc = mincross(g, 2); for (int r = GD_minrank(g); r <= GD_maxrank(g); r++) { free_matrix(GD_rank(g)\[r\].flat); GD_rank(g)\[r\].flat = NULL; }$' \
  "mincross_clust's counting of a cluster's crossings"
# The graph's own is made anew for each of its connected components, over the
# one the component before had: the same bytes for every component but the
# last that has a flat edge in a rank. The one it replaces is freed; a rank
# starts with none (allocate_ranks zeroes them).
edit "${gv}/lib/dotgen/mincross.c" 's/^        GD_rank(g)\[r\].flat =$/        free_matrix(GD_rank(g)[r].flat); GD_rank(g)[r].flat =/' \
  '^        free_matrix(GD_rank(g)\[r\].flat); GD_rank(g)\[r\].flat =$' "flat_breakcycles' making of a rank's matrix"
[ "$(grep -c 'new_matrix(' "${gv}/lib/dotgen/mincross.c")" = 3 ] || {
  echo "lib/dotgen/mincross.c: a matrix made where the leak fixes do not know" >&2
  exit 1
}

# save_vlist (lib/dotgen/mincross.c) takes the first node of each of a
# cluster's ranks for the rank's leader. A cluster another cluster took nodes
# from can have a rank with none of its own, and what stands at its place in
# the rank is then another cluster's stand-in, freed when that cluster is laid
# out, or nothing: rec_reset_vlists read through it. The leader is the first
# node there that is one and is not another cluster's stand-in; a rank with no
# such node has no leader, which rec_reset_vlists already passes over. n
# counts the empty places too.
edit "${gv}/lib/dotgen/mincross.c" \
  's/^      GD_rankleader(g)\[r\] = GD_rank(g)\[r\]\.v\[0\];$/      GD_rankleader(g)[r] = NULL; for (int k = 0; k < GD_rank(g)[r].n; k++) { node_t *own = GD_rank(g)[r].v[k]; if (own != NULL \&\& !(ND_node_type(own) == VIRTUAL \&\& ND_ranktype(own) == CLUSTER \&\& ND_clust(own) != g)) { GD_rankleader(g)[r] = own; break; } }/' \
  '^      GD_rankleader(g)\[r\] = NULL; for (int k = 0; k < GD_rank(g)\[r\]\.n; k++) { node_t \*own = ' \
  "save_vlist's taking of a rank's leader"

# separate_subclust (lib/dotgen/position.c) sets two sibling clusters that
# share ranks side by side, in the order of the nodes that stand first for
# each in the first rank they share. A cluster a rank set or another cluster
# took nodes from can have none there, and its place in the root's rank is
# then where its stand-in stood: the node there is another's, or, at the end
# of the rank, a null, which was read through. The patch orders the two by
# those places, which is the order of the nodes standing there, and follows
# neither; a place outside the root's rank leaves the two not set apart.
apply subclust-place.patch "${gv}/lib/dotgen/position.c" 807176d04f5a08eb8bff4d22556f51f906826eb495a83b0ca60fae3b48ec2dcd \
  "packcloser: by the place each holds in the root's rank, never by the node there"

# Network simplex (lib/common/ns.c) starts from a ranking that takes the
# constraints in order, which constraints that go round in a circle do not
# have: init_rank says "trouble in init_rank" and rank2 went on as if it had
# one. dot's constraints on where nodes stand from left to right can go round
# for clusters that overlap, and it then drew edges through a layout with no
# such places, reading a null. The patch has rank2 give the graph up there
# with the 2 its comment keeps for "something seriously wrong", and
# dot_position (lib/dotgen/position.c) takes that for the layout's failure,
# the edges it made for the constraints taken off first as they are after a
# ranking.
apply init-rank.patch "${gv}/lib/common/ns.c" a605c79af5e91866bf84f06eb49930f7b767f95f0f24a4edea8d1fbf08afc3fe \
  'packcloser: false when the constraints go round in a circle'
edit "${gv}/lib/dotgen/position.c" \
  's|^  if (rank(g, 2, nsiter2(g))) { /\* LR balance == 2 \*/$|  const int ranked = rank(g, 2, nsiter2(g)); if (ranked == 2) { remove_aux_edges(g); return ranked; } if (ranked) { /* LR balance == 2 */|' \
  '^  const int ranked = rank(g, 2, nsiter2(g)); if (ranked == 2) { remove_aux_edges(g); return ranked; } if (ranked) {' \
  "dot_position's ranking of the nodes from left to right"

# connectGraph (same file) ties a rank none of whose nodes has an edge to
# another rank to the next rank's first node, or the one before for the last
# rank, and asserts there is one. newrank with pack can leave a rank between
# two others with no node, and a graph can have one rank: the assertion, or
# a read before the ranks. The patch takes the first node of the nearest
# rank that has one, the one after first, and ties nothing when there is
# none. Applied to position.c as the edits above left it.
apply connect-rank.patch "${gv}/lib/dotgen/position.c" 79244de75ab4ee99c8f778f469608c2bdfcfc291d391c58f63006ce9e506a5fe \
  'packcloser: the nearest rank that has a node, the one after first'

# dot_position sets the nodes from left to right by a ranking of
# constraints, and when network simplex finds them in more than one piece it
# has connectGraph tie the ranks together, ranks again and asserts that this
# time it held. It did not for components that newrank ranked with edges
# still marked by the component before (see dot_rank's edit below): the
# assertion, and without it nodes set in places no ranking gave. No graph is
# known to come here since that edit; one that did would have dot_position
# say so and give the layout up, as it does for constraints that go round in
# a circle.
edit "${gv}/lib/dotgen/position.c" \
  's/^    assert(rank_result == 0);$/    if (rank_result != 0) { agerrorf("the constraints on where the nodes of %s stand are in pieces that could not be joined\\n", agnameof(g)); remove_aux_edges(g); return 2; }/' \
  '^    if (rank_result != 0) { agerrorf("the constraints on where the nodes of %s stand are in pieces that could not be joined\\n", agnameof(g)); remove_aux_edges(g); return 2; }$' \
  "dot_position's second ranking of the nodes from left to right"

# newrank (lib/dotgen/rank.c) asks dot_lca for the cluster two nodes share,
# which walks up from each node's cluster by GD_parent. The graph being
# laid out is the top of that walk when it is the root; a component of a
# graph that sets pack is not, its outermost clusters have no parent and a
# node outside them no cluster, and dot_lca read the level and the parent of
# that null: a crash in a process, and under wasm a walk that did not end.
# A null there is the top: the other side walks up to it.
edit "${gv}/lib/dotgen/rank.c" \
  's/^    if (GD_level(c0) >= GD_level(c1))$/    if (c1 == NULL || (c0 != NULL \&\& GD_level(c0) >= GD_level(c1)))/' \
  '^    if (c1 == NULL || (c0 != NULL && GD_level(c0) >= GD_level(c1)))$' \
  "dot_lca's choice of the side to walk up"

# A cluster with no node is a component of its own for a graph that sets
# pack, and dot lays each component out. newrank (dot2_rank) builds its
# constraints from the nodes and hands network simplex none: feasible_tree
# asserts on a count of nodes less one, and the code after it reads the first
# node. dot's older ranking takes a graph with no node, and such a component
# is ranked by it.
edit "${gv}/lib/dotgen/rank.c" \
  's/^  if (mapbool(agget(g, "newrank"))) {$/  if (agfstnode(g) != NULL \&\& mapbool(agget(g, "newrank"))) {/' \
  '^  if (agfstnode(g) != NULL && mapbool(agget(g, "newrank"))) {$' \
  "dot_rank's choice of a ranking"

# A graph that sets pack is laid out a component at a time, and clusters
# that share nodes make components that share edges. dot keeps in an edge
# the one standing in for it (ED_to_virt), and an edge that has one counts
# as dealt with. Its older ranking ends by clearing that for every edge
# (cleanup1); newrank does not, so a component ranked by it met edges still
# marked by the component before. class2 then took such an edge for its own
# stand-in and dot walked that circle without end (getmainedge), read
# through a null (make_flat_bottom_edges), or was left with constraints in
# pieces (dot_position, above). The edit has newrank start, as the older
# ranking ends, with no edge of its graph marked. A graph laid out whole has
# none marked there, and is laid out as it was.
edit "${gv}/lib/dotgen/rank.c" \
  's/^  if (agfstnode(g) != NULL \&\& mapbool(agget(g, "newrank"))) {$/& for (node_t *n = agfstnode(g); n; n = agnxtnode(g, n)) for (edge_t *e = agfstout(g, n); e; e = agnxtout(g, e)) ED_to_virt(e) = NULL;/' \
  '^  if (agfstnode(g) != NULL && mapbool(agget(g, "newrank"))) { for (node_t \*n = agfstnode(g); n; n = agnxtnode(g, n)) for (edge_t \*e = agfstout(g, n); e; e = agnxtout(g, e)) ED_to_virt(e) = NULL;$' \
  "dot_rank's start of newrank's ranking"

# newrank's ranking (dot2_rank, same file) keeps three things in a node
# while it works: the set the node is ranked with, the node of the
# constraint graph that stands for the set, and the node's cluster. It sets
# each only where there is none, and leaves them when it ends. Clusters that
# share nodes put a node in more than one component of a graph that sets
# pack, each ranked in turn: the node came to the next ranking with the set,
# the stand-in and the cluster of the one before, the stand-in freed with
# that component's constraint graph and read through. Each ranking starts
# its nodes with none of the three.
edit "${gv}/lib/dotgen/rank.c" \
  's/^  compile_samerank(g, 0);$/  for (node_t *n = agfstnode(g); n; n = agnxtnode(g, n)) { ND_set(n) = NULL; ND_rep(n) = NULL; ND_clust(n) = NULL; } compile_samerank(g, 0);/' \
  '^  for (node_t \*n = agfstnode(g); n; n = agnxtnode(g, n)) { ND_set(n) = NULL; ND_rep(n) = NULL; ND_clust(n) = NULL; } compile_samerank(g, 0);$' \
  "dot2_rank's start"

# neato's smart start (start=self) keeps for each node that is not a pivot
# its distance to every pivot, in arrays it makes n long, n the number of
# nodes. It is asked for 40 pivots whatever the graph, so a graph with fewer
# nodes than that had the entries written past the arrays.
# They are made as long as what one node is written.
edit "${gv}/lib/neatogen/stress.c" \
  's/^	    available_space = n;$/	    available_space = n > num_neighbors ? n : num_neighbors;/' \
  '^	    available_space = n > num_neighbors ? n : num_neighbors;$' \
  "sparse_stress_subspace_majorization_kD's room for a node's pivots"

# Built without a triangulation library, remove_overlap is a stand-in that
# reports an error whatever it is given, and sfdp calls it at the end of
# every layout: it reports when it is given sizes, which is when it was asked
# for something.
edit "${gv}/lib/neatogen/overlap.c" \
  's/^    if (!atomic_flag_test_and_set(&once)) {$/    if (label_sizes \&\& !atomic_flag_test_and_set(\&once)) {/' \
  '^    if (label_sizes && !atomic_flag_test_and_set(&once)) {$' "the stand-in remove_overlap"

# The DOT writer puts a string in its canonical form into a buffer of 2n+3
# bytes, and the form can be longer: a quote is two bytes, and a line break,
# two more, goes in after every linelength characters. 4n+3 holds any string.
edit "${gv}/lib/cgraph/agstrcanon.h" \
  's/^  return 2 \* strlen(str) + 3;$/  return 4 * strlen(str) + 3;/' \
  '^  return 4 \* strlen(str) + 3;$' agstrcanon_bytes

# For an edge within a rank that runs from right to left, mincross makes an
# edge of its own the other way (flat_rev, lib/dotgen/mincross.c) and puts it
# among the edges its tail has within the rank, beside the graph's own.
# dot_cleanup (lib/dotgen/dotinit.c) frees the edges dot made that run
# between ranks, and none of those within one: each such edge, and its
# record, stayed allocated after the layout was freed. The patch frees them
# with the others, telling them from the graph's own edges by their record,
# which dot allocates itself and gives no name, and from the edges ordering
# makes between a node's neighbours, which have no name either, by their
# kind (REVERSED): those are freed by mincross (cleanup2), and one left
# listed by a layout given up can end at a node already freed. Applied to
# dotinit.c as every edit above left it.
apply flat-rev-freed.patch "${gv}/lib/dotgen/dotinit.c" 4a1013e5c04895a9e2b0d85411e4719a4dc9189cd4a8ed1bcb748d10d127c3bf \
  'packcloser: among a node.s edges within its rank are the graph.s own'

# For newrank, dot fills a cluster's empty ranks with nodes it adds to the
# graph, in a subgraph "_new_rank", and takes them out before it routes the
# edges (removeFill, lib/dotgen/dotinit.c). A layout given up before that,
# by dot_mincross or dot_position, returned with them in: the caller's graph
# had nodes it never made, three more with each layout of the graph of the
# check, and they were laid out and written with it from then on. They are
# left in until the layout is freed, as the lists dot_cleanup walks hold
# them, and the edit has dot_cleanup take them out and close the subgraph,
# for a layout made under newrank as removeFill is: a subgraph of that name
# in a graph without newrank is the caller's own.
#
# Under newrank a graph can have a subgraph "_new_rank" of its own too, and
# dot then puts its nodes in that one: removeFill deleted every node of it,
# the graph's own with dot's, and dot_splines read one of them, freed. The
# edits have dot mark each node it fills a rank with by a record of its own,
# "dot_fill", bound after the node's layout record, which stays the one in
# front, and mark the subgraph the same way when dot is the one that made
# it. removeFill and dot_cleanup then delete the marked nodes alone, and
# close the subgraph only when it is marked.
edit "${gv}/lib/dotgen/mincross.c" \
  's|^        sg = agsubg(dot_root(g), "_new_rank", 1);$|        { const bool theirs = agsubg(dot_root(g), "_new_rank", 0) != NULL; sg = agsubg(dot_root(g), "_new_rank", 1); if (!theirs) agbindrec(sg, "dot_fill", sizeof(Agrec_t), false); }|' \
  '^        { const bool theirs = agsubg(dot_root(g), "_new_rank", 0) != NULL; sg = agsubg(dot_root(g), "_new_rank", 1); if (!theirs) agbindrec(sg, "dot_fill", sizeof(Agrec_t), false); }$' \
  "realFillRanks' making of its subgraph"
edit "${gv}/lib/dotgen/mincross.c" \
  's|^      agbindrec(n, "Agnodeinfo_t", sizeof(Agnodeinfo_t), true);$|& agbindrec(n, "dot_fill", sizeof(Agrec_t), false);|' \
  '^      agbindrec(n, "Agnodeinfo_t", sizeof(Agnodeinfo_t), true); agbindrec(n, "dot_fill", sizeof(Agrec_t), false);$' \
  "realFillRanks' making of a node"
edit "${gv}/lib/dotgen/dotinit.c" \
  's|^	nxt = agnxtnode(sg, n);$|& if (!aggetrec(n, "dot_fill", 0)) continue;|' \
  '^	nxt = agnxtnode(sg, n); if (!aggetrec(n, "dot_fill", 0)) continue;$' \
  "removeFill's walk of its subgraph"
edit "${gv}/lib/dotgen/dotinit.c" \
  's|^    agclose(sg);$|    if (aggetrec(sg, "dot_fill", 0)) agclose(sg);|' \
  '^    if (aggetrec(sg, "dot_fill", 0)) agclose(sg);$' \
  "removeFill's closing of its subgraph"
edit "${gv}/lib/dotgen/dotinit.c" \
  's|^    dot_cleanup_graph(g);$|    { Agraph_t *const fill = (GD_flags(g) \& NEW_RANK) ? agsubg(g, "_new_rank", 0) : NULL; if (fill) { for (Agnode_t *next = NULL, *v = agfstnode(fill); v; v = next) { next = agnxtnode(fill, v); if (aggetrec(v, "dot_fill", 0)) agdelnode(g, v); } if (aggetrec(fill, "dot_fill", 0)) agclose(fill); } } dot_cleanup_graph(g);|' \
  '^    { Agraph_t \*const fill = (GD_flags(g) & NEW_RANK) ? agsubg(g, "_new_rank", 0) : NULL; if (fill) { .*if (aggetrec(v, "dot_fill", 0)) agdelnode(g, v); } if (aggetrec(fill, "dot_fill", 0)) agclose(fill); } } dot_cleanup_graph(g);$' \
  "dot_cleanup's last step"

# dot reads nslimit and nslimit1 with atof (lib/dotgen/position.c and
# rank.c) and gives network simplex that many times the count of nodes as
# its iterations. A number past a million is no number here (numbers.c), and
# atof's no number is 0: `digraph { nslimit=10000000; a -> b; a -> c; b -> d;
# c -> d; d -> a; }` got no iteration at all and another drawing than the
# one it has with no limit. The three read the limit with numbers.c's
# gv_limit, for which a number past a million is a million, and so is an
# infinite one.
edit "${gv}/lib/dotgen/position.c" \
  's/^    maxiter = scale_clamp(agnnodes(g), atof(s));$/    { extern double gv_limit(const char *); maxiter = scale_clamp(agnnodes(g), gv_limit(s)); }/' \
  '^    { extern double gv_limit(const char \*); maxiter = scale_clamp(agnnodes(g), gv_limit(s)); }$' \
  "nsiter2's reading of nslimit"
edit "${gv}/lib/dotgen/rank.c" \
  's/^    maxiter = scale_clamp(agnnodes(g), atof(s));$/    { extern double gv_limit(const char *); maxiter = scale_clamp(agnnodes(g), gv_limit(s)); }/' \
  '^    { extern double gv_limit(const char \*); maxiter = scale_clamp(agnnodes(g), gv_limit(s)); }$' \
  "the two readings of nslimit1" 2

# A number past a million is no number here (numbers.c). A size is in inches
# and a million of them is past any drawing, but a place can be written in
# points: neato reads the places of a graph that is laid out already (-n) in
# points, and so do neato and fdp with inputscale=72. A million points is
# 13,889 inches, and a layout can be that tall: a chain of 15,000 nodes laid
# out by dot is, and `neato -n2` read its places as none, with an error for
# each node and no edge drawn. Where neato and fdp read a place (a node's
# pos, an edge's, a label's lp, a bb) the limit is a million inches in the
# unit the place is written in, seventy-two million when that is points:
# numbers.c's gv_sscanf_place.
edit "${gv}/lib/neatogen/neatoinit.c" \
  's/^bool user_pos(attrsym_t \*posptr, attrsym_t \*pinptr, node_t \*np, int nG) {$/int gv_sscanf_place(const char *, const char *, ...); &/' \
  '^int gv_sscanf_place(const char \*, const char \*, \.\.\.); bool user_pos(attrsym_t \*posptr, attrsym_t \*pinptr, node_t \*np, int nG) {$' \
  "user_pos, which the reader of places is declared before"
edit "${gv}/lib/neatogen/neatoinit.c" \
  '/%lf/s/\([ (!]\)sscanf(/\1gv_sscanf_place(/' \
  '[ (!]gv_sscanf_place(.*%lf' \
  "neato's readings of a place" 9
edit "${gv}/lib/fdpgen/fdpinit.c" \
  's/^static void initialPositions(graph_t \*g) {$/int gv_sscanf_place(const char *, const char *, ...); &/' \
  '^int gv_sscanf_place(const char \*, const char \*, \.\.\.); static void initialPositions(graph_t \*g) {$' \
  "initialPositions, which the reader of places is declared before"
edit "${gv}/lib/fdpgen/fdpinit.c" \
  '/%lf,%lf%c/s/(sscanf(/(gv_sscanf_place(/' \
  '(gv_sscanf_place(p, "%lf,%lf%c", pvec, pvec + 1, &c)' \
  "fdp's reading of a node's place"
edit "${gv}/lib/fdpgen/layout.c" \
  's/^static void chkPos(graph_t \*g, node_t \*n, layout_info \*infop, boxf \*bbp) {$/int gv_sscanf_place(const char *, const char *, ...); &/' \
  '^int gv_sscanf_place(const char \*, const char \*, \.\.\.); static void chkPos(graph_t \*g, node_t \*n, layout_info \*infop, boxf \*bbp) {$' \
  "chkPos, which the reader of places is declared before"
edit "${gv}/lib/fdpgen/layout.c" \
  '/%lf,%lf,%lf,%lf%c/s/(sscanf(/(gv_sscanf_place(/' \
  '(gv_sscanf_place(p, "%lf,%lf,%lf,%lf%c"' \
  "fdp's reading of a cluster's box"

# dot makes a node for every rank an edge crosses, and its work grows with
# the square of them: an edge of minlen 5000 beside a labelled one takes six
# seconds, one of 20000 more than thirty, one of 65536 does not end. An
# edge is at most a thousand ranks long.
edit "${gv}/lib/dotgen/dotinit.c" \
  's/^    ED_minlen(e) = late_int(e, E_minlen, 1, 0);$/& if (ED_minlen(e) > 1000) ED_minlen(e) = 1000;/' \
  '^    ED_minlen(e) = late_int(e, E_minlen, 1, 0); if (ED_minlen(e) > 1000) ED_minlen(e) = 1000;$' dot_init_edge

# dot's clean-up frees the nodes dot made, and of each the lists of its edges
# to the ranks above and below (free_virtual_node_list, lib/dotgen/dotinit.c).
# A node dot made has edges within its rank too, when `ordering` ties it to
# its neighbours, and a list of them, which nothing freed: 8 bytes a layout
# of `digraph { ordering=in; n4 -> n5 [label="L"]; n6 -> n5; }`. The same
# for the nodes concentrate merges away (dot_free_merged, lib/dotgen/conc.c).
edit "${gv}/lib/dotgen/dotinit.c" \
  's/^	    free_list(ND_in(vn));$/& free_list(ND_flat_out(vn)); free_list(ND_flat_in(vn)); free_list(ND_other(vn));/' \
  'free_list(ND_in(vn)); free_list(ND_flat_out(vn)); free_list(ND_flat_in(vn)); free_list(ND_other(vn));$' free_virtual_node_list
edit "${gv}/lib/dotgen/conc.c" \
  's/^    free(ND_out(m->nodes\[i\]).list);$/& free(ND_flat_out(m->nodes[i]).list); free(ND_flat_in(m->nodes[i]).list); free(ND_other(m->nodes[i]).list);/' \
  'free(ND_other(m->nodes\[i\]).list);$' dot_free_merged

# agclose (lib/cgraph/graph.c) closes the map of internal names, the names
# cgraph keeps for what its ID discipline does not name (an anonymous
# subgraph's `%3`), for whatever graph it closes. The map is the root's: a
# subgraph closed took every entry out of reach, never freed, and the names
# with them. dot closes subgraphs in each layout of a graph that sets pack
# (the components, with a copy of each subgraph in them): 32 bytes a layout
# of `digraph { pack=16; { n3; } }`. The map is closed with the root.
edit "${gv}/lib/cgraph/graph.c" \
  's/^    aginternalmapclose(g);$/    if (par == NULL) aginternalmapclose(g);/' \
  '^    if (par == NULL) aginternalmapclose(g);$' agclose

# flat_search (lib/dotgen/mincross.c) takes an edge within a rank that runs
# back along its search out of the graph's lists and makes one the other way,
# but not for an edge `ordering` made, which it drops: that edge was never
# freed, 280 bytes a layout of
# `digraph { ordering=out; subgraph cluster_0 { } n3 -> n2; n3 -> n2 [tailport=s]; }`.
edit "${gv}/lib/dotgen/mincross.c" \
  's/^        if (ED_edge_type(e) == FLATORDER)$/        const bool ordering = ED_edge_type(e) == FLATORDER; if (ordering) { free(e->base.data); free(e); } if (ordering)/' \
  'if (ordering) { free(e->base.data); free(e); } if (ordering)$' flat_search

# A graph that sets pack is laid out a component at a time (doDot,
# lib/dotgen/dotinit.c), and dot's clean-up frees the edges and nodes dot
# made by walking the node list of the graph it is given: the root, which in
# a packed graph has none. What dot made for each component stayed for good,
# some 650 bytes a layout of `digraph { pack=8; a -> b; c -> d; }`. Each
# component's are noted in the root's record when its layout ends and freed
# by dot_cleanup; an edge the ranking of a later component frees, left by
# an earlier one on an edge the two share (cleanup1, lib/dotgen/rank.c), is
# struck from the record, and an edge concentrate merged away that an edge
# of the graph still names (dot_merged_disowned, lib/dotgen/conc.c), which
# was dropped for that later ranking to free, is noted as well. Clusters
# that share a node make it, and the edges it has in both, part of two
# components: each component's layout made the node's label, shape and edge
# lists and the edges' labels anew over the ones before, which are now freed
# first (renew_shared), and a cluster copied back from two components frees
# what the first copy gave it (copyCluster). Applied to dotinit.c as every
# edit above left it.
apply pack-kept.patch "${gv}/lib/dotgen/dotinit.c" 64b0feee4f27e2710e1b87743348c383b3bdbdf2c90262a2b57db0906043765d \
  'packcloser_kept'
edit "${gv}/lib/dotgen/rank.c" \
  's/^      if (f && ED_to_orig(f) == e) {$/& extern void dot_kept_forget(graph_t *g, edge_t *e); dot_kept_forget(g, f);/' \
  'dot_kept_forget(g, f);$' cleanup1
edit "${gv}/lib/dotgen/conc.c" \
  's/^    if (!disowned\[i\])$/    if (disowned[i]) { extern void dot_keep_edge(graph_t *g, edge_t *e); dot_keep_edge(g, m->edges[i]); } else/' \
  'dot_keep_edge(g, m->edges\[i\]); } else$' dot_merged_disowned

# allocate_ranks (lib/dotgen/mincross.c) makes a graph's ranks from its
# lowest to its highest, and dot's clean-up frees them from the lowest to the
# highest the graph has by then (dot_cleanup_graph, lib/dotgen/dotinit.c). A
# cluster whose ranks are counted again from its nodes, as concentrate and a
# rank set that takes one of its nodes have them, ends with fewer, and the
# ranks outside stayed: 8 bytes a layout of
# `digraph { pack=16; concentrate=true; subgraph cluster_0 { n0 -> n2; } { rank=same; n2; } n1 -> n1 [label="L"]; }`.
# The ranks made are noted in a record of the graph's and freed by it.
edit "${gv}/lib/dotgen/mincross.c" \
  's/^  free(cn);$/& { int *const made = (int *)((char *)agbindrec(g, "packcloser_ranks", sizeof(Agrec_t) + 2 * sizeof(int), false) + sizeof(Agrec_t)); made[0] = GD_minrank(g); made[1] = GD_maxrank(g); }/' \
  'made\[1\] = GD_maxrank(g); }$' allocate_ranks
edit "${gv}/lib/dotgen/dotinit.c" \
  's/^	for (i = GD_minrank(g); i <= GD_maxrank(g); i++)$/	const int *const made = aggetrec(g, "packcloser_ranks", 0) ? (const int *)((char *)aggetrec(g, "packcloser_ranks", 0) + sizeof(Agrec_t)) : NULL; for (i = made \&\& made[0] < GD_minrank(g) ? made[0] : GD_minrank(g); i <= (made ? made[1] : GD_maxrank(g)); i++)/' \
  'i <= (made ? made\[1\] : GD_maxrank(g)); i++)$' "dot_cleanup_graph's walk of the ranks"
edit "${gv}/lib/dotgen/dotinit.c" \
  's/^	if (GD_minrank(g) == -1)$/	if (made) agdelrec(g, "packcloser_ranks"); if (GD_minrank(g) == -1)/' \
  '^	if (made) agdelrec(g, "packcloser_ranks"); if (GD_minrank(g) == -1)$' "dot_cleanup_graph's freeing of the ranks"

# dot_mincross (lib/dotgen/mincross.c) orders a graph a connected piece at a
# time, the graph's node list standing for the piece at hand, and joins the
# pieces again when all are done. A piece it gives up on left the list at
# that piece: dot's clean-up, which frees what dot made by walking the list,
# reached none of the others, 5 KiB a layout of the graph in smoke.c. The
# pieces are joined before it returns the failure.
edit "${gv}/lib/dotgen/mincross.c" \
  's/^  cleanup2(g, nc, has_set_vlists);$/  if (rc != 0 \&\& GD_comp(g).size > 1) { node_t *u = NULL; for (size_t c = 0; c < GD_comp(g).size; c++) { node_t *v = GD_comp(g).list[c]; if (u) ND_next(u) = v; ND_prev(v) = u; while (ND_next(v)) v = ND_next(v); u = v; } GD_nlist(g) = GD_comp(g).list[0]; } &/' \
  'GD_nlist(g) = GD_comp(g).list\[0\]; }   cleanup2(g, nc, has_set_vlists);$' dot_mincross

# For an edge within a rank that runs from right to left, mincross makes an
# edge of its own the other way (flat_rev, lib/dotgen/mincross.c), which
# dot's clean-up frees from its tail's list (flat-rev-freed.patch). When a
# later pass turns the rank round, that edge runs the wrong way in its turn:
# it is taken out of the list and another is made for it, which names it as
# the edge it stands for. The one taken out was in no list any more and was
# never freed: 280 bytes a layout of the graph in smoke.c. It is freed with
# the edge that stands for it.
edit "${gv}/lib/dotgen/dotinit.c" \
  's/^	    delete_flat_edge(e);$/& for (edge_t *o = ED_to_orig(e), *up; o \&\& AGDATA(o)->name == NULL \&\& ED_edge_type(o) == REVERSED; o = up) { up = ED_to_orig(o); free(o->base.data); free(o); }/' \
  'up = ED_to_orig(o); free(o->base.data); free(o); }$' free_virtual_edge_list

# neato's makeGraphData (lib/neatogen/neatoinit.c) allocates the edges'
# weights when the graph declares `weight`, and freeGraphData
# (lib/neatogen/delaunay.c) frees the edges and their lengths and not the
# weights: 32 bytes a layout of `digraph { n2 -> n4; n1 -> n5 [weight=0]; }`.
edit "${gv}/lib/neatogen/delaunay.c" \
  '/^void freeGraphData/,/^}/s/^	free(graph\[0\].ewgts);$/& free(graph[0].eweights);/' \
  '^	free(graph\[0\].ewgts); free(graph\[0\].eweights);$' freeGraphData

# osage packs a cluster's own nodes and its clusters into its box, and a node
# two clusters hold is packed by the first one laid out. A cluster left with
# no node and no cluster of its own that way is not the empty cluster the
# code looks for by counting, packs nothing, and keeps the box it started
# from, inside out: every place under it is no number, and what places
# labels stops. It gets the box of an empty cluster, or its label's.
edit "${gv}/lib/osage/osageinit.c" \
  's|^	/\* pack rectangles \*/$|	if (LIST_IS_EMPTY(\&gs) \&\& GD_label(g) == NULL) { GD_bb(g) = (boxf){.UR = {.x = DFLT_SZ, .y = DFLT_SZ}}; LIST_FREE(\&vals); LIST_FREE(\&gs); LIST_FREE(\&children); return; } /* pack rectangles */|' \
  '^	if (LIST_IS_EMPTY(&gs) && GD_label(g) == NULL) { GD_bb(g) = (boxf){.UR = {.x = DFLT_SZ, .y = DFLT_SZ}}; LIST_FREE(&vals); LIST_FREE(&gs); LIST_FREE(&children); return; }' layout
edit "${gv}/lib/osage/osageinit.c" \
  's/^	if (total == 0) {$/	if (total == 0 || LIST_IS_EMPTY(\&gs)) {/' \
  '^	if (total == 0 || LIST_IS_EMPTY(&gs)) {$' layout

# twopi reads ranksep as the list of distances between its rings and uses
# the last one for the rings the list does not reach. A ranksep whose first
# entry is 0 or no number leaves that distance 0: every node is on the
# centre, and what removes overlaps and draws edges gets places that are no
# numbers. No distance read is the default distance.
edit "${gv}/lib/twopigen/circle.c" \
  's/^    for (uint64_t i = rk; i <= maxrank; i++) {$/    if (delx <= 0) delx = DEF_RANKSEP; for (uint64_t i = rk; i <= maxrank; i++) {/' \
  '^    if (delx <= 0) delx = DEF_RANKSEP; for (uint64_t i = rk; i <= maxrank; i++) {$' getRankseps

# sfdp takes K, the length it gives a spring, as it is written; below 0 is
# its word for a length it works out, and 0 is a length of 0: forces divide
# by it and no node has a place that is a number. fdp's K is bounded the
# same way above. 0 is worked out too.
edit "${gv}/lib/sfdpgen/sfdpinit.c" \
  's/^    ctrl->K = late_double(g, agfindgraphattr(g, "K"), -1.0, 0.0);$/& if (ctrl->K <= 0) ctrl->K = -1.0;/' \
  '^    ctrl->K = late_double(g, agfindgraphattr(g, "K"), -1.0, 0.0); if (ctrl->K <= 0) ctrl->K = -1.0;$' tuneControl

# sfdp's smoothing (lib/sfdpgen/post_process.c) averages each node's
# distance to its neighbours and asserts that it has one. A node whose only
# edges are loops has none, and the assertion stops the instance. Its
# average is 0, which nothing reads: the weights are made between
# neighbours.
edit "${gv}/lib/sfdpgen/post_process.c" \
  's/^    assert(nz > 0);$/    if (nz == 0) nz = 1;/' \
  '^    if (nz == 0) nz = 1;$' smoothing 2

# The Voronoi adjustment (newpos, lib/neatogen/adjust.c) moves a node to the
# centre of its cell: the sum of the cell's triangles' centres by their
# areas, over the cell's area. A cell of fewer than three corners, or of
# corners in a line, has no area, and the node is moved to 0 over 0. Nodes in
# a line are enough, which sfdp gives for a small graph; this build has no
# triangulation library, so overlap=prism and sfdp's default go this way
# too. Such a node stays where it is.
edit "${gv}/lib/neatogen/adjust.c" \
  's/^    const Point anchor = ip->verts\[0\];$/    if (ip->n_verts < 3) return; const Point anchor = ip->verts[0];/' \
  '^    if (ip->n_verts < 3) return; const Point anchor = ip->verts\[0\];$' newpos
edit "${gv}/lib/neatogen/adjust.c" \
  's/^    ip->site.coord.x = cx \/ totalArea;$/    if (!(totalArea > 0)) return; ip->site.coord.x = cx \/ totalArea;/' \
  '^    if (!(totalArea > 0)) return; ip->site.coord.x = cx / totalArea;$' newpos

# overlap=scale and overlap=scalexy (lib/neatogen/constraint.c) look for the
# least scale that takes every two overlapping nodes apart. Two nodes at one
# place are apart at no scale: mkOverlapSet writes that pair down as needing
# an infinite one in x and in y, scale multiplies every place by it and
# scalexy asserts that it found a finite one. Pinned nodes get there, and so
# does twopi, which leaves at the origin the nodes of a component that
# weight=0 cut off. Such a pair is left out, and the rest is scaled.
edit "${gv}/lib/neatogen/constraint.c" \
  '/^static pointf \*mkOverlapSet/,/^}/s/^	    if (OVERLAP(p->bb, q->bb)) {$/	    if (OVERLAP(p->bb, q->bb) \&\& (p->pos.x != q->pos.x || p->pos.y != q->pos.y)) {/' \
  '^	    if (OVERLAP(p->bb, q->bb) && (p->pos.x != q->pos.x || p->pos.y != q->pos.y)) {$' mkOverlapSet

# sfdp copies the places its embedding worked out to the nodes as they are.
# Attributes it takes as written, such as a repulsiveforce of 1e5 (a power
# distances are raised to), make them overflow into no number, and what
# draws edges and places labels stops on them. A place that is no number is
# the origin, and an error says so.
edit "${gv}/lib/sfdpgen/sfdpinit.c" \
  's/^	    ND_pos(n)\[i\] = npos\[i\];$/	    if (!isfinite(npos[i])) { npos[i] = 0; agerrorf("sfdp gave node %s a place that is no number\\n", agnameof(n)); } ND_pos(n)[i] = npos[i];/' \
  '^	    if (!isfinite(npos\[i\])) { npos\[i\] = 0; agerrorf("sfdp gave node %s a place that is no number' sfdpLayout

# The Voronoi adjustment keeps an array of corners for each node's cell
# (addVertex, lib/neatogen/info.c). sortSites forgets every array at the
# start of a round without freeing it, and freeNodes frees the first node's
# only: 64 bytes a layout under fdp of `digraph { splines=false;
# overlap=false; n0 [fixedsize=true]; n1; n1 -> n0; n0 -> n1 [headlabel="H"]; }`.
# Each array is freed where it is forgotten.
edit "${gv}/lib/neatogen/adjust.c" \
  's/^	breakPoly(\&nodeInfo\[i\].poly);$/	breakPoly(\&nodeInfo[i].poly); free(nodeInfo[i].verts); nodeInfo[i].verts = NULL;/' \
  '^	breakPoly(&nodeInfo\[i\].poly); free(nodeInfo\[i\].verts); nodeInfo\[i\].verts = NULL;$' freeNodes
edit "${gv}/lib/neatogen/adjust.c" \
  '/^static void sortSites/,/^}/s/^	ip->verts = NULL;$/	free(ip->verts); ip->verts = NULL;/' \
  '^	free(ip->verts); ip->verts = NULL;$' sortSites

# A number past a million is no number here, and an integer past a million is
# unset (numbers.c, late_int above). For an edge's weight that changes a
# drawing upstream makes: `digraph { a -> b [weight=2000000]; a -> c; b -> d;
# c -> d [weight=5]; }` has a straight above b there, and had it between b
# and c here, the weight taken for 1. A weight past a million is a million:
# late_int gives that for one an int holds, and late_double reads a weight
# with numbers.c's gv_weight.
edit "${gv}/lib/common/utils.c" \
  's/^  if (p == endp || rv > 1000000)$/  if (attr == E_weight \&\& p != endp \&\& rv > 1000000 \&\& rv <= INT_MAX) return 1000000; if (p == endp || rv > 1000000)/' \
  '^  if (attr == E_weight && p != endp && rv > 1000000 && rv <= INT_MAX) return 1000000; if (p == endp || rv > 1000000)$' late_int
edit "${gv}/lib/common/utils.c" \
  's/^  double rv = strtod(p, \&endp);$/  extern double gv_weight(const char *, char **); double rv = attr == E_weight ? gv_weight(p, \&endp) : strtod(p, \&endp);/' \
  '^  extern double gv_weight(const char \*, char \*\*); double rv = attr == E_weight ? gv_weight(p, &endp) : strtod(p, &endp);$' late_double

# routesplines_ (lib/common/routespl.c) routes an edge through a list of
# boxes. checkpath first takes out of the list the boxes thinner than a
# hundredth of a point, and counts what is left in its own copy of the
# count: the caller goes on with the count from before, and reads past the
# list's new end the boxes left there, the last one twice. pathplan cannot
# triangulate that outline ("triangulation failed") and the edge is lost.
# Whether a box is that thin turns on the last bit of a sum: 35 and
# 35.000000000000007 are the two sides of one here, where an arm64 build,
# which fuses a multiplication into an addition, has 35 twice and no such
# box. The caller takes the count checkpath ends with, and gives it to the
# path too: dot's recover_slack (lib/dotgen/dotsplines.c) walks the path's
# boxes after the routing to give each virtual node the width of its box,
# and with the count from before it could take a box left past the new end,
# which the routing had not narrowed.
edit "${gv}/lib/common/routespl.c" \
  's/^static int checkpath(size_t, boxf \*, path \*);$/& static size_t packcloser_boxn;/' \
  '^static int checkpath(size_t, boxf \*, path \*); static size_t packcloser_boxn;$' checkpath
edit "${gv}/lib/common/routespl.c" \
  's/^  const size_t boxn = pp->nbox;$/  size_t boxn = pp->nbox;/' \
  '^  size_t boxn = pp->nbox;$' routesplines_
edit "${gv}/lib/common/routespl.c" \
  's/^  if (checkpath(boxn, boxes, pp))$/  const int packcloser_bad = checkpath(boxn, boxes, pp); boxn = packcloser_boxn; pp->nbox = boxn; if (packcloser_bad)/' \
  '^  const int packcloser_bad = checkpath(boxn, boxes, pp); boxn = packcloser_boxn; pp->nbox = boxn; if (packcloser_bad)$' routesplines_
edit "${gv}/lib/common/routespl.c" \
  's/^  boxn = i;$/& packcloser_boxn = i;/' \
  '^  boxn = i; packcloser_boxn = i;$' checkpath

# gvLayoutJobs (lib/gvc/gvlayout.c) answers 0 whatever the engine did, and a
# layout dot gave up is left in the graph as one that was made: gvRender
# then writes it. After pack that is a graph with nodes of components dot
# never reached, which have no shape to draw with, and edges whose drawing
# has a piece of no points: writing it called through no function, or
# stopped on an assertion (bezier_bb). dot says when it gave a layout up;
# gvLayoutJobs then marks the graph and answers -1, and a graph so marked
# has no layout done (LAYOUT_DONE, lib/gvc/gvc.h), which is what gvRender
# asks before it writes. The next layout and gvFreeLayout take the mark off.
edit "${gv}/lib/gvc/gvlayout.c" \
  's/^bool gvLayoutDone(Agraph_t \* g)$/int packcloser_layout_failed; &/' \
  '^int packcloser_layout_failed; bool gvLayoutDone(Agraph_t \* g)$' gvLayoutDone
edit "${gv}/lib/gvc/gvlayout.c" \
  's/^	gvle->layout(g);$/	{ extern int packcloser_layout_failed; packcloser_layout_failed = 0; agdelrec(g, "packcloser_gave_up"); } gvle->layout(g);/' \
  '^	{ extern int packcloser_layout_failed; packcloser_layout_failed = 0; agdelrec(g, "packcloser_gave_up"); } gvle->layout(g);$' gvLayoutJobs
edit "${gv}/lib/gvc/gvlayout.c" \
  's/^    gv_fixLocale (0);$/& { extern int packcloser_layout_failed; if (packcloser_layout_failed) { agbindrec(g, "packcloser_gave_up", sizeof(Agrec_t), false); return -1; } }/' \
  '^    gv_fixLocale (0); { extern int packcloser_layout_failed; if (packcloser_layout_failed) { agbindrec(g, "packcloser_gave_up", sizeof(Agrec_t), false); return -1; } }$' gvLayoutJobs
edit "${gv}/lib/gvc/gvlayout.c" \
  '/^int gvFreeLayout/,/^}/s/^    (void)gvc;$/& agdelrec(g, "packcloser_gave_up");/' \
  '^    (void)gvc; agdelrec(g, "packcloser_gave_up");$' gvFreeLayout
edit "${gv}/lib/gvc/gvc.h" \
  's/^#define LAYOUT_DONE(g) (agbindrec(g, "Agraphinfo_t", 0, true) \&\& GD_drawing(g))$/#define LAYOUT_DONE(g) (agbindrec(g, "Agraphinfo_t", 0, true) \&\& GD_drawing(g) \&\& !aggetrec(g, "packcloser_gave_up", 0))/' \
  '^#define LAYOUT_DONE(g) (agbindrec(g, "Agraphinfo_t", 0, true) && GD_drawing(g) && !aggetrec(g, "packcloser_gave_up", 0))$' LAYOUT_DONE
edit "${gv}/lib/dotgen/dotinit.c" \
  's|^	if (doDot(g) != 0) { // error?$|	if (doDot(g) != 0) { extern int packcloser_layout_failed; packcloser_layout_failed = 1;|' \
  '^	if (doDot(g) != 0) { extern int packcloser_layout_failed; packcloser_layout_failed = 1;$' dot_layout
# gvRender and the three like it (lib/gvc/gvc.c) make their job before they
# ask whether a layout was done, and answer -1 with the job left behind:
# the next one to write wrote that job too, to the standard output. The job
# is deleted with the answer.
edit "${gv}/lib/gvc/gvc.c" \
  's/^	agerrorf( "Layout was not done\\n");$/& gvjobs_delete(gvc);/' \
  '^	agerrorf( "Layout was not done\\n"); gvjobs_delete(gvc);$' "a render with no layout" 4

# record_path (lib/common/shapes.c) gives the box an edge's end runs in at a
# record node from the field the end's port is over, and answers that it did
# so even when the port is over no field, with neither the box nor the count
# of boxes set: beginpath and endpath then read both unset. An end is over
# no field a point off the record, where sameport's rounding of the end
# edges share to whole points can put it, and on the record past its last
# field: resize_reclbl grows the fields by whole points, and the last one
# stops short of the record by the fraction. It answers 0 there, for its
# callers to use the node's own box.
edit "${gv}/lib/common/shapes.c" \
  '/^static int record_path(node_t \* n, port \* prt/,/^}/s|^    return side;$|    return i < info->n_flds ? side : 0;|' \
  '^    return i < info->n_flds ? side : 0;$' \
  "record_path's answer"

# make_flat_adj_edges (lib/dotgen/dotsplines.c) routes the edges between two
# neighbours in a rank, and returned at its top when either node is a record,
# with a warning the first time in the process: no such edge was drawn, the
# plainest included. Only the layout of the two nodes alone cannot take a
# record, and all the edges between the two go through it when one of them
# has a port. The return is moved down to it, below the branch that draws
# the edges when none has a port; record-ends.patch, below, takes it out.
# Applied to dotsplines.c as every fix above left it.
apply record-neighbours.patch "${gv}/lib/dotgen/dotsplines.c" 8c2432dd5118711448b3a2187cac960fea9074fddf5430c750e99c5d978bbab1 \
  'packcloser: only the layout of the two nodes, below, cannot take a'

# makeSimpleFlat and makeSimpleFlatLabels (lib/dotgen/dotsplines.c) draw the
# edges between two nodes of a rank from the left node to the right, and set
# the left end at the edge's tail port and the right at its head port. For an
# edge whose tail is the right node the two were crossed, under any rankdir:
# with splines=line a port, given by name or set by samehead or sametail, was
# put at the other node, and the edge ended at its own node's centre. Each
# end takes the port the edge has at that node.
edit "${gv}/lib/dotgen/dotsplines.c" \
  's|^  tp = add_pointf(ND_coord(tn), ED_tail_port(e).p);$|  tp = add_pointf(ND_coord(tn), (agtail(e) == tn ? ED_tail_port(e) : ED_head_port(e)).p);|' \
  '^  tp = add_pointf(ND_coord(tn), (agtail(e) == tn ? ED_tail_port(e) : ED_head_port(e)).p);$' \
  "the left end of an edge within a rank" 2
edit "${gv}/lib/dotgen/dotsplines.c" \
  's|^  hp = add_pointf(ND_coord(hn), ED_head_port(e).p);$|  hp = add_pointf(ND_coord(hn), (aghead(e) == hn ? ED_head_port(e) : ED_tail_port(e)).p);|' \
  '^  hp = add_pointf(ND_coord(hn), (aghead(e) == hn ? ED_head_port(e) : ED_tail_port(e)).p);$' \
  "the right end of an edge within a rank" 2

# sameport (lib/dotgen/sameport.c) gives the end edges share to each edge and
# to the chain of virtual edges that stands for it across the ranks, which it
# follows while the edges are of type VIRTUAL. The chain of an edge into or
# out of a cluster starts with one of type CLUSTER_EDGE: the walk stopped
# there, the chain's last edge kept no port, and the edge was routed to its
# node's centre and, having a port, not clipped. The walk goes on through an
# edge of either type.
edit "${gv}/lib/dotgen/sameport.c" \
  's/^		 f = ED_edge_type(f) == VIRTUAL &&$/		 f = (ED_edge_type(f) == VIRTUAL || ED_edge_type(f) == CLUSTER_EDGE) \&\&/' \
  '^		 f = (ED_edge_type(f) == VIRTUAL || ED_edge_type(f) == CLUSTER_EDGE) &&$' \
  "sameport's walk of an edge's chain" 2

# make_regular_edge (lib/dotgen/dotsplines.c) draws an edge over several
# ranks as one straight line under splines=line, through makeLineEdge, each
# time it is handed a piece of the edge's chain of virtual edges. With
# concentrate an edge has several pieces, and one can start at a virtual node:
# makeLineEdge took a piece whose tail is not the edge's tail for a reversed
# edge, and the edge got a second whole line, from its head's centre to its
# tail, with the arrow at the tail. The line is drawn once an edge, from the
# node of the lower rank by the ranks, and installed from the edge's own
# upper node. Each edge of a group between the same two nodes gets its own
# line at its own ends, with or without concentrate: all were drawn along
# the first one's, at the first one's ports. Applied to dotsplines.c as every
# fix above left it.
apply line-whole-once.patch "${gv}/lib/dotgen/dotsplines.c" 74f763fb4aae2065bb9c2ef2b16a0c92ed969154705b9b36d577be3e8dc84ae4 \
  'packcloser: the whole edge is drawn here, once, from its node of the'

# make_flat_adj_edges (lib/dotgen/dotsplines.c) routes the edges with ports
# between two neighbours in a rank in a layout of the two nodes alone, then
# copies each edge its drawing from its copy there. That layout can fail to
# route a copy, which then has no drawing, and the loop read it through a
# null. Such an edge is left with no drawing: the layout has said it lost it.
apply flat-lost-copy.patch "${gv}/lib/dotgen/dotsplines.c" 11648133226d6c718b330afc64894d8557e4c4536742dcde2e4120eb0770fa74 \
  'packcloser: the layout of the two nodes can fail to route an edge, and'

# The copies make_flat_adj_edges routes are given the end sameport made by
# the test "the end has no name". sameport writes its end, which has none,
# over every edge an edge of a group was merged with: an edge with a port of
# its own, beside edges that share an end between the same two neighbours,
# ended at theirs. The end is handed over for an edge in a group as sameport
# makes one: two edges or more that set the same samehead or sametail at
# the node.
apply own-end-beside-shared.patch "${gv}/lib/dotgen/dotsplines.c" 0c235a2d3e41d0f6ad3831f67a39e72fffe1bb1d8ad58602a4516f9dfd62af8a \
  'packcloser: sameport makes one end for the edges of a group of two or'

# The layout of two neighbours in a rank, in dot (make_flat_adj_edges), looks
# the node attribute fixedsize up as "fixed", which no graph has: in it no
# node is of fixed size, a node smaller than its label and margin is laid out
# at the label's size, and the edges are routed to that larger node, short of
# the real one.
edit "${gv}/lib/dotgen/dotsplines.c" \
  's/^  N_fixed = agfindnodeattr(auxg, "fixed");$/  N_fixed = agfindnodeattr(auxg, "fixedsize");/' \
  '^  N_fixed = agfindnodeattr(auxg, "fixedsize");$' setState

# The layout make_flat_adj_edges makes of two neighbours in a rank turns the
# two a quarter, and a record cannot be copied into it: its fields would be
# laid out again the other way. So one edge with a port between two record
# neighbours had every edge between them refused. A record is copied as a
# box of the record's size, and each end at a record is worked out in the
# graph itself, from the port the edge names, then given to the copy turned,
# with the box of its field, as the end sameport makes is. The refusal goes.
apply record-ends.patch "${gv}/lib/dotgen/dotsplines.c" 33d82ad5699b4aa8afffa5826b367e0f0ba4d5a7ce96e0f0d41019caa64b058b \
  'packcloser: an end an edge of the graph has at a record, given to the'

# The layout make_flat_adj_edges makes of two neighbours in a rank is given
# rankdir LR or TB, by whether the graph is turned, never BT or RL. The copy
# of an edge read its port there: under BT and RL a compass point, or a cell
# of an HTML-like label, was put as under TB and LR, mirrored. Under BT and RL
# an end is worked out in the graph and handed to the copy, as a record's is;
# a "_", a side for dot to pick, stays with the copy, which picks the side
# that faces the other node. An end handed over also marks the copy's node as
# having a port and takes the order and the corner sides compassPort gives,
# so that the copies are ordered as when they read their ports themselves.
apply compass-turned.patch "${gv}/lib/dotgen/dotsplines.c" d121588ca2245a908ede5d082c576086de7a46b17fed89acd78a4cebe6e94b94 \
  'packcloser: whether the copy of e reads this end'"'"'s port itself, as dot has'

# The layout of two neighbours in a rank is a graph of dot's own, auxg, and
# what it has to say of a node (a label too large for its fixed size) the
# graph has said already: said again, it names a graph the user never wrote.
# The nodes and edges of that layout are set up with dot's messages off.
edit "${gv}/lib/dotgen/dotsplines.c" \
  's/^  dot_init_node_edge(auxg);$/  { const agerrlevel_t said = agseterr(AGMAX); dot_init_node_edge(auxg); agseterr(said); }/' \
  '^  { const agerrlevel_t said = agseterr(AGMAX); dot_init_node_edge(auxg); agseterr(said); }$' make_flat_adj_edges

# neato's mode=sgd (lib/neatogen/sgd.c) counts the terms it will make, one
# for each pair of a node that is not pinned and another, and asserts that it
# made as many. It makes one only for a pair with a path between them: a graph
# in more than one piece, with a pinned node, makes fewer, and the assertion
# stopped the instance. The terms made are the count.
edit "${gv}/lib/neatogen/sgd.c" \
  's/^  assert(offset == n_terms);$/  n_terms = offset;/' \
  '^  n_terms = offset;$' "sgd's count of its terms"

# sgd moves two nodes along the line between them, by a share of how far
# apart they are over that distance: for two nodes at one place that is 0 over
# 0, and both got places that are no numbers, then every edge at them. Two
# nodes at one place are moved apart along x.
edit "${gv}/lib/neatogen/sgd.c" \
  's|^      const double r = (mu \* (mag - terms\[ij\]\.d)) / (2 \* mag);$|      const double r = mag == 0 ? 0 : (mu * (mag - terms[ij].d)) / (2 * mag);|' \
  '^      const double r = mag == 0 ? 0 : (mu \* (mag - terms\[ij\]\.d)) / (2 \* mag);$' "sgd's step for a pair"
edit "${gv}/lib/neatogen/sgd.c" \
  's|^      const double r_x = r \* dx;$|      const double r_x = mag == 0 ? -mu * terms[ij].d / 2 : r * dx;|' \
  '^      const double r_x = mag == 0 ? -mu \* terms\[ij\]\.d / 2 : r \* dx;$' "sgd's step along x"

# fdp's splines=compound (lib/fdpgen/clusteredges.c) routes an edge round the
# clusters between its ends, and takes the first of them from a list that is
# empty when there is none: an assertion, for any edge of a graph with no
# cluster. No first of an empty list is asked for; the edge is routed round
# nothing.
edit "${gv}/lib/fdpgen/clusteredges.c" \
  's/LIST_FRONT(&objl)/(LIST_IS_EMPTY(\&objl) ? NULL : LIST_FRONT(\&objl))/g' \
  '(LIST_IS_EMPTY(&objl) ? NULL : LIST_FRONT(&objl))' "compoundEdges' obstacles" 3

# A crow's width and the width of its shaft are worked out over arrowsize
# (arrow_type_crow0, lib/common/arrows.c): with arrowsize=0 that is over 0,
# and a vee, which is a crow turned round, was written with points that are
# "nan". With no size there is nothing to widen.
edit "${gv}/lib/common/arrows.c" \
  's/^    if (penwidth > 4 \* arrowsize && (flag & ARR_MOD_INV))$/    if (arrowsize != 0 \&\& penwidth > 4 * arrowsize \&\& (flag \& ARR_MOD_INV))/' \
  '^    if (arrowsize != 0 && penwidth > 4 \* arrowsize && (flag & ARR_MOD_INV))$' "a crow's width"
edit "${gv}/lib/common/arrows.c" \
  's/^    if (penwidth > 1 && (flag & ARR_MOD_INV))$/    if (arrowsize != 0 \&\& penwidth > 1 \&\& (flag \& ARR_MOD_INV))/' \
  '^    if (arrowsize != 0 && penwidth > 1 && (flag & ARR_MOD_INV))$' "a crow's shaft"

# An arrowhead's size is arrowsize times a length, and its shape is worked
# out from points that far apart: for an arrowsize too small to tell two such
# points apart the shape has no width, or an angle that is none, and two
# assertions of lib/common/arrows.c stopped the instance (1e-15 with a crow,
# 1e-33 with a triangle). An arrowsize below a ten-thousandth is 0, which is
# no arrowhead: it is one too small to see.
edit "${gv}/lib/common/arrows.c" \
  's/^    const double arrowsize = late_double(e, E_arrowsz, 1\.0, 0\.0);$/    const double arrowsize = late_double(e, E_arrowsz, 1.0, 0.0) < 1e-4 ? 0 : late_double(e, E_arrowsz, 1.0, 0.0);/' \
  '^    const double arrowsize = late_double(e, E_arrowsz, 1\.0, 0\.0) < 1e-4 ? 0 : late_double(e, E_arrowsz, 1\.0, 0\.0);$' "arrowEndClip's arrowsize"
edit "${gv}/lib/common/emit.c" \
  's/^    arrowsize = late_double(e, E_arrowsz, 1\.0, 0\.0);$/    arrowsize = late_double(e, E_arrowsz, 1.0, 0.0) < 1e-4 ? 0 : late_double(e, E_arrowsz, 1.0, 0.0);/' \
  '^    arrowsize = late_double(e, E_arrowsz, 1\.0, 0\.0) < 1e-4 ? 0 : late_double(e, E_arrowsz, 1\.0, 0\.0);$' "emit_edge_graphics' arrowsize"

# neato's layout can leave a node at a place that is no number: for places
# and a length near the largest it takes, the solver's numbers pass what a
# double holds. Upstream writes "nan" for such a node and its edges, and
# with a label there the label placer (lib/label) stops on an assertion or
# in code it says is never reached. gv_postprocess (lib/common/postproc.c)
# looks at every node's place and every point of every edge before it places
# labels: with one that is no number it says so, places none, and the layout
# has failed, as a layout dot gave up has.
edit "${gv}/lib/common/postproc.c" \
  's/^void gv_postprocess(Agraph_t \*g, int allowTranslation) {$/static bool packcloser_places(Agraph_t *g) { for (node_t *n = agfstnode(g); n; n = agnxtnode(g, n)) { if (!isfinite(ND_coord(n).x) || !isfinite(ND_coord(n).y)) return false; for (edge_t *e = agfstout(g, n); e; e = agnxtout(g, e)) { if (!ED_spl(e)) continue; for (size_t i = 0; i < ED_spl(e)->size; i++) for (size_t j = 0; j < ED_spl(e)->list[i].size; j++) if (!isfinite(ED_spl(e)->list[i].list[j].x) || !isfinite(ED_spl(e)->list[i].list[j].y)) return false; } } return true; } &/' \
  '^static bool packcloser_places(Agraph_t \*g) { .* return true; } void gv_postprocess(Agraph_t \*g, int allowTranslation) {$' gv_postprocess
edit "${gv}/lib/common/postproc.c" \
  's/^  addXLabels(g);$/  if (packcloser_places(g)) addXLabels(g); else { extern int packcloser_layout_failed; if (!packcloser_layout_failed) agerrorf("a node or an edge has a place that is no number\\n"); packcloser_layout_failed = 1; }/' \
  '^  if (packcloser_places(g)) addXLabels(g); else { extern int packcloser_layout_failed; if (!packcloser_layout_failed) agerrorf("a node or an edge has a place that is no number\\n"); packcloser_layout_failed = 1; }$' "gv_postprocess' labels"

# Network simplex (lib/common/ns.c) keeps, for an edge of its tree, the sum
# of the weights of the edges that cross the cut it makes, in an int. x_cutval
# checks the sum as it adds and, when it passes an int, says "overflow when
# computing edge weight sum" and exits: under wasm the instance stops. x_val
# and treeupdate add to the same sums and check nothing. The edits make every
# one of the sums in 64 bits (packcloser_sum): past an int it reports that
# error once and the layout has failed; leave_edge then finds no edge to
# take out, so the ranking ends as the feasible one it had, and gvLayout
# returns -1. Applied to ns.c as the patch above left it.
edit "${gv}/lib/common/ns.c" \
  's/^static int x_val(edge_t \*e, node_t \*v, int dir);$/static int packcloser_sum(long long wide) { extern int packcloser_layout_failed; if (wide > INT_MAX || wide < -INT_MAX) { if (!packcloser_layout_failed) agerrorf("overflow when computing edge weight sum\\n"); packcloser_layout_failed = 1; return 0; } return (int)wide; } &/' \
  '^static int packcloser_sum(long long wide) { .* return (int)wide; } static int x_val(edge_t \*e, node_t \*v, int dir);$' "ns.c's declaration of x_val"
edit "${gv}/lib/common/ns.c" \
  's/^    if (sadd_overflow(sum, x_val(e, v, dir), &sum)) {$/    if ((sum = packcloser_sum((long long)sum + x_val(e, v, dir))), false) {/' \
  '^    if ((sum = packcloser_sum((long long)sum + x_val(e, v, dir))), false) {$' "x_cutval's sums" 2
edit "${gv}/lib/common/ns.c" \
  's/^    rv -= ED_weight(e);$/    rv = packcloser_sum((long long)rv - ED_weight(e));/' \
  '^    rv = packcloser_sum((long long)rv - ED_weight(e));$' "x_val's difference"
edit "${gv}/lib/common/ns.c" \
  's/^      ED_cutvalue(e) \([-+]\)= cutvalue;$/      ED_cutvalue(e) = packcloser_sum((long long)ED_cutvalue(e) \1 cutvalue);/' \
  '^      ED_cutvalue(e) = packcloser_sum((long long)ED_cutvalue(e) [-+] cutvalue);$' "treeupdate's sums" 2
edit "${gv}/lib/common/ns.c" \
  's/^static edge_t \*leave_edge(network_simplex_ctx_t \*ctx) {$/& extern int packcloser_layout_failed; if (packcloser_layout_failed) return NULL;/' \
  '^static edge_t \*leave_edge(network_simplex_ctx_t \*ctx) { extern int packcloser_layout_failed; if (packcloser_layout_failed) return NULL;$' leave_edge

# dot adds up the weights of edges it merges into one, parallel edges and
# the edges between two clusters, and multiplies an edge's weight by what
# its ends are, in an int, with no check but virtual_weight's, which exits.
# 2,200 edges of weight 1000000 between two nodes wrapped to a weight below
# 0, and network simplex read before its arrays. A weight that passes an int
# is the largest int.
edit "${gv}/lib/dotgen/class2.c" \
  's/^    ED_weight(rep) += ED_weight(e);$/    ED_weight(rep) = ED_weight(e) > INT_MAX - ED_weight(rep) ? INT_MAX : ED_weight(rep) + ED_weight(e);/' \
  '^    ED_weight(rep) = ED_weight(e) > INT_MAX - ED_weight(rep) ? INT_MAX : ED_weight(rep) + ED_weight(e);$' merge_chain
edit "${gv}/lib/dotgen/rank.c" \
  's/^  ED_weight(e) += weight;$/  ED_weight(e) = weight > INT_MAX - ED_weight(e) ? INT_MAX : ED_weight(e) + weight;/' \
  '^  ED_weight(e) = weight > INT_MAX - ED_weight(e) ? INT_MAX : ED_weight(e) + weight;$' "rank.c's merge"
edit "${gv}/lib/dotgen/position.c" \
  's/^      ED_weight(e) += 128;$/      ED_weight(e) = 128 > INT_MAX - ED_weight(e) ? INT_MAX : ED_weight(e) + 128;/' \
  '^      ED_weight(e) = 128 > INT_MAX - ED_weight(e) ? INT_MAX : ED_weight(e) + 128;$' "a cluster's compaction edge"
edit "${gv}/lib/dotgen/class1.c" \
  's/CL_BACK \* ED_weight(e));$/ED_weight(e) > INT_MAX \/ CL_BACK ? INT_MAX : CL_BACK * ED_weight(e));/' \
  ' = make_aux_edge(v, t0, t_len, ED_weight(e) > INT_MAX / CL_BACK ? INT_MAX : CL_BACK \* ED_weight(e));$' interclust1
edit "${gv}/lib/dotgen/mincross.c" \
  's|^  if (INT_MAX / t < ED_weight(e)) {$|  if (INT_MAX / t < ED_weight(e)) { ED_weight(e) = INT_MAX; return; } if (false) {|' \
  '^  if (INT_MAX / t < ED_weight(e)) { ED_weight(e) = INT_MAX; return; } if (false) {$' virtual_weight

# neato_layout (lib/neatogen/neatoinit.c) reads places in points for a graph
# laid out already (neato -n): it sets PSinputscale to 72, and puts it back
# when it is done. When a node has no place it returns before that, and
# every later layout of the instance read its places in points, where they
# are in inches. It is put back there too.
edit "${gv}/lib/neatogen/neatoinit.c" \
  '/as required by the -n flag/,/return;/s/^	    return;$/	    PSinputscale = save_scale; return;/' \
  '^	    PSinputscale = save_scale; return;$' "neato_layout's failed -n"

# twopi's circleLayout (lib/twopigen/circle.c) answers with the node at the
# centre, and for a graph of one node with what it was given, which is null
# when no root was named or the name is no node's: twopi_layout then took
# the name of no node, a read of address 0. The one node is the centre.
edit "${gv}/lib/twopigen/circle.c" \
  '/^    if (agnnodes(sg) == 1) {$/,/^    }$/s/^	return center;$/	return agfstnode(sg);/' \
  '^	return agfstnode(sg);$' "circleLayout's one node"

# The visibility graph (lib/pathplan/visibility.c) is an array of rows over
# one block, which Pobsclose frees by the first row. With no obstacle there
# is no row, and the block, which calloc gives even for no byte, was left:
# one a layout, for a graph with no node under neato or fdp with
# splines=polyline. No block is asked for with no row.
edit "${gv}/lib/pathplan/visibility.c" \
  's/^    COORD \*p = gv_calloc((size_t)V \* (size_t)V, sizeof(COORD));$/    COORD *p = V ? gv_calloc((size_t)V * (size_t)V, sizeof(COORD)) : NULL;/' \
  '^    COORD \*p = V ? gv_calloc((size_t)V \* (size_t)V, sizeof(COORD)) : NULL;$' allocArray

# gvLayoutJobs gives a subgraph's drawing to its root as well, so a root
# whose subgraph was laid out passed for laid out (LAYOUT_DONE): a render of
# the root then read, for the nodes and edges outside the subgraph, layout
# records they do not have, and stopped on an assertion. A root is laid out
# when gvLayoutJobs was given the root: it marks the graph it lays out,
# gvFreeLayout takes the mark off, and LAYOUT_DONE asks a root for it.
edit "${gv}/lib/gvc/gvc.h" \
  's/ \&\& !aggetrec(g, "packcloser_gave_up", 0))$/ \&\& !aggetrec(g, "packcloser_gave_up", 0) \&\& (g != agroot(g) || aggetrec(g, "packcloser_laid_out", 0)))/' \
  ' && !aggetrec(g, "packcloser_gave_up", 0) && (g != agroot(g) || aggetrec(g, "packcloser_laid_out", 0)))$' "LAYOUT_DONE's root"
edit "${gvlayout}" \
  's/^    GD_drawing(agroot(g)) = GD_drawing(g);$/& agbindrec(g, "packcloser_laid_out", sizeof(Agrec_t), false);/' \
  '^    GD_drawing(agroot(g)) = GD_drawing(g); agbindrec(g, "packcloser_laid_out", sizeof(Agrec_t), false);$' "gvLayoutJobs' drawing"
edit "${gvlayout}" \
  's/^    (void)gvc; agdelrec(g, "packcloser_gave_up");$/& agdelrec(g, "packcloser_laid_out");/' \
  '^    (void)gvc; agdelrec(g, "packcloser_gave_up"); agdelrec(g, "packcloser_laid_out");$' "gvFreeLayout's marks"

# Pobspath (lib/pathplan/cvt.c) walks the shortest path back from its end,
# node to node, until it is at its start. When no path was found the end has
# no node before it, -1: the walk read before the array, and went on for as
# long as what it read sent it, a stop or a layout that does not end (fdp's
# splines=compound and neato, for nodes whose boxes take in another's
# place). A walk that leaves the array or passes every node is no path, and
# the two ends are joined by a line.
edit "${gv}/lib/pathplan/cvt.c" \
  's/^    dad = makePath(p0, poly0, ptvis0, p1, poly1, ptvis1, config);$/& { int steps = 0; for (i = dad[config->N]; i != config->N + 1; i = dad[i]) if (i < 0 || i > config->N + 1 || ++steps > config->N + 2) { dad[config->N] = config->N + 1; break; } }/' \
  '^    dad = makePath(p0, poly0, ptvis0, p1, poly1, ptvis1, config); { int steps = 0; for (i = dad\[config->N\]; i != config->N + 1; i = dad\[i\]) if (i < 0 || i > config->N + 1 || ++steps > config->N + 2) { dad\[config->N\] = config->N + 1; break; } }$' Pobspath

# overlap=ortho and its kin (lib/neatogen/constraint.c) keep two nodes
# apart by an edge whose least length is the distance wanted, which is an
# unsigned short there, and assert it fits: a sep of a million points does
# not. The distance is the largest that fits.
edit "${gv}/lib/neatogen/constraint.c" \
  's/^		assert (delta <= 0xFFFF);$/		if (!(delta <= 0xFFFF)) delta = 0xFFFF;/' \
  '^		if (!(delta <= 0xFFFF)) delta = 0xFFFF;$' mkNConstraintG

# neato's smart start (start=self, lib/neatogen/stress.c) starts each
# dimension along one axis of a subspace that has as many axes as the graph
# has nodes, 50 at most, and gave dimension k the axis k: with dim above the
# number of nodes that is past the array, 8 bytes written for each. A
# dimension past the last axis starts along none.
edit "${gv}/lib/neatogen/stress.c" \
  's/^		directions\[k\]\[k\] = 1;$/		if (k < subspace_dim) directions[k][k] = 1;/' \
  '^		if (k < subspace_dim) directions\[k\]\[k\] = 1;$' "the smart start's axes"

# neato -n2 keeps the lines a graph's edges came with. When it moves the
# nodes, for a ratio, it drops them (freeEdgeInfo, lib/neatogen/neatoinit.c)
# and with them freed every edge's labels, which the edge still held: the
# labels were then placed, written, and freed again with the layout. What is
# dropped of a label is its place.
edit "${gv}/lib/neatogen/neatoinit.c" \
  '/^static void freeEdgeInfo/,/^}/s/^	    free_label(ED_\([a-z_]*\)(e));$/	    if (ED_\1(e)) ED_\1(e)->set = false;/' \
  '^	    if (ED_[a-z_]*(e)) ED_[a-z_]*(e)->set = false;$' "freeEdgeInfo's labels" 4

# neato's mode=hier places a node where its springs pull it, a sum over the
# strength of its springs (lib/neatogen/quad_prog_solve.c). An edge's len is
# read there as a whole number, and one below 1 is 0: no distance, a spring
# of no strength, and for a node with no other spring 0 over 0. No place
# compares with that, the block of nodes to move came out empty, and its
# last node was asked for: an assertion (upstream reads before the block
# and stops too). A node with no spring stays where it is.
edit "${gv}/lib/neatogen/quad_prog_solve.c" \
  's|^		    new_place_i / (-lap_node\[node\]) - gap\[node\];$|		    (lap_node[node] != 0 ? new_place_i / (-lap_node[node]) : cur_place) - gap[node];|' \
  '^		    (lap_node\[node\] != 0 ? new_place_i / (-lap_node\[node\]) : cur_place) - gap\[node\];$' "the place a node's springs want"

# With a positive levelsgap the distances are first scaled by the mean of
# where the nodes start over how far apart they should be
# (lib/neatogen/constrained_majorization.c): over 0 for that same len below
# 1, so the scale is no number, every distance with it, and the same
# assertion follows. A distance of 0 is left out of the mean, and a scale
# that is no number, or 0, scales nothing.
edit "${gv}/lib/neatogen/constrained_majorization.c" \
  's|^		sum2 += distance_kD(d_coords, dim, i, j) / Dij\[count\];$|		if (Dij[count] != 0) sum2 += distance_kD(d_coords, dim, i, j) / Dij[count];|' \
  '^		if (Dij\[count\] != 0) sum2 += distance_kD(d_coords, dim, i, j) / Dij\[count\];$' "the mean a levelsgap scales by"
edit "${gv}/lib/neatogen/constrained_majorization.c" \
  's|^	const float scale_ratio = (float)(sum2 / sum1);$|	float scale_ratio = (float)(sum2 / sum1); if (!(scale_ratio > 0 \&\& scale_ratio < FLT_MAX)) scale_ratio = 1;|' \
  '^	float scale_ratio = (float)(sum2 / sum1); if (!(scale_ratio > 0 && scale_ratio < FLT_MAX)) scale_ratio = 1;$' "the scale of a levelsgap"

# The same distances of 0 can leave the places mode=hier starts from, the
# ones a first plain run gives when dim is above 2, as no numbers: such a
# place starts at 0. And a wanted place that is no number, whatever made
# it, counts as the place the node has, so the block of nodes to move is
# never short of a node.
edit "${gv}/lib/neatogen/constrained_majorization.c" \
  's|^    if (levels_gap > 0) {$|    for (int i = 0; i < dim; i++) for (int j = 0; j < n; j++) if (!isfinite(d_coords[i][j])) d_coords[i][j] = 0; if (levels_gap > 0) {|' \
  '^    for (int i = 0; i < dim; i++) for (int j = 0; j < n; j++) if (!isfinite(d_coords\[i\]\[j\])) d_coords\[i\]\[j\] = 0; if (levels_gap > 0) {$' "the places mode=hier starts from"
edit "${gv}/lib/neatogen/quad_prog_solve.c" \
  's|^		    if (desired_place\[node\] == cur_place) {$|		    if (!(desired_place[node] < cur_place) \&\& !(desired_place[node] > cur_place)) {|' \
  '^		    if (!(desired_place\[node\] < cur_place) && !(desired_place\[node\] > cur_place)) {$' "the nodes that stay in a block"

# splines=ortho finds its routes by lengths summed in an int
# (lib/ortho/sgraph.c). A drawing wider and taller than an int holds, which
# overlap removal makes of a voro_margin of a million, wrapped the sums and
# stopped on the assertion of the queue they are kept in. mkMaze answers
# with no maze for a drawing whose width and height pass a thousand million
# points, as it does for a maze that is not whole: the edges are drawn
# straight. Applied to maze.c as the patch above left it.
edit "${gv}/lib/ortho/maze.c" \
  's/^  if (!chkSgraph(mp->sg)) {$/  if (!chkSgraph(mp->sg) || !(BB.UR.x - BB.LL.x + BB.UR.y - BB.LL.y < 1e9)) {/' \
  '^  if (!chkSgraph(mp->sg) || !(BB.UR.x - BB.LL.x + BB.UR.y - BB.LL.y < 1e9)) {$' "mkMaze's check"

# An arrowhead is moved back from its node by how far its outline's corner
# reaches, worked out from the corner's two points: with penwidth=0 they are
# one point, the length between them 0, and the angle 0 over 0. A crow, a
# vee and the half arrowheads then had no length that is a number: upstream
# writes "nan" for the arrowhead's points, and here the assertions after it
# stopped the instance. A corner of no length moves the arrowhead by none.
edit "${gv}/lib/common/arrows.c" \
  's/^\(	    const double delta_tip_length = \)\(-\{0,1\}\)\(hypot_P_P[12]\) \* cos(gamma);$/\1\3 == 0 ? 0 : \2\3 * cos(gamma);/' \
  '^	    const double delta_tip_length = hypot_P_P[12] == 0 ? 0 : -\{0,1\}hypot_P_P[12] \* cos(gamma);$' "an arrowhead's corner" 5

# Orthogonal routing is only tried when no two node boxes touch, and the
# boxes that test looks at are grown by the edge margin (spline_edges_,
# lib/neatogen/neatosplines.c). A negative sep or esep shrinks them instead,
# so nodes that overlap pass the test and the router, which works with the
# boxes as they are, stops on an index past its list of trapezoids. A margin
# that shrinks is taken as none for that test.
edit "${gv}/lib/neatogen/neatosplines.c" \
  's/^	    obp = makeObstacle(n, pmargin, edgetype == EDGETYPE_ORTHO);$/	    expand_t packcloser_none = {.doAdd = true}; obp = makeObstacle(n, edgetype == EDGETYPE_ORTHO \&\& (pmargin->x < (pmargin->doAdd ? 0 : 1) || pmargin->y < (pmargin->doAdd ? 0 : 1)) ? \&packcloser_none : pmargin, edgetype == EDGETYPE_ORTHO);/' \
  '^	    expand_t packcloser_none = {.doAdd = true}; obp = makeObstacle(n, edgetype == EDGETYPE_ORTHO && (pmargin->x < (pmargin->doAdd ? 0 : 1) || pmargin->y < (pmargin->doAdd ? 0 : 1)) ? &packcloser_none : pmargin, edgetype == EDGETYPE_ORTHO);$' "the boxes tested before orthogonal routing"

# pack (lib/pack/pack.c) marks the cells of a grid that each component
# covers: the boxes of its nodes and clusters, or its own box with
# packmode=graph, and the line of each edge, one cell at a time. neato and
# fdp can leave a component 1e18 points wide and more, for places and a
# length near the largest they take: the grid's step is then as large as an
# int gets, a line or a box is still thousands of millions of cells, and
# marking them takes memory until none is left, which exits; past 2^53 a
# cell's number may no longer move when 1 is added (every other one until
# 2^54, none after), and the loop over a box does not end. Before a box or a line is marked, its cells are added to
# the cells the packing holds already, each counted once however often it
# is marked: past 2^26, or with a cell numbered past 9e15, the component is
# too large to pack: an error, that box or line is not marked, and the
# layout has failed. Sizes that are no number, which stopped on the assertion in
# computeStep, end the same way.
edit "${gv}/lib/pack/pack.c" \
  's/^static int computeStep(size_t ng, const boxf \*bbs, unsigned int margin) {$/static double packcloser_cells; static int packcloser_room(PointSet *ps, double x0, double x1, double y0, double y1) { extern int packcloser_layout_failed; const double w = x1 - x0 + 1, h = y1 - y0 + 1; if (w <= 0 || h <= 0) return 1; if (packcloser_cells + sizeOf(ps) + w * h <= 67108864.0 \&\& fabs(x0) < 9e15 \&\& fabs(x1) < 9e15 \&\& fabs(y0) < 9e15 \&\& fabs(y1) < 9e15) return 1; if (!packcloser_layout_failed) agerrorf("a component is too large to pack\\n"); packcloser_layout_failed = 1; return 0; } static int computeStep(size_t ng, const boxf *bbs, unsigned int margin) {/' \
  '^static double packcloser_cells; static int packcloser_room(PointSet \*ps, double x0, double x1, double y0, double y1) { extern int packcloser_layout_failed; const double w = x1 - x0 + 1, h = y1 - y0 + 1; if (w <= 0 || h <= 0) return 1; if (packcloser_cells + sizeOf(ps) + w \* h <= 67108864.0 && fabs(x0) < 9e15 && fabs(x1) < 9e15 && fabs(y0) < 9e15 && fabs(y1) < 9e15) return 1; if (!packcloser_layout_failed) agerrorf("a component is too large to pack\\n"); packcloser_layout_failed = 1; return 0; } static int computeStep(size_t ng, const boxf \*bbs, unsigned int margin) {$' "the count of cells"
edit "${gv}/lib/pack/pack.c" \
  's/^  a = C \* (double)ng - 1;$/  packcloser_cells = 0; a = C * (double)ng - 1;/' \
  '^  packcloser_cells = 0; a = C \* (double)ng - 1;$' "a new count for each packing"
edit "${gv}/lib/pack/pack.c" \
  's/^  assert(d >= 0);$/  if (!(d >= 0)) { extern int packcloser_layout_failed; agerrorf("a component is too large to pack\\n"); packcloser_layout_failed = 1; return 0; }/' \
  '^  if (!(d >= 0)) { extern int packcloser_layout_failed; agerrorf("a component is too large to pack\\n"); packcloser_layout_failed = 1; return 0; }$' "computeStep's assertion"
edit "${gv}/lib/pack/pack.c" \
  's/^  info->nc = sizeOf(ps);$/  info->nc = sizeOf(ps); packcloser_cells += info->nc;/' \
  '^  info->nc = sizeOf(ps); packcloser_cells += info->nc;$' "the cells a component holds" 2
edit "${gv}/lib/pack/pack.c" \
  's/^  dx = x2 - x1;$/  if (!packcloser_room(ps, 0, fmax(fabs((double)x2 - x1), fabs((double)y2 - y1)), 0, 0)) return; dx = x2 - x1;/' \
  '^  if (!packcloser_room(ps, 0, fmax(fabs((double)x2 - x1), fabs((double)y2 - y1)), 0, 0)) return; dx = x2 - x1;$' "fillLine"
edit "${gv}/lib/pack/pack.c" \
  's/^  for (x = LL.x; x <= UR.x; x++)$/  if (!packcloser_room(ps, LL.x, UR.x, LL.y, UR.y)) {} else for (x = LL.x; x <= UR.x; x++)/' \
  '^  if (!packcloser_room(ps, LL.x, UR.x, LL.y, UR.y)) {} else for (x = LL.x; x <= UR.x; x++)$' "genBox"
edit "${gv}/lib/pack/pack.c" \
  's/^        for (double x = bb.LL.x; x <= bb.UR.x; x++)$/        if (!packcloser_room(ps, bb.LL.x, bb.UR.x, bb.LL.y, bb.UR.y)) {} else for (double x = bb.LL.x; x <= bb.UR.x; x++)/' \
  '^        if (!packcloser_room(ps, bb.LL.x, bb.UR.x, bb.LL.y, bb.UR.y)) {} else for (double x = bb.LL.x; x <= bb.UR.x; x++)$' "a cluster's box"
edit "${gv}/lib/pack/pack.c" \
  's/^        for (double x = LL.x; x <= UR.x; x++)$/        if (!packcloser_room(ps, LL.x, UR.x, LL.y, UR.y)) {} else for (double x = LL.x; x <= UR.x; x++)/' \
  '^        if (!packcloser_room(ps, LL.x, UR.x, LL.y, UR.y)) {} else for (double x = LL.x; x <= UR.x; x++)$' "a node's box, with clusters"
edit "${gv}/lib/pack/pack.c" \
  's/^      for (double x = LL.x; x <= UR.x; x++)$/      if (!packcloser_room(ps, LL.x, UR.x, LL.y, UR.y)) {} else for (double x = LL.x; x <= UR.x; x++)/' \
  '^      if (!packcloser_room(ps, LL.x, UR.x, LL.y, UR.y)) {} else for (double x = LL.x; x <= UR.x; x++)$' "a node's box"

# The label placer slides a label along the sides of what it labels, a
# step at a time (xladjust, lib/label/xlabels.c). The step is a share of the
# two sizes: at a place past 1e16 points, where neato's overlap removal can
# leave a node, adding it no longer changes the place, and the loop does not
# end. The step is at least the least that moves the farthest place the
# slide visits, so a step that moved the label before is the step it was.
edit "${gv}/lib/label/xlabels.c" \
  's|^  double yincr = (2 \* lp->sz.y + objp->sz.y) / XLYDENOM;$|& { const double fx = fmax(fabs(objp->pos.x - lp->sz.x), fabs(objp->pos.x + objp->sz.x)), fy = fmax(fabs(objp->pos.y - lp->sz.y), fabs(objp->pos.y + objp->sz.y)); xincr = fmax(xincr, nextafter(fx, INFINITY) - fx); yincr = fmax(yincr, nextafter(fy, INFINITY) - fy); if (!(xincr > 0)) xincr = 1; if (!(yincr > 0)) yincr = 1; }|' \
  '^  double yincr = (2 \* lp->sz.y + objp->sz.y) / XLYDENOM; { const double fx = fmax(fabs(objp->pos.x - lp->sz.x), fabs(objp->pos.x + objp->sz.x)), fy = fmax(fabs(objp->pos.y - lp->sz.y), fabs(objp->pos.y + objp->sz.y)); xincr = fmax(xincr, nextafter(fx, INFINITY) - fx); yincr = fmax(yincr, nextafter(fy, INFINITY) - fy); if (!(xincr > 0)) xincr = 1; if (!(yincr > 0)) yincr = 1; }$' "xladjust's steps"

# Orthogonal routing is only tried when no two node boxes touch
# (spline_edges_, lib/neatogen/neatosplines.c), and the test for that,
# Plegal_arrangement, looks at boxes scaled by the edge margin: a sep or an
# esep with no plus sign makes points of them, and nodes that overlap pass.
# With the default margin too, the test reads a node's shape while the
# router gives it a cell at least 2 points a side, its label included. The
# router, which cuts the plane into trapezoids around those cells, then
# stops on an index past its list, or does not end (upstream, asserts off,
# prints that the construction failed and draws straight edges, or reads
# outside its maze). For ortho the cells the router will use (mkMaze,
# lib/ortho/maze.c) are also tested for one overlapping another, and such an arrangement falls back to straight edges with the
# warning that boxes touch.
edit "${gv}/lib/neatogen/neatosplines.c" \
  's/^static int spline_edges_(graph_t \*g, expand_t \*pmargin, int edgetype) {$/static int packcloser_cmp_box(const void *a, const void *b) { const double *p = a, *q = b; return (p[0] > q[0]) - (p[0] < q[0]); } static bool packcloser_boxes_apart(graph_t *g) { const int n = agnnodes(g); double (*bb)[4] = gv_calloc((size_t)(n > 0 ? n : 1), sizeof(double[4])); int i = 0; for (node_t *v = agfstnode(g); v \&\& i < n; v = agnxtnode(g, v), i++) { const double w2 = fmax(1, ND_xsize(v) \/ 2.0), h2 = fmax(1, ND_ysize(v) \/ 2.0); bb[i][0] = ND_coord(v).x - w2; bb[i][1] = ND_coord(v).y - h2; bb[i][2] = ND_coord(v).x + w2; bb[i][3] = ND_coord(v).y + h2; if (!isfinite(bb[i][0]) || !isfinite(bb[i][1]) || !isfinite(bb[i][2]) || !isfinite(bb[i][3])) { free(bb); return false; } } qsort(bb, (size_t)(n > 0 ? n : 0), sizeof(double[4]), packcloser_cmp_box); bool apart = true; for (i = 0; apart \&\& i < n; i++) for (int j = i + 1; apart \&\& j < n \&\& bb[j][0] < bb[i][2]; j++) if (bb[j][1] < bb[i][3] \&\& bb[i][1] < bb[j][3]) apart = false; free(bb); return apart; } static int spline_edges_(graph_t *g, expand_t *pmargin, int edgetype) {/' \
  '^static int packcloser_cmp_box(const void \*a, const void \*b) { const double \*p = a, \*q = b; return (p\[0\] > q\[0\]) - (p\[0\] < q\[0\]); } static bool packcloser_boxes_apart(graph_t \*g) { const int n = agnnodes(g); double (\*bb)\[4\] = gv_calloc((size_t)(n > 0 ? n : 1), sizeof(double\[4\])); int i = 0; for (node_t \*v = agfstnode(g); v && i < n; v = agnxtnode(g, v), i++) { const double w2 = fmax(1, ND_xsize(v) / 2.0), h2 = fmax(1, ND_ysize(v) / 2.0); bb\[i\]\[0\] = ND_coord(v).x - w2; bb\[i\]\[1\] = ND_coord(v).y - h2; bb\[i\]\[2\] = ND_coord(v).x + w2; bb\[i\]\[3\] = ND_coord(v).y + h2; if (!isfinite(bb\[i\]\[0\]) || !isfinite(bb\[i\]\[1\]) || !isfinite(bb\[i\]\[2\]) || !isfinite(bb\[i\]\[3\])) { free(bb); return false; } } qsort(bb, (size_t)(n > 0 ? n : 0), sizeof(double\[4\]), packcloser_cmp_box); bool apart = true; for (i = 0; apart && i < n; i++) for (int j = i + 1; apart && j < n && bb\[j\]\[0\] < bb\[i\]\[2\]; j++) if (bb\[j\]\[1\] < bb\[i\]\[3\] && bb\[i\]\[1\] < bb\[j\]\[3\]) apart = false; free(bb); return apart; } static int spline_edges_(graph_t \*g, expand_t \*pmargin, int edgetype) {$' "the test for boxes that overlap"
edit "${gv}/lib/neatogen/neatosplines.c" \
  's/^	if ((legal = Plegal_arrangement(obs, npoly))) {$/	if ((legal = Plegal_arrangement(obs, npoly) \&\& (edgetype != EDGETYPE_ORTHO || packcloser_boxes_apart(g)))) {/' \
  '^	if ((legal = Plegal_arrangement(obs, npoly) && (edgetype != EDGETYPE_ORTHO || packcloser_boxes_apart(g)))) {$' "the arrangement ortho is tried on"

# neato reads drand48 before it seeds it (checkStart, lib/neatogen/
# neatoinit.c): for the coordinates a place lacks under a dim above 2
# (user_pos), and for the ones start=regular leaves to chance under such a
# dim (initRegular). The first layout of an instance reads the state a
# fresh instance has, every later one the state the last layout left, and
# one such graph laid out twice gives two drawings. gvLayoutJobs, which
# already restarts rand, puts drand48's state back to the one a fresh
# instance of this C library has, all zeroes, so no layout reads the state
# the last one left.
edit "${gvlayout}" \
  's/^    int rc; gvusershape_layout_begins(); emit_once_reset(); user_shapes_layout_begins(); srand(1);$/& { unsigned short packcloser_fresh[3] = {0, 0, 0}; seed48(packcloser_fresh); }/' \
  '^    int rc; gvusershape_layout_begins(); emit_once_reset(); user_shapes_layout_begins(); srand(1); { unsigned short packcloser_fresh\[3\] = {0, 0, 0}; seed48(packcloser_fresh); }$' "gvLayoutJobs' drand48 state"

# The test that keeps the orthogonal router off cells that overlap reads a
# cell at a place so far that its height, or its width, is less than a
# double can part there: top equals bottom, no cell overlaps another by a
# strict test, and the router stops on an index past its list (upstream
# stops on the same assertion). A cell with no width or no height is taken
# as an overlap, and the edges are drawn straight with the usual warning.
edit "${gv}/lib/neatogen/neatosplines.c" \
  's/if (!isfinite(bb\[i\]\[0\]) || !isfinite(bb\[i\]\[1\]) || !isfinite(bb\[i\]\[2\]) || !isfinite(bb\[i\]\[3\])) { free(bb); return false; }/if (!isfinite(bb[i][0]) || !isfinite(bb[i][1]) || !isfinite(bb[i][2]) || !isfinite(bb[i][3]) || !(bb[i][0] < bb[i][2]) || !(bb[i][1] < bb[i][3])) { free(bb); return false; }/' \
  '!isfinite(bb\[i\]\[3\]) || !(bb\[i\]\[0\] < bb\[i\]\[2\]) || !(bb\[i\]\[1\] < bb\[i\]\[3\])) { free(bb); return false; }' "a router cell with no width or height"

# ratio=fill, expand or a number scales the drawing by the size asked over
# the size it has (_neato_set_aspect, lib/neatogen/neatosplines.c). A graph
# with no node has no size: the division gives infinity, 0 times it is no
# number, and the bounding box is written as "nan,nan,nan,nan" (upstream
# writes the same). A drawing with no width or no height is left as it is.
edit "${gv}/lib/neatogen/neatosplines.c" \
  's/^	if (GD_drawing(g)->ratio_kind == R_FILL) {$/	if (!(GD_bb(g).UR.x > 0) || !(GD_bb(g).UR.y > 0)) return translated; if (GD_drawing(g)->ratio_kind == R_FILL) {/' \
  '^	if (!(GD_bb(g).UR.x > 0) || !(GD_bb(g).UR.y > 0)) return translated; if (GD_drawing(g)->ratio_kind == R_FILL) {$' "the ratio of a drawing with no size"

# packmode=array_c<n> or array_r<n> asks for n rows or columns, and
# arrayRects (lib/pack/pack.c) allocates a width or a height for each: a
# count near a thousand million is more than a 32-bit instance has, and the
# allocator exits it (upstream, with 64-bit addresses, allocates the lot and
# draws). Rows and columns past the number of components stay empty and
# take no room, so the count is held to that number: the drawing is the one
# upstream gives.
edit "${gv}/lib/pack/pack.c" \
  's/^  sz = pinfo->sz;$/& if (ng > 0 \&\& sz > 0 \&\& (size_t)sz > ng) sz = (int)ng;/' \
  '^  sz = pinfo->sz; if (ng > 0 && sz > 0 && (size_t)sz > ng) sz = (int)ng;$' "arrayRects' count of rows or columns"

# The orthogonal router visits its trapezoids with a function that calls
# itself once a trapezoid (traverse_polygon, lib/ortho/partition.c): a column
# of a thousand boxes is thousands of calls deep, more than the call stack a
# wasm runtime gives by default, and the instance stops. Nothing follows a
# call in that function but more calls, so the calls are kept in a list
# instead: each one is noted where it was made, and a loop takes them in the
# order the recursion ran them, last made of a visit first run of its
# siblings reversed back. The trapezoids are visited in the same order and
# the drawing is the same.
edit "${gv}/lib/ortho/partition.c" \
  's/^static void traverse_polygon(vertexchain_t \*vert, bitarray_t \*visited,$/typedef struct { size_t m, t, from; int dir; } packcloser_call; static packcloser_call *packcloser_calls; static size_t packcloser_ncalls, packcloser_room; static void packcloser_push(size_t m, size_t t, size_t from, int flip, int dir, monchain_t *chain) { (void)flip; (void)chain; if (packcloser_ncalls == packcloser_room) { const size_t room = packcloser_room ? 2 * packcloser_room : 64; packcloser_calls = gv_recalloc(packcloser_calls, packcloser_room, room, sizeof(packcloser_call)); packcloser_room = room; } packcloser_calls[packcloser_ncalls++] = (packcloser_call){m, t, from, dir}; } static void packcloser_visit(vertexchain_t *, bitarray_t *, boxes_t *, segment_t *, traps_t *, size_t, size_t, size_t, int, int, monchain_t *); static void traverse_polygon(vertexchain_t *vert, bitarray_t *visited, boxes_t *decomp, segment_t *seg, traps_t *tr, size_t mcur, size_t trnum, size_t from, int flip, int dir, monchain_t *chain) { packcloser_ncalls = 0; packcloser_push(mcur, trnum, from, flip, dir, chain); while (packcloser_ncalls > 0) { const packcloser_call c = packcloser_calls[--packcloser_ncalls]; const size_t made = packcloser_ncalls; packcloser_visit(vert, visited, decomp, seg, tr, c.m, c.t, c.from, flip, c.dir, chain); for (size_t i = made, j = packcloser_ncalls; i + 1 < j; i++, j--) { const packcloser_call swap = packcloser_calls[i]; packcloser_calls[i] = packcloser_calls[j - 1]; packcloser_calls[j - 1] = swap; } } free(packcloser_calls); packcloser_calls = NULL; packcloser_room = 0; } static void packcloser_visit(vertexchain_t *vert, bitarray_t *visited,/' \
  '^typedef struct { size_t m, t, from; int dir; } packcloser_call; .* static void packcloser_visit(vertexchain_t \*vert, bitarray_t \*visited,$' "traverse_polygon"
edit "${gv}/lib/ortho/partition.c" \
  's/traverse_polygon(vert, visited, decomp, seg, tr, /packcloser_push(/' \
  '^ *packcloser_push(m[a-z]*, t->[du][01], trnum,' "traverse_polygon's calls to itself" 76

# fdp with splines=compound finds the edges that join the same two nodes
# (splineEdges, lib/neatogen/neatosplines.c) and chains them from a leader;
# when compound routing falls back, the same search runs again for straight
# edges, and the leader still holds the end of the first chain: the second
# chain closes on itself, and makeStraightEdge, which walks it to count,
# does not end (upstream hangs the same). A leader starts each search with
# no chain.
edit "${gv}/lib/neatogen/neatosplines.c" \
  's/^    ED_count(newp->e) = 1;$/& ED_to_virt(newp->e) = NULL;/' \
  '^    ED_count(newp->e) = 1; ED_to_virt(newp->e) = NULL;$' "the leader of a set of equivalent edges"

# neato's mode=KK with model=circuit or model=mds fills a table of nG by nG
# distances, and finds a node's row by AGSEQ, its number in the root graph,
# which starts at 1 (circuit_model, lib/neatogen/circuit.c; mds_model,
# lib/neatogen/neatoinit.c): every length lands a row and a column off, and
# the last node's is read and written past the end of the table, further
# still for one component of several (upstream stops on it; where it does
# not, mds draws from the wrong lengths, and circuit, its first row never
# filled, fails its solve and draws by shortest paths). The table is indexed
# everywhere else by ND_id, the node's number in the graph being laid out,
# from 0, and these two now use it. circuit_model told a graph that is not
# connected by that failed solve alone; with the rows right the solve of
# such a graph mostly ends on a pivot near 1e-17 and fills the table with
# no numbers, so it now asks whether the graph is connected first, and
# answers as before for one that is not: shortest paths.
edit "${gv}/lib/neatogen/circuit.c" \
  's/= AGSEQ(agtail(e));$/= ND_id(agtail(e));/; s/= AGSEQ(aghead(e));$/= ND_id(aghead(e));/' \
  '^	    const long [ij] = ND_id(ag[a-z]*(e));$' "circuit_model's rows" 2
edit "${gv}/lib/neatogen/circuit.c" \
  's/^    double \*\*const Gm = new_array(nG, nG, 0.0);$/    int isConnected(Agraph_t *); if (!isConnected(g)) return 0; &/' \
  '^    int isConnected(Agraph_t \*); if (!isConnected(g)) return 0;     double \*\*const Gm = new_array(nG, nG, 0.0);$' "circuit_model on a graph that is not connected"
edit "${gv}/lib/neatogen/neatoinit.c" \
  's/^	    i = AGSEQ(agtail(e));$/	    i = ND_id(agtail(e));/; s/^	    j = AGSEQ(aghead(e));$/	    j = ND_id(aghead(e));/' \
  '^	    [ij] = ND_id(ag[a-z]*(e));$' "mds_model's rows" 2

# fdp packs the components of a graph with putGraphs, which answers no
# places for packmode=aspect. finalCC
# (lib/fdpgen/layout.c) then reads a place for each component through that
# null pointer to work out the bounding box, though it tests the pointer
# before it moves the nodes: upstream stops there on a read of address 0,
# and a wasm instance reads whatever its memory holds at 0 and draws with
# it. With no places the box is worked out as the nodes are moved, each
# component where it is.
edit "${gv}/lib/fdpgen/layout.c" \
  's/^\( *\)pt = \*pp++;$/\1pt = pp ? *pp++ : (pointf){0};/' \
  '^ *pt = pp ? \*pp++ : (pointf){0};$' "finalCC's places" 2

# osage places what a graph holds with putRects, which answers no places
# for packmode=aspect, and reads one for each through that null pointer
# (layout, lib/osage/osageinit.c): upstream stops there on a read of address
# 0, a wasm instance reads whatever its memory holds at 0. With no places
# each stays where it is.
edit "${gv}/lib/osage/osageinit.c" \
  's/^	const pointf p = pts\[i\];$/	const pointf p = pts ? pts[i] : (pointf){0};/' \
  '^	const pointf p = pts ? pts\[i\] : (pointf){0};$' "osage's places"

# neato's mode=KK makes its tables with new_array (lib/neatogen/stuff.c),
# a list of rows over one block, and free_array frees the first row, which
# is that block, then the list. For a graph with no node the list has no
# row: none is set, and free_array frees whatever lies past the end of the
# empty list, 0 in a fresh instance and anything in a used one. The list
# always has room for a first row, and it is set to the block.
edit "${gv}/lib/neatogen/stuff.c" \
  's/^    double \*\*rv = gv_calloc(m, sizeof(double\*));$/    double **rv = gv_calloc(m > 0 ? (size_t)m : 1, sizeof(double*));/' \
  '^    double \*\*rv = gv_calloc(m > 0 ? (size_t)m : 1, sizeof(double\*));$' "new_array's list of rows"
edit "${gv}/lib/neatogen/stuff.c" \
  's/^    double \*mem = gv_calloc(m \* n, sizeof(double));$/& rv[0] = mem;/' \
  '^    double \*mem = gv_calloc(m \* n, sizeof(double)); rv\[0\] = mem;$' "new_array's block"

# neato with mode=KK or mode=sgd keeps its node list and, for KK, four
# tables on the graph it lays out. With packing on (pack or packmode given,
# and for every mode but KK with neither) and one component or no node, that
# graph is the root itself (neato_layout, lib/neatogen/neatoinit.c), but the
# clean-up there frees the tables of the component subgraphs only, and
# neato_cleanup_graph frees the root's only when packing is off: 14 blocks
# for two nodes stay behind each layout (upstream leaks the same). The
# root's are freed with the components' when the root was the one laid out.
edit "${gv}/lib/neatogen/neatoinit.c" \
  's|^	    /\* cleanup and remove component subgraphs \*/$|& if (n_cc <= 1) { free_scan_graph(g); GD_neato_nlist(g) = NULL; GD_dist(g) = NULL; GD_spring(g) = NULL; GD_sum_t(g) = NULL; }|' \
  '^	    /\* cleanup and remove component subgraphs \*/ if (n_cc <= 1) { free_scan_graph(g); GD_neato_nlist(g) = NULL; GD_dist(g) = NULL; GD_spring(g) = NULL; GD_sum_t(g) = NULL; }$' "neato_layout's clean-up"

# neato's mode=sgd (lib/neatogen/sgd.c) takes its first step sizes from the
# weight of its first term before it looks at how many terms it made. A
# graph, or a component of one laid out apart, of two nodes or more with
# every node pinned makes none: the list is an allocation of no size, and the
# read is past its end (upstream reads the same). With no term there is no
# step to size.
edit "${gv}/lib/neatogen/sgd.c" \
  's/^  float w_min = terms\[0\]\.w, w_max = terms\[0\]\.w;$/  float w_min = n_terms > 0 ? terms[0].w : 1, w_max = w_min;/' \
  '^  float w_min = n_terms > 0 ? terms\[0\]\.w : 1, w_max = w_min;$' "sgd's first term"

# neato_cleanup_graph (lib/neatogen/neatoinit.c) frees the node list and the
# tables a layout kept on the root only when Pack, a variable of the file,
# says packing is off; Pack holds what the last layout set, not what this
# graph was laid out with, and 0, which reads as packing on, before any
# layout set it. A graph laid out with packing off and freed after another
# was laid out with packing on kept them (568 bytes for three nodes under
# mode=KK), and so did every nop layout that no layout with packing off came
# before; upstream leaks the same. They are freed whatever the last layout
# was: a root that keeps none holds null pointers.
edit "${gv}/lib/neatogen/neatoinit.c" \
  '/^static void neato_cleanup_graph/,/^}/s,^    if (Nop || Pack < 0) {$,    { /* whatever the last layout set */,' \
  '^    { /\* whatever the last layout set \*/$' "neato_cleanup_graph's test"

# neato's majorization can leave nodes at places that are no numbers (two
# nodes pinned at one place, far from the rest), and what removes overlaps
# runs next (removeOverlapWith, lib/neatogen/adjust.c): the Voronoi
# adjustment, which is what overlap=prism and overlap=false come to in this
# build, never ends on such places. Upstream's own build ends, then stops in
# the label code. The layout fails with the error for such a place before
# any adjustment looks at it: overlap=ortho and its kin, which moved every
# node of such a layout to a place that is a number and drew it, are refused
# with the rest.
edit "${gv}/lib/neatogen/adjust.c" \
  's/^    int nret = normalize (G);$/    for (node_t *packcloser_n = agfstnode(G); packcloser_n; packcloser_n = agnxtnode(G, packcloser_n)) { if (!isfinite(ND_pos(packcloser_n)[0]) || !isfinite(ND_pos(packcloser_n)[1])) { extern int packcloser_layout_failed; if (!packcloser_layout_failed) agerrorf("a node or an edge has a place that is no number\\n"); packcloser_layout_failed = 1; return 0; } }&/' \
  '^    for (node_t \*packcloser_n = agfstnode(G); .* packcloser_layout_failed = 1; return 0; } }    int nret = normalize (G);$' "removeOverlapWith's start"

# The orthogonal router builds its maze of one cell for each rectangle its
# partition makes (mkMaze and mkMazeGraph, lib/ortho/maze.c), and a staircase
# of N boxes makes 2N*N + 5N + 1: 8 million for 2,000 boxes. The cells fit;
# the search graph over them has 16 million nodes, and the array of its edges
# alone takes 1.15 GB. A 64-bit build has the room and draws the graph; a
# 32-bit instance has not, and gv_calloc exits it. The cells are
# asked of calloc, and the arrays of the search graph are tried with malloc
# before they are made, at the sizes they are made at (through volatile
# pointers: the compiler otherwise takes a malloc that is only freed for one
# that succeeds). The partition (lib/ortho/partition.c) stops listing
# rectangles at a count no maze is made for, before the list itself takes the
# memory: 5,000 boxes make 50 million. Where one cannot be had no maze is
# made, and the edges are drawn as they are for any graph with no maze: as
# straight lines under neato, and under dot the layout fails with its error.
# What can be had depends on what the instance allocated before: a graph
# near the limit can be routed in a fresh instance and not in a used one.
edit "${gv}/lib/ortho/maze.c" \
  's/^  mp->cells = gv_calloc(LIST_SIZE(&rects), sizeof(cell));$/  mp->cells = LIST_SIZE(\&rects) < SIZE_MAX \/ (4 * (sizeof(snode) + sizeof(snodeitem))) ? calloc(LIST_SIZE(\&rects), sizeof(cell)) : NULL; if (!mp->cells) { LIST_FREE(\&rects); freeMaze(mp); return NULL; }/' \
  '^  mp->cells = LIST_SIZE(&rects) < SIZE_MAX / (4 \* (sizeof(snode) + sizeof(snodeitem))) ? calloc(LIST_SIZE(&rects), sizeof(cell)) : NULL; if (!mp->cells) { LIST_FREE(&rects); freeMaze(mp); return NULL; }$' "mkMaze's cells"
edit "${gv}/lib/ortho/maze.c" \
  's/^  mp->sg = mkMazeGraph(mp, BB);$/  { void *volatile packcloser_t[3] = {0}; const bool packcloser_fits = (packcloser_t[0] = malloc((4 * mp->ncells + 2) * sizeof(snode))) \&\& (packcloser_t[1] = malloc(4 * mp->ncells * sizeof(snodeitem))) \&\& (packcloser_t[2] = malloc(4 * mp->ncells * sizeof(snode *))); for (int i = 0; i < 3; i++) free(packcloser_t[i]); if (!packcloser_fits) { freeMaze(mp); return NULL; } }&/' \
  '^  { void \*volatile packcloser_t\[3\] = {0}; .* if (!packcloser_fits) { freeMaze(mp); return NULL; } }  mp->sg = mkMazeGraph(mp, BB);$' "mkMaze's search graph"
edit "${gv}/lib/ortho/maze.c" \
  's/^  initSEdges(g, maxdeg);$/  { void *volatile packcloser_a = NULL, *volatile packcloser_e = NULL; const bool packcloser_fits = g->nnodes < SIZE_MAX \/ (4 * sizeof(sedge)) \&\& maxdeg < SIZE_MAX \/ (8 * sizeof(sedge)) \&\& (packcloser_a = malloc((6 * g->nnodes + 2 * maxdeg) * sizeof(int))) \&\& (packcloser_e = malloc((3 * g->nnodes + maxdeg) * sizeof(sedge))); free(packcloser_a); free(packcloser_e); if (!packcloser_fits) { dtclose(vdict); dtclose(hdict); free(ditems); return g; } }&/' \
  '^  { void \*volatile packcloser_a = NULL, \*volatile packcloser_e = NULL; .* if (!packcloser_fits) { dtclose(vdict); dtclose(hdict); free(ditems); return g; } }  initSEdges(g, maxdeg);$' "mkMazeGraph's edges"
edit "${gv}/lib/ortho/maze.c" \
  's/^  if (!chkSgraph(mp->sg) || /  if (!mp->sg->edges || !chkSgraph(mp->sg) || /' \
  '^  if (!mp->sg->edges || !chkSgraph(mp->sg) || ' "mkMaze's test of its graph"
edit "${gv}/lib/ortho/partition.c" \
  's/^        LIST_APPEND(&rs, newbox);$/        { if (LIST_SIZE(\&rs) >= SIZE_MAX \/ 256) { LIST_FREE(\&rs); i = LIST_SIZE(\&vert_decomp) - 1; break; } LIST_APPEND(\&rs, newbox); }/' \
  '^        { if (LIST_SIZE(&rs) >= SIZE_MAX / 256) { LIST_FREE(&rs); i = LIST_SIZE(&vert_decomp) - 1; break; } LIST_APPEND(&rs, newbox); }$' "partition's rectangles"

# With concentrate, dot draws one edge for an edge and the unlabelled edge
# that runs the other way, and takes the arrowhead of that other edge for it
# (arrow_flags, lib/common/arrows.c). It looks the other edge up with
# agfindedge, which answers any one of the edges between the two nodes: which
# one depends on the shape of a tree ordered by the nodes' identifiers, and
# those are the addresses of their names. With several edges back, one graph
# got one drawing or another by what the instance had allocated before (upstream
# the same). The edge taken is the last, in the order the graph was written,
# that concentrate left undrawn, or the first of all when there is none; an
# edge with no layout record, one outside the subgraph being laid out, is
# passed over. A graph laid out alone can get another arrowhead than before:
# `digraph { concentrate=true; a -> b; b -> a [dir=none]; b -> a [label=x]; }` had one
# at both ends and has one at b.
edit "${gv}/lib/common/arrows.c" \
  's/^	f = agfindedge(agraphof(aghead(e)), aghead(e), agtail(e));$/	f = NULL; for (edge_t *packcloser_f = agfstout(agraphof(aghead(e)), aghead(e)); packcloser_f; packcloser_f = agnxtout(agraphof(aghead(e)), packcloser_f)) { if (aghead(packcloser_f) != agtail(e) || packcloser_f == e || !aggetrec(packcloser_f, "Agedgeinfo_t", 0)) continue; if (!f || ED_edge_type(packcloser_f) == IGNORED) f = packcloser_f; } if (!f) return;/' \
  '^	f = NULL; for (edge_t \*packcloser_f = agfstout(agraphof(aghead(e)), aghead(e)); .* if (!f) return;$' "arrow_flags' other edge"

# For an edge into or out of a cluster, dot's ranking makes a node of its own
# and two edges from it, one to each end (interclust1, lib/dotgen/class1.c).
# An edge that enters the node of a rank=min or rank=source set is turned
# round (minmax_edges, lib/dotgen/rank.c): reverse_edge takes it off its
# nodes' lists and puts an edge the other way that names it. The ranking's
# clean-up (cleanup1) frees the edges on the lists, so the one taken off was
# lost with its record, 280 bytes each layout (upstream the same). The
# clean-up frees as well what an edge on a list names that is no edge of the
# graph.
edit "${gv}/lib/dotgen/rank.c" \
  's/^      renewlist(&ND_out(n), &to_free);$/      for (size_t i = 0; i < ND_out(n).size; i++) for (edge_t *o = ED_to_orig(ND_out(n).list[i]); o \&\& AGDATA(o)->name == NULL; o = ED_to_orig(o)) LIST_APPEND(\&to_free, o); renewlist(\&ND_out(n), \&to_free);/' \
  'LIST_APPEND(&to_free, o); renewlist(&ND_out(n), &to_free);$' "cleanup1's edges turned round"

# neato's mode=hier takes the distances between nodes from two walks of the
# graph that add each edge's len as a whole number: bfs (lib/neatogen/bfs.c)
# for the distances its springs want (compute_apsp_packed, which "assumes
# integral weights > 0") and ngdijkstra (lib/neatogen/dijkstra.c) for the
# places it starts from (IMDS_given_dim). A len below 1 added 0, two nodes
# at no distance. Upstream stops on most such graphs, on a division by that
# 0; the library, which no longer stops, drew the two ends at one place and,
# with a levelsgap, small graphs hundreds of inches wide: 724 inches for
# `digraph { mode=hier; levelsgap=0.5; a -> b [len=3]; a -> c [len=0.5]; }`.
# In those two walks of mode=hier a len below 1 counts as 1, the shortest
# distance a whole number holds. Every other use of the two walks reads a
# len as before: neato's other modes start from them too, and would draw
# other graphs differently.
edit "${gv}/lib/neatogen/bfs.h" \
  's/^PRIVATE void bfs(int vertex, vtx_data \*graph, int n, DistType \*dist);$/& extern int packcloser_whole_len_floor;/' \
  '^PRIVATE void bfs(int vertex, vtx_data \*graph, int n, DistType \*dist); extern int packcloser_whole_len_floor;$' "bfs.h's floor"
edit "${gv}/lib/neatogen/bfs.c" \
  's/^void bfs(int vertex, vtx_data \*graph, int n, DistType \*dist) {$/int packcloser_whole_len_floor; &/' \
  '^int packcloser_whole_len_floor; void bfs(int vertex, vtx_data \*graph, int n, DistType \*dist) {$' "the floor"
edit "${gv}/lib/neatogen/bfs.c" \
  's/^                                  : (DistType)graph\[closestVertex\].ewgts\[i\];$/                                  : packcloser_whole_len_floor \&\& graph[closestVertex].ewgts[i] < 1 ? 1 : (DistType)graph[closestVertex].ewgts[i];/' \
  '^                                  : packcloser_whole_len_floor && graph\[closestVertex\].ewgts\[i\] < 1 ? 1 : (DistType)graph\[closestVertex\].ewgts\[i\];$' "the len bfs adds"
edit "${gv}/lib/neatogen/dijkstra.c" \
  's/^	dist\[graph\[vertex\].edges\[i\]\] = (DistType) graph\[vertex\].ewgts\[i\];$/	dist[graph[vertex].edges[i]] = packcloser_whole_len_floor \&\& graph[vertex].ewgts[i] < 1 ? 1 : (DistType) graph[vertex].ewgts[i];/' \
  '^	dist\[graph\[vertex\].edges\[i\]\] = packcloser_whole_len_floor && graph\[vertex\].ewgts\[i\] < 1 ? 1 : (DistType) graph\[vertex\].ewgts\[i\];$' "the len ngdijkstra starts from"
edit "${gv}/lib/neatogen/dijkstra.c" \
  's/^			(DistType)graph\[closestVertex\].ewgts\[i\], dist);$/			(packcloser_whole_len_floor \&\& graph[closestVertex].ewgts[i] < 1 ? 1 : (DistType)graph[closestVertex].ewgts[i]), dist);/' \
  '^			(packcloser_whole_len_floor && graph\[closestVertex\].ewgts\[i\] < 1 ? 1 : (DistType)graph\[closestVertex\].ewgts\[i\]), dist);$' "the len ngdijkstra adds"
edit "${gv}/lib/neatogen/constrained_majorization.c" \
  's/^	    if (IMDS_given_dim(graph, n, y, x, Epsilon)) {$/	    extern int packcloser_whole_len_floor; packcloser_whole_len_floor = 1; const int packcloser_failed = IMDS_given_dim(graph, n, y, x, Epsilon); packcloser_whole_len_floor = 0; if (packcloser_failed) {/' \
  '^	    extern int packcloser_whole_len_floor; packcloser_whole_len_floor = 1; const int packcloser_failed = IMDS_given_dim(graph, n, y, x, Epsilon); packcloser_whole_len_floor = 0; if (packcloser_failed) {$' "the places mode=hier starts from, by whole lens"
edit "${gv}/lib/neatogen/constrained_majorization.c" \
  's/^	Dij = compute_apsp_packed(graph, n);$/	{ extern int packcloser_whole_len_floor; packcloser_whole_len_floor = 1; Dij = compute_apsp_packed(graph, n); packcloser_whole_len_floor = 0; }/' \
  '^	{ extern int packcloser_whole_len_floor; packcloser_whole_len_floor = 1; Dij = compute_apsp_packed(graph, n); packcloser_whole_len_floor = 0; }$' "the distances mode=hier's springs want"

# When an edge has a label dot doubles the ranks, and make_flat_edge
# (lib/dotgen/dotsplines.c), which fits several edges between two nodes of
# one rank into the room up to the rank above, takes that rank as the one
# two up. A node can still stand in rank 1: n1 below, by a minlen of 0 and
# a cluster. The rank two above rank 1 is before the first, and the room was
# computed from what lay in memory before the ranks (upstream exits 139); on
# the graph of the smoke check the edges could then not be routed, and three
# of them were left out of the drawing.
# From rank 1 the rank above is rank 0.
edit "${gv}/lib/dotgen/dotsplines.c" \
  's/^      prevr = GD_rank(g) + (r - 2);$/      prevr = GD_rank(g) + (r > 1 ? r - 2 : r - 1);/' \
  '^      prevr = GD_rank(g) + (r > 1 ? r - 2 : r - 1);$' "make_flat_edge's rank above"

# With ordering, dot's crossing step puts edges of its own between the
# nodes of a rank to hold their order (do_ordering_node,
# lib/dotgen/mincross.c), and its clean-up (cleanup2) frees the ones on the
# nodes it finds in the ranks. When a node cannot be put in its rank the
# layout fails (install_in_rank) with nodes not yet in any rank, and their
# ordering edges were lost, 280 bytes each. dot_cleanup frees the ordering
# edges still on a node's list.
# Not through delete_flat_edge: the node at the other end can be a virtual
# one this walk has already freed.
edit "${gv}/lib/dotgen/dotinit.c" \
  's/^	if (AGDATA(e)->name == NULL \&\& ED_edge_type(e) == REVERSED) {$/	if (AGDATA(e)->name == NULL \&\& ED_edge_type(e) == FLATORDER) { free(e->base.data); free(e); continue; } if (AGDATA(e)->name == NULL \&\& ED_edge_type(e) == REVERSED) {/' \
  '^	if (AGDATA(e)->name == NULL && ED_edge_type(e) == FLATORDER) { free(e->base.data); free(e); continue; } if (AGDATA(e)->name == NULL && ED_edge_type(e) == REVERSED) {$' "the ordering edges a failed layout leaves"

# Placing an xlabel, xlintersections (lib/label/xlabels.c) counts the
# objects with no size that the label would cover, and lblenclosing asserts
# that the object it is given has neither width nor height. It is given
# every object that does not have both: an edge label with a height and no
# width (a line break alone, or a text an application measured so) failed
# the assertion, and the instance stopped. Upstream's release build has no
# assertions and reads such an object as a point; so does this, with the
# assertion gone.
edit "${gv}/lib/label/xlabels.c" \
  's/^  assert(objp1->sz.x == 0 \&\& objp1->sz.y == 0);$/  (void)objp1->sz;/' \
  '^  (void)objp1->sz;$' "lblenclosing's assertion"

# A node in a rank set and in a cluster is taken out of the cluster for the
# layout (mark_clusters, lib/dotgen/cluster.c), and so is a node of two
# clusters out of the second (node_induce, lib/dotgen/rank.c): out of the
# subgraph of the graph dot was given, with its edges there, for good. The
# same graph laid out again was then another graph: one whose first layout
# fails, as upstream's does, was drawn by the second. What a layout takes out
# is kept on the root and put back when the layout is freed (dot_cleanup),
# so every layout of a graph is its first.
# Applied to dotinit.c as the fixes above left it.
apply taken-back.patch "${gv}/lib/dotgen/dotinit.c" ff6fe0f5f9e8f05eadd8747f837744358e7e4dd4b50b95b1b9079a5e4c1377e4 \
  'packcloser: what a layout takes out of the subgraphs'
edit "${gv}/lib/dotgen/cluster.c" \
  's/^        agdelete(clust, n);$/        { extern void dot_take_out(graph_t *s, node_t *n); dot_take_out(clust, n); }/' \
  '^        { extern void dot_take_out(graph_t \*s, node_t \*n); dot_take_out(clust, n); }$' \
  "mark_clusters' node taken out"
edit "${gv}/lib/dotgen/rank.c" \
  's/^      agdelete(g, n);$/      { extern void dot_take_out(graph_t *s, node_t *n); dot_take_out(g, n); }/' \
  '^      { extern void dot_take_out(graph_t \*s, node_t \*n); dot_take_out(g, n); }$' \
  "node_induce's nodes taken out" 2

# Graphviz asks that a layout be freed before the graph is laid out again
# (gvFreeLayout), and gvLayoutJobs lays out over a layout still there: dot
# then stopped on an assertion (delete_fast_node, lib/dotgen/fastgr.c) over
# what the first layout left on the nodes. A library held in one instance
# does not stop on a call left out: gvLayoutJobs frees the layout the graph
# still has.
edit "${gv}/lib/gvc/gvlayout.c" \
  's/^    int rc; gvusershape_layout_begins();/    int rc; if (aggetrec(g, "packcloser_laid_out", 0)) gvFreeLayout(gvc, g); gvusershape_layout_begins();/' \
  '^    int rc; if (aggetrec(g, "packcloser_laid_out", 0)) gvFreeLayout(gvc, g); gvusershape_layout_begins();' \
  "gvLayoutJobs' start"

# The nodes dot fills a cluster's empty ranks with under newrank are made in
# the graph it is given, and so in that graph's root. removeFill and
# dot_cleanup (above) deleted them from the graph given: when that is a
# subgraph, each layout left them in the root, one or more nodes with no name
# that the caller never made, laid out and written with the root from then
# on. They are deleted from the root, which takes them out of every subgraph.
edit "${gv}/lib/dotgen/dotinit.c" \
  's/^	agdelnode(g, n);$/	agdelnode(agroot(g), n);/' \
  '^	agdelnode(agroot(g), n);$' "removeFill's deletion"
edit "${gv}/lib/dotgen/dotinit.c" \
  's/if (aggetrec(v, "dot_fill", 0)) agdelnode(g, v);/if (aggetrec(v, "dot_fill", 0)) agdelnode(agroot(g), v);/' \
  'if (aggetrec(v, "dot_fill", 0)) agdelnode(agroot(g), v);' "dot_cleanup's deletion of the nodes that fill ranks"

# What labels a layout has is noted on the root's record whatever graph is
# laid out (common_init_edge, lib/common/utils.c), and dot reads it there
# (lib/dotgen/position.c, dotsplines.c). The layout of a subgraph binds the
# root's record and its release leaves it, so the note stays, with that of
# every subgraph laid out before: a cluster with no edge label was spaced as
# one that has them once another, with one, had been laid out, and so was the
# root when its turn came, which gets that record back. A layout starts with
# no such note on the graph laid out, nor on its root, unless the root has a
# layout of its own, whose note it is.
edit "${gv}/lib/gvc/gvlayout.c" \
  's/^        GD_gvc(agroot(g)) = gvc;$/& if (!aggetrec(agroot(g), "packcloser_laid_out", 0)) GD_has_labels(agroot(g)) = 0;/' \
  '^        GD_gvc(agroot(g)) = gvc; if (!aggetrec(agroot(g), "packcloser_laid_out", 0)) GD_has_labels(agroot(g)) = 0;$' \
  "gvLayoutJobs' record of the root"
edit "${gv}/lib/gvc/gvlayout.c" \
  's/^    GD_gvc(g) = gvc;$/& GD_has_labels(g) = 0;/' \
  '^    GD_gvc(g) = gvc; GD_has_labels(g) = 0;$' \
  "gvLayoutJobs' record of the graph"

# The nodes and edges dot makes for a layout stayed until the layout was
# released (dot_cleanup, lib/dotgen/dotinit.c), on a list that runs through
# the graph's own nodes, and each names the nodes at its ends. A node of the
# root deleted between gvLayout and gvFreeLayout was then read after it was
# freed, and the release stopped the instance or went on over freed memory;
# upstream has the same walk. Nothing reads them once the layout is made:
# they are freed when it ends, made or given up, and the release walks the
# nodes the graph still has. What a layout took out of a cluster goes back
# in two passes: the nodes, each where the subgraph above still has it, from
# the top down, then the edges whose two ends are there. A node the caller
# took out of a cluster since then stays out of it, and of the clusters
# inside it.
# Applied to dotinit.c as the fixes above left it.
apply release-made.patch "${gv}/lib/dotgen/dotinit.c" ae3dccf4532d5abc784dd42264843f408436738ed55b583fe756ecf7a9291e01 \
  'packcloser: the nodes and edges dot made for a layout name'

# What a layout took out of a cluster was found again by identifier when the
# layout is released (put_back_taken, above). The identifier is the name's:
# a node the caller deleted and made again under its name in between can
# have the one the first had, and was then put in the cluster, and a node
# given a new name (agrelabel_node) has another, and was left out. Each node
# and edge taken out now carries a record with a number of its own, which
# goes when it is deleted and stays through a new name or a new place among
# the nodes (agnodebefore), and the release looks for those. A subgraph is
# told from one made again at its address by its sequence number, which is
# written when it is made and at no other time.
# Applied to dotinit.c as release-made.patch left it.
apply taken-marked.patch "${gv}/lib/dotgen/dotinit.c" b714bd7f123fa221c35025f7f731b6c28df59b053e02a3f3d20ae38bd5de8aa7 \
  'Each node and edge taken out carries a record'

# A node's sequence number orders it in each graph that has it, and orders
# its edges in the sets of the nodes at their other end (agedgeseqcmpf,
# lib/cgraph/edge.c). agnodebefore (lib/cgraph/node.c) gives the nodes it
# moves new numbers and moved them in the sets of nodes alone: their edges
# stayed where the old numbers had put them, an edge was then not found, and
# agclose or agdeledge asserted (del, lib/cgraph/edge.c). Each graph that has
# a node lets go of its edges before its number changes and takes them back
# after. Applied to edge.c and node.c as the fixes above left them.
apply nodebefore-edge.patch "${gv}/lib/cgraph/edge.c" 5cb71c1bdce78269784774c5c15bf805e1e78c20b7e7324cea05f1e9b47fa82f \
  'packcloser: for agnodebefore'
apply nodebefore-node.patch "${gv}/lib/cgraph/node.c" 3d08a3ba82cd7a7ceeea012329bec4885c0f7339bf35e2754ff3d17f0afc6fdf \
  "packcloser: a node's sequence number orders it"

# dot puts in each cluster of the graph it lays out the edges of that graph
# between the cluster's nodes (node_induce, lib/dotgen/rank.c), and so in
# every subgraph above the cluster that lacked them, and nothing took them
# out: a cluster laid out by itself after the graph that holds it had its
# nodes ranked by edges the caller never put in it. Each edge put in is noted
# with what a layout takes out (above) and taken out when the layout is
# freed. Applied to dotinit.c as the fixes above left it.
apply put-in-taken-out.patch "${gv}/lib/dotgen/dotinit.c" 15139ef3a321338c0553decd81ca570f3a478b18f40149b5002d9aefad337eb4 \
  'packcloser: the layout puts in a cluster the edges of the root'
edit "${gv}/lib/dotgen/rank.c" \
  's/^        agsubedge(g, e, 1);$/        { extern void dot_put_in(graph_t *s, edge_t *e); dot_put_in(g, e); }/' \
  '^        { extern void dot_put_in(graph_t \*s, edge_t \*e); dot_put_in(g, e); }$' \
  "node_induce's edges put in"

# Graphviz's libraries, each compiled whole, and its three built-in plugins.
libs=(
  lib/ast lib/cdt lib/cgraph lib/circogen lib/common lib/dotgen lib/edgepaint
  lib/expr lib/fdpgen lib/gvc lib/label lib/ortho lib/osage lib/pack
  lib/patchwork lib/pathplan lib/rbtree lib/sfdpgen lib/sfio lib/sparse
  lib/twopigen lib/util lib/xdot
  plugin/core plugin/dot_layout plugin/neato_layout
)
# lib/neatogen by name: it also holds the sources of engines this
# configuration leaves out (ipsep and its constraint solver, which are C++).
neatogen=(
  adjust bfs call_tri circuit closest compute_hierarchy conjgrad
  constrained_majorization constraint delaunay dijkstra edges embed_graph
  geometry heap hedges info kkutils legal lu matinv matrix_ops multispline
  neatoinit neatosplines opt_arrangement overlap pca poly quad_prog_solve
  randomkit sgd site smart_ini_x solve stress stuff voronoi
)

# What a program linked against the library has to compile with too: the
# target, char's signedness, and the three WASI emulations Graphviz's sources
# are compiled to use. BUILD names them.
shared=(
  --target=wasm32-wasip1 -funsigned-char -fno-strict-aliasing
  -D_WASI_EMULATED_SIGNAL -D_WASI_EMULATED_MMAN -D_WASI_EMULATED_PROCESS_CLOCKS
)
# strtod, atof and sscanf are compiled as the three functions of numbers.c,
# which take a value no drawing has (infinite, not a number, past a million,
# or nearer 0 than 1e-100) for text that is no number. Graphviz
# reads numbers in some sixty places and computes with what it gets.
# -fno-strict-float-cast-overflow: Graphviz turns coordinates into ints in
# many places (pack's grid, a polygon's sides, dot's and fdp's positions,
# ortho's maze), and a size or a position a graph sets can put any of them
# past an int, which C leaves undefined. With the flag each such conversion
# is what wasm's own instruction gives: the nearest int, and 0 for what is
# not a number.
cflags=(
  -g0 -Os -fno-strict-float-cast-overflow "${shared[@]}"
  -Dstrtod=gv_strtod -Datof=gv_atof -Dsscanf=gv_sscanf
  "--sysroot=${sdk}/share/wasi-sysroot"
  "-ffile-prefix-map=${gv}=graphviz" "-ffile-prefix-map=${expat}=expat"
  -Wextra -Wno-format-security -Wno-bitwise-instead-of-logical
  -Wno-implicit-function-declaration
  -Wno-incompatible-pointer-types-discards-qualifiers
  -Wno-incompatible-pointer-types -Wno-sign-compare
  -Wno-missing-field-initializers -Wno-undef -Wno-uninitialized -Wno-unused
  -Wno-unused-parameter -Wno-write-strings -Wno-char-subscripts
  -Wno-writable-strings
  -I "${gv}" -I "${gv}/lib" -I "${expat}" -I "${expat}/lib"
)
for dir in "${libs[@]}" lib/neatogen lib/mingle lib/vpsc lib/topfish; do
  cflags+=(-I "${gv}/${dir}")
done

work="${out}/obj"
rm -rf "${out}"
mkdir -p "${work}" "${out}/lib" "${out}/include/graphviz" "${out}/include/expat/lib"

echo "compiling graphviz ${graphviz_version} and expat ${expat_version} for wasm32-wasip1 with $("${sdk}/bin/clang" --version | head -n 1)"
# One object per source, named with its directory: basenames repeat across
# the libraries. The compilers run side by side; join before archiving.
for dir in "${libs[@]}"; do
  for source in "${gv}/${dir}"/*.c; do
    # A test program of its own, with a main.
    [ "${source##*/}" != test_red_black_tree.c ] || continue
    name=${source##*/}
    spawn "${sdk}/bin/clang" "${cflags[@]}" -c "${source}" -o "${work}/${dir//\//-}-${name%.c}.o"
  done
done
spawn "${sdk}/bin/clang" "${cflags[@]}" -c "${gv}/lib/sfio/Sfio_f/_sfslen.c" -o "${work}/lib-sfio-f-_sfslen.o"
spawn "${sdk}/bin/clang" "${cflags[@]}" -Ustrtod -Uatof -Usscanf -c "${here}/numbers.c" -o "${work}/packcloser-numbers.o"
for name in "${neatogen[@]}"; do
  spawn "${sdk}/bin/clang" "${cflags[@]}" -c "${gv}/lib/neatogen/${name}.c" -o "${work}/lib-neatogen-${name}.o"
done
for name in xmlparse xmltok xmlrole xcs random_getentropy; do
  spawn "${sdk}/bin/clang" "${cflags[@]}" -c "${expat}/lib/${name}.c" -o "${work}/expat-${name}.o"
done
join

# D: no time, owner or mode of the build in the archive; the glob is in the C
# locale's order.
(cd "${work}" && "${sdk}/bin/llvm-ar" rcsD "${out}/lib/libgraphviz.a" ./*.o)
rm -rf "${work}"

# The headers, as the sources above were compiled against them.
cp "${gv}/config.h" "${out}/include/graphviz/"
(cd "${gv}" && find lib plugin -name '*.h' | sort) | while read -r header; do
  mkdir -p "${out}/include/graphviz/$(dirname "${header}")"
  cp "${gv}/${header}" "${out}/include/graphviz/${header}"
done
cp "${expat}/expat_config.h" "${out}/include/expat/"
cp "${expat}"/lib/*.h "${out}/include/expat/lib/"

{
  echo "libgraphviz.a: Graphviz ${graphviz_version} and expat ${expat_version} for wasm32-wasip1,"
  echo "built by packcloser/graphviz from the two release tarballs its pins.yaml"
  echo "names, with the fixes its wasm/build.sh applies (UPSTREAM.md)."
  echo
  echo "compiler: $("${sdk}/bin/clang" --version | head -n 1)"
  echo "sysroot: wasi-sdk's share/wasi-sysroot"
  echo "optimization: -Os -g0"
  echo
  echo "A program linked against the library is compiled with the same wasi-sdk"
  echo "and with these flags, which change what the library's types and calls"
  echo "mean:"
  echo "  ${shared[*]}"
  echo "and is linked with the emulations they name:"
  echo "  -lwasi-emulated-mman -lwasi-emulated-getpid -lwasi-emulated-signal -lwasi-emulated-process-clocks"
  echo
  echo "Graphviz recurses with the graph: wasm-ld's default stack of 64 KiB"
  echo "overflows on clusters nested a thousand deep, which native dot draws"
  echo "on its 8 MiB (-Wl,-z,stack-size=8388608)."
  echo
  echo "The built-in plugins are in the library and registered by nothing: the"
  echo "program declares gvplugin_dot_layout_LTX_library,"
  echo "gvplugin_neato_layout_LTX_library and gvplugin_core_LTX_library and"
  echo "gives them to gvContextPlugins."
} > "${out}/BUILD"
sha256sum "${out}/lib/libgraphviz.a"
