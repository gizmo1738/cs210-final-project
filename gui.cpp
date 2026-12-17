// ====================================================================
//  CS 210 Final Project - "Crypt of Kingmaker Brandon" : 8-BIT EDITION
//  A windowed, pixel-art version of the same game, starring PRIMO.
//
//  It uses the SAME hand-written data structures as the text version
//  (crypt_core.h): the dungeon graph + BFS, the trail stack, the
//  max-heap turn order, the inventory hash table, the skill tree,
//  the loot BST and linked lists. raylib only draws the pictures,
//  plays the sounds and reads the keyboard.
//
//  Build (Mac, after: brew install raylib)
//    clang++ -std=c++17 gui.cpp -o crypt8 $(pkg-config --cflags --libs raylib)
//  Build (Windows, MSYS2 UCRT64, after: pacman -S mingw-w64-ucrt-x86_64-raylib)
//    g++ -std=c++17 gui.cpp -o crypt8.exe -lraylib -lopengl32 -lgdi32 -lwinmm
//  Or just double-click the included crypt8.exe on Windows.
//
//  Controls: arrows/WASD move, Z/Enter confirm, X/Esc back, C menu,
//            B retreat, H guide, M music on/off. Battle hotkeys F S I R, 1-9.
// ====================================================================
#include "raylib.h"
#include "crypt_core.h"
#include <cmath>
#include <ctime>
#include <functional>
#include <memory>
#include <string>
#include <vector>
using namespace std;

// --------------------------------------------------------------------
//  Screen + small drawing helpers
// --------------------------------------------------------------------
const int W = 320, H = 240, T = 16, COLS = 20, ROWS = 13;
static Color hx(unsigned v, unsigned char a = 255) { return Color{(unsigned char)(v >> 16), (unsigned char)(v >> 8), (unsigned char)v, a}; }
static const Color WHITE_ = {255, 255, 255, 255}, YEL = {255, 225, 77, 255}, GOLDC = {224, 179, 63, 255},
                   DIM = {143, 138, 126, 255}, EMBER = {234, 109, 55, 255}, REDC = {255, 59, 59, 255}, GREY = {85, 85, 85, 255};
static float clockT = 0, shakeT = 0;

static void txt(const string& s, int x, int y, Color c = WHITE_, int size = 10, int align = 0) {
    int w = MeasureText(s.c_str(), size);
    if (align == 1) x -= w / 2; else if (align == 2) x -= w;
    DrawText(s.c_str(), x, y, size, c);
}
static vector<string> wrap(const string& text, int maxW, int size = 10) {
    vector<string> out;
    size_t start = 0;
    while (true) {
        size_t nl = text.find('\n', start);
        string para = text.substr(start, nl == string::npos ? string::npos : nl - start);
        string line, word;
        for (size_t i = 0; i <= para.size(); i++) {
            if (i == para.size() || para[i] == ' ') {
                string cand = line.empty() ? word : line + " " + word;
                if (!line.empty() && MeasureText(cand.c_str(), size) > maxW) { out.push_back(line); line = word; }
                else line = cand;
                word.clear();
            } else word += para[i];
        }
        out.push_back(line);
        if (nl == string::npos) break;
        start = nl + 1;
    }
    return out;
}
static void box(int x, int y, int w, int h) { DrawRectangle(x, y, w, h, WHITE_); DrawRectangle(x + 2, y + 2, w - 4, h - 4, BLACK); }
static void bar(int x, int y, int w, int h, int v, int mx, Color c, Color back) {
    DrawRectangle(x, y, w, h, back);
    if (mx > 0) DrawRectangle(x, y, (int)lround(w * max(0.0, min(1.0, (double)v / mx))), h, c);
}
static void heart(int x, int y, Color c = REDC) {
    const int r[6][4] = {{1,0,2,1},{5,0,2,1},{0,1,8,3},{1,4,6,1},{2,5,4,1},{3,6,2,1}};
    for (auto& q : r) DrawRectangle(x + q[0], y + q[1], q[2], q[3], c);
}
static string upperName(const string& key) { string s; for (char c : key) s += (c == '-') ? ' ' : (char)toupper((unsigned char)c); return s; }
static string shortName(const Monster& m) {
    if (m.kind == "samuel") return "SAMUEL";
    if (m.kind == "brandon") return "BRANDON";
    if (m.kind == "france") return "FRANCE";
    return upperName(m.name);
}
static string fullName(const Monster& m) { return upperName(m.name); }
static string theUpper(const Monster& m) { return m.named ? fullName(m) : "the " + fullName(m); }

// --------------------------------------------------------------------
//  Pixel art. Every picture is drawn from rectangles (and a few
//  circles for round bellies) into an Image, then uploaded once.
// --------------------------------------------------------------------
struct Art {
    Image img;
    Art(int w, int h) { img = GenImageColor(w, h, BLANK); }
    void R(unsigned c, int x, int y, int w = 1, int h = 1) { ImageDrawRectangle(&img, x, y, w, h, hx(c)); }
    void C(unsigned c, int x, int y, int r) { ImageDrawCircle(&img, x, y, r, hx(c)); }
    Texture2D done() { Texture2D t = LoadTextureFromImage(img); UnloadImage(img); return t; }
};
static Texture2D fromRows(const vector<string>& rows) {
    Art a((int)rows[0].size(), (int)rows.size());
    for (size_t y = 0; y < rows.size(); y++)
        for (size_t x = 0; x < rows[y].size(); x++) {
            unsigned c = 0;
            switch (rows[y][x]) {
                case 'k': c = 0x1a1020; break; case 'h': c = 0x5a3420; break; case 's': c = 0xa86a42; break;
                case 'c': c = 0xc23b2e; break; case 'g': c = 0x24140c; break; case 't': c = 0x3f6fb5; break; case 'b': c = 0x6b4426; break;
                default: continue;
            }
            a.R(c, (int)x, (int)y);
        }
    return a.done();
}
static vector<string> join(initializer_list<vector<string>> parts) { vector<string> o; for (auto& p : parts) o.insert(o.end(), p.begin(), p.end()); return o; }

static Texture2D HERO[3][2];               // [0]=south [1]=north [2]=east (west = flipped east)
static HashTable<Texture2D>* MONART;       // monster kind  -> texture   (yes, our own hash table)
static HashTable<Texture2D>* ITEMART;      // item key      -> texture
static HashTable<Texture2D>* TILES;        // tile name     -> texture

