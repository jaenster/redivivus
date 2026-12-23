#pragma once

#include <cstdint>
#include "Source/D2Headers/D2MaxPlayers.h"

// Redivivus' own file. Limits, flags and versions under the names the original's asserts give them. Each
// value is the number 1.14d compares with where the assert that names the constant stood.
// Enumerators, not constexpr variables: an unoptimised build writes those into every object file.

enum : int {
    BATTLENETCHAT_NEWSTABLE_MAXITEMS = 0x100,
    CELFILE_24BIT = 4,
    CELFILE_NUMGAMEDIRECTIONS = 0x40,
    CELFILE_SERIALIZED = 1,
    CHAT_MAX_CHAR_LENGTH = 0x100,
    COF_VERSION = 0x14,
    ESOUNDDATASTATE_ASYNCLOADING = 1,
    FIND_TILE_HASH_SIZE = 0x80,
    FONT_DWORDS_MAX = 8,
    GOURAUD_SHIFT = 0x18,
    HOTKEY_LEFT_FLAG = 0x8000,
    INVALID_PLAYER_ID = -1,
    ITEMS_EXPANSION_VERSION_BASE = 100,
    LEVEL_VIS_MAX = 8,
    MAX_COFDATA_FILENAME = 8,
    MAX_LIST_STRCHARS = 0x100,
    MAX_NPC = 0x40,
    MAX_NPC_INVENTORY = 0x11,
    MAX_PLR_NAME_LEN = 0x10,
    MAX_SHOW_ITEMS = 0x20,
    MAX_SOUND_PATH = 0x50,
    MAX_STATS = 0x1ff,
    NUM_ACTS = 5,
    NUM_ARENA_TYPES = 1,
    NUM_BELT_STATS = 7,
    NUM_COMPONENTS = 0x10,
    NUM_CURSORS = 7,
    NUM_DIFFICULTY_LEVELS = 3,
    NUM_GAME_RESOLUTIONS = 2,
    NUM_INVENTORY_PAGE_STATS = 0x10,
    NUM_OBJECTMODES = 8,
    NUM_OBJECTS = 0x23d,
    NUM_PLAYERCLASS = 7,
    NUM_QUEST_WORDS = 0x30,
    OBJECTCLASS_ROGUESTAKEDCORPSE2 = 0x3a,
    PATH_SAVE_STEPS_MASK = 0x20000,
    TARGET_LISTNO_MAX_REGULAR = D2_MAX_PLAYERS,
    TILEPROJECT_VERSION = 7,
};

enum : uint32_t {
    ASYNC_DATA_FLAGS_DEBUG_TAG = 0x41737960,
    ASYNC_DATA_FLAGS_DEBUG_TAG_MASK = 0xfffffff0,
};
