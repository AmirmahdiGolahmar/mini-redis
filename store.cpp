// ============================================================================
//  store.cpp  ---  The data engine
//
//  Everything except the command-line loop lives here: the from-scratch string
//  helpers, the hash table (Sections 1-2 with lazy expiration), and the list
//  type (Section 3). Constraints: no ready-made data structures; only I/O
//  (std::cout for list output) and memory management (new/delete) come from the
//  standard library. String compare/copy and text->int are hand-written.
// ============================================================================
#include "store_internal.h"   // brings in store.h too
#include <iostream>   // std::cout  (list output only)
#include <ctime>      // time()     (real wall-clock seconds for TTL)

// ----------------------------------------------------------------------------
//  1. String utilities  (no <cstring>, so we roll our own)
// ----------------------------------------------------------------------------
static int strLen(const char* s) {
    int n = 0;
    while (s[n] != '\0') n++;
    return n;
}

bool strEq(const char* a, const char* b) {       // declared in store.h
    int i = 0;
    while (a[i] != '\0' && b[i] != '\0') {
        if (a[i] != b[i]) return false;
        i++;
    }
    return a[i] == b[i];            // both must end together
}

char* strDup(const char* s) {                    // declared in store_internal.h
    int n = strLen(s);
    char* r = new char[n + 1];
    for (int i = 0; i <= n; i++) r[i] = s[i];
    return r;
}

long long parseLL(const char* s) {               // declared in store.h
    long long v = 0;
    int i = 0;
    bool neg = false;
    if (s[0] == '-') { neg = true; i = 1; }
    else if (s[0] == '+') { i = 1; }
    while (s[i] >= '0' && s[i] <= '9') {
        v = v * 10 + (long long)(s[i] - '0');
        i++;
    }
    return neg ? -v : v;
}

// ----------------------------------------------------------------------------
//  2. Value tags + Entry layout now live in store_internal.h (shared with the
//     type modules). struct Dict lives in store.h.
// ----------------------------------------------------------------------------

// ----------------------------------------------------------------------------
//  3. Hash table core: hashing, init, resize
// ----------------------------------------------------------------------------
static unsigned long hashKey(const char* s) {    // djb2
    unsigned long h = 5381;
    for (int i = 0; s[i] != '\0'; i++)
        h = ((h << 5) + h) + (unsigned char)s[i];   // h*33 + c
    return h;
}

void dictInit(Dict* d) {
    d->capacity = 8;
    d->count    = 0;
    d->buckets  = new Entry*[d->capacity];
    for (int i = 0; i < d->capacity; i++) d->buckets[i] = nullptr;
}

// free whatever "value" points to, based on its type tag. Exposed (via
// store_internal.h, as freeEntryValue) so type modules can safely discard an
// existing entry's old value before replacing it -- see graph.cpp's GCREATE.
void freeEntryValue(Entry* e) {
    if (e->type == VT_STRING)     delete[] (char*)e->value;
    else if (e->type == VT_LIST)  freeList((List*)e->value);
    else if (e->type == VT_ZSET)  freeZSet((ZSet*)e->value);
    else if (e->type == VT_GRAPH) freeGraph((Graph*)e->value);
}
static inline void freeValue(Entry* e) { freeEntryValue(e); }  // local alias

static void dictResize(Dict* d) {
    int newCap = d->capacity * 2;
    Entry** nb = new Entry*[newCap];
    for (int i = 0; i < newCap; i++) nb[i] = nullptr;

    for (int i = 0; i < d->capacity; i++) {
        Entry* e = d->buckets[i];
        while (e != nullptr) {
            Entry* nxt = e->next;
            int idx = (int)(hashKey(e->key) % (unsigned long)newCap);
            e->next = nb[idx];      // move node into new bucket (head insert)
            nb[idx] = e;
            e = nxt;
        }
    }
    delete[] d->buckets;
    d->buckets  = nb;
    d->capacity = newCap;
}

// ----------------------------------------------------------------------------
//  Section 2: lazy-expiration helpers
//
//  Real wall-clock seconds (what the spec means by "seconds"). TTL is a pure
//  READ -- reading a key never shortens its life -- and a key expires on its
//  own N real seconds after EXPIRE, whether or not anyone looks at it.
// ----------------------------------------------------------------------------
static long long nowSeconds() {
    return (long long)time(nullptr);
}

