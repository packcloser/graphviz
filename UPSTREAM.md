# Upstream

Builds of [Graphviz](https://gitlab.com/graphviz/graphviz), from its release tarball, with
[expat](https://github.com/libexpat/libexpat), from its release tarball.

- Built from: the `graphviz` and `expat` entries of `pins.yaml`, each tarball verified by
  sha256, expat's by its signature as well.
- `dot`, the native program, is upstream's sources unchanged.
- The wasm library is upstream's sources with the changes below, each applied by
  `wasm/build.sh` to the unpacked tree and each stopping the build when the code it changes is
  not the code it was written for: a new Graphviz means reading each again.

## Changes upstream does not have

All are in the wasm library alone. Most are faults a program that keeps Graphviz in one
long-lived process meets and upstream's `dot`, which lays out one input and exits, does not.
They were written in forkcloser/go-graphviz, which built the library before this repository
did; the patch files' comments still say so.

| Change | Where | Why |
| --- | --- | --- |
| `storeline` passes the number of spans stored so far as the old size | `lib/common/labels.c` (one line, `wasm/build.sh`) | It told `gv_recalloc` that one more span existed than did, so the span about to be filled was never zeroed: a label whose first line is empty freed a garbage layout pointer, which under wasm is an indirect call into nowhere |
| `gvusershape_file_release` always closes the file | `lib/gvc/gvusershape.c` (one line, `wasm/build.sh`) | Graphviz keeps every image file it sizes open for the life of the process, closing after use only once 50 are open; a host file system pins an open file (Windows will not delete it). `gvusershape_file_access` reopens a closed file |
| `webp_size` reads each of the three WebP layouts' canvas size from where the format keeps it | `lib/gvc/gvusershape.c` (`wasm/patches/webp-size.patch`) | It read the size from where only a plain lossy WebP keeps it: a lossless or extended one came out tens of thousands to hundreds of millions of points a side |
| An image is sized once a layout, not once a process, and the images go when no layout is left | `lib/gvc/gvusershape.c` (`wasm/patches/image-size.patch`), `lib/gvc/gvlayout.c` (`wasm/patches/layouts.patch`, and one line), `lib/gvc/gvcproc.h` (one line) | A file that changed between two layouts kept the size it had at the first, and every name a graph ever gave an image stayed, about 134 bytes a name. A layout is drawn from the images sized for it and more than one can be alive, so `gvlayout.c` keeps the graphs that have a layout and the images go with the last. `gvFreeLayout` also takes a subgraph's drawing off its root as it frees it: freeing the root afterwards freed that drawing a second time |
| `gvLayoutJobs` forgets what Graphviz has warned of once (`emit_once_reset`) when a layout begins | `lib/gvc/gvlayout.c`, `lib/gvc/gvcproc.h` (one line each, `wasm/build.sh`) | Graphviz warns once of what it meets many times, a colour it does not know for one, and keeps what it has said until its context is freed: a graph that named a colour an earlier graph had named was not warned, and every message stayed. A caller sees the difference: the warning is given at each layout |
| `gvFreeLayout` empties a context's table of fonts when it frees the last layout that context made | `lib/gvc/gvlayout.c` (`wasm/patches/layouts.patch`), `lib/gvc/gvcontext.c`, `lib/gvc/gvcproc.h` (one line each) | A context keeps every font it has met, by name, colour, style and size together, until it is freed: it grew by an entry for every new font or size a graph set a text in. A layout's texts are drawn through their entries, so they go with that context's last layout; `gvFreeContext` tells of a context freed before its layouts |
| `agconcat` runs the grammar's clean-up for any parse bison reports failed | `lib/cgraph/grammar.c` (one line, `wasm/build.sh`) | When bison runs out of its own stack it returns without the grammar's error rule, where the parser frees what it holds: about 175 KiB leaked for clusters nested 4000 deep |
| `agrelabel_node` takes the node, and its edges in its neighbours' sets, out of every graph that has it, changes its ID, and puts them back | `lib/cgraph/node.c` (`wasm/patches/relabel-subgraphs.patch`), `lib/cgraph/edge.c` (`wasm/patches/relabel-edges.patch`) | It re-keyed the root's set of nodes once per graph that has the node, and nothing else the ID keys. A subgraph kept the node under an ID it no longer had: the node was not found there under its new name, and `agclose` asserted taking it out. And a node's edges are ordered by the ID of the node at their other end: the renamed node's neighbours kept its edges where the old ID had put them, an edge was no longer found between its ends, and `agdeledge` asserted. ([packcloser/graphviz#10](https://github.com/packcloser/graphviz/issues/10)) |
| `install_in_rank` refuses a node for a rank that is full, with an error | `lib/dotgen/mincross.c` (`wasm/patches/rank-full.patch`) | A graph whose clusters overlap can give one of dot's ranks more nodes than its room was counted for: the node was written past the end of the rank and an assertion stopped the process after. The error is one `build_ranks` and `mincross` already pass up: dot gives the layout up, reports it through `agerr` as its other errors (`gvLayout` returns 0 whatever dot did), and the process goes on. ([packcloser/graphviz#11](https://github.com/packcloser/graphviz/issues/11)) |
| `dot_cleanup_graph` clears the pointer to the label it frees | `lib/dotgen/dotinit.c` (one line, `wasm/build.sh`) | dot's clean-up frees the label of a graph that is not a root and left the pointer; `graph_cleanup`, which `gvFreeLayout` runs next, freed it again. That is a subgraph with a `label` of its own laid out by itself: the allocator's lists were corrupt from there, and a later layout trapped. The `dot` program lays out roots only and never met it. ([packcloser/graphviz#16](https://github.com/packcloser/graphviz/issues/16)) |
| dot frees the edges it makes to and from a cluster's stand-in: what an edge into one holds, and an edge `map_path` takes off a chain | `lib/dotgen/cluster.c` (three lines, `wasm/build.sh`) | dot stands a cluster in for its nodes with one node a rank and joins the nodes outside to those. Taking the stand-ins out, `remove_rankleaders` freed the edges out of one whole and the edges into one without what they hold: 184 bytes a layout for every edge whose head is in a cluster its tail is not in. And `map_path`, ending a chain of such edges on the cluster's real node, took the edge it replaced off both its nodes and freed nothing: 280 bytes a layout for every edge between a cluster and a node more than a rank away. ([forkcloser/go-graphviz#343](https://github.com/forkcloser/go-graphviz/issues/343)) |
| dot frees a cluster's matrices of flat edges, and the graph's own before making it again | `lib/dotgen/mincross.c` (two lines, `wasm/build.sh`) | The matrix that notes which nodes of a rank a flat edge orders is made for the graph and for each cluster, and was freed for the graph alone: a cluster with a flat edge kept its own, 13 bytes and up a rank a layout. The graph's is made again for each connected component over the one before: the same for every component but the last with a flat edge in that rank |
| `removeFill` closes the subgraph of the nodes `newrank` fills a cluster's ranks with | `lib/dotgen/dotinit.c` (one line, `wasm/build.sh`) | It took the subgraph out of the root with `agdelsubg`, which unlinks a subgraph and frees nothing: the subgraph, its dictionaries and its record stayed for every layout of a graph with `newrank` and a cluster that has a rank with no node of its own. `agclose` frees it. ([packcloser/graphviz#23](https://github.com/packcloser/graphviz/issues/23)) |
| `parse_reclbl` counts the fields as it builds them | `lib/common/shapes.c` (`wasm/patches/reclbl-free.patch`) | On a record label it cannot read it freed by a count set only at the end: the fields read before the fault leaked, about 330 bytes a layout of `label="{a\|"` |
| What Graphviz makes of a shape name it does not know is counted by the nodes bound to it and freed with the last, and each layout is warned of such a name | `lib/common/shapes.c` (`wasm/patches/user-shape-free.patch`), `lib/common/render.h`, `lib/common/utils.c`, `lib/dotgen/dotinit.c`, `lib/gvc/gvlayout.c`, `lib/gvc/gvcproc.h` (one line each) | Graphviz keeps one for every such name in a table that drops none: every new name a graph gave a shape stayed, and a graph that gave a name an earlier graph had given was not warned. A caller sees the difference: an unknown shape is warned of at each layout |
| fdp frees what it built when it gives a layout up for a node in two clusters, neither inside the other, and puts the scale of input positions back | `lib/fdpgen/layout.c` (three lines, `wasm/build.sh`) | Each return left what its level had built, about 14 KiB a layout for a three-node graph. And `PSinputscale` stayed as the graph given up had it, so every later neato or fdp layout in the process used that scale, whatever its own graph's `inputscale` |
| fdp orders the nodes of its derived graph by the number each is made with, not by address | `lib/fdpgen/layout.c` (three lines, `wasm/build.sh`) | Which end of a derived edge is its tail, the same for the edge to a port, and the direction an edge's ports are laid around a node were each decided by comparing two nodes' addresses. The same graph was drawn two ways, by where the allocator had put the nodes: by what the process had read, laid out and freed before. ([packcloser/graphviz#12](https://github.com/packcloser/graphviz/issues/12)) |
| The stand-in `remove_overlap` reports only when it is given sizes | `lib/neatogen/overlap.c` (one line, `wasm/build.sh`) | Built without a triangulation library, it reported an error whatever it was given, and sfdp calls it at the end of every layout: an error for a layout that asked nothing of the library |
| `agstrcanon_bytes` is `4n+3` | `lib/cgraph/agstrcanon.h` (one line, `wasm/build.sh`) | The DOT writer's buffer of `2n+3` bytes is too small for a string that is nearly all quotes (two bytes each, and a line break after every `linelength` characters): an 8 KiB label came out with bytes of the heap in it, a 2 MiB one trapped the module |

None has been reported upstream from this repository.

## What `dot` does with the same faults

`dot` is what upstream's sources do, to compare against: a fault it has is written here and
stays in it. Every row above is code `dot` is built from, unchanged.

- A rank filled past its room ([packcloser/graphviz#11](https://github.com/packcloser/graphviz/issues/11)):
  on the graph `wasm/smoke.c` gives the library for it, `dot` 16.1.3 prints two "was already
  in a rankset" warnings and draws nothing; how it ends differs from one run to the next. It
  dies of a segmentation fault or of a bus error, or it does not exit. On the graph the fault
  was first reported with, `dot` 16.1.2 printed the same warnings and had not exited after
  ten minutes.

No other row has been tried against `dot`.
