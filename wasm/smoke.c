/* A program linked against libgraphviz.a, for wasm/smoke.sh: it reads one
 * graph from its standard input, lays it out with the dot engine and writes
 * it in the plain format, after a first line naming the Graphviz it is.
 * Before that, with no layout, it renames a node a subgraph has, among other
 * nodes with the same neighbours, deletes edges and closes the graph:
 * Graphviz's own agrelabel_node left the subgraph holding the node under its
 * old ID and its neighbours holding its edges where that ID had put them, and
 * agclose and agdeledge asserted. And it takes a root's edge into a subgraph
 * that lacks one of its nodes, puts two nodes one before the other and back,
 * and copies attributes where none is declared: Graphviz wrote through a null
 * pointer, lost a node, and reported a failure. And it lays out a graph whose
 * clusters overlap, which gave a rank of dot's more nodes than it had room
 * for: the layout fails with an error and the program goes on, where an
 * assertion stopped it. And another, where a cluster's nodes are moved into
 * a rank with no room for them: an error too, where they were written past
 * it. And a third, whose constraints on where nodes stand go round in a
 * circle: an error, where dot went on and read what the layout did not
 * have. And one that sets pack and newrank, with a node in a cluster and
 * one in none: a layout, where dot did not come back. And one with a cluster
 * that has no node, and one left with a rank that has none: layouts, where
 * assertions stopped them. And one whose clusters put a node in two
 * components: a layout, where dot read a node of constraints it had freed.
 * And one that sets pack and fails in its first component: the layout is
 * freed and the graph has the subgraphs it had, where the components stayed
 * in it and freeing read edges dot had not made ready.
 * And it lays one graph
 * out with fdp forty times, the
 * heap left with other holes before each: fdp ordered things by the addresses
 * of its nodes, and drew the graph two ways. And it lays out two labelled
 * subgraphs of one root, each by itself, and frees them, eight times: dot
 * freed such a label and Graphviz freed it again. And it lays out graphs
 * whose clusters share nodes, every freed block overwritten first: dot read
 * a node through a cluster that had been left none in a rank, after the node
 * was freed. And it lays out and frees eight graphs a thousand times each, and
 * requires the heap not to have
 * grown: dot kept edges it had made to and from a cluster, and the matrices
 * it orders flat edges with, the subgraph newrank's filling nodes
 * are in, and what concentrate merges away. And it lays one graph out three
 * times with sfdp and three with neato's mode=hier: both draw from C's rand()
 * unseeded, and drew a process's first layout one way and the rest another. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "gvc.h"
#include "gvplugin.h"

extern gvplugin_library_t gvplugin_dot_layout_LTX_library;
extern gvplugin_library_t gvplugin_neato_layout_LTX_library;
extern gvplugin_library_t gvplugin_core_LTX_library;

/* The library registers no plugin itself: the program names the built-in
 * ones. */
static lt_symlist_t builtins[] = {
    {"gvplugin_dot_layout_LTX_library", &gvplugin_dot_layout_LTX_library},
    {"gvplugin_neato_layout_LTX_library", &gvplugin_neato_layout_LTX_library},
    {"gvplugin_core_LTX_library", &gvplugin_core_LTX_library},
    {0, 0},
};

static int renamed_in_a_subgraph(void) {
  /* x -> a..f -> y, every edge named, c and its edges in a subgraph, and a
   * loop on c: c is one of several ends in x's edges out and in y's edges in,
   * which are ordered by the ID of the node at the other end. An ID is the
   * address of the name and the nodes are named first, in order, so c is in
   * the middle of both, and a new name, made later, takes it to the end. */
  Agraph_t *graph = agmemread(
      "digraph { x; a; b; c; d; e; f; y;"
      " x -> a [key=xa]; x -> b [key=xb]; x -> d [key=xd]; x -> e [key=xe];"
      " x -> f [key=xf];"
      " a -> y [key=ay]; b -> y [key=by]; d -> y [key=dy]; e -> y [key=ey];"
      " f -> y [key=fy];"
      " subgraph s { x -> c [key=xc]; c -> y [key=cy]; c -> c [key=cc]; g } }");
  if (graph == NULL) {
    fputs("rename: no graph read\n", stderr);
    return 1;
  }
  Agraph_t *sub = agsubg(graph, "s", 0);
  Agnode_t *node = agnode(graph, "c", 0);
  Agnode_t *x = agnode(graph, "x", 0);
  Agnode_t *y = agnode(graph, "y", 0);
  if (sub == NULL || node == NULL || x == NULL || y == NULL) {
    fputs("rename: the graph is not the one written\n", stderr);
    return 1;
  }
  /* Twice: the second rename starts from where the first left the sets. */
  static char *const names[] = {"renamed", "again"};
  for (size_t round = 0; round < sizeof(names) / sizeof(names[0]); round++) {
    char *const name = names[round];
    if (agrelabel_node(node, name) != 0) {
      fputs("rename: agrelabel_node failed\n", stderr);
      return 1;
    }
    if (agnode(graph, name, 0) != node || agnode(sub, name, 0) != node ||
        agnode(graph, "c", 0) != NULL || agnode(sub, "c", 0) != NULL ||
        agnode(sub, "g", 0) == NULL || agnnodes(sub) != 4 ||
        agnnodes(graph) != 9) {
      fputs("rename: the node is not under its new name alone, in the graph "
            "and in the subgraph\n",
            stderr);
      return 1;
    }
    /* Every edge is found between its two ends, by its ends alone and by its
     * name, in the graph, and c's in the subgraph too. */
    static const char ends[] = "abdef";
    for (size_t k = 0; ends[k] != '\0'; k++) {
      char end[] = {ends[k], '\0'};
      char out[] = {'x', ends[k], '\0'};
      char in[] = {ends[k], 'y', '\0'};
      Agnode_t *other = agnode(graph, end, 0);
      if (other == NULL || agedge(graph, x, other, NULL, 0) == NULL ||
          agedge(graph, x, other, out, 0) == NULL ||
          agedge(graph, other, y, NULL, 0) == NULL ||
          agedge(graph, other, y, in, 0) == NULL) {
        fprintf(stderr, "rename: an edge of %s is not found any more\n", end);
        return 1;
      }
    }
    if (agedge(graph, x, node, "xc", 0) == NULL ||
        agedge(graph, node, y, "cy", 0) == NULL ||
        agedge(graph, node, node, "cc", 0) == NULL ||
        agedge(sub, x, node, "xc", 0) == NULL ||
        agedge(sub, node, y, "cy", 0) == NULL ||
        agedge(sub, node, node, "cc", 0) == NULL ||
        agdegree(graph, node, 1, 1) != 4 || agdegree(sub, node, 1, 1) != 4 ||
        agdegree(graph, x, 0, 1) != 6 || agdegree(graph, y, 1, 0) != 6 ||
        agnedges(graph) != 13 || agnedges(sub) != 3) {
      fputs("rename: an edge of the renamed node is not found any more\n",
            stderr);
      return 1;
    }
  }
  /* What asserted: an edge deleted from a set the rename had left out of
   * order, and the graph closed. */
  for (Agedge_t *e = agfstout(graph, x), *next; e != NULL; e = next) {
    next = agnxtout(graph, e);
    if (agdeledge(graph, e) != 0) {
      fputs("rename: an edge was not deleted\n", stderr);
      return 1;
    }
  }
  if (agnedges(graph) != 7 || agnedges(sub) != 2) {
    fputs("rename: not the edges that are left\n", stderr);
    return 1;
  }
  if (agclose(graph) != 0) {
    fputs("rename: the graph did not close\n", stderr);
    return 1;
  }
  return 0;
}

/* dot reports a layout it gives up through agerr, as it does its other
 * errors, and gvLayout returns 0 whatever dot did: the count of errors is
 * where the failure is read. The first graph fills a rank of its one
 * connected component; in the second the rank is filled by a later
 * component, whose nodes start further into the rank's room. The third
 * gives a cluster a node of a rank the cluster does not have: dot read its
 * array of ranks past the end. */
