// Redivivus' own code, not recovered from any Blizzard binary.
//
// A player's pet lists (PlayerPets.cpp): the per-type caps from PetType.txt and the skills,
// registering a monster as a pet (SkillResummonPet, RecastPetAndAssign), the oldest pet dying when
// the cap is reached, the hireling's dead-and-revived bookkeeping, the roster packets 0x7A and
// 0x81, and removing pets again. The monsters come from d2game_units/units_world.h.
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"
#include "Redivivus/Server/test/engine/d2game_units/units_world.h"

#include "Source/globals/globals.h"
#include "Source/D2Client/D2ClientStrc.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2SkillsTxt.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Skills/Skills.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Game/D2Game.h"
#include "Source/D2Game/Player/PlayerPets.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Source/D2Headers/D2UnitAccess.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

#include <vector>

using namespace D2GamePlayersTest;

namespace D2GamePlayer2Pets {

namespace Pets = D2Game::PLAYER::PlayerPets;

constexpr int32_t kHireable = 7;  // PetType.txt row 7, "hireable": the mercenary list.

int32_t PetTypeCount() {
    return D2Common::ITEMS::Items::sgptDataTable->nTxtPetTypeSize;
}

D2PetTypeTxt * PetType(int32_t n) {
    return Pets::GetPetTypeTxtById(n);
}

// A pet type of no group and not the hireling's, whose "range" and "warp" flags are as asked.
int32_t FindPetType(bool bWarp, bool bRange) {
    for (int32_t n = 2; n < PetTypeCount(); n++) {
        D2PetTypeTxt * p = PetType(n);
        if (n != kHireable && p && p->group <= 0 && (p->aFlagBytes[0] & 1) == (bWarp ? 1 : 0) && ((p->aFlagBytes[0] >> 1) & 1) == (bRange ? 1 : 0)) {
            return n;
        }
    }
    return -1;
}

D2UnitStrc * SpawnPet(int nDx) {
    d2game_units::World * pWorld = d2game_units::GetWorld();
    return D2Game::Monsters::Spawn::SpawnMonster(pWorld->pGame, pWorld->pRoom, 0, pWorld->nX + nDx, pWorld->nY, 1);
}

int32_t ListCount(D2UnitStrc * pUnit, int32_t nType) {
    D2UnitDataPlayerStrc * pData = D2Common::Units::GetPlayerData(pUnit);
    return pData->pPets ? pData->pPets->pPetList[nType].nPets2 : -1;
}

void __fastcall CountPet(::SGAMEDATA *, D2UnitStrc *, D2UnitStrc *, void * pArg) {
    ++*(int *)pArg;
}

}  // namespace D2GamePlayer2Pets

using namespace D2GamePlayer2Pets;

TEST_CASE("d2game player: new pet lists take each type's PetType.txt basemax") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "TestP2PetMax");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    Pets::AllocPets(tPlayer.pGame, pUnit);
    REQUIRE(D2Common::Units::GetPlayerData(pUnit)->pPets != nullptr);
    for (int32_t n = 0; n < PetTypeCount(); n++) {
        INFO("pet type " << n);
        // PetsSetMaxAndTrimExcess sets type 1 only to a base of exactly 1; AllocPets starts at 0.
        const int32_t nBase = PetType(n)->basemax;
        CHECK(Pets::GetPetTypeMaxCount(pUnit, n) == ((n != 1 || nBase == 1) ? nBase : 0));
    }
    CHECK(Pets::GetPetTypeMaxCount(pUnit, PetTypeCount()) == 0);
    CHECK(Pets::GetPetTypeTxtById(-1) == nullptr);
    CHECK(Pets::GetPetTypeTxtById(PetTypeCount()) == nullptr);
    CHECK(Pets::PetsGetTotalPetCount(pUnit) == 0);
    CHECK(Pets::PetsHasMercenary(tPlayer.pGame, pUnit) == 0);
    // A sorceress has no summoning skill: recalculating keeps every base.
    Pets::PetsRecalculateAllPetLimits(tPlayer.pGame, pUnit);
    CHECK(Pets::GetPetTypeMaxCount(pUnit, kHireable) == (int)PetType(kHireable)->basemax);
}