static void makeArt() {
    vector<string> HF = {"......kkkk......","....kkhhhhkk....","...khhhhhhhhk...","...khhhhhhhhk...","..khsssssssshk..","..ksssessesssk..","..kssssggssssk..","...ksssggsssk..."};
    vector<string> HB = {"......kkkk......","....kkhhhhkk....","...khhhhhhhhk...","...khhhhhhhhk...","..khhhhhhhhhhk..","..khhhhhhhhhhk..","..khhhhhhhhhhk..","...khhhhhhhhk..."};
    vector<string> BF = {"..kcttttttttck..",".kccttttttttcck.",".kcsttttttttsck.",".kccbbbbbbbbcck.","..kcttttttttck.."};
    vector<string> BB = {"..kcccccccccck..",".kcccccccccccck.",".kcccccccccccck.",".kcccccccccccck.","..kcccccccccck.."};
    vector<string> LA = {"...kttk..kttk...","...kbbk..kbbk...","...kkkk..kkkk..."}, LB = {"....kttkkttk....","....kbbkkbbk....","....kkkkkkkk...."};
    vector<string> SD = {"......kkkk......","....kkhhhhkk....","...khhhhhhhhk...","...khhhhhhhhhk..","...khhhsssssk...","...khhssssesk...","...khsssssgsk...","....ksssshgk....",
                         "...kccttttk.....","..kccctttttk....","..kcccttttsk....","..kcccbbbbbk....","..kccctttttk...."};
    vector<string> SA = {"....kttkttk.....","....kbbkbbk.....","....kkkkkkk....."}, SB = {"....kttttk......",".....kbbk.......",".....kkkk......."};
    HERO[0][0] = fromRows(join({HF, BF, LA})); HERO[0][1] = fromRows(join({HF, BF, LB}));
    HERO[1][0] = fromRows(join({HB, BB, LA})); HERO[1][1] = fromRows(join({HB, BB, LB}));
    HERO[2][0] = fromRows(join({SD, SA}));     HERO[2][1] = fromRows(join({SD, SB}));

    const unsigned K = 0x1a1020;
    MONART = new HashTable<Texture2D>(); ITEMART = new HashTable<Texture2D>(); TILES = new HashTable<Texture2D>();
    { Art a(32, 32); unsigned g = 0x6fae4a, G = 0x4e8a32;                                   // GOBLIN
      a.R(K,2,7,8,4); a.R(g,3,8,6,2); a.R(K,22,7,8,4); a.R(g,23,8,6,2); a.R(0xc98a7a,4,9,3,1); a.R(0xc98a7a,25,9,3,1);
      a.R(K,8,4,16,14); a.R(g,9,5,14,12); a.R(G,9,14,14,3); a.R(K,10,7,4,1); a.R(K,18,7,4,1);
      a.R(0xffe14d,11,9,3,2); a.R(0xffe14d,18,9,3,2); a.R(K,12,10); a.R(K,19,10); a.R(G,15,11,2,2);
      a.R(K,12,14,8,2); a.R(0xffffff,13,14); a.R(0xffffff,18,14);
      a.R(K,10,18,12,10); a.R(0x7a4e2a,11,19,10,8); a.R(0x4e3119,11,23,10,1); a.R(0xe0b33f,15,23,2,1);
      a.R(K,7,19,3,7); a.R(g,8,20,1,5); a.R(K,22,19,3,7); a.R(g,23,20,1,5);
      a.R(0xc9ccd2,26,13,1,9); a.R(0x4e3119,24,21,4,1); a.R(K,11,28,4,4); a.R(g,12,28,2,3); a.R(K,17,28,4,4); a.R(g,18,28,2,3);
      MONART->put("goblin", a.done()); }
    { Art a(32, 32); unsigned b = 0xefe8d6, B = 0xb8b09a;                                   // SKELETON
      a.R(K,9,2,14,13); a.R(b,10,3,12,11); a.R(K,11,13,10,5); a.R(b,12,14,8,3);
      a.R(K,12,6,3,4); a.R(K,17,6,3,4); a.R(0x7fd0ff,13,7); a.R(0x7fd0ff,18,7); a.R(K,15,11,2,2);
      a.R(K,13,15,1,2); a.R(K,15,15,1,2); a.R(K,17,15,1,2); a.R(B,10,12,12,1);
      a.R(b,15,18,2,10); a.R(b,11,19,10,1); a.R(b,11,21,10,1); a.R(b,12,23,8,1); a.R(b,12,27,8,2);
      a.R(b,9,19,1,7); a.R(b,8,25,2,1); a.R(b,22,19,1,5); a.R(b,23,23,2,1);
      a.R(0xb9c2cc,25,5,2,18); a.R(0x8a6a3a,23,21,6,1); a.R(b,13,29,1,3); a.R(b,18,29,1,3); a.R(b,12,31,2,1); a.R(b,18,31,2,1);
      MONART->put("skeleton", a.done()); }
    { Art a(32, 32); unsigned wd = 0x8a5a2b, gd = 0xe0b33f;                                 // MIMIC
      a.R(0x3b0b12,5,11,22,8); a.R(0xd6455a,12,15,8,3);
      for (int x : {6,10,14,18,22}) a.R(0xfff8e6,x,11,2,2);
      for (int x : {8,12,16,20}) a.R(0xfff8e6,x,16,2,2);
      a.R(K,4,3,24,9); a.R(wd,5,4,22,6); a.R(gd,5,9,22,2); a.R(0xffd84a,14,5,4,3); a.R(K,15,5,2,3);
      a.R(K,4,18,24,13); a.R(wd,5,19,22,11); a.R(0x5c3a1a,5,24,22,1); a.R(gd,5,19,22,2); a.R(gd,5,19,2,11); a.R(gd,25,19,2,11);
      a.R(gd,14,22,4,4); a.R(K,15,23,2,2);
      MONART->put("mimic", a.done()); }
    { Art a(32, 32);                                                                        // SAMUEL THE KINGSGUARD (chubby)
      unsigned st = 0x9aa3ad, sk = 0xf2c29a, tb = 0x3f6fb5;
      a.R(0x6b4a2e,28,3,2,28); a.R(0xc9ccd2,27,0,4,4); a.R(0xffffff,28,0,1,2);              // spear
      a.R(0xc23b2e,14,0,4,3);                                                               // plume
      a.R(K,9,2,14,7); a.R(st,10,3,12,5); a.R(0xc9ccd2,11,3,4,1);                            // helmet
      a.C(K,16,12,7); a.C(sk,16,12,6); a.R(st,10,7,12,2);                                    // round face under the helmet rim
      a.R(0xf0a0a0,10,13,2,2); a.R(0xf0a0a0,20,13,2,2);                                      // rosy cheeks
      a.R(K,13,10,1,2); a.R(K,18,10,1,2); a.R(K,15,14,2,1);
      a.C(K,16,23,9); a.C(tb,16,23,8);                                                       // big round belly in a blue tabard
      a.R(0xe0b33f,14,18,4,5); a.R(0xc23b2e,15,19,2,3);                                      // crest
      a.R(0x6b4a2e,8,26,17,2); a.R(0xe0b33f,15,26,2,2);                                      // belt
      a.R(K,0,16,9,12); a.R(0x8f98a3,1,17,7,10); a.R(0xc23b2e,3,19,3,6); a.R(0xc23b2e,2,21,5,2); // shield
      a.R(sk,25,19,3,3);                                                                     // hand on the spear
      a.R(K,10,30,5,2); a.R(0x4e3119,11,30,3,1); a.R(K,17,30,5,2); a.R(0x4e3119,18,30,3,1);
      MONART->put("samuel", a.done()); }
    { Art a(32, 32);                                                                        // BRANDON THE KING (short, chubby, bearded)
      unsigned cape = 0x5b3f93, robe = 0xa8282f, sk = 0xcfe3c2, beard = 0x4a2f1c, beardD = 0x2a1a10;
      a.R(K,4,19,24,13); a.R(cape,5,20,22,11);                                                // cape behind
      a.R(0x6b4a2e,27,14,2,18); a.C(0x7df2a6,28,12,3); a.R(0xe6fff0,27,11);                  // scepter
      a.C(K,16,26,8); a.C(robe,16,26,7);                                                     // big royal belly
      a.R(robe,4,21,5,6); a.R(robe,23,21,5,6); a.R(sk,4,27,3,2); a.R(sk,25,27,3,2);           // sleeves + hands
      a.R(0xe0b33f,16,24); a.R(0xe0b33f,16,27); a.R(0xe0b33f,16,30); a.R(0xe0b33f,9,28,14,1);  // buttons + belt
      a.C(K,16,13,7); a.C(sk,16,13,6);                                                       // round face
      a.R(K,11,17,10,6); a.R(beard,12,17,8,5); a.R(beard,13,22,6,1); a.R(beard,14,23,4,1);   // big bushy beard
      a.R(K,10,15,2,4); a.R(beard,10,16,1,2); a.R(K,20,15,2,4); a.R(beard,21,16,1,2);         // sideburns
      a.R(beardD,12,16,8,1); a.R(0xd67a7a,15,18,2,1); a.R(beardD,13,20,1,2); a.R(beardD,18,19,1,2);  // mustache, mouth, beard texture
      a.R(0x7df2a6,13,11,2,2); a.R(0x7df2a6,17,11,2,2); a.R(K,13,10,2,1); a.R(K,17,10,2,1);   // cursed green eyes + brows
      a.R(0xf0a0a0,12,14,1,1); a.R(0xf0a0a0,19,14,1,1);                                     // rosy cheeks
      a.R(0xe0b33f,11,3,10,4); a.R(0xe0b33f,11,2); a.R(0xe0b33f,15,1,2,2); a.R(0xe0b33f,20,2); // crown
      a.R(0xd6455a,13,4); a.R(0xd6455a,16,4); a.R(0xd6455a,18,4);
      a.R(K,12,31,3,1); a.R(K,17,31,3,1);
      MONART->put("brandon", a.done()); }
    { Art a(32, 32);                                                                        // FRANCE, THE PRINCE OF DARKNESS
      unsigned cape = 0x2a1838, lining = 0x8a1020, tunic = 0x1e1e2a, skin = 0xd9cfe8;
      a.R(K,4,12,24,20); a.R(cape,5,13,22,18); a.R(cape,2,14,3,3); a.R(cape,27,14,3,3); a.R(cape,1,17,2,2); a.R(cape,29,17,2,2);  // bat-wing cape
      a.R(lining,9,16,14,14);
      a.R(K,10,16,12,14); a.R(tunic,11,17,10,12); a.R(0xc9ccd2,15,19); a.R(0xc9ccd2,15,22); a.R(0xc9ccd2,15,25);
      a.R(0x5b3f93,7,10,5,7); a.R(0x5b3f93,20,10,5,7);                                     // high collar
      a.R(K,10,3,12,11); a.R(skin,11,4,10,9);                                               // pale face
      a.R(K,10,1,12,4); a.R(K,11,0); a.R(K,14,0,2,1); a.R(K,19,0); a.R(K,10,5,1,3); a.R(K,21,5,1,3);  // spiky black hair
      a.R(0xc9ccd2,11,4,10,1); a.R(0xd6455a,15,4,2,1);                                     // silver circlet + gem
      a.R(0xff2b3b,13,7,2,1); a.R(0xff2b3b,17,7,2,1); a.R(K,14,10,4,1); a.R(0xffffff,17,11); // red eyes, smirk, fang
      a.R(tunic,7,18,3,7); a.R(skin,7,25,2,2);                                               // left arm
      a.R(0x4b2a6b,25,6,2,17); a.R(0xb07cff,27,6,1,17); a.R(0xc9ccd2,23,22,6,1); a.R(skin,24,23,2,2);  // shadow sword
      a.R(K,12,29,3,3); a.R(K,17,29,3,3);
      MONART->put("france", a.done()); }

    auto item = [&](const string& k, function<void(Art&)> f) { Art a(12, 12); f(a); ITEMART->put(k, a.done()); };
    item("potion",       [&](Art& a) { a.R(K,4,0,4,3); a.R(0xc9ccd2,5,1,2,2); a.R(K,2,3,8,9); a.R(0xd6455a,3,4,6,7); a.R(0xff8a95,4,5,1,3); });
    item("ether",        [&](Art& a) { a.R(K,4,0,4,3); a.R(0xc9ccd2,5,1,2,2); a.R(K,2,3,8,9); a.R(0x4f86d9,3,4,6,7); a.R(0xa8ccff,4,5,1,3); });
    item("rusty-sword",  [&](Art& a) { a.R(0xa0643a,5,0,2,8); a.R(0x7a4e2a,3,8,6,1); a.R(0x4e3119,5,9,2,3); });
    item("silver-sword", [&](Art& a) { a.R(0xdfe6ee,5,0,2,8); a.R(0xffffff,5,0,1,7); a.R(0xe0b33f,3,8,6,1); a.R(0x4e3119,5,9,2,3); });
    item("iron-key",     [&](Art& a) { a.R(0xe0b33f,1,1,5,5); a.R(K,3,3); a.R(0xe0b33f,5,3,6,2); a.R(0xe0b33f,9,5,1,2); a.R(0xe0b33f,7,5,1,2); });
    item("gold-coins",   [&](Art& a) { a.R(0xb8861f,1,6,10,5); a.R(0xffd25e,2,5,8,2); a.R(0xffd25e,3,3,6,2); a.R(0xfff1b8,4,3,2,1); });
    item("ruby",         [&](Art& a) { a.R(0x7a0f1f,2,2,8,8); a.R(0xd6455a,3,3,6,6); a.R(0xff9aa6,4,4,2,2); });
    item("goblin-tooth", [&](Art& a) { a.R(0xfff8e6,4,1,4,6); a.R(0xfff8e6,5,7,2,3); a.R(0xc9bfa6,7,2,1,5); });
    item("bone-charm",   [&](Art& a) { a.R(0xefe8d6,2,4,8,4); a.R(0xefe8d6,1,3,2,2); a.R(0xefe8d6,9,3,2,2); a.R(0xefe8d6,1,7,2,2); a.R(0xefe8d6,9,7,2,2); });
    item("shadow-gem",   [&](Art& a) { a.R(0x1e1e2a,2,2,8,8); a.R(0x5b3f93,3,3,6,6); a.R(0xb07cff,4,4,2,2); a.R(K,6,6,2,2); });
    item("crown",        [&](Art& a) { a.R(0xe0b33f,1,4,10,6); a.R(0xe0b33f,1,2,1,2); a.R(0xe0b33f,5,1,2,3); a.R(0xe0b33f,10,2,1,2); a.R(0xd6455a,5,6,2,2); });

    auto tile = [&](const string& n, function<void(Art&)> f) { Art a(16, 16); f(a); TILES->put(n, a.done()); };
    tile("floor",  [&](Art& a) { a.R(0x2c2a33,0,0,16,16); a.R(0x25232b,0,7,16,1); a.R(0x25232b,7,0,1,7); a.R(0x25232b,12,8,1,8); a.R(0x33313b,2,2,2,1); a.R(0x33313b,10,11); });
    tile("floor2", [&](Art& a) { a.R(0x2c2a33,0,0,16,16); a.R(0x25232b,0,7,16,1); a.R(0x25232b,4,0,1,7); a.R(0x25232b,10,8,1,8); a.R(0x33313b,12,3); });
    tile("wall",   [&](Art& a) { a.R(0x1d1924,0,0,16,16); a.R(0x2a2433,0,14,16,2); });
    tile("face",   [&](Art& a) { a.R(0x4a4458,0,0,16,16); a.R(0x352f40,0,5,16,1); a.R(0x352f40,0,11,16,1); a.R(0x352f40,5,0,1,5); a.R(0x352f40,12,6,1,5); a.R(0x352f40,3,12,1,4); a.R(0x5a546a,0,0,16,1); a.R(0x231f2b,0,15,16,1); });
    tile("carpet", [&](Art& a) { a.R(0x5a1f2a,0,0,16,16); a.R(0x7a2b38,1,0,14,16); a.R(0xe0b33f,1,0,1,16); a.R(0xe0b33f,14,0,1,16); });
    tile("stairsU",[&](Art& a) { a.R(0x2c2a33,0,0,16,16); for (int i = 0; i < 4; i++) { a.R(0x6b6478,2,2 + i*3,12,2); a.R(0x8a8398,2,2 + i*3,12,1); } a.R(0xe0b33f,7,0,2,2); });
    tile("stairsD",[&](Art& a) { a.R(0x0d0b10,0,0,16,16); for (int i = 0; i < 4; i++) a.R(0x4a4458,2 + i,2 + i*3,12 - i*2,2); a.R(0xe0b33f,7,14,2,2); });
    tile("bed",    [&](Art& a) { a.R(0x2c2a33,0,0,16,16); a.R(K,1,3,14,11); a.R(0x7a4e2a,2,4,12,9); a.R(0xc9bfa6,3,5,4,3); a.R(0x3f6fb5,3,8,10,4); });
    tile("rack",   [&](Art& a) { a.R(0x2c2a33,0,0,16,16); a.R(0x6b4a2e,1,12,14,2); a.R(0x6b4a2e,2,2,1,12); a.R(0x6b4a2e,13,2,1,12); a.R(0xb9c2cc,5,1,1,11); a.R(0xb9c2cc,8,3,1,9); a.R(0xb9c2cc,11,1,1,11); a.R(0xe0b33f,4,9,3,1); a.R(0xe0b33f,10,9,3,1); });
    tile("coffin", [&](Art& a) { a.R(0x2c2a33,0,0,16,16); a.R(K,3,0,10,16); a.R(0x5c3a1a,4,1,8,14); a.R(0x7a4e2a,5,2,6,12); a.R(0xc9bfa6,7,4,2,6); a.R(0xc9bfa6,5,6,6,2); });
    tile("skulls", [&](Art& a) { a.R(0x2c2a33,0,0,16,16); a.R(0xefe8d6,2,6,6,6); a.R(0xefe8d6,8,8,6,6); a.R(0xefe8d6,5,2,6,6); a.R(K,6,4,1,2); a.R(K,9,4,1,2); a.R(K,3,8,1,2); a.R(K,10,10,1,2); a.R(K,12,10,1,2); });
    tile("bones",  [&](Art& a) { a.R(0x2c2a33,0,0,16,16); a.R(0x25232b,0,7,16,1); a.R(0xb8b09a,3,10,8,1); a.R(0xb8b09a,2,9,2,3); a.R(0xb8b09a,10,9,2,3); a.R(0xb8b09a,9,3,1,4); });
    tile("gold",   [&](Art& a) { a.R(0x2c2a33,0,0,16,16); a.R(0xb8861f,1,8,14,7); a.R(0xffd25e,3,5,10,5); a.R(0xffd25e,5,3,6,3); a.R(0xfff1b8,6,4,2,1); a.R(0xfff1b8,10,8); });
    tile("shelf",  [&](Art& a) { a.R(0x4a2f1c,0,0,16,16); a.R(0x2b1a10,1,1,14,6); a.R(0x2b1a10,1,9,14,6);
                                  unsigned cs[6] = {0xc23b2e,0x3f6fb5,0xe0b33f,0x4f8a3c,0x8a5ab8,0xc23b2e}; int xs[6] = {2,4,6,9,11,13};
                                  for (int i = 0; i < 6; i++) { a.R(cs[i],xs[i],2,2,5); a.R(cs[i],xs[i] - 1 + (xs[i] % 3),10,2,5); } });
    tile("desk",   [&](Art& a) { a.R(0x2c2a33,0,0,16,16); a.R(K,0,3,16,10); a.R(0x7a4e2a,1,4,14,6); a.R(0x5c3a1a,1,10,14,2); a.R(0xefe8d6,3,5,5,3); a.R(0xe0b33f,11,5,2,3); });
    tile("pool",   [&](Art& a) { a.R(0x6b6478,0,0,16,16); a.R(0x1e4f6e,2,2,12,12); a.R(0x3aa3c9,3,3,10,10); });
    tile("throne", [&](Art& a) { a.R(0x5a1f2a,0,0,16,16); a.R(K,2,0,12,16); a.R(0xefe8d6,3,1,10,14); a.R(0x3a2858,5,4,6,8); a.R(0xe0b33f,3,0,2,2); a.R(0xe0b33f,11,0,2,2); a.R(0xefe8d6,1,8,3,6); a.R(0xefe8d6,12,8,3,6); });
    tile("brazier",[&](Art& a) { a.R(0x2c2a33,0,0,16,16); a.R(K,4,8,8,7); a.R(0x6b6478,5,9,6,5); a.R(0x4a4458,7,13,2,3); });
    tile("bars",   [&](Art& a) { a.R(0x2c2a33,0,0,16,16); a.R(0x6b6478,0,1,16,2); a.R(0x6b6478,0,13,16,2); for (int x = 1; x < 16; x += 4) a.R(0x8a8398,x,1,2,14); });
    tile("door",   [&](Art& a) { a.R(0x0d0b10,0,0,16,16); a.R(0x14111a,0,10,16,6); });
    tile("locked", [&](Art& a) { a.R(0x5c3a1a,0,0,16,16); a.R(0x7a4e2a,1,1,14,15); a.R(0x4e3119,5,0,1,16); a.R(0x4e3119,10,0,1,16); a.R(0xe0b33f,6,6,4,5); a.R(K,7,8,2,2); });
    tile("barred", [&](Art& a) { a.R(0x0d0b10,0,0,16,16); for (int x = 1; x < 16; x += 4) a.R(0x8a8398,x,0,2,16); a.R(0x6b6478,0,5,16,2); a.R(0x6b6478,0,11,16,2); });
    tile("moon",   [&](Art& a) { a.R(0x1b2a4a,0,0,16,16); a.R(0x2b3f6a,0,10,16,6); a.R(0xdfe8ff,5,3,6,6); a.R(0x1b2a4a,8,3,3,4); a.R(0xffffff,2,2); a.R(0xffffff,13,6); });
}
static Texture2D& tex(HashTable<Texture2D>* t, const string& k) { return *t->get(k); }