static int a_rank_too_full(GVC_t *gvc) {
  static const char *const graphs[] = {
      "digraph G274 {"
      " n0 [shape=box]; n1 [shape=record label=\"{a1|b|{c|d}}\"]; n2; n3; n4;"
      " n5 [shape=box];"
      " n2 -> n0;"
      " subgraph cluster_4_5 { n4; n5; }"
      " subgraph cluster_0_2 { n0; n2; }"
      " subgraph cluster_0_1 { n0; n1; }"
      " n4 -> n5; n1 -> n4;"
      " subgraph cluster_4_3 { n4; n3; }"
      " n3 -> n5;"
      " { rank=same; n0 -> n5 [label=\"flat\"]; }"
      " n3 -> n4; }",
      "digraph F105 { rankdir=LR;"
      " subgraph cluster_0 { c0_4; c0_2; c0_5; c0_1; c0_3;"
      " { rank=same; c0_4 -> c0_2; } }"
      " c0_0 -> c0_1; c0_2 -> c0_0; c0_0 -> c0_3; c0_4 -> c0_0; c0_5 -> c0_0;"
      " { rank=same; c0_2 -> c0_4; c0_2 -> c0_5; }"
      " c0_1 -> c0_2; c0_0 -> c0_0;"
      " subgraph cluster_1 { c1_0; c1_1; }"
      " c1_0 -> c1_1; c1_1 -> c1_2;"
      " { rank=same; c1_0 -> c1_2 [label=\"f\"]; }"
      " c1_2 -> c1_2 [label=\"e\"];"
      " c2_0 -> c2_1; c2_1 -> c2_2; c2_1 -> c2_3; c2_0 -> c2_4;"
      " { rank=same; c2_1 -> c2_4 [label=\"f\"]; c2_4 -> c2_1; } }",      "digraph G82 { rankdir=BT; n0; n1; n2; subgraph cluster_2 { }"
      " subgraph cluster_0 { n0; subgraph cluster_1 { label=\"C1\"; n1;"
      " n2; { rank=sink; n2; n1; n2 -> n1; } } } { rank=same; n1; n2;"
      " n1 -> n2; n2 -> n1; } n1 -> n2; n2 -> n1; n0 -> n2; n2 -> n0"
      " [sametail=t1]; n1 -> n0 [minlen=0]; n0 -> n2; n0 -> n2"
      " [label=\"L6\", minlen=3]; n1 -> n2; }",
  };
  for (size_t i = 0; i < sizeof(graphs) / sizeof(graphs[0]); i++) {
    Agraph_t *graph = agmemread(graphs[i]);
    if (graph == NULL) {
      fprintf(stderr, "full rank, graph %zu: no graph read\n", i);
      return 1;
    }
    agreseterrors();
    gvLayout(gvc, graph, "dot");
    if (agreseterrors() == 0) {
      fprintf(stderr, "full rank, graph %zu: dot reported no error\n", i);
      return 1;
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
  }
  return 0;
}

/* Clusters that overlap again, and the other place a rank is filled: where a
 * cluster's own nodes are moved into the root's rank in place of the node that
 * stood for it. As Graphviz has it the nodes after them are written past the
 * rank, and nothing is said. */
static int a_rank_with_no_room(GVC_t *gvc) {
  Agraph_t *graph = agmemread(
      "digraph F9500 { remincross=false; concentrate=true; subgraph"
      " cluster_0 { c0_0 -> c0_1; c0_1 -> c0_2; c0_2 -> c0_3; c0_3 ->"
      " c0_4; c0_5 -> c0_1; { rank=same; c0_5 -> c0_1; c0_1 -> c0_5; }"
      " { rank=same; c0_2 -> c0_5; c0_5 -> c0_1; } subgraph cluster_1"
      " { c0_5; c0_4; } } c0_5 -> c0_0 [constraint=false]; c0_4 ->"
      " c0_2; subgraph cluster_2 { c1_1; c1_0; } c1_0 -> c1_1; c1_1 ->"
      " c1_2; c1_2 -> c1_3; { rank=same; c1_1 -> c1_0; } { rank=same;"
      " c1_2 -> c1_1; } c1_0 -> c1_1; subgraph cluster_3 { c2_4; c2_2;"
      " c2_3; { rank=same; c2_4 -> c2_2; } } c2_0 -> c2_1; c2_1 ->"
      " c2_2; c2_2 -> c2_3; c2_2 -> c2_4; { rank=same; c2_2 -> c2_1;"
      " c2_1 -> c2_0; } { rank=same; c2_3 -> c2_0; c2_3 -> c2_1; c2_3"
      " -> c2_0; } { rank=same; c2_2 -> c2_1; c2_2 -> c2_0; } c2_0 ->"
      " c2_0 [label=\"e\"]; c2_4 -> c2_1; c2_3 -> c2_0; subgraph"
      " cluster_4 { c3_3; c3_4; c3_0; { rank=same; c3_3 -> c3_4; } }"
      " c3_0 -> c3_1; c3_1 -> c3_2; c3_2 -> c3_3; c3_4 -> c3_0; {"
      " rank=same; c3_2 -> c3_1; c3_2 -> c3_1; } { rank=same; c3_3 ->"
      " c3_4; } }");
  if (graph == NULL) {
    fputs("no room: no graph read\n", stderr);
    return 1;
  }
  agreseterrors();
  gvLayout(gvc, graph, "dot");
  if (agreseterrors() == 0) {
    fputs("no room: dot reported no error\n", stderr);
    return 1;
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  return 0;
}

/* Clusters that overlap once more, here into constraints on where nodes
 * stand from left to right that go round in a circle. Graphviz says so and
 * goes on to draw the edges of a layout that has no such places. */
static int constraints_in_a_circle(GVC_t *gvc) {
  Agraph_t *graph = agmemread(
      "digraph G10879 { n0; n1; n2; n3; n4; n5; n6; n7; n8; subgraph"
      " cluster_0 { n3; n7; { rank=sink; n3; n7; n3 -> n7; } subgraph"
      " cluster_2 { subgraph cluster_5 { n4; n5; } } subgraph"
      " cluster_3 { label=\"C3\"; n1; n2; { rank=same; n2; n1; n2 ->"
      " n1; } } n3 -> n5; n3 -> n5; } subgraph cluster_6 { n8; n8 ->"
      " n4 [constraint=false]; } subgraph cluster_1 { n0; } subgraph"
      " cluster_4 { label=\"C4\"; n6; } { rank=same; n3; n5; n4; n3 ->"
      " n5; } n8 -> n7 [tailport=w]; n3 -> n8; n8 -> n4; n5 -> n6"
      " [label=\"L4\", xlabel=\"X4\", headport=s]; n5 -> n6; n8 -> n0"
      " [xlabel=\"X6\"]; n5 -> n7; n3 -> n5 [sametail=t1]; n5 -> n3;"
      " n0 -> n0 [headport=e, sametail=t1]; n2 -> n6 [label=\"L13\","
      " tailport=e]; n2 -> n6 [weight=50]; n6 -> n0"
      " [constraint=false]; n6 -> n5; n1 -> n0; n1 -> n0; n1 -> n2"
      " [label=\"L19\", minlen=3]; n1 -> n2; n2 -> n1; }");
  if (graph == NULL) {
    fputs("a circle: no graph read\n", stderr);
    return 1;
  }
  agreseterrors();
  gvLayout(gvc, graph, "dot");
  if (agreseterrors() == 0) {
    fputs("a circle: dot reported no error\n", stderr);
    return 1;
  }
  for (Agnode_t *node = agfstnode(graph); node != NULL;
       node = agnxtnode(graph, node)) {
    for (Agedge_t *edge = agfstout(graph, node); edge != NULL;
         edge = agnxtout(graph, edge)) {
      if (ED_spl(edge) != NULL) {
        fputs("a circle: dot drew an edge of the layout it gave up\n", stderr);
        return 1;
      }
    }
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  return 0;
}

/* A component of a graph that sets pack is laid out by itself, and its
 * outermost clusters then have no cluster over them. newrank's search for
 * the cluster two nodes share read on through that nothing: under wasm, for
 * a node in no cluster and one in a cluster, it did not come back. */
static int no_cluster_over_a_cluster(GVC_t *gvc) {
  Agraph_t *graph = agmemread(
      "graph G5904 { newrank=true; pack=8; n0; n1; n2; n3; n4; n5;"
      " subgraph cluster_0 { n2 -- n1; } n4 -- n5 [label=\"L0\"];"
      " n0 -- n2; n0 -- n2; n1 -- n2;"
      " n4 -- n3 [tailport=e, headport=e]; }");
  if (graph == NULL) {
    fputs("no cluster over: no graph read\n", stderr);
    return 1;
  }
  agreseterrors();
  gvLayout(gvc, graph, "dot");
  if (agreseterrors() != 0) {
    fputs("no cluster over: dot reported an error\n", stderr);
    return 1;
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  return 0;
}

/* A cluster with no node is a component of its own for a graph that sets
 * pack, and newrank ranked its no nodes with a count that went below zero:
 * an assertion. */
static int a_component_with_no_node(GVC_t *gvc) {
  Agraph_t *graph = agmemread(
      "digraph G3286 { newrank=true; pack=8; n0; n1; n2; n3; n4;"
      " subgraph cluster_0 { n1; n2; n3; n4; }"
      " subgraph cluster_empty { } n2 -> n3 [dir=back]; n0 -> n4;"
      " n1 -> n3; n1 -> n3 [samehead=h1]; }");
  if (graph == NULL) {
    fputs("no node: no graph read\n", stderr);
    return 1;
  }
  agreseterrors();
  gvLayout(gvc, graph, "dot");
  if (agreseterrors() != 0) {
    fputs("no node: dot reported an error\n", stderr);
    return 1;
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  return 0;
}

/* Clusters that share nodes, with pack and newrank: a rank between two
 * others was left with no node, and dot, tying a rank to the next, asserted
 * that the next had one. */
static int a_rank_with_no_node(GVC_t *gvc) {
  Agraph_t *graph = agmemread(
      "digraph G3613 { newrank=true; compound=true; ordering=out; pack=8;"
      " node [shape=plaintext]; subgraph cluster_0 { n0; n1; n3; n5; n3;"
      " { rank=same; n3; n5; n3 -> n5; }"
      " n0 -> n2 [headport=w, weight=0, lhead=cluster_1];"
      " n0 -> n2 [lhead=cluster_0]; } subgraph cluster_1 { n2;"
      " n0 -> n1 [minlen=3]; n2 -> n1; } n4 -> n3 [minlen=3];"
      " n0 -> n1 [weight=0]; n1 -> n0 [ltail=cluster_0]; n2 -> n1; }");
  if (graph == NULL) {
    fputs("a rank with no node: no graph read\n", stderr);
    return 1;
  }
  agreseterrors();
  gvLayout(gvc, graph, "dot");
  if (agreseterrors() != 0) {
    fputs("a rank with no node: dot reported an error\n", stderr);
    return 1;
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  return 0;
}

/* nslimit and nslimit1 past a million, or infinite: dot read each as no
 * number, which is 0 to atof, and gave network simplex no iteration. Each
 * graph is laid out as it is with no limit. nslimit is read where the nodes
 * are placed and nslimit1 where they are ranked, by dot's older ranking and
 * by newrank: the node looked at is one that no iteration leaves elsewhere. */
static int a_limit_past_a_million_is_a_limit(GVC_t *gvc) {
  static const struct {
    const char *limit, *before, *rest, *node;
  } graphs[] = {
      {"nslimit", "", "a -> b; a -> c; b -> d; c -> d; d -> a;", "a"},
      {"nslimit1", "", "a -> b -> c -> d; a -> x -> d; a -> y -> d;", "y"},
      {"nslimit1", "newrank=true; ",
       "a -> b -> c -> d; a -> x -> d; a -> y -> d;", "y"},
  };
  static const char *const limits[] = {NULL, "10000000", "inf", "1e400"};
  for (size_t at = 0; at < sizeof(graphs) / sizeof(graphs[0]); at++) {
    pointf first = {0};
    for (size_t l = 0; l < sizeof(limits) / sizeof(limits[0]); l++) {
      char text[256];
      if (limits[l] == NULL) {
        snprintf(text, sizeof(text), "digraph { %s%s }", graphs[at].before,
                 graphs[at].rest);
      } else {
        snprintf(text, sizeof(text), "digraph { %s%s=\"%s\"; %s }",
                 graphs[at].before, graphs[at].limit, limits[l],
                 graphs[at].rest);
      }
      Agraph_t *graph = agmemread(text);
      if (graph == NULL) {
        fputs("a limit past a million: no graph read\n", stderr);
        return 1;
      }
      if (gvLayout(gvc, graph, "dot") != 0) {
        fputs("a limit past a million: no layout\n", stderr);
        return 1;
      }
      const pointf at_ = ND_coord(agnode(graph, (char *)graphs[at].node, 0));
      if (l == 0) {
        first = at_;
      } else if (at_.x != first.x || at_.y != first.y) {
        fprintf(stderr,
                "a limit past a million: %s is at %g,%g in %s, and at %g,%g"
                " with no limit\n",
                graphs[at].node, at_.x, at_.y, text, first.x, first.y);
        return 1;
      }
      gvFreeLayout(gvc, graph);
      agclose(graph);
    }
  }
  return 0;
}

/* A place past a million points: neato and fdp read it as no number, with an
 * error, and the pin was gone. A layout can be that large (a million points
 * is 13,889 inches), and neato reads one back in points. With inputscale=72
 * a place is in points and the node stays where it is put, and so it is for
 * a graph laid out already, which neato -n reads (Nop); a place past
 * seventy-two million points, or past a million inches, is still none. */
static int a_place_past_a_million_points_kept(GVC_t *gvc) {
  static const char *const engines[] = {"neato", "fdp"};
  for (size_t at = 0; at < sizeof(engines) / sizeof(engines[0]); at++) {
    Agraph_t *graph = agmemread(
        "graph { inputscale=72; a [pos=\"2000000,0!\"]; b [pos=\"0,0!\"];"
        " a -- b }");
    if (graph == NULL) {
      fputs("a place past a million: no graph read\n", stderr);
      return 1;
    }
    agreseterrors();
    const int failed = gvLayout(gvc, graph, engines[at]) != 0;
    const int errors = agreseterrors();
    const double apart = ND_coord(agnode(graph, "a", 0)).x -
                         ND_coord(agnode(graph, "b", 0)).x;
    if (failed || errors != 0 || fabs(apart - 2000000) > 1) {
      fprintf(stderr,
              "a place past a million: %s puts a %g points from b with %d"
              " errors, for 2000000 and none\n",
              engines[at], apart, errors);
      return 1;
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
  }
  {
    extern int Nop;
    Agraph_t *graph = agmemread(
        "graph { graph [bb=\"0,0,2000100,100\"];"
        " a [pos=\"27,18\", width=0.75, height=0.5];"
        " b [pos=\"2000000,18\", width=0.75, height=0.5]; a -- b; }");
    if (graph == NULL) {
      fputs("a place past a million: no graph read\n", stderr);
      return 1;
    }
    agreseterrors();
    Nop = 2;
    const int failed = gvLayout(gvc, graph, "neato") != 0;
    Nop = 0;
    const int errors = agreseterrors();
    const double apart = ND_coord(agnode(graph, "b", 0)).x -
                         ND_coord(agnode(graph, "a", 0)).x;
    if (failed || errors != 0 || fabs(apart - 1999973) > 1) {
      fprintf(stderr,
              "a place past a million: neato reads a graph laid out with b %g"
              " points from a and %d errors, for 1999973 and none\n",
              apart, errors);
      return 1;
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
  }
  static const char *const none[] = {
      "graph { inputscale=72; a [pos=\"80000000,0!\"]; b [pos=\"0,0!\"];"
      " a -- b }",
      "graph { a [pos=\"2000000,0!\"]; b [pos=\"0,0!\"]; a -- b }",
  };
  for (size_t at = 0; at < sizeof(none) / sizeof(none[0]); at++) {
    Agraph_t *graph = agmemread(none[at]);
    if (graph == NULL) {
      fputs("a place past a million: no graph read\n", stderr);
      return 1;
    }
    const agerrlevel_t said = agseterr(AGMAX);
    agreseterrors();
    gvLayout(gvc, graph, "neato");
    const int errors = agreseterrors();
    agseterr(said);
    const double apart = fabs(ND_coord(agnode(graph, "a", 0)).x -
                              ND_coord(agnode(graph, "b", 0)).x);
    if (errors == 0 || apart > 1000000) {
      fprintf(stderr,
              "a place past a million: %s keeps a %g points from b\n",
              none[at], apart);
      return 1;
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
  }
  return 0;
}

/* Graphviz read "inf", "nan", 1e300 and 1e-300 as the numbers they are, and
 * an integer of any size, and computed with them: an assertion that a result
 * was a number stopped the library, or an allocation of that size failed and
 * it read outside its memory. Each is laid out and written as if the
 * attribute were not set. */
static int a_number_that_is_none(GVC_t *gvc) {
  static const char *const graphs[] = {
      "digraph { a -> b [arrowsize=inf] }",
      "digraph { a -> b [arrowsize=nan] }",
      "digraph { a -> b [penwidth=inf] }",
      "digraph { a -> b [penwidth=nan] }",
      "digraph { a -> b [penwidth=\"-inf\"] }",
      "digraph { a [shape=polygon, skew=inf] }",
      "digraph { a [shape=polygon, distortion=nan] }",
      "digraph { ratio=2147483648; splines=ortho; a -> b }",
      "digraph { a -> b [arrowsize=\"1e-300\"] }",
      "digraph { a [fontsize=\"1e300\"]; a -> b }",
      "digraph { a [peripheries=2147483647] }",
      "digraph { subgraph cluster_a { a } b -> a [weight=2147483647] }",
  };
  for (size_t k = 0; k < sizeof(graphs) / sizeof(graphs[0]); k++) {
    Agraph_t *graph = agmemread(graphs[k]);
    if (graph == NULL) {
      fprintf(stderr, "a number that is none, graph %zu: no graph read\n", k);
      return 1;
    }
    char *data = NULL;
    size_t length = 0;
    agreseterrors();
    if (gvLayout(gvc, graph, "dot") != 0 ||
        gvRenderData(gvc, graph, "xdot", &data, &length) != 0 ||
        agreseterrors() != 0 || length == 0) {
      fprintf(stderr, "a number that is none, graph %zu: not drawn\n", k);
      return 1;
    }
    gvFreeRenderData(data);
    gvFreeLayout(gvc, graph);
    agclose(graph);
  }
  return 0;
}

/* neato and fdp place an edge's label by the middle of the node it is
 * beside, as ints, and asserted that the middle fitted one: a node four
 * thousand million inches high stopped the library. Each lays the graph
 * out. */
static int a_label_beside_a_node_past_an_int(GVC_t *gvc) {
  static const char *const engines[] = {"neato", "fdp"};
  for (size_t k = 0; k < sizeof(engines) / sizeof(engines[0]); k++) {
    Agraph_t *graph = agmemread(
        "digraph { n1 [height=4294967296]; n1 -> n0 [label=\"L\"]; }");
    if (graph == NULL) {
      fputs("a label beside a node past an int: no graph read\n", stderr);
      return 1;
    }
    if (gvLayout(gvc, graph, engines[k]) != 0) {
      fprintf(stderr, "a label beside a node past an int: no layout from %s\n",
              engines[k]);
      return 1;
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
  }
  return 0;
}

/* An integer attribute past what an int holds is unset, by a test on a long
 * that wasm32's long never met: the weight was the largest int, and dot,
 * adding weights up past an int, exited. The edge has the weight of one
 * that sets none. */
static int an_integer_past_an_int(GVC_t *gvc) {
  Agraph_t *graph = agmemread("digraph { a -> b [weight=4294967296]; }");
  if (graph == NULL) {
    fputs("an integer past an int: no graph read\n", stderr);
    return 1;
  }
  if (gvLayout(gvc, graph, "dot") != 0) {
    fputs("an integer past an int: no layout\n", stderr);
    return 1;
  }
  const Agedge_t *e = agfstout(graph, agfstnode(graph));
  if (e == NULL || ED_weight(e) != 1) {
    fprintf(stderr, "an integer past an int: the edge's weight is %d\n",
            e == NULL ? -1 : ED_weight(e));
    return 1;
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  return 0;
}

/* fdp took a K of 0, or less, for the length of its springs: no node then
 * had a place that is a number, and removing overlaps read outside its
 * arrays. Each node has a place, and no two the same. */
static int fdp_springs_of_no_length(GVC_t *gvc) {
  static const char *const graphs[] = {
      "digraph { K=0; a -> b; b -> c }",
      "digraph { K=\"-3\"; a -> b; b -> c }",
  };
  for (size_t k = 0; k < sizeof(graphs) / sizeof(graphs[0]); k++) {
    Agraph_t *graph = agmemread(graphs[k]);
    if (graph == NULL) {
      fprintf(stderr, "fdp, springs of no length, graph %zu: no graph read\n",
              k);
      return 1;
    }
    agreseterrors();
    int bad = gvLayout(gvc, graph, "fdp") != 0 || agreseterrors() != 0;
    for (Agnode_t *n = agfstnode(graph); !bad && n != NULL;
         n = agnxtnode(graph, n)) {
      if (!isfinite(ND_coord(n).x) || !isfinite(ND_coord(n).y)) {
        bad = 1;
      }
      for (Agnode_t *m = agnxtnode(graph, n); m != NULL;
           m = agnxtnode(graph, m)) {
        if (ND_coord(n).x == ND_coord(m).x && ND_coord(n).y == ND_coord(m).y) {
          bad = 1;
        }
      }
    }
    if (bad) {
      fprintf(stderr, "fdp, springs of no length, graph %zu: a node has no"
                      " place of its own\n", k);
      return 1;
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
  }
  return 0;
}

/* What sscanf and atof read, a node's margin, a place, a scale, a ratio:
 * "inf", "nan" and 1e300 were numbers there too, and neato and fdp asserted
 * or left the code they say cannot be left. Each graph is laid out, with a
 * node of a finite size. */
static int a_margin_that_is_none(GVC_t *gvc) {
  static const char *const cases[][2] = {
      {"neato", "digraph { scale=\"1e300\"; a -> b [label=\"L\"] }"},
      {"neato", "digraph { a [pos=\"inf,inf\"]; a -> b [label=\"L\"] }"},
      {"fdp", "digraph { ratio=\"1e-300\"; a -> b [label=\"L\"] }"},
      {"neato", "digraph { splines=polyline; a [margin=inf]; a -> b; a -> b }"},
      {"neato", "digraph { splines=polyline; a [margin=nan]; a -> b; a -> b }"},
      {"dot", "digraph { a [margin=inf]; a -> b }"},
      {"dot", "digraph { a [margin=\"0.1,inf\"]; a -> b }"},
      {"dot", "digraph { a [shape=record, label=\"x|y\", margin=inf]; a -> b }"},
  };
  for (size_t k = 0; k < sizeof(cases) / sizeof(cases[0]); k++) {
    Agraph_t *graph = agmemread(cases[k][1]);
    if (graph == NULL) {
      fprintf(stderr, "a margin that is none, graph %zu: no graph read\n", k);
      return 1;
    }
    /* neato may refuse a place it cannot read, and says so: that is an
     * answer. What it lays out has a node of a size. */
    const agerrlevel_t said = agseterr(AGMAX);
    const int refused = gvLayout(gvc, graph, cases[k][0]) != 0;
    agseterr(said);
    const Agnode_t *a = agfstnode(graph);
    if (!refused && (!isfinite(ND_width(a)) || !isfinite(ND_height(a)) ||
                     ND_width(a) > 10 || ND_height(a) > 10)) {
      fprintf(stderr, "a margin that is none, graph %zu: a node of no size\n",
              k);
      return 1;
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
  }
  return 0;
}

/* Between two nodes that touch, a polyline's clip at one node passed its
 * clip at the other, and the drawing got a size larger than what it was
 * allocated: fdp, placing a label on it, stopped in code it says is never
 * reached, and neato read outside the drawing. Each edge is drawn with four
 * points or more, and no error. */
static int a_polyline_between_nodes_that_touch(GVC_t *gvc) {
  static const char *const cases[][2] = {
      {"fdp", "digraph { splines=polyline; overlap=compress;"
              " n0 [shape=cylinder]; n0 -> n1; n1 -> n0 [xlabel=\"X\"]; }"},
      {"fdp", "digraph { splines=polyline; overlap=voronoi; n0 [shape=polygon];"
              " n1 [shape=cylinder]; n1 -> n0; n0 -> n1 [label=\"L\"]; }"},
      {"neato", "digraph { scale=0.0000001; splines=polyline; a -> b; b -> a }"},
  };
  for (size_t k = 0; k < sizeof(cases) / sizeof(cases[0]); k++) {
    Agraph_t *graph = agmemread(cases[k][1]);
    if (graph == NULL) {
      fprintf(stderr, "a polyline between nodes that touch, graph %zu: no"
                      " graph read\n", k);
      return 1;
    }
    const agerrlevel_t said = agseterr(AGERR);
    agreseterrors();
    int bad = gvLayout(gvc, graph, cases[k][0]) != 0 || agreseterrors() > AGWARN;
    agseterr(said);
    for (Agnode_t *n = agfstnode(graph); !bad && n != NULL;
         n = agnxtnode(graph, n)) {
      for (Agedge_t *e = agfstout(graph, n); e != NULL;
           e = agnxtout(graph, e)) {
        if (ED_spl(e) == NULL || ED_spl(e)->size == 0 ||
            ED_spl(e)->list[0].size < 4 || ED_spl(e)->list[0].size > 64) {
          bad = 1;
        }
      }
    }
    if (bad) {
      fprintf(stderr, "a polyline between nodes that touch, graph %zu: an"
                      " edge with no drawing of a size\n", k);
      return 1;
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
  }
  return 0;
}

/* neato, fdp and sfdp stored a count of dimensions past what an unsigned
 * short holds as 0 and laid out in arrays of no dimension; neato took a
 * maxiter below 0 for a reason to lay nothing out, every node on one point,
 * and a voro_margin below 0 for a box inside out. Each graph is laid out,
 * its two nodes apart. */
static int a_count_that_is_none(GVC_t *gvc) {
  static const char *const cases[][2] = {
      {"neato", "digraph { dimen=65536; a -> b }"},
      {"neato", "digraph { dim=65536; a -> b }"},
      {"fdp", "digraph { dim=65536; a -> b }"},
      {"sfdp", "digraph { dim=65536; a -> b }"},
      {"neato", "digraph { maxiter=\"-1\"; a -> b }"},
      {"neato", "digraph { voro_margin=\"-1\"; sep=65536; overlap=voronoi;"
                " a -> b [xlabel=\"X\"]; }"},
  };
  for (size_t k = 0; k < sizeof(cases) / sizeof(cases[0]); k++) {
    Agraph_t *graph = agmemread(cases[k][1]);
    if (graph == NULL) {
      fprintf(stderr, "a count that is none, graph %zu: no graph read\n", k);
      return 1;
    }
    agreseterrors();
    int bad = gvLayout(gvc, graph, cases[k][0]) != 0 || agreseterrors() != 0;
    const Agnode_t *a = agfstnode(graph);
    const Agnode_t *b = agnxtnode(graph, agfstnode(graph));
    if (!bad && (!isfinite(ND_coord(a).x) || !isfinite(ND_coord(b).y) ||
                 hypot(ND_coord(a).x - ND_coord(b).x,
                       ND_coord(a).y - ND_coord(b).y) < 10)) {
      bad = 1;
    }
    if (bad) {
      fprintf(stderr, "a count that is none, graph %zu: no layout, or the two"
                      " nodes on one point\n", k);
      return 1;
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
  }
  return 0;
}

/* An edge of minlen 65536 beside a labelled one: dot made a node for each
 * rank it crossed and did not come back. The edge is a thousand ranks long,
 * two thousand with the ranks a label doubles. */
static int an_edge_longer_than_any(GVC_t *gvc) {
  Agraph_t *graph = agmemread(
      "digraph { a -> b [label=\"L\"]; a -> b [minlen=65536]; }");
  if (graph == NULL) {
    fputs("an edge longer than any: no graph read\n", stderr);
    return 1;
  }
  agreseterrors();
  if (gvLayout(gvc, graph, "dot") != 0 || agreseterrors() != 0) {
    fputs("an edge longer than any: no layout\n", stderr);
    return 1;
  }
  const int ranks = ND_rank(agnode(graph, "b", 0)) - ND_rank(agnode(graph, "a", 0));
  gvFreeLayout(gvc, graph);
  agclose(graph);
  if (ranks != 2000) {
    fprintf(stderr, "an edge longer than any: %d ranks long\n", ranks);
    return 1;
  }
  return 0;
}

/* A graph that sets pack is laid out a component at a time, and each is
 * made ready as its turn comes. When one fails, the ones after it never
 * were, and freeing the layout read what dot keeps for an edge in an edge
 * that had none of it. */
static int a_packed_layout_given_up(GVC_t *gvc) {
  Agraph_t *graph = agmemread(
      "digraph F1085 { pack=8; subgraph cluster_0 { c0_1; c0_0;"
      " { rank=same; c0_1 -> c0_0; } } c0_0 -> c0_1; c0_2 -> c0_1;"
      " c0_0 -> c0_3;"
      " { rank=same; c0_3 -> c0_0; c0_3 -> c0_2; c0_3 -> c0_0; }"
      " subgraph cluster_1 { c1_0; c1_2; c1_1;"
      " { rank=same; c1_0 -> c1_2; } } c1_0 -> c1_1; c1_1 -> c1_2;"
      " c1_2 -> c1_3; c1_3 -> c1_4;"
      " { rank=same; c1_2 -> c1_0; c1_0 -> c1_2; c1_2 -> c1_0; }"
      " c1_1 -> c1_4; c1_1 -> c1_0 [constraint=false];"
      " c1_1 -> c1_2 [label=\"e\"]; subgraph cluster_0 { c0_3; } }");
  if (graph == NULL) {
    fputs("packed: no graph read\n", stderr);
    return 1;
  }
  int subgraphs = 0;
  for (Agraph_t *sub = agfstsubg(graph); sub != NULL; sub = agnxtsubg(sub)) {
    subgraphs++;
  }
  agreseterrors();
  gvLayout(gvc, graph, "dot");
  if (agreseterrors() == 0) {
    fputs("packed: dot reported no error\n", stderr);
    return 1;
  }
  gvFreeLayout(gvc, graph);
  for (Agraph_t *sub = agfstsubg(graph); sub != NULL; sub = agnxtsubg(sub)) {
    subgraphs--;
  }
  agclose(graph);
  if (subgraphs != 0) {
    fputs("packed: the layout left its components in the graph\n", stderr);
    return 1;
  }
  return 0;
}

/* The holes are of the sizes Graphviz asks for a node, a name and an edge,
 * so that the next graph's are put in them, in another order each time. With
 * fdp as Graphviz has it, the second layout is not the first. */
static int fdp_whatever_the_heap(GVC_t *gvc) {
  char *first = NULL;
  unsigned seed = 12345;
  for (int run = 0; run < 40; run++) {
    void *held[40];
    for (int k = 0; k < run; k++) {
      seed = seed * 1103515245u + 12345u;
      held[k] = malloc(8 + (seed >> 16) % 72);
    }
    for (int k = 0; k < run; k += 2) {
      free(held[k]);
    }
    Agraph_t *graph = agmemread(
        "digraph G105 { n0; n1; n2; n3 [shape=box]; n0 -> n2;"
        " { rank=same; n2 -> n2 [label=\"flat\"]; }"
        " subgraph cluster_0_3 { n0; n3; }"
        " n2 -> n3; n1 -> n2; n0 -> n1; n3 -> n1; }");
    char *data = NULL;
    size_t length = 0;
    if (graph == NULL || gvLayout(gvc, graph, "fdp") != 0 ||
        gvRenderData(gvc, graph, "plain", &data, &length) != 0) {
      fputs("fdp: no layout\n", stderr);
      return 1;
    }
    if (first == NULL) {
      first = strdup(data);
    } else if (strcmp(first, data) != 0) {
      fprintf(stderr, "fdp: layout %d of one graph is not the first:\n%s%s",
              run + 1, first, data);
      return 1;
    }
    gvFreeRenderData(data);
    gvFreeLayout(gvc, graph);
    agclose(graph);
    for (int k = 1; k < run; k += 2) {
      free(held[k]);
    }
  }
  free(first);
  return 0;
}

/* Both engines draw from rand() before anything seeds it: sfdp for the order
 * it coarsens the nodes in, neato's mode=hier for its pivots. As Graphviz has
 * them the second layout is not the first. */
static int one_drawing_however_many_layouts(GVC_t *gvc) {
  static const char *const engines[][2] = {{"sfdp", ""}, {"neato", "hier"}};
  for (size_t e = 0; e < sizeof(engines) / sizeof(engines[0]); e++) {
    char *first = NULL;
    for (int run = 0; run < 3; run++) {
      Agraph_t *graph = agmemread(
          "graph S { a -- b -- c -- d -- a; b -- d; e -- a; e -- f; f -- g;"
          " g -- e }");
      char *data = NULL;
      size_t length = 0;
      if (graph == NULL ||
          agattr_text(graph, AGRAPH, "mode", (char *)engines[e][1]) == NULL ||
          gvLayout(gvc, graph, engines[e][0]) != 0 ||
          gvRenderData(gvc, graph, "plain", &data, &length) != 0) {
        fprintf(stderr, "%s: no layout\n", engines[e][0]);
        return 1;
      }
      if (first == NULL) {
        first = strdup(data);
      } else if (strcmp(first, data) != 0) {
        fprintf(stderr, "%s: layout %d of one graph is not the first:\n%s%s",
                engines[e][0], run + 1, first, data);
        return 1;
      }
      gvFreeRenderData(data);
      gvFreeLayout(gvc, graph);
      agclose(graph);
    }
    free(first);
  }
  return 0;
}

/* A subgraph laid out by itself, with a label of its own, is where dot freed
 * the label and Graphviz freed it again. Two of them, of one root, both laid
 * out before either is freed, and all of it again: what the second free did
 * to the allocator stops a later round, by the third as Graphviz has it. */
static int labelled_subgraphs_laid_out(GVC_t *gvc) {
  for (int round = 0; round < 8; round++) {
    Agraph_t *graph = agmemread(
        "digraph R { subgraph a { label=\"the a\"; a1 -> a2 }"
        " subgraph b { label=\"the b\"; b1 -> b2 } }");
    if (graph == NULL) {
      fputs("labelled subgraphs: no graph read\n", stderr);
      return 1;
    }
    Agraph_t *a = agsubg(graph, "a", 0);
    Agraph_t *b = agsubg(graph, "b", 0);
    agreseterrors();
    if (a == NULL || b == NULL || gvLayout(gvc, a, "dot") != 0 ||
        gvLayout(gvc, b, "dot") != 0 || agreseterrors() != 0) {
      fprintf(stderr, "labelled subgraphs: no layout in round %d\n", round);
      return 1;
    }
    gvFreeLayout(gvc, a);
    gvFreeLayout(gvc, b);
    agclose(graph);
  }
  return 0;
}

/* smoke.sh links free through this: a block is overwritten before it is
 * freed, so that what reads through a pointer to it afterwards reads this
 * and not what the block still held. While freed_is_kept is set the block is
 * not given back at all: the allocator hands a freed block out again, filled
 * anew, to the next that asks for its size, and the read then finds that. */
void __real_free(void *block);
size_t malloc_usable_size(void *block);
void *__real_realloc(void *block, size_t size);
static int freed_is_kept;
/* The blocks handed out and not freed: smoke.sh links malloc, calloc and
 * aligned_alloc through the three below as well, to count them. */
static long blocks_live;
void __wrap_free(void *block) {
  if (block != NULL) {
    blocks_live--;
    memset(block, 0xA5, malloc_usable_size(block));
  }
  if (!freed_is_kept) {
    __real_free(block);
  }
}

/* realloc too, while freed_is_kept is set: a block that grows is moved every
 * time, and the one it leaves is overwritten and kept. */
void *__wrap_realloc(void *block, size_t size) {
  if (!freed_is_kept || block == NULL || size == 0) {
    void *const got = __real_realloc(block, size);
    if (block == NULL && got != NULL) {
      blocks_live++;
    } else if (block != NULL && got == NULL && size == 0) {
      blocks_live--;
    }
    return got;
  }
  void *moved = malloc(size);
  if (moved == NULL) {
    return NULL;
  }
  blocks_live--;
  const size_t held = malloc_usable_size(block);
  memcpy(moved, block, held < size ? held : size);
  memset(block, 0xA5, held);
  return moved;
}

void *__real_malloc(size_t size);
void *__wrap_malloc(size_t size) {
  void *const block = __real_malloc(size);
  blocks_live += block != NULL;
  return block;
}

void *__real_calloc(size_t count, size_t size);
void *__wrap_calloc(size_t count, size_t size) {
  void *const block = __real_calloc(count, size);
  blocks_live += block != NULL;
  return block;
}

void *__real_aligned_alloc(size_t alignment, size_t size);
void *__wrap_aligned_alloc(size_t alignment, size_t size) {
  void *const block = __real_aligned_alloc(alignment, size);
  blocks_live += block != NULL;
  return block;
}

/* Clusters that share nodes: one takes them, and the other is left with a
 * rank that has none of its own. dot took whatever stood first at that
 * rank's place for the cluster's leader there, another cluster's stand-in
 * among them, and read through it after it was freed: in the third graph the
 * rank still holds one node, and it is a sibling's stand-in. Whether dot
 * reports an error for such a graph is its own business: the layouts end,
 * and the process goes on. */
static int clusters_sharing_nodes_laid_out(GVC_t *gvc) {
  static const char *const graphs[] = {
      "digraph F { n1 -> n5; n7 -> n5; n1 -> n6; n0 -> n4;"
      " subgraph cluster_0 { n7; n1; n6; } subgraph cluster_1 { n4; n6; n5; }"
      " subgraph cluster_2 { n6; n3; } subgraph cluster_3 { n2; n4; n5; }"
      " { rank=same; n2 -> n7 [label=\"flat\"]; } }",
      "graph G19 { concentrate=true; node [shape=record];"
      " n0; n1; n2; n3; n4; n5; n6; n7;"
      " subgraph cluster_1 { n0; n1; n2; n6; }"
      " subgraph cluster_0 { n3; n4; n5; n7;"
      " { rank=same; n4; n7; n3; n4 -- n7; }"
      " n7 -- n5 [sametail=t1]; n7 -- n5 [constraint=false, minlen=3]; }"
      " { rank=same; n1; n2; n1 -- n2; n2 -- n1; }"
      " n7 -- n5 [minlen=0]; n5 -- n7; n1 -- n5; n4 -- n5 [weight=50];"
      " n4 -- n5; n4 -- n5 [constraint=false]; n1 -- n5 [weight=0]; }",
      "graph G316 { splines=ortho; n0; n1; n2; n3; n4; n5; n6; n7;"
      " n8; subgraph cluster_0 { n2; n4; n8; subgraph cluster_4 { n7;"
      " subgraph cluster_5 { n5; } } } subgraph cluster_6 { } subgraph"
      " cluster_1 { label=\"C1\"; n0; n3; { rank=max; n0; n3; n0 -- n3;"
      " } n3 -- n4; n3 -- n2; } subgraph cluster_2 { label=\"C2\"; n1;"
      " subgraph cluster_3 { n6; } } { rank=same; n0; n7; } n3 -- n4;"
      " n3 -- n4 [headport=e]; n8 -- n6 [tailport=w, minlen=0]; n5 --"
      " n7 [minlen=3]; n5 -- n7 [headport=e]; n8 -- n6 [label=\"L6\"];"
      " n0 -- n3 [xlabel=\"X7\"]; n5 -- n7 [constraint=false, minlen=3];"
      " n8 -- n7; n5 -- n5; n3 -- n2 [tailport=w, minlen=2]; n3 -- n0;"
      " n3 -- n0; n3 -- n0 [label=\"L15\"]; n7 -- n6 [label=\"L16\"]; n6"
      " -- n7; n2 -- n4 [headport=e]; n0 -- n1; n8 -- n6; n4 -- n0; }",
  };
  for (size_t k = 0; k < sizeof(graphs) / sizeof(graphs[0]); k++) {
    Agraph_t *graph = agmemread(graphs[k]);
    if (graph == NULL) {
      fprintf(stderr, "shared nodes, graph %zu: no graph read\n", k);
      return 1;
    }
    freed_is_kept = 1;
    for (int round = 0; round < 3; round++) {
      gvLayout(gvc, graph, "dot");
      gvFreeLayout(gvc, graph);
    }
    freed_is_kept = 0;
    agclose(graph);
  }
  agreseterrors();
  return 0;
}

/* Clusters that share nodes make components that share nodes, for a graph
 * that sets pack, and a node is ranked once for each. newrank left a node
 * the set and the stand-in it had in the component before, the stand-in
 * freed with that component's constraints, and read through it. The freed
 * blocks are kept, as above, so that the read finds them overwritten. */
static int a_node_in_two_components(GVC_t *gvc) {
  Agraph_t *graph = agmemread(
      "digraph { newrank=true; pack=8;"
      " subgraph cluster_a { m; n; }"
      " subgraph cluster_b { n; k; n -> k; }"
      " { rank=same; m; n; } }");
  if (graph == NULL) {
    fputs("two components: no graph read\n", stderr);
    return 1;
  }
  agreseterrors();
  freed_is_kept = 1;
  gvLayout(gvc, graph, "dot");
  freed_is_kept = 0;
  if (agreseterrors() != 0) {
    fputs("two components: dot reported an error\n", stderr);
    return 1;
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  return 0;
}

/* The same components share edges, and with concentrate an edge kept the
 * mark of one merged away that the component before gave it: the next one
 * made it a chain, and whatever follows a chain back to its edge read on
 * through NULL, which here is no trap: the splines found no edge at the
 * chain's end, and the layout was an error. */
static int an_edge_in_two_components(GVC_t *gvc) {
  Agraph_t *graph = agmemread(
      "digraph G873 { concentrate=true; pack=8; searchsize=3;"
      " subgraph cluster_0 { n1; n5; n6;"
      " subgraph cluster_5 { n7; n2 -> n1 [minlen=2, sametail=t1]; }"
      " n6 -> n7; }"
      " subgraph cluster_6 { label=\"C6\"; }"
      " subgraph cluster_1 { n0; n6; n2 -> n0 [weight=0]; }"
      " subgraph cluster_4 { label=\"C4\"; n4; }"
      " subgraph cluster_3 { label=\"C3\"; n2; n3; n1;"
      " { rank=same; n1; n2; n1 -> n2; }"
      " n7 -> n6 [headport=w, sametail=t1]; }"
      " subgraph cluster_2 { n0 -> n0; }"
      " n6 -> n7; n6 -> n7 [tailport=s]; n0 -> n1; n0 -> n2;"
      " n0 -> n1 [headport=w, constraint=false, dir=none];"
      " n7 -> n6 [constraint=false]; n0 -> n0; }");
  if (graph == NULL) {
    fputs("an edge in two components: no graph read\n", stderr);
    return 1;
  }
  agreseterrors();
  gvLayout(gvc, graph, "dot");
  if (agreseterrors() != 0) {
    fputs("an edge in two components: dot reported an error\n", stderr);
    return 1;
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  return 0;
}

/* Two edges with the same port between two nodes side by side in a rank:
 * concentrate merged them in the layout of the two nodes that draws them,
 * and the second was copied a spline that layout never made. */
static int flat_edges_with_ports_concentrated(GVC_t *gvc) {
  Agraph_t *graph = agmemread(
      "digraph { concentrate=true; { rank=same; a; b; }"
      " a -> b [tailport=n]; a -> b [tailport=n]; }");
  if (graph == NULL) {
    fputs("flat edges with ports: no graph read\n", stderr);
    return 1;
  }
  agreseterrors();
  gvLayout(gvc, graph, "dot");
  if (agreseterrors() != 0) {
    fputs("flat edges with ports: dot reported an error\n", stderr);
    return 1;
  }
  for (Agnode_t *node = agfstnode(graph); node != NULL;
       node = agnxtnode(graph, node)) {
    for (Agedge_t *edge = agfstout(graph, node); edge != NULL;
         edge = agnxtout(graph, edge)) {
      if (ED_spl(edge) == NULL || ED_spl(edge)->size != 1 ||
          ED_spl(edge)->list[0].size != 4) {
        fputs("flat edges with ports: an edge is not one curve\n", stderr);
        return 1;
      }
    }
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  return 0;
}

/* A rank set takes n2 from the inner cluster after the cluster was ranked,
 * and n1, left in it, stands a rank below the ranks the cluster kept: the
 * cluster's leader for that rank was read where there is none. */
static int a_node_below_its_cluster(GVC_t *gvc) {
  Agraph_t *graph = agmemread(
      "digraph G360 { concentrate=true; n0; n1; n2;"
      " subgraph cluster_0 { n0; subgraph cluster_1 { n1; n2; n2; } }"
      " { rank=same; n0; n2; n0 -> n2; }"
      " n2 -> n1 [minlen=3]; n1 -> n1; n1 -> n1 [headport=s]; }");
  if (graph == NULL) {
    fputs("a node below its cluster: no graph read\n", stderr);
    return 1;
  }
  agreseterrors();
  gvLayout(gvc, graph, "dot");
  if (agreseterrors() != 0) {
    fputs("a node below its cluster: dot reported an error\n", stderr);
    return 1;
  }
  Agraph_t *inner = agsubg(agsubg(graph, "cluster_0", 0), "cluster_1", 0);
  Agnode_t *n1 = agnode(graph, "n1", 0);
  if (inner == NULL || n1 == NULL || GD_minrank(inner) != ND_rank(n1) ||
      GD_maxrank(inner) != ND_rank(n1)) {
    fputs("a node below its cluster: the cluster's ranks are not its node's\n",
          stderr);
    return 1;
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  return 0;
}

/* cluster_2's two nodes are cluster_1's too, and newrank, which gives a node
 * to the first of two such clusters, kept cluster_2 with no node and ranks
 * from INT_MAX to -1: an assertion in merge_ranks. */
static int a_cluster_emptied_by_another(GVC_t *gvc) {
  Agraph_t *graph = agmemread(
      "digraph G6783 { newrank=true; compound=true; remincross=false;"
      " n0; n1; n2; n3; n4;"
      " subgraph cluster_0 { n1; n4;"
      " subgraph cluster_1 { label=\"C1\"; n2; n3; n1;"
      " n3 -> n0 [constraint=false, ltail=cluster_0]; }"
      " subgraph cluster_2 { n0; n0 -> n3 [ltail=cluster_0];"
      " n0 -> n3 [lhead=cluster_2]; } }"
      " subgraph cluster_empty { }"
      " n0 -> n3 [constraint=false]; n0 -> n3 [dir=none]; }");
  if (graph == NULL) {
    fputs("a cluster emptied by another: no graph read\n", stderr);
    return 1;
  }
  agreseterrors();
  gvLayout(gvc, graph, "dot");
  if (agreseterrors() != 0) {
    fputs("a cluster emptied by another: dot reported an error\n", stderr);
    return 1;
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  return 0;
}

/* ordering=in makes an edge of its own from n0 to n2, which the order
 * flat_reorder settles on runs against: reversed as an edge of the graph
 * would be, it stayed among n0's edges and the splines lost n2 -> n0 to it. */
static int an_ordering_edge_turned_round(GVC_t *gvc) {
  Agraph_t *graph = agmemread(
      "digraph G2812 { ordering=in; rankdir=LR;"
      " subgraph cluster_0 { n0 -> n4; n0 -> n3; }"
      " { rank=same; n1; n2; }"
      " n3 -> n5; n2 -> n4; n2 -> n0; n5 -> n1; }");
  if (graph == NULL) {
    fputs("an ordering edge turned round: no graph read\n", stderr);
    return 1;
  }
  agreseterrors();
  gvLayout(gvc, graph, "dot");
  if (agreseterrors() != 0) {
    fputs("an ordering edge turned round: dot reported an error\n", stderr);
    return 1;
  }
  Agnode_t *n2 = agnode(graph, "n2", 0);
  Agnode_t *n0 = agnode(graph, "n0", 0);
  Agedge_t *edge = n2 != NULL && n0 != NULL ? agedge(graph, n2, n0, NULL, 0)
                                            : NULL;
  if (edge == NULL || ED_spl(edge) == NULL) {
    fputs("an ordering edge turned round: n2 -> n0 is not drawn\n", stderr);
    return 1;
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  return 0;
}

/* The cells ortho routes round stand in each node's ND_alg, and stayed there
 * after ortho freed them. A graph that sets pack is laid out a component at
 * a time, and clusters that share nodes make components that share them: the
 * next component took such a node for the stand-in of a flat edge's label,
 * which is what a set ND_alg means to dot, and read the edge through it. The
 * freed blocks are kept, as above, so that the read finds them overwritten.
 * A node in two clusters is an error dot reports and goes on from.
 *
 * ortho frees the maze in a second place: mkMaze does, when it cannot
 * partition it, and the edges go without a route, which is an error dot
 * reports. No graph tried has a node's ND_alg read after that, so the last
 * graph, one mkMaze gives up on, is asked what its nodes hold: a cell
 * before, nothing now. */
static int ortho_cells_forgotten(GVC_t *gvc) {
  static const char *const graphs[] = {
      "digraph G6666 { splines=ortho; pack=8; node"
      " [shape=point]; n0; n1; n2; n3; subgraph cluster_1 {"
      " label=\"C1\"; n3; } subgraph cluster_2 { n0 -> n3"
      " [constraint=false]; } subgraph cluster_0 { n2 -> n1; }"
      " n2 -> n0 [tailport=s]; n3 -> n2 [label=\"L1\","
      " headport=e]; n2 -> n3 [label=\"L2\", sametail=t1]; n0 ->"
      " n3; n1 -> n3 [tailport=w, headport=w]; n2 -> n1"
      " [minlen=2]; }",
      "digraph G2377 { ordering=out; pack=8; splines=ortho;"
      " subgraph cluster_0 { n4 -> n2 [label=\"L\"]; n4 -> n0"
      " [label=\"L\", sametail=t1]; n4; } subgraph cluster_1 {"
      " n1; subgraph cluster_2 { n3 -> n5 [dir=both]; n1 -> n6;"
      " } } subgraph cluster_3 { n4 -> n2 [constraint=false];"
      " n5; n1; subgraph cluster_4 { n4; n4 -> n0; subgraph"
      " cluster_5 { n4 -> n1; n3; n6 -> n5 [label=\"L\"]; } } {"
      " rank=same; n3; n6; } } n0 -> n1; n4 -> n6; n3 -> n5"
      " [minlen=0, constraint=false, label=\"L\"]; n5 -> n3; n0"
      " -> n2; n3 -> n1; n5 -> n6; n1 -> n4 [minlen=2]; }",
      "digraph G403 { ordering=out; newrank=true; pack=8;"
      " rankdir=LR; splines=ortho; subgraph cluster_0 { n0 ->"
      " n4; n3 -> n1; } subgraph cluster_1 { subgraph cluster_2"
      " { n1 -> n3 [headport=w, weight=5]; n0; { rank=same; n5;"
      " n0; } } } subgraph cluster_3 { n0; subgraph cluster_4 {"
      " subgraph cluster_5 { n1; n4; } { rank=same; n0; n4; } }"
      " } n1 -> n4 [minlen=0, xlabel=\"X\"]; n2 -> n5"
      " [label=\"L\"]; n2 -> n5; }",
  };
  for (size_t k = 0; k < sizeof(graphs) / sizeof(graphs[0]); k++) {
    Agraph_t *graph = agmemread(graphs[k]);
    if (graph == NULL) {
      fprintf(stderr, "ortho's cells, graph %zu: no graph read\n", k);
      return 1;
    }
    freed_is_kept = 1;
    gvLayout(gvc, graph, "dot");
    freed_is_kept = 0;
    gvFreeLayout(gvc, graph);
    agclose(graph);
  }
  agreseterrors();
  Agraph_t *graph = agmemread(
      "digraph O6030 { splines=ortho; pack=8; packmode=array_u;"
      " subgraph cluster_0 { n1 -> n3; n1 -> n1 [label=\"L1\"]; n2;"
      " n3; n0; { rank=same; n2; n1; } } n3 -> n1 [tailport=s,"
      " headport=s]; n1 -> n2 [constraint=false]; n3 -> n3;"
      " { rank=same; n2; n1; } }");
  if (graph == NULL) {
    fputs("ortho's cells, no maze: no graph read\n", stderr);
    return 1;
  }
  gvLayout(gvc, graph, "dot");
  if (agreseterrors() == 0) {
    fputs("ortho's cells, no maze: dot reported no error\n", stderr);
    return 1;
  }
  int held = 0;
  for (Agnode_t *n = agfstnode(graph); n != NULL; n = agnxtnode(graph, n)) {
    if (AGDATA(n) != NULL && ND_alg(n) != NULL) {
      held++;
    }
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  if (held != 0) {
    fprintf(stderr, "ortho's cells, no maze: %d nodes hold a freed cell\n",
            held);
    return 1;
  }
  return 0;
}

/* An empty cluster is, to a graph that sets pack, a component with no node.
 * ortho could make no maze of it, and dot gave the whole layout up without
 * reporting an error: the nodes of the components after it had nothing of a
 * layout, and a render read past them. There is nothing to route in it, and
 * the graph is laid out as it is without splines=ortho. */
static int ortho_given_no_node(GVC_t *gvc) {
  Agraph_t *graph = agmemread("digraph E { splines=ortho; pack=8; a -> b;"
                              " subgraph cluster_0 { } }");
  if (graph == NULL) {
    fputs("ortho, no node: no graph read\n", stderr);
    return 1;
  }
  agreseterrors();
  gvLayout(gvc, graph, "dot");
  int failed = agreseterrors() != 0;
  int bare = 0;
  for (Agnode_t *n = agfstnode(graph); n != NULL; n = agnxtnode(graph, n)) {
    if (aggetrec(n, "Agnodeinfo_t", 0) == NULL) {
      bare++;
    }
  }
  Agedge_t *e = agedge(graph, agnode(graph, "a", 0), agnode(graph, "b", 0),
                       NULL, 0);
  int routed = bare == 0 && e != NULL && ED_spl(e) != NULL;
  gvFreeLayout(gvc, graph);
  agclose(graph);
  if (failed || bare != 0 || !routed) {
    fprintf(stderr,
            "ortho, no node: error %d, %d nodes with no layout, edge routed"
            " %d\n",
            failed, bare, routed);
    return 1;
  }
  return 0;
}

/* Whether a point is on a node, with the room an arrowhead takes. */
static int on_node(pointf p, Agnode_t *n) {
  const double room = 15;
  return fabs(p.x - ND_coord(n).x) <= ND_xsize(n) / 2 + room &&
         fabs(p.y - ND_coord(n).y) <= ND_ysize(n) / 2 + room;
}

/* twopi and circo set nodes round circles, and the sides of two nodes' boxes
 * are then often a rounding apart. ortho's partition takes sides that close
 * for one and its maze does not: the cells did not fit together, and ortho
 * stopped on an assertion, read through a null, or routed an edge between
 * points on neither of its nodes. Each graph must be laid out with no error
 * and every edge routed from one of its nodes to the other. */
static int ortho_round_a_circle(GVC_t *gvc) {
  static const struct {
    const char *engine;
    const char *graph;
  } cases[] = {
      {"twopi", "digraph { splines=ortho; a -> b; b -> b }"},
      {"circo", "digraph { splines=ortho; a -> b; b -> c; c -> a }"},
      {"circo", "digraph G115 { splines=ortho; n5 -> n1; n1 -> n4; n6 -> n6;"
                " n2 -> n0; n0 -> n1; n2 -> n0 [weight=5]; n2 -> n6; }"},
      {"twopi", "digraph G1 { splines=ortho; n2; n1; n4 -> n3 [tailport=s];"
                " n4 -> n5 [dir=both]; n5 -> n3; n5 -> n3; n3 -> n0"
                " [tailport=s]; n4 -> n5; n2 -> n0; n3 -> n5; }"},
      /* sides one binary step over C_EPS apart, which the partition's
       * comparisons round away */
      {"nop", "digraph { splines=ortho; notranslate=true; a [pos=\"290,280\"];"
              " b [pos=\"290.0000001,420\"]; a -> b }"},
  };
  for (size_t k = 0; k < sizeof(cases) / sizeof(cases[0]); k++) {
    Agraph_t *graph = agmemread(cases[k].graph);
    if (graph == NULL) {
      fprintf(stderr, "ortho round a circle, graph %zu: no graph read\n", k);
      return 1;
    }
    agreseterrors();
    gvLayout(gvc, graph, cases[k].engine);
    int failed = agreseterrors() != 0;
    int astray = 0;
    for (Agnode_t *n = agfstnode(graph); n != NULL; n = agnxtnode(graph, n)) {
      for (Agedge_t *e = agfstout(graph, n); e != NULL;
           e = agnxtout(graph, e)) {
        if (ED_spl(e) == NULL || ED_spl(e)->size == 0) {
          astray++;
          continue;
        }
        const bezier first = ED_spl(e)->list[0];
        const bezier last = ED_spl(e)->list[ED_spl(e)->size - 1];
        const pointf from = first.list[0];
        const pointf to = last.list[last.size - 1];
        if (!(on_node(from, agtail(e)) && on_node(to, aghead(e))) &&
            !(on_node(from, aghead(e)) && on_node(to, agtail(e)))) {
          astray++;
        }
      }
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
    if (failed || astray != 0) {
      fprintf(stderr,
              "ortho round a circle, graph %zu: error %d, %d edges not routed"
              " between their nodes\n",
              k, failed, astray);
      return 1;
    }
  }
  return 0;
}

/* Of nodes that overlap, ortho's partition can return rectangles that are no
 * partition, and the maze made of them has a side with a cell on one hand
 * only: ortho stopped on its assertion of that. There is no maze to route
 * in, which neato answers by drawing every edge straight. */
static int ortho_given_no_whole_maze(GVC_t *gvc) {
  Agraph_t *graph = agmemread(
      "digraph O { splines=ortho; sep=0; node [shape=box, fixedsize=true,"
      " width=0.75, height=0.5]; n3 [pos=\"0.36111,1.2639!\"];"
      " n0 [pos=\"0.48611,0!\"]; n1 [pos=\"0.34722,0.25!\"];"
      " n2 [pos=\"2.0556,0.25!\"]; n1 -> n3; n3 -> n1; n1 -> n2; }");
  if (graph == NULL) {
    fputs("ortho, no whole maze: no graph read\n", stderr);
    return 1;
  }
  agreseterrors();
  gvLayout(gvc, graph, "neato");
  int failed = agreseterrors() != 0;
  int drawn = 0;
  for (Agnode_t *n = agfstnode(graph); n != NULL; n = agnxtnode(graph, n)) {
    for (Agedge_t *e = agfstout(graph, n); e != NULL; e = agnxtout(graph, e)) {
      if (ED_spl(e) != NULL && ED_spl(e)->size != 0) {
        drawn++;
      }
    }
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  if (failed || drawn != 3) {
    fprintf(stderr, "ortho, no whole maze: error %d, %d of 3 edges drawn\n",
            failed, drawn);
    return 1;
  }
  return 0;
}

/* fdp gives a layout up for a node in two clusters, neither inside the
 * other, but found the node only part of the way through, with clusters
 * laid out and freed that the node still pointed into: it read a freed node,
 * read through a null, or stopped on an assertion. Each graph must end in
 * the error and nothing else, with every freed block kept and overwritten. */
static int fdp_clusters_that_do_not_nest(GVC_t *gvc) {
  static const char *const graphs[] = {
      "digraph G112 { ordering=in; concentrate=true; subgraph"
      " cluster_0 { n6 -> n4 [minlen=2]; n1 -> n6 [label=\"L\","
      " tailport=s, minlen=2]; n6 -> n1 [label=\"L\", minlen=2];"
      " subgraph cluster_1 { n5 -> n7; n7; n7 -> n6; { rank=same; n0;"
      " n2; } } } subgraph cluster_2 { n4 -> n4 [label=\"L\"]; n1; } n0"
      " -> n6; n6 -> n1; n7 -> n0 [label=\"L\"]; }",
      "digraph G1150 { subgraph cluster_0 { n4 -> n1; } subgraph"
      " cluster_1 { n3 -> n5; subgraph cluster_2 { n4 -> n2"
      " [sametail=t1]; subgraph cluster_3 { n4 -> n4 [minlen=0]; } } }"
      " n4 -> n2 [label=\"L\", sametail=t1]; n1 -> n1 [minlen=2]; n4 ->"
      " n4; n5 -> n2; n5 -> n3; n2 -> n3; n1 -> n5; n5 -> n4; n2 ->"
      " n5; }",
      "digraph G1212 { subgraph cluster_0 { } subgraph cluster_1 { n5"
      " -> n3 [dir=both]; n5; n5 -> n0 [xlabel=\"X\", tailport=s];"
      " subgraph cluster_2 { } { rank=same; n0; n5; } } subgraph"
      " cluster_3 { n1; subgraph cluster_4 { n0 -> n1 [label=\"L\","
      " headport=w]; subgraph cluster_5 { n5; n3 -> n1 [tailport=s];"
      " n3; } } } n2 [ordering=in]; n2 -> n6 [xlabel=\"X\"]; n1 -> n8"
      " [constraint=false, xlabel=\"X\"]; n3 -> n8; n0 -> n7; n2 -> n2"
      " [minlen=0]; n5 -> n7; n6 -> n5 [minlen=0, weight=5]; n8 -> n8"
      " [xlabel=\"X\"]; n2 -> n1; n3 -> n0; }",
  };
  for (size_t k = 0; k < sizeof(graphs) / sizeof(graphs[0]); k++) {
    Agraph_t *graph = agmemread(graphs[k]);
    if (graph == NULL) {
      fprintf(stderr, "fdp, clusters that do not nest, graph %zu: no graph"
                      " read\n", k);
      return 1;
    }
    agreseterrors();
    freed_is_kept = 1;
    gvLayout(gvc, graph, "fdp");
    freed_is_kept = 0;
    int failed = agreseterrors() != 0;
    gvFreeLayout(gvc, graph);
    agclose(graph);
    if (!failed) {
      fprintf(stderr, "fdp, clusters that do not nest, graph %zu: fdp"
                      " reported no error\n", k);
      return 1;
    }
  }
  return 0;
}

/* A graph that sets pack is laid out a component at a time, and clusters
 * that share nodes make components that share edges. newrank left each edge
 * marked as the component before had dealt with it: dot stopped on an
 * assertion about its constraints on the first graph, and on the second took
 * an edge for its own stand-in and did not end. Each must be laid out with
 * every edge drawn. That a node is in two clusters is an error dot reports
 * and goes on from. */
static int newrank_components_sharing_edges(GVC_t *gvc) {
  static const char *const graphs[] = {
      "digraph G395 { pack=8; newrank=true; splines=false; subgraph"
      " cluster_0 { subgraph cluster_1 { n2 -> n7; } } subgraph cluster_2"
      " { n6; n5; n7 -> n2 [minlen=2]; subgraph cluster_3 { n7 -> n6;"
      " subgraph cluster_4 { n4 -> n5 [label=\"L\", dir=both,"
      " headport=w]; n7 -> n7; n6 -> n6 [minlen=0, dir=both]; } } }"
      " n2 -> n7; n3 -> n6; n7 -> n7; }",
      "digraph G2674 { pack=8; ordering=out; newrank=true; splines=line;"
      " subgraph cluster_0 { n3; n0; n1 -> n1; } subgraph cluster_1 { n2;"
      " { rank=same; n1; n0; } } subgraph cluster_2 { n1 -> n3"
      " [minlen=0]; } { rank=same; n4; n3; } n1 -> n2 [constraint=false];"
      " n1 -> n1 [tailport=s]; n0 -> n1 [xlabel=\"X\"]; n2 -> n3; n4 -> n2"
      " [minlen=0]; n4 -> n3; n1 -> n4; n4 -> n0; n0 -> n4; n3 -> n1"
      " [minlen=0, sametail=t1]; n2 -> n4; }",
  };
  for (size_t k = 0; k < sizeof(graphs) / sizeof(graphs[0]); k++) {
    Agraph_t *graph = agmemread(graphs[k]);
    if (graph == NULL) {
      fprintf(stderr, "newrank, shared edges, graph %zu: no graph read\n", k);
      return 1;
    }
    gvLayout(gvc, graph, "dot");
    agreseterrors();
    int bare = 0;
    for (Agnode_t *n = agfstnode(graph); n != NULL; n = agnxtnode(graph, n)) {
      for (Agedge_t *e = agfstout(graph, n); e != NULL;
           e = agnxtout(graph, e)) {
        if (ED_spl(e) == NULL) {
          bare++;
        }
      }
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
    if (bare != 0) {
      fprintf(stderr, "newrank, shared edges, graph %zu: %d edges not drawn\n",
              k, bare);
      return 1;
    }
  }
  return 0;
}

/* Two edges that share a head by samehead and come from opposite sides: the
 * average of their directions is no direction, and dot divided by its
 * length. Every point of every edge must be a number. */
static int a_shared_end_from_opposite_sides(GVC_t *gvc) {
  Agraph_t *graph = agmemread("digraph { a -> b [samehead=h];"
                              " c -> b [samehead=h]; b -> c [style=invis] }");
  if (graph == NULL) {
    fputs("a shared end: no graph read\n", stderr);
    return 1;
  }
  agreseterrors();
  gvLayout(gvc, graph, "dot");
  int failed = agreseterrors() != 0;
  int astray = 0;
  for (Agnode_t *n = agfstnode(graph); n != NULL; n = agnxtnode(graph, n)) {
    for (Agedge_t *e = agfstout(graph, n); e != NULL; e = agnxtout(graph, e)) {
      if (ED_spl(e) == NULL) {
        astray++;
        continue;
      }
      for (size_t i = 0; i < ED_spl(e)->size; i++) {
        const bezier bz = ED_spl(e)->list[i];
        for (size_t k = 0; k < bz.size; k++) {
          if (!isfinite(bz.list[k].x) || !isfinite(bz.list[k].y)) {
            astray++;
          }
        }
      }
    }
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  if (failed || astray != 0) {
    fprintf(stderr, "a shared end: error %d, %d edges or points with no place\n",
            failed, astray);
    return 1;
  }
  return 0;
}

/* Two edges that share a tail by sametail at a record node, left to right:
 * the shared end is on the record's side, past where its one field stops,
 * so over no field, and the box the edge starts in was read unset. The
 * layout must end with no error and a route for each of the four edges. */
static int a_shared_end_over_no_field(GVC_t *gvc) {
  Agraph_t *graph = agmemread(
      "digraph { rankdir=LR; node [shape=record];"
      " subgraph cluster_0 { n4 -> n1; }"
      " subgraph cluster_1 { subgraph cluster_2 { n4 -> n2 [sametail=t1];"
      " subgraph cluster_3 { } } }"
      " n4 -> n2 [label=\"L\", sametail=t1]; n2 -> n3; }");
  if (graph == NULL) {
    fputs("a shared end over no field: no graph read\n", stderr);
    return 1;
  }
  agreseterrors();
  gvLayout(gvc, graph, "dot");
  int failed = agreseterrors() != 0;
  int routed = 0;
  for (Agnode_t *n = agfstnode(graph); n != NULL; n = agnxtnode(graph, n)) {
    for (Agedge_t *e = agfstout(graph, n); e != NULL; e = agnxtout(graph, e)) {
      if (ED_spl(e) != NULL && ED_spl(e)->size == 1) {
        routed++;
      }
    }
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  if (failed || routed != 4) {
    fprintf(stderr, "a shared end over no field: error %d, %d edges routed\n",
            failed, routed);
    return 1;
  }
  return 0;
}

/* Two edges that share a head by samehead, drawn as lines, one of them
 * within a rank and not between neighbours: under rankdir=LR and RL it ended
 * at the centre of its head. Under each rankdir it must end within 3 points
 * of the outline of n1's box, and not inside it. */
static int a_line_to_a_shared_end_turned(GVC_t *gvc) {
  static const char *const dirs[] = {"TB", "LR", "BT", "RL"};
  for (size_t at = 0; at < sizeof(dirs) / sizeof(dirs[0]); at++) {
    char text[256];
    snprintf(text, sizeof(text),
             "digraph { splines=line; rankdir=%s; { rank=same; n0; n2; }"
             " { rank=min; n0; n1; } n0 -> n1 [samehead=h1]; n0 -> n2;"
             " n2 -> n1 [samehead=h1]; }",
             dirs[at]);
    Agraph_t *graph = agmemread(text);
    if (graph == NULL) {
      fputs("a line to a shared end: no graph read\n", stderr);
      return 1;
    }
    agreseterrors();
    gvLayout(gvc, graph, "dot");
    int failed = agreseterrors() != 0;
    Agnode_t *const n1 = agnode(graph, "n1", 0);
    Agedge_t *const e = agedge(graph, agnode(graph, "n0", 0), n1, NULL, 0);
    double in = -1000;
    if (e != NULL && ED_spl(e) != NULL && ED_spl(e)->size == 1) {
      const bezier bz = ED_spl(e)->list[0];
      const pointf end = bz.eflag ? bz.ep : bz.list[bz.size - 1];
      in = fmax(fabs(end.x - ND_coord(n1).x) - ND_xsize(n1) / 2,
                fabs(end.y - ND_coord(n1).y) - ND_ysize(n1) / 2);
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
    if (failed || fabs(in) > 3) {
      fprintf(stderr,
              "a line to a shared end: rankdir=%s, error %d, ends %.1f points"
              " off the outline of its head\n",
              dirs[at], failed, in);
      return 1;
    }
  }
  return 0;
}

/* Two edges that share a head by samehead at a node in a cluster, one of
 * them from three ranks up: that one ended at the node's centre. Under each
 * rankdir the two must end within 2 points of each other, and neither more
 * than 3 points inside the node's box. */
static int a_shared_end_in_a_cluster(GVC_t *gvc) {
  static const char *const dirs[] = {"TB", "LR", "BT", "RL"};
  for (size_t at = 0; at < sizeof(dirs) / sizeof(dirs[0]); at++) {
    char text[256];
    snprintf(text, sizeof(text),
             "digraph { rankdir=%s; subgraph cluster_0 { h } a -> x -> y -> h;"
             " a -> h [samehead=s]; b -> h [samehead=s]; }",
             dirs[at]);
    Agraph_t *graph = agmemread(text);
    if (graph == NULL) {
      fputs("a shared end in a cluster: no graph read\n", stderr);
      return 1;
    }
    agreseterrors();
    gvLayout(gvc, graph, "dot");
    int failed = agreseterrors() != 0;
    Agnode_t *const h = agnode(graph, "h", 0);
    pointf ends[2] = {{0, 0}, {0, 0}};
    int count = 0;
    double in = 0;
    for (Agedge_t *e = agfstin(graph, h); e != NULL; e = agnxtin(graph, e)) {
      if (agtail(e) == agnode(graph, "y", 0) || ED_spl(e) == NULL ||
          ED_spl(e)->size != 1 || count == 2) {
        continue;
      }
      const bezier bz = ED_spl(e)->list[0];
      const pointf end = bz.eflag ? bz.ep : bz.list[bz.size - 1];
      ends[count++] = end;
      in = fmin(in, fmax(fabs(end.x - ND_coord(h).x) - ND_xsize(h) / 2,
                         fabs(end.y - ND_coord(h).y) - ND_ysize(h) / 2));
    }
    const double apart =
        count == 2 ? hypot(ends[0].x - ends[1].x, ends[0].y - ends[1].y) : -1;
    gvFreeLayout(gvc, graph);
    agclose(graph);
    if (failed || count != 2 || apart > 2 || in < -3) {
      fprintf(stderr,
              "a shared end in a cluster: rankdir=%s, error %d, %d ends, %.1f"
              " points apart, %.1f inside the node\n",
              dirs[at], failed, count, apart, in);
      return 1;
    }
  }
  return 0;
}

/* Edges over several ranks drawn as lines with concentrate, which merges
 * the ends of their chains: an edge was drawn twice, once from its head's
 * centre to its tail. Under each rankdir every edge between two nodes must
 * have one part, from its tail to its head with the arrow at its end. */
static int a_line_drawn_once_with_concentrate(GVC_t *gvc) {
  static const char *const dirs[] = {"TB", "LR", "BT", "RL"};
  for (size_t at = 0; at < sizeof(dirs) / sizeof(dirs[0]); at++) {
    char text[256];
    snprintf(text, sizeof(text),
             "digraph { rankdir=%s; splines=line; concentrate=true; n3 -> n3;"
             " n2 -> n0 [minlen=2]; n1 -> n0; n2 -> n3 [weight=0]; }",
             dirs[at]);
    Agraph_t *graph = agmemread(text);
    if (graph == NULL) {
      fputs("a line with concentrate: no graph read\n", stderr);
      return 1;
    }
    agreseterrors();
    gvLayout(gvc, graph, "dot");
    int failed = agreseterrors() != 0;
    int edges = 0;
    int wrong = 0;
    for (Agnode_t *n = agfstnode(graph); n != NULL; n = agnxtnode(graph, n)) {
      for (Agedge_t *e = agfstout(graph, n); e != NULL;
           e = agnxtout(graph, e)) {
        if (aghead(e) == n) {
          continue;
        }
        edges++;
        if (ED_spl(e) == NULL || ED_spl(e)->size != 1) {
          wrong++;
          continue;
        }
        const bezier bz = ED_spl(e)->list[0];
        if (bz.sflag != 0 || bz.eflag == 0 || !on_node(bz.list[0], n) ||
            !on_node(bz.ep, aghead(e))) {
          wrong++;
        }
      }
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
    if (failed || edges != 3 || wrong != 0) {
      fprintf(stderr,
              "a line with concentrate: rankdir=%s, error %d, %d of %d edges"
              " not one line from tail to head\n",
              dirs[at], failed, wrong, edges);
      return 1;
    }
  }
  return 0;
}

/* Two edges drawn as lines between the same two nodes over several ranks,
 * one with a port at a node and one with none: both were drawn along the
 * first one's line, so the one with no port ended at the other's port.
 * Under each rankdir the edge with no port must end on the node, away from
 * where the edge with the port starts. */
static int a_line_at_its_own_ends(GVC_t *gvc) {
  static const struct {
    const char *dir;
    const char *port;
  } cases[] = {{"TB", "e"}, {"LR", "n"}, {"BT", "e"}, {"RL", "n"}};
  for (size_t at = 0; at < sizeof(cases) / sizeof(cases[0]); at++) {
    char text[256];
    snprintf(text, sizeof(text),
             "digraph { rankdir=%s; splines=line; a -> x -> y -> b;"
             " a:%s -> b; b -> a; }",
             cases[at].dir, cases[at].port);
    Agraph_t *graph = agmemread(text);
    if (graph == NULL) {
      fputs("a line at its own ends: no graph read\n", stderr);
      return 1;
    }
    agreseterrors();
    gvLayout(gvc, graph, "dot");
    int failed = agreseterrors() != 0;
    Agnode_t *a = agnode(graph, "a", 0);
    Agnode_t *b = agnode(graph, "b", 0);
    Agedge_t *ported = agedge(graph, a, b, NULL, 0);
    Agedge_t *plain = agedge(graph, b, a, NULL, 0);
    double apart = -1;
    int on = 0;
    if (ported != NULL && plain != NULL && ED_spl(ported) != NULL &&
        ED_spl(plain) != NULL && ED_spl(ported)->size == 1 &&
        ED_spl(plain)->size == 1) {
      const bezier from = ED_spl(ported)->list[0];
      const bezier to = ED_spl(plain)->list[0];
      const pointf start = from.sflag != 0 ? from.sp : from.list[0];
      const pointf end = to.eflag != 0 ? to.ep : to.list[to.size - 1];
      apart = hypot(end.x - start.x, end.y - start.y);
      on = on_node(end, a);
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
    if (failed || !on || apart < 10) {
      fprintf(stderr,
              "a line at its own ends: rankdir=%s, error %d, the edge with no"
              " port ends %.1f points from the other's port, on its node %d\n",
              cases[at].dir, failed, apart, on);
      return 1;
    }
  }
  return 0;
}

/* The edges with ports between two neighbours in a rank are routed in a
 * layout of the two nodes alone and copied from it. When that layout loses
 * an edge, its drawing was read through a null: under wasm, whatever stands
 * at the bottom of memory, here one piece with no point. The edge must have
 * no drawing, or a whole one. */
static int a_copy_lost_between_neighbours(GVC_t *gvc) {
  Agraph_t *graph = agmemread(
      "digraph { node [shape=plaintext, fixedsize=true, label=\"\"];"
      " n0 [height=0.5, width=0.27]; n1 [height=1, width=1];"
      " { rank=same; n0; n1; } n0:ne -> n1:e; }");
  if (graph == NULL) {
    fputs("a copy lost between neighbours: no graph read\n", stderr);
    return 1;
  }
  agreseterrors();
  gvLayout(gvc, graph, "dot");
  agreseterrors();
  int found = 0;
  int wrong = 0;
  Agnode_t *n0 = agnode(graph, "n0", 0);
  for (Agedge_t *e = agfstout(graph, n0); e != NULL; e = agnxtout(graph, e)) {
    found++;
    if (ED_spl(e) == NULL) {
      continue;
    }
    for (size_t i = 0; i < ED_spl(e)->size; i++) {
      if (ED_spl(e)->list[i].size < 4) {
        wrong++;
      }
    }
    if (ED_spl(e)->size == 0) {
      wrong++;
    }
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  if (found != 1 || wrong != 0) {
    fprintf(stderr,
            "a copy lost between neighbours: %d edges, %d drawn from nothing\n",
            found, wrong);
    return 1;
  }
  return 0;
}

/* Two edges that share a head by samehead at a node with self loops: dot
 * widens such a node to keep room for the loops, and the shared end was set
 * on the outline of the widened node, 19 points off the node itself. Each
 * edge into n1 must end within 3 points of n1's box, with the default
 * splines, as lines and curved. */
static int a_shared_end_at_a_node_with_loops(GVC_t *gvc) {
  static const char *const kinds[] = {"true", "line", "curved"};
  for (size_t at = 0; at < sizeof(kinds) / sizeof(kinds[0]); at++) {
    char text[256];
    snprintf(text, sizeof(text),
             "digraph { splines=%s; { rank=same; n0; n2; } { rank=min; n0; n1; }"
             " n0 -> n1 [samehead=h1]; n0 -> n2; n2 -> n1 [samehead=h1];"
             " n1 -> n1; n1 -> n1; }",
             kinds[at]);
    Agraph_t *graph = agmemread(text);
    if (graph == NULL) {
      fputs("a shared end at loops: no graph read\n", stderr);
      return 1;
    }
    agreseterrors();
    gvLayout(gvc, graph, "dot");
    int failed = agreseterrors() != 0;
    Agnode_t *const n1 = agnode(graph, "n1", 0);
    int ends = 0;
    int short_of = 0;
    for (Agedge_t *e = agfstin(graph, n1); e != NULL; e = agnxtin(graph, e)) {
      if (agtail(e) == n1 || ED_spl(e) == NULL || ED_spl(e)->size != 1) {
        continue;
      }
      ends++;
      const bezier bz = ED_spl(e)->list[0];
      const pointf end = bz.eflag ? bz.ep : bz.list[bz.size - 1];
      if (fabs(end.x - ND_coord(n1).x) > ND_xsize(n1) / 2 + 3 ||
          fabs(end.y - ND_coord(n1).y) > ND_ysize(n1) / 2 + 3) {
        short_of++;
      }
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
    if (failed || ends != 2 || short_of != 0) {
      fprintf(stderr,
              "a shared end at loops: splines=%s, error %d, %d ends, %d short"
              " of the node\n",
              kinds[at], failed, ends, short_of);
      return 1;
    }
  }
  return 0;
}

/* Three edges that share an end by samehead or sametail, one of them
 * between two neighbours in a rank: that one is routed in a layout of the
 * two nodes alone, which did not have the shared end, and it ended 25
 * points from the two others. Under each rankdir, each way round and for
 * each attribute, the three ends must be within 2 points of each other. */
static int a_shared_end_between_neighbours(GVC_t *gvc) {
  static const char *const dirs[] = {"TB", "LR", "BT", "RL"};
  for (size_t at = 0; at < 16; at++) {
    const int head = at % 2 == 0;
    const char *const at_node = (at / 2) % 2 == 0 ? "b" : "a";
    const char *const other = (at / 2) % 2 == 0 ? "a" : "b";
    char text[256];
    if (head) {
      snprintf(text, sizeof(text),
               "digraph { rankdir=%s; { rank=same; a; b }"
               " %s -> %s [samehead=h]; c -> %s [samehead=h];"
               " d -> %s [samehead=h] }",
               dirs[at / 4], other, at_node, at_node, at_node);
    } else {
      snprintf(text, sizeof(text),
               "digraph { rankdir=%s; { rank=same; a; b }"
               " %s -> %s [sametail=h]; %s -> c [sametail=h];"
               " %s -> d [sametail=h] }",
               dirs[at / 4], at_node, other, at_node, at_node);
    }
    Agraph_t *graph = agmemread(text);
    if (graph == NULL) {
      fputs("a shared end between neighbours: no graph read\n", stderr);
      return 1;
    }
    agreseterrors();
    gvLayout(gvc, graph, "dot");
    int failed = agreseterrors() != 0;
    Agnode_t *const n = agnode(graph, (char *)at_node, 0);
    pointf ends[3];
    int found = 0;
    for (Agedge_t *e = head ? agfstin(graph, n) : agfstout(graph, n);
         e != NULL && found < 3;
         e = head ? agnxtin(graph, e) : agnxtout(graph, e)) {
      if (ED_spl(e) == NULL || ED_spl(e)->size != 1) {
        continue;
      }
      const bezier bz = ED_spl(e)->list[0];
      ends[found++] = head ? (bz.eflag ? bz.ep : bz.list[bz.size - 1])
                           : (bz.sflag ? bz.sp : bz.list[0]);
    }
    double apart = 0;
    for (int i = 1; i < found; i++) {
      apart = fmax(apart, hypot(ends[i].x - ends[0].x, ends[i].y - ends[0].y));
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
    if (failed || found != 3 || apart > 2) {
      fprintf(stderr,
              "a shared end between neighbours: rankdir=%s, %s at %s, error"
              " %d, %d ends, %.1f points apart\n",
              dirs[at / 4], head ? "samehead" : "sametail", at_node, failed,
              found, apart);
      return 1;
    }
  }
  return 0;
}

/* An edge with a compass point of its own, between two neighbours in a rank
 * that also have edges sharing an end by samehead: it was given their end.
 * So is one that sets a samehead no other edge sets, which shares nothing.
 * Under each rankdir, for two ports and both kinds, its end must be within 2
 * points of where it is, from the node's centre, when the others share
 * nothing. */
static int an_own_end_beside_a_shared_end(GVC_t *gvc) {
  static const char *const dirs[] = {"TB", "LR", "BT", "RL"};
  static const char *const ports[] = {"s", "w"};
  for (size_t at = 0; at < 16; at++) {
    const char *const alone = at < 8 ? "" : " [samehead=h2]";
    pointf from_centre[2];
    int failed = 0;
    int found = 0;
    for (int shared = 0; shared < 2; shared++) {
      char text[256];
      snprintf(text, sizeof(text),
               "digraph { rankdir=%s; { rank=same; n0; n1; } n1 -> n0:%s%s;"
               " n1:e -> n0:n%s; n1 -> n0%s }",
               dirs[at / 2 % 4], ports[at % 2], alone,
               shared ? " [samehead=h1]" : "", shared ? " [samehead=h1]" : "");
      Agraph_t *graph = agmemread(text);
      if (graph == NULL) {
        fputs("an own end beside a shared end: no graph read\n", stderr);
        return 1;
      }
      agreseterrors();
      gvLayout(gvc, graph, "dot");
      failed += agreseterrors() != 0;
      Agnode_t *const n0 = agnode(graph, "n0", 0);
      Agedge_t *const e = agfstin(graph, n0);
      if (e != NULL && ED_spl(e) != NULL && ED_spl(e)->size == 1) {
        const bezier bz = ED_spl(e)->list[0];
        const pointf end = bz.eflag ? bz.ep : bz.list[bz.size - 1];
        from_centre[found++] =
            (pointf){end.x - ND_coord(n0).x, end.y - ND_coord(n0).y};
      }
      gvFreeLayout(gvc, graph);
      agclose(graph);
    }
    const double apart = found == 2 ? hypot(from_centre[1].x - from_centre[0].x,
                                            from_centre[1].y - from_centre[0].y)
                                    : 0;
    if (failed || found != 2 || apart > 2) {
      fprintf(stderr,
              "an own end beside a shared end: rankdir=%s, port %s%s, error"
              " %d, %d ends, %.1f points from its place\n",
              dirs[at / 2 % 4], ports[at % 2], alone, failed, found, apart);
      return 1;
    }
  }
  return 0;
}

/* A node of fixed size smaller than its label and margin, with an edge with
 * a port from its neighbour in the rank: the layout of the two nodes took
 * the node at its label's size, and the edges stopped short of it. Under
 * each rankdir both edges must end within 2 points of b's outline, which is
 * 36 points by 21.6 as given. */
static int a_fixed_size_neighbour(GVC_t *gvc) {
  static const char *const dirs[] = {"TB", "LR", "BT", "RL"};
  for (size_t at = 0; at < 4; at++) {
    char text[256];
    snprintf(text, sizeof(text),
             "digraph { rankdir=%s; a [shape=box]; b [shape=box,"
             " fixedsize=true, width=0.5, height=0.3, margin=0.5, label=\"x\"];"
             " { rank=same; a; b } a:e -> b; a -> b }",
             dirs[at]);
    Agraph_t *graph = agmemread(text);
    if (graph == NULL) {
      fputs("a fixed-size neighbour: no graph read\n", stderr);
      return 1;
    }
    agreseterrors();
    gvLayout(gvc, graph, "dot");
    const int failed = agreseterrors() != 0;
    Agnode_t *const b = agnode(graph, "b", 0);
    int found = 0;
    double away = 0;
    for (Agedge_t *e = agfstin(graph, b); e != NULL; e = agnxtin(graph, e)) {
      if (ED_spl(e) == NULL || ED_spl(e)->size != 1)
        continue;
      const bezier bz = ED_spl(e)->list[0];
      const pointf end = bz.eflag ? bz.ep : bz.list[bz.size - 1];
      const double dx = fmax(fabs(end.x - ND_coord(b).x) - 18, 0);
      const double dy = fmax(fabs(end.y - ND_coord(b).y) - 10.8, 0);
      away = fmax(away, hypot(dx, dy));
      found++;
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
    if (failed || found != 2 || away > 2) {
      fprintf(stderr,
              "a fixed-size neighbour: rankdir=%s, error %d, %d edges drawn,"
              " %.1f points from the node\n",
              dirs[at], failed, found, away);
      return 1;
    }
  }
  return 0;
}

/* A fixed-size node with a label too wide for it, and an edge with a port
 * from its neighbour in the rank: dot said so of the node once for the
 * graph, and once more for the layout of the two nodes, a graph of its own
 * named auxg. One message, and none that names auxg. */
static int messages_heard;
static int messages_of_auxg;
static int hear(char *message) {
  messages_heard++;
  messages_of_auxg += strstr(message, "auxg") != NULL;
  return 0;
}
static int a_warning_said_once(GVC_t *gvc) {
  Agraph_t *graph = agmemread(
      "digraph { a [shape=box]; b [shape=box, fixedsize=true, width=0.5,"
      " height=0.3, label=\"a label much wider than the node\"];"
      " { rank=same; a; b } a:e -> b; a -> b }");
  if (graph == NULL) {
    fputs("a warning said once: no graph read\n", stderr);
    return 1;
  }
  messages_heard = 0;
  messages_of_auxg = 0;
  const agusererrf before = agseterrf(hear);
  gvLayout(gvc, graph, "dot");
  agseterrf(before);
  agreseterrors();
  gvFreeLayout(gvc, graph);
  agclose(graph);
  if (messages_heard == 0 || messages_of_auxg != 0) {
    fprintf(stderr, "a warning said once: %d pieces heard, %d of auxg\n",
            messages_heard, messages_of_auxg);
    return 1;
  }
  return 0;
}

/* A labelled edge has every rank of its graph doubled. With pack, dot ranked
 * the components singly and positioned and routed them as if doubly, and a
 * flat edge in rank 1 had the rank before the first read for it. The read
 * does not trap here, so the check is of the ranks: a and b are as far apart
 * with pack as without. */
static int packed_label_ranks(GVC_t *gvc) {
  static const char *const graphs[] = {
      "digraph P { a -> b [label=\"Label\"]; a -> c; c -> b; d -> e }",
      "digraph P { pack=8; a -> b [label=\"Label\"]; a -> c; c -> b;"
      " d -> e }",
  };
  double apart[2] = {0, 0};
  for (size_t k = 0; k < 2; k++) {
    Agraph_t *graph = agmemread(graphs[k]);
    if (graph == NULL) {
      fputs("packed labels: no graph read\n", stderr);
      return 1;
    }
    agreseterrors();
    gvLayout(gvc, graph, "dot");
    if (agreseterrors() != 0) {
      fputs("packed labels: dot reported an error\n", stderr);
      return 1;
    }
    apart[k] = ND_coord(agnode(graph, "a", 0)).y -
               ND_coord(agnode(graph, "b", 0)).y;
    gvFreeLayout(gvc, graph);
    agclose(graph);
  }
  if (apart[0] <= 0 || apart[0] != apart[1]) {
    fprintf(stderr, "packed labels: a and b are %g apart, %g with pack\n",
            apart[0], apart[1]);
    return 1;
  }
  return 0;
}

/* A labelled edge between two nodes of one rank, behind another edge between
 * the same two: dot routed it round its own tail, not round its label, and
 * lost it with an error. Every edge must be drawn, with no error. */
static int a_labelled_flat_edge_behind_another(GVC_t *gvc) {
  Agraph_t *graph =
      agmemread("digraph { subgraph cluster_0 { n1 -> n1; n2 -> n1 }"
                " { rank=same; n0; n1 } subgraph cluster_4 { n2 }"
                " subgraph cluster_5 { n1 } n0 -> n2; n1 -> n0;"
                " { rank=same; n2; n1 } n2 -> n1 [label=\"F\"] }");
  if (graph == NULL) {
    fputs("a labelled flat edge: no graph read\n", stderr);
    return 1;
  }
  agreseterrors();
  gvLayout(gvc, graph, "dot");
  /* the two errors dot reports for nodes in two clusters are this graph's own */
  agreseterrors();
  int undrawn = 0;
  for (Agnode_t *n = agfstnode(graph); n != NULL; n = agnxtnode(graph, n)) {
    for (Agedge_t *e = agfstout(graph, n); e != NULL; e = agnxtout(graph, e)) {
      if (ED_spl(e) == NULL) {
        undrawn++;
      }
    }
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  if (undrawn != 0) {
    fprintf(stderr, "a labelled flat edge: %d edges not drawn\n", undrawn);
    return 1;
  }
  return 0;
}

/* Clusters that share nodes make components that share edges, and an edge
 * kept the mark of standing between two nodes side by side that the
 * component before gave it. Here it is a labelled edge in the first rank,
 * whose ends stand apart in the second component: dot made no rank for its
 * label and read the rank before the first. Every edge must be drawn. */
static int an_edge_marked_by_the_component_before(GVC_t *gvc) {
  Agraph_t *graph =
      agmemread("digraph { pack=8; rankdir=RL;"
                " subgraph cluster_0 { n1 -> n1; n2 -> n1 }"
                " { rank=same; n0; n1 } subgraph cluster_4 { n2 }"
                " subgraph cluster_5 { n1 } n0 -> n2; n1 -> n0;"
                " { rank=same; n2; n1 } n2 -> n1 [label=\"F\"] }");
  if (graph == NULL) {
    fputs("an edge marked before: no graph read\n", stderr);
    return 1;
  }
  agreseterrors();
  gvLayout(gvc, graph, "dot");
  /* the two errors dot reports for nodes in two clusters are this graph's own */
  agreseterrors();
  int undrawn = 0;
  for (Agnode_t *n = agfstnode(graph); n != NULL; n = agnxtnode(graph, n)) {
    for (Agedge_t *e = agfstout(graph, n); e != NULL; e = agnxtout(graph, e)) {
      if (ED_spl(e) == NULL) {
        undrawn++;
      }
    }
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  if (undrawn != 0) {
    fprintf(stderr, "an edge marked before: %d edges not drawn\n", undrawn);
    return 1;
  }
  return 0;
}

/* A labelled edge between two nodes of one rank has the rank above grown for
 * its label, and the rank moves. A cluster with no node of its own in that
 * rank kept its part of the rank that was freed, and dot read it. The freed
 * blocks are kept and overwritten, so that the read finds no node. dot
 * reports errors for this graph: that the process goes on is the check. */
static int a_rank_regrown_under_a_cluster(GVC_t *gvc) {
  Agraph_t *graph = agmemread(
      "digraph G798 { pack=8; subgraph cluster_0 { n3 -> n4 "
      "[sametail=t1]; subgraph cluster_1 { n8 -> n2 [minlen=0, "
      "headport=w, weight=5, sametail=t1]; n1; n0; } } subgraph "
      "cluster_2 { n0; n3; n8; subgraph cluster_3 { n1; n4; "
      "subgraph cluster_4 { n1 -> n2 [minlen=0]; n5 -> n8 "
      "[headport=w]; n7; } { rank=same; n1; n6; } } { "
      "rank=same; n7; n7; } } subgraph cluster_5 { n2 -> n1; } "
      "{ rank=same; n6; n0; } n1 -> n0 [dir=both]; n2 -> n8 "
      "[label=\"L\"]; n5 -> n7 [sametail=t1]; n7 -> n5 [minlen=0, "
      "label=\"L\"]; n4 -> n4; n6 -> n2 [minlen=0]; n2 -> n4; }");
  if (graph == NULL) {
    fputs("a rank regrown: no graph read\n", stderr);
    return 1;
  }
  freed_is_kept = 1;
  gvLayout(gvc, graph, "dot");
  freed_is_kept = 0;
  agreseterrors();
  gvFreeLayout(gvc, graph);
  agclose(graph);
  return 0;
}

/* An edge to a cluster is cut at the cluster's box. concentrate left one of
 * this graph's a stub at its head, far from the cluster at its tail, and
 * the line through the stub's end missed the box: an error and an
 * assertion. The layout must end with no error. */
static int a_stub_that_misses_its_cluster(GVC_t *gvc) {
  Agraph_t *graph = agmemread(
      "digraph G4573 { concentrate=true; compound=true; "
      "ordering=out; pack=8; n0; n1; n2; n3; n4; n5; n6; "
      "subgraph cluster_0 { n0; n1; n6; subgraph cluster_1 { "
      "n4; } n1 -> n0; n1 -> n6 [ltail=cluster_1]; } { "
      "rank=same; n2; n5; n2 -> n5; n5 -> n2; } { rank=same; "
      "n3; n5; n3 -> n5; } n4 -> n3; n4 -> n3 [dir=both, "
      "ltail=cluster_0]; n0 -> n3 [headport=w]; n0 -> n2 "
      "[tailport=s, ltail=cluster_1]; n4 -> n3; n4 -> n3 "
      "[lhead=cluster_1, ltail=cluster_1]; n4 -> n3 "
      "[lhead=cluster_0]; n4 -> n3 [label=\"L7\", "
      "constraint=false]; n3 -> n4 [lhead=cluster_1]; n3 -> n4 "
      "[lhead=cluster_0]; n0 -> n2 [tailport=w]; n0 -> n3; n3 "
      "-> n0 [lhead=cluster_1, ltail=cluster_1]; }");
  if (graph == NULL) {
    fputs("a stub that misses its cluster: no graph read\n", stderr);
    return 1;
  }
  agreseterrors();
  gvLayout(gvc, graph, "dot");
  int failed = agreseterrors() != 0;
  gvFreeLayout(gvc, graph);
  agclose(graph);
  if (failed) {
    fputs("a stub that misses its cluster: dot reported an error\n", stderr);
    return 1;
  }
  return 0;
}

/* An edge from a node to the cluster it is in is refused, and the node
 * written for the cluster's name stays in the graph: fdp gave it the
 * cluster's own node in the graph it lays out, and numbered that node past
 * the count of them. In the second graph a node has the name fdp gives the
 * port of an edge on a cluster, and was given the port's node the same way.
 * Each layout must end with no error, the one edge drawn. */
static int fdp_a_node_named_as_a_cluster(GVC_t *gvc) {
  static const char *const graphs[][2] = {
      {"digraph { subgraph cluster_a { x } x -> cluster_a }", "x"},
      {"digraph { subgraph cluster_a { a; \"_port_cluster_a_(0)_(2)_1\" }"
       " a -> b }",
       "a"},
  };
  for (size_t k = 0; k < sizeof(graphs) / sizeof(graphs[0]); k++) {
    Agraph_t *graph = agmemread(graphs[k][0]);
    if (graph == NULL) {
      fprintf(stderr, "fdp, a node named as a cluster, graph %zu: no graph"
                      " read\n", k);
      return 1;
    }
    agreseterrors();
    gvLayout(gvc, graph, "fdp");
    int failed = agreseterrors() != 0;
    Agnode_t *tail = agnode(graph, (char *)graphs[k][1], 0);
    int drawn = tail != NULL && agfstout(graph, tail) != NULL &&
                ED_spl(agfstout(graph, tail)) != NULL;
    gvFreeLayout(gvc, graph);
    agclose(graph);
    if (failed || !drawn) {
      fprintf(stderr, "fdp, a node named as a cluster, graph %zu: error %d,"
                      " edge drawn %d\n", k, failed, drawn);
      return 1;
    }
  }
  return 0;
}

/* xdot declares an edge's _tdraw_ only for a graph counted as having an
 * arrow at a tail, and sets it for every edge with one drawn. For this
 * graph the two disagreed, and the attribute set was a null. The drawing
 * must be written, with a tail's in it. */
static int xdot_with_a_tail_not_counted(GVC_t *gvc) {
  Agraph_t *graph = agmemread(
      "digraph C10305 { pack=30; concentrate=true; "
      "splines=ortho; subgraph cluster_0 { n5; n1; subgraph "
      "cluster_1 { n4 -> n4; n1; n4; n5; } } subgraph cluster_2 "
      "{ n4 -> n4; n3 -> n3; n2 -> n5 [tailport=e]; n2; } "
      "subgraph cluster_3 { n1 -> n5; n4; n0; n3; } subgraph "
      "cluster_4 { n5 -> n4; n0 -> n5; n4 -> n5 [headport=w]; "
      "n3 -> n5 [samehead=h1]; n0 -> n5 [constraint=false]; n4 "
      "-> n5 [headport=w]; n0; n3; } n0 -> n2 [label=\"L6\"]; n1 "
      "-> n3; n4 -> n0 [tailport=e]; n0 -> n4; n4 -> n5; }");
  if (graph == NULL) {
    fputs("xdot, a tail not counted: no graph read\n", stderr);
    return 1;
  }
  gvLayout(gvc, graph, "dot");
  agreseterrors();
  char *drawing = NULL;
  size_t length = 0;
  int unwritten = gvRenderData(gvc, graph, "xdot", &drawing, &length) != 0;
  int tails = !unwritten && drawing != NULL &&
              strstr(drawing, "_tdraw_=") != NULL;
  if (drawing != NULL) {
    gvFreeRenderData(drawing);
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  if (unwritten || !tails) {
    fprintf(stderr, "xdot, a tail not counted: unwritten %d, tails %d\n",
            unwritten, tails);
    return 1;
  }
  return 0;
}

/* splines=curved and two edges between the same two nodes, one standing
 * behind the other: dot installed one twice and lost the other. Every edge
 * must be drawn, once: an edge each way in a rank, a labelled one beside a
 * plain one, and an edge each way with ports. */
static int curved_edges_behind_another(GVC_t *gvc) {
  static const char *const graphs[] = {
      "digraph { splines=curved; { rank=same; a; c } c -> a; a -> c }",
      "digraph { splines=curved; { rank=same; a; b; c }"
      " a -> c [label=x]; a -> c; a -> b }",
      "digraph { splines=curved; subgraph cluster_0 { }"
      " a -> b [tailport=s]; b -> a [tailport=s] }",
  };
  for (size_t i = 0; i < sizeof(graphs) / sizeof(graphs[0]); i++) {
    Agraph_t *graph = agmemread(graphs[i]);
    if (graph == NULL) {
      fprintf(stderr, "curved edges behind another, %zu: no graph read\n", i);
      return 1;
    }
    agreseterrors();
    gvLayout(gvc, graph, "dot");
    int failed = agreseterrors() != 0;
    int amiss = 0;
    for (Agnode_t *n = agfstnode(graph); n != NULL; n = agnxtnode(graph, n)) {
      for (Agedge_t *e = agfstout(graph, n); e != NULL;
           e = agnxtout(graph, e)) {
        if (ED_spl(e) == NULL || ED_spl(e)->size != 1) {
          amiss++;
        }
      }
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
    if (failed || amiss != 0) {
      fprintf(stderr,
              "curved edges behind another, %zu: error %d, %d not drawn once\n",
              i, failed, amiss);
      return 1;
    }
  }
  return 0;
}

/* splines=curved and an edge that runs up the ranks, or leftward in one:
 * dot wrote it from its head to its tail, with the arrowhead at its tail.
 * Every edge must start within 15 points of its tail and end within 15 of
 * its head, with its one arrow at the end. */
static int curved_edges_from_their_tails(GVC_t *gvc) {
  static const char *const graphs[] = {
      "digraph { splines=curved; a -> c; c -> a }",
      "digraph { splines=curved; { rank=same; a; c } c -> a; a -> c }",
  };
  for (size_t i = 0; i < sizeof(graphs) / sizeof(graphs[0]); i++) {
    Agraph_t *graph = agmemread(graphs[i]);
    if (graph == NULL) {
      fprintf(stderr, "curved edges from their tails, %zu: no graph read\n",
              i);
      return 1;
    }
    agreseterrors();
    gvLayout(gvc, graph, "dot");
    int failed = agreseterrors() != 0;
    int astray = 0;
    int drawn = 0;
    for (Agnode_t *n = agfstnode(graph); n != NULL; n = agnxtnode(graph, n)) {
      for (Agedge_t *e = agfstout(graph, n); e != NULL;
           e = agnxtout(graph, e)) {
        if (ED_spl(e) == NULL || ED_spl(e)->size != 1) {
          astray++;
          continue;
        }
        drawn++;
        const bezier bz = ED_spl(e)->list[0];
        if (bz.sflag != 0 || bz.eflag == 0 ||
            !on_node(bz.list[0], agtail(e)) || !on_node(bz.ep, aghead(e))) {
          astray++;
        }
      }
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
    if (failed || drawn != 2 || astray != 0) {
      fprintf(stderr,
              "curved edges from their tails, %zu: error %d, %d drawn, "
              "%d astray\n",
              i, failed, drawn, astray);
      return 1;
    }
  }
  return 0;
}

/* splines=curved and a self loop: dot drew the loop as one point, and
 * clipped the node's other edge at the node as widened for the loop, 9
 * points short of it. The loop must reach 5 points from where it starts,
 * and the other edge start within 2 points of the node's side. */
static int curved_beside_a_self_loop(GVC_t *gvc) {
  Agraph_t *graph = agmemread("digraph { splines=curved;"
                              " { rank=same; a; c } a -> a; a -> c }");
  if (graph == NULL) {
    fputs("curved beside a self loop: no graph read\n", stderr);
    return 1;
  }
  agreseterrors();
  gvLayout(gvc, graph, "dot");
  int failed = agreseterrors() != 0;
  int loops = 0;
  int short_of = 0;
  int drawn = 0;
  for (Agnode_t *n = agfstnode(graph); n != NULL; n = agnxtnode(graph, n)) {
    for (Agedge_t *e = agfstout(graph, n); e != NULL; e = agnxtout(graph, e)) {
      if (ED_spl(e) == NULL || ED_spl(e)->size != 1) {
        continue;
      }
      drawn++;
      const bezier bz = ED_spl(e)->list[0];
      if (agtail(e) == aghead(e)) {
        for (size_t i = 1; i < bz.size; i++) {
          if (hypot(bz.list[i].x - bz.list[0].x, bz.list[i].y - bz.list[0].y) >
              5) {
            loops = 1;
          }
        }
      } else if (fabs(bz.list[0].x - ND_coord(agtail(e)).x) >
                 ND_width(agtail(e)) * 72 / 2 + 2) {
        short_of++;
      }
    }
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  if (failed || drawn != 2 || loops != 1 || short_of != 0) {
    fprintf(stderr,
            "curved beside a self loop: error %d, %d drawn, loop %d, "
            "%d short of the node\n",
            failed, drawn, loops, short_of);
    return 1;
  }
  return 0;
}

/* rankdir=LR, two neighbours in a rank and three edges between them, one
 * with a label wider than the room left beside it: dot routed the first two
 * and gave the third the points of the labelled one, pathplan having failed
 * on a polygon made for a label not turned. The three must differ. */
static int a_wide_label_between_neighbours_turned(GVC_t *gvc) {
  static const char *const graphs[] = {
      "digraph { rankdir=LR; { rank=same; a; b }"
      " a -> b [label=\"a label that is rather long\"]; a -> b; a -> b }",
      "digraph { rankdir=RL; nodesep=0.02; { rank=same; n2; n4; n1; n0 }"
      " n1 -> n0 [constraint=false]; n1 -> n0 [label=\"a long label\"];"
      " n1 -> n0 }",
  };
  for (size_t i = 0; i < sizeof(graphs) / sizeof(graphs[0]); i++) {
    Agraph_t *graph = agmemread(graphs[i]);
    if (graph == NULL) {
      fprintf(stderr, "a wide label turned, %zu: no graph read\n", i);
      return 1;
    }
    agreseterrors();
    gvLayout(gvc, graph, "dot");
    int failed = agreseterrors() != 0;
    const bezier *seen[3] = {0};
    int drawn = 0;
    int twins = 0;
    for (Agnode_t *n = agfstnode(graph); n != NULL; n = agnxtnode(graph, n)) {
      for (Agedge_t *e = agfstout(graph, n); e != NULL;
           e = agnxtout(graph, e)) {
        if (ED_spl(e) == NULL || ED_spl(e)->size != 1 || drawn == 3) {
          continue;
        }
        const bezier *const bz = &ED_spl(e)->list[0];
        for (int k = 0; k < drawn; k++) {
          if (seen[k]->size == bz->size &&
              memcmp(seen[k]->list, bz->list, bz->size * sizeof(pointf)) ==
                  0) {
            twins++;
          }
        }
        seen[drawn++] = bz;
      }
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
    if (failed || drawn != 3 || twins != 0) {
      fprintf(stderr,
              "a wide label turned, %zu: error %d, %d drawn, %d the same\n", i,
              failed, drawn, twins);
      return 1;
    }
  }
  return 0;
}

/* rankdir=LR, two neighbours in a rank and five edges between them, four
 * with labels of one to five lines: the labels were ordered by their width
 * as written, the room round them was sized from a label that is not the
 * widest to the layout, and the edge with no label ran through the label of
 * five lines. No edge may pass more than 2 points inside another's label. */
static int labels_between_neighbours_ordered_turned(GVC_t *gvc) {
  Agraph_t *graph = agmemread(
      "digraph { rankdir=LR; { rank=same; a; b }"
      " a -> b [label=\"a label that is rather long\"];"
      " a -> b [label=\"p\\nq\\nr\\ns\\nt\"];"
      " a -> b [label=\"u\\nv\\nw\"]; a -> b [label=\"k\"]; a -> b }");
  if (graph == NULL) {
    fputs("labels ordered turned: no graph read\n", stderr);
    return 1;
  }
  agreseterrors();
  gvLayout(gvc, graph, "dot");
  int failed = agreseterrors() != 0;
  int through = 0;
  int drawn = 0;
  Agnode_t *const a = agfstnode(graph);
  for (Agedge_t *e = agfstout(graph, a); e != NULL; e = agnxtout(graph, e)) {
    if (ED_spl(e) == NULL || ED_spl(e)->size != 1) {
      continue;
    }
    drawn++;
    const bezier bz = ED_spl(e)->list[0];
    for (Agedge_t *l = agfstout(graph, a); l != NULL; l = agnxtout(graph, l)) {
      if (l == e || ED_label(l) == NULL) {
        continue;
      }
      const pointf at = ED_label(l)->pos;
      const double half_x = ED_label(l)->dimen.x / 2 - 2;
      const double half_y = ED_label(l)->dimen.y / 2 - 2;
      int inside = 0;
      for (size_t k = 0; k + 3 < bz.size; k += 3) {
        for (int step = 0; step <= 20; step++) {
          const double t = step / 20.0, u = 1 - t;
          const double x = u * u * u * bz.list[k].x +
                           3 * u * u * t * bz.list[k + 1].x +
                           3 * u * t * t * bz.list[k + 2].x +
                           t * t * t * bz.list[k + 3].x;
          const double y = u * u * u * bz.list[k].y +
                           3 * u * u * t * bz.list[k + 1].y +
                           3 * u * t * t * bz.list[k + 2].y +
                           t * t * t * bz.list[k + 3].y;
          if (fabs(x - at.x) < half_x && fabs(y - at.y) < half_y) {
            inside = 1;
          }
        }
      }
      through += inside;
    }
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  if (failed || drawn != 5 || through != 0) {
    fprintf(stderr,
            "labels ordered turned: error %d, %d drawn, %d through a label\n",
            failed, drawn, through);
    return 1;
  }
  return 0;
}

/* splines=line and a labelled edge between two nodes of one rank with a
 * node between them: the edge bends at its label, and under rankdir=LR and
 * RL the bend was set by the label's height as written, inside the label.
 * Under each rankdir the edge may pass no more than 2 points inside its own
 * label. */
static int a_line_bends_beside_its_label_turned(GVC_t *gvc) {
  static const char *const dirs[] = {"TB", "LR", "BT", "RL"};
  for (size_t at = 0; at < sizeof(dirs) / sizeof(dirs[0]); at++) {
    char text[256];
    snprintf(text, sizeof(text),
             "digraph { rankdir=%s; splines=line; { rank=same; a; m; b }"
             " a -> m; m -> b;"
             " a -> b [label=\"a label that is rather long\"] }",
             dirs[at]);
    Agraph_t *graph = agmemread(text);
    if (graph == NULL) {
      fputs("line beside its label: no graph read\n", stderr);
      return 1;
    }
    agreseterrors();
    gvLayout(gvc, graph, "dot");
    int failed = agreseterrors() != 0;
    int labelled = 0;
    int inside = 0;
    for (Agedge_t *e = agfstout(graph, agnode(graph, "a", 0)); e != NULL;
         e = agnxtout(graph, e)) {
      if (ED_label(e) == NULL || ED_spl(e) == NULL || ED_spl(e)->size != 1) {
        continue;
      }
      labelled++;
      const bezier bz = ED_spl(e)->list[0];
      const pointf pos = ED_label(e)->pos;
      const double half_x = ED_label(e)->dimen.x / 2 - 2;
      const double half_y = ED_label(e)->dimen.y / 2 - 2;
      for (size_t k = 0; k + 3 < bz.size; k += 3) {
        for (int step = 0; step <= 20; step++) {
          const double t = step / 20.0, u = 1 - t;
          const double x = u * u * u * bz.list[k].x +
                           3 * u * u * t * bz.list[k + 1].x +
                           3 * u * t * t * bz.list[k + 2].x +
                           t * t * t * bz.list[k + 3].x;
          const double y = u * u * u * bz.list[k].y +
                           3 * u * u * t * bz.list[k + 1].y +
                           3 * u * t * t * bz.list[k + 2].y +
                           t * t * t * bz.list[k + 3].y;
          if (fabs(x - pos.x) < half_x && fabs(y - pos.y) < half_y) {
            inside = 1;
          }
        }
      }
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
    if (failed || labelled != 1 || inside != 0) {
      fprintf(stderr,
              "line beside its label: rankdir=%s, error %d, %d labelled, %d"
              " inside its label\n",
              dirs[at], failed, labelled, inside);
      return 1;
    }
  }
  return 0;
}

/* An edge with a port between two neighbours in a rank, under each rankdir
 * and each way round: under LR and RL it was written from its head to its
 * tail, and its headlabel put by its tail. The edge must start on its tail
 * and end on its head, with the arrow at its end, and each of its two labels
 * must be nearer its own node than the other. */
static int a_flat_edge_with_a_port_from_its_tail(GVC_t *gvc) {
  static const char *const dirs[] = {"TB", "LR", "BT", "RL"};
  static const char *const ends[][2] = {{"a", "b"}, {"b", "a"}};
  for (size_t at = 0; at < 8; at++) {
    char text[256];
    snprintf(text, sizeof(text),
             "digraph { rankdir=%s; { rank=same; a; b }"
             " %s -> %s [headport=n, headlabel=\"H\", taillabel=\"T\"] }",
             dirs[at / 2], ends[at % 2][0], ends[at % 2][1]);
    Agraph_t *graph = agmemread(text);
    if (graph == NULL) {
      fputs("a flat edge with a port: no graph read\n", stderr);
      return 1;
    }
    agreseterrors();
    gvLayout(gvc, graph, "dot");
    int failed = agreseterrors() != 0;
    Agnode_t *const tail = agnode(graph, (char *)ends[at % 2][0], 0);
    Agnode_t *const head = agnode(graph, (char *)ends[at % 2][1], 0);
    Agedge_t *const e = agfstout(graph, tail);
    int wrong = 1;
    if (e != NULL && ED_spl(e) != NULL && ED_spl(e)->size == 1 &&
        ED_head_label(e) != NULL && ED_tail_label(e) != NULL) {
      const bezier bz = ED_spl(e)->list[0];
      const pointf h = ED_head_label(e)->pos;
      const pointf t = ED_tail_label(e)->pos;
      const pointf hn = ND_coord(head);
      const pointf tn = ND_coord(tail);
      wrong = bz.sflag != 0 || bz.eflag == 0 || !on_node(bz.list[0], tail) ||
              !on_node(bz.ep, head) ||
              hypot(h.x - hn.x, h.y - hn.y) >= hypot(h.x - tn.x, h.y - tn.y) ||
              hypot(t.x - tn.x, t.y - tn.y) >= hypot(t.x - hn.x, t.y - hn.y);
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
    if (failed || wrong) {
      fprintf(stderr,
              "a flat edge with a port: rankdir=%s, %s -> %s, error %d, not"
              " from its tail to its head\n",
              dirs[at / 2], ends[at % 2][0], ends[at % 2][1], failed);
      return 1;
    }
  }
  return 0;
}

/* An edge between two record nodes that are neighbours in a rank, no edge
 * between the two having a port, plain and labelled, under each rankdir: none
 * was drawn. Each must run
 * from the outline of its tail to the outline of its head, within 3 points,
 * with no error. */
static int an_edge_between_record_neighbours(GVC_t *gvc) {
  static const char *const dirs[] = {"TB", "LR", "BT", "RL"};
  static const char *const kinds[] = {"a -> b", "a -> b [label=x]"};
  for (size_t at = 0; at < 8; at++) {
    char text[256];
    snprintf(text, sizeof(text),
             "digraph { rankdir=%s; node [shape=record];"
             " b [label=\"<f0> x|<f1> y|<f2> z\"]; { rank=same; a; b } %s }",
             dirs[at / 2], kinds[at % 2]);
    Agraph_t *graph = agmemread(text);
    if (graph == NULL) {
      fputs("record neighbours: no graph read\n", stderr);
      return 1;
    }
    agreseterrors();
    gvLayout(gvc, graph, "dot");
    int failed = agreseterrors() != 0;
    Agnode_t *const ends[2] = {agnode(graph, "a", 0), agnode(graph, "b", 0)};
    Agedge_t *const e = agfstout(graph, ends[0]);
    double off[2] = {1000, 1000};
    if (e != NULL && ED_spl(e) != NULL && ED_spl(e)->size == 1) {
      const bezier bz = ED_spl(e)->list[0];
      const pointf at_end[2] = {bz.sflag ? bz.sp : bz.list[0],
                                bz.eflag ? bz.ep : bz.list[bz.size - 1]};
      for (int k = 0; k < 2; k++) {
        off[k] = fmax(fabs(at_end[k].x - ND_coord(ends[k]).x) -
                          ND_xsize(ends[k]) / 2,
                      fabs(at_end[k].y - ND_coord(ends[k]).y) -
                          ND_ysize(ends[k]) / 2);
      }
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
    if (failed || fabs(off[0]) > 3 || fabs(off[1]) > 3) {
      fprintf(stderr,
              "record neighbours: rankdir=%s, %s, error %d, starts %.1f and"
              " ends %.1f points off its nodes' outlines\n",
              dirs[at / 2], kinds[at % 2], failed, off[0], off[1]);
      return 1;
    }
  }
  return 0;
}

/* Two edges between two record nodes that are neighbours in a rank, one to
 * a field by its port: neither was drawn, and dot said the first lost. Under
 * each rankdir and for the record written both ways, both must be drawn with
 * no error, and the one with the port must end in its field, within 1.5
 * points, by the rects and pos dot writes. The field is the first, which a
 * mirrored end would miss, and the second by its centre, an end no side
 * holds, which only the field's own box brings there. */
static int an_end_in_its_field_between_neighbours(GVC_t *gvc) {
  static const char *const dirs[] = {"TB", "LR", "BT", "RL"};
  static const char *const labels[] = {"<f0> x|<f1> y|<f2> z",
                                       "{<f0> x|<f1> y|<f2> z}"};
  static const char *const ports[] = {"f0", "f1:c"};
  for (size_t at = 0; at < 16; at++) {
    const size_t field = at / 8;
    char text[256];
    snprintf(text, sizeof(text),
             "digraph { rankdir=%s; node [shape=record]; b [label=\"%s\"];"
             " { rank=same; a; b } a -> b:%s; a -> b }",
             dirs[at / 2 % 4], labels[at % 2], ports[field]);
    Agraph_t *graph = agmemread(text);
    if (graph == NULL) {
      fputs("an end in its field: no graph read\n", stderr);
      return 1;
    }
    agreseterrors();
    gvLayout(gvc, graph, "dot");
    int failed = agreseterrors() != 0;
    char *data = NULL;
    size_t length = 0;
    failed += gvRenderData(gvc, graph, "dot", &data, &length) != 0;
    gvFreeRenderData(data);
    Agnode_t *const a = agnode(graph, "a", 0);
    int drawn = 0;
    double out = 1000;
    for (Agedge_t *e = agfstout(graph, a); e != NULL; e = agnxtout(graph, e)) {
      const char *const pos = agget(e, "pos");
      if (pos == NULL || pos[0] == '\0') {
        continue;
      }
      drawn++;
      const char *rects = agget(aghead(e), "rects");
      double x, y, r[4];
      for (size_t skip = 0; rects != NULL && skip < field; skip++) {
        rects = strchr(rects, ' ');
        rects += rects != NULL;
      }
      const char *const port = agget(e, "headport");
      if (port == NULL || port[0] == '\0' || rects == NULL ||
          sscanf(pos, "e,%lf,%lf", &x, &y) != 2 ||
          sscanf(rects, "%lf,%lf,%lf,%lf", &r[0], &r[1], &r[2], &r[3]) != 4) {
        continue;
      }
      out = fmax(fmax(r[0] - x, x - r[2]), fmax(r[1] - y, y - r[3]));
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
    if (failed || drawn != 2 || out > 1.5) {
      fprintf(stderr,
              "an end in its field: rankdir=%s, label %s, port %s, error %d,"
              " %d edges drawn, the end %.1f points out of its field\n",
              dirs[at / 2 % 4], labels[at % 2], ports[field], failed, drawn,
              out);
      return 1;
    }
  }
  /* headclip=false: the end is the field's centre, not its side. */
  Agraph_t *graph = agmemread(
      "digraph { node [shape=record]; a [shape=box];"
      " b [label=\"<f0> x|<f1> yyyy|<f2> zzzzzzzz\"]; { rank=same; a; b }"
      " a -> b:f1:c [headclip=false] }");
  if (graph == NULL) {
    fputs("an end in its field, unclipped: no graph read\n", stderr);
    return 1;
  }
  agreseterrors();
  gvLayout(gvc, graph, "dot");
  int failed = agreseterrors() != 0;
  char *data = NULL;
  size_t length = 0;
  failed += gvRenderData(gvc, graph, "dot", &data, &length) != 0;
  gvFreeRenderData(data);
  Agedge_t *const e = agfstout(graph, agnode(graph, "a", 0));
  const char *const pos = e != NULL ? agget(e, "pos") : NULL;
  const char *rects = agget(agnode(graph, "b", 0), "rects");
  rects = rects != NULL ? strchr(rects, ' ') : NULL;
  double x, y, r[4], off = 1000;
  if (pos != NULL && rects != NULL &&
      sscanf(pos, "e,%lf,%lf", &x, &y) == 2 &&
      sscanf(rects + 1, "%lf,%lf,%lf,%lf", &r[0], &r[1], &r[2], &r[3]) == 4) {
    off = hypot(x - (r[0] + r[2]) / 2, y - (r[1] + r[3]) / 2);
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  if (failed || off > 2) {
    fprintf(stderr,
            "an end in its field, unclipped: error %d, the end %.1f points"
            " from the field's centre\n",
            failed, off);
    return 1;
  }
  return 0;
}

/* An edge from a compass point of a node to its neighbour in the rank, and
 * one from another rank to the same point: under BT and RL the first left
 * the node at the mirrored point, a node's height or width away. Under each
 * rankdir and for two points, the two ends must be within 3 points. */
static int a_compass_point_between_neighbours(GVC_t *gvc) {
  static const char *const dirs[] = {"TB", "LR", "BT", "RL"};
  static const char *const ports[] = {"n", "e"};
  for (size_t at = 0; at < 8; at++) {
    char text[256];
    snprintf(text, sizeof(text),
             "digraph { rankdir=%s; node [shape=box];"
             " a [width=1.5, height=1]; { rank=same; a; b }"
             " a:%s -> b; c -> a:%s }",
             dirs[at / 2], ports[at % 2], ports[at % 2]);
    Agraph_t *graph = agmemread(text);
    if (graph == NULL) {
      fputs("a compass point between neighbours: no graph read\n", stderr);
      return 1;
    }
    agreseterrors();
    gvLayout(gvc, graph, "dot");
    const int failed = agreseterrors() != 0;
    Agnode_t *const a = agnode(graph, "a", 0);
    Agedge_t *const out = agfstout(graph, a);
    Agedge_t *const in = agfstin(graph, a);
    double apart = 1000;
    if (out != NULL && in != NULL && ED_spl(out) != NULL &&
        ED_spl(in) != NULL && ED_spl(out)->size == 1 &&
        ED_spl(in)->size == 1) {
      const bezier from = ED_spl(out)->list[0];
      const bezier to = ED_spl(in)->list[0];
      const pointf leaves = from.sflag ? from.sp : from.list[0];
      const pointf arrives = to.eflag ? to.ep : to.list[to.size - 1];
      apart = hypot(leaves.x - arrives.x, leaves.y - arrives.y);
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
    if (failed || apart > 3) {
      fprintf(stderr,
              "a compass point between neighbours: rankdir=%s, port %s, error"
              " %d, the two ends %.1f points apart\n",
              dirs[at / 2], ports[at % 2], failed, apart);
      return 1;
    }
  }
  /* A record's corner: its two sides are turned with its place, or the
   * route of the two nodes has no way in and the edge is lost. */
  Agraph_t *graph = agmemread(
      "digraph { n0 [shape=box];"
      " n2 [shape=record, label=\"<f0> z|\\{k\\}|w w w\"];"
      " { rank=same; n0; n2 } n0 -> n2:sw }");
  if (graph == NULL) {
    fputs("a compass point at a record's corner: no graph read\n", stderr);
    return 1;
  }
  agreseterrors();
  gvLayout(gvc, graph, "dot");
  const int failed = agreseterrors() != 0;
  Agedge_t *const e = agfstout(graph, agnode(graph, "n0", 0));
  const int drawn = e != NULL && ED_spl(e) != NULL;
  gvFreeLayout(gvc, graph);
  agclose(graph);
  if (failed || !drawn) {
    fprintf(stderr,
            "a compass point at a record's corner: error %d, drawn %d\n",
            failed, drawn);
    return 1;
  }
  return 0;
}

/* Three edges between two nodes of one rank, the first in a cluster, and
 * the other end one the cluster's edges are not gone through from: a node
 * in no cluster, or one dot took out of its cluster. dot marked the third
 * edge as standing behind the first and listed it nowhere: it was left out
 * of the drawing, or reported lost. Every edge must be drawn. */
static int a_twin_between_clusters_listed(GVC_t *gvc) {
  static const char *const graphs[] = {
      "digraph { newrank=true; subgraph cluster_a { n } { rank=same; n; m }"
      " n -> m; n -> m [label=\"L\"]; n -> m; r -> n; m -> z; }",
      "digraph {"
      " subgraph cluster_0 { subgraph cluster_1 { } }"
      " subgraph cluster_2 { subgraph cluster_3 { } }"
      " subgraph cluster_4 { n3; }"
      " subgraph cluster_5 {"
      " subgraph cluster_6 { subgraph cluster_7 { n0 -> n3 [minlen=0]; } }"
      " { rank=same; n2; n1; } }"
      " { rank=same; n0; n0; }"
      " n0 -> n3 [xlabel=\"X\", headport=w]; n3 -> n1;"
      " n3 -> n0 [minlen=0, label=\"L\", tailport=s]; n0 -> n3; }",
  };
  for (size_t i = 0; i < sizeof(graphs) / sizeof(graphs[0]); i++) {
    Agraph_t *graph = agmemread(graphs[i]);
    if (graph == NULL) {
      fprintf(stderr, "a twin between clusters, %zu: no graph read\n", i);
      return 1;
    }
    agreseterrors();
    gvLayout(gvc, graph, "dot");
    int failed = agreseterrors() != 0;
    int undrawn = 0;
    for (Agnode_t *n = agfstnode(graph); n != NULL; n = agnxtnode(graph, n)) {
      for (Agedge_t *e = agfstout(graph, n); e != NULL;
           e = agnxtout(graph, e)) {
        if (ED_spl(e) == NULL || ED_spl(e)->size == 0) {
          undrawn++;
        }
      }
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
    if (failed || undrawn != 0) {
      fprintf(stderr,
              "a twin between clusters, %zu: error %d, %d edges not drawn\n",
              i, failed, undrawn);
      return 1;
    }
  }
  return 0;
}

/* ordering and a layout dot gives up while it orders the ranks: the edges
 * ordering makes between a node's neighbours stay listed, some ending at
 * nodes dot made, which are freed with the layout. Freeing the layout must
 * not go through them. The freed blocks are kept, as above, so that a read
 * of one finds it overwritten. dot reports an error for this graph. */
static int an_ordered_layout_given_up_freed(GVC_t *gvc) {
  Agraph_t *graph = agmemread(
      "digraph { ordering=in; subgraph cluster_0 { subgraph cluster_1 { n5 }"
      " n2 -> n1 } { rank=min; n1; n5 } n3 -> n5; n1 -> n5 }");
  if (graph == NULL) {
    fputs("ordered and given up: no graph read\n", stderr);
    return 1;
  }
  agreseterrors();
  freed_is_kept = 1;
  gvLayout(gvc, graph, "dot");
  int given_up = agreseterrors() != 0;
  gvFreeLayout(gvc, graph);
  freed_is_kept = 0;
  agclose(graph);
  if (!given_up) {
    fputs("ordered and given up: not the layout dot gives up\n", stderr);
    return 1;
  }
  return 0;
}

/* newrank and a layout that ends before dot takes out the nodes it fills a
 * cluster's empty ranks with: they were left in the graph, three more with
 * each layout. A layout dot gives up while it positions the nodes ends so,
 * and so does one that phase=3 stops there, which is what this graph asks
 * for: no graph known is given up there since concentrate lays this one
 * out. The three are in the graph when gvLayout comes back; after each
 * layout freed the graph must have its own five nodes and no subgraph of
 * dot's.
 * A subgraph of that name in a graph without newrank is the caller's own,
 * and stays. */
static int newrank_fill_gone_with_a_layout_given_up(GVC_t *gvc) {
  Agraph_t *graph = agmemread(
      "digraph { phase=3; concentrate=true; newrank=true;"
      " subgraph cluster_0 { n0; n1; n2; } subgraph cluster_1 { n3; n4; }"
      " n3 -> n2 [lhead=cluster_0, label=\"L\"]; n3 -> n0; n1 -> n2;"
      " n3 -> n1 [ltail=cluster_0]; n1 -> n4; }");
  if (graph == NULL) {
    fputs("newrank fill: no graph read\n", stderr);
    return 1;
  }
  for (int round = 0; round < 3; round++) {
    gvLayout(gvc, graph, "dot");
    if (agnnodes(graph) != 8) {
      fprintf(stderr, "newrank fill: %d nodes in layout %d, for 5 and 3 more\n",
              agnnodes(graph), round);
      return 1;
    }
    gvFreeLayout(gvc, graph);
    if (agnnodes(graph) != 5 || agsubg(graph, "_new_rank", 0) != NULL) {
      fprintf(stderr, "newrank fill: %d nodes after layout %d, for 5\n",
              agnnodes(graph), round);
      return 1;
    }
  }
  agclose(graph);
  Agraph_t *own = agmemread(
      "digraph { subgraph _new_rank { a; b } a -> b; c -> a }");
  if (own == NULL) {
    fputs("newrank fill: no graph read\n", stderr);
    return 1;
  }
  gvLayout(gvc, own, "dot");
  gvFreeLayout(gvc, own);
  const int kept = agnnodes(own) == 3 && agnedges(own) == 2 &&
                   agsubg(own, "_new_rank", 0) != NULL;
  agclose(own);
  if (!kept) {
    fputs("newrank fill: the graph's own subgraph was taken out\n", stderr);
    return 1;
  }
  return 0;
}

/* newrank and a subgraph "_new_rank" of the graph's own: dot keeps the nodes
 * it fills a cluster's empty ranks with in a subgraph of that name, and took
 * every node of it out of the graph, the graph's own too, before it routed
 * the edges. The first graph has a cluster with an empty rank and is laid
 * out; the second is stopped by phase=3 with dot's nodes still in it, as a
 * layout dot gives up while it positions the nodes is. After each layout,
 * and once it is freed, the graph must have its own nodes and edges and the
 * subgraph its own two nodes. */
static int newrank_keeps_a_subgraph_of_that_name(GVC_t *gvc) {
  static const struct {
    const char *text;
    int nodes, edges, stopped;
  } graphs[] = {
      {"digraph { newrank=true; subgraph _new_rank { a; b }"
       " subgraph cluster_0 { x; z } x -> y -> z; a -> b; c -> a }",
       6, 4, 0},
      {"digraph { phase=3; concentrate=true; newrank=true;"
       " subgraph _new_rank { n0; n3 }"
       " subgraph cluster_0 { n0; n1; n2; } subgraph cluster_1 { n3; n4; }"
       " n3 -> n2 [lhead=cluster_0, label=\"L\"]; n3 -> n0; n1 -> n2;"
       " n3 -> n1 [ltail=cluster_0]; n1 -> n4; }",
       5, 5, 1},
  };
  for (size_t at = 0; at < sizeof(graphs) / sizeof(graphs[0]); at++) {
    Agraph_t *graph = agmemread(graphs[at].text);
    if (graph == NULL) {
      fputs("newrank subgraph: no graph read\n", stderr);
      return 1;
    }
    for (int round = 0; round < 6; round++) {
      if (round % 2 == 0) {
        agreseterrors();
        gvLayout(gvc, graph, "dot");
        if (agreseterrors() != 0) {
          fprintf(stderr, "newrank subgraph: graph %zu not laid out\n", at);
          return 1;
        }
      } else {
        gvFreeLayout(gvc, graph);
      }
      Agraph_t *own = agsubg(graph, "_new_rank", 0);
      const int fill = round % 2 == 0 && graphs[at].stopped ? -1 : 0;
      if (own == NULL || agnnodes(own) < 2 || (fill == 0 && agnnodes(own) != 2) ||
          agnnodes(graph) < graphs[at].nodes ||
          (fill == 0 && agnnodes(graph) != graphs[at].nodes) ||
          agnedges(graph) != graphs[at].edges) {
        fprintf(stderr,
                "newrank subgraph: graph %zu has %d nodes and %d edges at step"
                " %d, for %d and %d\n",
                at, agnnodes(graph), agnedges(graph), round, graphs[at].nodes,
                graphs[at].edges);
        return 1;
      }
    }
    agclose(graph);
  }
  return 0;
}

/* With concentrate, the virtual edges merged away are kept in a record and
 * freed with the layout. A packed graph is laid out a component at a time,
 * and here clusters share nodes, so that components share edges: the second
 * component's ranking freed the virtual edge such an edge still named, which
 * concentrate had merged away in the first, and when the second component's
 * layout was given up, as this graph's is, the record of the first was walked
 * through the freed edge. The freed blocks are kept, as above, so that the
 * read finds them overwritten. dot reports errors for this graph: that the
 * process goes on is the check. */
static int a_packed_layout_given_up_after_a_merge(GVC_t *gvc) {
  Agraph_t *graph = agmemread(
      "digraph G2651 { pack=8; concentrate=true; subgraph cluster_0 { n1;"
      " subgraph cluster_1 { n2; subgraph cluster_2 { n1 -> n1 [minlen=0]; }"
      " { rank=same; n3; n0; } } { rank=same; n0; n1; } }"
      " subgraph cluster_3 { n2; n0 -> n3; subgraph cluster_4 {"
      " n1 -> n3 [headport=w]; n2; subgraph cluster_5 { n2 -> n3; } } }"
      " n0 [ordering=in]; n0 -> n3; n3 -> n1 [label=\"L\"];"
      " n2 -> n1 [dir=both]; n3 -> n1; n1 -> n0 [tailport=s]; n1 -> n1;"
      " n1 -> n3; n0 -> n1 [xlabel=\"X\", weight=5]; }");
  if (graph == NULL) {
    fputs("packed and merged: no graph read\n", stderr);
    return 1;
  }
  agreseterrors();
  freed_is_kept = 1;
  gvLayout(gvc, graph, "dot");
  freed_is_kept = 0;
  if (agreseterrors() == 0) {
    fputs("packed and merged: not the layout dot gives up\n", stderr);
    return 1;
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  return 0;
}

/* What dot kept of a layout after gvFreeLayout, a graph for each: what an
 * edge into a cluster holds; an edge of a chain between a cluster and a node
 * more than a rank away; a cluster's matrices of flat edges; the graph's own
 * for every connected component but the last; the subgraph of the nodes
 * newrank fills a cluster's ranks with; the nodes and edges concentrate
 * merges away, twice; the edge mincross makes for one that runs leftward in
 * its rank. The least of them is 16 bytes
 * of the heap a rank, so each graph has enough of what leaked for the rounds
 * to cost wasm's memory a 64 KiB page, and more. The heap is measured where
 * it ends: after the rounds that let it settle, a library that keeps nothing
 * moves that by nothing. */
static int dot_keeps_nothing(GVC_t *gvc) {
  static const char *const graphs[] = {
      "digraph { subgraph cluster_x { d } a -> d; b -> d; c -> d }",
      "digraph { subgraph cluster_x { d } a -> b -> d; a -> d; d -> y -> z;"
      " d -> z }",
      "digraph {"
      " subgraph cluster_1 { { rank=same; a1 -> b1 } }"
      " subgraph cluster_2 { { rank=same; a2 -> b2 } }"
      " subgraph cluster_3 { { rank=same; a3 -> b3 } }"
      " subgraph cluster_4 { { rank=same; a4 -> b4 } }"
      " subgraph cluster_5 { { rank=same; a5 -> b5 } }"
      " subgraph cluster_6 { { rank=same; a6 -> b6 } }"
      " subgraph cluster_7 { { rank=same; a7 -> b7 } }"
      " subgraph cluster_8 { { rank=same; a8 -> b8 } } }",
      "digraph {"
      " { rank=same; a1 -> b1 } { rank=same; a2 -> b2 }"
      " { rank=same; a3 -> b3 } { rank=same; a4 -> b4 }"
      " { rank=same; a5 -> b5 } { rank=same; a6 -> b6 }"
      " { rank=same; a7 -> b7 } { rank=same; a8 -> b8 }"
      " { rank=same; a9 -> b9 } }",
      "digraph { newrank=true;"
      " subgraph cluster_0 { n0; n2; n2 -> n3 [minlen=2]; }"
      " subgraph cluster_1 { label=\"C1\"; n1; n3; }"
      " n4 -> n2 [tailport=e]; n4 -> n0; n1 -> n0 [xlabel=\"X2\"]; n0 -> n4;"
      " n3 -> n4; }",
      "digraph { concentrate=true; subgraph cluster_0 { label=\"C0\"; }"
      " n4 -> n0 [tailport=e]; n0 -> n1 [weight=5]; n0 -> n1; n0 -> n2;"
      " n0 -> n2; n0 -> n2; n3 -> n3; n1 -> n2 [tailport=n, samehead=h1];"
      " n0 -> n4 [tailport=s]; n4 -> n1; n0 -> n2; n1 -> n4;"
      " n1 -> n3 [label=\"L12\"]; n1 -> n2 [label=\"L13\"]; }",
      "digraph { newrank=true; concentrate=true; splines=false; mclimit=0.2;"
      " n0; n1; n2; subgraph cluster_1 { n0; n1; n2; n1 -> n1 [weight=0]; }"
      " subgraph cluster_0 { } n2 -> n1 [minlen=2]; n0 -> n2;"
      " n0 -> n2 [label=\"L3\", sametail=t1]; n1 -> n2 [label=\"L4\"];"
      " n0 -> n1 [minlen=3]; n1 -> n2; n1 -> n2; n2 -> n1; }",
      "digraph { n3 -> n0; n2 -> n0 [constraint=false];"
      " { rank=same; n2; n0 } }",
  };
  enum { settle = 20, rounds = 1000 };
  for (size_t k = 0; k < sizeof graphs / sizeof graphs[0]; k++) {
    Agraph_t *graph = agmemread(graphs[k]);
    if (graph == NULL) {
      fputs("dot keeps nothing: no graph read\n", stderr);
      return 1;
    }
    const char *end = NULL;
    for (int round = 0; round < settle + rounds; round++) {
      if (round == settle) {
        end = sbrk(0);
      }
      agreseterrors();
      if (gvLayout(gvc, graph, "dot") != 0 || agreseterrors() != 0) {
        fprintf(stderr, "dot keeps nothing: no layout of %s\n", graphs[k]);
        return 1;
      }
      gvFreeLayout(gvc, graph);
    }
    const long grew = (long)((const char *)sbrk(0) - end);
    if (grew != 0) {
      fprintf(stderr,
              "dot keeps nothing: the heap grew by %ld bytes over %d layouts "
              "of %s\n",
              grew, (int)rounds, graphs[k]);
      return 1;
    }
    agclose(graph);
  }
  return 0;
}

/* A graph laid out and freed leaves no block behind: the blocks handed out
 * and not freed are as many after twenty more layouts as after the first
 * five. The heap above grows a page at a time, and a block of a few bytes a
 * layout does not show there in a thousand of them. Each graph here left
 * one, or more. A graph marked as failing is one whose layout dot gives up,
 * which is freed all the same. */
static int dot_leaves_no_block(GVC_t *gvc) {
  static const struct {
    const char *graph;
    int fails;
  } cases[] = {
      {"digraph { ordering=in; n4 -> n5 [label=\"L\"]; n6 -> n5; }", 0},
      {"digraph { concentrate=true; ordering=in; n2 -> n3; n5 -> n3;"
       " n2 -> n1 [label=\"L\"]; }",
       0},
      {"digraph { pack=16; { n3; } }", 0},
      {"digraph { ordering=out; subgraph cluster_0 { } n3 -> n2;"
       " n3 -> n2 [tailport=s]; }",
       0},
      {"digraph { pack=8; a -> b; c -> d; }", 0},
      {"digraph { pack=16; subgraph cluster_0 { n0; label=\"C0\"; }"
       " subgraph cluster_1 { n0; } }",
       0},
      {"digraph { pack=16; subgraph cluster_0 { n0 -> n1 } subgraph cluster_1"
       " { n0 -> n1 [label=\"L\"] } a -> b }",
       0},
      {"digraph { pack=16; subgraph cluster_0 { n2; } { n1; } n4 -> n6;"
       " n4 -> n5; n6 -> n5 [constraint=false]; n7 -> n5 [headport=w];"
       " n2 -> n5 [label=\"L\"]; }",
       0},
      {"digraph { pack=16; concentrate=true; subgraph cluster_0 { n0 -> n4; }"
       " subgraph cluster_1 { } subgraph cluster_2 { } { rank=same; n4; }"
       " n3 -> n4; n1 -> n3 [label=\"L\"]; }",
       0},
      {"digraph { pack=16; concentrate=true; subgraph cluster_0 { n0 -> n2; }"
       " { rank=same; n2; } n1 -> n1 [label=\"L\"]; }",
       0},
      {"digraph { pack=8; subgraph cluster_0 { { n3; } } subgraph cluster_1"
       " { n5; n3 -> n4; } subgraph cluster_2 { n1 -> n0; }"
       " { rank=same; n5; n3; } n2 -> n0; n1 -> n5; n4 -> n5;"
       " n4 -> n4 [label=\"L\"]; }",
       1},
      {"digraph { subgraph cluster_0 { } n5 -> n4; n2 -> n0; n5 -> n0;"
       " n3 -> n4; n5 -> n3; n3 -> n0 [constraint=false];"
       " n5 -> n5 [label=\"L\"]; }",
       0},
      /* more graphs that left a block */
  };
  enum { settle = 5, rounds = 20 };
  /* What dot warns of in these graphs is not what is looked at. */
  const agerrlevel_t said = agseterr(AGMAX);
  for (size_t k = 0; k < sizeof cases / sizeof cases[0]; k++) {
    Agraph_t *graph = agmemread(cases[k].graph);
    if (graph == NULL) {
      fputs("dot leaves no block: no graph read\n", stderr);
      return 1;
    }
    long at = 0;
    for (int round = 0; round < settle + rounds; round++) {
      if (round == settle) {
        at = blocks_live;
      }
      agreseterrors();
      const int failed =
          gvLayout(gvc, graph, "dot") != 0 || agreseterrors() != 0;
      if (failed != cases[k].fails) {
        fprintf(stderr, "dot leaves no block: the layout of %s %s\n",
                cases[k].graph, failed ? "failed" : "did not fail");
        return 1;
      }
      gvFreeLayout(gvc, graph);
    }
    if (blocks_live != at) {
      fprintf(stderr,
              "dot leaves no block: %ld blocks left by %d layouts of %s\n",
              blocks_live - at, (int)rounds, cases[k].graph);
      return 1;
    }
    agclose(graph);
  }
  agseterr(said);
  return 0;
}

/* concentrate lays out a cluster one of whose ranks has no node of its: a
 * rank set took the node, or the rank is one a label stands in. It gave the
 * layout up ("rebuild_vlists: lead is null"), with pack and without. */
static int concentrate_with_a_cluster_rank_of_no_node(GVC_t *gvc) {
  static const char *const graphs[] = {
      "digraph G942 { pack=1; concentrate=true; subgraph cluster_0"
      " { n4; } subgraph cluster_1 { n3; n2; n3 -> n6; } subgraph"
      " cluster_2 { n3; label=\"C2\"; } { rank=same; n1; n2; } n0 ->"
      " n0 [label=\"L\", headport=n, samehead=h1]; n2 -> n1"
      " [headport=w]; n5 -> n3 []; n6 -> n7 []; n1 -> n5"
      " [label=\"L\"]; n2 -> n3 [label=\"L\", tailport=s]; }",
      "digraph G1136 { concentrate=true; subgraph cluster_0 { n7;"
      " n5; n7 -> n0; } { rank=same; n7; n6; } n2 -> n3"
      " [tailport=e]; n4 -> n3 [tailport=w]; n0 -> n2 []; n1 -> n2"
      " [minlen=3]; n3 -> n2 [label=\"L\"]; n2 -> n3 [label=\"L\"]; n7"
      " -> n0 [tailport=s]; n3 -> n5 [xlabel=\"X\", lhead=cluster_0];"
      " n5 -> n4 [headport=w, samehead=h1, constraint=false,"
      " ltail=cluster_0]; }",
  };
  for (size_t k = 0; k < sizeof graphs / sizeof graphs[0]; k++) {
    Agraph_t *graph = agmemread(graphs[k]);
    if (graph == NULL) {
      fputs("a cluster rank of no node: no graph read\n", stderr);
      return 1;
    }
    /* A node in two clusters, or in a rank set and a cluster, is said. */
    const agerrlevel_t said = agseterr(AGMAX);
    const int failed = gvLayout(gvc, graph, "dot") != 0;
    agseterr(said);
    if (failed) {
      fprintf(stderr, "a cluster rank of no node: no layout of %s\n", graphs[k]);
      return 1;
    }
    for (Agnode_t *n = agfstnode(graph); n != NULL; n = agnxtnode(graph, n)) {
      for (Agedge_t *e = agfstout(graph, n); e != NULL;
           e = agnxtout(graph, e)) {
        if (ED_spl(e) == NULL || ED_spl(e)->size == 0) {
          fprintf(stderr,
                  "a cluster rank of no node: an edge from %s to %s has no "
                  "drawing in %s\n",
                  agnameof(agtail(e)), agnameof(aghead(e)), graphs[k]);
          return 1;
        }
      }
    }
    agreseterrors();
    gvFreeLayout(gvc, graph);
    agclose(graph);
  }
  return 0;
}

/* A layout dot gave up is no layout: gvLayout says so, nothing is written
 * from it, and the next layout runs. A packed one was written with nodes dot
 * never reached, through no function. */
static int a_layout_given_up_is_not_drawn(GVC_t *gvc) {
  static const char text[] =
      "digraph { pack=8; subgraph cluster_0 { n1; n0; n3; } subgraph cluster_1"
      " { n2; n3; n1; label=\"C1\"; { rank=same; n2; n3; } } subgraph cluster_2"
      " { n0; n4; } { rank=same; n3; n1; } n0 -> n0 [xlabel=\"X\", minlen=2,"
      " weight=5]; n1 -> n3 [tailport=w]; }";
  const agerrlevel_t said = agseterr(AGMAX);
  Agraph_t *graph = agmemread(text);
  if (graph == NULL) {
    fputs("a layout given up is not drawn: no graph read\n", stderr);
    return 1;
  }
  if (gvLayout(gvc, graph, "dot") == 0) {
    fputs("a layout given up is not drawn: gvLayout answers 0\n", stderr);
    return 1;
  }
  char *data = NULL;
  size_t length = 0;
  if (gvRenderData(gvc, graph, "plain", &data, &length) == 0) {
    fputs("a layout given up is not drawn: it was written\n", stderr);
    return 1;
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  agreseterrors();
  agseterr(said);
  graph = agmemread("digraph { a -> b }");
  if (graph == NULL || gvLayout(gvc, graph, "dot") != 0 ||
      gvRenderData(gvc, graph, "plain", &data, &length) != 0) {
    fputs("a layout given up is not drawn: the next layout is not made\n",
          stderr);
    return 1;
  }
  gvFreeRenderData(data);
  gvFreeLayout(gvc, graph);
  agclose(graph);
  return 0;
}

/* Edges that share ends between two neighbours in a rank are all drawn. The
 * route of one went through a box too thin to keep, and the boxes were
 * counted as if it had been kept: the edges were lost. */
static int no_edge_lost_to_a_thin_box(GVC_t *gvc) {
  static const char *const graphs[] = {
      "digraph { rankdir=RL; n0 [shape=invhouse, width=0.27, height=1,"
      " peripheries=0]; n1 [shape=house]; { rank=same; n0; n1; }"
      " n1 -> n0 [sametail=t1, samehead=h2, label=\"x\\ny\"];"
      " n0 -> n1 [sametail=t1, samehead=h1];"
      " n1 -> n0 [sametail=t2, samehead=h1];"
      " n1 -> n0 [sametail=t1, samehead=h1];"
      " n0 -> n1 [sametail=t1, samehead=h2, label=\"x\\ny\"];"
      " up [shape=hexagon]; up -> n0 [samehead=h2, sametail=t1]; }",
      "digraph { rankdir=RL; n0 [shape=invhouse]; n1 [shape=cylinder,"
      " width=1.25, height=0.3]; { rank=same; n1; n0; }"
      " n0 -> n1 [sametail=t1, label=\"L\", dir=back];"
      " n0 -> n1 [sametail=t2, label=\"L\"]; n0:e -> n1 [samehead=h1];"
      " n0 -> n1:sw [sametail=t1, label=\"a label\"];"
      " n1 -> n0 [sametail=t2]; up [shape=hexagon]; up -> n0; up -> n0; }",
  };
  for (size_t k = 0; k < sizeof graphs / sizeof graphs[0]; k++) {
    Agraph_t *graph = agmemread(graphs[k]);
    if (graph == NULL) {
      fputs("no edge lost to a thin box: no graph read\n", stderr);
      return 1;
    }
    agreseterrors();
    if (gvLayout(gvc, graph, "dot") != 0 || agreseterrors() != 0) {
      fprintf(stderr, "no edge lost to a thin box: no clean layout of %s\n",
              graphs[k]);
      return 1;
    }
    for (Agnode_t *n = agfstnode(graph); n != NULL; n = agnxtnode(graph, n)) {
      for (Agedge_t *e = agfstout(graph, n); e != NULL;
           e = agnxtout(graph, e)) {
        if (ED_spl(e) == NULL || ED_spl(e)->size == 0) {
          fprintf(stderr,
                  "no edge lost to a thin box: an edge from %s to %s has no "
                  "drawing in %s\n",
                  agnameof(agtail(e)), agnameof(aghead(e)), graphs[k]);
          return 1;
        }
      }
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
  }
  return 0;
}

/* The places of a, b and c in one layout of the text under the engine, or
 * nonzero. */
static int places_of_three(GVC_t *gvc, const char *engine, const char *text,
                           pointf at[3]) {
  Agraph_t *graph = agmemread(text);
  if (graph == NULL || gvLayout(gvc, graph, engine) != 0) {
    fprintf(stderr, "a weight past a million: no layout of %s under %s\n", text,
            engine);
    return 1;
  }
  static const char *const names[] = {"a", "b", "c"};
  for (int k = 0; k < 3; k++) {
    at[k] = ND_coord(agnode(graph, (char *)names[k], 0));
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  return 0;
}

/* A weight past a million is a million, not unset: dot keeps the edge
 * straight, as upstream's does, and fdp, which reads a weight as a double,
 * places the nodes as it does for a million. */
static int a_weight_past_a_million_kept(GVC_t *gvc) {
  pointf heavy[3];
  pointf million[3];
  if (places_of_three(gvc, "dot",
                      "digraph { a -> b [weight=2000000]; a -> c; b -> d;"
                      " c -> d [weight=5]; }",
                      heavy) != 0) {
    return 1;
  }
  if (heavy[0].x != heavy[1].x) {
    fprintf(stderr,
            "a weight past a million: dot has a at %g and b at %g, not one "
            "above the other\n",
            heavy[0].x, heavy[1].x);
    return 1;
  }
  static const char two[] =
      "digraph { a -> b [weight=2000000]; a -> c; b -> d; c -> d [weight=5];"
      " d -> a; b -> c; }";
  static const char one[] =
      "digraph { a -> b [weight=1000000]; a -> c; b -> d; c -> d [weight=5];"
      " d -> a; b -> c; }";
  if (places_of_three(gvc, "fdp", two, heavy) != 0 ||
      places_of_three(gvc, "fdp", one, million) != 0) {
    return 1;
  }
  for (int k = 0; k < 3; k++) {
    if (heavy[k].x != million[k].x || heavy[k].y != million[k].y) {
      fputs("a weight past a million: fdp places a node another way than for "
            "a million\n",
            stderr);
      return 1;
    }
  }
  return 0;
}

/* What removes overlaps by Voronoi cells leaves no block: it kept the corners
 * of every cell but the first node's, of every round. */
static int overlap_removal_leaves_no_block(GVC_t *gvc) {
  static const char text[] =
      "digraph { splines=false; overlap=false; n0 [fixedsize=true]; n1;"
      " n1 -> n0; n0 -> n1 [headlabel=\"H\"]; }";
  Agraph_t *graph = agmemread(text);
  if (graph == NULL) {
    fputs("overlap removal leaves no block: no graph read\n", stderr);
    return 1;
  }
  enum { settle = 5, rounds = 20 };
  long at = 0;
  for (int round = 0; round < settle + rounds; round++) {
    if (round == settle) {
      at = blocks_live;
    }
    agreseterrors();
    if (gvLayout(gvc, graph, "fdp") != 0 || agreseterrors() != 0) {
      fputs("overlap removal leaves no block: no layout\n", stderr);
      return 1;
    }
    gvFreeLayout(gvc, graph);
  }
  if (blocks_live != at) {
    fprintf(stderr,
            "overlap removal leaves no block: %ld blocks left by %d layouts\n",
            blocks_live - at, (int)rounds);
    return 1;
  }
  agclose(graph);
  return 0;
}

/* Every engine gives every node a place that is a number and every edge a
 * line of numbers. A place that is none stopped what places labels, or what
 * looks for the middle of an edge. */
static int every_node_at_a_number(GVC_t *gvc) {
  static const struct {
    const char *engine;
    const char *graph;
  } cases[] = {
      {"osage",
       "digraph { subgraph cluster_0 { n0; } subgraph cluster_1 {"
       " n0; label=\"C1\"; } n0 -> n1 [xlabel=\"X\"]; }"},
      {"osage",
       "digraph { subgraph cluster_0 { n0; n3; n1; } subgraph"
       " cluster_1 { n0; n3; } subgraph cluster_2 { n0; n3; n1;"
       " label=\"C2\"; } n2 -> n3 [xlabel=\"X\"]; }"},
      {"twopi",
       "digraph { ranksep=\"0\"; overlap=prism; n0 -> n1; n0 -> n2"
       " [label=\"L\"]; }"},
      {"sfdp",
       "digraph { K=0; n2 -> n1 [headlabel=\"H\"]; }"},
      {"sfdp",
       "digraph { smoothing=graph_dist; n0 -> n0; }"},
      {"sfdp",
       "digraph { splines=spline; overlap=prism; n3; n1 -> n0; n0"
       " -> n3; n2 -> n3 [label=\"L\"]; }"},
      {"sfdp",
       "digraph { overlap=false; n0; n2 [shape=plaintext]; n3"
       " [shape=polygon, skew=\"-1,-1\"]; n1 -> n1 [xlabel=\"X\"]; n0"
       " -> n2; n3 -> n2; }"},
      {"neato",
       "digraph { overlap=scale; a [pos=\"0,0!\"]; b [pos=\"0,0!\"]; a"
       " -> b [label=\"L\"]; }"},
      {"neato",
       "digraph { overlap=scalexy; a [pos=\"0,0!\"]; b [pos=\"0,0!\"];"
       " c [pos=\"0,0!\"]; a -> b [label=\"L\"]; b -> c; }"},
      {"twopi",
       "digraph { overlap=scale; n4 -> n3 [weight=\"0\"]; n2 -> n1"
       " [headlabel=\"H\"]; }"},
      {"sfdp",
       "digraph { repulsiveforce=\"1e5\"; n0 -> n1 [label=\"L\"]; }"},
      /* more graphs that left a node nowhere */
  };
  /* What the engines say of these graphs is not what is looked at. */
  const agerrlevel_t said = agseterr(AGMAX);
  for (size_t k = 0; k < sizeof cases / sizeof cases[0]; k++) {
    Agraph_t *graph = agmemread(cases[k].graph);
    if (graph == NULL) {
      fputs("every node at a number: no graph read\n", stderr);
      return 1;
    }
    if (gvLayout(gvc, graph, cases[k].engine) != 0) {
      fprintf(stderr, "every node at a number: no layout of %s under %s\n",
              cases[k].graph, cases[k].engine);
      return 1;
    }
    for (Agnode_t *n = agfstnode(graph); n != NULL; n = agnxtnode(graph, n)) {
      int numbers = isfinite(ND_coord(n).x) && isfinite(ND_coord(n).y);
      for (Agedge_t *e = agfstout(graph, n); e != NULL && numbers;
           e = agnxtout(graph, e)) {
        for (size_t b = 0; ED_spl(e) != NULL && b < ED_spl(e)->size; b++) {
          const bezier line = ED_spl(e)->list[b];
          for (size_t p = 0; p < line.size; p++) {
            numbers = numbers && isfinite(line.list[p].x) &&
                      isfinite(line.list[p].y);
          }
        }
      }
      if (!numbers) {
        fprintf(stderr,
                "every node at a number: %s or an edge from it is at none in "
                "%s under %s\n",
                agnameof(n), cases[k].graph, cases[k].engine);
        return 1;
      }
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
  }
  agreseterrors();
  agseterr(said);
  return 0;
}

/* neato too leaves no block: it kept the edges' weights of every layout of a
 * graph that declares weight. */
static int neato_leaves_no_block(GVC_t *gvc) {
  Agraph_t *graph = agmemread("digraph { n2 -> n4; n1 -> n5 [weight=0]; }");
  if (graph == NULL) {
    fputs("neato leaves no block: no graph read\n", stderr);
    return 1;
  }
  enum { settle = 5, rounds = 20 };
  long at = 0;
  for (int round = 0; round < settle + rounds; round++) {
    if (round == settle) {
      at = blocks_live;
    }
    agreseterrors();
    if (gvLayout(gvc, graph, "neato") != 0 || agreseterrors() != 0) {
      fputs("neato leaves no block: no layout\n", stderr);
      return 1;
    }
    gvFreeLayout(gvc, graph);
  }
  if (blocks_live != at) {
    fprintf(stderr, "neato leaves no block: %ld blocks left by %d layouts\n",
            blocks_live - at, (int)rounds);
    return 1;
  }
  agclose(graph);
  return 0;
}

/* A root's edge taken into a subgraph that lacks one of its nodes, by its ID
 * and by its name: agidedge and agedge put the edge in without the node, and
 * wrote through the pointer to where the subgraph had it, which was null. */
static int an_edge_taken_into_a_subgraph(void) {
  Agraph_t *graph = agmemread(
      "digraph { subgraph cluster_s { a; b } subgraph cluster_t { c } d;"
      " a -> c; b -> c; c -> d; b -> d [key=named] }");
  if (graph == NULL) {
    fputs("edge into a subgraph: no graph read\n", stderr);
    return 1;
  }
  Agraph_t *sub = agsubg(graph, "cluster_t", 0);
  Agnode_t *b = agnode(graph, "b", 0);
  Agnode_t *c = agnode(graph, "c", 0);
  Agnode_t *d = agnode(graph, "d", 0);
  Agedge_t *cd = agedge(graph, c, d, NULL, 0);
  if (sub == NULL || b == NULL || c == NULL || d == NULL || cd == NULL) {
    fputs("edge into a subgraph: not the graph that was written\n", stderr);
    return 1;
  }
  if (agidedge(sub, c, d, AGID(cd), 1) == NULL || agnnodes(sub) != 2 ||
      agnedges(sub) != 1 || agsubnode(sub, d, 0) == NULL) {
    fprintf(stderr,
            "edge into a subgraph, by ID: %d nodes and %d edges, want 2 and 1\n",
            agnnodes(sub), agnedges(sub));
    return 1;
  }
  if (agedge(sub, b, d, "named", 1) == NULL || agnnodes(sub) != 3 ||
      agnedges(sub) != 2 || agsubnode(sub, b, 0) == NULL) {
    fprintf(stderr,
            "edge into a subgraph, by name: %d nodes and %d edges, want 3 and 2\n",
            agnnodes(sub), agnedges(sub));
    return 1;
  }
  if (agclose(graph) != 0) {
    fputs("edge into a subgraph: the graph did not close\n", stderr);
    return 1;
  }
  return 0;
}

/* A root's edge taken into a subgraph by its ID, the two nodes given the
 * other way round: in an undirected graph it is the same edge, and agidedge
 * asked the root one way alone and answered NULL. In a directed graph the
 * other way round is another edge, and stays NULL. */
static int an_edge_taken_in_either_way_round(void) {
  static const struct {
    const char *text;
    int found;
  } graphs[] = {
      {"graph { subgraph s { x } a -- b }", 1},
      {"digraph { subgraph s { x } a -> b }", 0},
  };
  for (size_t at = 0; at < sizeof(graphs) / sizeof(graphs[0]); at++) {
    Agraph_t *graph = agmemread(graphs[at].text);
    if (graph == NULL) {
      fputs("edge either way: no graph read\n", stderr);
      return 1;
    }
    Agraph_t *sub = agsubg(graph, "s", 0);
    Agnode_t *a = agnode(graph, "a", 0);
    Agnode_t *b = agnode(graph, "b", 0);
    Agedge_t *ab = a != NULL && b != NULL ? agedge(graph, a, b, NULL, 0) : NULL;
    if (sub == NULL || ab == NULL) {
      fputs("edge either way: not the graph that was written\n", stderr);
      return 1;
    }
    Agedge_t *taken = agidedge(sub, b, a, AGID(ab), 1);
    const int want = graphs[at].found;
    if ((taken != NULL) != want || agnedges(sub) != want ||
        agnnodes(sub) != 1 + 2 * want || agnedges(graph) != 1 ||
        (want && AGID(taken) != AGID(ab))) {
      fprintf(stderr,
              "edge either way: graph %zu has %d nodes and %d edges in the"
              " subgraph, want %d and %d\n",
              at, agnnodes(sub), agnedges(sub), 1 + 2 * want, want);
      return 1;
    }
    if (agclose(graph) != 0) {
      fputs("edge either way: the graph did not close\n", stderr);
      return 1;
    }
  }
  return 0;
}

/* walked <graph>: the nodes agfstnode and agnxtnode give. */
static int walked(Agraph_t *graph) {
  int count = 0;
  for (Agnode_t *n = agfstnode(graph); n != NULL; n = agnxtnode(graph, n)) {
    count++;
  }
  return count;
}

/* Two nodes put one before the other, and back: agnodebefore gave a node a
 * sequence number past the last one counted, the next call or the next node
 * made was given the same, and a graph's set keeps one node a number. And a
 * node put before itself, which moved it: the next node made asserted. */
static int nodes_reordered_twice(void) {
  Agraph_t *graph =
      agmemread("digraph G { a; b; c; subgraph s { a; c; subgraph t { a } } }");
  if (graph == NULL) {
    fputs("reorder: no graph read\n", stderr);
    return 1;
  }
  Agraph_t *sub = agsubg(graph, "s", 0);
  Agnode_t *a = agnode(graph, "a", 0);
  Agnode_t *b = agnode(graph, "b", 0);
  if (sub == NULL || a == NULL || b == NULL) {
    fputs("reorder: not the graph that was written\n", stderr);
    return 1;
  }
  if (agnodebefore(a, b) != 0 || agnodebefore(b, a) != 0) {
    fputs("reorder: agnodebefore failed\n", stderr);
    return 1;
  }
  if (walked(graph) != 3 || walked(sub) != 2) {
    fprintf(stderr, "reorder: %d nodes walked in the root and %d in s, want 3 and 2\n",
            walked(graph), walked(sub));
    return 1;
  }
  if (agnodebefore(a, b) != 0 || agnode(graph, "d", 1) == NULL ||
      walked(graph) != 4 || agnnodes(graph) != 4) {
    fprintf(stderr, "reorder: %d nodes walked after one more is made, want 4\n",
            walked(graph));
    return 1;
  }
  if (agnodebefore(a, a) != 0 || agnode(graph, "e", 1) == NULL ||
      walked(graph) != 5 || agnnodes(graph) != 5) {
    fprintf(stderr, "reorder: %d nodes walked and %d counted after a node is put before itself, want 5\n",
            walked(graph), agnnodes(graph));
    return 1;
  }
  if (agclose(graph) != 0) {
    fputs("reorder: the graph did not close\n", stderr);
    return 1;
  }
  return 0;
}

/* agcopyattr returns 0 for a copy made. It returned 1, its answer for a
 * failure, when no attribute of the objects' kind was declared. */
static int nothing_to_copy_is_no_failure(void) {
  Agraph_t *graph = agmemread("digraph { a -> b }");
  if (graph == NULL) {
    fputs("copy: no graph read\n", stderr);
    return 1;
  }
  Agnode_t *a = agnode(graph, "a", 0);
  Agnode_t *b = agnode(graph, "b", 0);
  if (a == NULL || b == NULL || agcopyattr(a, b) != 0 ||
      agcopyattr(graph, graph) != 0) {
    fputs("copy: agcopyattr failed with nothing to copy\n", stderr);
    return 1;
  }
  if (agcopyattr(graph, a) == 0) {
    fputs("copy: agcopyattr copied a graph's attributes to a node\n", stderr);
    return 1;
  }
  agclose(graph);
  return 0;
}

/* A graph read, laid out with no error and written: every node at a place
 * that is a number, every edge with a line of such places, nothing written
 * as "nan", and, where asked, no two nodes at one place. */
static int drawn_at_numbers(GVC_t *gvc, const char *engine, const char *text,
                            int apart, const char *what) {
  Agraph_t *graph = agmemread(text);
  if (graph == NULL) {
    fprintf(stderr, "%s: no graph read\n", what);
    return 1;
  }
  agreseterrors();
  if (gvLayout(gvc, graph, engine) != 0 || agreseterrors() != 0) {
    fprintf(stderr, "%s: no layout\n", what);
    return 1;
  }
  for (Agnode_t *n = agfstnode(graph); n != NULL; n = agnxtnode(graph, n)) {
    if (!isfinite(ND_coord(n).x) || !isfinite(ND_coord(n).y)) {
      fprintf(stderr, "%s: a node at no number\n", what);
      return 1;
    }
    for (Agnode_t *m = agnxtnode(graph, n); apart && m != NULL;
         m = agnxtnode(graph, m)) {
      if (ND_coord(n).x == ND_coord(m).x && ND_coord(n).y == ND_coord(m).y) {
        fprintf(stderr, "%s: two nodes at one place\n", what);
        return 1;
      }
    }
    for (Agedge_t *e = agfstout(graph, n); e != NULL; e = agnxtout(graph, e)) {
      if (ED_spl(e) == NULL || ED_spl(e)->size == 0) {
        fprintf(stderr, "%s: an edge not drawn\n", what);
        return 1;
      }
      for (size_t b = 0; b < ED_spl(e)->size; b++) {
        for (size_t p = 0; p < ED_spl(e)->list[b].size; p++) {
          if (!isfinite(ED_spl(e)->list[b].list[p].x) ||
              !isfinite(ED_spl(e)->list[b].list[p].y)) {
            fprintf(stderr, "%s: an edge through no number\n", what);
            return 1;
          }
        }
      }
    }
  }
  char *data = NULL;
  size_t length = 0;
  if (gvRenderData(gvc, graph, "svg", &data, &length) != 0 || length == 0) {
    fprintf(stderr, "%s: not written\n", what);
    return 1;
  }
  if (strstr(data, "nan") != NULL) {
    fprintf(stderr, "%s: written with a place that is no number\n", what);
    return 1;
  }
  gvFreeRenderData(data);
  gvFreeLayout(gvc, graph);
  agclose(graph);
  return 0;
}

/* neato's mode=sgd asserted it made a term for every pair of nodes: it makes
 * none for two with no path between them, and a graph in two pieces with a
 * pinned node stopped there. */
static int sgd_in_more_than_one_piece(GVC_t *gvc) {
  return drawn_at_numbers(
      gvc, "neato",
      "graph { mode=sgd; a [pos=\"0,1!\"]; b; c [pos=\"2,0!\"]; b -- a; }", 0,
      "sgd in more than one piece");
}

/* sgd's step for two nodes at one place was 0 over 0: both got places that
 * are no numbers, and with a label on an edge the label placer stopped. */
static int sgd_two_nodes_at_one_place(GVC_t *gvc) {
  static const char *const graphs[] = {
      "graph { mode=sgd; a [pos=\"1,8\"]; b [pos=\"1,8!\"]; a -- b [len=3]; }",
      "graph { splines=true; mode=sgd; a [pos=\"1,8\"]; b [pos=\"1,8!\"];"
      " b -- b [headlabel=\"H\"]; b -- b [label=\"L\", xlabel=\"X\"];"
      " a -- b [xlabel=\"X\", len=3]; }",
  };
  for (size_t k = 0; k < sizeof(graphs) / sizeof(graphs[0]); k++) {
    if (drawn_at_numbers(gvc, "neato", graphs[k], 1,
                         "sgd, two nodes at one place") != 0) {
      return 1;
    }
  }
  return 0;
}

/* fdp's splines=compound took the first cluster in an edge's way from a
 * list that is empty when there is none, and stopped. */
static int fdp_compound_with_nothing_in_the_way(GVC_t *gvc) {
  static const char *const graphs[] = {
      "graph { splines=compound; a; b; b -- a; }",
      "graph { splines=compound; subgraph cluster_0 { a; b; } a -- a; b -- a; }",
  };
  for (size_t k = 0; k < sizeof(graphs) / sizeof(graphs[0]); k++) {
    if (drawn_at_numbers(gvc, "fdp", graphs[k], 0,
                         "fdp, compound with nothing in the way") != 0) {
      return 1;
    }
  }
  return 0;
}

/* A vee, a crow turned round, with arrowsize=0: its width is worked out
 * over the size, and its points were written as "nan". */
static int a_vee_of_no_size(GVC_t *gvc) {
  static const char *const graphs[] = {
      "digraph { a -> b [arrowhead=vee, arrowsize=0]; }",
      "digraph { edge [dir=both, arrowsize=0, penwidth=30]; a -> b"
      " [arrowhead=ovee, arrowtail=vee]; b -> b [arrowhead=lvee]; }",
  };
  for (size_t k = 0; k < sizeof(graphs) / sizeof(graphs[0]); k++) {
    if (drawn_at_numbers(gvc, "dot", graphs[k], 0, "a vee of no size") != 0) {
      return 1;
    }
  }
  return 0;
}

/* An arrowsize too small to tell an arrowhead's points apart stopped on an
 * assertion of its shape. */
static int an_arrowhead_too_small_to_draw(GVC_t *gvc) {
  static const char *const graphs[] = {
      "digraph { edge [arrowsize=\"1e-99\"]; a -> b }",
      "digraph { edge [arrowsize=\"1e-15\", arrowhead=crow]; a -> b; b -> b }",
      "digraph { edge [arrowsize=\"1e-20\", arrowhead=vee, penwidth=0.01];"
      " a -> b }",
      "digraph { edge [arrowsize=\"1e-32\", arrowhead=diamond, penwidth=30,"
      " dir=both]; a -> b }",
  };
  for (size_t k = 0; k < sizeof(graphs) / sizeof(graphs[0]); k++) {
    if (drawn_at_numbers(gvc, "dot", graphs[k], 0,
                         "an arrowhead too small to draw") != 0) {
      return 1;
    }
  }
  return 0;
}

/* neato left nodes at places that are no numbers for places and a length
 * near the largest it takes, and the label placer stopped on them. The
 * layout fails with an error, and the next one is laid out. */
static int a_place_that_is_no_number_is_no_layout(GVC_t *gvc) {
  Agraph_t *graph = agmemread(
      "graph { n1 [pos=\"7e5,-3e5!\"]; n1 -- n5 [label=\"L\"];"
      " n1 -- n4 [len=1000000, label=\"L\"]; n0 -- n1; }");
  if (graph == NULL) {
    fputs("a place that is no number: no graph read\n", stderr);
    return 1;
  }
  const agerrlevel_t said = agseterr(AGMAX);
  agreseterrors();
  const int refused = gvLayout(gvc, graph, "neato") != 0;
  const int errors = agreseterrors();
  char *data = NULL;
  size_t length = 0;
  const int written = gvRenderData(gvc, graph, "plain", &data, &length) == 0;
  agreseterrors();
  agseterr(said);
  if (!refused || errors == 0 || written) {
    fputs("a place that is no number: laid out, no error, or written\n",
          stderr);
    return 1;
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  return drawn_at_numbers(gvc, "neato", "graph { a -- b [label=\"L\"]; }", 1,
                          "after a place that is no number");
}

/* Edge weights that sum past an int across one cut: dot said so and exited,
 * which stops the instance. The layout fails with that error, and a chain of
 * as many such edges, where no cut holds more than one, is laid out. */
static int weights_that_sum_past_an_int(GVC_t *gvc) {
  enum { edges = 2200 };
  for (int chain = 0; chain < 2; chain++) {
    Agraph_t *graph = agopen("heavy", Agdirected, NULL);
    if (graph == NULL || agattr_text(graph, AGEDGE, "weight", "1000000") == NULL) {
      fputs("weights past an int: no graph\n", stderr);
      return 1;
    }
    Agnode_t *from = agnode(graph, "n", 1);
    for (int k = 0; k < edges; k++) {
      char name[16];
      snprintf(name, sizeof(name), "n%d", k);
      Agnode_t *to = agnode(graph, name, 1);
      if (from == NULL || to == NULL || agedge(graph, from, to, NULL, 1) == NULL) {
        fputs("weights past an int: no edge\n", stderr);
        return 1;
      }
      if (chain) {
        from = to;
      }
    }
    const agerrlevel_t said = agseterr(AGMAX);
    agreseterrors();
    const int refused = gvLayout(gvc, graph, "dot") != 0;
    const int errors = agreseterrors();
    agseterr(said);
    if (chain ? (refused || errors != 0) : (!refused || errors == 0)) {
      fprintf(stderr, "weights past an int: %s\n",
              chain ? "a chain not laid out" : "a star laid out, or no error");
      return 1;
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
  }
  return 0;
}

/* Parallel edges whose weights sum past an int were merged into one of a
 * weight below 0, and network simplex read before its arrays. */
static int parallel_weights_past_an_int(GVC_t *gvc) {
  enum { edges = 2200 };
  Agraph_t *graph = agopen("heavy", Agdirected, NULL);
  if (graph == NULL || agattr_text(graph, AGEDGE, "weight", "1000000") == NULL) {
    fputs("parallel weights past an int: no graph\n", stderr);
    return 1;
  }
  Agnode_t *a = agnode(graph, "a", 1);
  Agnode_t *b = agnode(graph, "b", 1);
  for (int k = 0; k < edges; k++) {
    char name[16];
    snprintf(name, sizeof(name), "e%d", k);
    if (a == NULL || b == NULL || agedge(graph, a, b, name, 1) == NULL) {
      fputs("parallel weights past an int: no edge\n", stderr);
      return 1;
    }
  }
  agreseterrors();
  if (gvLayout(gvc, graph, "dot") != 0 || agreseterrors() != 0) {
    fputs("parallel weights past an int: no layout\n", stderr);
    return 1;
  }
  for (Agedge_t *e = agfstout(graph, a); e != NULL; e = agnxtout(graph, e)) {
    if (ED_spl(e) == NULL) {
      fputs("parallel weights past an int: an edge not drawn\n", stderr);
      return 1;
    }
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  return 0;
}

/* A neato -n layout that fails for a node with no place left places read in
 * points: the next graph's two nodes, pinned 72 inches apart, landed 1 inch
 * apart. */
static int a_failed_nop_leaves_inches(GVC_t *gvc) {
  extern int Nop;
  Agraph_t *graph = agmemread("graph { a [pos=\"10,10\"]; b; a -- b; }");
  if (graph == NULL) {
    fputs("a failed neato -n: no graph read\n", stderr);
    return 1;
  }
  const agerrlevel_t said = agseterr(AGMAX);
  Nop = 2;
  gvLayout(gvc, graph, "neato");
  Nop = 0;
  const int errors = agreseterrors();
  agseterr(said);
  gvFreeLayout(gvc, graph);
  agclose(graph);
  if (errors == 0) {
    fputs("a failed neato -n: it did not fail\n", stderr);
    return 1;
  }
  graph = agmemread("graph { a [pos=\"72,0!\"]; b [pos=\"0,0!\"]; a -- b; }");
  if (graph == NULL) {
    fputs("a failed neato -n: no second graph read\n", stderr);
    return 1;
  }
  agreseterrors();
  if (gvLayout(gvc, graph, "neato") != 0 || agreseterrors() != 0) {
    fputs("a failed neato -n: no layout after it\n", stderr);
    return 1;
  }
  const Agnode_t *a = agnode(graph, "a", 0);
  const Agnode_t *b = agnode(graph, "b", 0);
  const double apart = ND_coord(a).x - ND_coord(b).x;
  if (apart < 72 * 72 - 1 || apart > 72 * 72 + 1) {
    fprintf(stderr, "a failed neato -n: 72 inches read as %g points\n", apart);
    return 1;
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  return 0;
}

/* twopi with a root that names no node, in a graph of one node: the centre
 * it answered with was null, and its name was read. The root is the node. */
static int twopi_root_that_is_no_node(GVC_t *gvc) {
  Agraph_t *graph = agmemread("graph { root=x; a; }");
  if (graph == NULL) {
    fputs("twopi, a root that is no node: no graph read\n", stderr);
    return 1;
  }
  const agerrlevel_t said = agseterr(AGMAX);
  const int refused = gvLayout(gvc, graph, "twopi") != 0;
  agreseterrors();
  agseterr(said);
  const char *root = agget(graph, "root");
  if (refused || root == NULL || strcmp(root, "a") != 0) {
    fprintf(stderr, "twopi, a root that is no node: root is %s\n",
            root != NULL ? root : "not set");
    return 1;
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  return 0;
}

/* A graph with no node and splines=polyline left a block with each layout
 * under neato and fdp: the visibility graph's, which has no row to free it
 * by. */
static int no_node_leaves_no_block(GVC_t *gvc) {
  static const char *const engines[] = {"neato", "fdp"};
  for (size_t k = 0; k < sizeof(engines) / sizeof(engines[0]); k++) {
    Agraph_t *graph = agmemread("digraph { splines=polyline; }");
    if (graph == NULL) {
      fputs("no node leaves no block: no graph read\n", stderr);
      return 1;
    }
    enum { settle = 5, rounds = 20 };
    long at = 0;
    for (int round = 0; round < settle + rounds; round++) {
      if (round == settle) {
        at = blocks_live;
      }
      agreseterrors();
      if (gvLayout(gvc, graph, engines[k]) != 0 || agreseterrors() != 0) {
        fprintf(stderr, "no node leaves no block: no layout under %s\n",
                engines[k]);
        return 1;
      }
      gvFreeLayout(gvc, graph);
    }
    if (blocks_live != at) {
      fprintf(stderr, "no node leaves no block: %ld blocks left by %d layouts"
                      " under %s\n", blocks_live - at, (int)rounds, engines[k]);
      return 1;
    }
    agclose(graph);
  }
  return 0;
}

/* A root rendered after one of its subgraphs was laid out read layout
 * records its other nodes and edges do not have, and stopped. It is not laid
 * out, and says so; the subgraph is written, and the root once laid out. */
static int a_root_is_not_its_subgraph(GVC_t *gvc) {
  Agraph_t *graph = agmemread("digraph { subgraph s { a -> b } b -> c }");
  Agraph_t *sub = graph != NULL ? agsubg(graph, "s", 0) : NULL;
  if (sub == NULL) {
    fputs("a root is not its subgraph: no graph read\n", stderr);
    return 1;
  }
  agreseterrors();
  if (gvLayout(gvc, sub, "dot") != 0 || agreseterrors() != 0) {
    fputs("a root is not its subgraph: no layout of the subgraph\n", stderr);
    return 1;
  }
  char *data = NULL;
  size_t length = 0;
  const agerrlevel_t said = agseterr(AGMAX);
  const int written = gvRenderData(gvc, graph, "plain", &data, &length) == 0;
  agreseterrors();
  agseterr(said);
  if (written) {
    fputs("a root is not its subgraph: the root was written\n", stderr);
    return 1;
  }
  if (gvRenderData(gvc, sub, "plain", &data, &length) != 0 || length == 0) {
    fputs("a root is not its subgraph: the subgraph was not written\n", stderr);
    return 1;
  }
  gvFreeRenderData(data);
  gvFreeLayout(gvc, sub);
  if (gvLayout(gvc, graph, "dot") != 0 ||
      gvRenderData(gvc, graph, "plain", &data, &length) != 0 || length == 0) {
    fputs("a root is not its subgraph: the root laid out was not written\n",
          stderr);
    return 1;
  }
  gvFreeRenderData(data);
  gvFreeLayout(gvc, graph);
  agclose(graph);
  return 0;
}

/* The walk back along a path that was not found read before its array and
 * did not end. */
static int a_path_that_was_not_found(GVC_t *gvc) {
  Agraph_t *graph = agmemread(
      "digraph { splines=compound; overlap=prism;"
      " n3 [pos=\"0,1e6\", width=1000];"
      " n1 -> n0 [label=\"L\"]; n3 -> n1 [label=\"L\"]; n0 -> n2;"
      " n3 -> n0 [lp=\"100,1e6\"]; }");
  if (graph == NULL) {
    fputs("a path that was not found: no graph read\n", stderr);
    return 1;
  }
  const agerrlevel_t said = agseterr(AGMAX);
  const int refused = gvLayout(gvc, graph, "fdp") != 0;
  agreseterrors();
  agseterr(said);
  for (Agnode_t *n = agfstnode(graph); !refused && n != NULL;
       n = agnxtnode(graph, n)) {
    for (Agedge_t *e = agfstout(graph, n); e != NULL; e = agnxtout(graph, e)) {
      if (ED_spl(e) == NULL) {
        fputs("a path that was not found: an edge not drawn\n", stderr);
        return 1;
      }
    }
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  return 0;
}

/* overlap=portho with a sep past what an edge's least length holds stopped
 * on an assertion. */
static int a_sep_past_a_least_length(GVC_t *gvc) {
  return drawn_at_numbers(
      gvc, "neato", "digraph { overlap=portho; sep=\"+1000000\"; a -> b; }", 1,
      "a sep past a least length");
}

/* start=self with more dimensions than nodes wrote past the array of the
 * directions it starts along, and the heap's own records with it. */
static int more_dimensions_than_nodes(GVC_t *gvc) {
  for (int round = 0; round < 3; round++) {
    if (drawn_at_numbers(gvc, "neato",
                         "graph { start=self; dim=10; a -- c; b -- c; }", 0,
                         "more dimensions than nodes") != 0) {
      return 1;
    }
  }
  return 0;
}

/* neato -n2 moving the nodes for a ratio freed the labels of every edge and
 * left the edges holding them, to be used and freed again. */
static int nop_keeps_labels_it_moves(GVC_t *gvc) {
  extern int Nop;
  int bad = 0;
  Nop = 2;
  for (int round = 0; round < 3 && !bad; round++) {
    bad = drawn_at_numbers(
        gvc, "neato",
        "graph { ratio=2; n0 [pos=\"100,0.5\"]; n1 [pos=\"72,999999\"];"
        " n1 -- n1; n0 -- n0 [pos=\"10,0 100,0 10,8 50,1\", taillabel=\"T\","
        " label=\"L\"]; }",
        0, "neato -n2 keeps the labels it moves");
  }
  Nop = 0;
  return bad;
}

/* mode=hier with an edge whose len is below 1: 0 over 0 for where its ends
 * should go, an empty block, and a stop asking for its last node. */
static int hier_with_a_short_edge(GVC_t *gvc) {
  return drawn_at_numbers(gvc, "neato",
                          "graph { mode=hier; a -- b [len=0.5]; c; }", 0,
                          "mode=hier with a short edge") != 0 ||
         drawn_at_numbers(gvc, "neato",
                          "digraph { mode=hier; levelsgap=0.5;"
                          " a -> b [len=0.5]; }",
                          0, "mode=hier with a short edge and a levelsgap") != 0 ||
         drawn_at_numbers(gvc, "neato",
                          "digraph { mode=hier; levelsgap=0.5; dim=3; n0; n1;"
                          " n5 -> n3; n6 -> n5; n5 -> n2 [len=2];"
                          " n3 -> n2 [len=0.000000001]; n6 -> n4 [len=10];"
                          " n1 -> n4 [len=0.999, weight=0]; n4 -> n3;"
                          " n4 -> n2 [len=0.5]; n1 -> n3 [len=0.000000001]; }",
                          0, "mode=hier with short edges and three dimensions");
}

/* splines=ortho in a drawing wider than an int holds: its sums of lengths
 * wrapped, and the queue they are kept in stopped on an assertion. */
static int ortho_in_a_drawing_past_an_int(GVC_t *gvc) {
  return drawn_at_numbers(
      gvc, "twopi",
      "digraph { splines=ortho; overlap=false; voro_margin=\"1e6\";"
      " n0 [width=72]; n5 -> n0; }",
      0, "ortho in a drawing past an int");
}

/* penwidth=0 with a crow, a vee or half an arrowhead: the corner of its
 * outline has no length, and the arrowhead's place was 0 over 0. */
static int an_arrowhead_with_no_pen_width(GVC_t *gvc) {
  static const char *const graphs[] = {
      "digraph { a -> b [arrowhead=crow, penwidth=0]; }",
      "digraph { a -> b [arrowhead=vee, penwidth=0]; b -> b [penwidth=0,"
      " arrowhead=lnormal]; }",
      "digraph { edge [dir=both, penwidth=0]; a -> b [arrowhead=rnormal,"
      " arrowtail=olcrow]; a -> c [arrowhead=inv, arrowtail=rcrow]; }",
  };
  for (size_t k = 0; k < sizeof(graphs) / sizeof(graphs[0]); k++) {
    if (drawn_at_numbers(gvc, "dot", graphs[k], 0,
                         "an arrowhead with no pen width") != 0) {
      return 1;
    }
  }
  return 0;
}

/* splines=ortho with a negative sep: the test for nodes that touch was made
 * on shrunk boxes, and the router stopped on the overlap. */
static int ortho_with_a_margin_that_shrinks(GVC_t *gvc) {
  const agerrlevel_t said = agseterr(AGMAX);
  const int bad = drawn_at_numbers(gvc, "sfdp",
                                   "digraph { splines=ortho; sep=\"-3\"; n0;"
                                   " n4 [width=10]; n4 -> n0; }",
                                   0, "ortho with a margin that shrinks");
  agseterr(said);
  return bad;
}

/* neato and fdp left a component 1e18 points wide, or a box a million
 * inches a side, and pack marked cells until no memory was left: an edge's
 * line, a component's own box with packmode=graph, a cluster's box; or the
 * loop over a box whose cells are numbered past 2^53 did not end. The
 * layout fails with an error. */
static int a_component_too_large_to_pack(GVC_t *gvc) {
  static const char *const cases[][2] = {
      {"neato",
       "digraph { inputscale=72; n0; n2 [pos=\"0,5e6\"];"
       " n3 [pos=\"71999999.5,-1000001!\"]; n4 [pos=\"1500000,1500000!\"];"
       " n5 [pos=\"5e6,0!\"];"
       " subgraph cluster_0 { n0; n1; bb=\"-1000001,0,71999999.5,7.2e7\"; }"
       " n0 -> n6 [len=0.001]; n0 -> n4; n6 -> n2 [len=1000000]; n3 -> n5;"
       " n4 -> n5; }"},
      {"neato",
       "graph { overlap=scale; packmode=\"graph\";"
       " a [pos=\"0,0!\", shape=box, width=\"1000\", height=\"1\"];"
       " b [pos=\"0.0000001,0!\", shape=box, width=\"1000\", height=\"1\"];"
       " c [pos=\"0,1000000!\"]; a -- c; d; }"},
      {"neato",
       "graph { overlap=scale;"
       " a [pos=\"0,0!\", shape=box, width=\"1000\", height=\"1\"];"
       " b [pos=\"1e-15,0!\", shape=box, width=\"1000\", height=\"1\"];"
       " c [pos=\"0,1000000!\"]; a -- c; d; }"},
      {"fdp",
       "graph { overlap=scale; subgraph cluster_x {"
       " a [pos=\"0,0!\", shape=box, width=\"1000\", height=\"1\"];"
       " b [pos=\"0.0000001,0!\", shape=box, width=\"1000\", height=\"1\"];"
       " c [pos=\"0,1000000!\"]; } a -- c; d; }"},
  };
  for (size_t k = 0; k < sizeof(cases) / sizeof(cases[0]); k++) {
    Agraph_t *graph = agmemread(cases[k][1]);
    if (graph == NULL) {
      fputs("a component too large to pack: no graph read\n", stderr);
      return 1;
    }
    const agerrlevel_t said = agseterr(AGMAX);
    agreseterrors();
    const int refused = gvLayout(gvc, graph, cases[k][0]) != 0;
    const int errors = agreseterrors();
    agseterr(said);
    if (!refused || errors == 0) {
      fprintf(stderr,
              "a component too large to pack: laid out, or no error (%zu)\n",
              k);
      return 1;
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
  }
  return 0;
}

/* A label placed for something past 1e16 points: the step the placer slid
 * it by no longer moved it, and the layout did not end. */
static int a_label_placed_far_away(GVC_t *gvc) {
  const agerrlevel_t said = agseterr(AGMAX);
  const int bad = drawn_at_numbers(
      gvc, "neato",
      "graph { pack=4; overlap=false;"
      " n2 [pos=\"326605.948,-240446.466\", label=L];"
      " n0 [pos=\"379097.153,404667.23\", label=L];"
      " n1 [pos=\"117393.734,418790.998!\", label=L];"
      " n3 [pos=\"-374356.133,-196601.725\", xlabel=x];"
      " n2 -- n0 [len=100000.0];"
      " n2 -- n1 [len=1, headlabel=h, taillabel=t];"
      " n1 -- n3 [len=1, label=e]; n2 -- n3 [len=1000.0, label=e]; }",
      0, "a label placed far away");
  agseterr(said);
  return bad;
}

/* splines=ortho over node boxes that overlap, with a sep that makes points
 * of the boxes tested, and over points nearer than the 2 points a side the
 * router gives each: the test passed, and the router stopped or hung. */
static int ortho_over_boxes_that_overlap(GVC_t *gvc) {
  const agerrlevel_t said = agseterr(AGMAX);
  const int bad = drawn_at_numbers(
      gvc, "neato",
      "graph { splines=ortho; sep=\"0.5\"; overlap=true;"
      " n3 [shape=box, width=2, height=1, pos=\"-0.012,0.188!\"];"
      " n1 [shape=box, width=2, height=0.5, pos=\"0.286,-0.267!\"];"
      " n2 [shape=box, width=2, height=1, pos=\"0.278,-0.26!\"];"
      " n0 [shape=box, width=0.5, height=1, pos=\"0.059,0.079!\"];"
      " n3 -- n1; n1 -- n2; n2 -- n0; n3 -- n0; }",
      0, "ortho over boxes that overlap") != 0 ||
      drawn_at_numbers(
          gvc, "neato",
          "graph { splines=ortho; overlap=true;"
          " node [shape=point, width=\"0.01\"]; a [pos=\"0,0!\"];"
          " b [pos=\"0.024552,0.024552!\"]; c [pos=\"1,0.8!\"];"
          " a -- b; a -- c; b -- c; }",
          0, "ortho over nodes thinner than their cells");
  agseterr(said);
  return bad;
}

/* One graph laid out twice in one instance: a place given with two
 * coordinates under dim=3 took its third from a generator seeded only
 * afterwards, and the second drawing differed from the first. */
static int one_graph_twice_one_drawing(GVC_t *gvc) {
  const char *text =
      "digraph { dim=\"3\"; n0; n1; n2 [pos=\"0.5,-2\"]; n3; n4;"
      " n5 [pos=\"1,0.5!\"]; n6; n7; n0 -> n1; n0 -> n2; n1 -> n3;"
      " n2 -> n4; n3 -> n5; n3 -> n6; n5 -> n7; }";
  char *first = NULL;
  for (int turn = 0; turn < 3; turn++) {
    Agraph_t *graph = agmemread(text);
    if (graph == NULL || gvLayout(gvc, graph, "neato") != 0) {
      fputs("one graph laid out twice: no layout\n", stderr);
      return 1;
    }
    char *data = NULL;
    size_t length = 0;
    if (gvRenderData(gvc, graph, "dot", &data, &length) != 0 || length == 0) {
      fputs("one graph laid out twice: not written\n", stderr);
      return 1;
    }
    if (first == NULL) {
      first = strdup(data);
    } else if (strcmp(first, data) != 0) {
      fputs("one graph laid out twice: two drawings\n", stderr);
      return 1;
    }
    gvFreeRenderData(data);
    gvFreeLayout(gvc, graph);
    agclose(graph);
  }
  free(first);
  return 0;
}

/* splines=ortho after overlap removal left nodes near 1e17 points: a cell
 * there has no height, the overlap test passed, and the router stopped. */
static int ortho_over_cells_with_no_height(GVC_t *gvc) {
  const agerrlevel_t said = agseterr(AGMAX);
  const int bad = drawn_at_numbers(
      gvc, "neato",
      "graph { splines=ortho; overlap=scale;"
      " node [shape=box, width=\"0.1\", height=\"1.0\"];"
      " f0 [pos=\"0.001,500000!\"]; f1 [pos=\"0.001000000036,500000!\"];"
      " f2 [pos=\"0.001000000072,500000!\"]; z [pos=\"0,0!\"];"
      " z2 [pos=\"0.000000000036,0!\"]; f0 -- f1; f1 -- f2; }",
      0, "ortho over cells with no height");
  agseterr(said);
  return bad;
}

/* ratio=fill with a size on a graph with no node: the scale was the size
 * over 0, and the bounding box was written as no number. */
static int a_ratio_on_no_node(GVC_t *gvc) {
  static const char *const engines[] = {"neato", "fdp", "twopi", "circo",
                                        "dot"};
  static const char *const texts[] = {"graph { ratio=fill; size=3; }",
                                      "graph { ratio=expand; size=3; }",
                                      "graph { ratio=2; }"};
  for (size_t e = 0; e < sizeof(engines) / sizeof(engines[0]); e++) {
    for (size_t t = 0; t < sizeof(texts) / sizeof(texts[0]); t++) {
      Agraph_t *graph = agmemread(texts[t]);
      if (graph == NULL || gvLayout(gvc, graph, engines[e]) != 0) {
        fprintf(stderr, "a ratio on no node, %s: no layout\n", engines[e]);
        return 1;
      }
      if (!isfinite(GD_bb(graph).LL.x) || !isfinite(GD_bb(graph).LL.y) ||
          !isfinite(GD_bb(graph).UR.x) || !isfinite(GD_bb(graph).UR.y)) {
        fprintf(stderr, "a ratio on no node, %s: a box that is no number\n",
                engines[e]);
        return 1;
      }
      gvFreeLayout(gvc, graph);
      agclose(graph);
    }
  }
  return 0;
}

/* packmode=array with a thousand million columns, then rows: a width or a
 * height was allocated for each, and the allocator exited the instance. */
static int an_array_of_too_many_columns(GVC_t *gvc) {
  return drawn_at_numbers(
             gvc, "neato",
             "graph { packmode=\"array_c1000000000\"; a -- b; c; }", 0,
             "an array of too many columns") != 0 ||
         drawn_at_numbers(
             gvc, "twopi",
             "graph { packmode=\"array_r2147483647\"; a -- b; c; d; }", 0,
             "an array of too many rows");
}

/* splines=ortho over a column of 1,500 boxes: the router called itself
 * once a trapezoid and ran out of call stack. */
static int ortho_over_a_tall_column(GVC_t *gvc) {
  enum { boxes = 1500 };
  char *text = malloc(64 * boxes + 256);
  if (text == NULL) {
    fputs("ortho over a tall column: no memory\n", stderr);
    return 1;
  }
  size_t at = (size_t)sprintf(
      text, "graph { splines=ortho; node [shape=box, width=1, height=0.5]; ");
  for (int i = 0; i < boxes; i++) {
    at += (size_t)sprintf(text + at, "n%d [pos=\"0,%d!\"]; ", i, i);
  }
  sprintf(text + at, "n0 -- n1; }");
  const agerrlevel_t said = agseterr(AGMAX);
  const int bad =
      drawn_at_numbers(gvc, "neato", text, 0, "ortho over a tall column");
  agseterr(said);
  free(text);
  return bad;
}

/* fdp, splines=compound, nodes that touch and three edges between two of
 * them: the fall back to straight edges walked a chain closed on itself. */
static int compound_falls_back_with_three_edges(GVC_t *gvc) {
  const agerrlevel_t said = agseterr(AGMAX);
  const int bad = drawn_at_numbers(
      gvc, "fdp",
      "graph { splines=compound;"
      " n4 [shape=ellipse, width=20, height=8, pos=\"-0.747,0.262!\"];"
      " n3 [shape=polygon, width=0.5, height=0.4, pos=\"-0.622,-0.966\"];"
      " n1 [shape=ellipse, width=8, height=8, pos=\"-0.131,0.259!\"];"
      " n5 [shape=circle, width=20, height=3, pos=\"-0.299,-0.911!\"];"
      " n2 [shape=polygon, width=0.5, height=0.4, pos=\"1.401,1.514!\"];"
      " n0 [shape=ellipse, width=20, height=20, pos=\"-1.524,-1.176!\"];"
      " n4 -- n3; n4 -- n1; n3 -- n5; n1 -- n2;"
      " n4 -- n0; n4 -- n0; n4 -- n0; }",
      0, "compound falls back with three edges");
  agseterr(said);
  return bad;
}

/* neato, mode=KK, model=mds then circuit, a path whose first edge is
 * three times as long as the others: the lengths were filed a row and a
 * column off, the last past the end of the table. */
static int kk_models_file_lengths_by_node(GVC_t *gvc) {
  static const char *const texts[] = {
      "graph { mode=KK; model=mds; a -- b [len=3]; b -- c [len=1];"
      " c -- d [len=1]; }",
      "graph { mode=KK; model=circuit; a -- b [len=3]; b -- c [len=1];"
      " c -- d [len=1]; }",
      "graph { pack=10; mode=KK; model=mds; x; y; z; a -- b [len=3];"
      " b -- c [len=1]; c -- d [len=1]; }"};
  for (size_t t = 0; t < sizeof(texts) / sizeof(texts[0]); t++) {
    Agraph_t *graph = agmemread(texts[t]);
    if (graph == NULL || gvLayout(gvc, graph, "neato") != 0) {
      fputs("kk models: no layout\n", stderr);
      return 1;
    }
    const pointf a = ND_coord(agnode(graph, "a", 0));
    const pointf b = ND_coord(agnode(graph, "b", 0));
    const pointf c = ND_coord(agnode(graph, "c", 0));
    const double ab = hypot(a.x - b.x, a.y - b.y);
    const double bc = hypot(b.x - c.x, b.y - c.y);
    if (!(ab > 2 * bc) || !(bc > 0)) {
      fprintf(stderr, "kk models, graph %zu: a to b %g, b to c %g\n", t, ab,
              bc);
      return 1;
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
  }
  const agerrlevel_t said = agseterr(AGMAX);
  const int bad = drawn_at_numbers(
      gvc, "neato",
      "graph { mode=\"KK\"; model=\"circuit\"; n0; n1; n2; n3; n4; n5; n6;"
      " n0 -- n4; n1 -- n3; n0 -- n2; n0 -- n1; n4 -- n5; }",
      0, "kk circuit on a graph that is not connected");
  agseterr(said);
  return bad;
}

/* fdp, packmode=aspect, three components: no places come back from the
 * packing, and the bounding box was read through a null pointer. Address 0
 * is the far end of the stack here, zeroes until something writes there, so
 * the check writes there first: places read from it show in the box. */
static int fdp_with_no_places_from_packing(GVC_t *gvc) {
  Agraph_t *graph =
      agmemread("graph { packmode=\"aspect\"; a -- b; c -- d; e; }");
  volatile unsigned long zero = 0;
  double *const low = (double *)zero;
  for (int i = 0; i < 6; i++) {
    low[i] = 1000.0 * (i + 1);
  }
  const int rc = graph == NULL ? -1 : gvLayout(gvc, graph, "fdp");
  for (int i = 0; i < 6; i++) {
    low[i] = 0;
  }
  if (rc != 0) {
    fputs("fdp with no places from packing: no layout\n", stderr);
    return 1;
  }
  const boxf bb = GD_bb(graph);
  if (bb.LL.x != 0 || bb.LL.y != 0 || !(bb.UR.x > 0) || !(bb.UR.y > 0) ||
      bb.UR.x > 400 || bb.UR.y > 400) {
    fprintf(stderr, "fdp with no places from packing: box %g,%g,%g,%g\n",
            bb.LL.x, bb.LL.y, bb.UR.x, bb.UR.y);
    return 1;
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  return 0;
}

/* osage, packmode=aspect: no places come back from the packing, and one
 * was read for each node through a null pointer. As for fdp above, the
 * check writes at address 0 first. */
static int osage_with_no_places_from_packing(GVC_t *gvc) {
  Agraph_t *graph =
      agmemread("graph { packmode=\"aspect\"; a -- b; c -- d; e; }");
  volatile unsigned long zero = 0;
  double *const low = (double *)zero;
  for (int i = 0; i < 12; i++) {
    low[i] = 1000.0 * (i + 1);
  }
  const int rc = graph == NULL ? -1 : gvLayout(gvc, graph, "osage");
  for (int i = 0; i < 12; i++) {
    low[i] = 0;
  }
  if (rc != 0) {
    fputs("osage with no places from packing: no layout\n", stderr);
    return 1;
  }
  const boxf bb = GD_bb(graph);
  if (!(fabs(bb.LL.x) < 400) || !(fabs(bb.LL.y) < 400) ||
      !(fabs(bb.UR.x) < 400) || !(fabs(bb.UR.y) < 400)) {
    fprintf(stderr, "osage with no places from packing: box %g,%g,%g,%g\n",
            bb.LL.x, bb.LL.y, bb.UR.x, bb.UR.y);
    return 1;
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  return 0;
}

/* neato, mode=KK, no node: the tables had no row, and the first row was
 * freed all the same, read from past the end of an empty block. */
static int kk_with_no_node(GVC_t *gvc) {
  for (int turn = 0; turn < 3; turn++) {
    Agraph_t *graph = agmemread("graph { mode=KK; }");
    if (graph == NULL || gvLayout(gvc, graph, "neato") != 0) {
      fputs("kk with no node: no layout\n", stderr);
      return 1;
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
  }
  return 0;
}

/* neato, mode=KK or sgd, pack set, one component: the tables of the root
 * graph were freed by nobody. */
static int kk_with_pack_frees_its_tables(GVC_t *gvc) {
  static const char *const texts[] = {
      "graph { mode=KK; pack=10; a -- b; }", "graph { mode=KK; pack=10; }",
      "graph { mode=sgd; pack=10; a -- b; b -- c; }",
      "graph { mode=KK; pack=10; a [pos=\"0,0!\"]; b -- c;"
      " d [pos=\"1,1!\"]; }"};
  for (size_t t = 0; t < sizeof(texts) / sizeof(texts[0]); t++) {
    long at = 0;
    for (int turn = 0; turn < 4; turn++) {
      if (turn == 1) {
        at = blocks_live;
      }
      Agraph_t *graph = agmemread(texts[t]);
      if (graph == NULL || gvLayout(gvc, graph, "neato") != 0) {
        fputs("kk with pack: no layout\n", stderr);
        return 1;
      }
      gvFreeLayout(gvc, graph);
      agclose(graph);
    }
    if (blocks_live != at) {
      fprintf(stderr, "kk with pack: %ld blocks left by three layouts of %s\n",
              blocks_live - at, texts[t]);
      return 1;
    }
  }
  return 0;
}

/* neato, mode=sgd, every node pinned: no term is made, and the first one
 * was read. The read changed no drawing, so this shows only that such a
 * graph is laid out with its nodes where they were pinned; the build's own
 * check is what tells that the read is gone. */
static int sgd_with_every_node_pinned(GVC_t *gvc) {
  static const char *const texts[] = {
      "graph { mode=sgd; a [pos=\"0,0!\"]; b [pos=\"1,0!\"]; a -- b; }",
      "graph { mode=sgd; a [pos=\"0,0!\"]; b [pos=\"1,0!\"]; a -- b; c -- d; }"};
  for (size_t t = 0; t < sizeof(texts) / sizeof(texts[0]); t++) {
    Agraph_t *graph = agmemread(texts[t]);
    if (graph == NULL || gvLayout(gvc, graph, "neato") != 0) {
      fputs("sgd with every node pinned: no layout\n", stderr);
      return 1;
    }
    {
      Agnode_t *a = agnode(graph, "a", 0);
      Agnode_t *b = agnode(graph, "b", 0);
      const double dx = ND_coord(b).x - ND_coord(a).x;
      const double dy = ND_coord(b).y - ND_coord(a).y;
      if (!(fabs(dx - 72) < 0.01) || !(fabs(dy) < 0.01)) {
        fprintf(stderr, "sgd with every node pinned: b is %g,%g from a\n", dx,
                dy);
        return 1;
      }
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
  }
  return 0;
}

/* neato: a layout with packing off freed after a layout with packing on
 * kept its node list and tables, and so did a nop layout. */
static int tables_freed_after_a_packed_layout(GVC_t *gvc) {
  static const struct {
    const char *engine;
    const char *graph;
  } cases[] = {
      {"neato", "graph { mode=KK; a -- b; b -- c; }"},
      {"nop", "graph { a [pos=\"0,0\"]; b [pos=\"72,0\"]; a -- b; }"}};
  for (size_t k = 0; k < sizeof(cases) / sizeof(cases[0]); k++) {
    long at = 0;
    for (int turn = 0; turn < 4; turn++) {
      if (turn == 1) {
        at = blocks_live;
      }
      Agraph_t *first = agmemread(cases[k].graph);
      Agraph_t *second = agmemread("graph { pack=10; x -- y; }");
      if (first == NULL || second == NULL ||
          gvLayout(gvc, first, cases[k].engine) != 0 ||
          gvLayout(gvc, second, "neato") != 0) {
        fputs("tables after a packed layout: no layout\n", stderr);
        return 1;
      }
      gvFreeLayout(gvc, first);
      gvFreeLayout(gvc, second);
      agclose(first);
      agclose(second);
    }
    if (blocks_live != at) {
      fprintf(stderr,
              "tables after a packed layout: %ld blocks left by three rounds"
              " under %s\n",
              blocks_live - at, cases[k].engine);
      return 1;
    }
  }
  return 0;
}

/* neato left nodes at places that are no numbers, and the Voronoi
 * adjustment that came next did not end. The layout fails with an error,
 * and the next one is laid out. */
static int a_place_that_is_no_number_is_not_adjusted(GVC_t *gvc) {
  Agraph_t *graph = agmemread(
      "graph { overlap=\"prism\"; sep=\"+20,10\"; n0 [pos=\"778421,0!\"];"
      " n1 [pos=\"-5,-109152\", shape=box]; n2 [pos=\"10,-3294!\"];"
      " n3 [pos=\"-967637,-98968!\", shape=record, label=\"{x|y}\","
      " width=1.5, height=3]; n4 [pos=\"-967637,-98968!\"];"
      " n5 [pos=\"6,743754!\", shape=box]; n1 -- n4 [len=3];"
      " n1 -- n3 [label=\"L\"]; n4 -- n1 [label=\"L\", taillabel=\"T\"]; }");
  if (graph == NULL) {
    fputs("a place that is no number, adjusted: no graph read\n", stderr);
    return 1;
  }
  const agerrlevel_t said = agseterr(AGMAX);
  agreseterrors();
  const int refused = gvLayout(gvc, graph, "neato") != 0;
  const int errors = agreseterrors();
  agseterr(said);
  if (!refused || errors == 0) {
    fputs("a place that is no number, adjusted: laid out, or no error\n",
          stderr);
    return 1;
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  return drawn_at_numbers(gvc, "neato", "graph { a -- b [label=\"L\"]; }", 1,
                          "after a place that is no number, adjusted");
}

/* ortho over a staircase of boxes: 2,000 make a search graph whose edges
 * no 32-bit instance holds, 2,200 one whose nodes it does not hold, and
 * 5,000 more rectangles than a maze is made for. Each allocation exited the
 * instance. No maze is made, the layout comes back, and the next graph gets
 * its maze. */
static int ortho_makes_no_maze_past_memory(GVC_t *gvc) {
  static const int boxes[] = {2000, 2200, 5000};
  for (size_t k = 0; k < sizeof(boxes) / sizeof(boxes[0]); k++) {
    char *text = malloc(64 * (size_t)boxes[k] + 256);
    if (text == NULL) {
      fputs("ortho past memory: no room for the graph's text\n", stderr);
      return 1;
    }
    size_t at = (size_t)sprintf(
        text,
        "graph { splines=ortho; node [shape=box, width=1.139, height=0.5];");
    for (int i = 0; i < boxes[k]; i++) {
      at += (size_t)sprintf(text + at, " n%d [pos=\"%d,%d\"];", i, 40 * i,
                            -60 * i);
    }
    sprintf(text + at, " n0 -- n1; }");
    Agraph_t *graph = agmemread(text);
    free(text);
    if (graph == NULL) {
      fputs("ortho past memory: no graph read\n", stderr);
      return 1;
    }
    const agerrlevel_t said = agseterr(AGMAX);
    const int rc = gvLayout(gvc, graph, "nop");
    agreseterrors();
    agseterr(said);
    if (rc != 0) {
      fprintf(stderr, "ortho past memory: no layout of %d boxes\n", boxes[k]);
      return 1;
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
  }
  return drawn_at_numbers(gvc, "neato",
                          "graph { splines=ortho; a -- b; b -- c; }", 2,
                          "after ortho past memory");
}

/* concentrate with several edges back between two nodes: the arrowhead came
 * from whichever of them a look-up by address found, and the drawing changed
 * with what had been allocated before. The same graph is laid out after
 * blocks of several sizes were allocated and freed, and after other graphs;
 * then a subgraph is, beside edges of the root that are not in it. */
static int concentrate_takes_the_same_arrowhead(GVC_t *gvc) {
  static const char text[] =
      "digraph { ordering=out; concentrate=true; n0 -> n0 [label=\"L2\","
      " sametail=t1]; n1 -> n0 [weight=1, dir=none, headlabel=\"h\"];"
      " n0 -> n1 [minlen=0, headlabel=\"h\"]; n0 -> n1 [label=\"L5\","
      " weight=5, constraint=false]; n1 -> n0; n2 -> n3 [headport=n];"
      " n0 -> n0 [dir=none, headlabel=\"h\"]; }";
  static const char *const before[] = {
      "digraph { subgraph cluster_0 { n6; } { rank=same; n0; n2; }"
      " n6 -> n0 [constraint=false]; n6 -> n0; }",
      "digraph { a -> b; b -> c; c -> a; }", "graph { x -- y; }"};
  char *first = NULL;
  size_t first_length = 0;
  const agerrlevel_t said = agseterr(AGMAX);
  for (int turn = 0; turn < 12; turn++) {
    void *held[8] = {0};
    for (int i = 0; i < turn % 8; i++) {
      held[i] = malloc((size_t)(24 + 40 * i * turn));
    }
    Agraph_t *other = agmemread(before[turn % 3]);
    if (other != NULL && gvLayout(gvc, other, "dot") == 0) {
      gvFreeLayout(gvc, other);
    }
    Agraph_t *graph = agmemread(text);
    char *data = NULL;
    size_t length = 0;
    const int failed = graph == NULL || gvLayout(gvc, graph, "dot") != 0 ||
                       gvRenderData(gvc, graph, "plain", &data, &length) != 0;
    for (int i = 0; i < 8; i++) {
      free(held[i]);
    }
    if (other != NULL) {
      agclose(other);
    }
    if (failed) {
      agseterr(said);
      fputs("concentrate, the same arrowhead: no drawing\n", stderr);
      return 1;
    }
    if (first == NULL) {
      first = data;
      first_length = length;
    } else {
      const int same =
          length == first_length && memcmp(data, first, length) == 0;
      gvFreeRenderData(data);
      if (!same) {
        agseterr(said);
        fprintf(stderr,
                "concentrate, the same arrowhead: turn %d has another"
                " drawing\n",
                turn);
        return 1;
      }
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
  }
  gvFreeRenderData(first);
  /* A subgraph laid out: the root's edges outside it have no layout record,
   * and what was read as theirs was whatever lay there. Each such edge is
   * given a record of this test's, which cgraph puts first among the
   * edge's records, filled with the mark of an undrawn edge; s is drawn the
   * same with or without an edge of the root between its two nodes, before
   * or after it. */
  static const char *const roots[] = {
      "digraph { concentrate=true; b; a; p3 -> q0 [color=red];"
      " subgraph s { b -> a; a -> b; } }",
      "digraph { concentrate=true; b; a; p3 -> q0 [color=red];"
      " a -> b [dir=none, penwidth=6, minlen=6, fontsize=6, weight=10];"
      " subgraph s { b -> a; a -> b; } }",
      "digraph { concentrate=true; b; a; p3 -> q0 [color=red];"
      " subgraph s { b -> a; a -> b; }"
      " a -> b [dir=none, penwidth=6, minlen=6, fontsize=6, weight=10]; }"};
  char *sub_first = NULL;
  for (int turn = 0; turn < 6; turn++) {
    Agraph_t *root = agmemread(roots[turn % 3]);
    Agraph_t *sub = root != NULL ? agsubg(root, "s", 0) : NULL;
    for (Agnode_t *n = sub != NULL ? agfstnode(root) : NULL; n != NULL;
         n = agnxtnode(root, n)) {
      for (Agedge_t *e = agfstout(root, n); e != NULL;
           e = agnxtout(root, e)) {
        if (!agcontains(sub, e)) {
          char *const mark = agbindrec(e, "smoke_undrawn", 512, 0);
          memset(mark + sizeof(Agrec_t), 6, 512 - sizeof(Agrec_t));
        }
      }
    }
    char *data = NULL;
    size_t length = 0;
    if (sub == NULL || gvLayout(gvc, sub, "dot") != 0 ||
        gvRenderData(gvc, sub, "dot", &data, &length) != 0) {
      agseterr(said);
      fputs("concentrate, the same arrowhead: no drawing of a subgraph\n",
            stderr);
      return 1;
    }
    const char *const edge = strstr(data, "b -> a");
    char *const drawn = strdup(edge != NULL ? edge : "");
    gvFreeRenderData(data);
    gvFreeLayout(gvc, sub);
    agclose(root);
    if (drawn == NULL || drawn[0] == '\0' ||
        (sub_first != NULL && strcmp(drawn, sub_first) != 0)) {
      agseterr(said);
      fprintf(stderr,
              "concentrate, the same arrowhead: turn %d draws the subgraph's"
              " edge another way\n",
              turn);
      return 1;
    }
    if (sub_first == NULL) {
      sub_first = drawn;
    } else {
      free(drawn);
    }
  }
  free(sub_first);
  agreseterrors();
  agseterr(said);
  return 0;
}

/* dot: an edge of a cluster that reaches a rank=min or rank=source node
 * left, each layout, the edge the ranking had turned round for it. */
static int edge_turned_round_at_a_min_rank_freed(GVC_t *gvc) {
  static const char *const graphs[] = {
      "digraph { subgraph cluster_1 { a; } { rank=min; b; } a -> b; }",
      "digraph { subgraph cluster_1 { a; } { rank=source; b; } a -> b;"
      " c -> b; }",
      "digraph { subgraph cluster_1 { label=\"C1\"; n5; n3; }"
      " { rank=min; n2; n5; } n4 -> n3; n3 -> n2 [tailport=c]; }"};
  const agerrlevel_t said = agseterr(AGMAX);
  for (size_t k = 0; k < sizeof(graphs) / sizeof(graphs[0]); k++) {
    long at = 0;
    for (int turn = 0; turn < 4; turn++) {
      if (turn == 1) {
        at = blocks_live;
      }
      Agraph_t *graph = agmemread(graphs[k]);
      if (graph == NULL || gvLayout(gvc, graph, "dot") != 0) {
        agseterr(said);
        fputs("edge turned round at a min rank: no layout\n", stderr);
        return 1;
      }
      gvFreeLayout(gvc, graph);
      agclose(graph);
    }
    if (blocks_live != at) {
      agseterr(said);
      fprintf(stderr,
              "edge turned round at a min rank: %ld blocks left by three"
              " rounds of graph %zu\n",
              blocks_live - at, k);
      return 1;
    }
  }
  agreseterrors();
  agseterr(said);
  return 0;
}

/* mode=hier with a len below 1 and a levelsgap: the two ends were at no
 * distance, and three nodes were drawn 724 inches wide. */
static int hier_short_edge_drawn_in_proportion(GVC_t *gvc) {
  static const char *const graphs[] = {
      "digraph { mode=hier; levelsgap=0.5; a -> b [len=3];"
      " a -> c [len=0.5]; }",
      "digraph { mode=hier; levelsgap=0.5; a -> b; a -> c [len=0.5]; }",
      "digraph { mode=hier; a -> b [len=3]; a -> c [len=0.5]; }"};
  for (size_t k = 0; k < sizeof(graphs) / sizeof(graphs[0]); k++) {
    Agraph_t *graph = agmemread(graphs[k]);
    char *data = NULL;
    size_t length = 0;
    double scale = 0, width = 0, height = 0;
    if (graph == NULL || gvLayout(gvc, graph, "neato") != 0 ||
        gvRenderData(gvc, graph, "plain", &data, &length) != 0 ||
        sscanf(data, "graph %lf %lf %lf", &scale, &width, &height) != 3) {
      fputs("mode=hier, a short edge in proportion: no drawing\n", stderr);
      return 1;
    }
    gvFreeRenderData(data);
    const double ax = ND_pos(agnode(graph, "a", 0))[0];
    const double cx = ND_pos(agnode(graph, "c", 0))[0];
    const double ay = ND_pos(agnode(graph, "a", 0))[1];
    const double cy = ND_pos(agnode(graph, "c", 0))[1];
    gvFreeLayout(gvc, graph);
    agclose(graph);
    if (!(width > 0 && width < 10 && height > 0 && height < 10)) {
      fprintf(stderr,
              "mode=hier, a short edge in proportion: graph %zu is %g by %g"
              " inches\n",
              k, width, height);
      return 1;
    }
    if (ax == cx && ay == cy) {
      fprintf(stderr,
              "mode=hier, a short edge in proportion: graph %zu has a and c"
              " at one place\n",
              k);
      return 1;
    }
  }
  return 0;
}

/* dot: several edges between two nodes of rank 1 in a graph with a labelled
 * edge were fitted below a rank before the first, and were not drawn. They
 * are drawn, between their nodes and the node of rank 0. */
static int flat_edges_of_rank_one_fit_below_rank_zero(GVC_t *gvc) {
  Agraph_t *graph = agmemread(
      "digraph { concentrate=true; subgraph cluster_1 { n1; n3;"
      " n0 -> n5 [dir=back]; { rank=same; n2; n0; } } { rank=sink; n6; }"
      " n6 -> n1 [tailport=c, weight=5]; n1 -> n4 [minlen=2];"
      " n4 -> n1 [minlen=0]; n4 -> n6 [label=\"L8\"]; n0 -> n2;"
      " n2 -> n0 [tailport=s, headport=n, weight=100];"
      " n2 -> n4 [headport=w, constraint=false]; n4 -> n2;"
      " n0 -> n2 [minlen=3]; n2 -> n0 [tailport=ne, samehead=h1]; }");
  const agerrlevel_t said = agseterr(AGMAX);
  if (graph == NULL || gvLayout(gvc, graph, "dot") != 0) {
    agseterr(said);
    fputs("flat edges of rank 1: no layout\n", stderr);
    return 1;
  }
  agseterr(said);
  Agnode_t *const n0 = agnode(graph, "n0", 0);
  Agnode_t *const n2 = agnode(graph, "n2", 0);
  Agnode_t *const n4 = agnode(graph, "n4", 0);
  int bad = ND_rank(n0) != 1 || ND_rank(n2) != 1 || ND_rank(n4) != 0;
  if (bad) {
    fputs("flat edges of rank 1: the nodes are in other ranks\n", stderr);
  }
  const double top = ND_coord(n4).y;
  const double bottom = ND_coord(n0).y;
  for (Agedge_t *e = agfstout(graph, n0); e != NULL && !bad;
       e = agnxtout(graph, e)) {
    if (aghead(e) != n2) {
      continue;
    }
    if (ED_spl(e) == NULL) {
      fputs("flat edges of rank 1: an edge between the two is not drawn\n",
            stderr);
      bad = 1;
      break;
    }
    for (size_t k = 0; k < ED_spl(e)->size && !bad; k++) {
      const bezier *const piece = &ED_spl(e)->list[k];
      for (size_t i = 0; i < piece->size; i++) {
        if (!(piece->list[i].y <= top && piece->list[i].y >= bottom)) {
          fprintf(stderr,
                  "flat edges of rank 1: a point at %g, outside %g to %g\n",
                  piece->list[i].y, bottom, top);
          bad = 1;
          break;
        }
      }
    }
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  return bad;
}

/* dot: a layout with ordering that failed for a node outside its ranks left
 * the ordering edges of the nodes not yet in a rank. */
static int ordering_edges_of_a_failed_layout_freed(GVC_t *gvc) {
  static const char text[] =
      "digraph { ordering=out; concentrate=true; subgraph cluster_1 {"
      " label=\"C1\"; n4; n1; n2 -> n0 [label=\"L1\", tailport=s, headport=s];"
      " subgraph cluster_2 { n3; n3 -> n2; } } { rank=source; n2; n1; }"
      " { rank=same; n0; n4; } { n3; } n0 -> n0 [label=\"L3\", weight=2];"
      " n3 -> n2; n2 -> n1 [tailport=s]; n0 -> n1; }";
  const agerrlevel_t said = agseterr(AGMAX);
  long at = 0;
  for (int turn = 0; turn < 4; turn++) {
    if (turn == 1) {
      at = blocks_live;
    }
    Agraph_t *graph = agmemread(text);
    if (graph == NULL || gvLayout(gvc, graph, "dot") == 0) {
      agseterr(said);
      fputs("ordering edges of a failed layout: the layout did not fail\n",
            stderr);
      return 1;
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
  }
  agreseterrors();
  agseterr(said);
  if (blocks_live != at) {
    fprintf(stderr,
            "ordering edges of a failed layout: %ld blocks left by three"
            " rounds\n",
            blocks_live - at);
    return 1;
  }
  return 0;
}

/* dot: an edge label with a height and no width, beside an xlabel to place,
 * failed an assertion of lblenclosing. */
static int xlabel_beside_a_label_with_no_width(GVC_t *gvc) {
  static const char *const texts[] = {
      "digraph { a -> b [label=\"\\n\"]; c -> d [xlabel=\"x\"]; }",
      "digraph { a -> b [label=\"\\l\\r\"]; a -> c [xlabel=\"x\"]; }",
  };
  for (size_t i = 0; i < sizeof(texts) / sizeof(texts[0]); i++) {
    Agraph_t *graph = agmemread(texts[i]);
    if (graph == NULL || gvLayout(gvc, graph, "dot") != 0) {
      fprintf(stderr, "xlabel beside a label with no width: graph %zu is not"
                      " laid out\n",
              i);
      return 1;
    }
    int placed = 0;
    for (Agnode_t *n = agfstnode(graph); n; n = agnxtnode(graph, n)) {
      for (Agedge_t *e = agfstout(graph, n); e; e = agnxtout(graph, e)) {
        if (ED_xlabel(e) && ED_xlabel(e)->set) {
          placed++;
        }
      }
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
    if (placed != 1) {
      fprintf(stderr, "xlabel beside a label with no width: graph %zu has %d"
                      " xlabels placed, not 1\n",
              i, placed);
      return 1;
    }
  }
  return 0;
}

/* A node in a rank set and in a cluster, and a node in two clusters: dot
 * takes each out of a cluster for the layout, and as Graphviz has it the
 * node stays out, so that a second layout is of another graph. The first
 * graph is one dot gives up on, and gave up on only once. */
static int a_layout_gives_back_what_it_took_from_a_cluster(GVC_t *gvc) {
  static const struct {
    const char *text, *cluster;
    int laid_out;
  } graphs[] = {
      {"digraph P3191 { ordering=out; concentrate=true; subgraph cluster_1 {"
       " label=\"C1\"; n4; n1; n2 -> n0 [label=\"L1\", tailport=s,"
       " headport=s]; subgraph cluster_2 { n3; n3 -> n2; } } { rank=source;"
       " n2; n1; } { rank=same; n0; n4; } { n3; } n0 -> n0 [label=\"L3\","
       " weight=2]; n3 -> n2; n2 -> n1 [tailport=s]; n0 -> n1; }",
       "cluster_1", 0},
      {"digraph { subgraph cluster_a { a; b; c; a -> b; b -> c; subgraph"
       " cluster_in { a; b; a -> b } } { rank=same; a; x } x -> c }",
       "cluster_a", 1},
      {"digraph { subgraph cluster_a { a; b; a -> b } subgraph cluster_b {"
       " b; c; b -> c; c -> b } a -> c }",
       "cluster_b", 1},
  };
  for (size_t i = 0; i < sizeof(graphs) / sizeof(graphs[0]); i++) {
    Agraph_t *graph = agmemread(graphs[i].text);
    Agraph_t *cluster =
        graph == NULL ? NULL : agsubg(graph, (char *)graphs[i].cluster, 0);
    if (cluster == NULL) {
      fprintf(stderr, "given back to a cluster: graph %zu is not read\n", i);
      return 1;
    }
    const int nodes = agnnodes(cluster);
    int edges = 0;
    char *first = NULL;
    for (int round = 0; round < 3; round++) {
      char *data = NULL;
      size_t length = 0;
      const int laid_out = gvLayout(gvc, graph, "dot") == 0;
      if (laid_out != graphs[i].laid_out ||
          (laid_out &&
           gvRenderData(gvc, graph, "plain", &data, &length) != 0)) {
        fprintf(stderr, "given back to a cluster: layout %d of graph %zu %s\n",
                round, i, laid_out ? "is made" : "is not made");
        return 1;
      }
      gvFreeLayout(gvc, graph);
      if (round == 0) {
        edges = agnedges(cluster);
        first = data;
        data = NULL;
      }
      if (agnnodes(cluster) != nodes || agnedges(cluster) != edges ||
          (data != NULL && strcmp(data, first) != 0)) {
        fprintf(stderr, "given back to a cluster: layout %d of graph %zu is"
                        " of another graph\n",
                round, i);
        return 1;
      }
      gvFreeRenderData(data);
    }
    gvFreeRenderData(first);
    agclose(graph);
  }
  agreseterrors();
  return 0;
}

/* A graph laid out again with no gvFreeLayout in between: as Graphviz has it
 * dot lays out over the layout still there and stops on an assertion. Each
 * layout is the first, and one free frees it. */
static int a_layout_not_freed_is_freed_by_the_next(GVC_t *gvc) {
  static const char *const engines[] = {"dot", "neato", "fdp", "circo",
                                        "twopi", "osage"};
  for (size_t i = 0; i < sizeof(engines) / sizeof(engines[0]); i++) {
    Agraph_t *graph = agmemread(
        "digraph { subgraph cluster_a { a; b; c; a -> b; b -> c; subgraph"
        " cluster_in { a; b; a -> b } } { rank=same; a; x } x -> c }");
    if (graph == NULL) {
      fputs("layout not freed: no graph read\n", stderr);
      return 1;
    }
    char *first = NULL;
    for (int round = 0; round < 3; round++) {
      char *data = NULL;
      size_t length = 0;
      if (gvLayout(gvc, graph, engines[i]) != 0 ||
          gvRenderData(gvc, graph, "plain", &data, &length) != 0) {
        fprintf(stderr, "layout not freed: %s layout %d is not made\n",
                engines[i], round);
        return 1;
      }
      if (first == NULL) {
        first = data;
      } else if (strcmp(data, first) != 0) {
        fprintf(stderr, "layout not freed: %s layout %d is not the first\n",
                engines[i], round);
        return 1;
      } else {
        gvFreeRenderData(data);
      }
    }
    gvFreeRenderData(first);
    gvFreeLayout(gvc, graph);
    agclose(graph);
  }
  return 0;
}

/* dot on a subgraph, under newrank: the nodes it fills a cluster's empty
 * ranks with are made in the root too, and as Graphviz has it they stay
 * there, one more with each layout. */
static int nodes_that_fill_ranks_leave_the_root(GVC_t *gvc) {
  Agraph_t *graph = agmemread(
      "digraph G { newrank=true; n6 -> n2 [weight=0]; n2 -> n5; subgraph"
      " cluster_1 { n3; n1; n5 -> n3; subgraph cluster_2 { n1 -> n5; n1 ->"
      " n1 [constraint=false]; n1; n1 -> n1; label=\"C2\"; subgraph"
      " cluster_3 { n3 -> n2; n1 -> n1; n1; } } n5; } }");
  Agraph_t *cluster = graph == NULL ? NULL : agsubg(graph, "cluster_1", 0);
  if (cluster == NULL) {
    fputs("nodes that fill ranks: no graph read\n", stderr);
    return 1;
  }
  const int nodes = agnnodes(graph), inside = agnnodes(cluster);
  for (int round = 0; round < 3; round++) {
    if (gvLayout(gvc, cluster, "dot") != 0) {
      fprintf(stderr, "nodes that fill ranks: layout %d is not made\n", round);
      return 1;
    }
    gvFreeLayout(gvc, cluster);
    if (agnnodes(graph) != nodes || agnnodes(cluster) != inside) {
      fprintf(stderr, "nodes that fill ranks: %d nodes in the root after"
                      " layout %d, %d before\n",
              agnnodes(graph), round, nodes);
      return 1;
    }
  }
  agclose(graph);
  return 0;
}

/* Two clusters of one root, each laid out by itself: as Graphviz has it the
 * one with an edge label leaves its note on the root, and the other is then
 * spaced as if it had edge labels too. */
static int a_subgraph_is_laid_out_whatever_was_before(GVC_t *gvc) {
  Agraph_t *graph = agmemread(
      "digraph G { subgraph cluster_A { a0 -> a1; a0 -> a2; } subgraph"
      " cluster_B { b0 -> b1 [label=\"L\"]; } }");
  Agraph_t *plain = graph == NULL ? NULL : agsubg(graph, "cluster_A", 0);
  Agraph_t *labelled = graph == NULL ? NULL : agsubg(graph, "cluster_B", 0);
  if (plain == NULL || labelled == NULL) {
    fputs("a subgraph after another: no graph read\n", stderr);
    return 1;
  }
  char *first = NULL;
  for (int round = 0; round < 2; round++) {
    char *data = NULL;
    size_t length = 0;
    if (gvLayout(gvc, plain, "dot") != 0 ||
        gvRenderData(gvc, plain, "plain", &data, &length) != 0) {
      fprintf(stderr, "a subgraph after another: layout %d is not made\n",
              round);
      return 1;
    }
    gvFreeLayout(gvc, plain);
    if (round == 0) {
      first = data;
      if (gvLayout(gvc, labelled, "dot") != 0) {
        fputs("a subgraph after another: the other is not laid out\n", stderr);
        return 1;
      }
      gvFreeLayout(gvc, labelled);
    } else if (strcmp(data, first) != 0) {
      fputs("a subgraph after another: its drawing is not the first\n",
            stderr);
      return 1;
    } else {
      gvFreeRenderData(data);
    }
  }
  gvFreeRenderData(first);
  agclose(graph);

  /* And the root after a subgraph: its record is the one the subgraph's
   * layout left. The label is taken off before the root is laid out, once
   * after the cluster's layout and once with no layout before. */
  char *drawn[2] = {NULL, NULL};
  for (int after = 0; after < 2; after++) {
    Agraph_t *whole = agmemread(
        "digraph G { subgraph cluster_A { subgraph x { a0; } a0 -> a1"
        " [label=\"L\"]; a0 -> a2; } }");
    Agraph_t *inside = whole == NULL ? NULL : agsubg(whole, "cluster_A", 0);
    Agedge_t *edge = inside == NULL ? NULL
                                    : agedge(whole, agnode(whole, "a0", 0),
                                             agnode(whole, "a1", 0), NULL, 0);
    size_t length = 0;
    if (edge == NULL || (after && gvLayout(gvc, inside, "dot") != 0)) {
      fputs("the root after a subgraph: nothing to lay out\n", stderr);
      return 1;
    }
    if (after)
      gvFreeLayout(gvc, inside);
    if (agset(edge, "label", "") != 0 || gvLayout(gvc, whole, "dot") != 0 ||
        gvRenderData(gvc, whole, "plain", &drawn[after], &length) != 0) {
      fputs("the root after a subgraph: the root is not laid out\n", stderr);
      return 1;
    }
    gvFreeLayout(gvc, whole);
    agclose(whole);
  }
  if (strcmp(drawn[0], drawn[1]) != 0) {
    fputs("the root after a subgraph: its drawing is not the one it has with"
          " no layout before\n",
          stderr);
    return 1;
  }
  gvFreeRenderData(drawn[0]);
  gvFreeRenderData(drawn[1]);
  return 0;
}

// A node deleted between a layout and its release is not read by the
// release, and a node the caller took out of a cluster in between is not put
// back in it with the edge of a node the layout had taken out.
static int a_layout_is_released_after_the_graph_changed(GVC_t *gvc) {
  static const char text[] =
      "digraph G264 { subgraph cluster_1 { n2; n3; n2 -> n3; subgraph"
      " cluster_11 { n2; n1; n1 -> n2 [label=\"L\"]; { rank=same; n1; n2; } }"
      " } { rank=sink; n1; n0; n3; } n3 -> n2 [label=\"L\"]; n3 -> n3"
      " [tailport=s]; n3 -> n1 [constraint=false]; n0 -> n1; n3 -> n3"
      " [weight=3]; n3 -> n3 [tailport=s]; n0 -> n0; n2 -> n3; }";
  for (int gone = 0; gone < 4; gone++) {
    Agraph_t *graph = agmemread(text);
    if (graph == NULL || gvLayout(gvc, graph, "dot") != 0) {
      fputs("released after a deletion: no layout\n", stderr);
      return 1;
    }
    Agnode_t *node = agfstnode(graph);
    for (int i = 0; i < gone; i++) {
      node = agnxtnode(graph, node);
    }
    agdelnode(graph, node);
    gvFreeLayout(gvc, graph);
    if (agnnodes(graph) != 3 || gvLayout(gvc, graph, "dot") != 0) {
      fprintf(stderr, "released after a deletion: node %d, no layout after\n",
              gone);
      return 1;
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
  }
  // A layout given up: the same, with the node deleted and with all of them.
  static const char given_up[] =
      "digraph G { concentrate=true; { rank=same; n1; } n0 -> n4; subgraph"
      " cluster_3 { n2; n0 -> n1; n0; label=\"C3\"; n1; } n2 -> n3; n0 -> n4;"
      " subgraph cluster_4 { n2; n3 -> n5 [label=\"L0\"]; n0; n0 -> n1; n1;"
      " subgraph cluster_5 { label=\"C5\"; n0; n2; subgraph cluster_6 { n0;"
      " n0 -> n0; n0 -> n0; } } n3; } subgraph cluster_1 { n3; n1; subgraph"
      " s2 { n5; n5 -> n5 [label=\"L6\"]; } n5; } { rank=min; n2; n5; } }";
  for (int all = 0; all < 2; all++) {
    Agraph_t *failed = agmemread(given_up);
    if (failed == NULL || gvLayout(gvc, failed, "dot") == 0) {
      fputs("released after a deletion: the layout to give up is made\n",
            stderr);
      return 1;
    }
    if (all) {
      for (Agnode_t *next, *node = agfstnode(failed); node; node = next) {
        next = agnxtnode(failed, node);
        agdelnode(failed, node);
      }
    } else {
      agdelnode(failed, agnode(failed, "n4", 0));
    }
    gvFreeLayout(gvc, failed);
    agclose(failed);
  }
  agreseterrors();
  // A node the caller took out of a cluster stays out of it, though the
  // layout had taken it out of a cluster inside that one.
  Agraph_t *nested =
      agmemread("digraph G { n1 -> n0; subgraph cluster_2 { n0; subgraph"
                " cluster_3 { n0; { rank=same; n0; } subgraph cluster_4 { n0;"
                " } } } }");
  Agraph_t *holder = nested == NULL ? NULL : agsubg(nested, "cluster_2", 0);
  Agraph_t *outer = holder == NULL ? NULL : agsubg(holder, "cluster_3", 0);
  if (outer == NULL || gvLayout(gvc, nested, "dot") != 0) {
    fputs("released after a deletion: no layout of the nested clusters\n",
          stderr);
    return 1;
  }
  agdelnode(outer, agnode(nested, "n0", 0));
  gvFreeLayout(gvc, nested);
  if (agnode(outer, "n0", 0) != NULL ||
      agnode(holder, "n0", 0) == NULL) {
    fputs("released after a deletion: n0 is back in cluster_3\n", stderr);
    return 1;
  }
  agclose(nested);
  Agraph_t *graph =
      agmemread("digraph { subgraph cluster_a { a; b; a -> b } subgraph"
                " cluster_b { b; c; b -> c; c -> b } a -> c }");
  Agraph_t *cluster = graph == NULL ? NULL : agsubg(graph, "cluster_b", 0);
  if (cluster == NULL || gvLayout(gvc, graph, "dot") != 0) {
    fputs("released after a deletion: no layout of the clusters\n", stderr);
    return 1;
  }
  agdelnode(cluster, agnode(graph, "c", 0));
  gvFreeLayout(gvc, graph);
  if (agnode(cluster, "b", 0) == NULL || agnode(cluster, "c", 0) != NULL ||
      agnedges(cluster) != 0 || agnnodes(graph) != 3 || agnedges(graph) != 4) {
    fprintf(stderr,
            "released after a deletion: the cluster has %d nodes and %d"
            " edges, not b alone\n",
            agnnodes(cluster), agnedges(cluster));
    return 1;
  }
  agclose(graph);
  return 0;
}

// Between a layout and its release: a node deleted and made again under its
// name is not put in the cluster the layout took the first one out of, and a
// node given a new name or a new place among the nodes is.
static int a_layout_puts_back_the_node_it_took(GVC_t *gvc) {
  static const char text[] =
      "digraph { subgraph cluster_a { a; b; a -> b } subgraph cluster_b { b;"
      " c; b -> c; c -> b } a -> c }";
  for (int edit = 0; edit < 3; edit++) {
    Agraph_t *graph = agmemread(text);
    Agraph_t *cluster = graph == NULL ? NULL : agsubg(graph, "cluster_b", 0);
    if (cluster == NULL || gvLayout(gvc, graph, "dot") != 0) {
      fprintf(stderr, "put back: no layout before edit %d\n", edit);
      return 1;
    }
    Agnode_t *b = agnode(graph, "b", 0);
    int nodes = 2;
    if (edit == 0) {
      agdelnode(graph, b);
      b = agnode(graph, "b", 1);
      nodes = 1;
    } else if (edit == 1) {
      agrelabel_node(b, "z");
    } else {
      agnodebefore(agnode(graph, "a", 0), agnode(graph, "c", 0));
    }
    gvFreeLayout(gvc, graph);
    if (agnnodes(cluster) != nodes || agnedges(cluster) != 2 * (nodes - 1) ||
        (agsubnode(cluster, b, 0) != NULL) != (edit != 0)) {
      fprintf(stderr,
              "put back: after edit %d cluster_b has %d nodes and %d edges\n",
              edit, agnnodes(cluster), agnedges(cluster));
      return 1;
    }
    if (gvLayout(gvc, graph, "dot") != 0) {
      fprintf(stderr, "put back: no layout after edit %d\n", edit);
      return 1;
    }
    gvFreeLayout(gvc, graph);
    agclose(graph);
  }
  return 0;
}

// A node moved before another keeps its edges where the graph finds them:
// each is found from both its ends, deleted, and the graph is closed.
static int a_node_moved_keeps_its_edges(void) {
  static const char *const texts[] = {
      "digraph { n0 -> n1; n2 -> n0; n0 -> n0; n0 -> n2; }",
      "digraph { subgraph s { n0 -> n1; n1 -> n2; n2 -> n2 } n3 -> n0;"
      " n0 -> n3; n1 -> n3 }",
  };
  for (size_t i = 0; i < sizeof(texts) / sizeof(texts[0]); i++) {
    for (int delete = 0; delete < 2; delete++) {
      Agraph_t *graph = agmemread(texts[i]);
      if (graph == NULL) {
        fprintf(stderr, "a node moved: graph %zu is not read\n", i);
        return 1;
      }
      const int edges = agnedges(graph);
      Agnode_t *first = agfstnode(graph);
      Agnode_t *last = aglstnode(graph);
      if (agnodebefore(first, last) != 0 || agfstnode(graph) != last ||
          agnxtnode(graph, last) != first) {
        fprintf(stderr, "a node moved: graph %zu, the last is not first\n", i);
        return 1;
      }
      int outs = 0, ins = 0;
      for (Agnode_t *n = agfstnode(graph); n; n = agnxtnode(graph, n)) {
        for (Agedge_t *e = agfstout(graph, n); e; e = agnxtout(graph, e)) {
          outs++;
        }
        for (Agedge_t *e = agfstin(graph, n); e; e = agnxtin(graph, e)) {
          ins++;
        }
      }
      if (outs != edges || ins != edges) {
        fprintf(stderr, "a node moved: graph %zu, %d edges out and %d in\n",
                i, outs, ins);
        return 1;
      }
      if (delete) {
        for (Agnode_t *n = agfstnode(graph); n; n = agnxtnode(graph, n)) {
          for (Agedge_t *next, *e = agfstout(graph, n); e; e = next) {
            next = agnxtout(graph, e);
            agdeledge(graph, e);
          }
        }
        if (agnedges(graph) != 0) {
          fprintf(stderr, "a node moved: graph %zu keeps edges\n", i);
          return 1;
        }
      }
      agclose(graph);
    }
  }
  return 0;
}

// The edges a layout puts in the clusters of its graph are out of them when
// it is freed: the clusters hold what they held, and a cluster laid out
// after the graph that holds it is drawn as with no layout before.
static int a_layout_takes_out_the_edges_it_put_in(GVC_t *gvc) {
  static const char text[] =
      "digraph G { subgraph cluster_w { subgraph cluster_2 { subgraph x {"
      " n5; } n6; n7; } n5 -> n6; n6 -> n7; } }";
  char *drawings[2] = {NULL, NULL};
  for (int after = 0; after < 2; after++) {
    Agraph_t *graph = agmemread(text);
    Agraph_t *outer = graph == NULL ? NULL : agsubg(graph, "cluster_w", 0);
    Agraph_t *inner = outer == NULL ? NULL : agsubg(outer, "cluster_2", 0);
    if (inner == NULL) {
      fputs("edges put in: the graph is not read\n", stderr);
      return 1;
    }
    for (int round = 0; round < 2 * after; round++) {
      if (gvLayout(gvc, round == 0 ? outer : graph, "dot") != 0) {
        fprintf(stderr, "edges put in: no layout %d\n", round);
        return 1;
      }
      gvFreeLayout(gvc, round == 0 ? outer : graph);
      if (agnedges(inner) != 0 || agnedges(outer) != 2 ||
          agnedges(graph) != 2 || agnnodes(inner) != 3) {
        fprintf(stderr,
                "edges put in: after layout %d cluster_2 has %d edges and"
                " cluster_w %d\n",
                round, agnedges(inner), agnedges(outer));
        return 1;
      }
    }
    size_t length = 0;
    if (gvLayout(gvc, inner, "dot") != 0 ||
        gvRenderData(gvc, inner, "plain", &drawings[after], &length) != 0) {
      fputs("edges put in: no drawing of cluster_2\n", stderr);
      return 1;
    }
    gvFreeLayout(gvc, inner);
    agclose(graph);
  }
  const int same = strcmp(drawings[0], drawings[1]) == 0;
  gvFreeRenderData(drawings[0]);
  gvFreeRenderData(drawings[1]);
  if (!same) {
    fputs("edges put in: cluster_2 is not drawn as with no layout before\n",
          stderr);
    return 1;
  }
  /* n3 is taken out of the cluster for its rank set after its edge was put
   * in, and put back: the edge is not put back with it. */
  Agraph_t *graph = agmemread("digraph G { n2 -> n1; n3 -> n2; subgraph"
                              " cluster_1 { n0; n2; n3; } { rank=min; n3; } }");
  Agraph_t *cluster = graph == NULL ? NULL : agsubg(graph, "cluster_1", 0);
  if (cluster == NULL || gvLayout(gvc, graph, "dot") != 0) {
    fputs("edges put in: no layout with a rank set\n", stderr);
    return 1;
  }
  gvFreeLayout(gvc, graph);
  const int edges = agnedges(cluster);
  const int nodes = agnnodes(cluster);
  agclose(graph);
  if (edges != 0 || nodes != 3) {
    fprintf(stderr,
            "edges put in: with a rank set the cluster has %d edges and %d"
            " nodes\n",
            edges, nodes);
    return 1;
  }
  return 0;
}

int main(void) {
  if (renamed_in_a_subgraph() != 0 || an_edge_taken_into_a_subgraph() != 0 ||
      an_edge_taken_in_either_way_round() != 0 ||
      nodes_reordered_twice() != 0 || nothing_to_copy_is_no_failure() != 0) {
    return 1;
  }
  GVC_t *gvc = gvContextPlugins(builtins, 0);
  if (gvc == NULL) {
    fputs("no context\n", stderr);
    return 1;
  }
  if (a_rank_too_full(gvc) != 0 || a_rank_with_no_room(gvc) != 0 ||
      constraints_in_a_circle(gvc) != 0 ||
      newrank_components_sharing_edges(gvc) != 0 ||
      a_shared_end_from_opposite_sides(gvc) != 0 ||
      a_shared_end_at_a_node_with_loops(gvc) != 0 ||
      a_shared_end_between_neighbours(gvc) != 0 ||
      an_own_end_beside_a_shared_end(gvc) != 0 ||
      a_shared_end_over_no_field(gvc) != 0 ||
      an_edge_between_record_neighbours(gvc) != 0 ||
      an_end_in_its_field_between_neighbours(gvc) != 0 ||
      a_compass_point_between_neighbours(gvc) != 0 ||
      a_line_to_a_shared_end_turned(gvc) != 0 ||
      a_shared_end_in_a_cluster(gvc) != 0 ||
      a_line_drawn_once_with_concentrate(gvc) != 0 ||
      a_line_at_its_own_ends(gvc) != 0 ||
      a_copy_lost_between_neighbours(gvc) != 0 ||
      a_fixed_size_neighbour(gvc) != 0 || a_warning_said_once(gvc) != 0 ||
      no_cluster_over_a_cluster(gvc) != 0 ||
      a_component_with_no_node(gvc) != 0 || a_rank_with_no_node(gvc) != 0 ||
      a_node_in_two_components(gvc) != 0 ||
      an_edge_in_two_components(gvc) != 0 ||
      flat_edges_with_ports_concentrated(gvc) != 0 ||
      a_node_below_its_cluster(gvc) != 0 ||
      a_cluster_emptied_by_another(gvc) != 0 ||
      a_number_that_is_none(gvc) != 0 ||
      a_place_past_a_million_points_kept(gvc) != 0 ||
      a_limit_past_a_million_is_a_limit(gvc) != 0 ||
      an_edge_longer_than_any(gvc) != 0 ||
      a_margin_that_is_none(gvc) != 0 ||
      a_label_beside_a_node_past_an_int(gvc) != 0 ||
      an_integer_past_an_int(gvc) != 0 ||
      an_ordering_edge_turned_round(gvc) != 0 ||
      ortho_cells_forgotten(gvc) != 0 ||
      ortho_given_no_node(gvc) != 0 ||
      ortho_round_a_circle(gvc) != 0 ||
      ortho_given_no_whole_maze(gvc) != 0 ||
      fdp_clusters_that_do_not_nest(gvc) != 0 ||
      packed_label_ranks(gvc) != 0 ||
      a_labelled_flat_edge_behind_another(gvc) != 0 ||
      an_edge_marked_by_the_component_before(gvc) != 0 ||
      a_rank_regrown_under_a_cluster(gvc) != 0 ||
      a_stub_that_misses_its_cluster(gvc) != 0 ||
      fdp_a_node_named_as_a_cluster(gvc) != 0 ||
      fdp_springs_of_no_length(gvc) != 0 ||
      a_count_that_is_none(gvc) != 0 ||
      a_polyline_between_nodes_that_touch(gvc) != 0 ||
      xdot_with_a_tail_not_counted(gvc) != 0 ||
      curved_edges_behind_another(gvc) != 0 ||
      curved_edges_from_their_tails(gvc) != 0 ||
      curved_beside_a_self_loop(gvc) != 0 ||
      a_wide_label_between_neighbours_turned(gvc) != 0 ||
      labels_between_neighbours_ordered_turned(gvc) != 0 ||
      a_line_bends_beside_its_label_turned(gvc) != 0 ||
      a_flat_edge_with_a_port_from_its_tail(gvc) != 0 ||
      a_twin_between_clusters_listed(gvc) != 0 ||
      an_ordered_layout_given_up_freed(gvc) != 0 ||
      newrank_fill_gone_with_a_layout_given_up(gvc) != 0 ||
      newrank_keeps_a_subgraph_of_that_name(gvc) != 0 ||
      a_packed_layout_given_up_after_a_merge(gvc) != 0 ||
      a_packed_layout_given_up(gvc) != 0 ||
      fdp_whatever_the_heap(gvc) != 0 ||
      one_drawing_however_many_layouts(gvc) != 0 ||
      labelled_subgraphs_laid_out(gvc) != 0 ||
      clusters_sharing_nodes_laid_out(gvc) != 0 || dot_keeps_nothing(gvc) != 0 ||
      dot_leaves_no_block(gvc) != 0 || neato_leaves_no_block(gvc) != 0 ||
      every_node_at_a_number(gvc) != 0 ||
      overlap_removal_leaves_no_block(gvc) != 0 ||
      a_weight_past_a_million_kept(gvc) != 0 ||
      no_edge_lost_to_a_thin_box(gvc) != 0 ||
      a_layout_given_up_is_not_drawn(gvc) != 0 ||
      concentrate_with_a_cluster_rank_of_no_node(gvc) != 0 ||
      sgd_in_more_than_one_piece(gvc) != 0 ||
      sgd_two_nodes_at_one_place(gvc) != 0 ||
      fdp_compound_with_nothing_in_the_way(gvc) != 0 ||
      a_vee_of_no_size(gvc) != 0 ||
      an_arrowhead_too_small_to_draw(gvc) != 0 ||
      a_place_that_is_no_number_is_no_layout(gvc) != 0 ||
      weights_that_sum_past_an_int(gvc) != 0 ||
      parallel_weights_past_an_int(gvc) != 0 ||
      a_failed_nop_leaves_inches(gvc) != 0 ||
      twopi_root_that_is_no_node(gvc) != 0 ||
      no_node_leaves_no_block(gvc) != 0 ||
      a_root_is_not_its_subgraph(gvc) != 0 ||
      a_path_that_was_not_found(gvc) != 0 ||
      a_sep_past_a_least_length(gvc) != 0 ||
      more_dimensions_than_nodes(gvc) != 0 ||
      nop_keeps_labels_it_moves(gvc) != 0 ||
      hier_with_a_short_edge(gvc) != 0 ||
      ortho_in_a_drawing_past_an_int(gvc) != 0 ||
      an_arrowhead_with_no_pen_width(gvc) != 0 ||
      ortho_with_a_margin_that_shrinks(gvc) != 0 ||
      a_component_too_large_to_pack(gvc) != 0 ||
      a_label_placed_far_away(gvc) != 0 ||
      ortho_over_boxes_that_overlap(gvc) != 0 ||
      one_graph_twice_one_drawing(gvc) != 0 ||
      ortho_over_cells_with_no_height(gvc) != 0 ||
      a_ratio_on_no_node(gvc) != 0 ||
      an_array_of_too_many_columns(gvc) != 0 ||
      ortho_over_a_tall_column(gvc) != 0 ||
      compound_falls_back_with_three_edges(gvc) != 0 ||
      kk_models_file_lengths_by_node(gvc) != 0 ||
      fdp_with_no_places_from_packing(gvc) != 0 ||
      osage_with_no_places_from_packing(gvc) != 0 ||
      kk_with_no_node(gvc) != 0 ||
      kk_with_pack_frees_its_tables(gvc) != 0 ||
      sgd_with_every_node_pinned(gvc) != 0 ||
      tables_freed_after_a_packed_layout(gvc) != 0 ||
      a_place_that_is_no_number_is_not_adjusted(gvc) != 0 ||
      ortho_makes_no_maze_past_memory(gvc) != 0 ||
      concentrate_takes_the_same_arrowhead(gvc) != 0 ||
      edge_turned_round_at_a_min_rank_freed(gvc) != 0 ||
      hier_short_edge_drawn_in_proportion(gvc) != 0 ||
      flat_edges_of_rank_one_fit_below_rank_zero(gvc) != 0 ||
      ordering_edges_of_a_failed_layout_freed(gvc) != 0 ||
      xlabel_beside_a_label_with_no_width(gvc) != 0 ||
      a_layout_gives_back_what_it_took_from_a_cluster(gvc) != 0 ||
      a_layout_not_freed_is_freed_by_the_next(gvc) != 0 ||
      nodes_that_fill_ranks_leave_the_root(gvc) != 0 ||
      a_subgraph_is_laid_out_whatever_was_before(gvc) != 0 ||
      a_layout_is_released_after_the_graph_changed(gvc) != 0 ||
      a_layout_puts_back_the_node_it_took(gvc) != 0 ||
      a_node_moved_keeps_its_edges() != 0 ||
      a_layout_takes_out_the_edges_it_put_in(gvc) != 0) {
    return 1;
  }
  printf("graphviz %s\n", gvcVersion(gvc));
  Agraph_t *graph = agread(stdin, NULL);
  if (graph == NULL) {
    fputs("no graph read\n", stderr);
    return 1;
  }
  if (gvLayout(gvc, graph, "dot") != 0) {
    fputs("no layout\n", stderr);
    return 1;
  }
  if (gvRender(gvc, graph, "plain", stdout) != 0) {
    fputs("no render\n", stderr);
    return 1;
  }
  gvFreeLayout(gvc, graph);
  agclose(graph);
  return gvFreeContext(gvc);
}
