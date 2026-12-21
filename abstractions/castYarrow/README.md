# castYarrow 0.1.0
A Pure Data Vanilla abstraction that simulates the physical yarrow stalk
procedure, rather than drawing a line from a weighted-probability table.

It is independent of hexGrain and can be used throughout _hex. No C
compilation, DSP, externals, or other packages are needed.

## Using the object

Keep the four abstractions and help patch together. Open
castYarrow-help.pd and click **Cast**. Inspect the Pd console.

    [bng]
      |
    [castYarrow]
      |
    [hex $1(
      |
    [hexGrain-ui~]

The example above uses the first (leftmost) outlet. Put the castYarrow
abstractions in the same folder as your _hex patch, or add their folder
to Pd's search path. The help patch does not require hexGrain.

Input messages:

- bang or cast: generate a complete fresh six-line hexagram immediately.
- seed N: set the pseudorandom generator seed, without casting. Sending
  the same seed and then casting should reproduce the same sequence
  with a given version of Pd.

The four outlets from left to right:

1. Packed integer in 0..4095, compatible with the existing hexGrain
   hex message. The bottom line occupies the two least significant bits.
2. Six encoded line states, bottom to top (0..3).
3. Six traditional line values, bottom to top (6..9).
4. Eighteen detailed round messages, emitted in order during the casting.

The complete raw list and state list are emitted first, then the packed
integer. Thus the first outlet is the final completion signal. Avoid
retriggering the caster synchronously from one of its own intermediate
trace outlets.

## The physical procedure

For each line, beginning at the bottom:

1. Start with 50 stalks. Set one aside, leaving 49 in the working bundle.
2. Split the working bundle into left and right heaps at a random cut.
3. Remove one stalk from the right heap.
4. Count the left heap in groups of four, retaining its final 1–4 stalks.
5. Do the same to the remaining right heap.
6. Set aside the single stalk and both remainders. Rejoin only the
   previously counted groups of four.
7. Repeat steps 2–6 twice, using the remaining working bundle.
8. Count the groups of four in the final bundle, yielding 6, 7, 8 or 9.
9. Restore the original 50 stalks for the next line.

The yarrowCount abstraction literally subtracts four from the heap until
the remainder is 1–4. There is no table of preassigned line probabilities.
The algorithm is based on the traditional account in Richard Wilhelm's
The I Ching or Book of Changes, translated by Cary F. Baynes (1967),
the yarrow-stalk oracle section:
https://www2.kenyon.edu/Depts/Religion/Fac/Adler/Reln270/hexagrams-consulting.pdf

## Random split model

A physical hand does not necessarily divide the stalks uniformly.
For this computational model, for a working bundle of N stalks:

    range = 4 * floor((N - 2) / 4)
    left = 2 + random(range)
    right = N - left

random(range) is a uniform integer in 0..range-1. This avoids empty
heaps and ensures that every possible remainder modulo four has an
equal number of eligible cut points. The cut is the only random
decision per operation. All later arithmetic represents actual
counting and discarding. Although other cut distributions are possible,
this one preserves the conventional theoretical line probabilities:

| Traditional line | Meaning | _hex code | Model probability |
|---|---|---|---|
| 6 | changing broken (old yin) | 2 | 1/16 |
| 7 | stable solid (young yang) | 1 | 5/16 |
| 8 | stable broken (young yin) | 0 | 7/16 |
| 9 | changing solid (old yang) | 3 | 3/16 |

These probabilities emerge from enumerating the eligible cuts, not by
selecting the outcome using those weights.

## Trace records

The fourth outlet emits messages of the following form:

    round <line> <operation> <before> <left> <right> <one> <left-remainder> <right-remainder> <removed> <after>

Line and operation numbers are one-based. The right count is the heap
size *before* removing the single stalk; <one> is always 1. All
counts are integers. Here is a possible three-operation first line:

    round 1 1 49 23 26 1 3 1 5 44
    round 1 2 44 20 24 1 4 3 8 36
    round 1 3 36 16 20 1 4 3 8 28

28 / 4 = 7, a stable solid line. Note that within a line the working
bundle is not restored between operations. It is restored only before
the next line.

In the help patch, the Trace toggle lets you silence these prints.

## Source organization

- castYarrow.pd: control and six-line collection, encoding, and outlets.
- yarrowLine.pd: one line, three repeated operations.
- yarrowRound.pd: random split, single-stalk removal, counting,
  removal and recombination.
- yarrowCount.pd: literal repeated subtraction in groups of four.
- castYarrow-help.pd: standalone demonstration.
- check_casting.py: static Pd graph and exact probability model checks.

## Validation

Run `python3 check_casting.py` for static patch connection checks,
exhaustive enumeration of every feasible cut at every reachable
stage, and 10,000 six-line model checks of trace, reproducibility,
and 12-bit packing. The exact probabilities agree with the conventional
yarrow method. There is no installed Pd runtime in the build environment,
so the actual patch must still be checked in your local Pd installation.
The Python random generator is used only to test the model; its
sequence is not expected to equal Pd's random generator.
