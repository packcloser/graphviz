#!/usr/bin/env bash
# Require the wasm library to link into a program, as its BUILD record says
# a program is linked against it, and that program to rename a node a
# subgraph has and close the graph, to take a root's edge into a subgraph that
# lacks one of its nodes, to put two nodes one before the other and back and
# walk every node, to copy attributes where none is declared, to get an error from dot for a graph that
# fills a rank past its room, for one that moves a cluster's nodes into a
# rank with none and for one whose constraints go round in a circle, to draw
# every edge of packed graphs newrank ranks whose components share edges, to
# give every point a place for edges that share an end from opposite sides, to end
# on the node edges that share an end at a node with self loops, and at
# one point those that share an end when one runs between two neighbours
# in a rank, to get
# a layout from dot's newrank for a component with a node in no cluster and
# for one with no node, for a graph with a rank that has no node and for one
# with a node in two components, from concentrate for one with an edge in
# two components and for two edges with ports between nodes side by side,
# to lay out a cluster a rank set left with a node below its ranks and, with
# newrank, a cluster whose nodes are all another's, to draw every edge of a
# graph whose ordering ran against the order its nodes ended in, to lay out
# with splines=ortho components that share a node and one with no node, and
# under twopi and circo graphs whose nodes' sides are a rounding apart, and
# under neato nodes that overlap and leave ortho no whole maze,
# to get an error from fdp, and no read of what it freed, for a node in two
# clusters neither inside the other,
# to rank a packed graph with a labelled edge as it is ranked without pack,
# to draw a labelled edge that stands behind another between two nodes of
# one rank, and one a packed graph's component before left marked,
# to lay out, with every block that moved overwritten, a graph whose rank
# grows for a label under a cluster with no node of its own there,
# to lay out a graph where concentrate leaves an edge to a cluster a stub
# that misses the cluster,
# to get a layout from fdp for an edge from a node to the cluster it is in,
# to write as xdot a graph with an arrow drawn that was not counted,
# to draw curved two edges of which one stands behind the other, each from
# its tail to its head, and a self loop as a loop with the node's other
# edge reaching the node,
# to route each edge between two neighbours in a rank of a graph laid out
# left to right, one of them with a wide label, and none through a label
# when several have one,
# to bend a labelled edge drawn as a line between two nodes of a rank
# beside its label, whatever the rankdir,
# to write an edge with a port between two neighbours in a rank from its
# tail to its head, with each end's label at that end, whatever the rankdir,
# to route each edge that shares an end at a record node when that end is
# over none of the record's fields,
# to draw the edges between two record nodes that are neighbours in a rank
# when none of them has a port, whatever the rankdir,
# to end an edge drawn as a line within a rank on the outline of the node
# it shares an end at, whatever the rankdir,
# to end an edge into a cluster at the end it shares with others at its
# node,
# to draw an edge over several ranks as one line, once, from its tail to
# its head, with concentrate,
# to end an edge drawn as a line over several ranks at its own end, beside
# one between the same nodes that has a port,
# to leave an edge between two neighbours in a rank with no drawing when the
# layout of the two alone loses it,
# to end an edge between two neighbours in a rank at its own port, beside
# edges between the same two that share an end,
# to end an edge with a port at a neighbour of fixed size smaller than its
# label,
# to say once what it has to say of a node between two neighbours in a rank,
# to draw the edges between two record nodes that are neighbours in a rank
# when one has a port, and end that one in the field its port names, whatever
# the rankdir,
# to end an edge between two neighbours in a rank at the compass point it
# names, where an edge from another rank ends, whatever the rankdir,
# to draw every edge of three between two nodes in one rank, one of them in
# a cluster,
# to lay out and write a graph with an attribute that is infinite, not a
# number, or larger or smaller than any drawing has, where a number is read,
# as if it were not set,
# to get a layout from neato and from fdp for a labelled edge at a node
# whose middle is past what an int holds,
# to give an edge whose weight is past what an int holds the weight of one
# that sets none,
# to get from fdp a place of its own for each node of a graph whose K is 0
# or less,
# to lay out under neato and fdp a graph whose margin, place, scale or ratio
# is no number a drawing has,
# to keep under neato and fdp a node at a place past a million points, and
# under neato a graph laid out already that is wider than that,
# to lay out under dot a graph whose nslimit or nslimit1 is past a million or
# infinite as it is with no limit,
# to draw under fdp and neato each polyline between two nodes that touch,
# to lay out under neato, fdp and sfdp a graph whose count of dimensions is
# past what they keep it in, and under neato one whose maxiter is below 0,
# to lay out an edge of minlen 65536 a thousand ranks long,
# to free a layout given up under ordering without going through an edge
# to a node already freed,
# to lay out with concentrate a cluster one of whose ranks has no node of its,
# to free a layout stopped under newrank with none of dot's nodes left in
# the graph, and with a subgraph of the caller's kept whatever its name,
# to lay a graph out under newrank with a subgraph of its own named as
# dot's and take none of its nodes out,
# to free a packed layout that failed, and one that failed after concentrate
# merged edges two components share, to get one drawing from fdp for one graph
# wherever the allocator puts it and one from sfdp and from neato's mode=hier
# however many layouts came before, to lay out and free two labelled subgraphs
# of one root over and over, to lay out graphs whose clusters share nodes
# with every freed block overwritten, to lay out and free eight graphs a
# thousand times each with a heap that does not grow, to lay out and free
# graphs with every block handed out counted and none left, to lay out under
# the other engines graphs that left a node at a place that is no number,
# to lay out under neato's mode=sgd a graph in two pieces with a pinned node,
# and one with two nodes given one place,
# under fdp's splines=compound an edge with no cluster in its way,
# to write a vee whose arrowsize is 0 with points that are numbers,
# to draw an edge whose arrowsize is too small for an arrowhead,
# to get an error from neato for a layout that left a node at no number,
# to get an error from dot for edge weights that sum past an int,
# and to draw parallel edges whose weights do,
# to read places in inches after a neato -n layout that failed,
# to lay out under twopi one node with a root that names none,
# to lay out under neato and fdp a graph with no node and leave no block,
# to refuse to write a root of which only a subgraph was laid out,
# to come back from fdp's splines=compound when a path is not found,
# to lay out under neato's overlap=portho nodes kept a million points apart,
# with start=self a graph with fewer nodes than dimensions,
# and under neato -n2 a graph whose ratio moves its labelled edges,
# with mode=hier an edge whose len is below 1,
# and with splines=ortho under twopi a drawing wider than an int holds,
# and one whose penwidth is 0, with points that are numbers,
# to draw splines=ortho with a negative sep over nodes that overlap,
# to get an error from neato and fdp for a component too large to pack,
# to place a label for a node past 1e16 points,
# to draw splines=ortho over node boxes that overlap with a sep of 0.5,
# to lay out one graph with places short of dim three times and compare,
# to draw splines=ortho over nodes that overlap removal left near 1e17 points,
# to lay out a graph with no node and a ratio under five engines,
# to pack three components in an array of a thousand million columns,
# to draw splines=ortho over a column of 1,500 boxes,
# to draw splines=compound under fdp over nodes that touch, three edges between two,
# to lay out a path with one long edge under mode=KK with model=mds and circuit,
# to lay out three components under fdp with packmode=aspect,
# to lay out five nodes under osage with packmode=aspect,
# to lay out and free a graph with no node under mode=KK,
# to lay out and free one component under mode=KK with pack set, counting blocks,
# to lay out two pinned nodes, alone then beside a free pair, under mode=sgd,
# to lay out a graph with packing off, then one with packing on, and free both, counting blocks,
# to lay out under neato a graph whose places come out as no numbers, with overlaps to remove,
# to lay out staircases of 2,000, 2,200 and 5,000 boxes with splines=ortho,
# to lay out twelve times, after other graphs, a graph that concentrate draws with one arrowhead for several edges back, and a subgraph beside edges of the root,
# to lay out four times three graphs with an edge from a cluster to a rank=min or rank=source node and count the blocks left,
# to lay out under mode=hier three graphs with a len below 1 and read their sizes,
# to lay out a graph with a labelled edge and several edges between two nodes of rank 1, and read where those edges run,
# to lay out four times a graph with ordering whose layout fails and count the blocks left,
# to lay out two graphs with an xlabel and an edge label that has a height and no width,
# then to read a graph,
# lay it out and write it, under wasmtime.
#   smoke.sh <directory holding lib/ and include/> <wasi-sdk directory> [<graphviz version>]
# The link is half the check: it takes no --import-undefined, so a source
# missing from the library stops it with the symbol's name. With a version,
# the program must name it.
set -euo pipefail
export LC_ALL=C

