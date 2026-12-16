// Redivivus' own code, not recovered from any Blizzard binary.
//
// Reads through a stale pointer, found while a replay runs. The schema's `stale` label
// (ReplaySchema.h, FieldDesc::bUnread 4) says 1.14d keeps the pointer after its pointee is freed
// and only compares it by address; the replay compares it so and points ours at the object the
// recording names (or at StaleNowhere where the recording's held none). That is right only while
// no reader reads through the pointer. Where one does, 1.14d read a freed or reused object and the
// replay's state there is a guess, so the read is a red finding of its frame, never hidden.
//
// The game marks every reader that dereferences such a pointer (Source/D2Common/StaleRead.h, the
// sites and the asm) and tells the host every unit allocated and freed. StaleReads keeps the
// addresses that hold a freed unit and judges each read: the pointer
//   - is StaleNowhere: the recording's address held no object (1.14d read freed memory);
//   - holds a freed unit (ours);
//   - holds a live unit other than the type and GUID its record stored with it (another unit at
//     the address: the recording's, where this frame's compare pointed it there, or ours).
// A read through the unit stored with the pointer is no finding.
//
// The Player owns one and installs the game's hooks from FrameZero until it is destroyed (through
// the slots the game side of the replay gives here, ReplayGame.cpp; a build without the game has
// none), so every read between two compares is seen; EndFrame hands the findings to the frame.
#pragma once

#include <stdint.h>

#include <set>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace Replay {

struct Schema;

namespace Stale {

using LifetimeHook = void (*)(const void * pUnit, int bAlive);
using ReadHook = void (*)(const char * szField, const char * szReader, const void * pOwner, const void * const * ppSlot, uint32_t nType,
    uint32_t nGuid);

// The game's hook pointers; null when this build has no game.
extern LifetimeHook * gppfnLifetimeSlot;
extern ReadHook * gppfnReadSlot;

// nType of a read whose record stores no identity with the pointer.
constexpr uint32_t kNoIdentity = 0xFFFFFFFFu;

}  // namespace Stale

// One read through a stale pointer that was not the object stored with it.
struct StaleRead {
    uint32_t nFrame = 0;   // the game frame being run (or the last one, between frames)
    std::string sField;    // as the schema names it: D2DynamicPathStrc.pTargetUnit
    std::string sReader;   // the reading function
    std::string sWhat;     // what the pointer held, and the owner
    std::string Text() const;  // "<field> read through by <reader>: <what>"
};

class StaleReads {
public:
    // pfnUnitKey: the schema's unit key (type, GUID) of a live unit.
    explicit StaleReads(void (*pfnUnitKey)(const void *, uint32_t *, uint32_t *)) : m_pfnUnitKey(pfnUnitKey) {}
    void Lifetime(const void * pUnit, bool bAlive);
    // A reader reads through *ppSlot. Each (field, reader, slot) is reported once a frame.
    void Read(const char * szField, const char * szReader, const void * pOwner, const void * const * ppSlot, uint32_t nType, uint32_t nGuid);
    // The game frame from here on.
    void Frame(uint32_t nFrame);
    // The slots the compare just pointed at the recording's object, and the value it wrote there.
    void Compared(const std::vector<std::pair<uintptr_t, uintptr_t>> & aWrites);
    // The findings since the last Take.
    std::vector<StaleRead> Take();
    bool Freed(const void * p) const { return m_tFreed.count(p) != 0; }

private:
    void (*m_pfnUnitKey)(const void *, uint32_t *, uint32_t *);
    std::unordered_set<const void *> m_tFreed;
    std::unordered_map<uintptr_t, uintptr_t> m_tCompared;
    std::set<std::tuple<std::string, std::string, uintptr_t>> m_tSeen;  // this frame's
    std::vector<StaleRead> m_aFound;
    uint32_t m_nFrame = 0;
};

}  // namespace Replay
