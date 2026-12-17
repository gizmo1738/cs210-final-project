# Crypt of Kingmaker Brandon — CS 210 Final Project

## Problem statement

Interactive software has to track a world that changes constantly and answer questions instantly: what is the shortest route, what runs next, what is in stock, how do I undo that, what am I allowed to do now, and what ranks highest. Navigation apps, operating systems, hospitals, stores, browsers and universities solve these real-world problems every day, and with plain arrays and linear scans the answers get slow and the code gets tangled.

This project solves that family of problems with the right CS 210 data structure for each one, using a dungeon-crawler game as a complete, testable world where every one of them shows up:

| In the game | Real-world problem it models | Structure |
|---|---|---|
| Shortest route between rooms | GPS and navigation routing | Graph + BFS (queue) |
| Who acts next in combat | Task scheduling: CPU scheduler, ER triage | Max-heap (priority queue) |
| Item counts by name | Warehouse / store inventory look-up | Hash table |
| Retreat to the last room | Undo / back button | Stack |
| Skill tree prerequisites | Course prerequisites, dependency trees | Tree |
| Loot ranked by value | Ranked reports such as top sellers | Binary search tree |
| Room contents that change | Dynamic lists that grow and shrink | Linked list |

## The game

A dungeon crawler in C++17 starring **PRIMO**, a young adventurer who wakes up in a prison cell beneath an old castle. To escape, PRIMO explores 11 rooms, fights monsters, levels up, learns skills, finds the iron key, gets past **Samuel the Kingsguard** and **France, the Prince of Darkness**, and defeats the short, bearded and cursed Lich King, **Brandon the King**, before walking out through the Dungeon Gate.

The game comes in two versions that share the same data structures and game data (`crypt_core.h`):

| Version | File | What it is |
|---|---|---|
| Text | `main.cpp` | Plays in any terminal. Type commands such as `go north`, `fight`, `skill fireball`. No libraries needed. |
| 8-bit | `gui.cpp` | A window with pixel-art rooms, sprites, battle menus and chiptune sound, drawn with the raylib library. |

Every data structure is hand-written. There is no `<list>`, `<stack>`, `<queue>`, `<priority_queue>`, `<map>` or `<unordered_map>`. raylib only draws pictures, plays sound and reads the keyboard.

![Title screen](screenshots/01_title.png)

## How to run

### Windows: no setup
- **8-bit version:** double-click `windows/crypt8.exe`.
- **Text version:** double-click `windows/dungeon.exe`, or run it from a terminal (`windows\dungeon.exe --seed 42`).

Both are standalone 64-bit programs that only use DLLs built into Windows 10 and 11.

### Build the text version (any computer)
```bash
clang++ -std=c++17 -Wall -Wextra -o dungeon main.cpp      # Mac
g++     -std=c++17 -Wall -Wextra -o dungeon main.cpp      # Linux / Windows (MSYS2)
./dungeon              # random dice rolls
./dungeon --seed 42    # repeatable rolls (same on every computer)
```

### Build the 8-bit version
```bash
# Mac (Homebrew):  brew install raylib
clang++ -std=c++17 gui.cpp -o crypt8 $(pkg-config --cflags --libs raylib)

# Windows (MSYS2 UCRT64):  pacman -S mingw-w64-ucrt-x86_64-raylib
g++ -std=c++17 gui.cpp -o crypt8.exe -lraylib -lopengl32 -lgdi32 -lwinmm

# Linux:  build raylib from source, then
g++ -std=c++17 gui.cpp -o crypt8 -lraylib -lGL -lm -lpthread -ldl -lrt -lX11
```

## How to play

- **Goal:** find the IRON KEY, unlock the Throne Room, defeat Brandon the King, and walk north through the gate.
- **Monsters block the way.** Fight them, or go back to the room you came from.
- **Combat is turn-based.** Every round, each fighter rolls initiative (speed + 0 to 3), and the fastest acts first. On your turn you can attack, use a skill (costs MP), drink a potion or ether, or run (60% chance).
- **Leveling up.** Winning gives XP. Each level adds +10 HP, +3 MP, +2 ATK, +1 SPD and +1 skill point, and fully heals you. A skill needs its parent skill learned first (Fireball before Meteor).
- **Text version:** type `guide` for a full how-to-play page and `help` for every command.
- **8-bit version:** the title screen has a 6-page HOW TO PLAY guide, and **H** opens it during the game.

| 8-bit controls | |
|---|---|
| Arrows / WASD | Walk (doorways and stairs change rooms) |
| Z / Enter / Space | Check things, confirm |
| X / Esc | Back / cancel |
| C | Menu: STATS, ITEMS, SKILLS, MAP, LOOT, DATA |
| B | Retreat to the previous room |
| H | Guide |
| M | Music on/off (C > SOUND also switches music and sound effects separately) |
| **Battle hotkeys** | **F**ight, **S**kill, **I**tem, **R**un, then **1–9** to pick a target or option |

| | |
|---|---|
| ![Samuel and France](screenshots/05_samuel.png) | ![Brandon the King](screenshots/06_brandon.png) |

Every attack has its own animation: Fireball, Meteor, Cleave, Shadowstep, Brandon's Royal Belly Slam, France's Shadow Blade and more.

