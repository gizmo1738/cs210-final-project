// ====================================================================
//  CS 210 Final Project - "Crypt of Kingmaker Brandon" (starring PRIMO)
//  A text-based dungeon crawler built on hand-written data structures.
//
//  Data structures (all written from scratch, no <list>/<stack>/<queue>/
//  <unordered_map>/<map>):
//    LinkedList<T>  - room exits (graph adjacency lists), room items,
//                     room monsters, the adventure log
//    Stack<T>       - breadcrumb trail for "back"/retreat, and rebuilding
//                     BFS paths in the right order
//    Queue<T>       - the BFS frontier (map / path)
//    MaxHeap<T>     - combat turn order: fastest fighter acts first
//    HashTable<V>   - inventory, item catalog, room-id lookup
//                     (separate chaining, djb2 hash, rehash at 0.75 load)
//    SkillTree      - general tree (first-child / next-sibling)
//    LootBST        - binary search tree of loot keyed by gold value
//    Dungeon        - the graph: rooms = vertices, doors = edges, BFS
//
//  Build:  clang++ -std=c++17 -Wall -Wextra -o dungeon main.cpp
//  Run:    ./dungeon              (random rolls)
//          ./dungeon --seed 42    (repeatable rolls, good for testing)
// ====================================================================
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <ctime>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <cstdio>          // fileno / stdin
#ifdef _WIN32              // compiling on Windows?
  #include <io.h>
  #define isatty _isatty
  #define fileno _fileno
#else                      // Mac / Linux
  #include <unistd.h>
#endif
#include <vector>
using namespace std;

#include "crypt_core.h"

