//Graph (GCREATE / GADDNODE / GADDEDGE / GCONNECTED / GMST-bonus)

#include "store_internal.h"
#include "store.h"
#include <iostream>


static char* intToStr(int v) {
    char tmp[12];
    int i = 0;
    if (v == 0) tmp[i++] = '0';
    while (v > 0) { tmp[i++] = (char)('0' + (v % 10)); v /= 10; }
    char* r = new char[i + 1];
    for (int j = 0; j < i; j++) r[j] = tmp[i - 1 - j];
    r[i] = '\0';
    return r;
}

// Adjacency list
struct AdjEdge {
    int       dest;
    long long weight;
    AdjEdge*  next;
};

struct Edge {
    int u, v;
    long long weight;
};

struct Graph {
    Dict*      nodeIndex;
    int        nodeCapacity;
    AdjEdge**  adj;
    int*       parent;
    int*       rank_;        // DSU rank

    Edge*      edges;        // flat edge log, for Kruskal's (GMST)
    int        edgeCount;
    int        edgeCapacity;
};

// Generic DSU

static int dsuFind(int* parent, int x) {
    int root = x;
    while (parent[root] != root) root = parent[root];
    while (parent[x] != root) {
        int nxt = parent[x];
        parent[x] = root;
        x = nxt;
    }
    return root;
}

static void dsuUnion(int* parent, int* rank_, int a, int b) {
    int ra = dsuFind(parent, a), rb = dsuFind(parent, b);
    if (ra == rb) return;
    if (rank_[ra] < rank_[rb]) { int t = ra; ra = rb; rb = t; }
    parent[rb] = ra;                      
    if (rank_[ra] == rank_[rb]) rank_[ra]++;
}

//  Graph lifecycle
static Graph* graphNew() {
    Graph* g = new Graph;
    g->nodeIndex = new Dict;
    dictInit(g->nodeIndex);
    g->nodeCapacity = 0;
    g->adj = nullptr; g->parent = nullptr; g->rank_ = nullptr;
    g->edges = nullptr; g->edgeCount = 0; g->edgeCapacity = 0;
    return g;
}

void freeGraph(Graph* g) {
    for (int i = 0; i < g->nodeCapacity; i++) {
        AdjEdge* e = g->adj[i];
        while (e != nullptr) { AdjEdge* nx = e->next; delete e; e = nx; }
    }
    delete[] g->adj;
    delete[] g->parent;
    delete[] g->rank_;
    delete[] g->edges;
    dictFree(g->nodeIndex);
    delete g->nodeIndex;
    delete g;
}


static void graphEnsureCapacity(Graph* g, int needed) {
    if (needed <= g->nodeCapacity) return;
    int newCap = (g->nodeCapacity == 0) ? 4 : g->nodeCapacity;
    while (newCap < needed) newCap *= 2;

    AdjEdge** nadj  = new AdjEdge*[newCap];
    int*      npar  = new int[newCap];
    int*      nrank = new int[newCap];
    for (int i = 0; i < g->nodeCapacity; i++) {
        nadj[i] = g->adj[i]; npar[i] = g->parent[i]; nrank[i] = g->rank_[i];
    }
    for (int i = g->nodeCapacity; i < newCap; i++) {
        nadj[i] = nullptr; npar[i] = i; nrank[i] = 0;
    }
    delete[] g->adj; delete[] g->parent; delete[] g->rank_;
    g->adj = nadj; g->parent = npar; g->rank_ = nrank;
    g->nodeCapacity = newCap;
}

static void graphEnsureEdgeCapacity(Graph* g) {
    if (g->edgeCount < g->edgeCapacity) return;
    int newCap = (g->edgeCapacity == 0) ? 4 : g->edgeCapacity * 2;
    Edge* ne = new Edge[newCap];
    for (int i = 0; i < g->edgeCount; i++) ne[i] = g->edges[i];
    delete[] g->edges;
    g->edges = ne;
    g->edgeCapacity = newCap;
}

static int graphFindNode(Graph* g, const char* name) {
    const char* s = dictGet(g->nodeIndex, name);
    if (s == nullptr) return -1;
    return (int)parseLL(s);
}


