#include <stdio.h>
#include <string.h>

#define PLATFORM_3DS

typedef int int32;
typedef short Int16;

// What the game's lines read of the weapons, the player, the camera and the game's state.
enum {
    WEAPONTYPE_UNARMED, WEAPONTYPE_BASEBALLBAT = 5, WEAPONTYPE_GRENADE = 16, WEAPONTYPE_TEARGAS, WEAPONTYPE_MOLOTOV,
    WEAPONTYPE_PISTOL = 22, WEAPONTYPE_M4 = 31, WEAPONTYPE_SNIPERRIFLE = 34, WEAPONTYPE_MINIGUN = 38,
    WEAPONTYPE_REMOTE_SATCHEL_CHARGE, WEAPONTYPE_DETONATOR
};
enum {
    WEAPONSLOT_TYPE_UNARMED, WEAPONSLOT_TYPE_HANDGUN = 2, WEAPONSLOT_TYPE_RIFLE = 5, WEAPONSLOT_TYPE_SNIPER,
    WEAPONSLOT_TYPE_THROWN = 8, WEAPONSLOP_TYPE_DETONATOR = 12
};
enum { WEAPONSKILL_STD };
enum { FIRETYPE_MELEE, FIRETYPE_INSTANT_HIT };
enum { PED_IDLE, PED_ANSWER_MOBILE, PED_DEAD };

struct CWeaponInfo {
    int fireType;
    static CWeaponInfo *GetWeaponInfo(int type, int)
    {
        static CWeaponInfo info;
        info.fireType = type == WEAPONTYPE_UNARMED ? FIRETYPE_MELEE : FIRETYPE_INSTANT_HIT;
        return &info;
    }
    int GetWeaponFireType() const
    {
        return fireType;
    }
};

struct CWeapon {
    int m_eWeaponType;
    int m_nAmmoTotal;
    int GetWeaponType() const
    {
        return m_eWeaponType;
    }
    bool HasWeaponAmmoToBeUsed() const
    {
        return m_eWeaponType == WEAPONTYPE_UNARMED || m_nAmmoTotal != 0;
    }
    bool CanBeUsedFor2Player() const
    {
        return true;
    }
};

struct CTask {
    bool firing;
    bool GetIsFiring() const
    {
        return firing;
    }
    bool GetIsReloading() const
    {
        return false;
    }
};

struct CPedIntelligence {
    CTask *jetPack;
    CTask *useGun;
    CTask *GetTaskJetPack()
    {
        return jetPack;
    }
    CTask *GetTaskUseGun()
    {
        return useGun;
    }
};

struct CPlayerPedData {
    bool m_bFreeAiming, m_bDontAllowWeaponChange, m_bInVehicleDontAllowWeaponChange;
    int m_nChosenWeapon;
};

struct CPlayerPed;

struct CPad {
    struct {
        int RightShoulder2;
    } NewState, OldState;
    bool leftDown, DisablePlayerControls, bDisablePlayerCycleWeapon;
    static CPad Pads[2];
    static CPad *GetPad(int pad)
    {
        return &Pads[pad];
    }
    bool LeftShoulder2JustDown() const
    {
        return leftDown;
    }
    bool GetWeapon(CPlayerPed *) const
    {
        return false;
    }
    void Update(int PadNum);
    bool CycleWeaponLeftJustDown();
    bool CycleWeaponRightJustDown();
    static void PortQueueTouchWeaponCycle(int step);
    static void PortQueueTouchWeaponSlot(int slot);
    static void PortDropTouchWeaponSlot();
    bool PortConsumeTouchWeaponSlot(int *outSlot);
};
CPad CPad::Pads[2];

struct CCam {
    enum {
        MODE_NONE, MODE_SNIPER = 7, MODE_ROCKETLAUNCHER, MODE_M16_1STPERSON = 34, MODE_SNIPER_RUNABOUT = 39,
        MODE_ROCKETLAUNCHER_RUNABOUT, MODE_M16_1STPERSON_RUNABOUT = 42, MODE_CAMERA = 46, MODE_ROCKETLAUNCHER_HS = 51,
        MODE_ROCKETLAUNCHER_RUNABOUT_HS, MODE_AIMWEAPON
    };
};

