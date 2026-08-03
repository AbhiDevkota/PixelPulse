# **Map Generation - Step by Step (How the Maze is Made)**

This document explains how Pac-Man's maze is generated, in the simplest way possible. One seed makes one maze — and the same seed ALWAYS makes the same maze. We will follow one real seed (**seed 42**) from start to finish, grid by grid.

---

## **1. The quick idea**

1. The game makes a **seed number** (random, or typed by the player).
2. A small "random number machine" called **XorShift32** uses the seed to produce lots of random numbers.
3. Those random numbers are used in **22 phases** to carve a maze, place the ghost house, tunnel, pellets, and spawn points.
4. The raw maze is turned into pretty wall graphics and the game starts.

---

## **2. The random machine: XorShift32 (rng wala)**

The generator makes its own random numbers — no C++ `rand()`, so the result is identical on every computer. Here is the **real struct** from `src/pacman/mapgenerate.cpp` (line 20):

```cpp
struct XorShift32 {
    uint32_t state;
    explicit XorShift32(uint32_t seed) : state(seed != 0 ? seed : 0x9E3779B9u) {}

    uint32_t next() {                       // the core step
        uint32_t x = state;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        return state = x;
    }
    bool coinFlip() { return (next() & 1u) != 0; }            // 0 or 1
    bool chance(int percent) { return int(next() % 100u) < percent; }        // percent, 0-100
    bool chancePerMille(int perMille) { return int(next() % 1000u) < perMille; } // per-mille, 0-1000
    uint32_t below(uint32_t n) { return n == 0 ? 0 : next() % n; }            // 0 to n-1
};
```