// --------------------------------------------------------------------
//  Sound: every effect is a tiny square/triangle wave we generate
//  ourselves, so the game needs no sound files.
// --------------------------------------------------------------------
struct Note { float freq, start, dur; int wave; float vol; float slide; };
static bool musicOn = true, sfxOn = true, audioOK = false;
static string toastText; static float toastT = 0;          // little on-screen notice, e.g. "MUSIC OFF"
static HashTable<Sound>* SFX;
static Sound musicDungeon, musicBattle, musicBoss; static Sound* musicNow = nullptr;
static float mf(int n) { return 440.0f * powf(2.0f, (n - 69) / 12.0f); }
static vector<short> synthSamples(const vector<Note>& notes, float total) {
    const int rate = 22050; int frames = (int)(rate * total);
    vector<short> buf(frames, 0);
    for (const Note& n : notes) {
        int s0 = (int)(n.start * rate), len = (int)(n.dur * rate); double ph = 0;
        for (int i = 0; i < len && s0 + i < frames; i++) {
            double f = n.freq + n.slide * i / len;
            if (n.wave == 4) f *= 1 + .012 * sin(2 * PI * 5.5 * i / rate);     // gentle vibrato, like a flute or erhu
            ph += f / rate; double p = ph - floor(ph);
            double v = n.wave == 0 ? (p < .5 ? 1 : -1) : n.wave == 1 ? (4 * fabs(p - .5) - 1) : n.wave == 2 ? (2 * p - 1) : sin(2 * PI * p);
            double env = 1.0 - (double)i / len;
            if (n.wave >= 3) env = min(1.0, i / (rate * .05)) * pow(1.0 - (double)i / len, .6);   // soft attack, slow fade
            int s = buf[s0 + i] + (int)(v * env * n.vol * 32767);
            buf[s0 + i] = (short)max(-32767, min(32767, s));
        }
    }
    return buf;
}
static Wave asWave(vector<short>& buf) { Wave w; w.frameCount = (unsigned)buf.size(); w.sampleRate = 22050; w.sampleSize = 16; w.channels = 1; w.data = buf.data(); return w; }
static Sound synth(const vector<Note>& notes, float total) {
    vector<short> buf = synthSamples(notes, total);
    return LoadSoundFromWave(asWave(buf));                         // copies the samples
}
// The main theme: an original, calm pentatonic piece (A C D E G), slow and rising,
// with a flute-like lead, plucked-string arpeggios, low drones and a temple-bell hit.
static vector<Note> themeNotes(float& total) {
    const float st = .21f; vector<Note> v; float t = 0;
    const int lead[][2] = {{76,4},{74,2},{72,2},{69,6},{0,2},  {72,2},{74,2},{76,2},{79,2},{76,6},{0,2},
                           {81,4},{79,2},{76,2},{74,4},{72,2},{74,2},  {69,8},{67,2},{69,6}};
    for (auto& n : lead) { if (n[0]) v.push_back({mf(n[0]), t, n[1] * st * 1.1f, 4, .17f, 0}); t += n[1] * st; }
    const int bass[8] = {45, 45, 41, 43, 48, 43, 45, 45};
    const int chords[8][4] = {{57,60,64,69},{57,60,64,69},{53,57,60,65},{55,59,62,67},{55,60,64,67},{55,59,62,67},{57,60,64,69},{57,60,64,69}};
    const int arp[8] = {0, 1, 2, 3, 2, 1, 0, 1};
    for (int b = 0; b < 8; b++) {
        v.push_back({mf(bass[b]), b * 8 * st, 8 * st * 1.05f, 1, .13f, 0});                          // drone
        v.push_back({mf(chords[b][1]), b * 8 * st, 8 * st, 3, .035f, 0});                              // soft pad
        for (int k = 0; k < 8; k++) v.push_back({mf(chords[b][arp[k]]), (b * 8 + k) * st, st * .9f, 0, .022f, 0});  // pluck
    }
    v.push_back({110, 0, 3.2f, 3, .16f, 0}); v.push_back({165, 0, 2.4f, 3, .05f, 0});               // temple bell
    v.push_back({110, 32 * st, 3.2f, 3, .12f, 0});
    total = 64 * st; return v;
}
static Sound makeTheme() { float total; vector<Note> v = themeNotes(total); return synth(v, total); }
static void makeSounds() {
    audioOK = IsAudioDeviceReady(); if (!audioOK) return;
    SFX = new HashTable<Sound>();
    auto seq = [](initializer_list<int> ns, float step, float dur, int wave, float vol) { vector<Note> v; int i = 0; for (int n : ns) v.push_back({mf(n), i++ * step, dur, wave, vol, 0}); return v; };
    SFX->put("blip", synth({{880, 0, .03f, 0, .05f, 0}}, .04f));
    SFX->put("move", synth({{660, 0, .05f, 0, .08f, 0}}, .06f));
    SFX->put("ok",   synth({{660, 0, .06f, 0, .1f, 0}, {990, .05f, .08f, 0, .1f, 0}}, .14f));
    SFX->put("back", synth({{330, 0, .08f, 0, .08f, 0}}, .09f));
    SFX->put("bump", synth({{110, 0, .06f, 1, .2f, 0}}, .07f));
    SFX->put("hit",  synth({{220, 0, .12f, 2, .14f, -150}, {90, 0, .15f, 0, .1f, 0}}, .16f));
    SFX->put("hurt", synth({{160, 0, .25f, 2, .16f, -100}}, .26f));
    SFX->put("heal", synth(seq({72,76,79,84}, .07f, .1f, 1, .18f), .35f));
    SFX->put("pick", synth(seq({76,83}, .07f, .08f, 0, .1f), .17f));
    SFX->put("door", synth({{140, 0, .18f, 1, .25f, 60}}, .19f));
    SFX->put("level",synth(seq({60,64,67,72,76,79,84}, .07f, .12f, 0, .1f), .62f));
    SFX->put("win",  synth(seq({67,72,76,79,76,79,84}, .11f, .14f, 0, .1f), .82f));
    SFX->put("magic",synth({{300, 0, .35f, 1, .2f, 900}}, .36f));
    SFX->put("lose", synth(seq({64,60,57,52}, .25f, .3f, 1, .2f), 1.1f));
    auto song = [](vector<int> bass, vector<int> lead, float ms) { vector<Note> v; float st = ms / 1000;
        for (int i = 0; i < 16; i++) { if (bass[i]) v.push_back({mf(bass[i]), i * st, st * 1.6f, 1, .16f, 0}); if (lead[i]) v.push_back({mf(lead[i]), i * st, st * .9f, 0, .05f, 0}); }
        return synth(v, st * 16); };
    musicDungeon = makeTheme();
    musicBattle  = song({45,45,57,45,45,57,45,57,41,41,53,41,43,43,55,43}, {69,0,72,74,76,0,74,72,72,0,69,72,71,0,74,0}, 115);
    musicBoss    = song({40,40,52,40,41,41,53,41,40,40,52,40,39,39,51,39}, {64,67,70,67,65,68,71,68,64,67,70,73,75,0,71,0}, 100);
}
static void sfx(const string& n) { if (audioOK && sfxOn) if (Sound* s = SFX->get(n)) PlaySound(*s); }
static void toast(const string& s) { toastText = s; toastT = 1.6f; }
static void toggleMusic() { musicOn = !musicOn; toast(musicOn ? "MUSIC ON" : "MUSIC OFF"); }
static void toggleSfx() { sfxOn = !sfxOn; toast(sfxOn ? "SOUND FX ON" : "SOUND FX OFF"); if (sfxOn) sfx("ok"); }
static void playMusic(Sound* s) { if (!audioOK) return; if (musicNow && musicNow != s) StopSound(*musicNow); musicNow = s; }
static void updateMusic() { if (!audioOK || !musicNow) return; if (!musicOn) { StopSound(*musicNow); return; } if (!IsSoundPlaying(*musicNow)) PlaySound(*musicNow); }

// --------------------------------------------------------------------
//  World layout (per room): decorations, item spots, monster spots
// --------------------------------------------------------------------
struct Decor { char code; int x, y, w, h; };
struct Spot { int x, y; };
struct Layout { const char* id; const char* name; const char* desc; int mapX, mapY; vector<Decor> decor; vector<Spot> items, mons; vector<string> itemKeys, monKinds; };
static vector<Layout> LAYOUT = {
    {"cell", "PRISON CELL", "Damp stone walls and a rusted-open cell door. You don't remember how you got here.", 1, 4,
        {{'b',2,3,2,1},{'=',14,2,1,5},{'o',5,9,1,1}}, {{6,8}}, {}, {"potion"}, {}},
    {"hall", "GUARD HALL", "Overturned tables and a dying torch. Something is snacking on a guard's lunch.", 1, 3,
        {{'m',9,2,2,10},{'d',4,4,2,1},{'d',14,8,2,1}}, {}, {{10,6}}, {}, {"goblin"}},
    {"armory", "ARMORY", "Racks of broken weapons line the walls. A few things still look usable.", 3, 3,
        {{'r',3,2,1,1},{'r',5,2,1,1},{'r',7,2,1,1},{'r',12,2,1,1},{'r',14,2,1,1},{'r',16,2,1,1}}, {{6,7},{13,8}}, {}, {"rusty-sword","potion"}, {}},
    {"crypt", "CRYPT", "Rows of stone coffins. One is open... and empty. Stairs lead down.", 0, 3,
        {{'c',4,4,1,2},{'c',4,8,1,2},{'c',15,4,1,2},{'c',15,8,1,2}}, {{10,9}}, {{10,6}}, {"ether"}, {"skeleton"}},
    {"catacombs", "CATACOMBS", "Bones stacked to the ceiling. Something rattles in the dark.", 0, 5,
        {{'k',6,3,1,1},{'k',13,3,1,1},{'k',6,10,1,1},{'k',13,10,1,1},{'o',9,4,1,1},{'o',3,8,1,1},{'o',15,6,1,1}}, {{4,7},{15,9}}, {{8,6},{11,6}}, {"iron-key","gold-coins"}, {"goblin","skeleton"}},
    {"vault", "TREASURE VAULT", "Gold glitters everywhere. One of the chests has teeth. A crawlspace leads up.", 3, 5,
        {{'g',2,3,2,1},{'g',15,10,2,1},{'g',2,10,1,1}}, {{5,9},{13,4}}, {{10,6}}, {"silver-sword","ruby"}, {"mimic"}},
    {"library", "FORBIDDEN LIBRARY", "Dusty books whisper your name. A blue glow comes from the north.", 1, 2,
        {{'s',2,2,6,1},{'s',12,2,6,1},{'d',4,7,2,1}}, {{14,8}}, {}, {"potion"}, {}},
    {"shrine", "MOONLIT SHRINE", "A pool of glowing water. Just standing here makes you feel stronger.", 1, 1,
        {{'p',9,5,2,2}}, {{4,9}}, {}, {"ether"}, {}},
    {"barracks", "BARRACKS", "Bunk beds, the smell of old socks, and the king's own guard. A hatch leads down.", 2, 2,
        {{'b',2,4,2,1},{'b',2,8,2,1},{'b',16,4,2,1},{'b',16,8,2,1}}, {{13,10}}, {{9,6},{11,6}}, {"potion"}, {"samuel","france"}},
    {"throne", "THRONE ROOM", "A throne made of bones. Cold green fire. Brandon the King is waiting for you.", 2, 1,
        {{'T',9,3,2,1},{'f',6,3,1,1},{'f',13,3,1,1},{'m',9,4,2,8}}, {}, {{10,6}}, {}, {"brandon"}},
    {"gate", "DUNGEON GATE", "Fresh air. Moonlight. Freedom.", 2, 0, {}, {}, {}, {}, {}},
};
struct FloorItem { string key; int x, y; };
struct RoomView { char grid[ROWS][COLS]; LinkedList<FloorItem> items; int mapX = 0, mapY = 0; bool shown = false; };

static string OPP(const string& d) {
    if (d == "north") return "south";
    if (d == "south") return "north";
    if (d == "east") return "west";
    if (d == "west") return "east";
    if (d == "up") return "down";
    return "up";
}
static bool solidCode(char c) { return string("WFbrckgsdpTf=").find(c) != string::npos; }

// --------------------------------------------------------------------
//  Game state
// --------------------------------------------------------------------
struct Player {
    int hp = 40, maxHp = 40, mana = 10, maxMana = 10, atk = 5, speed = 5, level = 1, xp = 0, sp = 1;
    string weapon = "FISTS", wkey; int wb = 0;
    HashTable<int> inv; LootBST loot; SkillTree skills;
    int x = 6, y = 6, tx = 6, ty = 6, step = 0; string face = "south"; bool moving = false; float t = 0;
    int attackPower() const { return atk + wb; }
};
struct Combatant {
    bool player = false; Monster* m = nullptr; int init = 0, order = 0;
    bool operator<(const Combatant& o) const { return init != o.init ? init < o.init : order > o.order; }   // a < b: a acts after b
};
struct Opt { string label; int key; function<void()> fn; };
struct Dialog { vector<string> pages; size_t i = 0; float shown = 0; vector<Opt> opts; int sel = 0; function<void()> onDone; };
struct FloatNum { int x, y; string v; float t; Color c; };
struct Battle {
    vector<Monster*> foes; int round = 0; unique_ptr<MaxHeap<Combatant>> heap; Combatant acting; vector<Combatant> order;
    string phase = "msg", sub; int sel = 0, subSel = 0, target = 0; string text; float shown = 0, wait = 0, swirl = 1;
    function<void()> then; vector<float> flash; float flashP = 0; vector<FloatNum> nums; string pendingKind; Skill* pendingSkill = nullptr;
    // the animation that is playing right now ("fireball", "slam", ...)
    string anim, animCaption; float animT = 0, animDur = 0; vector<int> animTargets; int animFrom = -1; function<void()> animEnd;
};

struct Game {
    Dungeon d; HashTable<Item> catalog; Stack<int> trail; LinkedList<string> log; RoomView views[16];
    Player p; int cur = 0, gate = 0, turns = 0; string killer; vector<string> lastOrder;
};
static unique_ptr<Game> G;
static string scene = "title";
static int titleSel = 0, guidePage = 0, storyPage = 0; static float storyShown = 0; static string guideReturn = "title";
static unique_ptr<Dialog> dialog; static unique_ptr<Battle> battle; static bool menuOpen = false; static int menuTab = 0, menuSel = 0;
static float fade = 0; static int fadeDir = 0; static function<void()> fadeMid, fadeEnd;

static Room* room() { return G->d.rooms[G->cur]; }
static RoomView& view() { return G->views[G->cur]; }
static vector<Monster*> alive(Room* r = nullptr) { if (!r) r = room(); vector<Monster*> v; for (auto* n = r->monsters.begin(); n; n = n->next) if (n->data.hp > 0) v.push_back(&n->data); return v; }
static void addLog(const string& s) { G->log.pushBack("T" + to_string(G->turns) + ": " + s); }
static string itemName(const string& k) { return upperName(k); }

static void buildGrid(int idx) {
    RoomView& v = G->views[idx]; Room* r = G->d.rooms[idx]; const Layout& L = LAYOUT[idx];
    for (int y = 0; y < ROWS; y++) for (int x = 0; x < COLS; x++) v.grid[y][x] = (y == 0 || y == ROWS - 1 || x == 0 || x == COLS - 1) ? 'W' : (y == 1 ? 'F' : '.');
    for (auto& dc : L.decor) for (int j = 0; j < dc.h; j++) for (int i = 0; i < dc.w; i++) v.grid[dc.y + j][dc.x + i] = dc.code;
    for (auto* e = r->exits.begin(); e; e = e->next) {
        const string& dir = e->data.dir;
        if (dir == "north") { v.grid[0][9] = v.grid[0][10] = v.grid[1][9] = v.grid[1][10] = 'D'; }
        if (dir == "south") { v.grid[12][9] = v.grid[12][10] = 'D'; }
        if (dir == "west")  { v.grid[6][0] = v.grid[7][0] = 'D'; }
        if (dir == "east")  { v.grid[6][19] = v.grid[7][19] = 'D'; }
        if (dir == "up")    v.grid[3][17] = 'U';
        if (dir == "down")  v.grid[10][2] = 'V';
    }
}
static string doorDirAt(int x, int y) {
    if (y <= 1 && (x == 9 || x == 10)) return "north";
    if (y == 12 && (x == 9 || x == 10)) return "south";
    if (x == 0 && (y == 6 || y == 7)) return "west";
    if (x == 19 && (y == 6 || y == 7)) return "east";
    return "";
}
static void spawnAt(const string& arrive, int& x, int& y, string& face) {
    if (arrive == "north") { x = 9; y = 2; face = "south"; } else if (arrive == "south") { x = 9; y = 11; face = "north"; }
    else if (arrive == "west") { x = 1; y = 6; face = "east"; } else if (arrive == "east") { x = 18; y = 6; face = "west"; }
    else if (arrive == "up") { x = 16; y = 3; face = "west"; } else { x = 3; y = 10; face = "east"; }
}

