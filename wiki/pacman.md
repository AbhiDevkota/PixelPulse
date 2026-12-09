# **Pac-Man Game - How It Works (Simple Explanation)**

This document explains the entire Pac-Man game code in simple words — what every part does, what tools it uses, and how everything fits together. Perfect for revision before a defense or viva.

---

## **1. What is this game?**

It is a classic **Pac-Man** game where you (the yellow Pac-Man) eat dots, avoid 4 ghosts, and clear the maze. It has:

- Randomly generated mazes (same seed = same maze)
- 4 ghosts with real pathfinding (BFS)
- Power pellets, fruits, lives, score, levels
- A save/continue system and a main menu
- Keyboard + joystick controls

---

## **2. What does it use to work?**

| Technology | What it is used for |
|---|---|
| **C++** | The whole game is written in C++ |
| **SFML** | Graphics (`sf::RenderWindow`), sprites (`sf::Texture`/`sf::Sprite`), sound (`sf::Sound`), fonts, events |
| **corezone::AssetPath** (`files.h`) | Tells where audio files live (e.g. `getAudioPath("snake/food_crunch.wav")` -> `audios/snake/food_crunch.wav`) |
| **corezone::FileManager / GameDataManager** | Saves/loads the continue state and volumes |
| **HighScore** | Saves the best score |

---

## **3. The files and what each one does**

| File | Its job | Key functions in it |
|---|---|---|
| `include/pacman/pacman.h` | Declares the `Pacman` class (all functions + member variables) | class `Pacman` |
| `src/pacman/pacman.cpp` | The main game: loop, movement, collision, menus, HUD, save/continue, fruit, sound | `runPacMan()`, `Pacman::run()`, `movePac()`, `pollDirection()`, `collide()`, `startContinue()` |
| `include/pacman/map.h` | Declares the `Map` class (maze grid + drawing) | class `Map`, enum `Map::Eat` |
| `src/pacman/map.cpp` | Loads textures, holds the live grid, checks walls, eats pellets, draws the maze | `Map::loadGenerated()`, `Map::isWall()`, `Map::consume()`, `Map::render()` |
| `include/pacman/mapgenerate.h` | Declares `MapGenerator` (public wrapper) | class `MapGenerator` |
| `src/pacman/mapgenerate.cpp` | The **maze generator** — 22 phases that build a maze from a seed (see `mapgeneration.md`) | `MazeGen::generate()`, `XorShift32`, `phase2_horizontalCorridors()` … `phase22_enforceSingleWidth()` |
| `include/pacman/ghost.h` | Declares `Ghost` class + `Direction` enum | class `Ghost`, enum `Direction` |
| `src/pacman/ghost.cpp` | Ghost AI: movement, BFS pathfinding, frighten/dead/revive states | `Ghost::update()`, `Ghost::bfsToTarget()`, `Ghost::moveGhost()`, `Ghost::setFrightened()` |

---

## **4. How the game starts**

```
runPacMan(window, fileManager)                    // pacman.cpp:23
    └─> Pacman game(...)                          // constructor, pacman.cpp:30
        └─> game.initialize()                     // pacman.cpp:34
            └─> game.run()                        // pacman.cpp:152 (the big main loop)
```

**`Pacman::initialize()`** (pacman.cpp:34):
1. `setupView()` (line 58) — the letterboxed view (game area fills ~60% of screen)
2. `loadTextures()` (line 71) — pacman, ghost, fruit, menu textures
3. `loadAudio()` (line 92) — all sounds
4. `generateNewMap()` (line 117) — random seed → `map_.loadGenerated(seed)`
5. `reset()` (line 122) — score/lives/level back to start

> **Why cap at 60 FPS?** Without it the loop runs at thousands of FPS, so each frame's movement step becomes smaller than the tile-center tolerance, and the game logic that snaps entities to tile centers would misfire. 60 FPS keeps movement steps consistent.

---

## **5. The main loop (`Pacman::run()` — pacman.cpp:152)**

```
while (window open AND not quit)
    dt = time since last frame (clamped to 0.05s)
    if in menu      -> processMenuEvents(quit), updateMenuAnimation(dt), renderMenu()
    else            -> processGameEvents(quit), pollDirection(), update(dt), render()
```