struct {
    struct {
        int Mode;
    } PlayerWeaponMode;
} TheCamera;

struct CDarkel {
    static bool frenzy;
    static bool FrenzyOnGoing()
    {
        return frenzy;
    }
};
bool CDarkel::frenzy;

struct CGameLogic {
    static bool IsCoopGameGoingOn()
    {
        return false;
    }
};

struct CWorld {
    struct Player {
        void *pRemoteVehicle;
    };
    static Player Players[1];
    static int PlayerInFocus;
};
CWorld::Player CWorld::Players[1];
int CWorld::PlayerInFocus;

struct CPlayerPed {
    struct {
        bool bUsingMobilePhone;
    } m_nPedFlags;
    void *m_pAttachToEntity;
    CPedIntelligence intelligence;
    CPlayerPedData data;
    CWeapon m_WeaponSlots[13];
    int m_nCurrentWeapon;
    int state;
    void *lockOnTarget;
    CPedIntelligence *GetPedIntelligence()
    {
        return &intelligence;
    }
    CPlayerPedData *GetPlayerData()
    {
        return &data;
    }
    void *GetWeaponLockOnTarget() const
    {
        return lockOnTarget;
    }
    CWeapon *GetWeapon()
    {
        return &m_WeaponSlots[m_nCurrentWeapon];
    }
    int GetPedState() const
    {
        return state;
    }
    bool IsPedShootable() const
    {
        return state != PED_DEAD;
    }
    void RemoveWeaponAnims(int, float)
    {
    }
    void MakeChangesForNewWeapon(int slot)
    {
        m_nCurrentWeapon = data.m_nChosenWeapon = slot;
        TheCamera.PlayerWeaponMode.Mode = CCam::MODE_NONE;
    }
    void ProcessWeaponSwitch(CPad *pPad);
};

struct {
    bool weaponsLocked;
} g_uiState;

#include "pad_queue.inc"
#include "pad_cycle.inc"
#include "weapon_switch.inc"

void CPad::Update(int)
{
#include "pad_update.inc"
}

namespace {

#include "weapon_lock.inc"

void SyncFlags(CPlayerPed *ped)
{
#include "weapon_lock_sync.inc"
}

int failures;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);                                       \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

CPlayerPed player;
CTask task;

// Three guns in the player's hands and pockets: a pistol held, a rifle, and a sniper rifle.
void Start()
{
    memset(&player, 0, sizeof(player));
    memset(CPad::Pads, 0, sizeof(CPad::Pads));
    memset(&TheCamera, 0, sizeof(TheCamera));
    memset(&task, 0, sizeof(task));
    CDarkel::frenzy = false;
    CWorld::Players[0].pRemoteVehicle = NULL;
    const CWeapon guns[3] = {{WEAPONTYPE_PISTOL, 50}, {WEAPONTYPE_M4, 50}, {WEAPONTYPE_SNIPERRIFLE, 50}};
    player.m_WeaponSlots[WEAPONSLOT_TYPE_HANDGUN] = guns[0];
    player.m_WeaponSlots[WEAPONSLOT_TYPE_RIFLE] = guns[1];
    player.m_WeaponSlots[WEAPONSLOT_TYPE_SNIPER] = guns[2];
    player.m_nCurrentWeapon = player.data.m_nChosenWeapon = WEAPONSLOT_TYPE_HANDGUN;
}

// Run frames in the game's order: the bottom screen's state, the pad, then the player.
void Frames(int count)
{
    for (int i = 0; i < count; i++) {
        SyncFlags(&player);
        CPad::Pads[0].Update(0);
        if (player.IsPedShootable() && player.GetPedState() != PED_ANSWER_MOBILE &&
            CWorld::Players[0].pRemoteVehicle == NULL)
            player.ProcessWeaponSwitch(&CPad::Pads[0]);
    }
}

