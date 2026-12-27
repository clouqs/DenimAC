#pragma once
#include <cstddef>
#include <cstdint>

struct Vec3 { float x = 0, y = 0, z = 0; };
struct Vec2 { float x = 0, y = 0; };

// Image of the game's x86 playerent, from AssaultMe's Entity.h. Every field is fixed-width and
// pointers are 32-bit integers, so the layout stays the same in this x64 reader.
struct ACAnimState { std::int32_t anim, frame, range, basetime; float speed; };
struct ACPosHist { std::int32_t nextupdate, curpos, numpos; Vec3 pos[7]; };
struct Entity {
    std::uint32_t vtable_physent; // 0x000
    Vec3 o; // 0x004
    Vec3 vel; // 0x010
    Vec3 deltapos; // 0x01C
    Vec3 newpos; // 0x028
    float yaw; // 0x034
    float pitch; // 0x038
    float roll; // 0x03C
    float pitchvel; // 0x040
    float maxspeed; // 0x044, never write it: the game crashes itself on purpose above 16.5
    std::int32_t timeinair; // 0x048
    float radius; // 0x04C
    float eyeheight; // 0x050
    float maxeyeheight; // 0x054
    float aboveeye; // 0x058
    std::uint8_t inwater; // 0x05C
    std::uint8_t onfloor; // 0x05D
    std::uint8_t onladder; // 0x05E
    std::uint8_t jumpnext; // 0x05F
    std::uint8_t jumpd; // 0x060
    std::uint8_t crouching; // 0x061
    std::uint8_t crouchedinair; // 0x062
    std::uint8_t trycrouch; // 0x063
    std::uint8_t cancollide; // 0x064
    std::uint8_t stuck; // 0x065
    std::uint8_t scoping; // 0x066
    std::uint8_t padding_67[1];
    std::int32_t lastjump; // 0x068
    float lastjumpheight; // 0x06C
    std::int32_t lastsplash; // 0x070
    std::int8_t move; // 0x074
    std::int8_t strafe; // 0x075
    std::uint8_t state; // 0x076
    std::uint8_t type; // 0x077
    float eyeheightvel; // 0x078
    std::int32_t last_pos; // 0x07C
    std::uint8_t k_left; // 0x080
    std::uint8_t k_right; // 0x081
    std::uint8_t k_up; // 0x082
    std::uint8_t k_down; // 0x083
    ACAnimState prev[2]; // 0x084
    ACAnimState current[2]; // 0x0AC
    std::int32_t lastanimswitchtime[2]; // 0x0D4
    std::uint32_t lastmodel[2]; // 0x0DC
    std::int32_t lastrendered; // 0x0E4
    std::uint32_t vtable_playerstate; // 0x0E8
    std::int32_t health; // 0x0EC
    std::int32_t armour; // 0x0F0
    std::int32_t primary; // 0x0F4
    std::int32_t nextprimary; // 0x0F8
    std::int32_t gunselect; // 0x0FC
    std::uint8_t akimbo; // 0x100
    std::uint8_t padding_101[3];
    std::int32_t ammo[9]; // 0x104
    std::int32_t mag[9]; // 0x128
    std::int32_t gunwait[9]; // 0x14C
    std::int32_t pstatshots[9]; // 0x170
    std::int32_t pstatdamage[9]; // 0x194
    std::int32_t curskin; // 0x1B8
    std::int32_t nextskin[2]; // 0x1BC
    std::int32_t clientnum; // 0x1C4
    std::int32_t lastupdate; // 0x1C8
    std::int32_t plag; // 0x1CC
    std::int32_t ping; // 0x1D0
    std::int32_t address; // 0x1D4
    std::int32_t lifesequence; // 0x1D8
    std::int32_t frags; // 0x1DC
    std::int32_t flagscore; // 0x1E0
    std::int32_t deaths; // 0x1E4
    std::int32_t tks; // 0x1E8
    std::int32_t lastaction; // 0x1EC
    std::int32_t lastmove; // 0x1F0
    std::int32_t lastpain; // 0x1F4
    std::int32_t lastvoicecom; // 0x1F8
    std::int32_t lastdeath; // 0x1FC
    std::int32_t clientrole; // 0x200
    std::uint8_t attacking; // 0x204
    char name[260]; // 0x205
    std::uint8_t padding_309[3];
    std::int32_t team; // 0x30C
    std::int32_t weaponchanging; // 0x310
    std::int32_t nextweapon; // 0x314
    std::int32_t spectatemode; // 0x318
    std::int32_t followplayercn; // 0x31C
    std::int32_t eardamagemillis; // 0x320
    float maxroll; // 0x324
    float maxrolleffect; // 0x328
    float movroll; // 0x32C
    float effroll; // 0x330
    std::int32_t ffov; // 0x334
    std::int32_t scopefov; // 0x338
    std::uint32_t weapons[9]; // 0x33C
    std::uint32_t prevweaponsel; // 0x360
    std::uint32_t weaponsel; // 0x364
    std::uint32_t nextweaponsel; // 0x368
    std::uint32_t primweap; // 0x36C
    std::uint32_t nextprimweap; // 0x370
    std::uint32_t lastattackweapon; // 0x374
    ACPosHist history; // 0x378
    std::uint32_t skin_noteam; // 0x3D8
    std::uint32_t skin_cla; // 0x3DC
    std::uint32_t skin_rvsf; // 0x3E0
    float deltayaw; // 0x3E4
    float deltapitch; // 0x3E8
    float newyaw; // 0x3EC
    float newpitch; // 0x3F0
    std::int32_t smoothmillis; // 0x3F4
    Vec3 head; // 0x3F8
    std::uint8_t ignored; // 0x404
    std::uint8_t muted; // 0x405
    std::uint8_t nocorpse; // 0x406
    std::uint8_t padding_407[1];

    bool Alive() const { return state == 0 && health > 0; }
};
static_assert(sizeof(Entity) == 0x408);
static_assert(offsetof(Entity, state) == 0x76);
static_assert(offsetof(Entity, health) == 0xEC);
static_assert(offsetof(Entity, gunwait) == 0x14C);
static_assert(offsetof(Entity, attacking) == 0x204);
static_assert(offsetof(Entity, name) == 0x205);
static_assert(offsetof(Entity, team) == 0x30C);
static_assert(offsetof(Entity, maxroll) == 0x324);
static_assert(offsetof(Entity, weaponsel) == 0x364);
static_assert(offsetof(Entity, head) == 0x3F8);

inline const char* WeaponName(int id) {
    static const char* names[] = {"Knife", "Pistol", "Carbine", "Shotgun", "SMG", "Sniper", "Assault", "Grenade", "Akimbo"};
    return id >= 0 && id < 9 ? names[id] : "Unknown";
}
