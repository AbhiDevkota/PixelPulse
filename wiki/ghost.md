# **Ghost Movement - All States + BFS Explained (Ghost wala Deep Dive)**

This document explains exactly how the 4 ghosts move — in **normal** (chase), **frightened** (flee), and **dead** (eyes) states — with the **real code snippets** from `src/pacman/ghost.cpp`, and a full walkthrough of how **BFS (Breadth-First Search)** is implemented for pathfinding.

---

## **1. The Ghost class - the toolbox**

All ghost logic lives in `class Ghost` (declared in `include/pacman/ghost.h`, implemented in `src/pacman/ghost.cpp`).

```cpp
enum class Direction { NONE, UP, DOWN, LEFT, RIGHT };   // ghost.h:10

class Ghost {
    void update(float dt, float baseDist, sf::Vector2f pacPos,
                const Map& map, const std::array<sf::Vector2f,4>& allGhostPos,
                std::mt19937& rng);                       // main brain, called every frame
    void setFrightened(float seconds);                    // power pellet/fruit -> blue
    void eat();                                           // eaten -> eyes mode
    bool isFrightened() const;  bool isDead() const;  bool isReviving() const;
    sf::Vector2f pos() const;
    // private helpers:
    bool centered(sf::Vector2f p) const;                  // "am I exactly on a tile center?"
    void step(float dist);                                // move + tunnel wrap
    void moveGhost(...);                                  // decide direction at tile centers
    Direction bfsToTarget(...) const;                     // BFS -> direction towards target
};
```

**The state flags** (ghost.h:47-59):

| Variable | Meaning |
|---|---|
| `frightened_` | Countdown in seconds. > 0 = frightened (blue) mode |
| `dead_` | Eyes-only mode (ghost was eaten, returning home) |
| `reviving_` + `reviveTimer_` | Sitting in the house waiting to come back out |
| `pos_`, `dir_` | Current tile position and moving direction |
| `spawnTile_`, `home_` | Where it starts, and where dead eyes must go |
| `wasCentered_` | Remembers last frame's center state (decides once per tile!) |

**Spawns & home (map.cpp:15-16, 87-91):** the generator stamps 4 spawn letters inside the house, and `Map::reset()` scans them. Order: **blinky `b`, inky `i`, pinky `p`, clyde `c`** — always at the same tiles:

| Ghost | Spawn tile |
|---|---|
| Blinky (red) | (8, 9) |
| Inky (blue) | (9, 9) |
| Pinky (pink) | (10, 9) |
| Clyde (orange) | (9, 10) |

`home_` = blinky's tile (8,9) for **all** ghosts — the "target" dead eyes fly to (map.cpp:90).

---

## **2. The big picture - one frame of ghost life**

The game updates the 4 ghosts one at a time, and feeds the **updated** positions so two ghosts never pick the same tile (pacman.cpp:290-296):

```cpp
for (int i = 0; i < 4; ++i) gpos[i] = ghosts_[i].pos();
for (int i = 0; i < 4; ++i) {
    ghosts_[i].update(dt, dist, pacPos_, map_, gpos, rng_);
    gpos[i] = ghosts_[i].pos();     // this ghost's new pos is visible to the next one
}
```

`Ghost::update()` (ghost.cpp:96-120) does 4 jobs:

```cpp
if (reviving_) {                 // (1) sitting in the house?
    reviveTimer_ -= dt;          //     wait 1 second, then come back out
    if (reviveTimer_ <= 0.f) { reviving_ = false; wasCentered_ = false; }
    return;                      //     don't move at all while waiting
}
// (2) animation frames toggle every 0.15s
if (frightened_ > 0.f) frightened_ -= dt;                 // (3) countdown timer
float speed = dead_ ? 1.2f : (frightened_ > 0.f ? 0.6f : 0.85f);  // (4) speed per state
moveGhost(baseDist * speed, pacPos, map, allGhostPos, rng);       //     then actually move
```

**Speeds** (ghost.cpp:118) — `baseDist` is how far Pac-Man moves per frame:

| State | Speed | Reason |
|---|---|---|
| Dead (eyes) | **1.2x** | Fastest — gets back to the house quickly |
| Normal (chase) | **0.85x** | Slightly slower than Pac-Man (fair) |
| Frightened | **0.6x** | Slowest — easy to catch and eat |

**Where the state changes happen (in pacman.cpp):**

| Event | Line | Code |
|---|---|---|
| Power pellet eaten | 345 | `for (auto& g : ghosts_) g.setFrightened(7.f);` |
| Fruit eaten | 355 | `for (auto& g : ghosts_) g.setFrightened(4.f);` |
| Ghost eaten | 381 | `g.eat();` → `frightened_ = 0; dead_ = true;` |
| Reached home | ghost.cpp:186-190 | `dead_ = false; reviving_ = true; reviveTimer_ = 1.0f; pos_ = spawnTile_;` |

