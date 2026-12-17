# Crypt of Kingmaker Brandon: 5-minute video script

Record your screen with OBS, Zoom, or the Windows Game Bar (Win + G). Keep the 5 slides and the game open, and switch between them. Read at a normal pace: each part below lists a target time.

---

## 0:00 to 0:40 | Slide 1: Title and problem
"Hi, I'm Ismael Frausto, and this is my CS 210 final project, Crypt of Kingmaker Brandon. The real-world problem is this: software has to answer questions instantly, like what's the shortest route, what task runs next, what's in stock, how do I undo that, and what am I allowed to do now. GPS apps, operating systems, hospitals and stores deal with these every day. I solved each one with the right data structure, written by hand, and I used a dungeon-crawler game as a complete world where all of those problems show up and can be tested."

## 0:40 to 1:25 | Slide 2: Architecture
"The code has three layers. crypt_core.h holds all eight data structures plus the items, monsters and the dungeon map. On top of that there are two front ends. main.cpp is the text version that runs in any terminal, and gui.cpp is an 8-bit version made with the raylib library. Because they share the same core, I added graphics without rewriting any game logic. The game loop is: explore, run into a monster, fight, collect rewards, and repeat until PRIMO escapes or dies."

## 1:25 to 2:20 | Slide 3: Data structures
"Here's where each structure is used. Linked lists hold each room's exits, items and monsters. A stack keeps the trail of rooms behind PRIMO, so going back or running away is last in, first out. A queue is the frontier for breadth-first search, which is the same idea a GPS uses to find a route. A max-heap decides combat turn order, just like a CPU scheduler or ER triage decides who goes next: each fighter rolls speed plus a small random number, and the heap always gives me the fastest one. A hash table stores the inventory, like a store's stock system, so looking up an item is O(1) on average. A tree holds the skill tree, since you can only learn a skill after its parent. A binary search tree ranks loot by gold value, and the dungeon itself is a graph with 11 rooms and 11 doors."

## 2:20 to 3:40 | Live demo (switch to the game: windows/crypt8.exe)
Show, in this order, saying what you do:
1. Title screen → New Game. "This is PRIMO."
2. Walk to the Guard Hall. "A goblin blocks the way, so I get a choice: fight or go back. Going back pops the stack."
3. Fight. "The turn order at the top comes straight from the heap: the faster fighter acts first." Use a skill such as Fireball to show an animation.
4. Press Esc to open the menu. Show the **MAP** tab ("BFS distances from where I'm standing"), **SKILLS** ("the tree"), **LOOT** ("BST, most valuable first"), and **DATA** ("the live stack, heap, hash table and graph").
5. If you have time, show the Samuel and France fight or the Brandon the King fight. Otherwise say: "The final boss is Brandon the King."

## 3:40 to 4:25 | Slide 4: Complexity and testing
"For performance, each heap push and pop is O(log k), hash look-ups are O(1) on average, and BFS is O(V plus E), linear in the size of the map. The weak spot is the loot BST: it isn't balanced, so the worst-case insert is O(n). For testing, I gave the game a seed so every run can be repeated exactly. A scripted strategy won 39 out of 40 random seeds, a robot player beat the 8-bit version on four seeds, and AddressSanitizer reported no memory errors. It also compiles with zero warnings."

## 4:25 to 5:00 | Slide 5: Results and future work
"In the end, I have a complete game you can win in two different interfaces, and every data structure from the class has a real job. The biggest thing I learned is that picking the right structure makes the feature easy: the heap made speed-based turns a few lines of code. Next, I'd replace the loot BST with an AVL tree, add saving and loading, generate random dungeons, and make a web version. The code is on my GitHub. Thanks for watching."
