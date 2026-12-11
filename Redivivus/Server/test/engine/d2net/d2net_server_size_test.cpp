// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Net's packet size classifiers (cases of redivivus_engine_test, engine_test.h): the size of a
// server-to-client packet (GetIncomingPacketSizeFromTableAndVariableSize, 1.14d mac 002dd8fe), of
// a client-to-server packet (GetOutgoingPacketSizeFromTableAndVariableSize), the QServer
// classifier on top of the latter (CheckIfPacketSizeIsCorrect), and the connection-type and
// game-token helpers. The 0x14/0x15 chat size is chat_size_test.cpp's.
//
// The fixed sizes are the documented 1.13c/1.14d D2GS protocol (identical in both versions): the
// per-opcode size arrays every 1.13 packet tool carries, and the packet layouts named per case.
#include "Source/D2Net/Src/Server.h"
#include "Source/D2Net/D2Net.globals.h"
#include "Source/D2Net/Src/Server.data.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

namespace {

namespace Net = D2Net::Game::Server;

// The name and the message of the 0x26 cases, each NUL-terminated (7 bytes).
const char kChatStrings[] = "Bob\0hi";

const int kUntouched = -12345;

struct OpSize {
    uint8_t nOpcode;
    int nSize;
};

// Server-to-client packets of a fixed size (D2GS protocol, 1.13c/1.14d).
const OpSize kServerFixed[] = {
    {0x00, 1},   // game loading
    {0x01, 8},   // game flags
    {0x02, 1},   // load successful
    {0x03, 12},  // load act
    {0x04, 1},   // load complete
    {0x05, 1},   // unload complete
    {0x06, 1},   // game exit successful
    {0x07, 6},   // map reveal
    {0x08, 6},   // map hide
    {0x09, 11},  // assign level warp
    {0x0a, 6},   // remove object
    {0x0b, 6},   // game handshake
    {0x0c, 9},   // npc hit
    {0x0d, 13},  // player stop
    {0x0e, 12},  // object state
    {0x0f, 16},  // player move
    {0x10, 16},  // player to target
    {0x11, 8},   // report kill
    {0x12, 26},
    {0x13, 14},
    {0x14, 18},
    {0x15, 11},  // reassign player
    {0x18, 15},  // life and mana
    {0x19, 2},   // gold to inventory (byte)
    {0x1a, 2},   // add experience (byte)
    {0x1b, 3},   // add experience (word)
    {0x1c, 5},   // add experience (dword)
    {0x1d, 3},   // base attribute (byte)
    {0x1e, 4},   // base attribute (word)
    {0x1f, 6},   // base attribute (dword)
    {0x20, 10},  // attribute update
    {0x21, 12},  // update item oskill
    {0x22, 12},  // update item skill
    {0x23, 13},  // set skill
    {0x24, 90},
    {0x25, 90},
    {0x27, 40},  // npc info
    {0x28, 103}, // quest info
    {0x29, 97},  // game quest info
    {0x2a, 15},  // npc transaction
    {0x2c, 8},   // play sound
    {0x3f, 8},   // use stackable item
    {0x40, 13},  // item ability
    {0x42, 6},   // clear cursor
    {0x45, 13},
    {0x47, 11},  // relator 1
    {0x48, 11},  // relator 2
    {0x4c, 16},  // unit use skill on target
    {0x4d, 17},  // unit cast skill
    {0x4e, 7},   // merc for hire
    {0x4f, 1},   // start merc list
    {0x50, 15},
    {0x51, 14},  // assign object
    {0x52, 42},  // quest log info
    {0x53, 10},  // darkness
    {0x54, 3},
    {0x57, 14},
    {0x58, 7},
    {0x59, 26},  // assign player
    {0x5a, 40},  // event messages
    {0x5c, 5},   // player left game
    {0x5d, 6},   // quest item state
    {0x5e, 38},
    {0x5f, 5},
    {0x60, 7},   // townportal state
    {0x61, 2},
    {0x62, 7},
    {0x63, 21},  // waypoint menu
    {0x65, 7},   // player kill count
    {0x66, 7},
    {0x67, 16},  // npc move
    {0x68, 21},  // npc move to target
    {0x69, 12},  // npc state
    {0x6a, 12},
    {0x6b, 16},  // npc action
    {0x6c, 16},  // npc attack
    {0x6d, 10},  // npc stop
    {0x6e, 1},
    {0x6f, 1},
    {0x70, 1},
    {0x71, 1},
    {0x72, 1},
    {0x73, 32},
    {0x74, 10},  // player corpse assign
    {0x75, 13},  // player party info
    {0x76, 6},   // player in proximity
    {0x77, 2},   // button action
    {0x78, 21},  // trade accepted
    {0x79, 6},   // gold in trade
    {0x7a, 13},  // summon log
    {0x7b, 8},   // assign hotkey
    {0x7c, 6},   // use scroll
    {0x7d, 18},  // set item state
    {0x7e, 5},
    {0x7f, 10},  // ally party info
    {0x81, 20},  // assign merc
    {0x82, 29},  // portal ownership
    {0x89, 2},   // unique events
    {0x8a, 6},   // npc wants interact
    {0x8b, 6},   // player relationship
    {0x8c, 11},  // relationship update
    {0x8d, 7},   // assign player to party
    {0x8e, 10},  // corpse assign
    {0x8f, 33},  // pong
    {0x90, 13},  // party automap info
    {0x91, 26},
    {0x92, 6},
    {0x93, 8},
    {0x95, 13},  // life, mana and position update
    {0x96, 9},   // walk verify
    {0x97, 1},   // weapon switch
    {0x98, 7},
    {0x99, 16},  // skill triggered
    {0x9a, 17},
    {0x9b, 7},
    {0x9e, 7},   // merc attribute (byte)
    {0x9f, 8},   // merc attribute (word)
    {0xa0, 10},  // merc attribute (dword)
    {0xa1, 7},   // add merc experience (byte)
    {0xa2, 8},   // add merc experience (word)
    {0xa3, 24},  // skill aura
    {0xa4, 3},   // baal wave
    {0xa5, 8},   // state skill move
    {0xa7, 7},   // delayed state
    {0xa9, 7},   // end state
    {0xab, 7},   // npc heal
    {0xb0, 1},   // game connection terminated
    {0xb2, 53},  // games info
    {0xb4, 5},   // connection timeout
};

// Server-to-client opcodes 1.14d does not use: their size entry is 0.
const uint8_t kServerUnknown[] = {
    0x17, 0x2b, 0x2d, 0x2e, 0x2f, 0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37,
    0x38, 0x39, 0x3a, 0x3b, 0x3c, 0x3d, 0x41, 0x43, 0x44, 0x46, 0x49, 0x4a, 0x4b,
    0x55, 0x56, 0x64, 0x80, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0xad, 0xb1,
};

// Client-to-server packets of a fixed size (D2GS protocol, 1.13c/1.14d).
const OpSize kClientFixed[] = {
    {0x01, 5},  {0x02, 9},  {0x03, 5},  {0x04, 9},   // walk / run to location / unit
    {0x05, 5},  {0x06, 9},  {0x07, 9},  {0x08, 5},   // left skill on location / unit (+ex)
    {0x09, 9},  {0x0a, 9},  {0x0b, 1},               // unhold left skill
    {0x0c, 5},  {0x0d, 9},  {0x0e, 9},  {0x0f, 5},   // right skill on location / unit
    {0x10, 9},  {0x11, 9},  {0x12, 1},
    {0x13, 9},                                       // interact with unit
    {0x16, 13},                                      // pick up item
    {0x17, 5},                                       // drop item
    {0x18, 17},                                      // item to buffer
    {0x19, 5},                                       // pick up buffer item
    {0x1a, 9},  {0x1b, 9},  {0x1c, 3},  {0x1d, 9},   // body items
    {0x1e, 9},  {0x1f, 17},                          // swap / switch inventory item
    {0x20, 13},                                      // use item
    {0x21, 9},  {0x22, 5},                           // stack / remove stack
    {0x23, 9},  {0x24, 5},  {0x25, 9},  {0x26, 13},  // belt
    {0x27, 9},  {0x28, 9},  {0x29, 9},  {0x2a, 9},   // identify, socket, scroll to book, cube
    {0x2d, 1},  {0x2e, 3},
    {0x2f, 9},  {0x30, 9},  {0x31, 9},               // npc init, npc cancel, quest message
    {0x32, 17}, {0x33, 17}, {0x34, 5},  {0x35, 17},  // npc buy, sell, identify, repair
    {0x36, 9},  {0x37, 5},  {0x38, 13}, {0x39, 5},   // hire merc, gamble id, npc action, life
    {0x3a, 3},  {0x3b, 3},                           // add stat point / skill point
    {0x3c, 9},                                       // select skill
    {0x3d, 5},  {0x3e, 5},  {0x3f, 3},               // highlight door, inferno scroll, sound
    {0x40, 1},  {0x41, 1},  {0x42, 1},  {0x43, 1},   // quest data, resurrect
    {0x44, 17}, {0x45, 9},  {0x46, 13}, {0x47, 13},  // orifice, tp location, merc interact/move
    {0x48, 1},  {0x49, 9},                           // busy off, take waypoint
    {0x4b, 9},  {0x4c, 5},  {0x4d, 3},  {0x4f, 7},   // unit update, transmogrify, npc msg, button
    {0x50, 9},  {0x51, 9},  {0x52, 5},               // drop gold, bind hotkey
    {0x53, 1},  {0x54, 1},                           // stamina on / off
    {0x58, 3},  {0x59, 17},                          // quest completed, make unit move
    {0x5d, 7},  {0x5e, 6},  {0x5f, 5},               // squelch/hostile, party, update position
    {0x60, 1},  {0x61, 3},  {0x62, 5},  {0x63, 5},   // swap weapons, merc item, resurrect merc
    {0x67, 46}, {0x68, 37},                          // game logon
    {0x69, 1},  {0x6a, 1},  {0x6b, 1},               // leave game, enter game
    {0x6d, 13},                                      // ping
    {0x6e, 1},  {0x70, 1},
};

const uint8_t kClientUnknown[] = {
    0x00, 0x2b, 0x2c, 0x4a, 0x4e, 0x55, 0x56, 0x57, 0x5a, 0x5b, 0x5c, 0x64, 0x65, 0x6f,
};

// A packet buffer of nSize bytes, zero past them so a string length stops there.
struct Packet {
    char aBytes[0x300];
    size_t nSize;

