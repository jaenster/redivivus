// Compiler input for the isolated type metadata probe only. The declarations
// describe names and inheritance. Only compiler metadata and selected data
// enter the link. Source/Storm/H/stpl.h supplies the list templates'
// naming conventions. The template argument encodes the unbound offset.
#include <typeinfo>
class __declspec(dllexport) UIWidget {
public:
    virtual ~UIWidget();
};
class __declspec(dllexport) ButtonImplementation : public UIWidget {};
class __declspec(dllexport) ButtonWrapper : public UIWidget {};
class __declspec(dllexport) EditBoxImplementation : public UIWidget {};
class __declspec(dllexport) EditBoxWrapper : public UIWidget {};
class __declspec(dllexport) SpinnerImplementation : public UIWidget {};
class __declspec(dllexport) SpinnerWrapper : public UIWidget {};
class __declspec(dllexport) ListBoxWrapper : public UIWidget {};
class __declspec(dllexport) ListBoxImplementation : public UIWidget {};

namespace LogManager { struct Message {}; }
namespace Storm { namespace SFile {struct ARCHIVEREC {};}}
namespace NewsTable { struct Item {}; }
namespace NWardenClient { struct Library {}; }
struct FILEREC {};struct EVENTREC {}; struct REQUEST {}; struct AUDIOSTREAM {};
struct HANDLER {}; struct WNDREC {}; struct BREAKCMD {}; struct SGAMEDATA {};
struct TALLOCREC {}; struct TMESSAGESOURCE {}; struct TCELENTRY {}; struct CELLIST {};
struct MappingEntryNode {}; struct StringEntryNode {}; struct CMDDEF {};
class HASHKEY_NONE {};
template <class T,int Offset=0xDDDDDDDD> class TSExplicitList {};
template <class T, class Key> class TSHashObjectChunk {};
const type_info* descriptors[] = {
    &typeid(LogManager::Message), &typeid(Storm::SFile::ARCHIVEREC), &typeid(FILEREC),
    &typeid(EVENTREC), &typeid(REQUEST), &typeid(AUDIOSTREAM), &typeid(HANDLER),
    &typeid(WNDREC), &typeid(unsigned int), &typeid(unsigned char), &typeid(char),
    &typeid(BREAKCMD), &typeid(SGAMEDATA), &typeid(TSExplicitList<SGAMEDATA>),
    &typeid(TSHashObjectChunk<SGAMEDATA,HASHKEY_NONE>), &typeid(TALLOCREC),
    &typeid(NWardenClient::Library), &typeid(TMESSAGESOURCE), &typeid(NewsTable::Item),
    &typeid(TCELENTRY), &typeid(CELLIST), &typeid(TSExplicitList<CELLIST>),
    &typeid(TSHashObjectChunk<CELLIST,HASHKEY_NONE>), &typeid(MappingEntryNode),
    &typeid(StringEntryNode), &typeid(TSExplicitList<StringEntryNode>),
    &typeid(TSExplicitList<MappingEntryNode>), &typeid(CMDDEF)
};

// Two sequences and two pointers either side of nShrineDispatchTableSize.
// Only the original storage layout is known. No new code consumes them.
extern "C" {
int nSequences = 2;
int sequenceA[] = {1,1,2,3,4,5,6,7,8,9,9,9,8,7,6,5,4,3,2,2,1};
int sequenceB[] = {1,2,3,4,5,6,7,8,9,8,7,6,5,4,3,2,1};
int *sequences[] = {sequenceA,sequenceB};

// Four-character appearance codes adjacent to the skill dispatch base.
// The two indices select a code array by component. The unused entries
// and the reserved arrays are zero-initialized by the compiler.
struct AppearanceCodes {
    int body[7], gear[3], right[10], left[5], empty[9];
    int legs[3], torso[3], armor[3];
    int *byPart[16];
    int alternateEmpty[8], alternateArmor[3], bow;
    int *alternate[16];
};
AppearanceCodes codes = {
    {' til',' til',' sed',' sed',' yvh',' yvh',' yvh'},
    {' til',' sed',' yvh'},
    {' exa',' exa',' alf',' alf',' xah',' xah',' cam',' cam',' mcs',' mcs'},
    {0,' cub',' grl',' tik',' lms'}, {0},
    {' til',' sed',' yvh'}, {' til',' dem',' yvh'}, {' til',' sed',' yvh'},
    {codes.body, codes.torso, codes.gear, codes.gear, codes.gear, codes.right,
     0, codes.left, codes.empty, codes.empty},
    {0}, {' til',' sed',' yvh'}, ' wbs',
    {codes.armor, codes.torso, codes.armor, codes.armor, codes.armor, 0, &codes.bow,
     0, codes.alternateEmpty, codes.alternateEmpty}
};
}


