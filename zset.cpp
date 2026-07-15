//Sorted Sets (ZADD / ZREM / ZSCORE / ZRANK)

#include "store_internal.h"
#include "store.h"
#include <iostream>


static int strCmp(const char* a, const char* b) {
    int i = 0;
    while (a[i] != '\0' && b[i] != '\0') {
        if (a[i] != b[i]) return (unsigned char)a[i] - (unsigned char)b[i];
        i++;
    }
    return (unsigned char)a[i] - (unsigned char)b[i];
}

// long long -> heap string (text->int uses the public parseLL; int->text here)
static char* llToStr(long long v) {
    char tmp[24];
    int i = 0;
    bool neg = v < 0;
    unsigned long long u = neg ? (unsigned long long)(-(v + 1)) + 1ULL : (unsigned long long)v;
    if (u == 0) tmp[i++] = '0';
    while (u > 0) { tmp[i++] = (char)('0' + (int)(u % 10)); u /= 10; }
    if (neg) tmp[i++] = '-';
    char* r = new char[i + 1];
    for (int j = 0; j < i; j++) r[j] = tmp[i - 1 - j];   // reverse
    r[i] = '\0';
    return r;
}

static unsigned long long g_rng = 88172645463325252ULL;
static unsigned long long rngNext() {
    g_rng ^= g_rng << 13;
    g_rng ^= g_rng >> 7;
    g_rng ^= g_rng << 17;
    return g_rng;
}

// Skip list (ordered by score, ties broken by member)

static const int SL_MAXLEVEL = 16; 

struct SkipNode {
    char*      member;
    long long  score;
    int        level;
    SkipNode** forward;
    int*       span;
};

struct SkipList {
    SkipNode* header;
    int       level;
    int       length;
};

static int randomLevel() {
    int lvl = 1;
    while ((rngNext() & 1ULL) && lvl < SL_MAXLEVEL) lvl++;
    return lvl;
}

static SkipNode* slNewNode(int level, long long score, const char* member) {
    SkipNode* n = new SkipNode;
    n->member  = (member != nullptr) ? strDup(member) : nullptr;
    n->score   = score;
    n->level   = level;
    n->forward = new SkipNode*[level];
    n->span    = new int[level];
    for (int i = 0; i < level; i++) { n->forward[i] = nullptr; n->span[i] = 0; }
    return n;
}

static void slFreeNode(SkipNode* n) {
    delete[] n->member;
    delete[] n->forward;
    delete[] n->span;
    delete n;
}

static SkipList* slCreate() {
    SkipList* sl = new SkipList;
    sl->level  = 1;
    sl->length = 0;
    sl->header = slNewNode(SL_MAXLEVEL, 0, nullptr);
    return sl;
}

static void slFree(SkipList* sl) {
    SkipNode* n = sl->header->forward[0];
    while (n != nullptr) { SkipNode* nx = n->forward[0]; slFreeNode(n); n = nx; }
    slFreeNode(sl->header);
    delete sl;
}

static bool slBefore(long long nscore, const char* nmember, long long score, const char* member) {
    if (nscore != score) return nscore < score;
    return strCmp(nmember, member) < 0;
}

static void slInsert(SkipList* sl, long long score, const char* member) {
    SkipNode* update[SL_MAXLEVEL];
    int       rank[SL_MAXLEVEL];
    SkipNode* x = sl->header;

    for (int i = sl->level - 1; i >= 0; i--) {
        rank[i] = (i == sl->level - 1) ? 0 : rank[i + 1];
        while (x->forward[i] != nullptr &&
               slBefore(x->forward[i]->score, x->forward[i]->member, score, member)) {
            rank[i] += x->span[i];
            x = x->forward[i];
        }
        update[i] = x;
    }

    int lvl = randomLevel();
    if (lvl > sl->level) {
        for (int i = sl->level; i < lvl; i++) {
            rank[i]   = 0;
            update[i] = sl->header;
            update[i]->span[i] = sl->length;
        }
        sl->level = lvl;
    }

    SkipNode* n = slNewNode(lvl, score, member);
    for (int i = 0; i < lvl; i++) {
        n->forward[i]      = update[i]->forward[i];
        update[i]->forward[i] = n;
        n->span[i]         = update[i]->span[i] - (rank[0] - rank[i]);
        update[i]->span[i] = (rank[0] - rank[i]) + 1;
    }
    for (int i = lvl; i < sl->level; i++) update[i]->span[i]++;

    sl->length++;
}