TEST_CASE("d2game player: the necromancer's skeleton cap comes from Raise Skeleton's petmax") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(5, "TestP2PetNec");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    char szFile[] = "pets_test";
    D2Common::Skills::AddSkill(pUnit, (eD2Skills)70, 1, 0, szFile, 0);
    D2SkillStrc * pSkill = D2Common::Skills::GetSkillByEnum(pUnit, (eD2Skills)70);
    REQUIRE(pSkill != nullptr);
    const int32_t nType = D2Common::Skills::GetSkillsTxt(pSkill)->pettype;
    REQUIRE(nType > 0);
    Pets::PetsRecalculateAllPetLimits(tPlayer.pGame, pUnit);
    // Skills.txt, Raise Skeleton petmax: (lvl < 4) ? lvl : (2 + lvl / 3); level 1 gives 1.
    CHECK(Pets::GetPetTypeMaxCount(pUnit, nType) == 1);
    D2Common::Skills::AddSkill(pUnit, (eD2Skills)70, 6, 0, szFile, 0);
    Pets::PetsRecalculateAllPetLimits(tPlayer.pGame, pUnit);
    CHECK(Pets::GetPetTypeMaxCount(pUnit, nType) == 4);
}

TEST_CASE("d2game player: a registered pet is found, listed and replaced at the cap") {
    UNITS_TEST_REQUIRE_WORLD();
    TestPlayer tPlayer(5, "TestP2Pets");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2UnitStrc * pUnit = tPlayer.pUnit;
    Pets::AllocPets(pGame, pUnit);
    const int32_t nType = FindPetType(false, false);
    REQUIRE(nType > 0);
    D2UnitStrc * pFirst = SpawnPet(0);
    REQUIRE(pFirst != nullptr);
    const uint32_t nFirst = UnitGetId(pFirst);
    tPlayer.Drain();
    Pets::SkillResummonPet(pGame, pUnit, pFirst, nType, 2);
    CHECK(Pets::GetPetTypeMaxCount(pUnit, nType) == 2);
    CHECK(ListCount(pUnit, nType) == 1);
    CHECK(Pets::PetsGetTotalPetCount(pUnit) == 1);
    CHECK(Pets::GetOwnersPetType(pUnit, nFirst) == nType);
    CHECK(Pets::GetUnitPetByTypeId(pGame, pUnit, nType, 0) == pFirst);
    D2PetDataStrc * pData = Pets::GetPlayersPetData(pUnit, nFirst);
    REQUIRE(pData != nullptr);
    CHECK(pData->nSeed == 0);
    // Everyone is told with 0x7A [action 1][type][class][owner][pet].
    std::vector<uint8_t> aPet = FindFramedPacket(tPlayer.Drain(), 0x7a, 13);
    REQUIRE(aPet.size() == 13);
    CHECK(aPet[1] == 1);
    CHECK(aPet[2] == nType);
    CHECK(ReadU16(&aPet[3]) == 0);
    CHECK(ReadU32(&aPet[5]) == UnitGetId(pUnit));
    CHECK(ReadU32(&aPet[9]) == nFirst);
    // Seed, name and type are stored by GUID.
    D2PetDataStrc tNew = {0x1234, 0x56, 3};
    Pets::PetsUpdatePetData(pUnit, nType, nFirst, &tNew);
    CHECK(pData->nSeed == 0x1234);
    CHECK(pData->nNameId == 0x56);
    CHECK(pData->nType == 3);
    int nCount = 0;
    Pets::PetsForEach(pGame, pUnit, CountPet, &nCount);
    CHECK(nCount == 1);
    // The roster to a client: one 0x7A per live non-hireling pet.
    Pets::SendPetListToClient(tPlayer.pClient, pUnit);
    aPet = FindFramedPacket(tPlayer.Drain(), 0x7a, 13);
    REQUIRE(aPet.size() == 13);
    CHECK(ReadU32(&aPet[9]) == nFirst);

    // A second pet fits under the cap of 2; a third with the cap at 1 trims to one and then
    // replaces the oldest (sKillPetOnRecast kills the head of the list).
    D2UnitStrc * pSecond = SpawnPet(2);
    REQUIRE(pSecond != nullptr);
    const uint32_t nSecond = UnitGetId(pSecond);
    Pets::SkillResummonPet(pGame, pUnit, pSecond, nType, 2);
    CHECK(ListCount(pUnit, nType) == 2);
    CHECK(Pets::GetUnitPetByTypeId(pGame, pUnit, nType, 0) == pFirst);
    D2UnitStrc * pThird = SpawnPet(4);
    REQUIRE(pThird != nullptr);
    const uint32_t nThird = UnitGetId(pThird);
    Pets::SkillResummonPet(pGame, pUnit, pThird, nType, 1);
    CHECK(ListCount(pUnit, nType) == 1);
    CHECK(Pets::GetOwnersPetType(pUnit, nFirst) == 0);
    CHECK(Pets::GetOwnersPetType(pUnit, nSecond) == 0);
    CHECK(Pets::GetOwnersPetType(pUnit, nThird) == nType);
    CHECK(Pets::GetPlayersPetData(pUnit, nFirst) == nullptr);

    // A dead pet of an ordinary type leaves the list (PetsHandleDeadPet answers "not tracked").
    CHECK(Pets::PetsHandleDeadPet(pGame, pUnit, pThird) == 0);
    CHECK(ListCount(pUnit, nType) == 0);
    CHECK(Pets::PetsGetTotalPetCount(pUnit) == 0);
    CHECK(Pets::GetUnitPetByTypeId(pGame, pUnit, nType, 1) == nullptr);
    // Not a pet: nothing to remove.
    Pets::RemovePetByGuidAndNotify(pGame, pUnit, 0x7ffffff5, 0);
    CHECK(Pets::PetsResummonPetByUnit(pGame, pUnit, pThird) == 0);
    Pets::AllocPets(pGame, pUnit);
}