    explicit Packet(uint8_t nOpcode, size_t nLength = 1) : nSize(nLength) {
        memset(aBytes, 0, sizeof(aBytes));
        aBytes[0] = (char)nOpcode;
    }
    void Word(size_t nOffset, uint16_t nValue) {
        aBytes[nOffset] = (char)(nValue & 0xff);
        aBytes[nOffset + 1] = (char)(nValue >> 8);
    }
};

size_t ServerSize(const Packet & tPacket, size_t nSize, int * pSize) {
    *pSize = kUntouched;
    return Net::GetIncomingPacketSizeFromTableAndVariableSize((char *)tPacket.aBytes, nSize, pSize);
}

int32_t ClientSize(const Packet & tPacket, size_t nSize, int * pSize) {
    *pSize = kUntouched;
    return Net::GetOutgoingPacketSizeFromTableAndVariableSize((char *)tPacket.aBytes, nSize, pSize);
}

// Checks that one header byte or word decides a server-to-client packet's size, that one byte
// fewer than nMinBytes is incomplete, and that exactly nMinBytes is enough.
void CheckServerHeader(const Packet & tPacket, size_t nMinBytes, int nExpected) {
    int nSize;
    CHECK(ServerSize(tPacket, nMinBytes - 1, &nSize) == 0);
    CHECK(ServerSize(tPacket, nMinBytes, &nSize) == 1);
    CHECK(nSize == nExpected);
}

// The connection type, restored at the end of a case.
struct ConnectionTypeScope {
    eD2GSConnectionType nSaved;
    ConnectionTypeScope() : nSaved(Net::nD2GSConnectionType) {}
    ~ConnectionTypeScope() { Net::SetD2GSConnectionType(nSaved); }
};

}  // namespace

