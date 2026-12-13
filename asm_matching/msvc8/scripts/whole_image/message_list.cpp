// Local x86 reconstruction of the unpaired TSLink and TSList members.
// Both the ordinary and TMESSAGESOURCE specializations have out-of-line
// constructors in the D2Hell portion of the image.
namespace D2Hell {
namespace MessageList {

template<class T> struct Link : StormLinkStrc {
    T * Front() const {
        return pNext > 0 ? (T*)pNext : NULL;
    }

    intptr_t Next() const {
        return pNext;
    }

    void Reset() {
        pPrevLink = NULL;
        pNext = 0;
    }

    Link() {
        Reset();
    }

    ~Link() {
        TSLinkTMessageSourceUnlink(this);
    }
};

template<class T> struct List {
    int offset;
    Link<T> head;

    void ResetHead() {
        head.pPrevLink = &head;
        head.pNext = ~(intptr_t)&head;
    }

    T * Front() const {
        return head.pNext > 0 ? (T*)head.pNext : NULL;
    }

    void Reset() {
        offset = 0;
        ResetHead();
    }

    List() {
        Reset();
    }
};

void * __fastcall Advance(void * p, int offset) {
    return (char*)p + offset;
}

struct Message;
template struct Link<void>;
template Link<Message>::Link();
template Link<Message>::~Link();
template struct List<void>;
template List<Message>::List();

} // namespace MessageList
} // namespace D2Hell
