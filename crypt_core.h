// ====================================================================
//  crypt_core.h - shared by BOTH versions of the game:
//    main.cpp  (text version, runs in any terminal)
//    gui.cpp   (8-bit window version, uses raylib)
//  Holds the hand-written data structures and the game data
//  (items, monsters, rooms, the dungeon graph).
// ====================================================================
#pragma once
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
using namespace std;

// --------------------------------------------------------------------
//  Small string / random helpers
// --------------------------------------------------------------------
inline string lower(string s) {
    for (char& c : s) c = (char)tolower((unsigned char)c);
    return s;
}

inline string trim(const string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

// "Rusty Sword" -> "rusty-sword"  (how item names are stored as keys)
inline string toKey(const string& s) {
    string out;
    for (char c : lower(trim(s))) {
        if (c == ' ' || c == '_') c = '-';
        out += c;
    }
    return out;
}

// "Power Strike" / "power-strike" / "powerstrike" -> "powerstrike"
inline string squash(const string& s) {
    string out;
    for (char c : lower(s))
        if (isalnum((unsigned char)c)) out += c;
    return out;
}

// Our own tiny random number generator (xorshift32). The built-in rand()
// works differently on Windows, Mac and Linux; this one gives the exact
// same dice rolls for the same --seed on every computer.
inline unsigned& rngState() { static unsigned s = 2463534242u; return s; }
inline void seedRandom(unsigned seed) { rngState() = seed ? seed : 2463534242u; }
inline unsigned nextRandom() {
    unsigned& x = rngState();
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return x;
}
inline int roll(int lo, int hi) { return lo + (int)(nextRandom() % (unsigned)(hi - lo + 1)); }

// ====================================================================
//  1. LINKED LIST  (singly linked, with a tail pointer for O(1) append)
// ====================================================================
template <typename T>
class LinkedList {
public:
    struct Node {
        T data;
        Node* next;
        Node(const T& d) : data(d), next(nullptr) {}
    };

    LinkedList() : head(nullptr), tail(nullptr), count(0) {}
    ~LinkedList() { clear(); }
    LinkedList(const LinkedList&) = delete;
    LinkedList& operator=(const LinkedList&) = delete;

    void pushBack(const T& v) {                      // O(1)
        Node* n = new Node(v);
        if (!head) head = tail = n;
        else { tail->next = n; tail = n; }
        count++;
    }

    // Removes the first element where match(element) is true.  O(n)
    template <typename Pred>
    bool removeFirst(Pred match) {
        Node* prev = nullptr;
        Node* cur = head;
        while (cur) {
            if (match(cur->data)) {
                if (prev) prev->next = cur->next;
                else head = cur->next;
                if (cur == tail) tail = prev;
                delete cur;
                count--;
                return true;
            }
            prev = cur;
            cur = cur->next;
        }
        return false;
    }

    // Returns a pointer to the first matching element, or nullptr.  O(n)
    template <typename Pred>
    T* find(Pred match) const {
        for (Node* c = head; c; c = c->next)
            if (match(c->data)) return &c->data;
        return nullptr;
    }

    void clear() {
        while (head) {
            Node* n = head->next;
            delete head;
            head = n;
        }
        tail = nullptr;
        count = 0;
    }

    Node* begin() const { return head; }   // walk with: for (auto* n = list.begin(); n; n = n->next)
    int size() const { return count; }
    bool empty() const { return count == 0; }

private:
    Node* head;
    Node* tail;
    int count;
};

// ====================================================================
//  2. STACK  (linked; push/pop at the top are O(1))
// ====================================================================
template <typename T>
class Stack {
    struct Node {
        T data;
        Node* next;
    };
    Node* topNode = nullptr;
    int count = 0;

public:
    Stack() = default;
    ~Stack() { clear(); }
    Stack(const Stack&) = delete;
    Stack& operator=(const Stack&) = delete;

    void push(const T& v) {
        topNode = new Node{v, topNode};
        count++;
    }
    T pop() {
        if (!topNode) throw runtime_error("pop on empty stack");
        Node* n = topNode;
        T v = n->data;
        topNode = n->next;
        delete n;
        count--;
        return v;
    }
    const T& top() const {
        if (!topNode) throw runtime_error("top on empty stack");
        return topNode->data;
    }
    bool empty() const { return topNode == nullptr; }
    int size() const { return count; }
    void clear() { while (!empty()) pop(); }
    vector<T> toVector() const {                     // top first, for display
        vector<T> out;
        for (Node* n = topNode; n; n = n->next) out.push_back(n->data);
        return out;
    }
};

// ====================================================================
//  3. QUEUE  (circular array that doubles when full; O(1) amortized)
// ====================================================================
template <typename T>
class Queue {
    T* data;
    int cap, frontIdx, count;

    void grow() {
        T* bigger = new T[cap * 2];
        for (int i = 0; i < count; i++) bigger[i] = data[(frontIdx + i) % cap];
        delete[] data;
        data = bigger;
        cap *= 2;
        frontIdx = 0;
    }

public:
    Queue(int startCap = 8) : data(new T[startCap]), cap(startCap), frontIdx(0), count(0) {}
    ~Queue() { delete[] data; }
    Queue(const Queue&) = delete;
    Queue& operator=(const Queue&) = delete;

    void enqueue(const T& v) {
        if (count == cap) grow();
        data[(frontIdx + count) % cap] = v;
        count++;
    }
    T dequeue() {
        if (count == 0) throw runtime_error("dequeue on empty queue");
        T v = data[frontIdx];
        frontIdx = (frontIdx + 1) % cap;
        count--;
        return v;
    }
    const T& at(int i) const { return data[(frontIdx + i) % cap]; }  // peek i-th in line
    bool empty() const { return count == 0; }
    int size() const { return count; }
};

// ====================================================================
//  3b. MAX-HEAP / PRIORITY QUEUE  (array-based binary heap)
//      Stored in a plain array: the parent of index i is (i-1)/2 and its
//      children are 2i+1 and 2i+2. The biggest item is always at index 0.
//      push and pop are O(log n); top is O(1). T must define operator<.
// ====================================================================
template <typename T>
class MaxHeap {
    T* data;
    int cap, count;

    void grow() {
        T* bigger = new T[cap * 2];
        for (int i = 0; i < count; i++) bigger[i] = data[i];
        delete[] data;
        data = bigger;
        cap *= 2;
    }
    // A new item starts at the bottom and swaps upward while it beats its parent.
    void siftUp(int i) {
        while (i > 0) {
            int parent = (i - 1) / 2;
            if (!(data[parent] < data[i])) break;
            swap(data[parent], data[i]);
            i = parent;
        }
    }
    // After a pop, the item moved to the top swaps downward with its bigger child.
    void siftDown(int i) {
        while (true) {
            int left = 2 * i + 1, right = left + 1, biggest = i;
            if (left < count && data[biggest] < data[left]) biggest = left;
            if (right < count && data[biggest] < data[right]) biggest = right;
            if (biggest == i) break;
            swap(data[i], data[biggest]);
            i = biggest;
        }
    }

public:
    MaxHeap(int startCap = 8) : data(new T[startCap]), cap(startCap), count(0) {}
    ~MaxHeap() { delete[] data; }
    MaxHeap(const MaxHeap&) = delete;
    MaxHeap& operator=(const MaxHeap&) = delete;

    void push(const T& v) {                          // O(log n)
        if (count == cap) grow();
        data[count] = v;
        siftUp(count);
        count++;
    }
    T pop() {                                        // O(log n)
        if (count == 0) throw runtime_error("pop on empty heap");
        T top = data[0];
        count--;
        if (count > 0) {
            data[0] = data[count];
            siftDown(0);
        }
        return top;
    }
    const T& top() const {
        if (count == 0) throw runtime_error("top on empty heap");
        return data[0];
    }
    bool empty() const { return count == 0; }
    int size() const { return count; }

    // Everything in priority order, without changing this heap
    // (copies the items into a temporary heap and pops it). O(n log n)
    vector<T> inOrder() const {
        MaxHeap<T> tmp(cap);
        for (int i = 0; i < count; i++) tmp.push(data[i]);
        vector<T> out;
        while (!tmp.empty()) out.push_back(tmp.pop());
        return out;
    }
};

// ====================================================================
//  4. HASH TABLE  (string keys, separate chaining, djb2 hash)
// ====================================================================
template <typename V>
class HashTable {
    struct Entry {
        string key;
        V value;
        Entry* next;
    };
    Entry** buckets;
    int bucketCount;
    int count;

    static unsigned long hashStr(const string& s) {   // djb2
        unsigned long h = 5381;
        for (char c : s) h = h * 33 + (unsigned char)c;
        return h;
    }
    int indexFor(const string& k) const { return (int)(hashStr(k) % bucketCount); }

    void rehash() {                                    // grow to 2n+1 buckets
        int oldCount = bucketCount;
        Entry** old = buckets;
        bucketCount = oldCount * 2 + 1;
        buckets = new Entry*[bucketCount]();
        for (int i = 0; i < oldCount; i++) {
            Entry* e = old[i];
            while (e) {
                Entry* nx = e->next;
                int idx = indexFor(e->key);
                e->next = buckets[idx];
                buckets[idx] = e;
                e = nx;
            }
        }
        delete[] old;
    }

public:
    HashTable(int n = 11) : buckets(new Entry*[n]()), bucketCount(n), count(0) {}
    ~HashTable() {
        for (int i = 0; i < bucketCount; i++) {
            Entry* e = buckets[i];
            while (e) {
                Entry* nx = e->next;
                delete e;
                e = nx;
            }
        }
        delete[] buckets;
    }
    HashTable(const HashTable&) = delete;
    HashTable& operator=(const HashTable&) = delete;

    void put(const string& k, const V& v) {            // average O(1)
        int i = indexFor(k);
        for (Entry* e = buckets[i]; e; e = e->next)
            if (e->key == k) { e->value = v; return; }
        buckets[i] = new Entry{k, v, buckets[i]};
        count++;
        if (count * 4 > bucketCount * 3) rehash();     // load factor > 0.75
    }
    V* get(const string& k) const {                    // average O(1)
        for (Entry* e = buckets[indexFor(k)]; e; e = e->next)
            if (e->key == k) return &e->value;
        return nullptr;
    }
    bool contains(const string& k) const { return get(k) != nullptr; }
    bool remove(const string& k) {
        int i = indexFor(k);
        Entry* prev = nullptr;
        for (Entry* e = buckets[i]; e; prev = e, e = e->next) {
            if (e->key == k) {
                if (prev) prev->next = e->next;
                else buckets[i] = e->next;
                delete e;
                count--;
                return true;
            }
        }
        return false;
    }
    vector<string> keys() const {                      // sorted, for printing
        vector<string> out;
        for (int i = 0; i < bucketCount; i++)
            for (Entry* e = buckets[i]; e; e = e->next) out.push_back(e->key);
        sort(out.begin(), out.end());
        return out;
    }
    int size() const { return count; }
    int buckets_() const { return bucketCount; }
};

// ====================================================================
//  5. SKILL TREE  (general tree: each node has firstChild + nextSibling)
// ====================================================================
struct Skill {
    string name, desc;
    int damage, manaCost;
    bool hitsAll;
    bool learned;
    Skill* parent;
    Skill* firstChild;
    Skill* nextSibling;
};

class SkillTree {
    Skill* root;

    Skill* findRec(Skill* n, const string& key) const {          // preorder search
        if (!n) return nullptr;
        if (squash(n->name) == key) return n;
        if (Skill* f = findRec(n->firstChild, key)) return f;
        return findRec(n->nextSibling, key);
    }
    void freeRec(Skill* n) {
        if (!n) return;
        freeRec(n->firstChild);
        freeRec(n->nextSibling);
        delete n;
    }
    static string label(const Skill* s) {
        string tag;
        if (s->learned) tag = "[LEARNED]";
        else if (s->parent && s->parent->learned) tag = "[can learn]";
        else tag = "[locked]";
        string info = s->manaCost > 0
            ? "  " + to_string(s->damage) + " dmg, " + to_string(s->manaCost) + " MP" +
              (s->hitsAll ? ", hits ALL enemies" : "")
            : "";
        return s->name + " " + tag + info;
    }
    void printChildren(const Skill* n, const string& prefix) const {
        for (Skill* c = n->firstChild; c; c = c->nextSibling) {
            bool last = (c->nextSibling == nullptr);
            cout << prefix << (last ? "`-- " : "|-- ") << label(c) << "\n";
            printChildren(c, prefix + (last ? "    " : "|   "));
        }
    }
    void collectLearned(Skill* n, vector<Skill*>& out) const {
        if (!n) return;
        if (n->learned && n != root) out.push_back(n);
        collectLearned(n->firstChild, out);
        collectLearned(n->nextSibling, out);
    }

public:
    SkillTree() {
        root = new Skill{"Adventurer", "Where every hero starts.", 0, 0, false, true,
                         nullptr, nullptr, nullptr};
    }
    ~SkillTree() { freeRec(root); }
    SkillTree(const SkillTree&) = delete;
    SkillTree& operator=(const SkillTree&) = delete;

    // Adds a skill as the LAST child of parentName.
    Skill* add(const string& parentName, const string& name, const string& desc,
               int dmg, int mana, bool hitsAll = false) {
        Skill* p = find(parentName);
        if (!p) throw runtime_error("no parent skill " + parentName);
        Skill* s = new Skill{name, desc, dmg, mana, hitsAll, false, p, nullptr, nullptr};
        if (!p->firstChild) p->firstChild = s;
        else {
            Skill* c = p->firstChild;
            while (c->nextSibling) c = c->nextSibling;
            c->nextSibling = s;
        }
        return s;
    }
    Skill* find(const string& name) const { return findRec(root, squash(name)); }
    Skill* getRoot() const { return root; }
    vector<Skill*> learnedSkills() const {
        vector<Skill*> out;
        collectLearned(root, out);
        return out;
    }
    void print() const {
        cout << label(root) << "\n";
        printChildren(root, "");
    }
};

// ====================================================================
//  6. LOOT BST  (keyed by gold value; duplicates go right)
// ====================================================================
class LootBST {
    struct Node {
        string name;
        int value;
        Node* left;
        Node* right;
    };
    Node* root = nullptr;
    int count = 0;

    Node* insertRec(Node* n, const string& name, int value) {
        if (!n) { count++; return new Node{name, value, nullptr, nullptr}; }
        if (value < n->value) n->left = insertRec(n->left, name, value);
        else n->right = insertRec(n->right, name, value);
        return n;
    }
    // Reverse in-order (right, node, left) = highest value first.
    void printDesc(Node* n, int& rank) const {
        if (!n) return;
        printDesc(n->right, rank);
        cout << "  " << (rank < 10 ? " " : "") << rank << ". " << n->name
             << string(n->name.size() < 16 ? 16 - n->name.size() : 1, ' ')
             << n->value << "g\n";
        rank++;
        printDesc(n->left, rank);
    }
    void collectDesc(Node* n, vector<pair<string, int>>& out) const {
        if (!n) return;
        collectDesc(n->right, out);
        out.push_back({n->name, n->value});
        collectDesc(n->left, out);
    }
    int totalRec(Node* n) const { return n ? n->value + totalRec(n->left) + totalRec(n->right) : 0; }
    int heightRec(Node* n) const { return n ? 1 + max(heightRec(n->left), heightRec(n->right)) : 0; }
    void freeRec(Node* n) {
        if (!n) return;
        freeRec(n->left);
        freeRec(n->right);
        delete n;
    }

public:
    LootBST() = default;
    ~LootBST() { freeRec(root); }
    LootBST(const LootBST&) = delete;
    LootBST& operator=(const LootBST&) = delete;

    void insert(const string& name, int value) { root = insertRec(root, name, value); }
    // Reverse in-order walk into a vector (highest value first), for the GUI.
    vector<pair<string, int>> highToLow() const {
        vector<pair<string, int>> out;
        collectDesc(root, out);
        return out;
    }
    void printHighToLow() const { int rank = 1; printDesc(root, rank); }
    int total() const { return totalRec(root); }
    int height() const { return heightRec(root); }
    int size() const { return count; }
    string best() const {                       // rightmost node = max value
        if (!root) return "nothing";
        Node* n = root;
        while (n->right) n = n->right;
        return n->name + " (" + to_string(n->value) + "g)";
    }
};

// ====================================================================
//  Game objects
// ====================================================================
struct Item {
    string name;
    string kind;   // heal, mana, weapon, key, treasure
    int value;     // gold value (BST key)
    int power;     // heal amount, mana amount, or weapon bonus
    string desc;
};

struct Monster {
    string kind;   // "goblin", "skeleton", ... (picks the art)
    string name;
    int hp, maxHp, atk, speed, xp;
    string drop;
    bool boss;
    bool named;    // a proper name ("Samuel the Kingsguard"), so no "the" in front
    int x = 0, y = 0;   // tile position (used by the 8-bit version)
};

// "the Goblin" vs "Brandon the King": proper names don't get "the".
inline string theName(const Monster& m, bool capital) {
    if (m.named) return m.name;
    return (capital ? "The " : "the ") + m.name;
}

inline Monster makeMonster(const string& type) {
    //                  kind        name                    HP   max  ATK SPD  XP  drop            boss   named
    if (type == "goblin")   return {type, "Goblin",                18,  18, 4,  7, 10, "goblin-tooth", false, false};
    if (type == "skeleton") return {type, "Skeleton",              24,  24, 5,  4, 14, "bone-charm",   false, false};
    if (type == "mimic")    return {type, "Mimic",                 32,  32, 7,  3, 25, "gold-coins",   false, false};
    if (type == "samuel")   return {type, "Samuel the Kingsguard", 40,  40, 7,  2, 28, "potion",       false, true};
    if (type == "france")   return {type, "France the Prince of Darkness", 30, 30, 6, 6, 26, "shadow-gem", false, true};
    if (type == "brandon")  return {type, "Brandon the King",     120, 120, 10, 4,  0, "crown",        true,  true};
    throw runtime_error("unknown monster " + type);
}

struct Edge {
    string dir;   // "north", "down", ...
    int to;       // index of the room on the other side
};

struct Room {
    string id, name, desc;
    LinkedList<Edge> exits;        // adjacency list for the graph
    LinkedList<string> items;      // item keys lying on the floor
    LinkedList<Monster> monsters;  // who's in here
    bool locked = false;
    bool visited = false;
    bool shrine = false;
    bool shrineUsed = false;
};

// ====================================================================
//  7. DUNGEON  (the graph)
// ====================================================================
class Dungeon {
public:
    vector<Room*> rooms;          // vertex storage (index = vertex id)
    HashTable<int> idIndex;       // "throne" -> 9

    ~Dungeon() { for (Room* r : rooms) delete r; }

    int addRoom(const string& id, const string& name, const string& desc) {
        Room* r = new Room;
        r->id = id;
        r->name = name;
        r->desc = desc;
        rooms.push_back(r);
        int idx = (int)rooms.size() - 1;
        idIndex.put(id, idx);
        return idx;
    }

    // Undirected edge, stored as two directed entries with opposite labels.
    void connect(int a, const string& dirAB, int b, const string& dirBA) {
        rooms[a]->exits.pushBack({dirAB, b});
        rooms[b]->exits.pushBack({dirBA, a});
    }

    int edgeCount() const {
        int total = 0;
        for (Room* r : rooms) total += r->exits.size();
        return total / 2;
    }

    // Breadth-first search from start. Returns dist[] (-1 = unreachable)
    // and fills parent[] so a shortest path can be rebuilt.
    vector<int> bfs(int start, vector<int>& parent) const {
        int n = (int)rooms.size();
        vector<int> dist(n, -1);
        parent.assign(n, -1);
        Queue<int> frontier;
        dist[start] = 0;
        frontier.enqueue(start);
        while (!frontier.empty()) {
            int u = frontier.dequeue();
            for (auto* e = rooms[u]->exits.begin(); e; e = e->next) {
                int v = e->data.to;
                if (dist[v] == -1) {
                    dist[v] = dist[u] + 1;
                    parent[v] = u;
                    frontier.enqueue(v);
                }
            }
        }
        return dist;
    }

    // Find a room by id ("throne") or by name ("Throne Room" / "throneroom").
    int findRoom(const string& query) const {
        if (int* idx = idIndex.get(lower(trim(query)))) return *idx;
        string q = squash(query);
        for (int i = 0; i < (int)rooms.size(); i++)
            if (squash(rooms[i]->name) == q || squash(rooms[i]->id) == q) return i;
        return -1;
    }

    string directionBetween(int from, int to) const {
        for (auto* e = rooms[from]->exits.begin(); e; e = e->next)
            if (e->data.to == to) return e->data.dir;
        return "?";
    }
};