static void slDelete(SkipList* sl, long long score, const char* member) {
    SkipNode* update[SL_MAXLEVEL];
    SkipNode* x = sl->header;

    for (int i = sl->level - 1; i >= 0; i--) {
        while (x->forward[i] != nullptr &&
               slBefore(x->forward[i]->score, x->forward[i]->member, score, member)) {
            x = x->forward[i];
        }
        update[i] = x;
    }

    x = x->forward[0];
    if (x != nullptr && x->score == score && strCmp(x->member, member) == 0) {
        for (int i = 0; i < sl->level; i++) {
            if (update[i]->forward[i] == x) {
                update[i]->span[i]   += x->span[i] - 1;
                update[i]->forward[i] = x->forward[i];
            } else {
                update[i]->span[i]--;
            }
        }
        slFreeNode(x);
        while (sl->level > 1 && sl->header->forward[sl->level - 1] == nullptr)
            sl->level--;
        sl->length--;
    }
}

static int slGetRank(SkipList* sl, long long score, const char* member) {
    SkipNode* x = sl->header;
    int rank = 0;
    for (int i = sl->level - 1; i >= 0; i--) {
        while (x->forward[i] != nullptr &&
               (x->forward[i]->score < score ||
                (x->forward[i]->score == score &&
                 strCmp(x->forward[i]->member, member) <= 0))) {
            rank += x->span[i];
            x = x->forward[i];
        }
        if (x->member != nullptr && x->score == score &&
            strCmp(x->member, member) == 0) {
            return rank;
        }
    }
    return 0;
}

// ZSet
struct ZSet {
    SkipList* zsl;
    Dict*     map;
};

static ZSet* zsetCreate() {
    ZSet* z = new ZSet;
    z->zsl = slCreate();
    z->map = new Dict;
    dictInit(z->map);
    return z;
}

void freeZSet(ZSet* z) {
    slFree(z->zsl);
    dictFree(z->map);
    delete z->map;
    delete z;
}

static ZSet* zsetGet(Dict* d, const char* key) {
    Entry* e = dictFind(d, key);
    if (e == nullptr || e->type != VT_ZSET) return nullptr;
    return (ZSet*)e->value;
}

static ZSet* zsetGetOrCreate(Dict* d, const char* key) {
    Entry* e = dictFind(d, key);
    if (e != nullptr) {
        if (e->type != VT_ZSET) return nullptr;
        return (ZSet*)e->value;
    }
    e = dictInsertNew(d, key);
    e->type  = VT_ZSET;
    e->value = zsetCreate();
    return (ZSet*)e->value;
}

// Interface Commands
int zsetZAdd(Dict* d, const char* key, long long score, const char* member) {
    ZSet* z = zsetGetOrCreate(d, key);
    if (z == nullptr) return 0;                     

    const char* old = dictGet(z->map, member);        
    char* s = llToStr(score);

    if (old != nullptr) {
        long long oldScore = parseLL(old);
        if (oldScore != score) {
            slDelete(z->zsl, oldScore, member);
            slInsert(z->zsl, score, member);
        }
        dictSet(z->map, member, s);
        delete[] s;
        return 0;
    }

    slInsert(z->zsl, score, member);
    dictSet(z->map, member, s);
    delete[] s;
    return 1;
}

int zsetZRem(Dict* d, const char* key, const char* member) {
    ZSet* z = zsetGet(d, key);
    if (z == nullptr) return 0;
    const char* old = dictGet(z->map, member);
    if (old == nullptr) return 0;
    slDelete(z->zsl, parseLL(old), member);
    dictDel(z->map, member);
    return 1;
}

void zsetZScore(Dict* d, const char* key, const char* member) {
    ZSet* z = zsetGet(d, key);
    const char* s = (z != nullptr) ? dictGet(z->map, member) : nullptr;
    std::cout << (s ? s : "NULL") << '\n';
}

void zsetZRank(Dict* d, const char* key, const char* member) {
    ZSet* z = zsetGet(d, key);
    if (z != nullptr) {
        const char* s = dictGet(z->map, member);
        if (s != nullptr) {
            int r = slGetRank(z->zsl, parseLL(s), member);   // 1-based
            if (r > 0) { std::cout << (r - 1) << '\n'; return; }
        }
    }
    std::cout << "NULL" << '\n';
}