- **Menu mode:** navigate NEW GAME / CONTINUE / SEEDS / SETTINGS / EXIT
- **Playing mode:** handle events (Escape = save + go to menu, R = restart, Enter = play again after losing), poll input, update the game, draw it

When quitting mid-game, the current state (seed/score/lives/level) is saved to `config/PACMAN_state_data.sav` by `saveContinueData()` (line 1001).

---

## **6. Movement & the tunnel (tunnel wala)**

**Input polling (`Pacman::pollDirection()` — pacman.cpp:247)** — reads the keyboard/joystick **live every frame** (not from event queue, because the event queue can starve and freeze Pac-Man). A held key latches the *desired* direction (`pacWant_`).

**Committing the turn (`Pacman::movePac(float dist)` — pacman.cpp:313)** — a turn only happens when Pac-Man **arrives exactly at a tile center**:
1. Snap position to the integer tile
2. If the wanted direction's tile is not a wall → change direction
3. If the tile ahead in the current direction is a wall → stop
4. Eat any pellet on this tile via `map_.consume(c, r)` (dot +10, power pellet +50 + ghosts frightened)
5. Move a small step in the current direction

**Tunnel rules** (pacman.cpp:324, 365): while Pac-Man is outside the map horizontally (`x < 0` or `x >= Map::COLS`, i.e. inside the tunnel), **all input is ignored** — he keeps moving until he re-emerges on the other side. `movePac()` wraps him around (`x < -1` → `Map::COLS`). This prevents him from turning and walking off the map.

Both `pollDirection()` and `movePac()` check the tunnel, so input is dead the whole way through (entry to exit).

---

## **7. Pellets, power pellets & fruit**

| Item | Score | Effect |
|---|---|---|
| Dot `*` | +10 | Just score |
| Power pellet `0` | +50 | Ghosts become frightened for 7 seconds (edible) |
| Fruit | +20 | Ghosts become frightened for 4 seconds; plays a crunch sound |

Fruit spawns after every 10 pellets eaten (`pelletsEaten_ % 10 == 0`, pacman.cpp:301), on a random empty tile (`spawnFruit()` — line 1060) — but **never inside the ghost house** (`Map::isGhostHouse()`, map.cpp:117).

Eating happens in `Map::consume()` (map.cpp:122), which returns `Map::Eat::Dot` / `Map::Eat::Power` — the player score is updated in `movePac()` (pacman.cpp:334-357).

---

## **8. Ghosts (ghost movement wala)**

> **Full detail is in [`ghost.md`](ghost.md)** — every state, the real code, and a BFS walkthrough.

Each ghost has states: **normal**, **frightened**, **dead** (eyes), **reviving** (waiting in house).

At every tile center the ghost picks a direction from the legal options (no wall, no backtracking, not occupied by another ghost):

| State | What it does |
|---|---|---|
| Normal | Chase: pick the option **closest to Pac-Man** |
| Frightened | Flee: pick the option **farthest from Pac-Man** (15% random pick for variety) |
| Dead (eyes) | **BFS wala**: shortest path back to the ghost house |
| Reviving | Wait 1 second inside the house, then come out again |

**Where it happens:** the main per-frame brain is `Ghost::update(dt, baseDist, pacPos, map, ...)` (ghost.cpp:96). At each tile center it calls `Ghost::moveGhost(dist, pac, map, ...)` (line 176), which builds the legal-options list and picks per state. State is changed with `Ghost::setFrightened(seconds)` (line 73), `Ghost::eat()` (line 77), and the revive timer in `Ghost::update()` (line 100). Helpers: `Ghost::centered()` (line 83) checks the tile center, `Ghost::step()` (line 88) moves + tunnel wrap, and `dirDelta(d)`/`dirIndex(d)` (lines 9, 19) convert directions to vectors.

**BFS (Breadth-First Search):** `Ghost::bfsToTarget(map, from, to)` (ghost.cpp:123) explores tile by tile from the ghost's position until it finds the target, remembers the path with a `parent` table, then walks back to find the very first step. That first step becomes the ghost's next direction.

Ghost speeds: dead ghosts are fastest (1.2x), frightened slowest (0.6x), normal 0.85x (ghost.cpp:118).