library=${1:?directory holding lib/ and include/}
sdk=${2:?wasi-sdk directory}
version=${3:-}

here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
library=$(cd "${library}" && pwd)
sdk=$(cd "${sdk}" && pwd)
include="${library}/include/graphviz"

work=$(mktemp -d "${TMPDIR:-/tmp}/graphviz-wasm-smoke.XXXXXX")
trap 'rm -rf "${work}"' EXIT

"${sdk}/bin/clang" \
  --target=wasm32-wasip1 "--sysroot=${sdk}/share/wasi-sysroot" -Os -g0 \
  -funsigned-char -fno-strict-aliasing \
  -D_WASI_EMULATED_SIGNAL -D_WASI_EMULATED_MMAN -D_WASI_EMULATED_PROCESS_CLOCKS \
  -I "${include}" -I "${include}/lib" -I "${include}/lib/gvc" -I "${include}/lib/cgraph" \
  -I "${include}/lib/cdt" -I "${include}/lib/common" -I "${include}/lib/pathplan" \
  "${here}/smoke.c" "${library}/lib/libgraphviz.a" \
  -lwasi-emulated-mman -lwasi-emulated-getpid -lwasi-emulated-signal -lwasi-emulated-process-clocks \
  -Wl,-z,stack-size=8388608 -Wl,--wrap=free -Wl,--wrap=realloc \
  -Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=aligned_alloc \
  -o "${work}/smoke.wasm"