// The three ways in which the game marks an aim in the third person.
void Aim(int kind, bool on)
{
    if (kind == 0)
        player.lockOnTarget = on ? &task : NULL;
    else if (kind == 1)
        player.data.m_bFreeAiming = on;
    else
        player.data.m_bDontAllowWeaponChange = on;
}

void TestWithoutAim()
{
    Start();
    CPad::PortQueueTouchWeaponSlot(WEAPONSLOT_TYPE_RIFLE);
    Frames(1);
    CHECK(player.m_nCurrentWeapon == WEAPONSLOT_TYPE_RIFLE);
    CPad::PortQueueTouchWeaponSlot(WEAPONSLOT_TYPE_UNARMED);
    Frames(1);
    CHECK(player.m_nCurrentWeapon == WEAPONSLOT_TYPE_UNARMED);
    CPad::PortQueueTouchWeaponCycle(1);
    Frames(3);
    CHECK(player.m_nCurrentWeapon == WEAPONSLOT_TYPE_HANDGUN);
    // A gun that still fires keeps the hand until it stops.
    task.firing = true;
    player.intelligence.useGun = &task;
    CPad::PortQueueTouchWeaponSlot(WEAPONSLOT_TYPE_RIFLE);
    Frames(5);
    CHECK(player.m_nCurrentWeapon == WEAPONSLOT_TYPE_HANDGUN);
    task.firing = false;
    Frames(1);
    CHECK(player.m_nCurrentWeapon == WEAPONSLOT_TYPE_RIFLE);
}

// A weapon tapped during an aim changes nothing until the aim ends, and is in hand then.
void TestAim()
{
    for (int kind = 0; kind < 3; kind++) {
        Start();
        Aim(kind, true);
        Frames(10);
        CPad::PortQueueTouchWeaponSlot(WEAPONSLOT_TYPE_SNIPER);
        Frames(40);
        CPad::PortQueueTouchWeaponSlot(WEAPONSLOT_TYPE_RIFLE);
        Frames(40);
        CHECK(player.m_nCurrentWeapon == WEAPONSLOT_TYPE_HANDGUN);
        CHECK(player.data.m_nChosenWeapon == WEAPONSLOT_TYPE_HANDGUN);
        Aim(kind, false);
        Frames(1);
        CHECK(player.m_nCurrentWeapon == WEAPONSLOT_TYPE_RIFLE);
        Aim(kind, true);
        Frames(5);
        Aim(kind, false);
        CPad::PortQueueTouchWeaponCycle(-1);
        Frames(5);
        CHECK(player.m_nCurrentWeapon == WEAPONSLOT_TYPE_HANDGUN);
    }
}

// The view of a first person weapon holds a tapped weapon back as well.
void TestFirstPerson()
{
    const int modes[9] = {CCam::MODE_SNIPER, CCam::MODE_ROCKETLAUNCHER, CCam::MODE_M16_1STPERSON,
                          CCam::MODE_SNIPER_RUNABOUT, CCam::MODE_ROCKETLAUNCHER_RUNABOUT,
                          CCam::MODE_M16_1STPERSON_RUNABOUT, CCam::MODE_CAMERA, CCam::MODE_ROCKETLAUNCHER_HS,
                          CCam::MODE_ROCKETLAUNCHER_RUNABOUT_HS};
    for (int i = 0; i < 9; i++) {
        Start();
        TheCamera.PlayerWeaponMode.Mode = modes[i];
        CPad::PortQueueTouchWeaponSlot(WEAPONSLOT_TYPE_RIFLE);
        Frames(40);
        CHECK(player.m_nCurrentWeapon == WEAPONSLOT_TYPE_HANDGUN);
        TheCamera.PlayerWeaponMode.Mode = CCam::MODE_NONE;
        Frames(1);
        CHECK(player.m_nCurrentWeapon == WEAPONSLOT_TYPE_RIFLE);
    }
}