// Animation tables at 00746708, 00746758 and 007467b0. The pointers and
// both frame counts are still present in globals/D2Common.cpp. The first
// two targets there are one-byte BSS placeholders. The third has only
// the first DWORD. The frame fields follow D2Common/Merc.h.
extern "C" {
struct SequenceFrame {
    short sequence;
    unsigned char mode, frame, direction, event;
};
typedef char CheckFrameSize[sizeof(SequenceFrame) == 6 ? 1 : -1];
SequenceFrame seq13[] = {
    {0,7,0}, {0,7,1}, {0,7,2}, {0,7,3}, {0,7,4}, {0,7,5}, {0,7,6},
    {0,7,7}, {0,7,8,0,1}, {0,7,9}, {0,7,10}, {0,7,11}, {0,7,12}
};
SequenceFrame seq14[] = {
    {0,7,0}, {0,7,1}, {0,7,2}, {0,7,3}, {0,7,4}, {0,7,5}, {0,7,6},
    {0,7,7,0,1}, {0,7,8}, {0,7,9}, {0,7,10}, {0,7,11}, {0,7,12}, {0,7,13}
};
SequenceFrame seq18[] = {
    {0,7,5}, {0,7,6,0,3}, {0,7,8}, {0,7,9,0,1}, {0,7,10}, {0,7,11}, {0,7,13},
    {0,8,6,0,3}, {0,8,8}, {0,8,9,0,1}, {0,7,10}, {0,7,11}, {0,7,13},
    {0,8,6,0,3}, {0,8,8}, {0,8,9,0,1}, {0,8,10}, {0,8,13}
};

// An unused 32-point path followed by its count, immediately after
// gnCursorDataCount. The coordinates trace two loops about (0, 0).
struct Offset { int x, y; };
Offset cursorOffsets[] = {
    {0,0}, {-1,0}, {-1,-1}, {-2,-1}, {-2,-2}, {-2,-1}, {-3,-1}, {-4,-1},
    {-4,0}, {-3,0}, {-3,1}, {-3,2}, {-2,2}, {-1,2}, {-1,1}, {-1,0},
    {0,0}, {1,0}, {1,-1}, {1,-2}, {2,-2}, {3,-2}, {3,-1}, {3,0},
    {4,0}, {3,0}, {3,1}, {2,1}, {2,2}, {1,2}, {1,1}, {0,1}
};
int cursorOffsetCount = sizeof(cursorOffsets) / sizeof(cursorOffsets[0]);

// The service display name follows the SCM key DIABLO2SRV. These three
// 128-character registration fields occur next to renderer state.
char serviceDisplayName[] = "Diablo II Server";
char lightmapRegistration[128] = "REGISTRATION_BLOCK";
char renderRegistrationTable[128] = "REGISTRATION_TABLE";
char renderRegistrationBlock[128] = "REGISTRATION_BLOCK";

// The count at 006d8788 precedes two product tags 0xb0 bytes apart.
// Eight such slots end at the next size/pointer pair. The populated
// fields have the same offsets in both rows. Keep the unknown tail
// untyped, since this table has no direct users in the Windows build.
struct ProductVersion { unsigned short first, second; };
struct ProductRecord {
    unsigned int product;
    unsigned int versionCount;
    ProductVersion versions[16];
    unsigned int platformCount;
    unsigned int processor;
    unsigned int system;
    unsigned char reserved[92];
};
struct ProductTable {
    unsigned int count;
    ProductRecord products[8];
};
typedef char CheckProductSize[sizeof(ProductRecord) == 0xb0 ? 1 : -1];
extern const ProductTable moduleProducts = {
    2, {
        { 'D2DV', 1, {{1, 11}}, 1, 'x86', 'Win' },
        { 'D2XP', 1, {{1, 11}}, 1, 'x86', 'Win' }
    }
};
}