echo "linked: $(wc -c < "${work}/smoke.wasm" | tr -d ' ') bytes"

# An HTML-like label, so that expat is in the path; a cluster and an edge
# label, as dot's own smoke test has.
cat > "${work}/fixture.dot" <<'GRAPH'
digraph G { a -> b; b -> c [label="x"]; subgraph cluster_0 { c; d } n [label=<<b>h</b>>] }
GRAPH
# The limit is for a check that does not come back: the run takes seconds.
wasmtime run -C cache=n -W timeout=600s "${work}/smoke.wasm" < "${work}/fixture.dot" > "${work}/got.plain" 2> "${work}/got.err" || {
  cat "${work}/got.err" >&2
  echo "the program failed" >&2
  exit 1
}
[ "$(grep -c '^Error: install_in_rank, .* is full' "${work}/got.err")" = 2 ] || {
  cat "${work}/got.err" >&2
  echo "the program: dot did not say, for each of the two graphs, that the rank was full" >&2
  exit 1
}
# Graphviz's own test, after the write, names neither the graph nor the node.
grep -q '^Error: install_in_rank, line [0-9]*: [^ ]* [^ ]* rank [0-9]* not in rank range' "${work}/got.err" || {
  cat "${work}/got.err" >&2
  echo "the program: dot did not say, before reading it, that the rank was not one the cluster has" >&2
  exit 1
}
grep -q '^Error: make_slots: .* has no room' "${work}/got.err" || {
  cat "${work}/got.err" >&2
  echo "the program: dot did not say the rank had no room" >&2
  exit 1
}
grep -q '^Error: trouble in init_rank' "${work}/got.err" || {
  cat "${work}/got.err" >&2
  echo "the program: dot did not say its constraints went round in a circle" >&2
  exit 1
}

said=$(head -n 1 "${work}/got.plain")
echo "${said}"
case "${said}" in
"graphviz ${version}" | "graphviz ${version} ("*) ;;
"graphviz "[0-9]*) [ -z "${version}" ] ;;
*) false ;;
esac || {
  echo "the program: expected graphviz version ${version:-<a number>}" >&2
  exit 1
}
nodes=$(grep -c '^node ' "${work}/got.plain")
if [ "${nodes}" != 5 ] || [ "$(tail -n 1 "${work}/got.plain")" != stop ]; then
  echo "the program: expected 5 nodes and a closing stop:" >&2
  cat "${work}/got.plain" >&2
  exit 1