static void newGame(unsigned seed) {
    seedRandom(seed); G.reset(new Game());
    struct { const char* k; const char* kind; int v, pw; const char* desc; } items[] = {
        {"potion","heal",10,25,"Restores 25 HP."}, {"ether","mana",15,8,"Restores 8 MP."},
        {"rusty-sword","weapon",20,3,"+3 ATK. Better than fists."}, {"silver-sword","weapon",70,7,"+7 ATK. Undead hate it."},
        {"iron-key","key",5,0,"A heavy key with a skull on it."}, {"gold-coins","treasure",25,0,"A pouch of old coins."},
        {"ruby","treasure",90,0,"A ruby the size of your fist."}, {"goblin-tooth","treasure",8,0,"Gross. Someone collects these."},
        {"bone-charm","treasure",35,0,"A charm carved from bone."}, {"crown","treasure",200,0,"Brandon the King's crown."}, {"shadow-gem","treasure",60,0,"A gem that swallows the light."} };
    for (auto& it : items) G->catalog.put(it.k, Item{it.k, it.kind, it.v, it.pw, it.desc});
    for (size_t i = 0; i < LAYOUT.size(); i++) { G->d.addRoom(LAYOUT[i].id, LAYOUT[i].name, LAYOUT[i].desc); G->views[i].mapX = LAYOUT[i].mapX; G->views[i].mapY = LAYOUT[i].mapY; }
    auto I = [](const char* id) { return *G->d.idIndex.get(id); };
    const char* links[][3] = {{"cell","north","hall"},{"hall","east","armory"},{"hall","west","crypt"},{"crypt","down","catacombs"},{"catacombs","east","vault"},
        {"hall","north","library"},{"library","north","shrine"},{"library","east","barracks"},{"vault","up","barracks"},{"barracks","north","throne"},{"throne","north","gate"}};
    for (auto& l : links) G->d.connect(I(l[0]), l[1], I(l[2]), OPP(l[1]));
    for (size_t i = 0; i < LAYOUT.size(); i++) {
        buildGrid((int)i); const Layout& L = LAYOUT[i];
        for (size_t j = 0; j < L.itemKeys.size(); j++) G->views[i].items.pushBack({L.itemKeys[j], L.items[j].x, L.items[j].y});
        for (size_t j = 0; j < L.monKinds.size(); j++) { Monster m = makeMonster(L.monKinds[j]); m.x = L.mons[j].x; m.y = L.mons[j].y; G->d.rooms[i]->monsters.pushBack(m); }
    }
    G->d.rooms[I("throne")]->locked = true; G->d.rooms[I("shrine")]->shrine = true;
    G->cur = I("cell"); G->gate = I("gate"); G->d.rooms[G->cur]->visited = true;
    SkillTree& t = G->p.skills;
    t.add("Adventurer","Power Strike","A heavy two-handed swing.",12,3); t.add("Power Strike","Cleave","Sweep through every enemy at once.",10,6,true);
    t.add("Adventurer","Fireball","Hurl a ball of fire.",15,5);         t.add("Fireball","Meteor","Call down a burning rock from above.",28,10);
    t.add("Adventurer","Backstab","Quick, cheap, sneaky.",10,2);        t.add("Backstab","Shadowstep","Vanish and strike from the shadows.",18,4);
    G->p.x = G->p.tx = 6; G->p.y = G->p.ty = 6;
    addLog("PRIMO woke up in the Prison Cell");
    dialog.reset(); battle.reset(); menuOpen = false;
}

// --------------------------------------------------------------------
//  Dialog boxes (typewriter text, optional choices with hotkeys)
// --------------------------------------------------------------------
static void say(vector<string> pages, function<void()> done = nullptr, vector<Opt> opts = {}) {
    dialog.reset(new Dialog()); dialog->pages = pages; dialog->onDone = done; dialog->opts = opts;
}

// --------------------------------------------------------------------
//  World logic
// --------------------------------------------------------------------
static void startFade(function<void()> mid, function<void()> end) { fadeDir = 1; fade = 0; fadeMid = mid; fadeEnd = end; }
static void startBattle();
static void back();
static void encounter(vector<string> pre = {}) {
    auto foes = alive(); string who;
    if (foes.size() > 1) { for (size_t i = 0; i < foes.size(); i++) who += (i ? " and " : "") + fullName(*foes[i]); who += " block"; }
    else who = (foes[0]->named ? fullName(*foes[0]) : "The " + fullName(*foes[0])) + " blocks";
    pre.push_back("* " + who + " your path!");
    say(pre, nullptr, {{"[F]IGHT", KEY_F, startBattle}, {"[B] GO BACK", KEY_B, back}});
}
static void goTo(int to, const string& arrive, bool remember) {
    startFade([=]() {
        Room* dest = G->d.rooms[to];
        if (remember) G->trail.push(G->cur);
        G->cur = to; G->turns++; if (G->p.mana < G->p.maxMana) G->p.mana++;
        int x, y; string face; spawnAt(arrive, x, y, face);
        G->p.x = G->p.tx = x; G->p.y = G->p.ty = y; G->p.face = face; G->p.moving = false;
        if (to == G->gate) { dest->visited = true; addLog("Escaped the dungeon!"); scene = "victory"; playMusic(nullptr); sfx("win"); return; }
        if (!dest->visited) { dest->visited = true; addLog("Discovered the " + dest->name); }
        playMusic(dest->id == "throne" && !alive(dest).empty() ? &musicBoss : &musicDungeon);
    }, [=]() {
        if (scene != "world") return;
        Room* dest = room(); vector<string> pages;
        if (!view().shown) { view().shown = true; pages.push_back("* " + dest->desc); }
        if (dest->shrine && !dest->shrineUsed) pages.push_back("* The pool glows softly. Walk into it to drink.");
        if (!alive().empty()) encounter(pages); else if (!pages.empty()) say(pages);
    });
}
static void back() {
    if (G->trail.empty()) { say({"* You haven't been anywhere yet."}); return; }
    int prev = G->trail.pop(); string dir = G->d.directionBetween(G->cur, prev);
    sfx("door"); goTo(prev, OPP(dir), false);
}
static void exitBy(const string& dir) {
    Edge* e = room()->exits.find([&](const Edge& x) { return x.dir == dir; }); if (!e) return;
    int to = e->to; Room* dest = G->d.rooms[to];
    if (dest->locked) {
        if (G->p.inv.contains("iron-key")) { dest->locked = false; addLog("Unlocked the " + dest->name); sfx("door");
            say({"* PRIMO turns the IRON KEY in the lock...", "* The great door grinds open!"}, [=]() { sfx("door"); goTo(to, OPP(dir), true); }); }
        else { sfx("bump"); say({"* The door is locked tight.", "* There's a skull-shaped keyhole. Maybe a key is hidden somewhere below..."}); }
        return;
    }
    sfx("door"); goTo(to, OPP(dir), true);
}
static void takeItem(const string& key) {
    Item* it = G->catalog.get(key); Player& p = G->p;
    if (int* c = p.inv.get(key)) (*c)++; else p.inv.put(key, 1);
    p.loot.insert(itemName(key), it->value); addLog("Picked up " + itemName(key)); sfx("pick");
    vector<string> pages = {"* PRIMO got the " + itemName(key) + "! (" + to_string(it->value) + "g)"};
    if (it->kind == "weapon" && it->power > p.wb) { p.wb = it->power; p.weapon = itemName(key); p.wkey = key; pages.push_back("* PRIMO equips the " + itemName(key) + ". ATK is now " + to_string(p.attackPower()) + "."); }
    if (key == "iron-key") pages.push_back("* It must open something important...");
    say(pages);
}
static void shrine() {
    Room* r = room(); Player& p = G->p;
    if (r->shrineUsed) { say({"* The water is still. Its magic is spent."}); return; }
    r->shrineUsed = true; p.hp = p.maxHp; p.mana = p.maxMana; sfx("heal"); addLog("Blessed by the shrine");
    say({"* PRIMO drinks the moonlit water...", "* HP and MP fully restored!"});
}
static string describe(char c) {
    switch (c) {
        case 'b': return "* A cot with a scratchy blanket. Someone slept here recently.";
        case 'r': return "* A rack of swords. Most are rusted through.";
        case 'c': return "* A stone coffin. The lid is cracked open... and it is empty.";
        case 'k': return "* A pile of skulls. One of them looks surprised.";
        case 'o': return "* Old bones crunch under your boots.";
        case 'g': return "* A heap of gold coins. Way too heavy to carry.";
        case 's': return "* Dusty spellbooks. They whisper your name: PRIMO...";
        case 'd': return "* A desk covered in maps of this crypt. Not very helpful.";
        case 'T': return "* Brandon's throne. The seat cushion is... very squished.";
        case 'f': return "* Cold green fire. It gives off no heat at all.";
        case '=': return "* Iron bars. You are glad to be on this side of them.";
        case 'm': return "* A long red carpet, faded with age.";
        case 'W': case 'F': return "* Damp stone bricks.";
    }
    return "";
}
static void dirDelta(const string& d, int& dx, int& dy) { dx = dy = 0; if (d == "north") dy = -1; else if (d == "south") dy = 1; else if (d == "west") dx = -1; else dx = 1; }
static void inspect() {
    Player& p = G->p; int dx, dy; dirDelta(p.face, dx, dy); int nx = p.x + dx, ny = p.y + dy;
    char c = (nx >= 0 && ny >= 0 && nx < COLS && ny < ROWS) ? view().grid[ny][nx] : 'W';
    if (c == 'p') return shrine();
    if (c == 'D') { string dir = doorDirAt(nx, ny); Edge* e = room()->exits.find([&](const Edge& x) { return x.dir == dir; });
        if (e) { Room* o = G->d.rooms[e->to]; say({"* A doorway leading " + dir + (o->visited ? " to the " + o->name : "") + "." + (o->locked ? " It is locked." : "")}); return; } }
    if (c == 'U' || c == 'V') { say({string("* Stairs leading ") + (c == 'U' ? "up." : "down.")}); return; }
    string s = describe(c); if (!s.empty()) { say({s}); return; }
    say({"* " + room()->name + ".", "* " + room()->desc});     // Z on empty floor = look around
}
static void tryStep(const string& dir) {
    Player& p = G->p; p.face = dir; int dx, dy; dirDelta(dir, dx, dy); int nx = p.x + dx, ny = p.y + dy;
    for (Monster* m : alive()) if (m->x == nx && (m->y == ny || m->y - 1 == ny)) { encounter(); return; }
    char c = (nx >= 0 && ny >= 0 && nx < COLS && ny < ROWS) ? view().grid[ny][nx] : 'W';
    if (c == 'D') { string dd = doorDirAt(nx, ny); if (!dd.empty()) { exitBy(dd); return; } }
    if (c == 'U') { exitBy("up"); return; }
    if (c == 'V') { exitBy("down"); return; }
    if (c == 'p') { shrine(); return; }
    if (solidCode(c)) { sfx("bump"); return; }
    p.moving = true; p.t = 0; p.tx = nx; p.ty = ny;
}
static void arrive() {
    Player& p = G->p;
    FloorItem* it = view().items.find([&](const FloorItem& f) { return f.x == p.x && f.y == p.y; });
    if (it) { string key = it->key; view().items.removeFirst([&](const FloorItem& f) { return f.x == p.x && f.y == p.y; }); takeItem(key); }
}