// --- server to client ---------------------------------------------------------------------

TEST_CASE("d2net: server-to-client fixed sizes match the documented protocol") {
    for (size_t i = 0; i < sizeof(kServerFixed) / sizeof(kServerFixed[0]); i++) {
        CAPTURE((int)kServerFixed[i].nOpcode);
        Packet tPacket(kServerFixed[i].nOpcode, (size_t)kServerFixed[i].nSize);
        int nSize;
        CHECK(ServerSize(tPacket, tPacket.nSize, &nSize) == 1);
        CHECK(nSize == kServerFixed[i].nSize);
        CHECK(NET_D2GS_CLIENT_INCOMING_SIZE[kServerFixed[i].nOpcode] == kServerFixed[i].nSize);
    }
}

TEST_CASE("d2net: a fixed server-to-client size does not wait for the whole packet") {
    // 002dd8fe only checks pBytesSize for the variable packets; the caller compares.
    Packet tPacket(0x01);
    int nSize;
    CHECK(ServerSize(tPacket, 1, &nSize) == 1);
    CHECK(nSize == 8);
    Packet tPong(0x8f);
    CHECK(ServerSize(tPong, 1, &nSize) == 1);
    CHECK(nSize == 33);
}

TEST_CASE("d2net: unused server-to-client opcodes have no size") {
    for (size_t i = 0; i < sizeof(kServerUnknown); i++) {
        CAPTURE((int)kServerUnknown[i]);
        Packet tPacket(kServerUnknown[i], 64);
        int nSize;
        CHECK(ServerSize(tPacket, tPacket.nSize, &nSize) == 0);
        CHECK(nSize == 0);
    }
}

