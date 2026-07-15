#include "store.h"
#include <iostream>
#include <iomanip>

static const int BUFSZ = 1 << 16;

static bool readTok(char* buf) {
    return (bool)(std::cin >> std::setw(BUFSZ) >> buf);
}

int main() {
    std::ios_base::sync_with_stdio(false); 

    Dict db;
    dictInit(&db);

    char* cmd = new char[BUFSZ];
    char* a1  = new char[BUFSZ];
    char* a2  = new char[BUFSZ];
    char* a3  = new char[BUFSZ];
    char* a4  = new char[BUFSZ];

    while (readTok(cmd)) {
        // Section 1
        if (strEq(cmd, "SET")) {
            if (readTok(a1) && readTok(a2)) dictSet(&db, a1, a2);
        }
        else if (strEq(cmd, "GET")) {
            if (readTok(a1)) {
                const char* v = dictGet(&db, a1);
                std::cout << (v ? v : "NULL") << '\n';
            }
        }
        else if (strEq(cmd, "DEL")) {
            if (readTok(a1)) dictDel(&db, a1);
        }
        else if (strEq(cmd, "EXISTS")) {
            if (readTok(a1)) std::cout << (dictExists(&db, a1) ? 1 : 0) << '\n';
        }
        // Section 2
        else if (strEq(cmd, "EXPIRE")) {
            if (readTok(a1) && readTok(a2))
                dictExpire(&db, a1, parseLL(a2));
        }
        else if (strEq(cmd, "TTL")) {
            if (readTok(a1)) std::cout << dictTTL(&db, a1) << '\n';
        }
        // Section 3 
        else if (strEq(cmd, "LPUSH")) {
            if (readTok(a1) && readTok(a2)) listLPush(&db, a1, a2);
        }
        else if (strEq(cmd, "RPUSH")) {
            if (readTok(a1) && readTok(a2)) listRPush(&db, a1, a2);
        }
        else if (strEq(cmd, "LPOP")) {
            if (readTok(a1)) {
                char* v = listLPop(&db, a1);
                std::cout << (v ? v : "NULL") << '\n';
                delete[] v;                                
            }
        }
        else if (strEq(cmd, "RPOP")) {
            if (readTok(a1)) {
                char* v = listRPop(&db, a1);
                std::cout << (v ? v : "NULL") << '\n';
                delete[] v;
            }
        }
        else if (strEq(cmd, "LRANGE")) {
            if (readTok(a1) && readTok(a2) && readTok(a3))
                listLRange(&db, a1, (int)parseLL(a2), (int)parseLL(a3));
        }
        // Section 4
        else if (strEq(cmd, "ZADD")) {
            if (readTok(a1) && readTok(a2) && readTok(a3))
                std::cout << zsetZAdd(&db, a1, parseLL(a2), a3) << '\n';
        }
        else if (strEq(cmd, "ZREM")) {
            if (readTok(a1) && readTok(a2))
                std::cout << zsetZRem(&db, a1, a2) << '\n';
        }
        else if (strEq(cmd, "ZSCORE")) {
            if (readTok(a1) && readTok(a2)) zsetZScore(&db, a1, a2);
        }
        else if (strEq(cmd, "ZRANK")) {
            if (readTok(a1) && readTok(a2)) zsetZRank(&db, a1, a2);
        }
        // Section 5
        else if (strEq(cmd, "GCREATE")) {
            if (readTok(a1)) graphCreate(&db, a1);
        }
        else if (strEq(cmd, "GADDNODE")) { 
            if (readTok(a1) && readTok(a2)) graphAddNode(&db, a1, a2);
        }
        else if (strEq(cmd, "GADDEDGE")) {
            if (readTok(a1) && readTok(a2) && readTok(a3) && readTok(a4))
                graphAddEdge(&db, a1, a2, a3, parseLL(a4));
        }
        else if (strEq(cmd, "GCONNECTED")) {
            if (readTok(a1) && readTok(a2) && readTok(a3))
                std::cout << graphConnected(&db, a1, a2, a3) << '\n';
        }
        else if (strEq(cmd, "GMST")) {
            if (readTok(a1)) graphMST(&db, a1);
        }
        else {
            std::cout << "ERR unknown command '" << cmd << "'\n";
        }
    }

    delete[] cmd;
    delete[] a1;
    delete[] a2;
    delete[] a3;
    delete[] a4;
    dictFree(&db);
    return 0;
}