TEST_CASE("d2game player: the hireling is marked dead, revived and freed with the lists") {
    UNITS_TEST_REQUIRE_WORLD();
    TestPlayer tPlayer(1, "TestP2Merc");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2UnitStrc * pUnit = tPlayer.pUnit;
    Pets::AllocPets(pGame, pUnit);
    REQUIRE(Pets::GetPetTypeMaxCount(pUnit, kHireable) >= 1);
    D2UnitStrc * pMerc = SpawnPet(0);
    REQUIRE(pMerc != nullptr);
    const uint32_t nMerc = UnitGetId(pMerc);
    D2PetDataStrc tData = {0x4242, 0x17, 2};
    tPlayer.Drain();
    Pets::RecastPetAndAssign(pGame, pUnit, pMerc, kHireable, &tData);
    CHECK(Pets::PetsHasMercenary(pGame, pUnit) == 1);
    CHECK(Pets::GetOwnersPetType(pUnit, nMerc) == kHireable);
    D2PetDataStrc * pData = Pets::GetPlayersPetData(pUnit, nMerc);
    REQUIRE(pData != nullptr);
    CHECK(pData->nSeed == 0x4242);
    CHECK(pData->nNameId == 0x17);
    CHECK(pData->nType == 2);
    // With a seed the update is 0x81 [type 7][class][owner][pet][seed][name].
    std::vector<uint8_t> aMerc = FindFramedPacket(tPlayer.Drain(), 0x81, 20);
    REQUIRE(aMerc.size() == 20);
    CHECK(aMerc[1] == kHireable);
    CHECK(ReadU32(&aMerc[4]) == UnitGetId(pUnit));
    CHECK(ReadU32(&aMerc[8]) == nMerc);
    CHECK(ReadU32(&aMerc[12]) == 0x4242);
    CHECK(ReadU32(&aMerc[16]) == 0x17);
    Pets::SendPetListToClient(tPlayer.pClient, pUnit);
    aMerc = FindFramedPacket(tPlayer.Drain(), 0x81, 20);
    REQUIRE(aMerc.size() == 20);
    CHECK(ReadU32(&aMerc[12]) == 0x4242);

    // The hireling's death keeps its node, flagged dead, and tells the owner the revive cost (0x9B).
    Pets::ServerUnitRemovePetFromUnit(pGame, pUnit, pMerc);
    CHECK(Pets::GetOwnersPetType(pUnit, nMerc) == kHireable);
    CHECK(Pets::GetUnitPetByTypeId(pGame, pUnit, kHireable, 0) == nullptr);
    CHECK(Pets::GetUnitPetByTypeId(pGame, pUnit, kHireable, 1) == pMerc);
    std::vector<uint8_t> aCost = FindFramedPacket(tPlayer.Drain(), 0x9b, 7);
    REQUIRE(aCost.size() == 7);
    CHECK(ReadU16(&aCost[1]) == 0x17);
    int nCount = 0;
    Pets::PetsForEach(pGame, pUnit, CountPet, &nCount);
    CHECK(nCount == 0);
    CHECK(Pets::PetsHandleDeadPet(pGame, pUnit, pMerc) == 1);
    // Revived: the flag is cleared and the pet is live again.
    CHECK(Pets::PetsResummonPetByUnit(pGame, pUnit, pMerc) == 1);
    CHECK(Pets::GetUnitPetByTypeId(pGame, pUnit, kHireable, 0) == pMerc);
    // Freeing the lists frees the hireling's unit (FreePets passes "hireable" for type 7).
    Pets::FreePets(pGame, pUnit);
    CHECK(D2Common::Units::GetPlayerData(pUnit)->pPets == nullptr);
    CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_MONSTER, nMerc) == nullptr);
    CHECK(Pets::PetsGetTotalPetCount(pUnit) == 0);
    CHECK(Pets::GetPlayersPetData(pUnit, nMerc) == nullptr);
    CHECK(Pets::GetOwnersPetType(pUnit, nMerc) == 0);
    Pets::AllocPets(pGame, pUnit);
}