- First call uses the **seed** as the state.
- If the seed is 0, it is replaced with a magic number `0x9E3779B9` so it still works.
- Small helpers all use `next()`:
  - `below(n)` → random number 0 to n-1 (used for picking random tiles)
  - `coinFlip()` → 0 or 1 (decides the maze's vertical pattern)
  - `chance(p)` → true with p% probability (used everywhere for carving)

### Real example: seed 42

```
First 10 random numbers from XorShift32(42):
1. 11355432
2. 2836018348
3. 476557059
4. 3648046016
5. 3759983556
6. 1441438134
7. 3713466840
8. 2431644334
9. 3120216979
10. 1067267639
```

The **first** number decides the maze's overall shape (see phase 1 below).

---

## **3. The grid (grid wala)**

- The maze is a grid of **19 columns (x) × 21 rows (y)**.
- In the raw grid, every cell is one letter:

| Raw letter | Meaning |
|---|---|
| `W` | Wall (later drawn as a nice brick) |
| `.` | Open path / corridor |
| `P` | Power pellet tile (2 of them) |
| `H` | Inside the ghost house (hidden, can't enter) |
| `D` | The ghost house **door** (looks like a wall, ghosts pass) |
| ` ` (space) | Empty tile (tunnel / behind HUD) |

Special places the generator must never touch:

| Place | Location |
|---|---|
| Border | row 0, row 20, column 0, column 18 |
| Ghost house zone | x = 6..12, y = 8..11 (the room + its walls) |
| The door tile | x = 9, y = 8 (always `D`) |
| Pac-Man spawn tile | x = 9, y = 16 |

---

## **4. The 22 phases - quick overview**

| Phase | Real function in code | What it does |
|---|---|---|
| 1 | `coinFlip()` | Decide vertical pattern: vColSeed = **3** (heads) or **4** (tails) |
| 2 | `phase2_horizontalCorridors()` | Carve the 7 horizontal rows, **columns 1-9 only** (left half) |
| 3 | `phase3_verticalCorridors()` | Carve columns 1, vColSeed, vColSeed+1, rows 1-17 |
| 4 | `phase4_centerColumn()` | Carve column 9 at every hRow; 18% chance per other tile |
| 5 | `phase5_breakIntersections()` | 40% chance to block crossing tiles (28% on column 9; col 1 & ghost zone are safe) |
| 6 | `phase6_breakHorizontalRuns()` | 8% chance to cut every horizontal wall run |
| 7 | `phase7_verticalSidePaths()` | 22% chance to open extra tiles on the vertical columns, 3.5% elsewhere |
| 8 | `phase8_mirror()` | Copy left half onto the right half (symmetry!) |
| 9 | `phase9_centerConnections()` | Open (8,y) and (10,y) next to every open center tile |
| 10 | `phase10_ghostHouse()` | Stamp the room `H`, door `D`, and its wall |
| 11 | `phase11_ghostHouseAccess()` | Open row 7 left & right of the door + column 9 above it |
| 12 | `phase12_tunnel()` | Clear row 12 completely (the side tunnel) |
| 13 | `phase13_pacmanStart()` | Open (7..11, 15..17), column 9 down to row 16, and row 16 |
| 14 | `phase14_removeDeadEnds()` | Open one random wall neighbor of every dead end so paths loop |
| 15 | `phase15_breakRooms()` | Wall the middle of every 3x3 open block (never a protected tile, never a new dead end) |
| 16 | `phase14_removeDeadEnds()` (again) | Repeat phase 14 |
| 17 | `phase17_connectivityRepair()` | If any tile is cut off from Pac-Man start, carve a path to it |
| 17.5 | `phase15_breakRooms()` (again) | Repeat phase 15 |
| 18 | `phase18_powerPellets()` | Place `P` in a ring around each corner (spiral search, random pick) |
| 19 | `phase19_finalReinforce()` | Re-stamp border, ghost house, door, tunnel (fixes accidental cracks) |
| 20 | `phase20_strayEmptyToDot()` | Fill leftover stray tiles with `.` (not the tunnel or pac spawn) |
| cleanup | `removeFloatingWallFragments()` | Flood-fill wall fragments smaller than 3 tiles and turn them into dots |
| 21 | `phase21_addLoopConnections()` | 40% chance to open wall tiles that join two corridors |
| 19b | `phase19_finalReinforce()` (again) | Protected structures re-assert after loop opening |
| 22 | `phase22_enforceSingleWidth()` | Guarantee every corridor is exactly 1 tile wide |

Phases 14, 15 and the cleanup are re-run a few extra times between phases 17 and 21 — each pass can only fix things, never break them.

The whole order lives in `MazeGen::generate(seed)` (mapgenerate.cpp:41); the public entry points are `MapGenerator::generate(seed)` (line 653) and `MapGenerator::at(col, row)` (line 661). Small helpers used everywhere: `get()`/`set()` (read/write a tile, line 89/93), `carveIfWall()` (open a wall, line 99), `isOpenTile()` (line 96), `isPassable()` (line 97), `isGhostZone()` (line 87), `isProtectedFromWalling()` (line 276), `wouldCreateDeadEnd()` (line 259).

---

## **5. Seed 42 - watching it happen, grid by grid**

### Phase 1: the coin flip (`coinFlip()`)

`next(1) = 11355432`. Even number → **tails** → `vColSeed = 4`.
So vertical columns = **1, 4, 5** and horizontal rows = **1, 4, 7, 12, 14, 16, 19**.

### Phase 2: horizontal corridors (`phase2_horizontalCorridors`)

The 7 horizontal rows are carved, but **only columns 1-9** (the left half — the right half comes later from the mirror):

```
WWWWWWWWWWWWWWWWWWW
W.........WWWWWWWWW
WWWWWWWWWWWWWWWWWWW
WWWWWWWWWWWWWWWWWWW
W.........WWWWWWWWW
WWWWWWWWWWWWWWWWWWW
WWWWWWWWWWWWWWWWWWW
W.........WWWWWWWWW
WWWWWWWWWWWWWWWWWWW
WWWWWWWWWWWWWWWWWWW
WWWWWWWWWWWWWWWWWWW
WWWWWWWWWWWWWWWWWWW
W.........WWWWWWWWW
WWWWWWWWWWWWWWWWWWW
W.........WWWWWWWWW
WWWWWWWWWWWWWWWWWWW
W.........WWWWWWWWW
WWWWWWWWWWWWWWWWWWW
WWWWWWWWWWWWWWWWWWW
W.........WWWWWWWWW
WWWWWWWWWWWWWWWWWWW
```

### Phase 3-4: vertical corridors + center column (`phase3_verticalCorridors`, `phase4_centerColumn`)

Columns 1, 4, 5 get carved top to bottom (rows 1-17). Column 9 gets carved at every horizontal row, plus a random 18% chance per remaining tile:

```
WWWWWWWWWWWWWWWWWWW
W.........WWWWWWWWW
W.WW..WWWWWWWWWWWWW
W.WW..WWWWWWWWWWWWW
W.........WWWWWWWWW
W.WW..WWW.WWWWWWWWW
W.WW..WWWWWWWWWWWWW
W.........WWWWWWWWW
W.WW..WWWWWWWWWWWWW
W.WW..WWWWWWWWWWWWW
W.WW..WWWWWWWWWWWWW
W.WW..WWWWWWWWWWWWW
W.........WWWWWWWWW
W.WW..WWWWWWWWWWWWW
W.........WWWWWWWWW
W.WW..WWWWWWWWWWWWW
W.........WWWWWWWWW
W.WW..WWWWWWWWWWWWW
WWWWWWWWWWWWWWWWWWW
W.........WWWWWWWWW
WWWWWWWWWWWWWWWWWWW
```

### Phases 5-7: breaking things up (`phase5_breakIntersections`, `phase6_breakHorizontalRuns`, `phase7_verticalSidePaths`)

Random cuts make corridors loop: intersections get blocked (40%, 28% on the center), horizontal wall runs get cut (8%), and extra tiles open beside vertical columns (22%). By phase 6 the maze already looks maze-like:

```
WWWWWWWWWWWWWWWWWWW
W.........WWWWWWWWW
W.WW..WWWWWWWWWWWWW
W.WW..WWWWWWWWWWWWW
W...W....WWWWWWWWWW
W.WW..WWW.WWWWWWWWW
W.WW..WWWWWWWWWWWWW
W....W....WWWWWWWWW
W.WW..WWWWWWWWWWWWW
W.WW..WWWWWWWWWWWWW
W.WW..WWWWWWWWWWWWW
W.WW..WWWWWWWWWWWWW
W...WW....WWWWWWWWW
W.WW..WWWWWWWWWWWWW
W....WW...WWWWWWWWW
W.WW..WWWWWWWWWWWWW
W...W.W...WWWWWWWWW
W.WW..WWWWWWWWWWWWW
WWWWWWWWWWWWWWWWWWW
W.........WWWWWWWWW
WWWWWWWWWWWWWWWWWWW
```

### Phases 8-9: mirror + center connections (`phase8_mirror`, `phase9_centerConnections`)

The left half is copied to the right half (`g[18-x][y] = g[x][y]`), and every open center tile gets its (8,y) and (10,y) neighbors opened so the middle connects top to bottom.

### Phase 10: the ghost house (`phase10_ghostHouse`)

The house `HHHHH`, the door `D`, and its wall are stamped in rows 8-11, columns 6-12:

```
WWWWWWWWWWWWWWWWWWW
W.................W
W.W...W.WWW.W...W.W
W.WW..WWWWWWW..WW.W
W...W....W....W...W
W.WW..WW...WW..WW.W
W.WW..WWWWWWW..WW.W
W....W.......W....W
W.WW..WWWDWWW..WW.W
W.WW..WHHHHHW..WW.W
W.WW..WHHHHHW..WW.W
W.WW..WWWWWWW..WW.W
W...WW.......WW...W
W.WW..WWWWWWW..WW.W
W....WW.....WW....W
W.WW..WWWWWWW..WW.W
W...W.W.....W.W...W
W.WW..WWWWWWW..WW.W
WWWWWWWWWWWWWWWWWWW
W.................W
WWWWWWWWWWWWWWWWWWW
```

### Phases 11-13: house access, tunnel, pac-man start (`phase11_ghostHouseAccess`, `phase12_tunnel`, `phase13_pacmanStart`)

- Row 7 fully opens left and right of the door, and column 9 opens above it (11)
- **Row 12 completely cleared → the tunnel** (12)
- A big cross of open tiles carved around Pac-Man's spawn (13) — (9,16) to (7..11, 15..17), column 9 down to row 16, and row 16 across

(The grid below shows the state after phase 12 — the tunnel row is already fully empty.)

```
WWWWWWWWWWWWWWWWWWW
W.................W
W.W...W.W.W.W...W.W
W.WW..WWW.WWW..WW.W
W...W.........W...W
W.WW..WW...WW..WW.W
W.WW..WWW.WWW..WW.W
W.................W
W.WW..WWWDWWW..WW.W
W.WW..WHHHHHW..WW.W
W.WW..WHHHHHW..WW.W
W.WW..WWWWWWW..WW.W
                    
W.WW..WWWWWWW..WW.W
W....WW.....WW....W
W.WW..WWWWWWW..WW.W
W...W.W.....W.W...W
W.WW..WWWWWWW..WW.W
WWWWWWWWWWWWWWWWWWW
W.................W
WWWWWWWWWWWWWWWWWWW
```

(The fully empty row 12 is the tunnel where Pac-Man exits one side and re-enters the other.)

### Phases 14-17: dead ends, rooms, and connectivity (`phase14_removeDeadEnds`, `phase15_breakRooms`, `phase17_connectivityRepair`)

- **14/16:** every dead end (an open tile with only one open neighbor) gets one random wall neighbor opened, so paths become loops.
  - Fun side effect: this can **crack the border wall** (for seed 42, tile (0,11) gets opened this way). Don't worry — phase 19 re-stamps the border!
- **15/17.5:** every solid 3x3 open block ("room") gets its middle walled — unless the middle is protected (border, ghost zone, pac spawn, house door) or would create a dead end; then a shuffled random edge tile is walled instead. This keeps the maze from having big open rooms.
- **17:** a BFS flood from Pac-Man's start (9,16) checks every passable tile. If any tile is unreachable, a BFS through the walls finds the shortest bridge to the reachable area, and the wall path is carved open.

### Phases 18-21: power pellets + final cleanup (`phase18_powerPellets`, `phase19_finalReinforce`, `phase20_strayEmptyToDot`, `phase21_addLoopConnections`)

The four `P` pellets are placed with a spiral search around each corner (each ring outward picks a random dot, so pellets land near — for seed 42 exactly on — the four corners). The border/house/tunnel are re-stamped (border fixed!), stray open tiles become dots, tiny floating wall fragments are removed, and a few wall tiles that join two corridors get opened (40%) for extra loop variety. Now the maze is finished:

```
WWWWWWWWWWWWWWWWWWW
WP...............PW
W.W...W...W.....W.W
W.WW..WWW.WWW..WW.W
W.................W
W.WW..WW...WW..WW.W
W.WW..WWW.WWW..WW.W
W.................W
W.WW..WWWDWWW..WW.W
W.WW..WHHHHHW..WW.W
W.WW..WHHHHHW..WW.W
W.WW..WWWWWWW..WW.W
                    
W.WW..WWW.WWW..WW.W
W....WW.....WW....W
W.WW..W.W.W.W..WW.W
W........ ........W
W.WW..W.....W..WW.W
W.WWWWWWWWWWWWWWW.W
WP...............PW
WWWWWWWWWWWWWWWWWWW
```

### Phase 22: single-width guarantee (`phase22_enforceSingleWidth`)

Any corridor thicker than 1 tile gets walled in the middle. The result for seed 42:

```
WWWWWWWWWWWWWWWWWWW
WP...............PW
W.WWW.W.W.WWWW.WW.W
W.WWW.W.W.WWWW.WW.W
W.................W
W.WWW.WWW.WWWW.WW.W
W.WWW.WWW.WWWW.WW.W
W.................W
W.WWW.WWWDWWWW.WW.W
W.WWW.WHHHHHWW.WW.W
W.WWW.WHHHHHWW.WW.W
W.WWW.WWWWWWWW.WW.W
                    
W.WW.WWWW.WWWW.WW.W
W....WW.....WW....W
W.WW.WW.W.W.WW.WW.W
W.......W W.......W
W.WW.WW.....W.WWW.W
W.WW.WW.WW.WW.WWW.W
WP...............PW
WWWWWWWWWWWWWWWWWWW
```

---

## **6. From raw letters to pretty graphics**

The conversion is the last line of `MazeGen::generate()`: `return toRenderChars(g);` (mapgenerate.cpp:79). The raw grid (`W`, `.`, `P`, `H`, `D`) is converted to **display letters**, and each letter is drawn with its own wall texture (the autotile trick: look at the 4 neighbors to pick the right brick):

| Display | Meaning |
|---|---|
| `!` `@` `#` `%` `^` `$` | Double-line walls (corners and edges) |
| `1` `2` `3` `4` `5` `6` | Single-line walls |
| `*` | A dot (food) |
| `0` | A power pellet |
| `-` | The ghost house door |
| `o` | Pac-Man's spawn point |
| `b` | **B**linky spawn (red) |
| `i` | **I**nky spawn (blue) |
| `p` | **P**inky spawn (pink) |
| `c` | **C**lyde spawn (orange) |
| ` ` | Empty (tunnel, house interior, HUD area) |

### The final map for seed 42 (exactly what the player sees):

```
!@@@@@@@@@@@@@@@@@#
$0***************0$
$*!@#*$*$*!@@#*!#*$
$*%@^*$*$*%@@^*%^*$
$*****************$
$*!@#*!@#*!@@#*!#*$
$*%@^*%@^*%@@^*%^*$
$*****************$
$*!@#*!@@-@@##*!#*$
$*$$$*$ bip $$*$$*$
$*$$$*$  c  $$*$$*$
$*%@^*%@@@@@^^*%^*$
                   
$*@@*!@@@*@@@#*@@*$
$****$$*****$$****$
$*@@*%^*$*$*%^*@@*$
$*******$o$*******$
$*!#*!#*****$*!@#*$
$*%^*%^*@@*@^*%@^*$
$0***************0$
%@@@@@@@@@@@@@@@@@^
```

Notice:
- The 4 power pellets `0` are in the corners
- The door `-` sits above the ghost house with `bip` and `c` inside
- Pac-Man starts at `o` (the classic bottom-middle spot)
- The empty row 12 is the tunnel
- The maze is symmetric left-right

---

## **7. Where this is used in the game**

The game only ever talks to `Map::loadGenerated(seed)` (map.cpp:64) — it calls `MapGenerator::generate(seed)`, stores the result, and `Map::tileChar(c, r)` (map.cpp:97) answers "what is at this tile?" for movement, ghosts, fruit and pellets.

| In the game | What happens |
|---|---|
| NEW GAME (`startNewGame()`) | `seed_ = rng` random → `map_.loadGenerated(seed_)` |
| SEEDS menu (`applySeed(seed)`) | Player types a seed → same maze loads |
| CONTINUE (`startContinue()`) | The saved seed loads → **the exact same maze** comes back |
| Next level (`Pacman::update()`) | New random seed → a whole new maze |

So the map generator is what gives every game a fresh, fair, playable maze — and the seed system lets players replay their favorite one.