// --------------------------------------------------------------------
//  Battle (turn order comes from the max-heap)
// --------------------------------------------------------------------
static void nextTurn(); static void startRound();
static void bsay(const string& text, function<void()> then, float wait = .9f) { battle->text = text; battle->shown = 0; battle->then = then; battle->wait = wait; battle->phase = "msg"; }
static vector<Monster*> livingFoes() { vector<Monster*> v; for (Monster* m : battle->foes) if (m->hp > 0) v.push_back(m); return v; }
static void startBattle() {
    auto foes = alive(); sfx("hit"); bool boss = false; for (auto* m : foes) boss |= m->boss;
    playMusic(boss ? &musicBoss : &musicBattle);
    battle.reset(new Battle()); battle->foes = foes; battle->flash.assign(foes.size(), 0); scene = "battle";
    string intro;
    if (foes.size() > 1) { for (size_t i = 0; i < foes.size(); i++) intro += (i ? " and " : "") + fullName(*foes[i]); intro = "* " + intro + " attack!"; }
    else intro = "* " + (foes[0]->named ? fullName(*foes[0]) : "The " + fullName(*foes[0])) + " attacks!";
    if (boss) intro += "\n* \"So, PRIMO... you made it to MY throne room!\"";
    for (auto* m : foes) if (m->kind == "samuel") intro += "\n* Samuel adjusts his helmet. It is too small.";
    for (auto* m : foes) if (m->kind == "france") intro += "\n* France flips his cape dramatically.";
    bsay(intro, startRound, 1.4f);
}
static void startRound() {
    Battle& b = *battle; b.round++;
    // Each round: initiative = speed + 0..3, pushed into a max-heap. pop() always returns the fastest fighter.
    b.heap.reset(new MaxHeap<Combatant>());
    b.heap->push(Combatant{true, nullptr, G->p.speed + roll(0, 3), 0});
    for (size_t i = 0; i < b.foes.size(); i++) if (b.foes[i]->hp > 0) b.heap->push(Combatant{false, b.foes[i], b.foes[i]->speed + roll(0, 3), (int)i + 1});
    b.order = b.heap->inOrder();
    G->lastOrder.clear(); for (auto& c : b.order) G->lastOrder.push_back((c.player ? string("PRIMO") : shortName(*c.m)) + " " + to_string(c.init));
    nextTurn();
}
static void winBattle(); static void loseBattle(Monster* m);
static int foeIndex(Monster* m) { for (size_t i = 0; i < battle->foes.size(); i++) if (battle->foes[i] == m) return (int)i; return -1; }
// Play an animation, then run onEnd (which applies the damage and shows the message).
static void startAnim(const string& kind, vector<int> targets, int from, float dur, const string& caption, function<void()> onEnd) {
    Battle& b = *battle; b.phase = "anim"; b.anim = kind; b.animT = 0; b.animDur = dur; b.animTargets = targets; b.animFrom = from; b.animEnd = onEnd; b.animCaption = caption;
}
static void hurtPlayer(int dmg, float shake) {
    Player& p = G->p; p.hp = max(0, p.hp - dmg); shakeT = shake; sfx("hurt"); battle->flashP = .3f; battle->nums.push_back({160, 186, "-" + to_string(dmg), 0, hx(0xff5b5b)});
}
static void enemyAct(Monster* m) {
    int dmg = m->atk + roll(0, 2); string kind = "lunge", line, who = m->named ? fullName(*m) : "The " + fullName(*m); float dur = .5f, shake = .3f;
    if (m->boss && roll(1, 100) <= 25) { dmg += 6; kind = "slam"; dur = 1.0f; shake = .55f; line = "* " + who + " does a ROYAL BELLY SLAM!\n* PRIMO takes " + to_string(dmg) + " damage!"; sfx("magic"); }
    else if (m->kind == "france" && roll(1, 100) <= 25) { dmg += 4; kind = "darkblade"; dur = .8f; line = "* " + who + " swings his SHADOW BLADE!\n* PRIMO takes " + to_string(dmg) + " damage!"; sfx("magic"); }
    else line = "* " + who + " attacks!\n* PRIMO takes " + to_string(dmg) + " damage.";
    string caption = kind == "slam" ? "* Brandon jumps... as high as he can." : kind == "darkblade" ? "* France raises his shadow blade..." : "* " + who + " lunges!";
    startAnim(kind, {}, foeIndex(m), dur, caption, [m, dmg, shake, line]() {
        hurtPlayer(dmg, shake);
        bsay(line, [m]() { if (G->p.hp <= 0) loseBattle(m); else nextTurn(); }, .7f);
    });
}
static void nextTurn() {
    Battle& b = *battle;
    if (livingFoes().empty()) return winBattle();
    if (b.heap->empty()) return startRound();
    Combatant c = b.heap->pop(); b.acting = c;
    if (c.player) { b.phase = "menu"; b.sub = ""; b.text = ""; b.target = max(0, min(b.target, (int)livingFoes().size() - 1)); return; }
    if (c.m->hp <= 0) return nextTurn();
    enemyAct(c.m);
}
static int foeX(int i) { return (int)lround(320.0 / (battle->foes.size() + 1) * (i + 1)); }
static void hitFoe(Monster* m, int dmg) {
    m->hp = max(0, m->hp - dmg);
    for (size_t i = 0; i < battle->foes.size(); i++) if (battle->foes[i] == m) { battle->flash[i] = .35f; battle->nums.push_back({foeX((int)i), 40, to_string(dmg), 0, WHITE_}); }
}
static void doAttack(Monster* m) {
    int dmg = G->p.attackPower() + roll(0, 3);
    startAnim("slash", {foeIndex(m)}, -1, .45f, "* PRIMO swings the " + G->p.weapon + "!", [m, dmg]() {
        hitFoe(m, dmg); sfx("hit");
        bsay("* PRIMO strikes " + theUpper(*m) + " with " + G->p.weapon + "!\n* " + to_string(dmg) + " damage." + (m->hp ? "" : " Defeated!"), nextTurn);
    });
}
static void doSkill(Skill* s, Monster* m) {
    Player& p = G->p; p.mana -= s->manaCost; sfx("magic");
    vector<Monster*> hits = s->hitsAll ? livingFoes() : vector<Monster*>{m};
    vector<int> dmgs, idx; for (Monster* f : hits) { dmgs.push_back(s->damage + p.attackPower() / 2 + roll(0, 2)); idx.push_back(foeIndex(f)); }
    string kind = s->name == "Fireball" ? "fireball" : s->name == "Meteor" ? "meteor" : s->name == "Power Strike" ? "power" :
                  s->name == "Cleave" ? "cleave" : s->name == "Backstab" ? "backstab" : "shadow";
    float dur = kind == "meteor" ? 1.15f : kind == "fireball" ? .85f : kind == "shadow" ? .75f : .6f;
    string name = upperName(s->name);
    startAnim(kind, idx, -1, dur, "* PRIMO uses " + name + "!", [hits, dmgs, name, kind]() {
        string t = "* PRIMO uses " + name + "!";
        for (size_t i = 0; i < hits.size(); i++) { hitFoe(hits[i], dmgs[i]); t += "\n* " + shortName(*hits[i]) + ": " + to_string(dmgs[i]) + " damage." + (hits[i]->hp ? "" : " Defeated!"); }
        if (kind == "meteor" || kind == "power") shakeT = max(shakeT, .35f);
        sfx("hit"); bsay(t, nextTurn);
    });
}
static void useOne(const string& k) { int* c = G->p.inv.get(k); if (!c) return; if (--(*c) <= 0) G->p.inv.remove(k); }
static void doItem(const string& key) {
    Item* it = G->catalog.get(key); useOne(key); bool heal = it->kind == "heal"; int power = it->power;
    startAnim(heal ? "heal" : "mana", {}, -1, .7f, string("* PRIMO drinks ") + (heal ? "a POTION..." : "an ETHER..."), [heal, power]() {
        Player& p = G->p; sfx("heal");
        if (heal) { int b4 = p.hp; p.hp = min(p.maxHp, p.hp + power); battle->nums.push_back({160, 186, "+" + to_string(p.hp - b4), 0, hx(0x7df27d)}); bsay("* PRIMO drinks a POTION.\n* Recovered " + to_string(p.hp - b4) + " HP!", nextTurn); }
        else { int b4 = p.mana; p.mana = min(p.maxMana, p.mana + power); bsay("* PRIMO drinks an ETHER.\n* Recovered " + to_string(p.mana - b4) + " MP!", nextTurn); }
    });
}
static void endBattle() { battle.reset(); scene = "world"; bool bossHere = room()->id == "throne" && !alive().empty(); playMusic(bossHere ? &musicBoss : &musicDungeon); }
static void doRun() {
    if (roll(1, 100) <= 60) { sfx("back"); addLog("Ran away from the " + room()->name); bsay("* PRIMO escapes!", []() { endBattle(); back(); }); }
    else bsay("* PRIMO tries to run...\n* ...but the way is cut off!", nextTurn);
}
static void winBattle() {
    Room* r = room(); int xp = 0; bool drops = false; vector<string> pages;
    for (Monster* m : battle->foes) { xp += m->xp; if (!m->drop.empty()) { view().items.pushBack({m->drop, m->x, m->y}); drops = true; } addLog("Defeated " + theName(*m, false)); }
    (void)r; playMusic(nullptr); sfx("win");
    pages.push_back("* YOU WON!\n* PRIMO earned " + to_string(xp) + " XP.");
    Player& p = G->p; p.xp += xp;
    while (p.xp >= p.level * 20) { p.xp -= p.level * 20; p.level++; p.maxHp += 10; p.maxMana += 3; p.atk += 2; p.speed++; p.sp++; p.hp = p.maxHp; p.mana = p.maxMana;
        pages.push_back("* PRIMO reached LV " + to_string(p.level) + "!\n* HP+10 MP+3 ATK+2 SPD+1\n* +1 skill point. Fully healed!"); addLog("Reached level " + to_string(p.level)); }
    if (drops) pages.push_back("* Something dropped on the floor!");
    auto idx = make_shared<size_t>(0); auto next = make_shared<function<void()>>();
    *next = [pages, idx, next]() {
        if (*idx < pages.size()) { if (pages[*idx].find("reached LV") != string::npos) sfx("level"); bsay(pages[(*idx)++], *next, 1.6f); }
        else { room()->monsters.clear(); endBattle(); if (G->p.sp > 0 && G->p.level > 1) say({"* Tip: you have a skill point! Press C, go to SKILLS and learn something new."}); }
    };
    (*next)();
}
static void loseBattle(Monster* m) {
    addLog("Defeated by " + theName(*m, false)); G->killer = theUpper(*m); playMusic(nullptr); sfx("lose");
    battle->phase = "dead"; battle->wait = .9f; battle->then = []() { battle.reset(); scene = "gameover"; };
}
struct BOpt { string label, right; bool ok; Skill* s; string key; Monster* m; };
static vector<BOpt> battleOptions() {
    vector<BOpt> o; Battle& b = *battle; Player& p = G->p;
    if (b.sub == "skill") for (Skill* s : p.skills.learnedSkills()) o.push_back({upperName(s->name), to_string(s->manaCost) + "MP", p.mana >= s->manaCost, s, "", nullptr});
    if (b.sub == "item") for (string k : {"potion", "ether"}) { int n = p.inv.get(k) ? *p.inv.get(k) : 0;
        o.push_back({itemName(k), "x" + to_string(n), n > 0 && (k == "potion" ? p.hp < p.maxHp : p.mana < p.maxMana), nullptr, k, nullptr}); }
    if (b.sub == "target") for (Monster* m : livingFoes()) o.push_back({fullName(*m), to_string(m->hp) + "HP", true, nullptr, "", m});
    return o;
}
static void chooseMain(int i) {
    Battle& b = *battle; b.sel = i; sfx("ok");
    if (i == 0) { auto lf = livingFoes(); if (lf.size() == 1) return doAttack(lf[0]); b.pendingKind = "attack"; b.sub = "target"; b.subSel = min(b.target, (int)lf.size() - 1); }
    if (i == 1) { if (G->p.skills.learnedSkills().empty()) { sfx("bump"); bsay("* PRIMO hasn't learned any skills yet.\n* (Press C outside battle > SKILLS)", []() { battle->phase = "menu"; }, 1.4f); return; } b.sub = "skill"; b.subSel = 0; }
    if (i == 2) { b.sub = "item"; b.subSel = 0; }
    if (i == 3) doRun();
}
static void chooseSub(int i) {
    Battle& b = *battle; auto opts = battleOptions(); if (i < 0 || i >= (int)opts.size()) return;
    BOpt o = opts[i]; if (!o.ok) { sfx("bump"); return; } sfx("ok"); b.subSel = i;
    if (b.sub == "item") { b.sub = ""; return doItem(o.key); }
    if (b.sub == "skill") { auto lf = livingFoes(); if (o.s->hitsAll || lf.size() == 1) { b.sub = ""; return doSkill(o.s, lf[0]); } b.pendingKind = "skill"; b.pendingSkill = o.s; b.sub = "target"; b.subSel = b.target; return; }
    if (b.sub == "target") { b.target = i; b.sub = ""; if (b.pendingKind == "attack") doAttack(o.m); else doSkill(b.pendingSkill, o.m); }
}

// --------------------------------------------------------------------
//  Input. pressed(k) is true on the frame a key goes down; the test
//  harness (CRYPT_TEST builds only) can inject key presses too.
// --------------------------------------------------------------------
static vector<int> injected; static int injectedHold = 0;
static bool pressed(int k) {
    for (int x : injected) if (x == k) return true;
    return IsKeyPressed(k) || ((k == KEY_UP || k == KEY_DOWN || k == KEY_LEFT || k == KEY_RIGHT) && IsKeyPressedRepeat(k) && scene != "world");
}
static bool down(int k) { return IsKeyDown(k) || injectedHold == k; }
static bool anyOf(initializer_list<int> ks) { for (int k : ks) if (pressed(k)) return true; return false; }
static bool okKey()   { return anyOf({KEY_Z, KEY_ENTER, KEY_SPACE}); }
static bool backKey() { return anyOf({KEY_X, KEY_ESCAPE, KEY_BACKSPACE}); }
static int numberKey() { for (int i = 1; i <= 9; i++) if (pressed(KEY_ONE + i - 1) || pressed(KEY_KP_1 + i - 1)) return i; return 0; }

static void dialogInput() {
    Dialog& d = *dialog; size_t full = d.pages[d.i].size();
    for (auto& o : d.opts) if (pressed(o.key)) { sfx("ok"); auto f = o.fn; dialog.reset(); f(); return; }   // hotkeys work on any page
    bool last = d.i == d.pages.size() - 1;
    if ((okKey() || backKey()) && d.shown < full) { d.shown = (float)full; return; }
    if (last && !d.opts.empty()) {
        if (pressed(KEY_LEFT) || pressed(KEY_UP)) { d.sel = (d.sel + (int)d.opts.size() - 1) % (int)d.opts.size(); sfx("move"); }
        if (pressed(KEY_RIGHT) || pressed(KEY_DOWN)) { d.sel = (d.sel + 1) % (int)d.opts.size(); sfx("move"); }
        if (okKey()) { sfx("ok"); auto f = d.opts[d.sel].fn; dialog.reset(); f(); }
        return;
    }
    if (okKey() || backKey()) { sfx("blip"); if (!last) { d.i++; d.shown = 0; } else { auto f = d.onDone; dialog.reset(); if (f) f(); } }
}

static const char* TABS[] = {"STATS", "ITEMS", "SKILLS", "MAP", "LOOT", "DATA", "SOUND"};
const int NTABS = 7;
struct SkillRow { Skill* s; int depth; };
static void skillRows(Skill* s, int depth, vector<SkillRow>& out) { for (Skill* c = s->firstChild; c; c = c->nextSibling) { out.push_back({c, depth}); skillRows(c, depth + 1, out); } }
static int menuCount() {
    if (menuTab == 1) return (int)G->p.inv.keys().size();
    if (menuTab == 2) { vector<SkillRow> r; skillRows(G->p.skills.getRoot(), 0, r); return (int)r.size(); }
    if (menuTab == 6) return 2;
    return 0;
}
static void menuInput() {
    if (pressed(KEY_C) || backKey()) { sfx("back"); menuOpen = false; return; }
    if (pressed(KEY_LEFT) || pressed(KEY_A)) { menuTab = (menuTab + NTABS - 1) % NTABS; menuSel = 0; sfx("move"); return; }
    if (pressed(KEY_RIGHT) || pressed(KEY_D)) { menuTab = (menuTab + 1) % NTABS; menuSel = 0; sfx("move"); return; }
    int n = menuCount(); if (!n) return;
    if (pressed(KEY_UP) || pressed(KEY_W)) { menuSel = (menuSel + n - 1) % n; sfx("move"); }
    if (pressed(KEY_DOWN) || pressed(KEY_S)) { menuSel = (menuSel + 1) % n; sfx("move"); }
    if (okKey()) {
        Player& p = G->p;
        if (menuTab == 1) { string k = p.inv.keys()[menuSel]; Item* it = G->catalog.get(k);
            if (it->kind == "heal" && p.hp < p.maxHp) { p.hp = min(p.maxHp, p.hp + it->power); useOne(k); sfx("heal"); }
            else if (it->kind == "mana" && p.mana < p.maxMana) { p.mana = min(p.maxMana, p.mana + it->power); useOne(k); sfx("heal"); }
            else if (it->kind == "weapon" && p.wkey != k) { p.wb = it->power; p.weapon = itemName(k); p.wkey = k; sfx("ok"); }
            else sfx("bump");
            menuSel = max(0, min(menuSel, menuCount() - 1)); }
        if (menuTab == 6) { if (menuSel == 0) toggleMusic(); else toggleSfx(); }
        if (menuTab == 2) { vector<SkillRow> rows; skillRows(p.skills.getRoot(), 0, rows); Skill* s = rows[menuSel].s;
            if (!s->learned && s->parent->learned && p.sp > 0) { s->learned = true; p.sp--; addLog("Learned " + s->name); sfx("level"); } else sfx("bump"); }
    }
}
static void battleInput() {
    Battle& b = *battle; if (b.phase == "dead") return;
    if (b.phase == "msg") { if (okKey() || backKey()) { if (b.shown < b.text.size()) b.shown = (float)b.text.size(); else if (b.then) { auto f = b.then; b.then = nullptr; f(); } } return; }
    if (b.phase != "menu") return;
    const int hot[4] = {KEY_F, KEY_S, KEY_I, KEY_R};
    if (!b.sub.empty()) {
        auto opts = battleOptions(); int n = (int)opts.size();
        if (int k = numberKey()) return chooseSub(k - 1);
        if (pressed(KEY_UP)) { b.subSel = (b.subSel + n - 1) % max(1, n); sfx("move"); }
        else if (pressed(KEY_DOWN)) { b.subSel = (b.subSel + 1) % max(1, n); sfx("move"); }
        else if (okKey()) chooseSub(b.subSel);
        else if (backKey()) { sfx("back"); b.sub = ""; }
        else for (int i = 0; i < 4; i++) if (pressed(hot[i])) { b.sub = ""; chooseMain(i); break; }
        return;
    }
    for (int i = 0; i < 4; i++) if (pressed(hot[i])) return chooseMain(i);
    if (pressed(KEY_LEFT)) { b.sel = (b.sel + 3) % 4; sfx("move"); }
    else if (pressed(KEY_RIGHT)) { b.sel = (b.sel + 1) % 4; sfx("move"); }
    else if (okKey()) chooseMain(b.sel);
}

