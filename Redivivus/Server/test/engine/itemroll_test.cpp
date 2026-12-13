// Redivivus' own code, not recovered from any Blizzard binary.
//
// Item rolling on the engine's own tables (cases of redivivus_engine_test, engine_test.h): every item is
// made by the functions the game server makes them with (CreateFromTemplate,
// CreateItemInstance, RollItemAndGetTreasureClass) from fixed seeds, and
// written out as the save file writes it (SerializeItem) plus a readable digest. The i686
// build matches the original binary; its output is the golden file
// (Redivivus/Server/test/engine/itemroll.golden), and every other target must produce it bit for bit.
//
//   RD_ITEMROLL_GOLDEN=<file>      the golden file the sweep compares with (ctest passes it)
//   RD_ITEMROLL_OUT=<file>         also write this run's lines there
//
// The golden file is regenerated from an i686 build only:
//   RD_ITEMROLL_OUT=Redivivus/Server/test/engine/itemroll.golden wine redivivus_engine_test.exe -tc='sweep*'
#include "Source/globals/globals.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2StatInfoStrc.h"
#include "Source/D2Client/Unit/Item.h"
#include "Source/D2Common/Seed.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Game/Game/Level.h"
#include "Source/D2Game/Game/Server.h"
#include "Source/D2Game/Items/Items/Drop.h"
#include "Source/D2Game/Monsters/Spawn.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#if REDIVIVUS_LIBD2_ITEM
#include <dlfcn.h>

#include "d2item.h"
#endif

namespace Drop = D2Game::ITEMS::Items::Drop;
namespace GS = D2Game::GAME::Server;
namespace CItems = D2Common::ITEMS::Items;