static int graphGetOrAddNode(Graph* g, const char* name) {
    int idx = graphFindNode(g, name);
    if (idx != -1) return idx;

    idx = g->nodeIndex->count;             
    graphEnsureCapacity(g, idx + 1);
    g->parent[idx] = idx;                  
    g->rank_[idx]  = 0;
    g->adj[idx]    = nullptr;

    char* idxText = intToStr(idx);
    dictSet(g->nodeIndex, name, idxText);
    delete[] idxText;
    return idx;
}


static Graph* graphGet(Dict* d, const char* key) {
    Entry* e = dictFind(d, key);
    if (e == nullptr || e->type != VT_GRAPH) return nullptr;
    return (Graph*)e->value;
}


void graphCreate(Dict* d, const char* key) {
    Entry* e = dictFind(d, key);
    if (e != nullptr) {
        freeEntryValue(e);
    } else {
        e = dictInsertNew(d, key);
    }
    e->type      = VT_GRAPH;
    e->value     = graphNew();
    e->hasExpire = false;
}

// Interface Commands

void graphAddNode(Dict* d, const char* key, const char* node) {
    Graph* g = graphGet(d, key);
    if (g == nullptr) return;
    graphGetOrAddNode(g, node);
}

void graphAddEdge(Dict* d, const char* key, const char* src, const char* dst, long long weight) {
    Graph* g = graphGet(d, key);
    if (g == nullptr) return;
    int u = graphGetOrAddNode(g, src);
    int v = graphGetOrAddNode(g, dst);

    AdjEdge* eu = new AdjEdge{ v, weight, g->adj[u] };
    g->adj[u] = eu;
    AdjEdge* ev = new AdjEdge{ u, weight, g->adj[v] };
    g->adj[v] = ev;

    dsuUnion(g->parent, g->rank_, u, v);

    graphEnsureEdgeCapacity(g);
    g->edges[g->edgeCount++] = Edge{ u, v, weight };
}


int graphConnected(Dict* d, const char* key, const char* src, const char* dst) {
    Graph* g = graphGet(d, key);
    if (g == nullptr) return 0;
    int u = graphFindNode(g, src);
    int v = graphFindNode(g, dst);
    if (u == -1 || v == -1) return 0;
    return dsuFind(g->parent, u) == dsuFind(g->parent, v) ? 1 : 0;
}

//  GMST : total weight of a Minimum Spanning Tree (Kruskal)
static void edgeMerge(Edge* a, int l, int m, int r) {
    int n1 = m - l + 1, n2 = r - m;
    Edge* L = new Edge[n1];
    Edge* R = new Edge[n2];
    for (int i = 0; i < n1; i++) L[i] = a[l + i];
    for (int j = 0; j < n2; j++) R[j] = a[m + 1 + j];

    int i = 0, j = 0, k = l;
    while (i < n1 && j < n2) a[k++] = (L[i].weight <= R[j].weight) ? L[i++] : R[j++];
    while (i < n1) a[k++] = L[i++];
    while (j < n2) a[k++] = R[j++];

    delete[] L;
    delete[] R;
}

static void edgeMergeSort(Edge* a, int l, int r) {
    if (l >= r) return;
    int m = l + (r - l) / 2;
    edgeMergeSort(a, l, m);
    edgeMergeSort(a, m + 1, r);
    edgeMerge(a, l, m, r);
}

void graphMST(Dict* d, const char* key) {
    Graph* g = graphGet(d, key);
    int n = (g != nullptr) ? g->nodeIndex->count : 0;
    if (g == nullptr || n == 0 || g->edgeCount == 0) {
        std::cout << 0 << '\n';
        return;
    }

    Edge* sorted = new Edge[g->edgeCount]; 
    for (int i = 0; i < g->edgeCount; i++) sorted[i] = g->edges[i];
    edgeMergeSort(sorted, 0, g->edgeCount - 1);

    int* par  = new int[n]; 
    int* rnk  = new int[n];
    for (int i = 0; i < n; i++) { par[i] = i; rnk[i] = 0; } 

    long long total = 0;
    for (int i = 0; i < g->edgeCount; i++) {
        int ru = dsuFind(par, sorted[i].u);
        int rv = dsuFind(par, sorted[i].v);
        if (ru != rv) {                              
            dsuUnion(par, rnk, ru, rv);
            total += sorted[i].weight;
        }
    }

    std::cout << total << '\n';
    delete[] sorted;
    delete[] par;
    delete[] rnk;
}