static const vector<string> STORY = {
    "* Long ago, BRANDON THE KING ruled from a throne beneath the old castle. Then he made a deal with a curse...",
    "* Now he is the (rather short) Lich King of this crypt. His loyal, slightly round kingsguard SAMUEL guards his door...",
    "* ...together with FRANCE, the Prince of Darkness, who thinks he is the coolest person in the whole crypt.",
    "* Last night, a young adventurer named PRIMO went exploring where they shouldn't have...",
    "* ...and woke up on the cold floor of a prison cell. The only way out is through Brandon's throne." };
struct GuidePage { string title; vector<string> lines; };
static const vector<GuidePage> GUIDE = {
    {"THE GOAL", {"Help PRIMO escape the crypt!", "", "1. Explore the rooms.", "2. Find the IRON KEY (hidden somewhere below).", "3. Unlock the THRONE ROOM and defeat BRANDON THE KING.", "4. Walk north through the DUNGEON GATE."}},
    {"EXPLORING", {"ARROWS / WASD  walk", "Doorways and stairs lead to the next room.", "Walk over items to pick them up.", "Z  check what PRIMO faces (or look around)", "B  go back to the room you came from", "C  open the menu", "H  this guide     M  music on/off"}},
    {"MONSTERS", {"Monsters guard some rooms.", "When you walk in, choose:", "    [F] FIGHT   or   [B] GO BACK", "", "Doors stay barred until the room's monsters are beaten, so you can't sneak past them."}},
    {"BATTLE TURNS", {"Every round, each fighter rolls INITIATIVE:", "    SPEED + a dice roll (0-3)", "The fastest goes first. The order is shown at the top of the battle screen.", "", "Goblins are quick (SPD 7), so is FRANCE (SPD 6). Samuel is slow (SPD 2). PRIMO starts at SPD 5."}},
    {"YOUR TURN", {"[F] FIGHT   basic attack", "[S] SKILL   spells and moves, cost MP", "[I] ITEM    POTION (HP) or ETHER (MP)", "[R] RUN     60% chance to escape", "", "1-9 picks a target or option.", "Z confirms, X goes back."}},
    {"GETTING STRONGER", {"Winning gives XP. Each level:", "    +10 HP  +3 MP  +2 ATK  +1 SPD", "    +1 skill point and a full heal", "Learn skills in C > SKILLS. A skill needs its parent first (FIREBALL before METEOR).", "Better weapons equip themselves. The SHRINE heals once."}} };

static void startWorld() {
    scene = "world"; playMusic(&musicDungeon);
    say({"* " + room()->desc, "* Use the ARROW KEYS or WASD to walk. Walk through the doorway to leave.", "* Z checks things, C opens your menu, and H opens the guide any time."});
}

// --------------------------------------------------------------------
//  Per-frame update
// --------------------------------------------------------------------
static void update(float dt) {
    clockT += dt; shakeT = max(0.0f, shakeT - dt);
    toastT = max(0.0f, toastT - dt);
    if (pressed(KEY_M)) toggleMusic();
    if (fadeDir == 1) { fade += dt * 6; if (fade >= 1) { fade = 1; fadeDir = -1; auto f = fadeMid; fadeMid = nullptr; if (f) f(); } return; }
    if (fadeDir == -1) { fade -= dt * 6; if (fade <= 0) { fade = 0; fadeDir = 0; auto f = fadeEnd; fadeEnd = nullptr; if (f) f(); } return; }

    if ((scene == "title" || scene == "story") && musicNow != &musicDungeon) playMusic(&musicDungeon);
    if (scene == "title") {
        if (pressed(KEY_UP) || pressed(KEY_W)) { titleSel = (titleSel + 3) % 4; sfx("move"); }
        if (pressed(KEY_DOWN) || pressed(KEY_S)) { titleSel = (titleSel + 1) % 4; sfx("move"); }
        if (okKey()) { sfx("ok");
            if (titleSel == 0) { if (!G) newGame((unsigned)time(nullptr)); scene = "story"; storyPage = 0; storyShown = 0; }
            if (titleSel == 1) { guidePage = 0; guideReturn = "title"; scene = "guide"; }
            if (titleSel == 2) toggleMusic();
            if (titleSel == 3) toggleSfx(); }
        return;
    }
    if (scene == "story") {
        storyShown = min((float)STORY[storyPage].size(), storyShown + dt * 30);
        if (backKey()) return startWorld();
        if (okKey()) { if (storyShown < STORY[storyPage].size()) storyShown = (float)STORY[storyPage].size(); else if (++storyPage >= (int)STORY.size()) startWorld(); else storyShown = 0; }
        return;
    }
    if (scene == "guide") {
        if (pressed(KEY_RIGHT) || okKey()) { if (guidePage < (int)GUIDE.size() - 1) { guidePage++; sfx("move"); } else if (!pressed(KEY_RIGHT)) { scene = guideReturn; sfx("back"); } }
        else if (pressed(KEY_LEFT)) { if (guidePage > 0) { guidePage--; sfx("move"); } }
        else if (backKey() || pressed(KEY_H)) { scene = guideReturn; sfx("back"); }
        return;
    }
    if (scene == "gameover" || scene == "victory") { if (okKey()) { G.reset(); playMusic(nullptr); scene = "title"; titleSel = 0; } return; }
    if (scene == "battle") {
        Battle& b = *battle;
        b.swirl = max(0.0f, b.swirl - dt * 2.2f); b.flashP = max(0.0f, b.flashP - dt);
        for (float& f : b.flash) f = max(0.0f, f - dt);
        for (auto& n : b.nums) n.t += dt;
        b.nums.erase(remove_if(b.nums.begin(), b.nums.end(), [](const FloatNum& n) { return n.t > 1; }), b.nums.end());
        if (b.phase == "anim") { b.animT += dt; if (b.animT >= b.animDur) { b.phase = "after"; auto f = b.animEnd; b.animEnd = nullptr; if (f) f(); return; } }
        if (b.phase == "msg") { int before = (int)b.shown; b.shown = min((float)b.text.size(), b.shown + dt * 45); if ((int)b.shown != before && (int)b.shown % 3 == 0) sfx("blip"); }
        if ((b.phase == "msg" && b.shown >= b.text.size()) || b.phase == "dead") { if (b.then) { b.wait -= dt; if (b.wait <= 0) { auto f = b.then; b.then = nullptr; f(); return; } } }
        battleInput(); return;
    }
    // ---- world ----
    if (menuOpen) return menuInput();
    if (dialog) { Dialog& d = *dialog; int b4 = (int)d.shown; d.shown = min((float)d.pages[d.i].size(), d.shown + dt * 45); if ((int)d.shown != b4 && b4 % 3 == 0) sfx("blip"); dialogInput(); return; }
    Player& p = G->p;
    if (p.moving) { p.t += dt / .14f; if (p.t >= 1) { p.x = p.tx; p.y = p.ty; p.moving = false; p.step ^= 1; arrive(); } return; }
    if (okKey()) return inspect();
    if (pressed(KEY_C)) { menuOpen = true; menuTab = 0; menuSel = 0; sfx("ok"); return; }
    if (pressed(KEY_B)) return back();
    if (pressed(KEY_H)) { guidePage = 0; guideReturn = "world"; scene = "guide"; sfx("ok"); return; }
    if (down(KEY_UP) || down(KEY_W)) tryStep("north"); else if (down(KEY_DOWN) || down(KEY_S)) tryStep("south");
    else if (down(KEY_LEFT) || down(KEY_A)) tryStep("west"); else if (down(KEY_RIGHT) || down(KEY_D)) tryStep("east");
}

// --------------------------------------------------------------------
//  Drawing
// --------------------------------------------------------------------
static void drawTex(Texture2D& t, float x, float y, float scale = 1, bool flip = false, Color tint = WHITE) {
    Rectangle src = {0, 0, (float)(flip ? -t.width : t.width), (float)t.height};
    DrawTexturePro(t, src, {x, y, t.width * scale, t.height * scale}, {0, 0}, 0, tint);
}
static string tileName(char c, int x, int y) {
    switch (c) {
        case '.': return (x * 7 + y * 13) % 5 ? "floor" : "floor2"; case 'W': return "wall"; case 'F': return "face"; case 'm': return "carpet";
        case 'U': return "stairsU"; case 'V': return "stairsD"; case 'b': return "bed"; case 'r': return "rack"; case 'c': return "coffin";
        case 'k': return "skulls"; case 'o': return "bones"; case 'g': return "gold"; case 's': return "shelf"; case 'd': return "desk";
        case 'p': return "pool"; case 'T': return "throne"; case 'f': return "brazier"; case '=': return "bars";
    }
    return "floor";
}
static void drawDialogBox() {
    Dialog& d = *dialog; int y = 160; box(8, y, 304, 72);
    string shown = d.pages[d.i].substr(0, (size_t)d.shown);
    auto lines = wrap(shown, 284); for (size_t i = 0; i < lines.size() && i < 4; i++) txt(lines[i], 18, y + 10 + (int)i * 13);
    bool done = d.shown >= d.pages[d.i].size();
    if (done && !d.opts.empty() && d.i == d.pages.size() - 1) {
        int x = 18; for (size_t i = 0; i < d.opts.size(); i++) { bool sel = (int)i == d.sel; if (sel) heart(x, y + 56);
            txt(d.opts[i].label, x + 12, y + 55, sel ? YEL : WHITE_); x += 12 + MeasureText(d.opts[i].label.c_str(), 10) + 26; }
    } else if (done && ((int)(clockT * 3)) % 2) txt("v", 296, y + 58);
}
static void drawHud() {
    Player& p = G->p; int y = ROWS * T; DrawRectangle(0, y, W, H - y, BLACK);
    txt("PRIMO", 6, y + 5); txt("LV " + to_string(p.level), 50, y + 5);
    txt("HP", 90, y + 5); bar(106, y + 6, 50, 7, p.hp, p.maxHp, YEL, hx(0xb11d1d)); txt(to_string(p.hp) + "/" + to_string(p.maxHp), 160, y + 5);
    txt("MP", 222, y + 5); bar(238, y + 6, 32, 7, p.mana, p.maxMana, hx(0x5f93e3), hx(0x1d2a4a)); txt(to_string(p.mana), 274, y + 5);
    txt(room()->name, 6, y + 18, GOLDC); txt("C:MENU H:HELP M:MUSIC", 314, y + 18, DIM, 10, 2);
}
static void drawWorld() {
    Room* r = room(); RoomView& v = view(); Player& p = G->p;
    ClearBackground(BLACK);
    int sx = shakeT > 0 ? roll(-2, 2) : 0, sy = shakeT > 0 ? roll(-2, 2) : 0;
    bool foes = !alive().empty(); int backTo = G->trail.empty() ? -1 : G->trail.top();
    for (int y = 0; y < ROWS; y++) for (int x = 0; x < COLS; x++) {
        char c = v.grid[y][x]; string name;
        if (c == 'D') {
            string dir = doorDirAt(x, y); Edge* e = r->exits.find([&](const Edge& q) { return q.dir == dir; });
            Room* dest = e ? G->d.rooms[e->to] : nullptr;
            name = dest && dest->locked ? "locked" : (foes && !(e && e->to == backTo)) ? "barred" : (r->id == "throne" && dir == "north" ? "moon" : "door");
        } else name = tileName(c, x, y);
        if (string("brckogdf=").find(c) != string::npos) drawTex(tex(TILES, "floor"), x * T + sx, y * T + sy);
        drawTex(tex(TILES, name), x * T + sx, y * T + sy);
    }
    if (r->id != "gate") for (int x : {4, 15}) { if (v.grid[1][x] != 'F') continue; bool fl = sin(clockT * 12 + x) > 0;
        DrawCircle(x * T + 8 + sx, 22 + sy, 26, hx(0xffaa50, 20)); DrawRectangle(x * T + 7 + sx, 22 + sy, 2, 6, hx(0x6b4a2e));
        DrawRectangle(x * T + 6 + sx, (fl ? 15 : 16) + sy, 4, fl ? 7 : 6, hx(0xffb347)); DrawRectangle(x * T + 7 + sx, 18 + sy, 2, 3, hx(0xfff1b8)); }
    for (int y = 0; y < ROWS; y++) for (int x = 0; x < COLS; x++) {
        char c = v.grid[y][x];
        if (c == 'p' && !r->shrineUsed) DrawRectangle(x * T + 4 + sx, y * T + 4 + (int)lround(sin(clockT * 3 + y) * 2) + sy, 8, 2, hx(0xbef0ff, (unsigned char)(80 + 50 * sin(clockT * 4 + x))));
        if (c == 'f') { bool f = sin(clockT * 10 + x) > 0; DrawRectangle(x * T + 5 + sx, y * T + (f ? 1 : 2) + sy, 6, f ? 8 : 7, hx(0x7df2a6)); DrawRectangle(x * T + 7 + sx, y * T + 4 + sy, 2, 4, hx(0xe6fff0)); }
    }
    for (auto* n = v.items.begin(); n; n = n->next) { auto& it = n->data; int bob = (int)lround(sin(clockT * 4 + it.x) * 1.5);
        DrawRectangle(it.x * T + 4 + sx, it.y * T + 13 + sy, 8, 2, hx(0, 90)); drawTex(tex(ITEMART, it.key), it.x * T + 2 + sx, it.y * T + 1 + bob + sy); }
    // actors sorted by y so the lower one is drawn in front
    float py = p.moving ? p.y + (p.ty - p.y) * p.t : (float)p.y, px = p.moving ? p.x + (p.tx - p.x) * p.t : (float)p.x;
    auto drawHero = [&]() { int dir = p.face == "south" ? 0 : p.face == "north" ? 1 : 2; int fr = p.moving ? (((int)(p.t * 2)) + p.step) % 2 : 0;
        DrawRectangle((int)(px * T) + 3 + sx, (int)(py * T) + 13 + sy, 10, 3, hx(0, 100)); drawTex(HERO[dir][fr], px * T + sx, py * T - 2 + sy, 1, p.face == "west"); };
    bool heroDrawn = false;
    vector<Monster*> ms = alive(); sort(ms.begin(), ms.end(), [](Monster* a, Monster* b) { return a->y < b->y; });
    for (Monster* m : ms) {
        if (!heroDrawn && py < m->y) { drawHero(); heroDrawn = true; }
        int bob = (int)lround(sin(clockT * 3 + m->x) * 1.5);
        DrawRectangle(m->x * T - 4 + sx, m->y * T + 13 + sy, 24, 3, hx(0, 100)); drawTex(tex(MONART, m->kind), m->x * T - 8 + sx, m->y * T - 16 + bob + sy);
    }
    if (!heroDrawn) drawHero();
    if (r->id == "shrine" || r->id == "gate") DrawRectangle(0, 0, W, ROWS * T, hx(0x78aaff, 18));
    if (r->id == "throne") DrawRectangle(0, 0, W, ROWS * T, hx(0x50ffa0, (unsigned char)(12 + 8 * sin(clockT * 2))));
    if (dialog) { DrawRectangle(0, ROWS * T, W, H - ROWS * T, BLACK); drawDialogBox(); } else drawHud();
}
// --------------------------------------------------------------------
//  Battle animations (drawn from simple shapes; p goes 0 -> 1)
// --------------------------------------------------------------------
static const float PI_F = 3.14159265f;
static float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static Vector2 foeCenter(int i) { return {(float)foeX(i), 60.f}; }
static void burst(Vector2 c, float r, float fadeOut, Color outer, Color inner) {
    DrawCircleV(c, r, Fade(outer, fadeOut)); DrawCircleV(c, r * .6f, Fade(inner, fadeOut));
    for (int k = 0; k < 8; k++) { float ang = k * PI_F / 4; DrawLineEx({c.x + cosf(ang) * r * .7f, c.y + sinf(ang) * r * .7f}, {c.x + cosf(ang) * r * 1.3f, c.y + sinf(ang) * r * 1.3f}, 2, Fade(inner, fadeOut)); }
}
static void drawAnim(const Battle& b) {
    float p = max(0.f, min(1.f, b.animT / b.animDur)); const string& a = b.anim;
    for (int i : b.animTargets) {
        Vector2 c = foeCenter(i);
        if (a == "slash" || a == "power") {
            float k = min(1.f, p / .55f), al = p < .55f ? 1.f : 1 - (p - .55f) / .45f; Color col = a == "power" ? hx(0xffd25e) : WHITE_; float th = a == "power" ? 6 : 3;
            DrawLineEx({c.x - 32, c.y - 32}, {c.x - 32 + 64 * k, c.y - 32 + 64 * k}, th, Fade(col, al));
            if (a == "power") { DrawLineEx({c.x + 32, c.y - 32}, {c.x + 32 - 64 * k, c.y - 32 + 64 * k}, th, Fade(col, al)); if (p > .5f) burst(c, 10 + 20 * (p - .5f), al, hx(0xff9a3d), hx(0xfff1b8)); }
        }
        if (a == "fireball") {
            Vector2 from = {160, 205};
            if (p < .65f) { float q = p / .65f;
                for (int t = 4; t >= 0; t--) { float qq = max(0.f, q - t * .05f); Vector2 pos = {lerpf(from.x, c.x, qq), lerpf(from.y, c.y, qq) - sinf(qq * PI_F) * 30};
                    DrawCircleV(pos, 7.f - t, t ? Fade(hx(0xff5b2b), .25f * (5 - t)) : hx(0xff7b2b)); }
                Vector2 pos = {lerpf(from.x, c.x, q), lerpf(from.y, c.y, q) - sinf(q * PI_F) * 30}; DrawCircleV(pos, 4, hx(0xffe14d));
            } else { float e = (p - .65f) / .35f; burst(c, 8 + 30 * e, 1 - e, hx(0xff5b2b), hx(0xffe14d)); }
        }
        if (a == "meteor") {
            Vector2 from = {c.x - 150, -30};
            if (p < .6f) { float q = p / .6f; Vector2 pos = {lerpf(from.x, c.x, q), lerpf(from.y, c.y, q)};
                for (int t = 1; t <= 6; t++) { float qq = max(0.f, q - t * .04f); DrawCircleV({lerpf(from.x, c.x, qq), lerpf(from.y, c.y, qq)}, 11.f - t, Fade(t % 2 ? hx(0xff5b2b) : hx(0xffb347), .7f - t * .1f)); }
                DrawCircleV(pos, 11, hx(0x5a3a2a)); DrawCircleV({pos.x - 3, pos.y - 3}, 6, hx(0x8a6a3a)); DrawCircleV({pos.x + 4, pos.y + 2}, 2, hx(0x3a2418));
            } else { float e = (p - .6f) / .4f; burst(c, 14 + 60 * e, 1 - e, hx(0xd6352b), hx(0xffd25e));
                if (e < .15f) DrawRectangle(0, 0, W, H, Fade(WHITE_, .6f * (1 - e / .15f))); }
        }
        if (a == "cleave") { float k = min(1.f, p / .55f), al = p < .55f ? 1.f : 1 - (p - .55f) / .45f;
            DrawLineEx({10, 62}, {10 + 300 * k, 50}, 12, Fade(hx(0x9fd0ff), al * .35f)); DrawLineEx({10, 62}, {10 + 300 * k, 50}, 4, Fade(WHITE_, al)); }
        if (a == "backstab") for (int j = 0; j < 3; j++) { if (p < j * .25f) continue; float al = 1 - min(1.f, (p - j * .25f) / .5f);
            DrawLineEx({c.x + 40 - j * 4, c.y - 22 + j * 16}, {c.x + 6, c.y - 14 + j * 16}, 4, Fade(hx(0xb07cff), al)); DrawCircleV({c.x + 6, c.y - 14 + j * 16}, 3, Fade(WHITE_, al)); }
        if (a == "shadow") {
            if (p < .45f) { float q = p / .45f; for (int k = 0; k < 6; k++) { float ang = k * PI_F / 3 + q * 4; float r = 50 * (1 - q);
                DrawCircleV({c.x + cosf(ang) * r, c.y + sinf(ang) * r}, 8, Fade(hx(0x1a1020), .85f)); } }
            else { float e = (p - .45f) / .55f, k = min(1.f, e / .4f), al = e < .4f ? 1.f : 1 - (e - .4f) / .6f;
                DrawLineEx({c.x - 34, c.y - 34}, {c.x - 34 + 68 * k, c.y - 34 + 68 * k}, 5, Fade(hx(0xb07cff), al));
                DrawLineEx({c.x + 34, c.y - 34}, {c.x + 34 - 68 * k, c.y - 34 + 68 * k}, 5, Fade(hx(0xb07cff), al)); }
        }
    }
    if (a == "heal" || a == "mana") { Color col = a == "heal" ? hx(0x7df27d) : hx(0x8fc0ff);
        for (int j = 0; j < 12; j++) { float x = 30 + j * 23 + sinf(j * 1.7f + p * 6) * 4, y = 205 - p * 70 - (j % 3) * 10; float al = 1 - p;
            DrawRectangle((int)x - 1, (int)y - 3, 3, 7, Fade(col, al)); DrawRectangle((int)x - 3, (int)y - 1, 7, 3, Fade(col, al)); } }
    if (b.animFrom >= 0) { Vector2 c = foeCenter(b.animFrom);
        if (a == "lunge" && p > .45f) { float al = 1 - (p - .45f) / .55f; for (int j = 0; j < 3; j++) DrawLineEx({120.f + j * 30, 150}, {150.f + j * 30, 192}, 4, Fade(hx(0xff3b3b), al)); }
        if (a == "slam" && p > .8f) { float e = (p - .8f) / .2f; for (int r = 0; r < 3; r++) DrawRing({160, 128}, 10 + 140 * e - r * 18, 13 + 140 * e - r * 18, 0, 360, 48, Fade(hx(0xffd25e), (1 - e) * .8f)); }
        if (a == "darkblade") {
            if (p > .25f && p < .75f) { float q = (p - .25f) / .5f; Vector2 pos = {lerpf(c.x, 160, q), lerpf(c.y, 175, q)};
                DrawRing(pos, 9, 13, 200 + q * 360, 340 + q * 360, 16, hx(0xb07cff)); DrawCircleV(pos, 4, Fade(hx(0x2a1838), .9f)); }
            if (p >= .75f) { float e = (p - .75f) / .25f; DrawLineEx({60, 140}, {60 + 200 * e, 195}, 5, Fade(hx(0xb07cff), 1 - e * .5f)); }
        }
    }
}

