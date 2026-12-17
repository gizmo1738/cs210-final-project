// ====================================================================
//  gui_testbot.inc - ONLY used when compiling with -DCRYPT_TEST.
//  A robot player that walks the dungeon with BFS, fights every
//  battle, learns skills, takes screenshots and reports the result.
//  Normal builds of the game do not include any of this.
// ====================================================================
#include <deque>
#include <cstdio>
static string botDir = "shots", botMode = "win"; static int botRuns = 0; static unsigned botSeed = 0; static int botFrame = 0, botWait = 0;
static deque<int> botKeys; static size_t botAct = 0; static int botActRoom = -1;
static string botShot; static bool botQuitNext = false; static HashTable<int> botShotsTaken;
struct BotAct { string kind, arg; };
static vector<BotAct> ROUTE = {
    {"take",""},{"go","north"},{"take",""},{"go","east"},{"take",""},{"go","west"},{"go","west"},{"take",""},{"go","down"},{"take",""},
    {"go","east"},{"take",""},{"go","up"},{"take",""},{"map",""},{"go","west"},{"take",""},{"go","north"},{"take",""},{"shrine",""},
    {"go","south"},{"go","east"},{"go","north"},{"take",""},{"go","north"} };
static void shotOnce(const string& name) { if (!botShotsTaken.contains(name)) { botShotsTaken.put(name, 1); botShot = name; } }
static void botInit(int argc, char** argv, unsigned seed) {
    botSeed = seed; for (int i = 1; i + 1 < argc; i++) { if (string(argv[i]) == "--shots") botDir = argv[i + 1]; if (string(argv[i]) == "--bot-mode") botMode = argv[i + 1]; }
    musicOn = false; sfxOn = false;
    for (int i = 1; i + 1 < argc; i++) if (string(argv[i]) == "--export-music") {     // write the theme to a .wav file and quit
        float total; vector<Note> v = themeNotes(total); vector<short> twice = synthSamples(v, total), one = twice;
        twice.insert(twice.end(), one.begin(), one.end());
        Wave w = asWave(twice); ExportWave(w, argv[i + 1]); printf("BOT exported %s (%d samples, peak %d)\n", argv[i + 1], (int)twice.size(),
            (int)*max_element(twice.begin(), twice.end(), [](short a, short b) { return abs(a) < abs(b); }));
        exit(0);
    }
}
static int keyFor(const string& dir) { return dir == "north" ? KEY_UP : dir == "south" ? KEY_DOWN : dir == "west" ? KEY_LEFT : KEY_RIGHT; }
// BFS over the room's tiles from PRIMO to the first tile where goal(x,y) is true. Returns the first step.
static string botPath(function<bool(int, int)> goal) {
    Player& p = G->p; int prev[ROWS][COLS]; for (auto& r : prev) for (int& v : r) v = -1;
    bool blocked[ROWS][COLS] = {};
    for (Monster* m : alive()) { blocked[m->y][m->x] = true; if (m->y > 0) blocked[m->y - 1][m->x] = true; }
    Queue<int> q; q.enqueue(p.y * COLS + p.x); prev[p.y][p.x] = p.y * COLS + p.x;
    const int dx[4] = {0, 0, -1, 1}, dy[4] = {-1, 1, 0, 0};
    while (!q.empty()) {
        int c = q.dequeue(), cx = c % COLS, cy = c / COLS;
        for (int k = 0; k < 4; k++) {
            int nx = cx + dx[k], ny = cy + dy[k]; if (nx < 0 || ny < 0 || nx >= COLS || ny >= ROWS || prev[ny][nx] != -1 || blocked[ny][nx]) continue;
            char t = view().grid[ny][nx]; bool g = goal(nx, ny);
            if (!g && (solidCode(t) || t == 'D' || t == 'U' || t == 'V' || t == 'p')) continue;
            prev[ny][nx] = c;
            if (g) { int at = ny * COLS + nx; while (prev[at / COLS][at % COLS] != p.y * COLS + p.x) at = prev[at / COLS][at % COLS];
                int ax = at % COLS, ay = at / COLS; return ay < p.y ? "north" : ay > p.y ? "south" : ax < p.x ? "west" : "east"; }
            q.enqueue(ny * COLS + nx);
        }
    }
    return "";
}
static void botLearn() {
    Skill* fb = G->p.skills.find("fireball"); Skill* me = G->p.skills.find("meteor"); Skill* ps = G->p.skills.find("power strike");
    int idx = !fb->learned ? 2 : !me->learned ? 3 : !ps->learned ? 0 : 1;
    botKeys.push_back(KEY_C); botKeys.push_back(KEY_RIGHT); botKeys.push_back(KEY_RIGHT);
    for (int i = 0; i < idx; i++) botKeys.push_back(KEY_DOWN);
    botKeys.push_back(KEY_Z); botKeys.push_back(-1); botKeys.push_back(KEY_C);   // -1 = take the skills screenshot
}
static bool botStep() {
    botFrame++; injectedHold = 0;
    if (botFrame > 40000) { printf("BOT seed=%u result=stuck frame=%d room=%s scene=%s\n", botSeed, botFrame, G ? room()->id.c_str() : "-", scene.c_str()); return false; }
    if (botQuitNext) return false;
    if (botWait > 0) { botWait--; return true; }
    if (!botKeys.empty()) { int k = botKeys.front(); botKeys.pop_front(); if (k == -1) shotOnce("08_menu_skills"); else if (k < 0) { botKeys.push_front(k); return true; } else injected.push_back(k); botWait = 2; return true; }
    if (fadeDir != 0) return true;
    if (scene == "title") { if (botFrame < 30) return true; if (!botShotsTaken.contains("01_title")) { shotOnce("01_title"); return true; } newGame(botSeed); injected.push_back(KEY_ENTER); return true; }
    if (scene == "story") { shotOnce("02_story"); if (botFrame % 3 == 0) injected.push_back(KEY_X); return true; }
    if (scene == "guide") { injected.push_back(KEY_X); return true; }
    if (scene == "victory" || scene == "gameover") {
        if (!botShotsTaken.contains("99_end")) { shotOnce("99_end"); botWait = 2; return true; }
        printf("BOT seed=%u result=%s level=%d hp=%d frames=%d\n", botSeed, scene.c_str(), G->p.level, G->p.hp, botFrame); botQuitNext = true; return true;
    }
    if (scene == "battle") {
        Battle& b = *battle;
        if (b.phase == "msg") { if (botFrame % 4 == 0) injected.push_back(KEY_Z); return true; }
        if (b.phase != "menu" || b.swirl > 0) return true;
        bool boss = false, sam = false; for (auto* m : livingFoes()) { boss |= m->boss; sam |= m->kind == "samuel"; }
        if (boss) shotOnce("06_brandon"); else if (sam) shotOnce("05_samuel"); else shotOnce("04_battle");
        if (!botShot.empty()) return true;
        if (botMode == "showcase") {                       // try every skill + item once so each animation gets a screenshot
            static int step = -1; Player& sp = G->p; auto lfs = livingFoes();
            if (step == -1) { for (Skill* s : {sp.skills.find("power strike"), sp.skills.find("cleave"), sp.skills.find("fireball"), sp.skills.find("meteor"), sp.skills.find("backstab"), sp.skills.find("shadowstep")}) s->learned = true;
                for (auto* m : lfs) { m->hp = m->maxHp = 999; } sp.inv.put("potion", 3); sp.inv.put("ether", 3); step = 0; }
            sp.mana = sp.maxMana = 99; sp.hp = max(sp.hp, 20); if (sp.hp == sp.maxHp) sp.hp -= 5;
            if (step < 6) { botKeys = {KEY_S, KEY_ONE + step}; if (lfs.size() > 1 && step != 1) botKeys.push_back(KEY_ONE); step++; return true; }
            if (step == 6) { botKeys = {KEY_I, KEY_ONE}; step++; return true; }
            if (step == 7) { sp.mana = 0; botKeys = {KEY_I, KEY_TWO}; step++; return true; }
            for (auto* m : lfs) m->hp = 1;
            botKeys = {KEY_F}; if (lfs.size() > 1) botKeys.push_back(KEY_ONE); return true;
        }
        if (botMode == "die") { G->p.hp = 1; botKeys = {KEY_F}; if (livingFoes().size() > 1) botKeys.push_back(KEY_ONE); return true; }
        if (botMode == "run" && botRuns < 3) { botRuns++; botKeys = {KEY_R}; return true; }
        Player& p = G->p; auto sk = p.skills.learnedSkills(); auto lf = livingFoes(); int potions = p.inv.get("potion") ? *p.inv.get("potion") : 0;
        auto skillIdx = [&](const string& n) { for (size_t i = 0; i < sk.size(); i++) if (sk[i]->name == n) return (int)i + 1; return 0; };
        if (p.hp < p.maxHp * 35 / 100 && potions) { botKeys = {KEY_I, KEY_ONE}; }
        else if (skillIdx("Meteor") && p.mana >= 10 && boss) { botKeys = {KEY_S, KEY_ZERO + skillIdx("Meteor")}; }
        else if (skillIdx("Fireball") && p.mana >= 5 && lf.size() == 1 && !boss) { botKeys = {KEY_S, KEY_ZERO + skillIdx("Fireball")}; }
        else { botKeys = {KEY_F}; if (lf.size() > 1) botKeys.push_back(KEY_ONE); }
        return true;
    }
    // ---- world ----
    if (menuOpen) { injected.push_back(KEY_C); return true; }
    if (dialog) {
        Dialog& d = *dialog;
        if (!d.opts.empty()) { if (d.i + 1 < d.pages.size()) { injected.push_back(KEY_Z); botWait = 2; return true; }
            if (d.shown < d.pages[d.i].size()) return true; shotOnce("03_encounter"); if (!botShot.empty()) return true; injected.push_back(KEY_F); return true; }
        if (botFrame % 3 == 0) injected.push_back(KEY_Z); return true;
    }
    if (G->p.moving) return true;
    if (G->p.sp > 0) { botLearn(); return true; }
    if (botAct >= ROUTE.size()) return true;
    BotAct& a = ROUTE[botAct];
    if (botActRoom == -1) botActRoom = G->cur;
    if (a.kind == "take") {
        if (view().items.empty()) { botAct++; botActRoom = -1; return true; }
        FloorItem f = view().items.begin()->data; string d = botPath([&](int x, int y) { return x == f.x && y == f.y; });
        if (d.empty()) { printf("BOT no path to item %s in %s\n", f.key.c_str(), room()->id.c_str()); botAct++; return true; }
        injectedHold = keyFor(d); return true;
    }
    if (a.kind == "map") { botKeys = {KEY_C, KEY_RIGHT, KEY_RIGHT, KEY_RIGHT}; botKeys.push_back(-2); botAct++; return true; }
    if (a.kind == "shrine") {
        if (room()->shrineUsed) { botAct++; botActRoom = -1; return true; }
        string d = botPath([&](int x, int y) { return view().grid[y][x] == 'p'; }); injectedHold = keyFor(d); return true;
    }
    if (a.kind == "go") {
        if (G->cur != botActRoom) { botAct++; botActRoom = -1; if (room()->id == "catacombs") shotOnce("07_catacombs"); return true; }
        string want = a.arg;
        string d = botPath([&](int x, int y) { char t = view().grid[y][x];
            if (want == "up") return t == 'U'; if (want == "down") return t == 'V'; return t == 'D' && doorDirAt(x, y) == want; });
        if (d.empty()) { printf("BOT no path %s from %s\n", want.c_str(), room()->id.c_str()); return false; }
        injectedHold = keyFor(d); return true;
    }
    return true;
}
static void botAfterFrame(RenderTexture2D& screen) {
    if (battle && battle->phase == "anim") {                 // one mid-animation screenshot per animation type
        float p = battle->animT / battle->animDur; const string& k = battle->anim;
        float at = (k == "fireball" || k == "meteor") ? .78f : k == "slam" ? .86f : k == "shadow" ? .7f : k == "darkblade" ? .55f : .5f;
        if (p >= at && p < at + .2f) shotOnce("anim_" + k);
    }
    if (!botKeys.empty() && botKeys.front() == -2) { botKeys.pop_front(); shotOnce("09_menu_map"); for (int k = 0; k < 3; k++) botKeys.push_back(KEY_RIGHT); botKeys.push_back(KEY_DOWN); botKeys.push_back(KEY_Z); botKeys.push_back(-3); }
    else if (!botKeys.empty() && botKeys.front() == -3) { botKeys.pop_front(); shotOnce("10_menu_sound"); botKeys.push_back(KEY_Z); botKeys.push_back(KEY_C); }
    if (botShot.empty()) return;
    Image img = LoadImageFromTexture(screen.texture); ImageFlipVertical(&img);
    ImageResizeNN(&img, W * 2, H * 2);
    string path = botDir + "/" + botShot + ".png"; ExportImage(img, path.c_str()); UnloadImage(img);
    botShot.clear();
}