TEST_CASE("d2net: server-to-client opcodes past 0xB4 and empty buffers are rejected") {
    int nSize;
    Packet tPast(0xb5, 16);
    CHECK(ServerSize(tPast, 16, &nSize) == 0);
    CHECK(nSize == kUntouched);
    Packet tFF(0xff, 16);
    CHECK(ServerSize(tFF, 16, &nSize) == 0);
    CHECK(nSize == kUntouched);
    Packet tEmpty(0x00, 0);
    CHECK(ServerSize(tEmpty, 0, &nSize) == 0);
    CHECK(nSize == kUntouched);
}

TEST_CASE("d2net: every variable server-to-client opcode has its own size rule") {
    // The 14 entries of -1 in the table are exactly the 14 cases of the switch in 002dd8fe.
    const uint8_t aVariable[] = {0x16, 0x26, 0x3e, 0x5b, 0x94, 0x9c, 0x9d,
                                 0xa6, 0xa8, 0xaa, 0xac, 0xae, 0xaf, 0xb3};
    int nVariable = 0;
    for (int i = 0; i < 181; i++) {
        if (NET_D2GS_CLIENT_INCOMING_SIZE[i] < 0) {
            nVariable++;
            CHECK(memchr(aVariable, i, sizeof(aVariable)) != nullptr);
        }
    }
    CHECK(nVariable == (int)sizeof(aVariable));
}