---

## **3. The heart of movement: `moveGhost()` (ghost.cpp:176-250)**

A ghost is like Pac-Man — it moves straight until it hits a **tile center**, and only there it decides the next direction. Two rules make this clean:

```cpp
const bool atCenter = centered(pos_);
if (atCenter && !wasCentered_) {     // decide ONCE per tile — no re-deciding mid-tile
    pos_ = { std::round(pos_.x), std::round(pos_.y) };   // snap exactly to center
    ...
}
wasCentered_ = atCenter;             // remember for next frame
step(dist);                          // then glide forward this frame
```

**Step 1 — did a dead ghost reach home?** (ghost.cpp:184-194)

```cpp
if (dead_) {
    float dx = pos_.x - home_.x, dy = pos_.y - home_.y;
    if (dx*dx + dy*dy < 1.5f) {          // within ~1 tile of the house target
        dead_ = false; reviving_ = true; reviveTimer_ = 1.0f;
        pos_ = spawnTile_;               // teleport to own spawn, wait, come back
        return;
    }
}
```

**Step 2 — build the list of legal directions** (ghost.cpp:196-215). Three filters:

```cpp
auto tileOccupied = [&](int tileX, int tileY) {          // filter 3: no double-occupancy
    for (int gi = 0; gi < 4; ++gi) {
        if (gi == index_) continue;
        if (int(std::round(allGhostPos[gi].x)) == tileX &&
            int(std::round(allGhostPos[gi].y)) == tileY) return true;
    }
    return false;
};

std::vector<Direction> opts;
for (Direction d : {Direction::UP, Direction::DOWN, Direction::LEFT, Direction::RIGHT}) {
    sf::Vector2i dd = dirDelta(d);
    int nx = c + dd.x, ny = r + dd.y;
    if (map.isWallForGhost(nx, ny)) continue;            // filter 1: no walls
    if (dd == -dirDelta(dir_) && dir_ != Direction::NONE && !dead_) continue;  // filter 2: no U-turn
    if (tileOccupied(nx, ny)) continue;                  // filter 3: no occupied tile
    opts.push_back(d);
}
```

Filter 2's subtlety: **dead ghosts ARE allowed to U-turn** (the `!dead_` condition) — eyes need to reverse freely inside the house. Normal/frightened ghosts never turn back into the tile they just came from (prevents jitter between two tiles).

**Step 3 — choose the best direction per state** (ghost.cpp:224-246):

```cpp
Direction best = opts[0];
if (dead_) {
    // ---------- DEAD STATE: follow the BFS path home ----------
    Direction bfsDir = bfsToTarget(map, pos_, home_);
    for (Direction d : opts) if (d == bfsDir) { best = d; break; }
}
else {
    // ---------- NORMAL (chase) vs FRIGHTENED (flee) ----------
    bool flee = frightened_ > 0.f;
    float bestScore = flee ? -1e9f : 1e9f;
    for (Direction d : opts) {
        sf::Vector2i dd = dirDelta(d);
        float nx = c + dd.x, ny = r + dd.y;
        float dsq = (nx - pac.x)*(nx - pac.x) + (ny - pac.y)*(ny - pac.y);
        if (flee ? dsq > bestScore : dsq < bestScore) { bestScore = dsq; best = d; }
    }
    if ((rng() % 100) < 15) best = opts[rng() % opts.size()];   // 15% random spice
}
dir_ = best;
```

---

## **4. State by state - what each one really does**

### Normal (chase) — "greedy closest"

