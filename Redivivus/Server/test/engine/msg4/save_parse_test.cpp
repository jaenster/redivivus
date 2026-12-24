// Redivivus' own code, not recovered from any Blizzard binary.
//
// PlayerSave's bit-packed item record reader (ParseItemFromBuffer, 1.14d 00532f30) on records built
// bit by bit from the asm's field order: the current format (flag 0x100000) extended and compact,
// with and without the ear sub-record, and the legacy layout that maps an old item index.
#include "Redivivus/Server/test/engine/d2game_player2/save_util.h"

#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Game/D2UnknownItemRelatedStruct.h"
#include "Source/D2Headers/d2_enums.h"

namespace {

namespace PlayerSave = D2Game::PLAYER::PlayerSave;
namespace ItemTbls = D2Common::DATATBLS::ItemTbls;

// Fog's bit buffer reads least significant bit first (ReadUnsigned 00411020); the writer packs the
// same way. The reader is given 0x40 bytes, so the buffer is padded to that.
struct Bits {
    std::vector<uint8_t> a = std::vector<uint8_t>(0x48, 0);
    size_t nPos = 0;
    Bits & Put(uint32_t nValue, int nBits) {
        for (int i = 0; i < nBits; i++, nPos++) {
            if ((nValue >> i) & 1) {
                a[nPos >> 3] |= (uint8_t)(1u << (nPos & 7));
            }
        }
        return *this;
    }
    // The byte count GetNextPositon (00410e90) answers: the current byte, plus one for a partial one.
    int32_t Bytes() const { return (int32_t)((nPos + 7) / 8); }
};

uint32_t Code(const char * sz) {
    return (uint32_t)(uint8_t)sz[0] | (uint32_t)(uint8_t)sz[1] << 8 | (uint32_t)(uint8_t)sz[2] << 16 | (uint32_t)(uint8_t)sz[3] << 24;
}

uint32_t CodeOf(const D2UnknownItemRelatedStruct & t) {
    uint32_t n;
    memcpy(&n, t.szCode, 4);
    return n;
}

// The items.txt code of a class id, read back from the merged table: a parse's class id is checked
// by the row it names.
uint32_t RowCode(uint32_t nClass) {
    D2ItemsTxt * pRow = ItemTbls::ItemsGetLine(nClass);
    return pRow ? (uint32_t)pRow->dwCode : 0;
}

int32_t Parse(D2UnknownItemRelatedStruct & t, Bits & b) {
    memset(&t, 0x5a, sizeof(t));
    return PlayerSave::ParseItemFromBuffer(&t, (char *)b.a.data());
}

}  // namespace

TEST_CASE("msg4: an extended current-format item record reads every field in order") {
    ENGINE_TEST_REQUIRE_DATA();
    Bits b;
    // flags, format 10, code 32, equip 5, storage 3, ilvl 12, mode 3, quality 4, price s20,
    // durability 8, max 8, x 5, y 3, file index s10, init seed 32, mod seed 32, page 8.
    b.Put(ITEM_FLAG_100000 | ITEM_FLAG_IDENTIFIED, 32).Put(0x65, 10).Put(Code("hax "), 32).Put(4, 5).Put(5, 3).Put(0xa63, 12);
    b.Put(2, 3).Put(7, 4).Put(0xffffe, 20).Put(0x81, 8).Put(0xfe, 8).Put(9, 5).Put(3, 3).Put(0x3fd, 10);
    b.Put(0x12345678, 32).Put(0x9abcdef0, 32).Put(0x44, 8);
    D2UnknownItemRelatedStruct t;
    const int32_t nRead = Parse(t, b);
    // 227 bits: 28 whole bytes and three bits of the 29th.
    CHECK(nRead == 29);
    CHECK(nRead == b.Bytes());
    CHECK(t.neD2ItemFlag == (ITEM_FLAG_100000 | ITEM_FLAG_IDENTIFIED));
    // The asm keeps the low byte of the format (and of ilvl, durability and position): & 0xff.
    CHECK(t.wItemFormat == 0x65);
    CHECK(CodeOf(t) == Code("hax "));
    CHECK(t.nEquipLoc == 4);
    CHECK(t.nStorageType == 5);
    CHECK(t.nItemLevel == 0x63);
    CHECK(t.Mode == 2);
    CHECK(t.eQuality == 7);
    // The price and the file index are sign extended (ReadSigned 00411030).
    CHECK(t.nPriceMaybe == -2);
    CHECK(t.durability == 0x81);
    CHECK(t.maxDurability == 0xfe);
    CHECK(t.nPosX == 9);
    CHECK(t.nPosY == 3);
    CHECK(t.dwFileIndex == -3);
    CHECK(t.nInitSeed == 0x12345678u);
    CHECK(t.nModSeed == 0x9abcdef0u);
    CHECK(t.pageMaybe == 0x44);
    // The class id comes from the code: weapons.txt's first row is the hand axe.
    CHECK(RowCode(t.nItemClassid) == Code("hax "));
    CHECK(t.bGrade == 0);
}