TEST_CASE("d2net: 0x16 takes its size from the word at byte 1 once 13 bytes are in") {
    Packet tPacket(0x16);
    tPacket.Word(1, 0x0123);
    CheckServerHeader(tPacket, 13, 0x123);
}

TEST_CASE("d2net: 0x26 chat is a 10-byte header and two strings") {
    // 0x26: type, language, unit type, unit id (4), color, name color, then name and message.
    Packet tPacket(0x26);
    memcpy(&tPacket.aBytes[10], kChatStrings, sizeof(kChatStrings));
    int nSize;
    CHECK(ServerSize(tPacket, 17, &nSize) == 1);
    CHECK(nSize == 10 + 4 + 3);
    CHECK(ServerSize(tPacket, 40, &nSize) == 1);  // more bytes than the packet
    CHECK(nSize == 17);
}

TEST_CASE("d2net: 0x26 chat is incomplete until both strings end within the bytes") {
    Packet tPacket(0x26);
    memcpy(&tPacket.aBytes[10], kChatStrings, sizeof(kChatStrings));
    int nSize;
    CHECK(ServerSize(tPacket, 9, &nSize) == 0);   // header not in
    CHECK(ServerSize(tPacket, 13, &nSize) == 0);  // name's NUL not in
    CHECK(ServerSize(tPacket, 14, &nSize) == 0);  // name in, message not
    CHECK(ServerSize(tPacket, 16, &nSize) == 0);  // message's NUL not in
}

TEST_CASE("d2net: 0x26 chat with an empty name and message is 12 bytes") {
    Packet tPacket(0x26);
    int nSize;
    CHECK(ServerSize(tPacket, 10, &nSize) == 0);
    CHECK(ServerSize(tPacket, 11, &nSize) == 0);
    CHECK(ServerSize(tPacket, 12, &nSize) == 1);
    CHECK(nSize == 12);
}

TEST_CASE("d2net: 0x5B player in game takes its size from the word at byte 1") {
    // 0x5B: size word, unit id, class, 16-byte name, level, party: 36 bytes in 1.13c/1.14d.
    Packet tPacket(0x5b);
    tPacket.Word(1, 36);
    CheckServerHeader(tPacket, 34, 36);
}

TEST_CASE("d2net: 0x3E item stats take their size from byte 1") {
    Packet tPacket(0x3e);
    tPacket.aBytes[1] = (char)0xc8;
    CheckServerHeader(tPacket, 2, 0xc8);
}

TEST_CASE("d2net: 0x94 skill list is 6 bytes plus 3 per skill") {
    // 0x94: count, unit id (4), then a skill word and a level byte per skill.
    Packet tPacket(0x94);
    tPacket.aBytes[1] = 3;
    CheckServerHeader(tPacket, 9, 6 + 3 * 3);
    tPacket.aBytes[1] = 0;
    CheckServerHeader(tPacket, 9, 6);
    tPacket.aBytes[1] = (char)0xff;  // count read unsigned
    CheckServerHeader(tPacket, 9, 3 * (255 + 2));
}

TEST_CASE("d2net: 0x9C and 0x9D item packets take their size from byte 2") {
    // 0x9C/0x9D item action: action byte, then the packet length.
    Packet tWorld(0x9c);
    tWorld.aBytes[1] = 0x05;
    tWorld.aBytes[2] = 0x1b;
    CheckServerHeader(tWorld, 3, 0x1b);
    tWorld.aBytes[2] = (char)0xf0;  // read unsigned
    CheckServerHeader(tWorld, 3, 0xf0);
    Packet tOwned(0x9d);
    tOwned.aBytes[1] = 0x15;
    tOwned.aBytes[2] = 0x2a;
    CheckServerHeader(tOwned, 3, 0x2a);
}

TEST_CASE("d2net: 0xA6 takes its size from the word at byte 2") {
    Packet tPacket(0xa6);
    tPacket.aBytes[1] = 0x7f;
    tPacket.Word(2, 0x0140);
    CheckServerHeader(tPacket, 4, 0x140);
}