From the legal options, pick the one **whose next tile is closest (straight-line) to Pac-Man**. This is a *greedy/nearest-neighbour* heuristic, not a path search — it looks only 1 tile ahead, so ghosts sometimes get stuck against walls (that's why the 15% random exists — it makes them wiggle out). `dsq` is squared distance (no `sqrt`, cheaper and same answer).

### Frightened (flee) — "run away"

Same loop, but pick the **farthest** option. The blue ghost will almost always turn away from you. 15% of the time it picks a random option instead — otherwise 4 frightened ghosts would be perfectly predictable.

### Dead (eyes) — "BFS home" (see section 5)

Eyes are fastest, may U-turn, and home in on `(8,9)` with a **true shortest path** computed by BFS. Once near the house they enter the door, touch the home tile, teleport to their own spawn tile and wait 1 second (`reviving_`) before re-joining the game. While reviving they are skipped by both movement and collision (`collide()` skips `isDead() || isReviving()`, pacman.cpp:373).

### The door

The house door tile (9,8) is special: it is a **wall for Pac-Man but never for ghosts** (map.cpp:109-115):

```cpp
bool Map::isWallForGhost(int c, int r) const {
    if (r < 0 || r >= ROWS) return true;
    if (c < 0 || c >= COLS) return false;       // tunnel = open
    char ch = grid_[r][c];
    if (ch == '-') return false;                // door: ghosts pass through
    return isWallChar(ch);
}
```

That's why Pac-Man can't enter the house but every ghost — dead, frightened, or normal — can.

---

## **5. BFS in detail (BFS wala - the shortest path)**

### 5.1 What is BFS?

**Breadth-First Search** explores the maze in "rings": first all tiles 1 step away, then 2 steps, then 3... Because every ring is one step farther, **the first time BFS reaches a tile, it has reached it by the shortest path**. BFS uses a **queue** (FIFO — first in, first out), which is what creates the ring order.

> **BFS vs DFS:** DFS (Depth-First Search) uses a **stack** (LIFO — last in, first out) and dives deep down one path before trying others. DFS finds *a* path fast, but not necessarily the shortest one. So BFS is the right tool here — the eyes must take the fastest route home.
> Fun fact: this codebase uses both! The ghost pathfinder is BFS (`std::queue`, ghost.cpp:138), and the wall-fragment cleanup in the map generator is a DFS-style flood fill (`std::vector` used as a stack, mapgenerate.cpp:441-469).

### 5.2 The real code, line by line (ghost.cpp:123-173)

```cpp
Direction Ghost::bfsToTarget(const Map& map, sf::Vector2f from, sf::Vector2f to) const {
    int sx = int(std::round(from.x));   int sy = int(std::round(from.y));   // ghost tile
    int tx = int(std::round(to.x));     int ty = int(std::round(to.y));     // home tile
    if (sx == tx && sy == ty) return dir_;   // already home - keep current direction

    // neighbor offsets (up, down, left, right)
    static const int dx[4] = { 0, 0, -1, 1 };
    static const int dy[4] = { -1, 1, 0, 0 };
    static const Direction dirs[4] = { Direction::UP, Direction::DOWN,
                                       Direction::LEFT, Direction::RIGHT };

    // 1) visited: don't revisit tiles; parent: who discovered this tile?
    std::vector<std::vector<bool>> visited(Map::ROWS, std::vector<bool>(Map::COLS, false));
    std::vector<std::vector<sf::Vector2i>> parent(Map::ROWS, std::vector<sf::Vector2i>(Map::COLS, {-1,-1}));

    // 2) FIFO queue - the ring engine
    std::queue<sf::Vector2i> q;
    q.push({ sx, sy });
    visited[sy][sx] = true;

    // 3) explore rings until the target is found
    bool found = false;
    while (!q.empty()) {
        auto [cx, cy] = q.front();
        q.pop();
        if (cx == tx && cy == ty) { found = true; break; }      // target reached!
        for (int d = 0; d < 4; ++d) {                            // push all 4 neighbors
            int nx = cx + dx[d], ny = cy + dy[d];
            if (nx < 0 || nx >= Map::COLS || ny < 0 || ny >= Map::ROWS || visited[ny][nx]) continue;
            if (!map.isWallForGhost(nx, ny)) {                   // walkable?
                visited[ny][nx] = true;
                parent[ny][nx] = { cx, cy };                     // "I came from here"
                q.push({ nx, ny });
            }
        }
    }
    if (!found) return dir_;                                     // safety: no path, keep going

    // 4) walk backwards from target to start - find the FIRST step
    int cx = tx, cy = ty;
    int px = parent[cy][cx].x, py = parent[cy][cx].y;
    while (!(px == sx && py == sy)) {     // stop right before the start tile
        cx = px; cy = py;
        px = parent[cy][cx].x; py = parent[cy][cx].y;
    }
    // 5) the neighbor of the start is the first step - convert to a Direction
    int ndx = cx - sx, ndy = cy - sy;
    for (int d = 0; d < 4; ++d)
        if (dx[d] == ndx && dy[d] == ndy) return dirs[d];
    return dir_;
}
```

**The 3 key ideas:**

1. **`parent` table** — when tile B is discovered from tile A, `parent[B] = A`. After the search, following parents backwards from the target traces the whole path, ending at the start. The ghost only needs the **first step** of that path (its direction for one tile), so the loop walks back until the parent *is* the start, and returns the direction from start → that tile.
2. **`visited`** — every tile is entered at most once, so BFS takes at most `rows × cols = 19 × 21 = 399` steps. Blazing fast.
3. **Rings = shortest path** — because the queue processes tiles in discovery order, the first time we pop the target, we know the path length is minimal.

### 5.3 A visual trace — ghost at (4,5), home at (6,5)

Imagine this little maze (`. `= path, `W` = wall; everything outside the 3x3 box is a wall). The dead ghost sits at (4,5) and wants home (6,5):

```
     4  5  6
 4 │ .  W  . │
 5 │ S  .  H │      S = ghost start (4,5)
 6 │ .  W  . │      H = home (6,5)
```

**BFS rings:** Ring 0 = {(4,5)}. Ring 1 = {(4,4),(5,5),(4,6)} — all tiles 1 step away. Ring 2 = from those, home (6,5). Path: (4,5) → (5,5) → (6,5) — the ghost moves **RIGHT** first.

Now the *tricky* wall case — the path is walled off from the left:

```
     4  5  6
 4 │ .  W  . │
 5 │ S  W  H │      H is walled off! Must go around:
 6 │ .  .  . │      (4,5) → (4,6) → (5,6) → (6,6) → (6,5)
```

Ring 1 = {(4,4),(4,6)} (up/down are the only exits). Ring 2 = {(5,6)}. Ring 3 = {(6,6)}. Ring 4 = {(6,5) home}. The parent walk from (6,5) gives (6,6) → (5,6) → (4,6) → (4,5), so the first step is **DOWN** (to (4,6)) — correct! A greedy "closest to home" pick would have tried to squeeze toward (5,5)/(6,5) and gotten stuck at the wall. BFS never makes that mistake.

### 5.4 Real seed 42 example — eyes going home

On the real map for seed 42, say a ghost is eaten at (5,9). Home is (8,9). This is the ghost's real BFS path on the actual maze (verified against the generator output):

```
(5,9) → (5,8) → (5,7) → (6,7) → (7,7) → (8,7) → (9,7) → (9,8) → (9,9) → (8,9)
```

It goes **up** into the fully-open row 7 corridor (phase 11 carved that row so the house has access), walks right to the door column, and enters **through the door (9,8)** — the only way in. That's exactly why the door is passable for ghosts (`isWallForGhost`). Distance: 9 tiles — and since BFS explores in rings, no shorter route exists. A greedy "closest to home" choice from (5,9) would have gone DOWN toward the maze center and wasted many steps — BFS never makes that mistake.

---

## **6. The complete state life cycle**

```
                    power pellet / fruit
                    setFrightened(7s or 4s)
  NORMAL ───────────────────────────────► FRIGHTENED
    ▲                                        │ (eaten: collide() -> g.eat())
    │                                        ▼
    │                                    DEAD (eyes, 1.2x speed)
    │                                        │ (BFS to home (8,9))
    │                                        ▼
    │ (timer done, leave the house)     touch home tile
    │          ┌──────────────────────────────────┐
    └──────────│  REVIVING (wait 1.0s at spawn)  │
               └──────────────────────────────────┘
```

| Change | Code that does it |
|---|---|
| Normal → Frightened | `Ghost::setFrightened()` (ghost.cpp:73), called from pacman.cpp:345/355 |
| Frightened → Dead | `Ghost::eat()` (ghost.cpp:77), called from `Pacman::collide()` pacman.cpp:381 |
| Dead → Reviving | ghost.cpp:186-190 — dead ghost within 1.5 tiles of home |
| Reviving → Normal | ghost.cpp:100-104 — `reviveTimer_` hits 0 after 1.0s |

---

## **7. Rendering - each state looks different (ghost.cpp:252-267)**

```cpp
const sf::Texture* tex = nullptr;
if (dead_)                  tex = &deadTex_[di][f];       // eyes only
else if (frightened_ > 0.f) tex = &frightenedTex_[di][f]; // blue/white
else                        tex = &normal_[di][f];        // normal body
```

Every ghost has 3 texture sets × 4 directions × 2 animation frames (`Ghost::loadTextures()`, ghost.cpp:38-57). The animation frame toggles every 0.15s in `update()`.

---

## **8. Quick revision table (search these in code)**

| Search keyword | What you will find |
|---|---|
| `ghost movement wala` | `Ghost::moveGhost()` — direction choosing at tile centers |
| `BFS wala` | `Ghost::bfsToTarget()` — shortest path to the house |
| `chase/flee wala` | Closest/farthest greedy pick + 15% random (ghost.cpp:235-244) |
| `dead ghost wala` | Eyes mode: home check, revive timer (ghost.cpp:184-194) |
| `ghost house wala` | Revive waiting logic (ghost.cpp:99-106) |
| `tunnel wrap wala` | `Ghost::step()` — off-map wrap (ghost.cpp:92-93) |
| `collision wala` | `Pacman::collide()` — eat or lose a life (pacman.cpp:371) |
| `ghost door` | `Map::isWallForGhost()` — door passable only for ghosts (map.cpp:109) |