---

## **9. Collision & lives (`Pacman::collide()` — pacman.cpp:371)**

When a ghost gets close to Pac-Man:
- **Frightened ghost** → Pac-Man eats it (+200, pacman.cpp:379), ghost becomes eyes and returns home
- **Normal ghost** → lose 1 life; if lives run out → GAME OVER (high score saved), otherwise `respawn()` (line 139) resets positions (pellets stay eaten)

---

## **10. Levels (inside `Pacman::update()` — pacman.cpp:277)**

When all pellets on the map are eaten:
```
level_++
seed_ = random new seed
map_.loadGenerated(seed_)
reset()
```
Every level is a brand-new randomly generated maze. The HUD shows the current level.

---

## **11. HUD (`Pacman::drawHud()` — pacman.cpp:426)**

- Top-left: **SCORE** and **BEST** (high score)
- Top-centre: **LEVEL**
- Top-right: small pacman icons = **lives** left (drawn by `drawPac()`, line 416)
- Centre: "YOU WIN" / "GAME OVER" + "PRESS ENTER" banner

---

## **12. Save / Continue (continue wala)**

`Pacman::saveContinueData()` (line 1001) writes to the save file (via `gameData_.saveGameState()`):
```
seed=123456
score=250
lives=3
level=1
```

`Pacman::startContinue()` (line 977):
1. **Re-reads the save file** via `loadContinueData()` (line 1011) — so a mid-session quit's latest seed is used, not stale cached values
2. Generates the map for the saved **seed** (`map_.loadGenerated(continueSeed_)`)
3. Starts with **score 0, 1 life, level 1** (a full reset on the same maze)

Related: `startNewGame()` (line 960) = random seed, `applySeed(seed)` (line 995) = player's own seed.

---

## **13. Menu system (menu wala)**

| Page | Function | What it does |
|---|---|---|
| Main | `renderMainMenu()` (line 733) | NEW GAME / CONTINUE / SEEDS / SETTINGS / EXIT |
| Seeds | `renderSeedsMenu()` (line 798) | Shows current seed, lets you enter your own seed (`applySeed`) |
| Settings | `renderSettingsMenu()` (line 871) | Master + Effect volume sliders |

Input comes from `processMenuEvents()` (line 550) — keyboard and joystick (`handleMenuJoystick()`, line 494). The menu has a cute animated background (`updateMenuAnimation()` line 1097, `drawMenuBackground()` line 1146): a pacman and a ghost wandering with random direction changes and screen wrap.

---

## **14. Sound (sound wala)**

| Sound | When |
|---|---|
| `background_music.wav` | Looping background music (volume = Master) |
| `food_chomp.wav` | Eating a dot |
| `power_pellet_chomp.wav` | Eating a power pellet |
| `ghost_chomp.wav` | Eating a ghost |
| `hurt.wav` | Getting hit (losing a life) |
| `game_over.wav` | Game over |
| `snake/food_crunch.wav` | Eating the fruit (loaded via `AssetPath::getAudioPath`) |

All sounds are loaded in `Pacman::loadAudio()` (pacman.cpp:92). Effects follow the **Effect Volume** setting (`Pacman::updateSoundVolumes()`, line 1050); music follows Master Volume.

---

## **15. Quick revision table (search these in code)**

| Search keyword | Function / what you will find |
|---|---|
| `seed wala` | `MapGenerator` / `Map::loadGenerated()` — map generation + continue seed logic |
| `tunnel wala` | `pollDirection()` + `movePac()` — tunnel input lock + wrap |
| `ghost movement wala` | `Ghost::moveGhost()` — direction choosing at tile centers |
| `BFS wala` | `Ghost::bfsToTarget()` — pathfinding to the house |
| `fruit wala` | `spawnFruit()` + `Map::isGhostHouse()` — fruit spawn + eating |
| `collision wala` | `Pacman::collide()` — ghost-pacman collision |
| `continue wala` | `startContinue()` / `saveContinueData()` — save/load continue state |
| `menu wala` | `renderMainMenu()` etc. — all menu handling |
| `sound wala` | `loadAudio()` / `updateSoundVolumes()` — audio loading and volumes |