TEST_CASE("d2net: 0xA8 set state and 0xAA add unit take their size from byte 6") {
    // Unit type, unit id (4), then the packet length.
    Packet tState(0xa8);
    tState.aBytes[6] = 0x0c;
    CheckServerHeader(tState, 7, 0x0c);
    Packet tUnit(0xaa);
    tUnit.aBytes[6] = (char)0x99;
    CheckServerHeader(tUnit, 7, 0x99);
}

TEST_CASE("d2net: 0xAC npc assign takes its size from byte 12") {
    // Unit id (4), class (2), x (2), y (2), life, then the packet length.
    Packet tPacket(0xac);
    tPacket.aBytes[12] = 0x1d;
    CheckServerHeader(tPacket, 13, 0x1d);
}

TEST_CASE("d2net: 0xAE warden request is its data length plus 3, capped") {
    Packet tPacket(0xae);
    tPacket.Word(1, 0x20);
    CheckServerHeader(tPacket, 3, 0x23);
    tPacket.Word(1, 0x1fd);  // the largest that fits 0x204 bytes
    CheckServerHeader(tPacket, 3, 0x200);
    tPacket.Word(1, 0x1fe);  // past it the length counts as 0
    CheckServerHeader(tPacket, 3, 3);
    tPacket.Word(1, 0xffff);
    CheckServerHeader(tPacket, 3, 3);
    tPacket.Word(1, 0);
    CheckServerHeader(tPacket, 3, 3);
}

TEST_CASE("d2net: 0xAF connection info is 2 bytes or its byte 1 plus 1") {
    // 0xAF00 is the uncompressed start, 0xAF01 the compressed one, 0xAF81 carries the
    // 128-byte Huffman code-length table (1 + 1 + 128 bytes).
    Packet tPacket(0xaf);
    CheckServerHeader(tPacket, 2, 2);
    tPacket.aBytes[1] = 0x01;
    CheckServerHeader(tPacket, 2, 2);
    tPacket.aBytes[1] = (char)0x81;
    CheckServerHeader(tPacket, 2, 130);
}

TEST_CASE("d2net: 0xB3 save chunk is its chunk size plus 7") {
    // Chunk size, first-part flag, full size (4), then the chunk.
    Packet tPacket(0xb3);
    tPacket.aBytes[1] = 0x40;
    CheckServerHeader(tPacket, 8, 0x47);
    tPacket.aBytes[1] = (char)0xff;
    CheckServerHeader(tPacket, 8, 0xff + 7);
}

// --- client to server ---------------------------------------------------------------------

TEST_CASE("d2net: client-to-server fixed sizes match the documented protocol") {
    for (size_t i = 0; i < sizeof(kClientFixed) / sizeof(kClientFixed[0]); i++) {
        CAPTURE((int)kClientFixed[i].nOpcode);
        Packet tPacket(kClientFixed[i].nOpcode, (size_t)kClientFixed[i].nSize);
        int nSize;
        CHECK(ClientSize(tPacket, tPacket.nSize, &nSize) == kClientFixed[i].nSize);
        CHECK(nSize == kClientFixed[i].nSize);
        // As on the server side, a fixed size is given before the whole packet is in.
        CHECK(ClientSize(tPacket, 1, &nSize) == kClientFixed[i].nSize);
    }
}

TEST_CASE("d2net: unused client-to-server opcodes have no size") {
    for (size_t i = 0; i < sizeof(kClientUnknown); i++) {
        CAPTURE((int)kClientUnknown[i]);
        Packet tPacket(kClientUnknown[i], 64);
        int nSize;
        CHECK(ClientSize(tPacket, tPacket.nSize, &nSize) == 0);
        CHECK(nSize == 0);
    }
}

