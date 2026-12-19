
Pattern Matcher (Genomic) Benchmark HOWTO
-----------------------------------------
This is a "full-stack" pattern-matcher benchmark on a "real-world"
genome/proteome/reactome dataset.

It uses `EdgeLink`'s to represent the edges and vertexes of
a graph, and then searches that graph for triangles and pentagons.
The (labeled-) vertex and (labeled-) edge representation is
straight-forward, just a classic use of `EdgeLink`. The
graph contains 250K vertexes and 1.2M edges, with most of the
edges representing gene-gene or gene-protein interactions, although
some of them are used to attach tags for PubMed/Entrez/UniProt id's.

Edges are represented with `EdgeLink`s. For example:
```
	EdgeLink
		PredicateNode "interacts_with"
		ListLink
			GeneNode "GCN1"
			GeneNode "RAD23A"
```

One of the two benchmarks searches for triangular loops in the
graph, specifically, those of the form
```
   (Edge (Predicate "interacts") (List gene (Variable "$a")))
   (Edge (Predicate "interacts") (List (Variable "$a") (Variable "$b"))
   (Edge (Predicate "interacts") (List gene (Variable "$b")))
```
where `gene` is a given gene, specified by the scientist, and `$a` and
`$b` are two other genes that interact with it.

The other benchmark looks for pentagons, and so is similar, except that
one vertex is a reactome pathway label, two edges connect that pathway
to proteins that participate in that pathway, two edges are gene-protein
expression relations, and the fifth edge indicates that the two genes
interact with each-other. (Thus, one pathway vertex, two protein vertexes,
and two gene vertexes).

The structure of the dataset is explored
[in the dataset-notes directory.](./dataset-notes)

A historical diary of performance measurement results can be found in
`diary.txt`.

## Running the benchmark
Pre-requisite:
```
git clone https://github.com/opencog/agi-bio
cd agi-bio; mkdir build; cd build; cmake ..; make
sudo make install
```

To run each test:
```
$ guile -l bio-loop2.scm
```
The above should take about 2 minutes (or less) to load the various
datasets, providing a print after each.  It will then run two different
benchmarks three times each, printing something similar to this:

```
Triangle relations for 681 genes in 187.32 seconds
Protein expression for 12 pathways in 120.01 seconds
```
The third subsection of the benchmark is an expanded version of
the second subsection; it takes hours to run (on 2012 hardware,
under 15 minutes on 2026 hardware)

This test shows a large benefit from using Linux Huge Pages.
Not a surprise: it's accessing a lot of memory in a very random
kind of way.  Try it:
```
HUGETLB_MORECORE=yes LD_PRELOAD=/usr/lib/x86_64-linux-gnu/libhugetlbfs.so.0 guile -l bio-loop2.scm
```
(Of course, be sure to correctly configure hugepages first).

## Benchmark variants

There are several variants here, for exploration.
* `bio-loop3.scm` -- same as `bio-loop2.scm` above, except it runs
  a threaded version of the query, in varying numbers of threads.
  Useful for quantifying the parallelizability of the pattern matcher.
  Attention: Actual amount of parallelizability depends very strongly
  on the CPU implementation of atomic increment. This is because the
  AtomSpace uses `std::shared_ptr` for everything, which uses atomic
  increment for maintaining use counts. The code in the AtomSpace has
  a vast amount of contention for this increment (even if the increment
  is occurring on unrelated items: they still contend for the CPU
  atomics.) Modern CPU's handle this nicely; old CPU's do not!

* `bio-loop.scm` -- same as `bio-loop2.scm` above, except it is uses
  the now-obsolete GetLink. At the last time it was supported, it
  ran at the same speed as bio-loop2.

--------