static bool isExpired(Entry* e) {
    return e->hasExpire && nowSeconds() >= e->expireAt;
}

// locate the entry for a key (or nullptr). LAZY EXPIRATION lives here: because
// every access (string/list/zset/expiry) goes through dictFind, purging an
// expired key in this one place makes TTL apply uniformly to all key types.
Entry* dictFind(Dict* d, const char* key) {      // declared in store_internal.h
    int idx = (int)(hashKey(key) % (unsigned long)d->capacity);
    Entry* e    = d->buckets[idx];
    Entry* prev = nullptr;
    while (e != nullptr) {
        if (strEq(e->key, key)) {
            if (isExpired(e)) {                 // expired -> remove, treat absent
                if (prev == nullptr) d->buckets[idx] = e->next;
                else                 prev->next      = e->next;
                freeValue(e);
                delete[] e->key;
                delete e;
                d->count--;
                return nullptr;
            }
            return e;
        }
        prev = e;
        e = e->next;
    }
    return nullptr;
}

// insert a brand-new (empty) entry for `key`; caller sets type + value.
Entry* dictInsertNew(Dict* d, const char* key) {  // declared in store_internal.h
    if (d->count + 1 > (d->capacity * 3) / 4) dictResize(d);
    int idx = (int)(hashKey(key) % (unsigned long)d->capacity);
    Entry* ne     = new Entry;
    ne->key       = strDup(key);
    ne->type      = VT_STRING;          // caller overrides
    ne->value     = nullptr;
    ne->hasExpire = false;
    ne->expireAt  = 0;
    ne->next      = d->buckets[idx];
    d->buckets[idx] = ne;
    d->count++;
    return ne;
}

// ----------------------------------------------------------------------------
//  Section 1: basic commands
// ----------------------------------------------------------------------------
void dictSet(Dict* d, const char* key, const char* val) {
    Entry* e = dictFind(d, key);
    if (e != nullptr) {                 // overwrite existing key
        freeValue(e);
        e->type      = VT_STRING;
        e->value     = strDup(val);
        e->hasExpire = false;           // SET drops the old expiration
        return;
    }
    e = dictInsertNew(d, key);
    e->type  = VT_STRING;
    e->value = strDup(val);
}

const char* dictGet(Dict* d, const char* key) {
    Entry* e = dictFind(d, key);
    if (e == nullptr)         return nullptr;
    if (e->type != VT_STRING) return nullptr;   // e.g. GET on a list key -> NULL
    return (const char*)e->value;
}

void dictDel(Dict* d, const char* key) {
    int idx = (int)(hashKey(key) % (unsigned long)d->capacity);
    Entry* e    = d->buckets[idx];
    Entry* prev = nullptr;
    while (e != nullptr) {
        if (strEq(e->key, key)) {
            if (prev == nullptr) d->buckets[idx] = e->next;
            else                 prev->next      = e->next;
            freeValue(e);
            delete[] e->key;
            delete e;
            d->count--;
            return;
        }
        prev = e;
        e = e->next;
    }
}

bool dictExists(Dict* d, const char* key) {
    return dictFind(d, key) != nullptr;
}

// ----------------------------------------------------------------------------
//  Section 2: EXPIRE / TTL
// ----------------------------------------------------------------------------
int dictExpire(Dict* d, const char* key, long long seconds) {
    Entry* e = dictFind(d, key);        // also purges an already-expired key
    if (e == nullptr) return 0;         // key absent -> do nothing, don't create
    e->hasExpire = true;
    e->expireAt  = nowSeconds() + seconds;
    return 1;
}

long long dictTTL(Dict* d, const char* key) {
    Entry* e = dictFind(d, key);
    if (e == nullptr)  return -2;
    if (!e->hasExpire) return -1;
    long long rem = e->expireAt - nowSeconds();
    return rem < 0 ? 0 : rem;
}

// ----------------------------------------------------------------------------
//  Section 4 (of this file): List type -- one doubly linked list per key
//
//  head+tail pointers give O(1) push/pop at BOTH ends; LRANGE walks in O(n).
//  A List is stored as an Entry's value (VT_LIST), so it shares the hash table
//  with strings and inherits TTL for free (list access goes through dictFind).
// ----------------------------------------------------------------------------
struct ListNode {
    char*     val;      // owned copy of the element string
    ListNode* prev;
    ListNode* next;
};