TEST_CASE("d2net: client-to-server opcodes 0x71 to 0xFE are rejected, 0xFF is 16 bytes") {
    int nSize;
    for (int nOpcode = 0x71; nOpcode < 0xff; nOpcode++) {
        CAPTURE(nOpcode);
        Packet tPacket((uint8_t)nOpcode, 64);
        CHECK(ClientSize(tPacket, 64, &nSize) == 0);
        CHECK(nSize == kUntouched);
    }
    Packet tFF(0xff, 16);
    CHECK(ClientSize(tFF, 16, &nSize) == 1);  // 1, not the size
    CHECK(nSize == 16);
    Packet tEmpty(0x01, 0);
    CHECK(ClientSize(tEmpty, 0, &nSize) == 0);
    CHECK(nSize == kUntouched);
}

TEST_CASE("d2net: 0x66 warden response is its data length plus 3, capped") {
    Packet tPacket(0x66);
    int nSize;
    tPacket.Word(1, 0x0a);
    CHECK(ClientSize(tPacket, 2, &nSize) == 0);
    CHECK(ClientSize(tPacket, 3, &nSize) == 13);
    CHECK(nSize == 13);
    tPacket.Word(1, 0x1fd);
    CHECK(ClientSize(tPacket, 3, &nSize) == 0x200);
    tPacket.Word(1, 0x1fe);
    CHECK(ClientSize(tPacket, 3, &nSize) == 3);
    CHECK(nSize == 3);
    tPacket.Word(1, 0xffff);
    CHECK(ClientSize(tPacket, 3, &nSize) == 3);
}

TEST_CASE("d2net: 0x6C save upload is its byte 1 plus 7 once 6 bytes are in") {
    Packet tPacket(0x6c);
    int nSize;
    tPacket.aBytes[1] = 0x10;
    CHECK(ClientSize(tPacket, 5, &nSize) == 0);
    CHECK(ClientSize(tPacket, 6, &nSize) == 0x17);
    CHECK(nSize == 0x17);
    tPacket.aBytes[1] = (char)0xff;  // read unsigned
    CHECK(ClientSize(tPacket, 6, &nSize) == 0x106);
}

// --- the QServer classifier ---------------------------------------------------------------

namespace {

struct Classified {
    uint32_t nPacketSize;
    int nUnknown;
    int nClass;
    int nTimeoutMs;
    int32_t nResult;

    Classified(const Packet & tPacket, size_t nSize)
        : nPacketSize(0xdeadbeef), nUnknown(-7), nClass(-7), nTimeoutMs(-7) {
        nResult = Net::CheckIfPacketSizeIsCorrect((uint8_t *)tPacket.aBytes, nSize, &nPacketSize,
                                                  &nUnknown, &nClass, &nTimeoutMs, 0, 0, 0);
    }
};

}  // namespace

TEST_CASE("d2net: the classifier waits for empty, unknown and partial packets") {
    // 3: not enough to dispatch. The outputs are only written for a complete packet.
    Packet tWalk(0x01, 5);
    Classified tEmpty(tWalk, 0);
    CHECK(tEmpty.nResult == 3);
    Classified tPartial(tWalk, 4);
    CHECK(tPartial.nResult == 3);
    CHECK(tPartial.nPacketSize == 0xdeadbeef);
    CHECK(tPartial.nClass == -7);
    Packet tUnknown(0x2b, 16);
    CHECK(Classified(tUnknown, 16).nResult == 3);
    Packet tHigh(0x80, 16);  // opcodes past 0x70 have no size
    CHECK(Classified(tHigh, 16).nResult == 3);
}