static void drawBattle() {
    Battle& b = *battle; Player& p = G->p; ClearBackground(BLACK);
    int sx = shakeT > 0 ? roll(-3, 3) : 0, sy = shakeT > 0 ? roll(-2, 2) : 0;
    for (int x = 0; x <= W; x += 20) DrawLine(x + sx, 14 + sy, x + sx, 116 + sy, hx(0x1b3a1f));
    for (int y = 14; y <= 116; y += 17) DrawLine(0, y + sy, W, y + sy, hx(0x1b3a1f));
    // turn order strip, straight from the heap
    DrawRectangle(0, 0, W, 13, BLACK); int x = 4; txt("R" + to_string(b.round), x, 2, GOLDC); x += 22;
    vector<Combatant> strip; if (b.phase != "msg" || b.round > 0) { if (b.heap) { strip.push_back(b.acting); for (auto& c : b.heap->inOrder()) strip.push_back(c); } }
    for (size_t i = 0; i < strip.size(); i++) { if (!strip[i].player && strip[i].m->hp <= 0) continue;
        string n = strip[i].player ? "PRIMO" : shortName(*strip[i].m); int w = MeasureText(n.c_str(), 10);
        if (x + w > W - 4) break;
        txt(n, x, 2, i == 0 ? YEL : strip[i].player ? WHITE_ : hx(0xff8a7a)); x += w + 4;
        if (i + 1 < strip.size() && x < W - 12) { txt(">", x, 2, GREY); x += 10; } }
    auto lf = livingFoes();
    for (size_t i = 0; i < b.foes.size(); i++) { Monster* m = b.foes[i]; if (m->hp <= 0) continue;
        int cx = foeX((int)i) + sx, bob = (int)lround(sin(clockT * 2.5 + i) * 2); bool fl = b.flash[i] > 0;
        if (b.phase == "anim" && b.animFrom == (int)i) { float p = b.animT / b.animDur;
            if (b.anim == "lunge" || b.anim == "darkblade") bob += (int)(sinf(min(1.f, p * 1.6f) * PI_F) * 18);              // lunge toward PRIMO
            if (b.anim == "slam") bob += p < .55f ? -(int)(46 * sinf(p / .55f * PI_F / 2)) : p < .8f ? -(int)(46 * (1 - (p - .55f) / .25f)) : 0; }  // jump, then crash down
        Color tint = fl && ((int)(clockT * 30)) % 2 ? Color{255, 255, 255, 70} : WHITE;
        drawTex(tex(MONART, m->kind), cx - 48 + (fl ? roll(-3, 3) : 0), 12 + bob + sy, 3, false, tint);
        bool sel = b.sub == "target" && b.subSel < (int)lf.size() && lf[b.subSel] == m; if (sel) heart(cx - 4, 4 + bob);
        txt(shortName(*m), cx, 110, sel ? YEL : WHITE_, 10, 1); bar(cx - 24, 121, 48, 4, m->hp, m->maxHp, hx(0x7df27d), hx(0x3a1418)); }
    box(8, 130, 304, 62);
    if (b.phase == "msg") { auto lines = wrap(b.text.substr(0, (size_t)b.shown), 284); for (size_t i = 0; i < lines.size() && i < 4; i++) txt(lines[i], 18, 137 + (int)i * 13); }
    else if (b.phase == "anim") txt(b.animCaption, 18, 137);
    else if (b.phase == "menu" && !b.sub.empty()) {
        auto opts = battleOptions(); txt(b.sub == "target" ? "Pick a target:" : b.sub == "skill" ? "Skills:" : "Items:", 18, 136, DIM);
        int n = (int)opts.size(), start = max(0, min(b.subSel - 2, max(0, n - 3)));
        for (int j = 0; j < 3 && start + j < n; j++) { int i = start + j, yy = 149 + j * 12; bool sel = i == b.subSel; if (sel) heart(18, yy + 1);
            txt(to_string(i + 1) + ". " + opts[i].label, 30, yy, !opts[i].ok ? GREY : sel ? YEL : WHITE_); txt(opts[i].right, 302, yy, opts[i].ok ? DIM : GREY, 10, 2); }
        if (n > 3) txt(to_string(start + 1) + "-" + to_string(min(start + 3, n)) + " of " + to_string(n) + "   (arrows or 1-" + to_string(n) + ")", 30, 182, GREY);
    } else if (b.phase == "menu") { txt("* PRIMO's turn. What will you do?", 18, 138); txt("Hotkeys:  F  S  I  R,  then 1-9", 18, 170, DIM); }
    txt("PRIMO", 10, 197, b.flashP > 0 ? hx(0xff5b5b) : WHITE_); txt("LV " + to_string(p.level), 52, 197);
    txt("HP", 96, 197); bar(112, 198, 54, 7, p.hp, p.maxHp, YEL, hx(0xb11d1d)); txt(to_string(p.hp) + "/" + to_string(p.maxHp), 170, 197);
    txt("MP", 236, 197); bar(252, 198, 24, 7, p.mana, p.maxMana, hx(0x5f93e3), hx(0x1d2a4a)); txt(to_string(p.mana), 280, 197);
    const char* labs[4] = {"FIGHT", "SKILL", "ITEM", "RUN"};
    for (int i = 0; i < 4; i++) { int bx = 8 + i * 77, by = 212; bool active = b.phase == "menu", sel = active && b.sub.empty() && b.sel == i;
        Color col = sel ? YEL : active ? EMBER : hx(0x5a3a2a); DrawRectangle(bx, by, 72, 22, col); DrawRectangle(bx + 2, by + 2, 68, 18, BLACK);
        if (sel) heart(bx + 6, by + 8); else DrawRectangle(bx + 6, by + 8, 7, 7, col);
        txt(labs[i], bx + 18, by + 7, col); DrawRectangle(bx + 18, by + 17, MeasureText(string(1, labs[i][0]).c_str(), 10), 1, col); }
    if (b.phase == "anim") drawAnim(b);
    for (auto& n : b.nums) txt(n.v, n.x, (int)(n.y - n.t * 22), n.c, 20, 1);
    if (b.swirl > 0) for (int i = 0; i < 12; i++) DrawRectangle(0, i * 20, (int)(W * b.swirl * (i % 2 ? 1 : .8f)), 20, BLACK);
}
static void drawMenu() {
    Player& p = G->p; DrawRectangle(0, 0, W, H, hx(0, 225)); box(6, 6, 308, 228);
    int x = 12; for (int i = 0; i < NTABS; i++) { bool on = i == menuTab; txt(TABS[i], x, 13, on ? YEL : DIM); int w = MeasureText(TABS[i], 10); if (on) DrawRectangle(x, 24, w, 1, YEL); x += w + 10; }
    DrawRectangle(12, 29, 296, 1, hx(0x333333));
    auto L = [](const string& s, int y, Color c = WHITE_, int xx = 18) { txt(s, xx, y, c); };
    if (menuTab == 0) {
        L("PRIMO", 38, YEL); L("LV " + to_string(p.level), 38, WHITE_, 120);
        L("HP", 56); bar(46, 57, 120, 7, p.hp, p.maxHp, YEL, hx(0xb11d1d)); L(to_string(p.hp) + "/" + to_string(p.maxHp), 56, WHITE_, 172);
        L("MP", 70); bar(46, 71, 120, 7, p.mana, p.maxMana, hx(0x5f93e3), hx(0x1d2a4a)); L(to_string(p.mana) + "/" + to_string(p.maxMana), 70, WHITE_, 172);
        L("XP", 84); bar(46, 85, 120, 7, p.xp, p.level * 20, GOLDC, hx(0x3a2f10)); L(to_string(p.xp) + "/" + to_string(p.level * 20), 84, WHITE_, 172);
        L("ATK " + to_string(p.attackPower()) + "  (base " + to_string(p.atk) + " + weapon " + to_string(p.wb) + ")", 104);
        L("SPD " + to_string(p.speed), 118); L("WEAPON  " + p.weapon, 132); L("SKILL POINTS  " + to_string(p.sp), 146, p.sp ? YEL : WHITE_);
        int seen = 0; for (Room* r : G->d.rooms) seen += r->visited; L("ROOMS " + to_string(seen) + "/" + to_string(G->d.rooms.size()) + "    TURNS " + to_string(G->turns), 164, DIM);
        drawTex(HERO[0][((int)(clockT * 2)) % 2], 248, 100, 3);
    }
    if (menuTab == 1) {
        auto keys = p.inv.keys(); if (keys.empty()) L("Your bag is empty.", 42, DIM);
        for (size_t i = 0; i < keys.size() && i < 8; i++) { int y = 38 + (int)i * 16; bool sel = (int)i == menuSel; if (sel) heart(16, y + 1);
            drawTex(tex(ITEMART, keys[i]), 28, y - 2); L(itemName(keys[i]), y, sel ? YEL : keys[i] == p.wkey ? hx(0x7df2a6) : WHITE_, 44); L("x" + to_string(*p.inv.get(keys[i])), y, DIM, 200); }
        if (!keys.empty()) { Item* it = G->catalog.get(keys[menuSel]); bool use = it->kind == "heal" || it->kind == "mana" || it->kind == "weapon";
            auto ls = wrap(it->desc + (use ? " Z to use." : ""), 280); for (size_t i = 0; i < ls.size(); i++) L(ls[i], 176 + (int)i * 11, DIM); }
        L("(hash table: " + to_string(p.inv.size()) + " keys, " + to_string(p.inv.buckets_()) + " buckets)", 204, GREY);
    }
    if (menuTab == 2) {
        L("Skill points: " + to_string(p.sp), 36, p.sp ? YEL : DIM); vector<SkillRow> rows; skillRows(p.skills.getRoot(), 0, rows);
        for (size_t i = 0; i < rows.size(); i++) { Skill* s = rows[i].s; int y = 52 + (int)i * 16; bool sel = (int)i == menuSel, can = !s->learned && s->parent->learned; if (sel) heart(16, y + 1);
            L(upperName(s->name), y, s->learned ? hx(0x7df2a6) : can ? (sel ? YEL : WHITE_) : GREY, 30 + rows[i].depth * 14);
            L(s->learned ? "LEARNED" : can ? "LEARN" : "LOCKED", y, s->learned ? hx(0x7df2a6) : can ? GOLDC : GREY, 236); }
        Skill* s = rows[menuSel].s;
        string info = s->desc + " " + to_string(s->damage) + " dmg, " + to_string(s->manaCost) + " MP" + (s->hitsAll ? ", hits all" : "") + "." +
                      (s->learned ? "" : s->parent->learned ? " Z to learn." : " Learn " + upperName(s->parent->name) + " first.");
        auto ls = wrap(info, 280); for (size_t i = 0; i < ls.size(); i++) L(ls[i], 154 + (int)i * 11, DIM);
        L("(general tree: first-child / next-sibling)", 204, GREY);
    }
    if (menuTab == 3) {
        vector<int> parent; vector<int> dist = G->d.bfs(G->cur, parent);
        auto cx = [](int c) { return 22 + c * 74; }; auto cy = [](int r) { return 40 + r * 27; };
        for (size_t i = 0; i < G->d.rooms.size(); i++) { Room* r = G->d.rooms[i]; for (auto* e = r->exits.begin(); e; e = e->next) { Room* o = G->d.rooms[e->data.to];
            if (e->data.to < (int)i || !r->visited || !o->visited) continue;
            DrawLineEx({(float)cx(G->views[i].mapX) + 24, (float)cy(G->views[i].mapY) + 8}, {(float)cx(G->views[e->data.to].mapX) + 24, (float)cy(G->views[e->data.to].mapY) + 8}, 3, hx(0x4a4458)); } }
        for (size_t i = 0; i < G->d.rooms.size(); i++) { Room* r = G->d.rooms[i]; if (!r->visited) continue; bool cur = (int)i == G->cur; int X = cx(G->views[i].mapX), Y = cy(G->views[i].mapY);
            DrawRectangle(X, Y, 48, 16, cur ? EMBER : !alive(r).empty() ? hx(0x6a1f1f) : hx(0x2c2a33)); DrawRectangleLines(X, Y, 48, 16, cur ? YEL : hx(0x8a8398));
            string lab = r->id.substr(0, 6); for (auto& ch : lab) ch = (char)toupper((unsigned char)ch); txt(lab, X + 24, Y + 3, WHITE_, 10, 1);
            if (!cur) txt(to_string(dist[i]), X + 47, Y - 10, GOLDC, 10, 2); }
        L("Numbers = steps away (BFS on the room graph)", 204, GREY);
    }
    if (menuTab == 4) {
        auto list = p.loot.highToLow(); if (list.empty()) L("Nothing found yet.", 42, DIM);
        for (size_t i = 0; i < list.size() && i < 10; i++) { L(to_string(i + 1) + ". " + list[i].first, 36 + (int)i * 14); L(to_string(list[i].second) + "g", 36 + (int)i * 14, GOLDC, 250); }
        L("TOTAL " + to_string(p.loot.total()) + "g", 182, YEL); L("(BST, reverse in-order walk, height " + to_string(p.loot.height()) + ")", 204, GREY);
    }
    if (menuTab == 5) {
        string st; for (int r : G->trail.toVector()) { if (st.size() > 24) break; st += G->d.rooms[r]->id + " "; }
        string ord; for (auto& s : G->lastOrder) ord += (ord.empty() ? "" : " > ") + s;
        L("GRAPH   " + to_string(G->d.rooms.size()) + " rooms, " + to_string(G->d.edgeCount()) + " doors (adjacency lists)", 38);
        L("STACK   trail, top first: " + (st.empty() ? string("empty") : st), 56);
        L("HEAP    last battle's turn order:", 74); auto ls = wrap(ord.empty() ? "no battles yet" : ord, 260); for (size_t i = 0; i < ls.size() && i < 2; i++) L(ls[i], 87 + (int)i * 12, DIM, 30);
        L("HASH    inventory: " + to_string(p.inv.size()) + " keys in " + to_string(p.inv.buckets_()) + " buckets", 116);
        L("TREE    skills learned: " + to_string(p.skills.learnedSkills().size()), 134);
        L("BST     loot finds: " + to_string(p.loot.size()), 152);
        L("LIST    adventure log: " + to_string(G->log.size()) + " entries", 170);
        L("QUEUE   BFS frontier (MAP tab)", 188);
    }
    if (menuTab == 6) {
        const string rows[2] = {string("MUSIC        ") + (musicOn ? "ON" : "OFF"), string("SOUND FX     ") + (sfxOn ? "ON" : "OFF")};
        for (int i = 0; i < 2; i++) { int y = 44 + i * 20; bool sel = i == menuSel; if (sel) heart(16, y + 1); L(rows[i], y, sel ? YEL : WHITE_, 30); }
        L("Z switches the selected one on or off.", 96, DIM); L("Shortcut: press M any time for music.", 110, DIM);
        L("Music: an original 8-bit piece in a calm,", 136, GREY); L("pentatonic style, made from code.", 148, GREY);
    }
    txt("<- -> tabs     Z use     C close", 160, 220, GREY, 10, 1);
}
static void drawTitle() {
    ClearBackground(hx(0x0a0810));
    for (int i = 0; i < 40; i++) DrawRectangle((i * 97) % W, (i * 53) % 110, 1, 1, sin(clockT * 2 + i) > .6 ? WHITE_ : GREY);
    for (int x = 0; x < W; x += T) { drawTex(tex(TILES, "face"), x, 150); drawTex(tex(TILES, "floor"), x, 166); drawTex(tex(TILES, "floor2"), x, 182); }
    for (int x : {40, 280}) { bool f = sin(clockT * 12 + x) > 0; DrawRectangle(x, 156, 2, 8, hx(0x6b4a2e)); DrawRectangle(x - 1, f ? 148 : 149, 4, f ? 8 : 7, hx(0xffb347)); }
    txt("CRYPT OF", 160, 20, DIM, 10, 1); txt("KINGMAKER", 162, 33, hx(0x3a1a5a), 30, 1); txt("KINGMAKER", 160, 31, hx(0x7df2a6), 30, 1);
    txt("BRANDON", 161, 61, hx(0x5a1a1a), 20, 1); txt("BRANDON", 160, 60, GOLDC, 20, 1);
    txt("an 8-bit adventure starring PRIMO", 160, 82, WHITE_, 10, 1);
    drawTex(HERO[0][((int)(clockT * 2)) % 2], 88, 110, 2); drawTex(tex(MONART, "brandon"), 160, 94, 2); drawTex(tex(MONART, "samuel"), 214, 102, 1.5f); drawTex(tex(MONART, "france"), 256, 102, 1.5f);
    const string opts[4] = {"NEW GAME", "HOW TO PLAY", string("MUSIC: ") + (musicOn ? "ON" : "OFF"), string("SOUND FX: ") + (sfxOn ? "ON" : "OFF")};
    for (int i = 0; i < 4; i++) { int y = 190 + i * 12; bool sel = i == titleSel; if (sel) heart(106, y + 1); txt(opts[i], 122, y, sel ? YEL : WHITE_); }
}
static void drawStory() {
    ClearBackground(BLACK); const string& s = STORY[storyPage];
    auto lines = wrap(s.substr(0, (size_t)storyShown), 270); for (size_t i = 0; i < lines.size(); i++) txt(lines[i], 24, 80 + (int)i * 15);
    if (storyShown >= s.size() && ((int)(clockT * 3)) % 2) txt("Z", 296, 214, DIM);
    txt("X: skip", 8, 226, hx(0x444444));
}
static void drawGuide() {
    ClearBackground(hx(0x05040a)); box(6, 6, 308, 228); const GuidePage& g = GUIDE[guidePage];
    txt("HOW TO PLAY  " + to_string(guidePage + 1) + "/" + to_string(GUIDE.size()), 160, 14, DIM, 10, 1); txt(g.title, 160, 30, YEL, 20, 1);
    int y = 60; for (auto& l : g.lines) for (auto& w : wrap(l, 280)) { txt(w, 18, y); y += 13; }
    if (guidePage == 3) { drawTex(tex(MONART, "france"), 236, 150, 1.5f); drawTex(tex(MONART, "samuel"), 268, 150, 1.5f); }
    if (guidePage == 4) { const char* labs[4] = {"FIGHT", "SKILL", "ITEM", "RUN"}; for (int i = 0; i < 4; i++) { DrawRectangle(18 + i * 72, 182, 66, 18, EMBER); DrawRectangle(20 + i * 72, 184, 62, 14, BLACK); txt(labs[i], 51 + i * 72, 187, EMBER, 10, 1); } }
    txt("<- ->  pages        X  close", 160, 216, GREY, 10, 1);
}
static void drawEnd(bool won) {
    Player& p = G->p; ClearBackground(won ? hx(0x0b1020) : BLACK);
    if (won) { for (int i = 0; i < 50; i++) DrawRectangle((i * 71) % W, (i * 37) % 120, 1, 1, sin(clockT * 3 + i) > .5 ? WHITE_ : hx(0x666677));
        DrawCircle(250, 40, 16, hx(0xdfe8ff)); DrawCircle(258, 36, 14, hx(0x0b1020));
        txt("YOU ESCAPED!", 160, 50, YEL, 20, 1); drawTex(HERO[0][((int)(clockT * 2)) % 2], 144, 76, 2); txt("PRIMO steps into the moonlight. Brandon is beaten!", 160, 116, WHITE_, 10, 1); }
    else { txt("GAME OVER", 160, 46, REDC, 30, 1); txt("PRIMO was defeated by " + G->killer + ".", 160, 92, WHITE_, 10, 1); txt("The crypt claims another hero...", 160, 108, DIM, 10, 1); }
    int seen = 0; for (Room* r : G->d.rooms) seen += r->visited;
    txt("LEVEL " + to_string(p.level) + "      TURNS " + to_string(G->turns), 160, 140, GOLDC, 10, 1);
    txt("ROOMS " + to_string(seen) + "/" + to_string(G->d.rooms.size()) + "      LOOT " + to_string(p.loot.total()) + "g", 160, 154, GOLDC, 10, 1);
    txt("BEST FIND: " + p.loot.best(), 160, 168, GOLDC, 10, 1);
    if (((int)(clockT * 2)) % 2) txt("PRESS Z TO PLAY AGAIN", 160, 204, WHITE_, 10, 1);
}
static void draw() {
    if (scene == "title") drawTitle(); else if (scene == "story") drawStory(); else if (scene == "guide") drawGuide();
    else if (scene == "world") { drawWorld(); if (menuOpen) drawMenu(); }
    else if (scene == "battle") drawBattle(); else if (scene == "gameover") drawEnd(false); else if (scene == "victory") drawEnd(true);
    if (fade > 0) DrawRectangle(0, 0, W, H, hx(0, (unsigned char)(255 * min(1.0f, fade))));
    if (toastT > 0) { int w = MeasureText(toastText.c_str(), 10) + 14, ty = (scene == "world" && menuOpen) ? 196 : 4;   // inside the menu box when it is open
        DrawRectangle(W - w - 12, ty, w, 16, Fade(BLACK, .85f)); DrawRectangleLines(W - w - 12, ty, w, 16, YEL); txt(toastText, W - w - 5, ty + 3, YEL); }
}

