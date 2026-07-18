# Simplified Redis Clone

A command-line, in-memory key-value store built from scratch in C++ for the
Data Structures & Algorithm Design final project (Amirkabir University of
Technology). Every data structure and algorithm — the hash table, doubly
linked list, skip list, Union-Find, and Kruskal's MST — is hand-written.
No STL containers, no `<cstring>`, no ready-made sort/search functions.
Only I/O (`std::cin`/`std::cout`) and memory management (`new`/`delete`) come
from the standard library.

The program reads commands from **stdin**, one whitespace-delimited command
per set of tokens, and writes results to **stdout**.

---

## Files

| File                | Role                                                            |
|---------------------|------------------------------------------------------------------|
| `main.cpp`          | Command-line dispatcher: reads tokens, calls the store, prints results |
| `store.h`           | Public interface — the only header `main.cpp` includes           |
| `store_internal.h`  | Private interface shared between the engine's own `.cpp` files   |
| `store.cpp`         | Hash table + lazy expiration (Sections 1–2) and the List type (Section 3) |
| `zset.cpp`          | Sorted set: skip list + hash table (Section 4)                   |
| `graph.cpp`         | Graph: adjacency lists + Union-Find + Kruskal's MST (Section 5)  |
| `test_redis_clone.sh` | Test harness — builds the binary (if needed) and runs 28 checks |
| `commands.txt`      | Sample input covering all 20 commands                            |

All four `.cpp` files must be compiled together; the two `.h` files are
`#include`d automatically, not compiled directly.

---

## Build

```bash
g++ -O2 -std=c++17 main.cpp store.cpp zset.cpp graph.cpp -o redis_clone
```

Recommended during development (catches real bugs early):

```bash
g++ -O2 -Wall -Wextra -std=c++17 main.cpp store.cpp zset.cpp graph.cpp -o redis_clone
```

## Run

```bash
./redis_clone                    # interactive; type commands, Ctrl+D to end
./redis_clone < commands.txt      # feed a file of commands
printf 'SET a 1\nGET a\n' | ./redis_clone   # pipe commands directly
```

## Test

```bash
chmod +x test_redis_clone.sh
./test_redis_clone.sh
```

