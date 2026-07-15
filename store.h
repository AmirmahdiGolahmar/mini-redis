// Interface
//    Section 1: Basic Commands (SET / GET / DEL / EXISTS)
//    Section 2: Expiration     (EXPIRE / TTL)
//    Section 3: Lists          (LPUSH / RPUSH / LPOP / RPOP / LRANGE)
//    Section 4: Sorted Sets    (ZADD / ZREM / ZSCORE / ZRANK)
//    Section 5: Graph          (GCREATE / GADDNODE / GADDEDGE / GCONNECTED / GMST)

#ifndef STORE_H
#define STORE_H

struct Entry;

struct Dict {                 
    Entry** buckets;          
    int     capacity;        
    int     count;           
};

bool      strEq(const char* a, const char* b);
long long parseLL(const char* s);

void dictInit(Dict* d);
void dictFree(Dict* d);

// Section 1: basic commands
void        dictSet(Dict* d, const char* key, const char* val);
const char* dictGet(Dict* d, const char* key);
void        dictDel(Dict* d, const char* key);
bool        dictExists(Dict* d, const char* key);

// Section 2: expiration 
int       dictExpire(Dict* d, const char* key, long long seconds);
long long dictTTL(Dict* d, const char* key);

// Section 3: lists
void  listLPush(Dict* d, const char* key, const char* val);
void  listRPush(Dict* d, const char* key, const char* val);
char* listLPop(Dict* d, const char* key);
char* listRPop(Dict* d, const char* key);
void  listLRange(Dict* d, const char* key, int start, int end);

// Section 4: sorted sets 
int  zsetZAdd(Dict* d, const char* key, long long score, const char* member);
int  zsetZRem(Dict* d, const char* key, const char* member);
void zsetZScore(Dict* d, const char* key, const char* member);
void zsetZRank(Dict* d, const char* key, const char* member);

// Section 5: graph

void graphCreate(Dict* d, const char* name);                                 
void graphAddNode(Dict* d, const char* name, const char* node);               
void graphAddEdge(Dict* d, const char* name, const char* src, const char* dst, long long weight);                       
int  graphConnected(Dict* d, const char* name, const char* src, const char* dst);                       
void graphMST(Dict* d, const char* name);                                    

#endif