#ifdef CRYPT_TEST
#include "gui_testbot.inc"      // automated playthrough + screenshots, only in test builds
#endif

int main(int argc, char** argv) {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    InitWindow(W * 3, H * 3, "Crypt of Kingmaker Brandon - 8-bit (PRIMO)");
    SetExitKey(KEY_NULL);                        // Esc means "back", not "quit"
    SetTargetFPS(60);
    InitAudioDevice();
    makeArt(); makeSounds();
    RenderTexture2D screen = LoadRenderTexture(W, H);
    SetTextureFilter(screen.texture, TEXTURE_FILTER_POINT);
    unsigned seed = (unsigned)time(nullptr);
    for (int i = 1; i + 1 < argc; i++) if (string(argv[i]) == "--seed") seed = (unsigned)atoi(argv[i + 1]);
    newGame(seed);                               // a fresh game is ready when you pick NEW GAME
#ifdef CRYPT_TEST
    botInit(argc, argv, seed);
#endif
    while (!WindowShouldClose()) {
        float dt = min(GetFrameTime(), 0.05f);
#ifdef CRYPT_TEST
        if (!botStep()) break;
#endif
        update(dt);
        injected.clear();
        updateMusic();
        BeginTextureMode(screen); draw(); EndTextureMode();
        BeginDrawing(); ClearBackground(hx(0x0b0a0e));
        float scale = min((float)GetScreenWidth() / W, (float)GetScreenHeight() / H); if (scale >= 1) scale = floorf(scale);
        float dw = W * scale, dh = H * scale;
        DrawTexturePro(screen.texture, {0, 0, (float)W, -(float)H}, {(GetScreenWidth() - dw) / 2, (GetScreenHeight() - dh) / 2, dw, dh}, {0, 0}, 0, WHITE);
        EndDrawing();
#ifdef CRYPT_TEST
        botAfterFrame(screen);
#endif
    }
    UnloadRenderTexture(screen);
    if (audioOK) CloseAudioDevice();
    CloseWindow();
    return 0;
}