TEST_CASE("d2game player: managing pets by type warps, prunes far ones or frees the rest") {
    UNITS_TEST_REQUIRE_WORLD();
    TestPlayer tPlayer(5, "TestP2PetMgr");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2UnitStrc * pUnit = tPlayer.pUnit;
    Pets::AllocPets(pGame, pUnit);
    // The Blood Moor monsters are farther than 40 tiles (0x640 squared) from the town player.
    const int32_t nWarp = FindPetType(true, false);
    const int32_t nRange = FindPetType(false, true);
    const int32_t nNone = FindPetType(false, false);
    REQUIRE(nWarp > 0);
    REQUIRE(nRange > 0);
    REQUIRE(nNone > 0);
    D2UnitStrc * pWarped = SpawnPet(0);
    D2UnitStrc * pFar = SpawnPet(2);
    D2UnitStrc * pFreed = SpawnPet(4);
    REQUIRE(pWarped != nullptr);
    REQUIRE(pFar != nullptr);
    REQUIRE(pFreed != nullptr);
    const uint32_t nWarped = UnitGetId(pWarped);
    const uint32_t nFar = UnitGetId(pFar);
    const uint32_t nFreed = UnitGetId(pFreed);
    Pets::SkillResummonPet(pGame, pUnit, pWarped, nWarp, 5);
    Pets::SkillResummonPet(pGame, pUnit, pFar, nRange, 5);
    Pets::SkillResummonPet(pGame, pUnit, pFreed, nNone, 5);
    REQUIRE(Pets::PetsGetTotalPetCount(pUnit) == 3);
    POINT tAt;
    D2Common::Units::GetCoords(pUnit, &tAt);
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pUnit);
    Pets::PetsManagePetsByType(pGame, pUnit, (uint16_t)tAt.x, (uint16_t)tAt.y);
    // The warping type follows the player into its room and is flagged teleported.
    CHECK(Pets::GetOwnersPetType(pUnit, nWarped) == nWarp);
    CHECK(D2Common::Units::UnitGetRoom(pWarped) == pRoom);
    CHECK((pWarped->eUnitFlagsEx & UNITFLAGEX_TELEPORTED) != 0);
    // The ranged type, too far, and the type with neither flag are taken off the lists.
    CHECK(Pets::GetOwnersPetType(pUnit, nFar) == 0);
    CHECK(Pets::GetOwnersPetType(pUnit, nFreed) == 0);
    CHECK(ListCount(pUnit, nRange) == 0);
    CHECK(ListCount(pUnit, nNone) == 0);
    // SendAllyInfo first prunes dead pets: the warped one is alive and stays.
    Pets::SendAllyInfo(pGame, pUnit);
    CHECK(Pets::GetOwnersPetType(pUnit, nWarped) == nWarp);
    // Freeing all pets by type kills the warped one and recalculates the caps.
    Pets::PetsFreeAllPetsByType(pGame, pUnit);
    CHECK(ListCount(pUnit, nWarp) == 0);
    CHECK(Pets::PetsGetTotalPetCount(pUnit) == 0);
    CHECK(Pets::GetPetTypeMaxCount(pUnit, nNone) == (int)PetType(nNone)->basemax);
}

