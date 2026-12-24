#include "ipl_room_3ds.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition);                             \
            exit(1);                                                                                                   \
        }                                                                                                              \
    } while (0)

struct Room {
    int free[PORT_IPL_POOLS];
    bool Has(int pool, int count) { return free[pool] >= count; }
};

struct Pool {
    bool taken[8];
    int looked;
    int GetSize() { return 8; }
    bool GetIsFree(int i)
    {
        looked++;
        return !taken[i];
    }
};

static Room RoomFor(const PortIplNeed &need)
{
    Room room;
    for (int pool = 0; pool < PORT_IPL_POOLS; pool++)
        room.free[pool] = need.count[pool] + PORT_IPL_SPARE[pool];
    return room;
}

static void TestSectors()
{
    // Sector borders lie at multiples of 50 m
    CHECK(PortIplSectorsAlong(25.0f, 1.0f) == 1);
    CHECK(PortIplSectorsAlong(49.5f, 1.0f) == 2);
    CHECK(PortIplSectorsAlong(-49.5f, 1.0f) == 2);
    CHECK(PortIplSectorsAlong(25.0f, 60.0f) == 3);
    CHECK(PortIplSectorsAlong(0.0f, 0.0f) == 2);
    // Objects at the edge of the world or past it stay in its last sector
    CHECK(PortIplSectorsAlong(2999.0f, 40.0f) == 1);
    CHECK(PortIplSectorsAlong(-4000.0f, 10.0f) == 1);
    CHECK(PortIplSectorsAlong(4000.0f, 10.0f) == 1);
    CHECK(PortIplSectorsAlong(0.0f, 9000.0f) == 120);
}

static void TestNeed()
{
    PortIplNeed need;
    memset(&need, 0, sizeof(need));
    PortIplNeedAdd(&need, true, false, 25.0f, 25.0f, 1.0f, 1.0f);
    PortIplNeedAdd(&need, true, true, 50.0f, 50.0f, 1.0f, 1.0f);
    PortIplNeedAdd(&need, false, false, 25.0f, 25.0f, 30.0f, 10.0f);
    CHECK(need.count[PORT_IPL_DUMMIES] == 2);
    CHECK(need.count[PORT_IPL_DOUBLE_NODES] == 1 + 4);
    CHECK(need.count[PORT_IPL_BUILDINGS] == 1);
    CHECK(need.count[PORT_IPL_SINGLE_NODES] == 3);
    CHECK(need.count[PORT_IPL_MATRICES] == 1);
}

static void TestShortPool()
{
    PortIplNeed need;
    for (int pool = 0; pool < PORT_IPL_POOLS; pool++)
        need.count[pool] = (unsigned short)(10 + pool);

    Room room = RoomFor(need);
    CHECK(PortIplShortPool(need, room) == -1);
    for (int pool = 0; pool < PORT_IPL_POOLS; pool++) {
        room = RoomFor(need);
        room.free[pool]--;
        CHECK(PortIplShortPool(need, room) == pool);
        // A section that takes nothing from the short pool still loads
        PortIplNeed without = need;
        without.count[pool] = 0;
        CHECK(PortIplShortPool(without, room) == -1);
    }

    // A section that is not waiting is never held back
    PortIplNeed none;
    memset(&none, 0, sizeof(none));
    memset(&room, 0, sizeof(room));
    CHECK(PortIplShortPool(none, room) == -1);
}

static void TestPoolHasFree()
{
    Pool pool;
    memset(&pool, 0, sizeof(pool));
    pool.taken[0] = pool.taken[1] = pool.taken[6] = true;
    CHECK(PortIplPoolHasFree(pool, 5));
    CHECK(!PortIplPoolHasFree(pool, 6));
    CHECK(PortIplPoolHasFree(pool, 0));
    // The free end of the pool answers without a look at the rest
    pool.looked = 0;
    CHECK(PortIplPoolHasFree(pool, 1));
    CHECK(pool.looked == 1);
}

// The recorded state of a run that filled the dummy pool:
// - then two sections far behind the player are removed
static void TestRecordedRun()
{
    const PortIplNeed need = {{58, 123, 153, 147, 6}};
    Room room = {{13000 - 11698, 2500 - 2409, 70000 - 55017, 3200 - 2909, 900 - 437}};
    CHECK(PortIplShortPool(need, room) == PORT_IPL_DUMMIES);
    room.free[PORT_IPL_DUMMIES] += 65 + 141;
    CHECK(PortIplShortPool(need, room) == PORT_IPL_DOUBLE_NODES);
    room.free[PORT_IPL_DOUBLE_NODES] += 71 + 189;
    CHECK(PortIplShortPool(need, room) == -1);
}

int main()
{
    TestSectors();
    TestNeed();
    TestShortPool();
    TestPoolHasFree();
    TestRecordedRun();
    printf("ipl_room_3ds: ok\n");
    return 0;
}