![Battle animations](screenshots/animations.png)

## Data structures and where they are used

| Structure | Implementation (`crypt_core.h`) | Used for |
|---|---|---|
| Linked list | `LinkedList<T>`, singly linked with tail pointer | Each room's exits (the graph's adjacency lists), items, monsters, the adventure log |
| Stack | `Stack<T>`, linked | The trail of rooms behind you (`back`, `run`, **B**); flipping BFS parent chains into a forward path |
| Queue | `Queue<T>`, circular array that doubles when full | The BFS frontier for `map` and `path` distances and shortest paths |
| Heap / priority queue | `MaxHeap<T>`, array-based binary max-heap | Combat turn order: every fighter's initiative goes into the heap, and `pop()` returns the fastest |
| Hash table | `HashTable<V>`, separate chaining, djb2 hash, rehash above 0.75 load | Inventory (item → count), item catalog, room-id lookup (the 8-bit version also stores its textures and sounds in one) |
| Tree | `SkillTree`, general tree (first-child / next-sibling) | Skill tree: a skill can only be learned once its parent is |
| Binary search tree | `LootBST`, keyed by gold value | Loot ledger, listed most valuable first by a reverse in-order walk |
| Graph | `Dungeon`: rooms are vertices, doors are undirected edges | Movement, plus BFS for step distances and shortest paths. The Vault ↔ Barracks passage makes a cycle |

## Program layout

- `crypt_core.h`: helpers, a seeded random number generator, all eight data structures, `Item`, `Monster` (`makeMonster`), `Room`, `Edge`, `Dungeon` (graph + BFS). Shared by both versions.
- `main.cpp`: the text game. Covers ASCII art, the player, combat with the max-heap, commands, `guide`, endings, and `main` with `--seed`.
- `gui.cpp`: the 8-bit game. Covers pixel art drawn from rectangles into textures, generated chiptune sound, tile rooms, dialog boxes, the battle screen and pause menu, and a fixed 320×240 screen scaled up without blur.
- `gui_testbot.inc`: only compiled with `-DCRYPT_TEST`. It's a robot player used for automated testing (see below). Normal builds don't include it.

## Completed work

- All eight data structures implemented and used in both versions
- 11-room dungeon with a locked Throne Room (needs the iron key) and a healing shrine
- Characters:
  - **PRIMO**, the hero, with a goatee
  - **Samuel the Kingsguard**, a slow, tough guard in the Barracks: 40 HP, SPD 2, chubby
  - **France, the Prince of Darkness**, Samuel's partner in the Barracks: 30 HP, SPD 6. He sometimes swings a SHADOW BLADE for extra damage and drops a Shadow Gem.
  - **Brandon the King**, the final boss: 120 HP, ATK 10, SPD 4. He's short, chubby and bearded, with a ROYAL BELLY SLAM special attack.
- 8-bit battle animations:
  - Slashes for FIGHT and Power Strike, a sweeping Cleave, a flying Fireball that explodes
  - A falling Meteor with a screen flash, Backstab stabs, the Shadowstep shadow swirl with an X-slash, potion and ether sparkles
  - Enemies lunge when they attack. Brandon jumps and crashes down with a shockwave, and France throws a spinning shadow blade.
- Speed and initiative turn order with a max-heap, shown each round
- Text version: ASCII art for every monster, a `guide` command, and a Windows fix (`#ifdef _WIN32` for `isatty`)
- 8-bit version: title screen, story intro, in-game guide, animated tile rooms, battle screen with hotkeys, pause menu with live data-structure views, sound, and win / game-over screens
- An original 8-bit main theme in a calm pentatonic style (flute-like lead with vibrato, plucked-string arpeggios, drones and a temple bell), generated in code. Music and sound effects can be switched on and off separately: M, the SOUND tab in the menu, or the title screen.
- Our own random number generator (xorshift32), so `--seed 42` gives the same game on Windows, Mac and Linux
- Windows `.exe` builds of both versions

## Testing

- **Text version:** `sample_run.txt` is a full winning playthrough. `./dungeon --seed 42 < demo_input.txt` reproduces it exactly, with the same output from clang++, g++ and the Windows cross-compiler. A scripted strategy wins on 39 of 40 random seeds. A death run, invalid commands and quitting mid-fight were tested too. AddressSanitizer and UndefinedBehaviorSanitizer found no memory errors or leaks.
- **8-bit version:** the test build's robot player walks every room with BFS, fights every battle, learns skills and takes screenshots. It won on seeds 42, 7, 13 and 5, reached GAME OVER when forced to lose, and ran away from battles correctly. A showcase mode uses every skill and item once and screenshots each animation. AddressSanitizer and UndefinedBehaviorSanitizer reported no errors.

## Known issues

- Initiative has a small random roll, so a slower fighter sometimes acts before a faster one. This is on purpose.
- Running away always goes back to the previous room on the trail.
- Text version: there's no partial item-name matching (`take sword` doesn't work; `take rusty sword` does).
- The Windows `.exe` files were cross-compiled on Linux and checked to use only built-in Windows DLLs, but they haven't been tested on a real Windows PC.
- Balance is rough. Brandon is meant to be a close fight.

## Future work

- Save/load to a file
- More rooms and monsters, random layouts
- Status effects and a shop to sell loot