fi
echo "cgraph: an edge taken into a subgraph brings its nodes, nodes reordered twice are all walked, and nothing to copy is no failure"
echo "cgraph: an undirected edge is taken into a subgraph by its ID with its nodes either way round"
echo "agrelabel_node: a node a subgraph has is renamed in both, every edge is found, and the graph closes"
echo "the dot engine: a rank filled past its room, by the first component or a later one, is an error, and the next layout runs"
echo "the dot engine: a node of a rank its cluster does not have is an error, before the rank is read"
echo "the dot engine: a cluster's nodes moved into a rank with no room is an error too"
echo "the dot engine: constraints that go round in a circle are an error, and the next layout runs"
echo "the dot engine: newrank with pack and a node outside every cluster is laid out"
echo "the dot engine: newrank with pack and a cluster with no node is laid out"
echo "the dot engine: a graph left with a rank that has no node is laid out"
echo "the dot engine: newrank with pack and a node in two components is laid out"
echo "the dot engine: concentrate with pack and an edge in two components is laid out"
echo "the dot engine: concentrate draws each edge with ports between two nodes side by side"
echo "the dot engine: a cluster left with a node below its ranks is laid out on that node's rank"
echo "the dot engine: newrank lays out a graph with a cluster whose nodes are all another's"
echo "the dot engine: a packed layout given up is freed, and its components are out of the graph"
echo "the fdp engine: one graph, forty heaps, one drawing"
echo "the sfdp engine and neato's mode=hier: one graph, three layouts each, one drawing"
echo "the dot engine: two labelled subgraphs of one root laid out and freed, eight times over"
echo "the dot engine: clusters that share nodes laid out, with every freed block overwritten"
echo "the dot engine: eight graphs laid out and freed a thousand times each, and the heap has not grown"
echo "the dot engine: graphs laid out and freed twenty-five times each, and no block is left"
echo "the neato engine: a graph with a weight laid out and freed twenty-five times, and no block is left"
echo "the other engines: graphs that left a node at no number laid out, every node and edge at numbers"
echo "the fdp engine: a graph whose overlaps are removed laid out and freed twenty-five times, and no block is left"
echo "the dot and fdp engines: a weight past a million is laid out as a million"
echo "the dot engine: edges that share ends between two neighbours in a rank are all drawn"
echo "the dot engine: a packed layout given up is not written, and the next layout is"
echo "the dot engine: concentrate lays out a cluster with a rank that has no node of its"
echo "neato: mode=sgd lays out a graph in more than one piece with a pinned node"
echo "neato: mode=sgd moves two nodes given one place apart"
echo "fdp: splines=compound routes an edge with no cluster in its way"
echo "the dot engine: a vee with arrowsize=0 is written with points that are numbers"
echo "the dot engine: an edge with an arrowsize too small for an arrowhead is drawn"
echo "neato: a layout that leaves a node at a place that is no number fails with an error"
echo "the dot engine: edge weights that sum past an int across a cut fail the layout with an error"
echo "the dot engine: parallel edges whose weights sum past an int are drawn"
echo "neato: places are read in inches after a -n layout that failed"
echo "twopi: a graph of one node whose root names no node is laid out"
echo "neato and fdp: a graph with no node and splines=polyline leaves no block"
echo "gvc: a root is not written for the layout of one of its subgraphs"
echo "fdp: a layout ends when splines=compound finds no path for an edge"
echo "neato: overlap=portho lays out a graph whose sep is a million points"
echo "neato: start=self lays out a graph with fewer nodes than dimensions"
echo "neato: -n2 keeps the labels of the edges a ratio moves"
echo "neato: mode=hier lays out a graph with an edge whose len is below 1"
echo "twopi: splines=ortho draws the edges of a drawing wider than an int holds"
echo "the dot engine: an arrowhead drawn with penwidth=0 has points that are numbers"
echo "the sfdp engine: splines=ortho with a negative sep is drawn over nodes that overlap"
echo "neato and fdp: a component too large to pack fails the layout with an error"
echo "neato: a label for a node past 1e16 points is placed, and the layout ends"
echo "neato: splines=ortho over node boxes that overlap, sep 0.5, is drawn with straight edges"
echo "neato: one graph laid out three times in the instance gives one drawing"
echo "neato: splines=ortho over cells with no height is drawn with straight edges"
echo "five engines: a ratio on a graph with no node leaves a bounding box of numbers"
echo "neato: packmode=array with a thousand million columns is drawn"
echo "neato: splines=ortho over a column of 1,500 boxes is drawn"
echo "fdp: splines=compound over nodes that touch, three edges between two, is drawn"
echo "neato: mode=KK with model=mds and circuit draws the long edge long"
echo "fdp: packmode=aspect over three components leaves a bounding box round them"
echo "osage: packmode=aspect leaves a bounding box round its nodes"
echo "neato: mode=KK on a graph with no node is laid out and freed"
echo "neato: mode=KK with pack set leaves no block behind"
echo "neato: mode=sgd with every node pinned leaves them in place"
echo "neato: a layout freed after a packed one leaves no block behind"
echo "neato: a place that is no number fails the layout before overlaps are removed"
echo "ortho: a maze past what memory holds is not made, and the layout comes back"
echo "dot: concentrate takes the same arrowhead whatever came before"
echo "dot: the edge turned round at a min rank is freed"
echo "neato: mode=hier draws a len below 1 in proportion"
echo "dot: edges between two nodes of rank 1 fit below rank 0"
echo "dot: a failed layout with ordering leaves no block behind"
echo "dot: an xlabel is placed beside a label with no width"
echo "dot: a graph laid out again gives what it gave the first time"
echo "a layout not freed is freed by the next layout of its graph"
echo "dot: the nodes that fill ranks under newrank leave the root with the layout of a subgraph"
echo "dot: a cluster after the cluster beside it, and the root after a cluster, are laid out as with no layout before"
echo "dot: a layout is released after a node was deleted or taken out of a cluster"
echo "dot: a layout puts back the node it took out, renamed or moved, and not one made again under its name"
echo "a node moved before another keeps its edges, and the graph closes"
echo "dot: a layout takes out of the clusters the edges it put in them"
echo "the dot engine: 5 nodes laid out"