Builds `redis_clone` automatically if it isn't present, then runs 28 test
cases covering every command (including the spec's own worked examples) and
prints `PASS`/`FAIL` per case. Exits `0` if all pass, `1` otherwise.

---

## Command Reference

### Section 1 — Basic Commands

| Command | Effect | Output |
|---|---|---|
| `SET <key> <value>` | Create or overwrite a string key | *(none)* |
| `GET <key>` | Read a string value | value, or `NULL` |
| `DEL <key>` | Remove a key (any type) | *(none)* |
| `EXISTS <key>` | Check existence | `1` or `0` |

```
SET name Armin
GET name        -> Armin
EXISTS name     -> 1
DEL name
EXISTS name     -> 0
```

### Section 2 — Expiration

| Command | Effect | Output |
|---|---|---|
| `EXPIRE <key> <seconds>` | Set a TTL on an existing key (no-op if key is missing) | *(none)* |
| `TTL <key>` | Seconds remaining | `-2` missing, `-1` no TTL, else seconds |

```
SET token abc
EXPIRE token 60
TTL token       -> 60 (counts down in real wall-clock time)
```

TTL uses **real seconds** (`time(nullptr)`), so a key set with `EXPIRE k 5`
genuinely disappears 5 real seconds later — whether or not anyone reads it.
Reading `TTL` repeatedly does not shorten a key's life.

### Section 3 — Lists

| Command | Effect | Output |
|---|---|---|
| `LPUSH <key> <value>` | Insert at head | *(none)* |
| `RPUSH <key> <value>` | Insert at tail | *(none)* |
| `LPOP <key>` | Remove & return head | value, or `NULL` |
| `RPOP <key>` | Remove & return tail | value, or `NULL` |
| `LRANGE <key> <start> <end>` | Print elements `[start, end]` inclusive | space-separated values (blank line if empty/missing) |

```
LPUSH numbers 10
LPUSH numbers 20
RPUSH numbers 30
LRANGE numbers 0 2   -> 20 10 30
```

An emptied list still `EXISTS`; only a missing key is truly absent.

### Section 4 — Sorted Sets

| Command | Effect | Output |
|---|---|---|
| `ZADD <key> <score> <member>` | Add/update a member | `1` new, `0` updated |
| `ZREM <key> <member>` | Remove a member | `1` removed, `0` absent |
| `ZSCORE <key> <member>` | Read a member's score | score, or `NULL` |
| `ZRANK <key> <member>` | 0-indexed rank, ascending score | rank, or `NULL` |

```
ZADD leaderboard 120 Ali
ZADD leaderboard 90 Sara
ZADD leaderboard 150 Reza
ZSCORE leaderboard Ali    -> 120
ZRANK leaderboard Ali     -> 1     (Sara=0, Ali=1, Reza=2)
```

### Section 5 — Graph

| Command | Effect | Output |
|---|---|---|
| `GCREATE <graph>` | Create/reset an empty graph | *(none)* |
| `GADDNODE <graph> <node>` | Add a vertex (no-op if it already exists) | *(none)* |
| `GADDEDGE <graph> <src> <dst> <weight>` | Add an undirected weighted edge (auto-creates missing endpoints) | *(none)* |
| `GCONNECTED <graph> <src> <dst>` | Is there a path between them? | `1` or `0` |
| `GMST <graph>` *(bonus)* | Total weight of a Minimum Spanning Tree | integer |

```
GCREATE roads
GADDEDGE roads Tehran Karaj 35
GADDEDGE roads Karaj Qazvin 110
GCONNECTED roads Tehran Qazvin   -> 1
GMST roads                       -> 145
```

A `GADDEDGE` between two never-before-seen node names creates both nodes
automatically — matching the spec's own example, which uses `Qazvin`/`Qom`
without a prior `GADDNODE`.

---

## Design

**One hash table, tagged values.** Every key lives in a single hand-written
hash table (separate chaining, djb2 hashing, doubling resize at 0.75 load
factor). Each bucket entry carries a type tag — string, list, sorted set, or
graph — so `SET`/`GET`/`DEL`/`EXISTS`/`EXPIRE`/`TTL` work uniformly across
every value type without special-casing.

**Lazy expiration.** There's no background timer. Every lookup goes through
one function that checks a key's expiry and purges it on the spot if it's
dead. Because every command — string, list, or sorted-set access alike —
routes through that function, TTL applies to every type "for free."

**Lists** are doubly linked lists (`head`/`tail` pointers), giving O(1) push
and pop at both ends and O(n) range reads, per the spec's stated complexity.

**Sorted sets** pair a **skip list** (ordered by score, with per-link "span"
counts for O(log n) rank queries) with an auxiliary **hash table**
(member → score) for O(1)-average `ZSCORE` — the same two-structure design
Redis itself uses.

**Graphs** use adjacency lists (per-node linked lists of neighbors) plus an
incrementally-maintained **Union-Find** (path compression + union by rank)
for near-O(1) `GCONNECTED`. `GMST` computes a Minimum Spanning Tree via
**Kruskal's algorithm**: a hand-written merge sort orders the edges, and a
second, throwaway Union-Find (kept separate from the graph's real
connectivity structure) selects non-cycle-forming edges.

---

## Complexity Summary

| Command | Required | Achieved |
|---|---|---|
| `SET`/`GET`/`DEL`/`EXISTS` | O(1) avg | O(1) avg (hash table) |
| `EXPIRE`/`TTL` | O(1) | O(1) |
| `LPUSH`/`RPUSH`/`LPOP`/`RPOP` | O(1) | O(1) |
| `LRANGE` | O(n) | O(n) |
| `ZADD`/`ZREM`/`ZRANK` | O(log n) | O(log n) (skip list) |
| `ZSCORE` | O(1) avg | O(1) avg (auxiliary hash table) |
| `GADDNODE`/`GADDEDGE` | O(1) amortized | O(1) amortized |
| `GCONNECTED` | O(log n) | ~O(1) amortized (DSU, better than required) |
| `GMST` *(bonus)* | O(log n) amortized | O(E log E) — see note below |

**Honest note on `GMST`:** the spec's ideal bound points toward a **Link-Cut
Tree** for fully-dynamic, online MST maintenance — a large, specialized
structure. This project instead computes the MST on demand with Kruskal's
algorithm each time `GMST` is called: simpler, unambiguously correct, and
appropriate for a bonus value computed once per query rather than maintained
continuously.

---

## Constraints Honored

- No STL containers (`vector`, `map`, `unordered_map`, `set`, `queue`,
  `stack`, etc.) anywhere in the implementation.
- No `<cstring>` / `<algorithm>` — string comparison/copying (`strEq`,
  `strDup`), integer parsing (`parseLL`), and sorting (merge sort in
  `graph.cpp`) are all hand-written.
- Only `std::cin`/`std::cout` (I/O) and `new`/`delete` (memory) come from the
  standard library, plus `time()` for real wall-clock TTL.
- Verified leak-free and undefined-behavior-free under
  AddressSanitizer + UndefinedBehaviorSanitizer across all five sections.
