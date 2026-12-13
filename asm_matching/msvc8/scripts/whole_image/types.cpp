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