TEST_CASE("msg4: a compact current-format record reads the short layout and the code") {
    ENGINE_TEST_REQUIRE_DATA();
    Bits b;
    // flags, format 10, equip 5, mode 3, x 5, y 3, page 8, code 32 (no ear flag).
    b.Put(ITEM_FLAG_100000 | ITEM_FLAG_COMPACT, 32).Put(0x60, 10).Put(0x1f, 5).Put(6, 3).Put(0x11, 5).Put(5, 3).Put(0x88, 8).Put(Code("hp1 "), 32);
    D2UnknownItemRelatedStruct t;
    const int32_t nRead = Parse(t, b);
    // 98 bits: 13 bytes.
    CHECK(nRead == 13);
    CHECK(t.wItemFormat == 0x60);
    CHECK(t.nEquipLoc == 0x1f);
    // A compact record has no level field: the reader sets 1.
    CHECK(t.nItemLevel == 1);
    CHECK(t.Mode == 6);
    CHECK(t.nPosX == 0x11);
    CHECK(t.nPosY == 5);
    CHECK((uint8_t)t.pageMaybe == 0x88);
    CHECK(CodeOf(t) == Code("hp1 "));
    CHECK(RowCode(t.nItemClassid) == Code("hp1 "));
    // Fields of the extended layout are cleared (the memset of 0x48 bytes).
    CHECK(t.nStorageType == 0);
    CHECK(t.nInitSeed == 0);
    CHECK(t.nPriceMaybe == 0);
}

TEST_CASE("msg4: a compact ear record reads the class, the level and sixteen name characters") {
    ENGINE_TEST_REQUIRE_DATA();
    Bits b;
    b.Put(ITEM_FLAG_100000 | ITEM_FLAG_COMPACT | ITEM_FLAG_BODYPART, 32).Put(0x60, 10).Put(0, 5).Put(0, 3).Put(2, 5).Put(1, 3).Put(0, 8);
    // ear: class 3, level 8, then always 16 seven-bit characters (no stop at the NUL).
    b.Put(4, 3).Put(0x63, 8);
    const char kName[16] = {'D', 'i', 'a', 'b', 'l', 'o', 0, 'X', 'Y', 'Z', 0, 0, 0, 0, 0, 'Q'};
    for (int i = 0; i < 16; i++) {
        b.Put((uint8_t)kName[i], 7);
    }
    D2UnknownItemRelatedStruct t;
    const int32_t nRead = Parse(t, b);
    // 66 bits of the compact head, 11 of class and level, 112 of name: 189 bits, 24 bytes.
    CHECK(nRead == 24);
    CHECK(CodeOf(t) == Code("ear "));
    CHECK(RowCode(t.nItemClassid) == Code("ear "));
    CHECK(t.dwFileIndex == 4);
    CHECK(t.bGrade == 0x63);
    CHECK(memcmp(t.szCustomName, kName, 16) == 0);
    CHECK(t.nPosX == 2);
    CHECK(t.nPosY == 1);
}