// The arrows and the shoulder buttons still do nothing during an aim, and leave a tapped weapon alone.
void TestCycleDuringAim()
{
    Start();
    Aim(1, true);
    CPad::PortQueueTouchWeaponCycle(1);
    Frames(2);
    CPad::Pads[0].NewState.RightShoulder2 = 1;
    Frames(1);
    CPad::Pads[0].NewState.RightShoulder2 = 0;
    Aim(1, false);
    Frames(5);
    CHECK(player.m_nCurrentWeapon == WEAPONSLOT_TYPE_HANDGUN);

    Aim(1, true);
    CPad::PortQueueTouchWeaponSlot(WEAPONSLOT_TYPE_SNIPER);
    Frames(5);
    CPad::PortQueueTouchWeaponCycle(1);
    Frames(5);
    Aim(1, false);
    Frames(5);
    CHECK(player.m_nCurrentWeapon == WEAPONSLOT_TYPE_SNIPER);
}

// A weapon the player cannot take at the end of the aim is forgotten, not kept for later.
void TestWhichWeapon()
{
    Start();
    Aim(1, true);
    CPad::PortQueueTouchWeaponSlot(WEAPONSLOT_TYPE_RIFLE);
    Frames(5);
    player.m_WeaponSlots[WEAPONSLOT_TYPE_RIFLE].m_nAmmoTotal = 0;
    Aim(1, false);
    Frames(5);
    CHECK(player.m_nCurrentWeapon == WEAPONSLOT_TYPE_HANDGUN);
    player.m_WeaponSlots[WEAPONSLOT_TYPE_RIFLE].m_nAmmoTotal = 50;
    Frames(5);
    CHECK(player.m_nCurrentWeapon == WEAPONSLOT_TYPE_HANDGUN);
}

const int LOCKS = 9;

void Lock(int lock, bool on)
{
    void *const entity = on ? &task : NULL;
    switch (lock) {
    case 0: player.data.m_bInVehicleDontAllowWeaponChange = on; break;
    case 1: player.m_pAttachToEntity = entity; break;
    case 2: player.intelligence.jetPack = (CTask *)entity; break;
    case 3: CDarkel::frenzy = on; break;
    case 4: CWorld::Players[0].pRemoteVehicle = entity; break;
    case 5: player.state = on ? PED_DEAD : PED_IDLE; break;
    case 6: CPad::Pads[0].DisablePlayerControls = on; break;
    case 7: CPad::Pads[0].bDisablePlayerCycleWeapon = on; break;
    // The phone task forbids the change in each frame of a call.
    case 8: player.m_nPedFlags.bUsingMobilePhone = player.data.m_bDontAllowWeaponChange = on; break;
    }
}

// Whatever refuses a weapon change for longer than an aim drops the waiting weapon.
void TestLocks()
{
    for (int lock = 0; lock < LOCKS; lock++) {
        Start();
        Aim(1, true);
        CPad::PortQueueTouchWeaponSlot(WEAPONSLOT_TYPE_RIFLE);
        Frames(5);
        Lock(lock, true);
        Aim(1, false);
        Frames(5);
        CHECK(g_uiState.weaponsLocked);
        Lock(lock, false);
        Frames(5);
        CHECK(!g_uiState.weaponsLocked);
        if (player.m_nCurrentWeapon != WEAPONSLOT_TYPE_HANDGUN)
            fprintf(stderr, "lock %d kept the weapon\n", lock);
        CHECK(player.m_nCurrentWeapon == WEAPONSLOT_TYPE_HANDGUN);
    }
}

}  // namespace

int main()
{
    TestWithoutAim();
    TestAim();
    TestFirstPerson();
    TestCycleDuringAim();
    TestWhichWeapon();
    TestLocks();
    if (failures == 0)
        printf("weapon touch: all checks passed\n");
    return failures == 0 ? 0 : 1;
}