struct List {
    ListNode* head;
    ListNode* tail;
    int       length;
};

static List* listCreate() {
    List* l = new List;
    l->head = nullptr;
    l->tail = nullptr;
    l->length = 0;
    return l;
}

void freeList(List* l) {                // declared in store_internal.h (freeValue)
    ListNode* n = l->head;
    while (n != nullptr) {
        ListNode* nx = n->next;
        delete[] n->val;
        delete n;
        n = nx;
    }
    delete l;
}

// return the List at key, or nullptr if absent or the key holds another type
static List* listGet(Dict* d, const char* key) {
    Entry* e = dictFind(d, key);
    if (e == nullptr || e->type != VT_LIST) return nullptr;
    return (List*)e->value;
}

// return the List at key, creating an empty one if absent.
// If the key exists but holds a non-list value, returns nullptr (wrong type).
static List* listGetOrCreate(Dict* d, const char* key) {
    Entry* e = dictFind(d, key);
    if (e != nullptr) {
        if (e->type != VT_LIST) return nullptr;   // wrong type -> caller no-ops
        return (List*)e->value;
    }
    e = dictInsertNew(d, key);
    e->type  = VT_LIST;
    e->value = listCreate();
    return (List*)e->value;
}

void listLPush(Dict* d, const char* key, const char* val) {
    List* l = listGetOrCreate(d, key);
    if (l == nullptr) return;                       // key holds a non-list value
    ListNode* n = new ListNode;
    n->val  = strDup(val);
    n->prev = nullptr;
    n->next = l->head;
    if (l->head != nullptr) l->head->prev = n;
    else                    l->tail = n;            // list was empty
    l->head = n;
    l->length++;
}

void listRPush(Dict* d, const char* key, const char* val) {
    List* l = listGetOrCreate(d, key);
    if (l == nullptr) return;
    ListNode* n = new ListNode;
    n->val  = strDup(val);
    n->next = nullptr;
    n->prev = l->tail;
    if (l->tail != nullptr) l->tail->next = n;
    else                    l->head = n;            // list was empty
    l->tail = n;
    l->length++;
}

// remove+return the head element (heap string; caller delete[]s), or nullptr.
// An emptied list is KEPT (spec treats "empty list" != "missing key").
char* listLPop(Dict* d, const char* key) {
    List* l = listGet(d, key);
    if (l == nullptr || l->length == 0) return nullptr;
    ListNode* n = l->head;
    char* val = n->val;                             // transfer ownership out
    l->head = n->next;
    if (l->head != nullptr) l->head->prev = nullptr;
    else                    l->tail = nullptr;      // became empty
    delete n;                                       // free node, not val
    l->length--;
    return val;
}

char* listRPop(Dict* d, const char* key) {
    List* l = listGet(d, key);
    if (l == nullptr || l->length == 0) return nullptr;
    ListNode* n = l->tail;
    char* val = n->val;
    l->tail = n->prev;
    if (l->tail != nullptr) l->tail->next = nullptr;
    else                    l->head = nullptr;
    delete n;
    l->length--;
    return val;
}

// print elements [start, end] inclusive, 0-indexed, space-separated. Bounds
// clamp to the list; an empty range (or missing/non-list key) prints a blank
// line. O(n).
void listLRange(Dict* d, const char* key, int start, int end) {
    List* l = listGet(d, key);
    if (l != nullptr) {
        if (start < 0)        start = 0;
        if (end >= l->length) end = l->length - 1;
        bool first = true;
        if (start <= end) {
            ListNode* n = l->head;
            for (int i = 0; i < start && n != nullptr; i++) n = n->next;
            for (int i = start; i <= end && n != nullptr; i++) {
                if (!first) std::cout << ' ';
                std::cout << n->val;
                first = false;
                n = n->next;
            }
        }
    }
    std::cout << '\n';
}

// ----------------------------------------------------------------------------
//  Shutdown: free every entry (and its typed value) and the bucket array
// ----------------------------------------------------------------------------
void dictFree(Dict* d) {
    for (int i = 0; i < d->capacity; i++) {
        Entry* e = d->buckets[i];
        while (e != nullptr) {
            Entry* nxt = e->next;
            freeValue(e);
            delete[] e->key;
            delete e;
            e = nxt;
        }
    }
    delete[] d->buckets;
    d->buckets = nullptr;
}
