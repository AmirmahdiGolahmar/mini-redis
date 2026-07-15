//  store_internal Interface

#ifndef STORE_INTERNAL_H
#define STORE_INTERNAL_H

#include "store.h"

enum ValueType {
    VT_STRING = 0,   // value -> char*         (Section 1)
    VT_LIST,         // value -> List*         (Section 3)
    VT_ZSET,         // value -> ZSet*         (Section 4)
    VT_GRAPH         // value -> Graph*        (Section 5)
};

struct Entry {
    char*      key; 
    ValueType  type;
    void*      value; 

    bool       hasExpire;
    long long  expireAt;

    Entry*     next;
};

// hash table helpers
Entry* dictFind(Dict* d, const char* key);
Entry* dictInsertNew(Dict* d, const char* key);
void   freeEntryValue(Entry* e);

// string helpers
char* strDup(const char* s);                     // heap copy of a C-string

// free
struct List;  void freeList(List* l);            // defined in store.cpp
struct ZSet;  void freeZSet(ZSet* z);            // defined in zset.cpp
struct Graph; void freeGraph(Graph* g);          // defined in graph.cpp

#endif