TEST_CASE("msg4: a legacy record maps its old item index and answers 0x19") {
    ENGINE_TEST_REQUIRE_DATA();
    // equip 5, storage 3, ilvl 12, old index s10, mode 3, quality 4, price s20, durability 8, max 8,
    // x 5, y 3, file index s10, init seed 32, mod seed 32, page 8.
    auto Legacy = [](Bits & b, uint32_t nOldIndex) {
        b.Put(ITEM_FLAG_IDENTIFIED, 32).Put(1, 5).Put(2, 3).Put(0x7ff, 12).Put(nOldIndex, 10).Put(3, 3).Put(4, 4).Put(100, 20);
        b.Put(20, 8).Put(30, 8).Put(6, 5).Put(2, 3).Put(0x200, 10).Put(0xdeadbeef, 32).Put(0xcafef00d, 32).Put(0, 8);
    };
    Bits b;
    Legacy(b, 0);
    D2UnknownItemRelatedStruct t;
    // The legacy reader answers the fixed record size 0x19 whatever it read.
    CHECK(Parse(t, b) == 0x19);
    CHECK(t.wItemFormat == 0);
    CHECK(t.nEquipLoc == 1);
    CHECK(t.nStorageType == 2);
    CHECK(t.nItemLevel == 0xff);
    CHECK(t.Mode == 3);
    CHECK(t.eQuality == 4);
    CHECK(t.nPriceMaybe == 100);
    CHECK(t.durability == 20);
    CHECK(t.maxDurability == 30);
    CHECK(t.nPosX == 6);
    CHECK(t.nPosY == 2);
    CHECK(t.dwFileIndex == -512);
    CHECK(t.nInitSeed == 0xdeadbeefu);
    CHECK(t.nModSeed == 0xcafef00du);
    // Old index 0 is the first items.txt row of version 0 (the old-to-current map, ItemTbls'
    // loader): the hand axe, and the code is that row's.
    CHECK(CodeOf(t) == Code("hax "));
    CHECK(RowCode(t.nItemClassid) == Code("hax "));

    // A negative old index (10 bits all set) names no item: no code, class id -1.
    Bits b2;
    Legacy(b2, 0x3ff);
    CHECK(Parse(t, b2) == 0x19);
    CHECK(CodeOf(t) == 0);
    CHECK(t.nItemClassid == 0xffffffffu);
}

TEST_CASE("msg4: a legacy ear record stops its name at the NUL") {
    ENGINE_TEST_REQUIRE_DATA();
    Bits b;
    // equip 5, a skipped s10, mode 3, x 5, y 3, class s10, page 8, level 8, then up to 16 chars.
    b.Put(ITEM_FLAG_BODYPART, 32).Put(3, 5).Put(0x155, 10).Put(1, 3).Put(7, 5).Put(4, 3).Put(2, 10).Put(0x22, 8).Put(0x50, 8);
    b.Put('A', 7).Put('b', 7).Put(0, 7).Put('Z', 7);
    D2UnknownItemRelatedStruct t;
    CHECK(Parse(t, b) == 0x19);
    CHECK(t.nEquipLoc == 3);
    CHECK(t.nItemLevel == 1);
    CHECK(t.Mode == 1);
    CHECK(t.nPosX == 7);
    CHECK(t.nPosY == 4);
    CHECK(t.dwFileIndex == 2);
    CHECK(t.pageMaybe == 0x22);
    CHECK(t.bGrade == 0x50);
    CHECK(strcmp(t.szCustomName, "Ab") == 0);
    // The character after the NUL is not read: the rest of the name stays cleared.
    CHECK(t.szCustomName[3] == 0);
    CHECK(CodeOf(t) == Code("ear "));
    CHECK(RowCode(t.nItemClassid) == Code("ear "));
}