namespace {

// ---------------------------------------------------------------------------------------
// The item cases' game: an expansion game with a fixed map seed, its Rogue Encampment, and two
// monsters there (the victim a treasure class drops from, and its killer, which carries the
// magic find). Made by the first case that needs it, kept for the rest.
// ---------------------------------------------------------------------------------------

// A room's collision cells as the fixture left them.
struct FloorGrid {
    D2RoomStrc * pRoom = nullptr;
    D2RoomCollisionGridStrc * pGrid = nullptr;
    std::vector<eCollisionFlags> aCells;
};

struct ItemFixture {
    ::SGAMEDATA * pGame = nullptr;
    D2RoomStrc * pRoom = nullptr;
    D2UnitStrc * pVictim = nullptr;
    D2UnitStrc * pAttacker = nullptr;
    int nX = 0;
    int nY = 0;
    std::vector<FloorGrid> aFloor;
};

ItemFixture gEngine;

constexpr int32_t kActSeed = 0x2a2a2a2a;
constexpr int kVictimClass = 0;    // skeleton1, monstats.txt row 0
constexpr int kAttackerClass = 0;

using EngineTest::HostPath;

// The game seed every new unit's seeds come from, the difficulty, and the uniques the game
// has dropped: set before every case, so no case depends on the ones before it.
void ResetGameRolls(uint32_t nSeed, uint8_t nDifficulty) {
    ::SGAMEDATA * pGame = gEngine.pGame;
    pGame->nDifficulty = nDifficulty;
    D2Common::Seed::InitSeedParam666(&pGame->pGameSeed, (int32_t)nSeed);
    memset(pGame->fUniqueSpawn, 0, sizeof(pGame->fUniqueSpawn));
}

// A treasure class drop lands on the ground (DropItem blocks its cell) and FreeServerUnit, like the
// original, leaves that collision bit behind, so each drop of a run finds the floor the drops before it
// left. The golden file is one run from the fixture's floor: every run of the matrix puts it back first.
void KeepFloor() {
    gEngine.aFloor.clear();
    for (D2RoomStrc * p = gEngine.pRoom->pDrlgAct->pRoom; p; p = p->pDrlgRoomNext) {
        if (D2RoomCollisionGridStrc * g = p->pCollisionGrid) {
            const eCollisionFlags * a = g->pMapStart;
            gEngine.aFloor.push_back(FloorGrid{p, g, std::vector<eCollisionFlags>(a, a + (size_t)g->sCoords.dwXSize * g->sCoords.dwYSize)});
        }
    }
}

void RestoreFloor() {
    for (const FloorGrid & t : gEngine.aFloor) {
        REQUIRE(t.pRoom->pCollisionGrid == t.pGrid);
        memcpy(t.pGrid->pMapStart, t.aCells.data(), t.aCells.size() * sizeof(eCollisionFlags));
    }
}

bool ItemGame() {
    if (gEngine.pVictim) {
        return true;
    }
    static bool bTried = false;
    if (bTried) {
        return false;
    }
    bTried = true;
    ::SGAMEDATA * pGame = EngineTest::CreateGame("itemroll", 0, true, kActSeed);
    if (!pGame) {
        return false;
    }
    gEngine.pGame = pGame;
    D2Game::GAME::Level::EnsureDrlgActLoaded(pGame, 0);
    int nX = 0;
    int nY = 0;
    D2RoomStrc * pRoom = D2Common::DUNGEON::Dungeon::SpawnUnit(pGame->pAct[0], LEVEL_RogueEncampment, 0, &nX, &nY, 1);
    if (!pRoom) {
        fprintf(stderr, "item cases: no spawn room in the Rogue Encampment\n");
        return false;
    }
    gEngine.pRoom = pRoom;
    gEngine.nX = nX;
    gEngine.nY = nY;
    ResetGameRolls(1, 0);
    gEngine.pVictim = D2Game::Monsters::Spawn::SpawnMonster(pGame, pRoom, kVictimClass, nX, nY, 1);
    gEngine.pAttacker = D2Game::Monsters::Spawn::SpawnMonster(pGame, pRoom, kAttackerClass, nX + 2, nY + 2, 1);
    if (!gEngine.pVictim || !gEngine.pAttacker) {
        fprintf(stderr, "item cases: SpawnMonster failed\n");
        gEngine.pVictim = nullptr;
        return false;
    }
    KeepFloor();
    return true;
}

#define ITEM_TEST_REQUIRE_GAME()   \
    ENGINE_TEST_REQUIRE_DATA();    \
    REQUIRE(ItemGame())

// ---------------------------------------------------------------------------------------
// One canonical line per item: the case, the digest, the save-file bitstream.
// ---------------------------------------------------------------------------------------

std::string Hex(const uint8_t * p, int n) {
    static const char kDigits[] = "0123456789abcdef";
    std::string s;
    s.reserve((size_t)n * 2);
    for (int i = 0; i < n; i++) {
        s += kDigits[p[i] >> 4];
        s += kDigits[p[i] & 15];
    }
    return s;
}

std::string Code(int nClassId) {
    D2ItemsTxt * pTxt = D2Common::DATATBLS::ItemTbls::ItemsGetLine((uint32_t)nClassId);
    if (!pTxt) {
        return "????";
    }
    char sz[5];
    memcpy(sz, &pTxt->dwCode, 4);
    sz[4] = 0;
    for (int i = 3; i >= 0 && sz[i] == ' '; i--) {
        sz[i] = 0;
    }
    return sz;
}

// The item's own stats, sorted by (stat, layer): the save writes the same list, this is it
// readable.
std::string StatDigest(D2UnitStrc * pItem) {
    std::string s;
    if (!pItem->pStatsEx) {
        return s;
    }
    D2StatStrc aStats[256];
    const int32_t n = D2Common::Stats::StatsEx::CopyStatsToBuffer(pItem->pStatsEx, aStats, 256);
    std::vector<std::pair<uint32_t, int32_t>> v;
    for (int32_t i = 0; i < n && i < 256; i++) {
        const uint32_t nKey = (uint32_t)aStats[i].uKey.nPackedStatId;
        const int32_t nValue = aStats[i].nStatValue;
        v.emplace_back(nKey, nValue);
    }
    std::sort(v.begin(), v.end());
    char sz[48];
    for (const auto & t : v) {
        snprintf(sz, sizeof(sz), "%s%u.%u=%d", s.empty() ? "" : ",", (unsigned)(t.first >> 16), (unsigned)(t.first & 0xffff), (int)t.second);
        s += sz;
    }
    return s;
}

// What the indestructible case reads from each item as it rolls: the line, and whether the client
// writes "Indestructible" under it (SKILLDESC's item text): stat 152 from a property, or a base with
// durability (items.txt durability, not nodurability) whose max durability is 0.
struct ItemProbe {
    std::string sLine;
    int nAffixLevel = 0;
    bool bIndestructibleStat = false;
    bool bShowsIndestructible = false;
    int nMaxDurability = 0;
};
std::vector<ItemProbe> * gpProbe = nullptr;

void ProbeItem(const std::string & sLine, D2UnitStrc * pItem) {
    ItemProbe t;
    t.sLine = sLine;
    t.bIndestructibleStat = D2Common::Stats::StatsEx::StatsGetCurrentStat(pItem, UNITSTAT_item_indesctructible, 0) > 0;
    t.nMaxDurability = D2Common::Stats::StatsEx::GetMaxDurabilityFromUnit(pItem);
    const D2ItemsTxt * pTxt = D2Common::DATATBLS::ItemTbls::ItemsGetLine(pItem->nClassId);
    const bool bDurableBase = pTxt && !pTxt->bNoDurability && pTxt->bDurability;
    t.bShowsIndestructible = t.bIndestructibleStat || (bDurableBase && !t.nMaxDurability);
    if (pTxt) {
        // The affix level a magic affix's level is compared with (the magic affix roll in
        // D2Game/Skills/Items.cpp).
        const int nQualityLevel = pTxt->nLevel;
        int nLevel = std::max<int>(CItems::GetItemDataItemLevel(pItem), nQualityLevel);
        if (pTxt->bMagicLvl) {
            nLevel += pTxt->bMagicLvl;
        } else if (nLevel < 99 - nQualityLevel / 2) {
            nLevel -= nQualityLevel / 2;
        } else {
            nLevel = 2 * nLevel - nQualityLevel / 2 - (99 - nQualityLevel / 2);
        }
        t.nAffixLevel = std::min(std::max(nLevel, 1), 99);
    }
    gpProbe->push_back(t);
}

std::string ItemLine(const std::string & sKey, D2UnitStrc * pItem) {
    if (!pItem) {
        return sKey + " none";
    }
    uint8_t aBits[0x400];
    memset(aBits, 0, sizeof(aBits));
    const int32_t nBytes = CItems::SerializeItem(pItem, aBits, sizeof(aBits), (D2StatListExStrc *)1, 1, 0);
    char sz[512];
    snprintf(sz, sizeof(sz),
        " code=%s q=%d ilvl=%d file=%d pre=%u,%u,%u suf=%u,%u,%u rare=%u,%u flags=%08x sock=%u seed=%08x,%08x",
        Code(pItem->nClassId).c_str(), CItems::GetItemQuality(pItem), CItems::GetItemDataItemLevel(pItem),
        CItems::GetItemDataFileIndex(pItem),
        CItems::GetMagicPrefix(pItem, 0), CItems::GetMagicPrefix(pItem, 1), CItems::GetMagicPrefix(pItem, 2),
        CItems::GetMagicSuffix(pItem, 0), CItems::GetMagicSuffix(pItem, 1), CItems::GetMagicSuffix(pItem, 2),
        CItems::GetRarePrefix(pItem), CItems::GetRareSuffix(pItem),
        (unsigned)CItems::GetItemDataD2ItemFlag(pItem), (unsigned)CItems::GetSocketsCount(pItem),
        (unsigned)pItem->nInitSeed, (unsigned)CItems::GetModSeed(pItem));
    const std::string sLine = sKey + sz + " stats=" + StatDigest(pItem) + " bits=" + (nBytes > 0 ? Hex(aBits, nBytes) : std::string("error"));
    if (gpProbe) {
        ProbeItem(sLine, pItem);
    }
    return sLine;
}

void FreeItem(D2UnitStrc * pItem) {
    if (pItem) {
        D2Game::UNIT::SUnit::FreeServerUnit(gEngine.pGame, pItem);
    }
}

// ---------------------------------------------------------------------------------------
// The case matrix.
// ---------------------------------------------------------------------------------------

// Base items across the item kinds: weapons of each class, armor of each slot and class,
// jewelry, charms, jewels, runes, gems, gold, ammunition, potions, scrolls, books, keys.
const char * const kCodes[] = {
    "hax", "lsd", "7cr", "kri", "spr", "lbw", "6lw", "lxb", "jav", "tkf", "wnd", "ob1", "am1", "ktr",
    "9gw", "7gd", "cap", "uap", "qui", "aar", "uar", "buc", "pa1", "ne1", "dr1", "ba1", "lgl", "vbt",
    "vbl", "ci0", "rin", "amu", "cm1", "cm2", "cm3", "jew", "r01", "r15", "r33", "gcv", "gpw", "gld",
    "aqv", "cqv", "hp5", "mp5", "rvl", "key", "tsc", "isc", "tbk", "ibk", "pk1",
};
const int kItemLevels[] = { 1, 25, 52, 85, 99 };
const uint32_t kSeeds[] = { 0x00000001, 0x8badf00d };

uint32_t MixSeed(uint32_t a, uint32_t b) {
    uint32_t x = a * 0x9e3779b1u ^ (b + 0x7f4a7c15u + (a << 6) + (a >> 2));
    x ^= x >> 15;
    x *= 0x2c1b3c6du;
    x ^= x >> 12;
    return x;
}

// The qualities a server asks for an item of this class: the rest are never asked for, and the
// original halts on some of them (a rare rune finds no affix and reads affix 0's row).
bool QualityApplies(int32_t nClassId, int nQuality) {
    const BOOL bGear = CItems::ItemTypesCheckEquivalence((uint32_t)nClassId, ITEMTYPE_Weapon) ||
        CItems::ItemTypesCheckEquivalence((uint32_t)nClassId, ITEMTYPE_AnyArmor);
    const int32_t nType = (int32_t)CItems::GetType((uint32_t)nClassId);
    D2ItemTypesTxt * pType = nType >= 0 && nType < CItems::sgptDataTable->nTxtItemTypesSize ?
        CItems::sgptDataTable->pTxtItemTypes + nType : nullptr;
    if (!pType || pType->normal) {
        return nQuality == QUALITY_NORMAL;
    }
    switch (nQuality) {
        case QUALITY_NORMAL:
            return TRUE;
        case QUALITY_LOW:
        case QUALITY_SUPERIOR:
            return bGear;
        case QUALITY_MAGIC:
        case QUALITY_SET:
        case QUALITY_UNIQUE:
            return bGear || pType->magic || pType->rare;
        case QUALITY_RARE:
            return bGear || pType->rare;
        default:  // crafted: the cube's recipe bases only (cubemain.txt), below
            return FALSE;
    }
}

// RD_ITEMROLL_TRACE=1: each case's key on stderr before it rolls, for the case a halt stops in.
void Trace(const char * szKey) {
    static const char * szTrace = getenv("RD_ITEMROLL_TRACE");
    if (szTrace && *szTrace) {
        fprintf(stderr, "%s\n", szKey);
        fflush(stderr);
    }
}

// The bases the crafting recipes take (helm, boots, gloves, belt, shield, weapon, amulet, ring),
// at the item levels the recipes give.
bool IsRecipeBase(const char * szCode) {
    static const char * const kBases[] = { "cap", "lgl", "vbt", "vbl", "buc", "hax", "lsd", "amu", "rin" };
    for (const char * szBase : kBases) {
        if (!strcmp(szBase, szCode)) {
            return true;
        }
    }
    return false;
}

// One case of the matrix: the engine call it makes, the seeds it rolls from, and the key its
// lines carry. BuildCases makes the list from the tables; itemroll.cases holds the same list as
// text, which is what an outside run of the original engine reads (d2gs, D2GS_ITEM_DUMP), so the
// two run the same items.
struct ItemCase {
    enum Kind { kTemplate, kInstance, kTreasureClass, kLiteral };
    Kind eKind = kLiteral;
    std::string sKey;
    int32_t nClassId = 0;
    int nQuality = 0;
    int nLevel = 0;
    uint32_t nInitSeed = 0;
    uint32_t nModSeed = 0;
    uint32_t nGameSeed = 0;
    uint8_t nDifficulty = 0;
    uint32_t nCtxFlags = 0;      // ctx: D2ItemGenContextStrc::nFlags
    uint32_t nCtxItemFlags = 0;  // ctx: D2ItemGenContextStrc::neD2ItemFlag
    uint16_t nTC = 0;
    int nMagicFind = 0;
    uint32_t nVictimSeed = 0;
};

int32_t ClassIdOf(const char * szCode) {
    uint32_t nTag = 0x20202020;
    memcpy(&nTag, szCode, strlen(szCode));
    return D2Common::DATATBLS::ItemTbls::ItemsConvertItemCodeToItemClassId(nTag);
}

void BuildTemplateCases(std::vector<ItemCase> & cases) {
    uint32_t nCase = 0;
    for (const char * szCode : kCodes) {
        const int32_t nClassId = ClassIdOf(szCode);
        if (nClassId < 0) {
            ItemCase c;
            c.sKey = std::string("tpl ") + szCode + " unknown";
            cases.push_back(c);
            continue;
        }
        for (int nQuality = QUALITY_LOW; nQuality <= QUALITY_CRAFTED; nQuality++) {
            if (!(nQuality == QUALITY_CRAFTED ? IsRecipeBase(szCode) : QualityApplies(nClassId, nQuality))) {
                continue;
            }
            for (int nLevel : kItemLevels) {
                if (nQuality == QUALITY_CRAFTED && nLevel < 25) {
                    continue;
                }
                for (uint32_t nSeed : kSeeds) {
                    ItemCase c;
                    c.eKind = ItemCase::kTemplate;
                    c.nClassId = nClassId;
                    c.nQuality = nQuality;
                    c.nLevel = nLevel;
                    c.nInitSeed = MixSeed(nSeed, ++nCase);
                    c.nModSeed = MixSeed(c.nInitSeed, 0x51ed270b);
                    c.nGameSeed = c.nInitSeed ^ c.nModSeed;
                    char szKey[96];
                    snprintf(szKey, sizeof(szKey), "tpl %s q%d l%d s%08x", szCode, nQuality, nLevel, (unsigned)nSeed);
                    c.sKey = szKey;
                    cases.push_back(c);
                }
            }
        }
    }
}

// The drop context the treasure class path fills (sCreateItemFromClassIdAndQuality),
// with the flags it can carry: forced ethereal, sockets asked for, per difficulty.
void BuildInstanceCases(std::vector<ItemCase> & cases) {
    const char * const kGear[] = { "lsd", "7cr", "lbw", "aar", "uar", "uap", "pa1", "ci0", "6lw", "9gw" };
    uint32_t nCase = 0;
    for (const char * szCode : kGear) {
        const int32_t nClassId = ClassIdOf(szCode);
        for (uint8_t nDifficulty = 0; nDifficulty < 3; nDifficulty++) {
            for (int nVariant = 0; nVariant < 4; nVariant++) {
                for (int nQuality : { (int)QUALITY_NORMAL, (int)QUALITY_SUPERIOR, (int)QUALITY_MAGIC, (int)QUALITY_RARE }) {
                    ItemCase c;
                    c.eKind = ItemCase::kInstance;
                    c.nGameSeed = MixSeed(0x1ce, ++nCase);
                    c.nDifficulty = nDifficulty;
                    c.nClassId = nClassId;
                    c.nQuality = nQuality;
                    c.nLevel = 30 + 20 * nDifficulty + nVariant;
                    c.nCtxFlags = (nVariant & 1) ? 4 : 0;  // the treasure class's forced ethereal
                    c.nCtxItemFlags = (nVariant & 2) ? (uint32_t)ITEMFLAG_SOCKETED : 0;
                    char szKey[96];
                    snprintf(szKey, sizeof(szKey), "ctx %s d%d v%d q%d", szCode, nDifficulty, nVariant, nQuality);
                    c.sKey = szKey;
                    cases.push_back(c);
                }
            }
        }
    }
}

// Treasure classes through the server's drop path, from a monster of a given level, with the
// killer's magic find, per difficulty.
void BuildTreasureClassCases(std::vector<ItemCase> & cases) {
    const int kMagicFind[] = { 0, 300, 1000 };
    uint32_t nCase = 0;
    for (uint16_t nTC = 1; nTC < 1100; nTC += 13) {
        if (!D2Common::DATATBLS::MonsterTbls::TcGetParsedTreasureClassByLevel(nTC, 0)) {
            continue;
        }
        for (int nMagicFind : kMagicFind) {
            for (uint8_t nDifficulty = 0; nDifficulty < 3; nDifficulty += 2) {
                ItemCase c;
                c.eKind = ItemCase::kTreasureClass;
                c.nGameSeed = MixSeed(0x7c, ++nCase);
                c.nDifficulty = nDifficulty;
                c.nLevel = 5 + (int)(nCase * 37 % 90);
                c.nTC = nTC;
                c.nMagicFind = nMagicFind;
                c.nVictimSeed = MixSeed(nTC, nCase);
                char szKey[96];
                snprintf(szKey, sizeof(szKey), "tc %u mf%d d%d l%d", (unsigned)nTC, nMagicFind, nDifficulty, c.nLevel);
                c.sKey = szKey;
                cases.push_back(c);
            }
        }
    }
}

// Indestructible (item_indesctructible, stat 152) comes only from the Properties.txt code
// "indestruct" (func 20, SetIndestructible). In 1.14d's tables that is: 16 uniques, 5 set
// items, the magic suffix "of Ages" (alvl 50, weapons and armor except throwing and missile weapons),
// the runewords Eternity, Oath and Death, and a socketed Zod rune. The cases below roll the ones the
// item entry points can make, and bases that must never come out indestructible.
//
// The unique bases (UniqueItems.txt rows with indestruct) and the set bases (SetItems.txt).
const char * const kIndestructibleUniqueBases[] = {
    "9ax", "9gm", "uit", "7wh", "7gm", "7b7", "7gd", "7dg", "7wc", "uar", "uld", "7ba", "7bl", "7cs", "7p7", "urn",
};
const char * const kIndestructibleSetBases[] = { "xtb", "7m7", "uts", "9vo", "7ls" };
// The UniqueItems.txt and SetItems.txt rows (by index) that carry indestruct.
const char * const kIndestructibleUniques[] = {
    "Butcher's Pupil", "The Gavel of Pain", "Stormshield", "Schaefer's Hammer", "The Cranium Basher", "Doombringer",
    "The Grandfather", "Wizardspike", "Stormspire", "Tyrael's Might", "Leviathan", "Ethereal Edge", "Ghostflame",
    "Shadowkiller", "Steelpillar", "Crown of Ages",
};
const char * const kIndestructibleSetItems[] = {
    "Aldur's Advance", "Immortal King's Stone Crusher", "Heaven's Taebaek", "Hwanin's Justice", "Sazabi's Cobalt Redeemer",
};
// MagicSuffix.txt row of "of Ages", and template seeds (MixSeed(kAgesSalt, n)) that roll it on these
// bases at these item levels. On the bases of quality level 1 to 3 the same seeds at item level 49
// are below its alvl of 50 (the affix level is max(ilvl, qlvl) - qlvl / 2 there).
constexpr int kSuffixOfAges = 404;
constexpr int kAgesLevel = 50;
constexpr uint32_t kAgesSalt = 0xa9e5;
struct AgesRoll {
    const char * szCode;
    int nLevel;
    uint32_t nSeed;
};
const AgesRoll kAgesRolls[] = {
    { "uar", 50, 85 }, { "uar", 99, 422 }, { "cap", 50, 2 }, { "cap", 60, 19 }, { "cap", 85, 175 }, { "9vo", 85, 533 },
    { "9vo", 99, 104 }, { "xtb", 99, 205 }, { "hax", 60, 149 }, { "hax", 85, 774 }, { "buc", 50, 8 }, { "buc", 99, 159 },
};
// Bases with durability (and the phase blade, which has none) for the qualities that can never
// be indestructible: low, normal, superior, rare.
const char * const kDurableBases[] = { "hax", "lsd", "7gd", "uar", "aar", "uit", "xtb", "9vo", "cap", "lbw", "7cr", "buc" };

bool IsLowLevelAgesBase(const char * szCode) {
    return !strcmp(szCode, "cap") || !strcmp(szCode, "hax") || !strcmp(szCode, "buc");
}

ItemCase TemplateCase(const char * szCode, int nQuality, int nLevel, uint32_t nInitSeed, const char * szKey) {
    ItemCase c;
    c.eKind = ItemCase::kTemplate;
    c.nClassId = ClassIdOf(szCode);
    c.nQuality = nQuality;
    c.nLevel = nLevel;
    c.nInitSeed = nInitSeed;
    c.nModSeed = MixSeed(c.nInitSeed, 0x51ed270b);
    c.nGameSeed = c.nInitSeed ^ c.nModSeed;
    c.sKey = szKey;
    return c;
}

void BuildIndestructibleCases(std::vector<ItemCase> & cases) {
    char szKey[96];
    uint32_t nCase = 0;
    // Uniques and set items, from a template at item level 99 and at 75 (below some uniques' level).
    for (const char * szCode : kIndestructibleUniqueBases) {
        for (int nLevel : { 75, 99 }) {
            for (uint32_t nSeed : kSeeds) {
                snprintf(szKey, sizeof(szKey), "ind uni %s l%d s%08x", szCode, nLevel, (unsigned)nSeed);
                cases.push_back(TemplateCase(szCode, QUALITY_UNIQUE, nLevel, MixSeed(nSeed, 0x1d0000 + ++nCase), szKey));
            }
        }
    }
    for (const char * szCode : kIndestructibleSetBases) {
        for (int nLevel : { 75, 99 }) {
            for (uint32_t nSeed : kSeeds) {
                snprintf(szKey, sizeof(szKey), "ind set %s l%d s%08x", szCode, nLevel, (unsigned)nSeed);
                cases.push_back(TemplateCase(szCode, QUALITY_SET, nLevel, MixSeed(nSeed, 0x1d0000 + ++nCase), szKey));
            }
        }
    }
    // The same through the drop context, on Hell, forced ethereal or not.
    for (const char * szCode : { "uar", "7gd", "uit", "urn", "7m7", "xtb" }) {
        for (int nQuality : { (int)QUALITY_SET, (int)QUALITY_UNIQUE }) {
            for (int nVariant = 0; nVariant < 2; nVariant++) {
                ItemCase c;
                c.eKind = ItemCase::kInstance;
                c.nGameSeed = MixSeed(0x1d1, ++nCase);
                c.nDifficulty = 2;
                c.nClassId = ClassIdOf(szCode);
                c.nQuality = nQuality;
                c.nLevel = 99;
                c.nCtxFlags = nVariant ? 4 : 0;
                snprintf(szKey, sizeof(szKey), "ind ctx %s q%d v%d", szCode, nQuality, nVariant);
                c.sKey = szKey;
                cases.push_back(c);
            }
        }
    }
    // "of Ages" where it rolls, and the same seed below its alvl.
    for (const AgesRoll & t : kAgesRolls) {
        for (int nLevel : { t.nLevel, 49 }) {
            if (nLevel == 49 && !IsLowLevelAgesBase(t.szCode)) {
                continue;
            }
            snprintf(szKey, sizeof(szKey), "ind ages %s l%d n%u", t.szCode, nLevel, (unsigned)t.nSeed);
            cases.push_back(TemplateCase(t.szCode, QUALITY_MAGIC, nLevel, MixSeed(kAgesSalt, t.nSeed), szKey));
        }
    }
    // Never indestructible.
    for (const char * szCode : kDurableBases) {
        for (int nQuality : { (int)QUALITY_LOW, (int)QUALITY_NORMAL, (int)QUALITY_SUPERIOR, (int)QUALITY_RARE }) {
            for (uint32_t n = 0; n < 8; n++) {
                snprintf(szKey, sizeof(szKey), "ind never %s q%d n%u", szCode, nQuality, (unsigned)n);
                cases.push_back(TemplateCase(szCode, nQuality, 85, MixSeed(0x1d2, ++nCase), szKey));
            }
        }
    }
}

std::vector<ItemCase> BuildCases() {
    std::vector<ItemCase> cases;
    BuildTemplateCases(cases);
    BuildInstanceCases(cases);
    BuildTreasureClassCases(cases);
    BuildIndestructibleCases(cases);
    return cases;
}

// ---------------------------------------------------------------------------------------
// itemroll.cases: the matrix as text. The first line is the fixture (ItemGame): the act seed,
// the victim's and the attacker's monstats rows and the game seed they spawn from. Then one
// case per line, "<op> <numbers>|<key>":
//   tpl <class> <quality> <ilvl> <init seed> <mod seed> <game seed>
//   ctx <class> <difficulty> <quality> <ilvl> <ctx nFlags> <ctx neD2ItemFlag> <game seed>
//   tc <tc> <magic find> <difficulty> <monster level> <game seed> <victim seed>
//   lit                                      (the key is the line, nothing rolls)
// Seeds and flags in hex, the rest in decimal.
// ---------------------------------------------------------------------------------------

constexpr uint32_t kFixtureSpawnSeed = 1;

std::string CaseLine(const ItemCase & c) {
    char sz[160];
    switch (c.eKind) {
        case ItemCase::kTemplate:
            snprintf(sz, sizeof(sz), "tpl %d %d %d %08x %08x %08x", (int)c.nClassId, c.nQuality, c.nLevel,
                (unsigned)c.nInitSeed, (unsigned)c.nModSeed, (unsigned)c.nGameSeed);
            break;
        case ItemCase::kInstance:
            snprintf(sz, sizeof(sz), "ctx %d %d %d %d %08x %08x %08x", (int)c.nClassId, (int)c.nDifficulty, c.nQuality,
                c.nLevel, (unsigned)c.nCtxFlags, (unsigned)c.nCtxItemFlags, (unsigned)c.nGameSeed);
            break;
        case ItemCase::kTreasureClass:
            snprintf(sz, sizeof(sz), "tc %u %d %d %d %08x %08x", (unsigned)c.nTC, c.nMagicFind, (int)c.nDifficulty,
                c.nLevel, (unsigned)c.nGameSeed, (unsigned)c.nVictimSeed);
            break;
        default:
            snprintf(sz, sizeof(sz), "lit");
            break;
    }
    return std::string(sz) + "|" + c.sKey;
}

std::string FixtureLine() {
    char sz[96];
    snprintf(sz, sizeof(sz), "game %08x %d %d %08x", (unsigned)kActSeed, kVictimClass, kAttackerClass,
        (unsigned)kFixtureSpawnSeed);
    return sz;
}

std::vector<std::string> CaseFileLines(const std::vector<ItemCase> & cases) {
    std::vector<std::string> v;
    v.push_back(FixtureLine());
    for (const ItemCase & c : cases) {
        v.push_back(CaseLine(c));
    }
    return v;
}

// The cases from itemroll.cases, or false when a line does not parse or the fixture is not
// this file's.
bool ParseCases(const std::vector<std::string> & lines, std::vector<ItemCase> & cases) {
    if (lines.empty() || lines[0] != FixtureLine()) {
        return false;
    }
    for (size_t i = 1; i < lines.size(); i++) {
        const std::string & s = lines[i];
        const size_t nBar = s.find('|');
        if (nBar == std::string::npos) {
            return false;
        }
        const std::string sOp = s.substr(0, nBar);
        ItemCase c;
        c.sKey = s.substr(nBar + 1);
        int nClass = 0, nQuality = 0, nLevel = 0, nDiff = 0, nTC = 0, nMf = 0;
        unsigned a = 0, b = 0, d = 0;
        if (sscanf(sOp.c_str(), "tpl %d %d %d %x %x %x", &nClass, &nQuality, &nLevel, &a, &b, &d) == 6) {
            c.eKind = ItemCase::kTemplate;
            c.nInitSeed = a;
            c.nModSeed = b;
            c.nGameSeed = d;
        } else if (sscanf(sOp.c_str(), "ctx %d %d %d %d %x %x %x", &nClass, &nDiff, &nQuality, &nLevel, &a, &b, &d) == 7) {
            c.eKind = ItemCase::kInstance;
            c.nCtxFlags = a;
            c.nCtxItemFlags = b;
            c.nGameSeed = d;
        } else if (sscanf(sOp.c_str(), "tc %d %d %d %d %x %x", &nTC, &nMf, &nDiff, &nLevel, &a, &b) == 6) {
            c.eKind = ItemCase::kTreasureClass;
            c.nGameSeed = a;
            c.nVictimSeed = b;
        } else if (sOp != "lit") {
            return false;
        }
        c.nClassId = nClass;
        c.nQuality = nQuality;
        c.nLevel = nLevel;
        c.nDifficulty = (uint8_t)nDiff;
        c.nTC = (uint16_t)nTC;
        c.nMagicFind = nMf;
        cases.push_back(c);
    }
    return true;
}

void RunCase(const ItemCase & c, std::vector<std::string> & lines) {
    Trace(c.sKey.c_str());
    switch (c.eKind) {
        case ItemCase::kTemplate: {
            ResetGameRolls(c.nGameSeed, 0);
            D2UnitStrc * pItem = Drop::CreateFromTemplate(nullptr, c.nClassId, gEngine.pGame, 0,
                (eD2ItemQuality)c.nQuality, FALSE, FALSE, c.nLevel, 1, (int32_t)c.nInitSeed, (int32_t)c.nModSeed);
            lines.push_back(ItemLine(c.sKey, pItem));
            FreeItem(pItem);
            break;
        }
        case ItemCase::kInstance: {
            ResetGameRolls(c.nGameSeed, c.nDifficulty);
            D2ItemGenContextStrc tCtx;
            memset(&tCtx, 0, sizeof(tCtx));
            tCtx.pGame = gEngine.pGame;
            tCtx.wItemFormat = gEngine.pGame->wItemFormat;
            tCtx.nItemClassid = c.nClassId;
            tCtx.dwMode = 3;
            tCtx.nPosX = gEngine.nX;
            tCtx.nPosY = gEngine.nY;
            tCtx.pDrlgRoom = gEngine.pRoom;
            tCtx.usually_one = 1;
            tCtx.eQuality = (eD2ItemQuality)c.nQuality;
            tCtx.nItemLevel = c.nLevel;
            tCtx.nFlags = (eD2ItemFlag)c.nCtxFlags;
            tCtx.neD2ItemFlag = (eD2ItemFlag)c.nCtxItemFlags;
            D2UnitStrc * pItem = Drop::CreateItemInstance(gEngine.pGame, &tCtx, 0);
            lines.push_back(ItemLine(c.sKey, pItem));
            FreeItem(pItem);
            break;
        }
        case ItemCase::kTreasureClass: {
            ResetGameRolls(c.nGameSeed, c.nDifficulty);
            D2Game::GAME::Server::SetStat(gEngine.pVictim, UNITSTAT_level, c.nLevel);
            D2Game::GAME::Server::SetStat(gEngine.pAttacker, UNITSTAT_item_magicbonus, c.nMagicFind);
            D2Common::Seed::InitSeedParam666(&gEngine.pVictim->sSeed, (int32_t)c.nVictimSeed);
            D2UnitStrc * aDrops[16] = {};
            int nDrops = 0;
            Drop::RollItemAndGetTreasureClass(gEngine.pGame, gEngine.pVictim, gEngine.pAttacker, c.nTC,
                QUALITY_INVALID, c.nLevel, FALSE, aDrops, &nDrops, 16);
            lines.push_back(c.sKey + " drops=" + std::to_string(nDrops));
            for (int i = 0; i < nDrops && i < 16; i++) {
                lines.push_back(ItemLine(c.sKey + " #" + std::to_string(i), aDrops[i]));
                FreeItem(aDrops[i]);
            }
            break;
        }
        default:
            lines.push_back(c.sKey);
            break;
    }
}

std::vector<std::string> RunAllCases(const std::vector<ItemCase> & cases) {
    RestoreFloor();
    std::vector<std::string> lines;
    for (const ItemCase & c : cases) {
        RunCase(c, lines);
    }
    return lines;
}

std::vector<std::string> ReadLines(const std::string & sPath) {
    std::vector<std::string> v;
    FILE * f = fopen(sPath.c_str(), "rb");
    if (!f) {
        return v;
    }
    std::string s;
    int c;
    while ((c = fgetc(f)) != EOF) {
        if (c == '\n') {
            v.push_back(s);
            s.clear();
        } else if (c != '\r') {
            s += (char)c;
        }
    }
    if (!s.empty()) {
        v.push_back(s);
    }
    fclose(f);
    return v;
}

// The first field of two lines that differs, by name, and for the bitstream the first bit.
std::string FirstDifference(const std::string & a, const std::string & b) {
    size_t i = 0;
    while (i < a.size() && i < b.size() && a[i] == b[i]) {
        i++;
    }
    size_t nStart = a.rfind(' ', i);
    nStart = nStart == std::string::npos ? 0 : nStart + 1;
    const size_t nEq = a.find('=', nStart);
    std::string sField = nEq != std::string::npos && nEq < a.find(' ', nStart) ? a.substr(nStart, nEq - nStart) : "key";
    std::string s = "field " + sField;
    if (sField == "bits") {
        const size_t nNibble = i - (nEq + 1);
        const size_t nByte = nNibble / 2;
        auto nib = [](const std::string & x, size_t k) { return k < x.size() ? (int)strtol(std::string(1, x[k]).c_str(), nullptr, 16) : -1; };
        int nA = nib(a, nEq + 1 + nByte * 2) * 16 + nib(a, nEq + 2 + nByte * 2);
        int nB = nib(b, nEq + 1 + nByte * 2) * 16 + nib(b, nEq + 2 + nByte * 2);
        int nBit = 0;
        while (nBit < 8 && ((nA >> nBit) & 1) == ((nB >> nBit) & 1)) {
            nBit++;
        }
        s += ", bit " + std::to_string(nByte * 8 + nBit) + " (byte " + std::to_string(nByte) + ")";
    }
    return s;
}

// ---------------------------------------------------------------------------------------
// Targeted cases: each a piece of the roll that the sweep below would only show indirectly.
// ---------------------------------------------------------------------------------------

TEST_CASE("seed: the roll sequence is the 64-bit multiply-with-carry of the original") {
    D2SeedStrc tSeed;
    D2Common::Seed::InitSeedParam666(&tSeed, 0x12345678);
    uint64_t nRef = ((uint64_t)0x29a << 32) | 0x12345678u;
    CHECK(tSeed.nSeedLow == 0x12345678u);
    CHECK(tSeed.nSeedHigh == 0x29au);
    for (int i = 0; i < 64; i++) {
        nRef = (nRef & 0xffffffffu) * 0x6ac690c5u + (nRef >> 32);
        const uint32_t nRoll = D2_SeedRoll(&tSeed);
        CHECK(nRoll == (uint32_t)nRef);
        CHECK(tSeed.nSeedHigh == (uint32_t)(nRef >> 32));
    }
    D2SeedStrc tNeg;
    D2Common::Seed::InitSeedParam666(&tNeg, -5);
    CHECK(tNeg.nSeedLow == 0xfffffffbu);
    CHECK(D2Common::Seed::RandomRandomNumberSelector(&tNeg, 1000) < 1000u);
}

TEST_CASE("drop: magic find diminishes past 110 as AdjustDrop does") {
    CHECK(Drop::AdjustDrop(110, 250, 250) == 110);
    CHECK(Drop::AdjustDrop(400, 250, 250) == 300 * 250 / 550 + 100);
    CHECK(Drop::AdjustDrop(1100, 600, 600) == 1000 * 600 / 1600 + 100);
}

TEST_CASE("item: a magic item from fixed seeds has the same affixes") {
    ITEM_TEST_REQUIRE_GAME();
    const int32_t nRing = D2Common::DATATBLS::ItemTbls::ItemsConvertItemCodeToItemClassId(0x206e6972);  // "rin "
    REQUIRE(nRing >= 0);
    std::string sFirst;
    for (int nPass = 0; nPass < 2; nPass++) {
        ResetGameRolls(7, 0);
        D2UnitStrc * pItem = Drop::CreateFromTemplate(nullptr, nRing, gEngine.pGame, 0, QUALITY_MAGIC, FALSE, FALSE,
            60, 1, 0x1234, 0x5678);
        REQUIRE(pItem != nullptr);
        CHECK(CItems::GetItemQuality(pItem) == QUALITY_MAGIC);
        CHECK((CItems::GetMagicPrefix(pItem, 0) || CItems::GetMagicSuffix(pItem, 0)));
        const std::string s = ItemLine("ring", pItem);
        if (nPass == 0) {
            sFirst = s;
        } else {
            CHECK(s == sFirst);
        }
        FreeItem(pItem);
    }
}

TEST_CASE("item: the save bitstream reads back to the same item") {
    ITEM_TEST_REQUIRE_GAME();
    const char * const kCodesRoundTrip[] = { "7cr", "uar", "amu", "cm3", "jew", "r15", "gld", "aqv" };
    int nCase = 0;
    for (const char * szCode : kCodesRoundTrip) {
        for (int nQuality : { (int)QUALITY_SUPERIOR, (int)QUALITY_MAGIC, (int)QUALITY_RARE, (int)QUALITY_UNIQUE }) {
            uint32_t nTag = 0x20202020;
            memcpy(&nTag, szCode, strlen(szCode));
            const int32_t nClassId = D2Common::DATATBLS::ItemTbls::ItemsConvertItemCodeToItemClassId(nTag);
            REQUIRE(nClassId >= 0);
            ResetGameRolls(MixSeed(0x5a, ++nCase), 0);
            D2UnitStrc * pItem = Drop::CreateFromTemplate(nullptr, nClassId, gEngine.pGame, 0, (eD2ItemQuality)nQuality,
                FALSE, FALSE, 70, 1, (int32_t)MixSeed(1, nCase), (int32_t)MixSeed(2, nCase));
            REQUIRE(pItem != nullptr);
            // A loaded item is not new (ITEMSCreateEx clears the flag): neither is this one.
            CItems::EditItemDataItemFlag(pItem, ITEMFLAG_NEW, 0);
            uint8_t aBits[0x400] = {};
            const int32_t nBytes = CItems::SerializeItem(pItem, aBits, sizeof(aBits), (D2StatListExStrc *)1, 1, 0);
            REQUIRE(nBytes > 0);
            // As DuplicateFromSerializedData reads an item back: its details first, then the item.
            D2UnitDataItemDetailsStrc tDetails;
            memset(&tDetails, 0, sizeof(tDetails));
            CItems::ExtractItemDetails(aBits, (size_t)nBytes, 1, &tDetails);
            int nConsumed = 0;
            D2UnitStrc * pCopy = Drop::ITEMSCreateEx(gEngine.pGame, nullptr, aBits, (size_t)nBytes, 1, &tDetails,
                &nConsumed, 0x60);
            REQUIRE(pCopy != nullptr);
            CHECK(nConsumed == nBytes);
            uint8_t aCopy[0x400] = {};
            const int32_t nCopyBytes = CItems::SerializeItem(pCopy, aCopy, sizeof(aCopy), (D2StatListExStrc *)1, 1, 0);
            INFO(std::string(szCode) << " q" << nQuality);
            CHECK(Hex(aCopy, nCopyBytes) == Hex(aBits, nBytes));
            FreeItem(pCopy);
            FreeItem(pItem);
        }
    }
}

// itemroll.cases is the matrix this file builds: the list the sweep runs and the one an outside run
// of the original engine reads (d2gs's D2GS_ITEM_DUMP), so the golden file and that run cannot
// drift apart. RD_ITEMROLL_CASES_OUT=<file> writes it.
TEST_CASE("cases: itemroll.cases is the case matrix this file builds") {
    ITEM_TEST_REQUIRE_GAME();
    const std::vector<std::string> built = CaseFileLines(BuildCases());
    const char * szOut = getenv("RD_ITEMROLL_CASES_OUT");
    if (szOut && *szOut) {
        FILE * f = fopen(HostPath(szOut).c_str(), "wb");
        REQUIRE(f != nullptr);
        for (const std::string & s : built) {
            fprintf(f, "%s\n", s.c_str());
        }
        fclose(f);
        MESSAGE("wrote " << built.size() << " lines to " << std::string(szOut));
    }
    const char * szCases = getenv("RD_ITEMROLL_CASES");
    if (!szCases || !*szCases) {
        MESSAGE("no RD_ITEMROLL_CASES: " << built.size() << " lines built, nothing compared");
        return;
    }
    const std::vector<std::string> file = ReadLines(HostPath(szCases));
    REQUIRE_MESSAGE(!file.empty(), "cannot read the case file " << std::string(szCases));
    size_t i = 0;
    while (i < built.size() && i < file.size() && built[i] == file[i]) {
        i++;
    }
    if (i < built.size() || i < file.size()) {
        FAIL_CHECK("itemroll.cases differs from the matrix at line " << i + 1 << "\n  file:  "
            << (i < file.size() ? file[i] : std::string("(missing)")) << "\n  built: "
            << (i < built.size() ? built[i] : std::string("(missing)")));
    }
    std::vector<ItemCase> parsed;
    CHECK(ParseCases(file, parsed));
    CHECK(CaseFileLines(parsed) == file);
}

// The broad sweep, against the golden file the i686 build wrote.
TEST_CASE("sweep: every item rolls as the i686 build rolls it") {
    ITEM_TEST_REQUIRE_GAME();
    // The cases from itemroll.cases when ctest names it (the file the original engine's run reads
    // too), else the ones this file builds; the "cases:" case holds the two to each other.
    std::vector<ItemCase> cases;
    const char * szCases = getenv("RD_ITEMROLL_CASES");
    if (szCases && *szCases) {
        REQUIRE_MESSAGE(ParseCases(ReadLines(HostPath(szCases)), cases), "cannot read the case file " << std::string(szCases));
    } else {
        cases = BuildCases();
    }
    const std::vector<std::string> actual = RunAllCases(cases);
    const char * szOut = getenv("RD_ITEMROLL_OUT");
    if (szOut && *szOut) {
        FILE * f = fopen(HostPath(szOut).c_str(), "wb");
        REQUIRE(f != nullptr);
        for (const std::string & s : actual) {
            fprintf(f, "%s\n", s.c_str());
        }
        fclose(f);
        MESSAGE("wrote " << actual.size() << " lines to " << std::string(szOut));
    }
    const char * szGolden = getenv("RD_ITEMROLL_GOLDEN");
    if (!szGolden || !*szGolden) {
        MESSAGE("no RD_ITEMROLL_GOLDEN: " << actual.size() << " items rolled, nothing compared");
        return;
    }
    const std::vector<std::string> golden = ReadLines(HostPath(szGolden));
    REQUIRE_MESSAGE(!golden.empty(), "cannot read the golden file " << std::string(szGolden));
    size_t nDiffs = 0;
    size_t nFirst = 0;
    for (size_t i = 0; i < std::max(actual.size(), golden.size()); i++) {
        const std::string & a = i < actual.size() ? actual[i] : std::string();
        const std::string & g = i < golden.size() ? golden[i] : std::string();
        if (a != g) {
            if (!nDiffs) {
                nFirst = i;
            }
            nDiffs++;
        }
    }
    if (nDiffs) {
        const std::string & a = nFirst < actual.size() ? actual[nFirst] : std::string("(missing)");
        const std::string & g = nFirst < golden.size() ? golden[nFirst] : std::string("(missing)");
        FAIL_CHECK(nDiffs << " of " << golden.size() << " golden lines differ; the first is line " << nFirst + 1
            << ", " << FirstDifference(g, a) << "\n  golden: " << g << "\n  actual: " << a);
    }
    CHECK(actual.size() == golden.size());
}

// A digest field of an item line ("q", "file", "suf", "stats", ...), or "" when it has none.
std::string LineField(const std::string & sLine, const char * szName) {
    const std::string sTag = std::string(" ") + szName + "=";
    const size_t nAt = sLine.find(sTag);
    if (nAt == std::string::npos) {
        return std::string();
    }
    const size_t nStart = nAt + sTag.size();
    const size_t nEnd = sLine.find(' ', nStart);
    return sLine.substr(nStart, nEnd == std::string::npos ? std::string::npos : nEnd - nStart);
}

bool StartsWith(const std::string & s, const char * szPrefix) {
    return s.compare(0, strlen(szPrefix), szPrefix) == 0;
}

template <size_t N>
bool NamedIn(const char * const (&a)[N], const char * szIndex) {
    for (const char * sz : a) {
        if (!strcmp(sz, szIndex)) {
            return true;
        }
    }
    return false;
}

// Whether the unique or set item row an item rolled is one of those with indestruct.
bool RowCarriesIndestructible(int nQuality, int nFile) {
    const D2DataTableTxtStrc * pTables = CItems::sgptDataTable;
    if (nQuality == QUALITY_UNIQUE && nFile >= 0 && nFile < pTables->nTxtUniqueItemsSize) {
        return NamedIn(kIndestructibleUniques, pTables->pTxtUniqueItems[nFile].index);
    }
    if (nQuality == QUALITY_SET && nFile >= 0 && nFile < pTables->nTxtSetItemsSize) {
        return NamedIn(kIndestructibleSetItems, pTables->pTxtSetItems[nFile].index);
    }
    return false;
}

// Indestructible where 1.14d gives it and nowhere else. Every item of the matrix: stat 152 only on
// a unique or set row that carries it, or a magic item with "of Ages". The "ind" cases: the uniques
// and set items with it have it, "of Ages" has it at its alvl and not below, and the low, normal,
// superior and rare bases never have it and keep their durability.
TEST_CASE("indestructible: only the uniques, set items and affix that carry it") {
    ITEM_TEST_REQUIRE_GAME();
    std::vector<ItemCase> cases;
    const char * szCases = getenv("RD_ITEMROLL_CASES");
    if (szCases && *szCases) {
        REQUIRE_MESSAGE(ParseCases(ReadLines(HostPath(szCases)), cases), "cannot read the case file " << std::string(szCases));
    } else {
        cases = BuildCases();
    }
    std::vector<ItemProbe> items;
    gpProbe = &items;
    RunAllCases(cases);
    gpProbe = nullptr;
    int nIndestructible = 0, nUniques = 0, nSets = 0, nAges = 0, nNever = 0;
    for (const ItemProbe & t : items) {
        const std::string & s = t.sLine;
        const int nQuality = atoi(LineField(s, "q").c_str());
        const int nFile = atoi(LineField(s, "file").c_str());
        const int nSuffix = atoi(LineField(s, "suf").c_str());
        const bool bHas = t.bShowsIndestructible;
        const bool bCarries = RowCarriesIndestructible(nQuality, nFile) || (nQuality == QUALITY_MAGIC && nSuffix == kSuffixOfAges);
        nIndestructible += bHas;
        if (nQuality == QUALITY_MAGIC && nSuffix == kSuffixOfAges) {
            CHECK_MESSAGE(t.nAffixLevel >= kAgesLevel, s);
        }
        CHECK_MESSAGE(bHas == bCarries, s);
        CHECK_MESSAGE(t.bIndestructibleStat == bCarries, s);
        if (StartsWith(s, "ind uni ") || StartsWith(s, "ind set ") || StartsWith(s, "ind ctx ")) {
            nUniques += nQuality == QUALITY_UNIQUE && bHas;
            nSets += nQuality == QUALITY_SET && bHas;
        } else if (StartsWith(s, "ind ages ")) {
            const bool bBelowAlvl = s.find(" l49 ") != std::string::npos;
            CHECK_MESSAGE(bHas == !bBelowAlvl, s);
            nAges += bHas;
        } else if (StartsWith(s, "ind never ")) {
            CHECK_MESSAGE(!bHas, s);
            const bool bNoDurability = LineField(s, "code") == "7cr";
            CHECK_MESSAGE((t.nMaxDurability > 0) == !bNoDurability, s);
            nNever++;
        }
    }
    MESSAGE(nIndestructible << " indestructible items: " << nUniques << " uniques, " << nSets << " set items, "
        << nAges << " of Ages; " << nNever << " that must not be");
    CHECK(nUniques > 0);
    CHECK(nSets > 0);
    CHECK(nAges == (int)(sizeof(kAgesRolls) / sizeof(kAgesRolls[0])));
    CHECK(nNever > 0);
}

#if REDIVIVUS_LIBD2_ITEM
// ---------------------------------------------------------------------------------------
// libd2's clean-room item port against this tree (built with LIBD2_DIR, see cmake/server-library.cmake).
// The same drop is rolled twice: by d2item_roll, and by the server's drop path with the seeds
// d2item_roll starts from (the dropping unit's seed, the game seed: seed and seed ^ 0x5eed, high
// word 666), the monster level and the magic find. The fields libd2 models are compared. The tree
// is the reference (it rolls what the i686 build rolls, the sweep above); a difference is libd2's
// unless a function of the tree it runs through is not byte-matched (asm_matching/msvc8/oracle closure, byte-match branch).
// ---------------------------------------------------------------------------------------

const char * const kLibd2TreasureClasses[] = {
    "Act 1 Equip A", "Act 1 Good", "Act 1 Magic C", "Act 1 Champ A", "Act 1 (N) Equip B",
    "Act 1 (H) Champ A", "Act 2 Equip B", "Act 2 (N) Unique C", "Act 2 (H) Magic A", "Act 3 H2H A",
    "Act 3 (N) Cpot B", "Act 3 (H) Uitem C", "Act 4 (N) Junk", "Act 4 (H) Citem B", "Act 5 Bow C",
    "Act 5 (N) Melee C", "Act 5 (H) Equip C", "Act 5 (H) Cast A", "Duriel - Base", "Summoner (N)",
    "Baalq (H)", "Cow King", "Act 2 (N) Super Cx", "Runes 1", "Gold",
};

struct Libd2Item {
    std::string sCode;
    int nKind = 0;
    int nQuality = 0;
    int aPrefix[3] = {};
    int aSuffix[3] = {};
    int nRarePrefix = 0;
    int nRareSuffix = 0;
    int nFileIndex = 0;
    int nSockets = 0;
    int nEthereal = 0;
    int nQuantity = 0;
    int nItemLevel = 0;
};

std::string Libd2Line(const Libd2Item & t) {
    char sz[256];
    snprintf(sz, sizeof(sz), "kind=%d code=%s q=%d ilvl=%d pre=%d,%d,%d suf=%d,%d,%d rare=%d,%d file=%d sock=%d eth=%d qty=%d",
        t.nKind, t.sCode.c_str(), t.nQuality, t.nItemLevel, t.aPrefix[0], t.aPrefix[1], t.aPrefix[2], t.aSuffix[0], t.aSuffix[1],
        t.aSuffix[2], t.nRarePrefix, t.nRareSuffix, t.nFileIndex, t.nSockets, t.nEthereal, t.nQuantity);
    return sz;
}

// libd2's drop in the tree's terms. Its row numbers are 1-based where the tree's are 0-based
// (unique, set, superior and low quality rows); its magic and rare affix ids are the tree's.
Libd2Item FromLibd2(const D2ItemDrop & d) {
    Libd2Item t;
    t.nKind = d.kind;
    char sz[5] = {};
    memcpy(sz, d.item_code, 4);
    for (int i = 3; i >= 0 && (sz[i] == ' ' || sz[i] == 0); i--) {
        sz[i] = 0;
    }
    t.sCode = d.kind == 1 ? "gld" : sz;
    t.nQuality = d.quality;
    t.nItemLevel = d.item_level;
    const bool bRare = d.quality == 6 || d.quality == 8;
    for (int i = 0; i < 3; i++) {
        t.aPrefix[i] = bRare ? d.rare_prefix_ids[i] : (i == 0 ? d.prefix_id : 0);
        t.aSuffix[i] = bRare ? d.rare_suffix_ids[i] : (i == 0 ? d.suffix_id : 0);
    }
    t.nRarePrefix = d.rare_prefix_name;
    t.nRareSuffix = d.rare_suffix_name;
    const int nRow = d.quality == 7 ? d.unique_id : d.quality == 5 ? d.set_id : d.quality == 3 ? d.quality_id
        : d.quality == 1 ? d.low_quality_id : 0;
    t.nFileIndex = nRow ? nRow - 1 : 0;
    t.nSockets = d.sockets;
    t.nEthereal = d.ethereal;
    t.nQuantity = d.quantity;
    return t;
}

Libd2Item FromTree(D2UnitStrc * pItem) {
    Libd2Item t;
    t.sCode = Code(pItem->nClassId);
    const bool bGold = t.sCode == "gld";
    t.nKind = bGold ? 1 : 2;
    t.nQuality = bGold ? 0 : CItems::GetItemQuality(pItem);
    t.nItemLevel = bGold ? 0 : CItems::GetItemDataItemLevel(pItem);
    if (!bGold) {
        for (int i = 0; i < 3; i++) {
            t.aPrefix[i] = CItems::GetMagicPrefix(pItem, i);
            t.aSuffix[i] = CItems::GetMagicSuffix(pItem, i);
        }
        t.nRarePrefix = CItems::GetRarePrefix(pItem);
        t.nRareSuffix = CItems::GetRareSuffix(pItem);
        const int q = t.nQuality;
        t.nFileIndex = (q == 7 || q == 5 || q == 3 || q == 1) ? CItems::GetItemDataFileIndex(pItem) : 0;
        t.nSockets = (int)CItems::GetSocketsCount(pItem);
        t.nEthereal = (CItems::GetItemDataD2ItemFlag(pItem) & ITEMFLAG_ETHEREAL) ? 1 : 0;
    }
    t.nQuantity = D2Common::Stats::StatsEx::UnitGetStatValueUnchecked(pItem, bGold ? UNITSTAT_gold : UNITSTAT_quantity, 0);
    return t;
}

// libd2's C API, loaded from the library CMake found (REDIVIVUS_LIBD2_ITEM_LIBRARY).
struct Libd2Api {
    decltype(&d2item_create) create = nullptr;
    decltype(&d2item_destroy) destroy = nullptr;
    decltype(&d2item_roll) roll = nullptr;
};

bool LoadLibd2(Libd2Api & api) {
    void * pLib = dlopen(REDIVIVUS_LIBD2_ITEM_LIBRARY, RTLD_NOW | RTLD_LOCAL);
    if (!pLib) {
        MESSAGE("cannot load " << std::string(REDIVIVUS_LIBD2_ITEM_LIBRARY) << ": " << std::string(dlerror()));
        return false;
    }
    api.create = (decltype(api.create))dlsym(pLib, "d2item_create");
    api.destroy = (decltype(api.destroy))dlsym(pLib, "d2item_destroy");
    api.roll = (decltype(api.roll))dlsym(pLib, "d2item_roll");
    return api.create && api.destroy && api.roll;
}

// libd2 is the secondary: its differences are reported (by treasure class, by the first field
// that differs, and the first case of each class), and do not fail the run.
TEST_CASE("libd2: the clean-room item port rolls the drops this tree rolls" * doctest::may_fail()) {
    ITEM_TEST_REQUIRE_GAME();
    Libd2Api api;
    REQUIRE(LoadLibd2(api));
    D2ItemCtx * pLibd2 = api.create();
    REQUIRE_MESSAGE(pLibd2, "d2item_create failed");
    const int kMagicFind[] = { 0, 300 };
    const int kLevels[] = { 8, 30, 60, 85 };
    int nCases = 0;
    int nDiffering = 0;
    int nItems = 0;
    std::vector<std::pair<std::string, int>> byField;
    // The tree's side of every drop as a case of itemroll.cases' kind, for a run of the original
    // engine to roll as well (RD_ITEMROLL_LIBD2_CASES_OUT=<file>).
    std::vector<ItemCase> treeCases;
    for (const char * szTC : kLibd2TreasureClasses) {
        D2ParsedTreasureClassStrc * pTC = D2Common::DATATBLS::MonsterTbls::TcFindTreasureClassByName(const_cast<char *>(szTC));
        if (!pTC) {
            MESSAGE("no treasure class " << std::string(szTC) << " in the tables");
            continue;
        }
        const uint16_t nTC = (uint16_t)(pTC - CItems::sgptDataTable->pParsedTreasureClass);
        const int nDifferingBefore = nDiffering;
        const int nCasesBefore = nCases;
        for (int nMagicFind : kMagicFind) {
            for (int nLevel : kLevels) {
                for (uint32_t nRun = 0; nRun < 6; nRun++) {
                    const uint32_t nSeed = MixSeed(nTC * 31 + (uint32_t)nLevel, nRun * 7 + (uint32_t)nMagicFind);
                    nCases++;
                    D2ItemDrop aLib[16];
                    const int32_t nLib = api.roll(pLibd2, nSeed, szTC, nLevel, nMagicFind, aLib, 16);

                    ItemCase tCase;
                    tCase.eKind = ItemCase::kTreasureClass;
                    tCase.nGameSeed = nSeed ^ 0x5eed;
                    tCase.nLevel = nLevel;
                    tCase.nTC = nTC;
                    tCase.nMagicFind = nMagicFind;
                    tCase.nVictimSeed = nSeed;
                    char szCaseKey[96];
                    snprintf(szCaseKey, sizeof(szCaseKey), "libd2 %u mf%d l%d s%08x", (unsigned)nTC, nMagicFind, nLevel, nSeed);
                    tCase.sKey = szCaseKey;
                    treeCases.push_back(tCase);
                    ResetGameRolls(nSeed ^ 0x5eed, 0);
                    D2Game::GAME::Server::SetStat(gEngine.pVictim, UNITSTAT_level, nLevel);
                    D2Game::GAME::Server::SetStat(gEngine.pAttacker, UNITSTAT_item_magicbonus, nMagicFind);
                    D2Common::Seed::InitSeedParam666(&gEngine.pVictim->sSeed, (int32_t)nSeed);
                    D2UnitStrc * aDrops[16] = {};
                    int nDrops = 0;
                    Drop::RollItemAndGetTreasureClass(gEngine.pGame, gEngine.pVictim, gEngine.pAttacker, nTC,
                        QUALITY_INVALID, nLevel, FALSE, aDrops, &nDrops, 16);

                    std::vector<std::string> tree;
                    std::vector<std::string> lib;
                    for (int i = 0; i < nDrops && i < 16; i++) {
                        tree.push_back(Libd2Line(FromTree(aDrops[i])));
                        FreeItem(aDrops[i]);
                    }
                    for (int i = 0; i < nLib && i < 16; i++) {
                        if (aLib[i].kind == 1 || aLib[i].kind == 2 || aLib[i].kind == 3) {
                            lib.push_back(Libd2Line(FromLibd2(aLib[i])));
                        }
                    }
                    nItems += (int)tree.size();
                    if (tree != lib) {
                        nDiffering++;
                        size_t i = 0;
                        while (i < tree.size() && i < lib.size() && tree[i] == lib[i]) {
                            i++;
                        }
                        const std::string t = i < tree.size() ? tree[i] : std::string("(none)");
                        const std::string l = i < lib.size() ? lib[i] : std::string("(none)");
                        std::string sField = i < tree.size() && i < lib.size() ? FirstDifference(t, l) : std::string("drop count");
                        sField = sField.substr(0, sField.find(','));
                        auto it = std::find_if(byField.begin(), byField.end(), [&](const std::pair<std::string, int> & e) { return e.first == sField; });
                        if (it == byField.end()) {
                            byField.emplace_back(sField, 1);
                        } else {
                            it->second++;
                        }
                        if (nDiffering - nDifferingBefore <= 1) {
                            char szKey[160];
                            snprintf(szKey, sizeof(szKey), "%s mlvl %d mf %d seed %08x: drop %d of %d (libd2 %d)", szTC, nLevel,
                                nMagicFind, nSeed, (int)i, (int)tree.size(), (int)lib.size());
                            MESSAGE(std::string(szKey) << ", " << FirstDifference(t, l) << "\n  tree:  " << t << "\n  libd2: " << l);
                        }
                    }
                }
            }
        }
        MESSAGE(std::string(szTC) << ": " << nDiffering - nDifferingBefore << " of " << nCases - nCasesBefore << " drops differ");
    }
    api.destroy(pLibd2);
    const char * szCasesOut = getenv("RD_ITEMROLL_LIBD2_CASES_OUT");
    if (szCasesOut && *szCasesOut) {
        FILE * f = fopen(HostPath(szCasesOut).c_str(), "wb");
        REQUIRE(f != nullptr);
        for (const std::string & s : CaseFileLines(treeCases)) {
            fprintf(f, "%s\n", s.c_str());
        }
        fclose(f);
        MESSAGE("wrote " << treeCases.size() << " cases to " << std::string(szCasesOut));
    }
    for (const auto & e : byField) {
        MESSAGE("first difference in " << e.first << ": " << e.second << " drops");
    }
    MESSAGE(nDiffering << " of " << nCases << " drops differ (" << nItems << " items from the tree)");
    CHECK(nDiffering == 0);
}
#endif

}  // namespace