TEST_CASE("d2game player: the carry-one flag is read from a unique's UniqueItems.txt row") {
    ENGINE_TEST_REQUIRE_DATA();
    // Not an item, or not unique quality: 0.
    CHECK(Pets::GetCarry1FlagOfitem(nullptr) == 0);
    TestPlayer tPlayer(1, "TestP2Carry1");
    REQUIRE(tPlayer.Ok());
    CHECK(Pets::GetCarry1FlagOfitem(tPlayer.pUnit) == 0);
    D2UnitStrc * pItem = D2Common::INVENTORY::Inventory::GetItemByGridOffset(tPlayer.pUnit->pInventory, 4);
    REQUIRE(pItem != nullptr);
    CHECK(Pets::GetCarry1FlagOfitem(pItem) == 0);
    // Made unique (quality 7) with each UniqueItems.txt row in turn: in 1.14d only the three unique
    // charms (Annihilus, Hellfire Torch, Gheed's Fortune) may be carried once; a negative row is 0.
    const int nSavedQuality = D2Common::ITEMS::Items::GetItemQuality(pItem);
    const int nSavedIndex = D2Common::ITEMS::Items::GetItemDataFileIndex(pItem);
    D2Common::ITEMS::Items::SetItemQuality(pItem, QUALITY_UNIQUE);
    D2Common::ITEMS::Items::SetItemDataFileIndex(pItem, (DWORD)-1);
    CHECK(Pets::GetCarry1FlagOfitem(pItem) == 0);
    int nCarry1 = 0;
    const int nRows = D2Common::ITEMS::Items::sgptDataTable->nTxtUniqueItemsSize;
    for (int nRow = 0; nRow < nRows; nRow++) {
        const D2UniqueItemsTxt * pRow = D2Common::ITEMS::Items::sgptDataTable->pTxtUniqueItems + nRow;
        const bool bCharm = strcmp(pRow->index, "Annihilus") == 0 || strcmp(pRow->index, "Hellfire Torch") == 0 ||
                            strcmp(pRow->index, "Gheed's Fortune") == 0;
        D2Common::ITEMS::Items::SetItemDataFileIndex(pItem, (DWORD)nRow);
        INFO("row " << nRow << " " << pRow->index);
        CHECK(Pets::GetCarry1FlagOfitem(pItem) == (bCharm ? 1u : 0u));
        nCarry1 += bCharm ? 1 : 0;
    }
    CHECK(nCarry1 == 3);
    D2Common::ITEMS::Items::SetItemDataFileIndex(pItem, (DWORD)nSavedIndex);
    D2Common::ITEMS::Items::SetItemQuality(pItem, (eD2ItemQuality)nSavedQuality);
}