TEST_CASE("d2net: in-game client packets below 0x67 are class 1") {
    Packet tWalk(0x01, 5);
    Classified tExact(tWalk, 5);
    CHECK(tExact.nResult == 1);
    CHECK(tExact.nPacketSize == 5);
    CHECK(tExact.nClass == 1);
    CHECK(tExact.nUnknown == 0);
    CHECK(tExact.nTimeoutMs == 100);
    Classified tMore(tWalk, 12);  // the next packet's bytes behind it
    CHECK(tMore.nResult == 1);
    CHECK(tMore.nPacketSize == 5);
    Packet tWarden(0x66, 13);  // the last of class 1
    tWarden.Word(1, 10);
    Classified tW(tWarden, 13);
    CHECK(tW.nResult == 1);
    CHECK(tW.nPacketSize == 13);
    CHECK(tW.nClass == 1);
}

TEST_CASE("d2net: logon client packets 0x67 to 0x70 are class 0") {
    Packet tLogon(0x68, 37);
    Classified tC(tLogon, 37);
    CHECK(tC.nResult == 2);
    CHECK(tC.nPacketSize == 37);
    CHECK(tC.nClass == 0);
    CHECK(tC.nTimeoutMs == 100);
    Packet tCreate(0x67, 46);
    Classified tFirst(tCreate, 46);
    CHECK(tFirst.nResult == 2);
    CHECK(tFirst.nClass == 0);
    CHECK(Classified(tCreate, 45).nResult == 3);
    Packet tLast(0x70, 1);
    Classified tL(tLast, 1);
    CHECK(tL.nResult == 2);
    CHECK(tL.nClass == 0);
    Packet tUpload(0x6c, 0x106);
    tUpload.aBytes[1] = (char)0xff;
    Classified tU(tUpload, 0x106);
    CHECK(tU.nResult == 2);
    CHECK(tU.nPacketSize == 0x106);
    CHECK(Classified(tUpload, 0x105).nResult == 3);
}

// --- connection type and token helpers ----------------------------------------------------

TEST_CASE("d2net: the connection type says single player for types 1 and 2 only") {
    ConnectionTypeScope tScope;
    Net::SetD2GSConnectionType(CONNECTIONTYPE_SERVER);
    CHECK(Net::nD2GSConnectionType == CONNECTIONTYPE_SERVER);
    CHECK(Net::CheckIfConnectionTypeIsSinglePlayer() == 0);
    CHECK(Net::IsSinglePlayerUncapped() == 0);
    Net::SetD2GSConnectionType(CONNECTIONTYPE_SINGLEPLAYER);
    CHECK(Net::CheckIfConnectionTypeIsSinglePlayer() == 1);
    CHECK(Net::IsSinglePlayerUncapped() == 0);
    Net::SetD2GSConnectionType(CONNECTIONTYPE_SINGLEPLAYERUNCAPPED);
    CHECK(Net::CheckIfConnectionTypeIsSinglePlayer() == 1);
    CHECK(Net::IsSinglePlayerUncapped() == 1);
    Net::SetD2GSConnectionType(3);
    CHECK(Net::CheckIfConnectionTypeIsSinglePlayer() == 0);
    CHECK(Net::IsSinglePlayerUncapped() == 0);
}

TEST_CASE("d2net: a single-player client needs no connection thread") {
    ConnectionTypeScope tScope;
    Net::SetD2GSConnectionType(CONNECTIONTYPE_SINGLEPLAYER);
    CHECK(Net::CreateThreadClientSocketOrSingleplayer() == 2);
    Net::SetD2GSConnectionType(CONNECTIONTYPE_SINGLEPLAYERUNCAPPED);
    CHECK(Net::CreateThreadClientSocketOrSingleplayer() == 2);
}

TEST_CASE("d2net: client id 0 keeps the default game token") {
    const uint32_t nSaved = Net::QServerGetClientGameToken(0);
    Net::AssignClientToToken(0, 0x1234abcd);
    CHECK(Net::QServerGetClientGameToken(0) == 0x1234abcd);
    Net::AssignClientToToken(0, 7);
    CHECK(Net::QServerGetClientGameToken(0) == 7);
    Net::AssignClientToToken(0, nSaved);
    CHECK(Net::QServerGetClientGameToken(0) == nSaved);
}