// ASCII art for each monster, shown when a fight starts.
// R"ART( ... )ART" is a raw string: backslashes and quotes print as-is.
const char* monsterArt(const string& kind) {
    if (kind == "goblin") return R"ART(
  /\                  /\
  \ `.    .----.    .' /
   `. `. / o  o \ .' .'
     `-.|   ^^   |.-'
        | \VVVV/ |         /
        '-.____.-'        /
       __/|    |\________/
      /   |____|
          /    \
         ^^    ^^
)ART";
    if (kind == "skeleton") return R"ART(
          .----.
         / O  O \
         \  /\  /
          |''''|            /
       .--'----'--.        /
      /  ========  \______/
     |   ========   |
         ========
          ||  ||
         _||  ||_
)ART";
    if (kind == "mimic") return R"ART(
       ______________________
      /    ___        ___   /|
     /    ( @ )      ( @ ) / |
    /_____________________/  |
    \/\/\/\/\/\/\/\/\/\/\/   |
    /\/\/\/\/\/\/\/\/\/\/\   |
   |        [======]      |  /
   |______________________| /
)ART";
    if (kind == "samuel") return R"ART(
            .-------.
           |=========|          /\
           |  o   o  |          ||
           |   ___   |          ||
        ___ \_______/ ___       ||
       /   \.-------./   \     _||_
      | [] /         \ [] |---' ||
      |   |     .     |   |     ||
      |   |           |   |     ||
       \__ \         / __/      ||
           '-.______.-'         ||
            |   ||   |
            |___||___|
           (____)(____)
)ART";
    if (kind == "brandon") return R"ART(
            _  /\  _  /\  _
           | \/  \/ \/  \/ |          ___
           |_______________|         (_@_)
          /   .--.   .--.   \          |
         |   ( @@ ) ( @@ )   |         |
         |  _,-'"""""""'-,_  |         |
          \( ''''''''''''' )/          |
       .---\ '''''''''''' /---.        |
      /     '.  '''''''  .'    \_______|
     |    .-''-.._____..-''-.   |      |
      \  |          *        | /       |
       '-'\                 /'-'       |
           '-._____________.-'         |
              |____||____|
)ART";
    if (kind == "france") return R"ART(
          /\    .------.    /\
         /  \  / ^    ^ \  /  \          /\
        /    \|  @    @  |/    \        /  \
       /      |    /\    |      \       |  |
      /       |  \_vv_/  |       \      |  |
     /    ____ \________/ ____    \     |  |
    /    /    \  /\  /\  /    \    \    |  |
   /____/      \/  \/  \/      \____\  _|__|_
        |    PRINCE  OF       |         ||
        |      DARKNESS       |         ||
        |_____________________|
           ||             ||
          _||_           _||_
)ART";
    return "";
}

string normDir(string s) {
    s = lower(trim(s));
    if (s == "n") return "north";
    if (s == "s") return "south";
    if (s == "e") return "east";
    if (s == "w") return "west";
    if (s == "u") return "up";
    if (s == "d") return "down";
    return s;
}
bool isDirection(const string& s) {
    string d = normDir(s);
    return d == "north" || d == "south" || d == "east" || d == "west" || d == "up" || d == "down";
}

// ====================================================================
//  Player
// ====================================================================
struct Player {
    int hp = 40, maxHp = 40;
    int mana = 10, maxMana = 10;
    int atk = 5;
    int speed = 5;                // turn order in combat (higher acts first)
    int level = 1, xp = 0, skillPoints = 1;
    string weapon = "fists";
    int weaponBonus = 0;
    HashTable<int> inventory;     // item key -> how many
    LootBST loot;                 // everything ever picked up, by value
    SkillTree skills;

    int xpToNext() const { return level * 20; }
    int attackPower() const { return atk + weaponBonus; }
};

struct Combatant {                // one entry in the combat turn order (max-heap)
    bool isPlayer = false;
    Monster* m = nullptr;
    int initiative = 0;           // speed + a small dice roll, re-rolled every round
    int order = 0;                // tie-breaker: you are 0, monsters 1, 2, ...
    // "a < b" means a acts AFTER b, so the top of the max-heap acts next.
    bool operator<(const Combatant& o) const {
        if (initiative != o.initiative) return initiative < o.initiative;
        return order > o.order;   // on a tie, whoever is listed first goes first
    }
};

// ====================================================================
//  Game
// ====================================================================
class Game {
    Dungeon d;
    Player p;
    HashTable<Item> catalog;
    Stack<int> trail;               // rooms we came from (for "back")
    LinkedList<string> log;         // adventure log
    int cur = 0;
    int turns = 0;
    int gateIdx = -1;
    bool running = true;
    bool echo = false;              // echo commands when input is piped in

    Room* room() { return d.rooms[cur]; }

    void addLog(const string& s) { log.pushBack("[turn " + to_string(turns) + "] " + s); }

    bool readLine(const string& prompt, string& line) {
        cout << prompt;
        if (!getline(cin, line)) { cout << "\n"; return false; }
        if (echo) cout << line << "\n";
        return true;
    }

    int livingMonsters(Room* r) const {
        int n = 0;
        for (auto* m = r->monsters.begin(); m; m = m->next)
            if (m->data.hp > 0) n++;
        return n;
    }

    // ---------------- world building ----------------
    void buildCatalog() {
        auto add = [&](const string& n, const string& k, int v, int pw, const string& ds) {
            catalog.put(n, Item{n, k, v, pw, ds});
        };
        add("potion",       "heal",     10, 25, "Restores 25 HP.");
        add("ether",        "mana",     15, 8,  "Restores 8 MP.");
        add("rusty-sword",  "weapon",   20, 3,  "+3 attack. Better than fists.");
        add("silver-sword", "weapon",   70, 7,  "+7 attack. Undead hate it.");
        add("iron-key",     "key",      5,  0,  "A heavy key with a skull on it.");
        add("gold-coins",   "treasure", 25, 0,  "A pouch of old coins.");
        add("ruby",         "treasure", 90, 0,  "A ruby the size of your fist.");
        add("goblin-tooth", "treasure", 8,  0,  "Gross. Somebody collects these.");
        add("bone-charm",   "treasure", 35, 0,  "A charm carved from bone.");
        add("crown",        "treasure", 200, 0, "Brandon the King's crown.");
        add("shadow-gem",   "treasure", 60, 0,  "A gem that swallows the light.");
    }

    void buildDungeon() {
        int cell = d.addRoom("cell", "Prison Cell",
            "Damp stone walls and a rusted-open cell door. You don't remember how you got here.");
        int hall = d.addRoom("hall", "Guard Hall",
            "Overturned tables and a dying torch. Something is snacking on a guard's lunch.");
        int armory = d.addRoom("armory", "Armory",
            "Racks of broken weapons line the walls. A few things still look usable.");
        int crypt = d.addRoom("crypt", "Crypt",
            "Rows of stone coffins. One is open... and empty. Stairs lead down.");
        int cata = d.addRoom("catacombs", "Catacombs",
            "Bones stacked to the ceiling. Something rattles in the dark.");
        int vault = d.addRoom("vault", "Treasure Vault",
            "Gold glitters everywhere. One of the chests has teeth. A crawlspace leads up.");
        int lib = d.addRoom("library", "Forbidden Library",
            "Dusty books whisper your name. A blue glow comes from the north.");
        int shrine = d.addRoom("shrine", "Moonlit Shrine",
            "A pool of glowing water. Just standing here makes you feel stronger.");
        int barracks = d.addRoom("barracks", "Barracks",
            "Bunk beds, the smell of old socks, and the king's own guard. A hatch leads down.");
        int throne = d.addRoom("throne", "Throne Room",
            "A throne made of bones. Cold green fire. Something ancient is waiting for you.");
        gateIdx = d.addRoom("gate", "Dungeon Gate", "Fresh air. Moonlight. Freedom.");

        d.connect(cell, "north", hall, "south");
        d.connect(hall, "east", armory, "west");
        d.connect(hall, "west", crypt, "east");
        d.connect(crypt, "down", cata, "up");
        d.connect(cata, "east", vault, "west");
        d.connect(hall, "north", lib, "south");
        d.connect(lib, "north", shrine, "south");
        d.connect(lib, "east", barracks, "west");
        d.connect(vault, "up", barracks, "down");   // secret passage = a cycle in the graph
        d.connect(barracks, "north", throne, "south");
        d.connect(throne, "north", gateIdx, "south");

        d.rooms[cell]->items.pushBack("potion");
        d.rooms[armory]->items.pushBack("rusty-sword");
        d.rooms[armory]->items.pushBack("potion");
        d.rooms[crypt]->items.pushBack("ether");
        d.rooms[cata]->items.pushBack("iron-key");
        d.rooms[cata]->items.pushBack("gold-coins");
        d.rooms[vault]->items.pushBack("silver-sword");
        d.rooms[vault]->items.pushBack("ruby");
        d.rooms[lib]->items.pushBack("potion");
        d.rooms[shrine]->items.pushBack("ether");
        d.rooms[barracks]->items.pushBack("potion");

        d.rooms[hall]->monsters.pushBack(makeMonster("goblin"));
        d.rooms[crypt]->monsters.pushBack(makeMonster("skeleton"));
        d.rooms[cata]->monsters.pushBack(makeMonster("goblin"));
        d.rooms[cata]->monsters.pushBack(makeMonster("skeleton"));
        d.rooms[vault]->monsters.pushBack(makeMonster("mimic"));
        d.rooms[barracks]->monsters.pushBack(makeMonster("samuel"));
        d.rooms[barracks]->monsters.pushBack(makeMonster("france"));
        d.rooms[throne]->monsters.pushBack(makeMonster("brandon"));

        d.rooms[throne]->locked = true;
        d.rooms[shrine]->shrine = true;
        cur = cell;
        d.rooms[cell]->visited = true;
    }

    void buildSkills() {
        SkillTree& t = p.skills;
        t.add("Adventurer",   "Power Strike", "A heavy two-handed swing.",           12, 3);
        t.add("Power Strike", "Cleave",       "Sweep through every enemy at once.",  10, 6, true);
        t.add("Adventurer",   "Fireball",     "Hurl a ball of fire.",                15, 5);
        t.add("Fireball",     "Meteor",       "Call down a burning rock from above.", 28, 10);
        t.add("Adventurer",   "Backstab",     "Quick, cheap, sneaky.",               10, 2);
        t.add("Backstab",     "Shadowstep",   "Vanish and strike from the shadows.", 18, 4);
    }

    // ---------------- leveling ----------------
    void gainXp(int amount) {
        if (amount <= 0) return;
        p.xp += amount;
        cout << "You gain " << amount << " XP.\n";
        while (p.xp >= p.xpToNext()) {
            p.xp -= p.xpToNext();
            p.level++;
            p.maxHp += 10;
            p.maxMana += 3;
            p.atk += 2;
            p.speed++;
            p.skillPoints++;
            p.hp = p.maxHp;
            p.mana = p.maxMana;
            cout << "*** LEVEL UP! You are now level " << p.level
                 << ". +10 max HP, +3 max MP, +2 attack, +1 speed, +1 skill point. Fully healed. ***\n";
            addLog("Reached level " + to_string(p.level));
        }
    }

    // ---------------- items ----------------
    bool takeItem(const string& key) {
        Room* r = room();
        if (!r->items.find([&](const string& s) { return s == key; })) {
            cout << "There's no " << key << " here.\n";
            return false;
        }
        r->items.removeFirst([&](const string& s) { return s == key; });
        Item* it = catalog.get(key);
        if (int* c = p.inventory.get(key)) (*c)++;
        else p.inventory.put(key, 1);
        p.loot.insert(key, it->value);
        cout << "You pick up the " << key << " (worth " << it->value << "g).\n";
        addLog("Picked up " + key);
        if (it->kind == "weapon" && it->power > p.weaponBonus) {
            p.weapon = key;
            p.weaponBonus = it->power;
            cout << "You equip the " << key << ". Attack is now " << p.attackPower() << ".\n";
        }
        return true;
    }

    // Returns true if the item was actually used (costs a turn in combat).
    bool useItem(const string& key) {
        int* c = p.inventory.get(key);
        if (!c) { cout << "You don't have a " << key << ".\n"; return false; }
        Item* it = catalog.get(key);
        auto consume = [&]() {
            (*c)--;
            if (*c == 0) p.inventory.remove(key);
        };
        if (it->kind == "heal") {
            if (p.hp == p.maxHp) { cout << "You're already at full health.\n"; return false; }
            int before = p.hp;
            p.hp = min(p.maxHp, p.hp + it->power);
            consume();
            cout << "You drink the potion. +" << (p.hp - before) << " HP (" << p.hp << "/" << p.maxHp << ").\n";
            return true;
        }
        if (it->kind == "mana") {
            if (p.mana == p.maxMana) { cout << "Your mana is already full.\n"; return false; }
            int before = p.mana;
            p.mana = min(p.maxMana, p.mana + it->power);
            consume();
            cout << "You drink the ether. +" << (p.mana - before) << " MP (" << p.mana << "/" << p.maxMana << ").\n";
            return true;
        }
        if (it->kind == "weapon") {
            p.weapon = key;
            p.weaponBonus = it->power;
            cout << "You equip the " << key << ". Attack is now " << p.attackPower() << ".\n";
            return true;
        }
        if (it->kind == "key") {
            cout << "It'll open a locked door. Just walk into one while carrying it.\n";
            return false;
        }
        cout << "It's shiny. That's all it does.\n";
        return false;
    }

    // ---------------- movement ----------------
    void enterRoom(int to, bool rememberTrail) {
        Room* dest = d.rooms[to];
        if (dest->locked) {
            if (p.inventory.contains("iron-key")) {
                dest->locked = false;
                cout << "You turn the iron key. The great door grinds open...\n";
                addLog("Unlocked the " + dest->name);
            } else {
                cout << "The door to the " << dest->name << " is locked. There's a skull-shaped keyhole.\n";
                return;
            }
        }
        if (rememberTrail) trail.push(cur);
        cur = to;
        turns++;
        if (p.mana < p.maxMana) p.mana++;        // walking slowly regenerates mana
        if (!dest->visited) {
            dest->visited = true;
            addLog("Discovered the " + dest->name);
        }
        if (to == gateIdx) { victory(); return; }
        look();
        if (dest->shrine && !dest->shrineUsed) {
            dest->shrineUsed = true;
            p.hp = p.maxHp;
            p.mana = p.maxMana;
            cout << "The shrine's light washes over you. HP and MP fully restored!\n";
            addLog("Blessed by the shrine");
        }
    }

    void go(const string& arg) {
        if (arg.empty()) { cout << "Go where? (north, south, east, west, up, down)\n"; return; }
        Room* r = room();
        if (livingMonsters(r) > 0) {
            cout << theName(r->monsters.begin()->data, true)
                 << " blocks your way! 'fight' it, or 'back' to retreat.\n";
            return;
        }
        string dir = normDir(arg);
        Edge* e = r->exits.find([&](const Edge& x) { return x.dir == dir; });
        if (!e) { cout << "You can't go " << dir << " from here.\n"; return; }
        enterRoom(e->to, true);
    }

    void back() {
        if (trail.empty()) { cout << "You haven't been anywhere yet.\n"; return; }
        int prev = trail.pop();
        cout << "You retrace your steps...\n";
        enterRoom(prev, false);
    }

    // ---------------- combat ----------------
    void printTurnOrder(int round, const MaxHeap<Combatant>& turns) {
        cout << "\n--- Round " << round << " --- Turn order (fastest first): ";
        vector<Combatant> order = turns.inOrder();
        for (size_t i = 0; i < order.size(); i++) {
            cout << (order[i].isPlayer ? "You" : order[i].m->name) << " [" << order[i].initiative << "]";
            if (i + 1 < order.size()) cout << " -> ";
        }
        cout << "\n";
    }

    // Draw each kind of monster in the room once, with its stats.
    void showMonsterArt(Room* r) {
        vector<string> drawn;
        for (auto* n = r->monsters.begin(); n; n = n->next) {
            const Monster& m = n->data;
            if (m.hp <= 0) continue;
            bool seen = false;
            for (const string& k : drawn) if (k == m.kind) seen = true;
            if (!seen) { cout << monsterArt(m.kind); drawn.push_back(m.kind); }
            cout << "  " << m.name << "   HP " << m.hp << "/" << m.maxHp << "   ATK " << m.atk
                 << "   SPD " << m.speed << (m.boss ? "   *** BOSS ***" : "") << "\n";
        }
    }

    enum TurnResult { ACTED, FLED, QUIT };

    TurnResult playerTurn(Room* r) {
        while (true) {
            vector<Monster*> alive;
            for (auto* n = r->monsters.begin(); n; n = n->next)
                if (n->data.hp > 0) alive.push_back(&n->data);

            cout << "  You: " << p.hp << "/" << p.maxHp << " HP, " << p.mana << "/" << p.maxMana << " MP\n";
            for (int i = 0; i < (int)alive.size(); i++)
                cout << "  " << i + 1 << ") " << alive[i]->name << " " << alive[i]->hp << "/"
                     << alive[i]->maxHp << " HP\n";

            string line;
            if (!readLine("combat> ", line)) return QUIT;
            istringstream ss(line);
            vector<string> words;
            for (string w; ss >> w;) words.push_back(lower(w));
            if (words.empty()) continue;

            // Optional target number at the end: "attack 2", "skill fireball 2"
            int target = 0;
            if (words.size() > 1 && isdigit((unsigned char)words.back()[0])) {
                target = atoi(words.back().c_str()) - 1;
                words.pop_back();
                if (target < 0 || target >= (int)alive.size()) {
                    cout << "No enemy #" << target + 1 << ".\n";
                    continue;
                }
            }
            string cmd = words[0];

            if (cmd == "attack" || cmd == "a") {
                Monster* m = alive[target];
                int dmg = p.attackPower() + roll(0, 3);
                m->hp = max(0, m->hp - dmg);
                cout << "You hit " << theName(*m, false) << " with your " << p.weapon << " for " << dmg << " damage.";
                cout << (m->hp == 0 ? " It falls!\n" : "\n");
                return ACTED;
            }
            if (cmd == "skill" || cmd == "cast" || cmd == "s") {
                if (words.size() < 2) { cout << "Use which skill? Learned: "; listLearned(); continue; }
                string name;
                for (size_t i = 1; i < words.size(); i++) name += words[i];
                Skill* s = p.skills.find(name);
                if (!s || s == p.skills.getRoot()) { cout << "No skill called '" << name << "'.\n"; continue; }
                if (!s->learned) { cout << "You haven't learned " << s->name << " yet.\n"; continue; }
                if (p.mana < s->manaCost) {
                    cout << s->name << " needs " << s->manaCost << " MP, you have " << p.mana << ".\n";
                    continue;
                }
                p.mana -= s->manaCost;
                vector<Monster*> hits = s->hitsAll ? alive : vector<Monster*>{alive[target]};
                cout << "You use " << s->name << "!\n";
                for (Monster* m : hits) {
                    int dmg = s->damage + p.attackPower() / 2 + roll(0, 2);
                    m->hp = max(0, m->hp - dmg);
                    cout << "  " << m->name << " takes " << dmg << " damage." << (m->hp == 0 ? " It falls!\n" : "\n");
                }
                return ACTED;
            }
            if (cmd == "potion" || cmd == "ether") {
                if (useItem(cmd)) return ACTED;
                continue;
            }
            if (cmd == "use" && words.size() > 1) {
                if (useItem(toKey(words[1]))) return ACTED;
                continue;
            }
            if (cmd == "run" || cmd == "flee" || cmd == "back") {
                if (trail.empty()) { cout << "There's nowhere to run!\n"; continue; }
                if (roll(1, 100) <= 60) {
                    cout << "You escape!\n";
                    addLog("Ran away from the " + r->name);
                    back();
                    return FLED;
                }
                cout << "You try to run, but they cut you off!\n";
                return ACTED;
            }
            if (cmd == "skills") { cout << "Learned: "; listLearned(); continue; }
            cout << "Combat commands: attack [#], skill <name> [#], potion, ether, run, skills\n";
        }
    }

    void listLearned() {
        vector<Skill*> ls = p.skills.learnedSkills();
        if (ls.empty()) { cout << "(none yet - try 'learn' outside combat)\n"; return; }
        for (size_t i = 0; i < ls.size(); i++)
            cout << ls[i]->name << " (" << ls[i]->manaCost << " MP)" << (i + 1 < ls.size() ? ", " : "\n");
    }

    void monsterAttack(Monster& m) {
        int dmg = m.atk + roll(0, 2);
        if (m.boss && roll(1, 100) <= 25) {
            dmg += 6;
            cout << theName(m, true) << " does a ROYAL BELLY SLAM for " << dmg << " damage!\n";
        } else if (m.kind == "france" && roll(1, 100) <= 25) {
            dmg += 4;
            cout << theName(m, true) << " swings his SHADOW BLADE for " << dmg << " damage!\n";
        } else {
            cout << theName(m, true) << " attacks you for " << dmg << " damage.\n";
        }
        p.hp = max(0, p.hp - dmg);
    }

    void fight() {
        Room* r = room();
        if (livingMonsters(r) == 0) { cout << "There's nothing here to fight.\n"; return; }

        cout << "\n======== COMBAT ========\n";
        showMonsterArt(r);

        int round = 1;
        while (livingMonsters(r) > 0) {
            // Every round, each fighter rolls initiative (speed + 0..3) and goes
            // into a max-heap. Popping the heap always gives the fastest fighter.
            MaxHeap<Combatant> turns;
            turns.push(Combatant{true, nullptr, p.speed + roll(0, 3), 0});
            int idx = 1;
            for (auto* n = r->monsters.begin(); n; n = n->next, idx++)
                if (n->data.hp > 0)
                    turns.push(Combatant{false, &n->data, n->data.speed + roll(0, 3), idx});
            printTurnOrder(round, turns);

            while (!turns.empty() && livingMonsters(r) > 0) {
                Combatant c = turns.pop();
                if (c.isPlayer) {
                    TurnResult res = playerTurn(r);
                    if (res == QUIT) { running = false; return; }
                    if (res == FLED) return;
                } else {
                    if (c.m->hp <= 0) continue;        // killed earlier this round
                    monsterAttack(*c.m);
                    if (p.hp <= 0) { gameOver(theName(*c.m, false)); return; }
                }
            }
            round++;
        }

        // Victory: collect XP, drop loot on the floor, clear the room.
        cout << "\n======== VICTORY ========\n";
        int xp = 0;
        for (auto* n = r->monsters.begin(); n; n = n->next) {
            xp += n->data.xp;
            if (!n->data.drop.empty()) {
                r->items.pushBack(n->data.drop);
                cout << theName(n->data, true) << " dropped: " << n->data.drop << "\n";
            }
            addLog("Defeated " + theName(n->data, false));
        }
        r->monsters.clear();
        gainXp(xp);
        cout << "Type 'take all' to grab the loot.\n";
    }

    // ---------------- endings ----------------
    void gameOver(const string& killer) {
        cout << "\n  ____    _    __  __ _____    _____     _______ ____  \n"
                " / ___|  / \\  |  \\/  | ____|  / _ \\ \\   / / ____|  _ \\ \n"
                "| |  _  / _ \\ | |\\/| |  _|   | | | \\ \\ / /|  _| | |_) |\n"
                "| |_| |/ ___ \\| |  | | |___  | |_| |\\ V / | |___|  _ < \n"
                " \\____/_/   \\_\\_|  |_|_____|  \\___/  \\_/  |_____|_| \\_\\\n\n";
        cout << "PRIMO was defeated by " << killer << " in the " << room()->name << ".\n";
        addLog("Defeated by " + killer);
        summary();
        running = false;
    }

    void victory() {
        cout << "\n*************************************************\n"
                "*   PRIMO pushes open the gate and steps into   *\n"
                "*   the moonlight. Brandon the King is beaten   *\n"
                "*   and the crypt is behind you!  ~ YOU WIN ~   *\n"
                "*************************************************\n";
        addLog("Escaped the dungeon!");
        summary();
        running = false;
    }

    void summary() {
        int visited = 0;
        for (Room* r : d.rooms) if (r->visited) visited++;
        cout << "\nFinal level: " << p.level << "   Turns: " << turns
             << "   Rooms explored: " << visited << "/" << d.rooms.size() << "\n";
        cout << "Loot value: " << p.loot.total() << "g   Best find: " << p.loot.best() << "\n";
    }

    // ---------------- commands ----------------
    void help() {
        cout << "\nExploring:\n"
                "  look (l)             describe the room\n"
                "  go <dir> / n s e w u d   move through a door\n"
                "  back                 retreat to the previous room (stack)\n"
                "  map                  rooms you've found and how far away they are (BFS)\n"
                "  path <room>          shortest route to a room you've visited (BFS)\n"
                "Items:\n"
                "  take <item> / take all   pick things up\n"
                "  inv (i)              inventory (hash table)\n"
                "  use <item>           drink a potion/ether, equip a weapon\n"
                "  loot                 everything you've found, most valuable first (BST)\n"
                "Character:\n"
                "  fight                start combat (max-heap turn order)\n"
                "  skills               show the skill tree (tree)\n"
                "  learn <skill>        spend a skill point\n"
                "  stats                your character sheet\n"
                "  log                  adventure log (linked list)\n"
                "  guide                how to play, step by step\n"
                "  quit\n";
    }

    void guide() {
        cout << "\n================ HOW TO PLAY ================\n"
                "THE GOAL\n"
                "  Help PRIMO escape. Find the IRON KEY (somewhere below),\n"
                "  unlock the Throne Room, defeat BRANDON THE KING, then walk\n"
                "  north through the Dungeon Gate.\n\n"
                "HOW A TURN WORKS\n"
                "  You type a command and press Enter. The game does it and\n"
                "  prints what happened. Nothing moves until you type again.\n\n"
                "MOVING\n"
                "  'go north' (or just 'n'): walk through a door.\n"
                "  'back': go back to the room you came from (a stack).\n"
                "  'look': print the room again (exits, items, enemies).\n"
                "  'map' and 'path <room>': find your way (BFS on the graph).\n\n"
                "MONSTERS\n"
                "  Monsters block the way forward. 'fight' them, or 'back' out.\n\n"
                "FIGHTING\n"
                "  Each round everyone rolls initiative = SPEED + 0..3.\n"
                "  The fastest acts first (a max-heap picks who goes next).\n"
                "  On your turn type one of:\n"
                "    attack [#]           hit an enemy (# picks which one)\n"
                "    skill <name> [#]     use a skill, costs MP\n"
                "    potion / ether       heal HP / restore MP\n"
                "    run                  60% chance to escape\n\n"
                "GETTING STRONGER\n"
                "  'take all' picks up loot. Better swords equip themselves.\n"
                "  Winning gives XP. Each level: +10 HP, +3 MP, +2 ATK,\n"
                "  +1 SPD, +1 skill point, and a full heal.\n"
                "  'skills' shows the tree; 'learn fireball' spends a point.\n"
                "  A skill needs its parent first (Fireball before Meteor).\n"
                "  The Moonlit Shrine heals you once.\n\n"
                "TIPS\n"
                "  Goblins are fast (SPD 7). Samuel is slow but tough.\n"
                "  France, the Prince of Darkness, is quick (SPD 6) and\n"
                "  sometimes swings a SHADOW BLADE for extra damage.\n"
                "  Save Meteor and potions for Brandon the King.\n"
                "=============================================\n";
    }

    void look() {
        Room* r = room();
        cout << "\n== " << r->name << " ==\n" << r->desc << "\n";
        cout << "Exits:";
        for (auto* e = r->exits.begin(); e; e = e->next) {
            Room* other = d.rooms[e->data.to];
            cout << "  " << e->data.dir << " (" << (other->visited ? other->name : "???")
                 << (other->locked ? ", locked" : "") << ")";
        }
        cout << "\n";
        if (!r->items.empty()) {
            cout << "Items:";
            for (auto* n = r->items.begin(); n; n = n->next) cout << "  " << n->data;
            cout << "\n";
        }
        if (livingMonsters(r) > 0) {
            cout << "ENEMIES:";
            for (auto* n = r->monsters.begin(); n; n = n->next)
                if (n->data.hp > 0) cout << "  " << n->data.name << " (" << n->data.hp << " HP, speed " << n->data.speed << ")";
            cout << "\n'fight' or 'back' to retreat.\n";
        }
    }

    void take(const string& arg) {
        if (arg.empty()) { cout << "Take what?\n"; return; }
        if (livingMonsters(room()) > 0) { cout << "Not with enemies watching you!\n"; return; }
        if (arg == "all") {
            vector<string> names;
            for (auto* n = room()->items.begin(); n; n = n->next) names.push_back(n->data);
            if (names.empty()) { cout << "Nothing here to take.\n"; return; }
            for (const string& s : names) takeItem(s);
            return;
        }
        takeItem(toKey(arg));
    }

    void inventory() {
        vector<string> keys = p.inventory.keys();
        cout << "Weapon: " << p.weapon << " (+" << p.weaponBonus << ")\n";
        if (keys.empty()) { cout << "Your bag is empty.\n"; return; }
        cout << "Bag:\n";
        for (const string& k : keys) {
            Item* it = catalog.get(k);
            cout << "  " << *p.inventory.get(k) << "x " << k
                 << string(k.size() < 14 ? 14 - k.size() : 1, ' ') << it->desc << "\n";
        }
        cout << "(hash table: " << p.inventory.size() << " keys in " << p.inventory.buckets_() << " buckets)\n";
    }

    void showSkills() {
        cout << "\nSkill points: " << p.skillPoints << "\n";
        p.skills.print();
        cout << "Learn one with: learn <skill name>\n";
    }

    void learn(const string& arg) {
        if (arg.empty()) { cout << "Learn which skill?\n"; return; }
        Skill* s = p.skills.find(arg);
        if (!s || s == p.skills.getRoot()) { cout << "There's no skill called '" << arg << "'.\n"; return; }
        if (s->learned) { cout << "You already know " << s->name << ".\n"; return; }
        if (!s->parent->learned) { cout << "You need to learn " << s->parent->name << " first.\n"; return; }
        if (p.skillPoints < 1) { cout << "You don't have any skill points. Level up first.\n"; return; }
        p.skillPoints--;
        s->learned = true;
        cout << "You learned " << s->name << "! " << s->desc << "\n";
        addLog("Learned " + s->name);
    }

    void showMap() {
        vector<int> parent;
        vector<int> dist = d.bfs(cur, parent);
        vector<int> order;
        for (int i = 0; i < (int)d.rooms.size(); i++)
            if (d.rooms[i]->visited) order.push_back(i);
        sort(order.begin(), order.end(), [&](int a, int b) { return dist[a] < dist[b]; });
        cout << "\nDungeon graph: " << d.rooms.size() << " rooms, " << d.edgeCount() << " doors.\n";
        cout << "Rooms you've found (steps away, by BFS):\n";
        for (int i : order) {
            cout << "  " << dist[i] << "  " << d.rooms[i]->name;
            if (i == cur) cout << "  <- you are here";
            else if (livingMonsters(d.rooms[i]) > 0) cout << "  (enemies)";
            cout << "\n";
        }
        int unknown = (int)d.rooms.size() - (int)order.size();
        if (unknown > 0) cout << "  ...and " << unknown << " room(s) you haven't found yet.\n";
    }

    void path(const string& arg) {
        if (arg.empty()) { cout << "Path to where? e.g. 'path armory'\n"; return; }
        int target = d.findRoom(arg);
        if (target == -1 || !d.rooms[target]->visited) {
            cout << "You don't know of a room called '" << arg << "'.\n";
            return;
        }
        if (target == cur) { cout << "You're already there.\n"; return; }
        vector<int> parent;
        d.bfs(cur, parent);
        // parent[] goes target -> start, so push onto a stack to flip it.
        Stack<int> st;
        for (int v = target; v != -1; v = parent[v]) st.push(v);
        int steps = st.size() - 1;
        cout << "Shortest path to the " << d.rooms[target]->name << " (" << steps << " step"
             << (steps == 1 ? "" : "s") << "):\n  ";
        int prev = st.pop();
        while (!st.empty()) {
            int next = st.pop();
            cout << d.directionBetween(prev, next) << " -> " << d.rooms[next]->name;
            if (!st.empty()) cout << ", ";
            prev = next;
        }
        cout << "\n";
    }

    void stats() {
        cout << "\nPRIMO, level " << p.level << "   XP " << p.xp << "/" << p.xpToNext() << "\n"
             << "HP " << p.hp << "/" << p.maxHp << "   MP " << p.mana << "/" << p.maxMana << "\n"
             << "Attack " << p.attackPower() << " (base " << p.atk << " + " << p.weapon << " " << p.weaponBonus << ")   Speed " << p.speed << "\n"
             << "Skill points: " << p.skillPoints << "   Turns taken: " << turns << "\n";
    }

    void showLog() {
        cout << "\nAdventure log:\n";
        for (auto* n = log.begin(); n; n = n->next) cout << "  " << n->data << "\n";
    }

    void showLoot() {
        if (p.loot.size() == 0) { cout << "You haven't found anything yet.\n"; return; }
        cout << "\nLoot ledger, most valuable first (BST reverse in-order):\n";
        p.loot.printHighToLow();
        cout << "Total: " << p.loot.total() << "g across " << p.loot.size()
             << " finds. (tree height " << p.loot.height() << ")\n";
    }

public:
    Game() {
        echo = !isatty(fileno(stdin));
        buildCatalog();
        buildDungeon();
        buildSkills();
    }

    void run() {
        cout << "=================================================\n"
                "         CRYPT OF KINGMAKER BRANDON\n"
                "=================================================\n"
                "You are PRIMO. You wake up on a cold stone floor.\n"
                "Somewhere above you, BRANDON THE KING, the cursed Lich\n"
                "King, laughs. His kingsguard SAMUEL and FRANCE, the\n"
                "Prince of Darkness, guard the way.\n"
                "The only way out is through Brandon's throne.\n"
                "New here? Type 'guide' to learn how to play, or 'help'\n"
                "for the list of commands.\n";
        look();
        addLog("PRIMO woke up in the Prison Cell");

        while (running) {
            Room* r = room();
            string line;
            string prompt = "\n[" + r->name + " | HP " + to_string(p.hp) + "/" + to_string(p.maxHp) +
                            " | MP " + to_string(p.mana) + "/" + to_string(p.maxMana) + "] > ";
            if (!readLine(prompt, line)) break;

            istringstream ss(line);
            string cmd;
            ss >> cmd;
            cmd = lower(cmd);
            string rest;
            getline(ss, rest);
            rest = trim(rest);
            if (cmd.empty()) continue;

            if (cmd == "help" || cmd == "h" || cmd == "?") help();
            else if (cmd == "guide" || cmd == "howto" || cmd == "tutorial") guide();
            else if (cmd == "look" || cmd == "l") look();
            else if (cmd == "go" || cmd == "move") go(rest);
            else if (isDirection(cmd)) go(cmd);
            else if (cmd == "back" || cmd == "retreat" || cmd == "run" || cmd == "flee") back();
            else if (cmd == "take" || cmd == "get") take(lower(rest));
            else if (cmd == "inv" || cmd == "i" || cmd == "inventory") inventory();
            else if (cmd == "use" || cmd == "drink" || cmd == "equip") {
                if (rest.empty()) cout << "Use what?\n"; else useItem(toKey(rest));
            }
            else if (cmd == "potion" || cmd == "ether") useItem(cmd);
            else if (cmd == "fight" || cmd == "attack") fight();
            else if (cmd == "skills" || cmd == "tree") showSkills();
            else if (cmd == "learn") learn(rest);
            else if (cmd == "loot") showLoot();
            else if (cmd == "map") showMap();
            else if (cmd == "path") path(rest);
            else if (cmd == "stats") stats();
            else if (cmd == "log") showLog();
            else if (cmd == "quit" || cmd == "exit") { cout << "Farewell, PRIMO.\n"; running = false; }
            else cout << "I don't know '" << cmd << "'. Type 'help'.\n";
        }
    }
};

int main(int argc, char* argv[]) {
    unsigned seed = (unsigned)time(nullptr);
    for (int i = 1; i + 1 < argc; i++)
        if (string(argv[i]) == "--seed") seed = (unsigned)atoi(argv[i + 1]);
    seedRandom(seed);

    Game game;
    game.run();
    return 0;
}
