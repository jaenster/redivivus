#pragma once
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_SEES_Storm)
#error "Storm header included by a module that may not use Storm (original DLL import graph; see module-gates.tsv)"
#endif
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_MODULE_Storm) && !defined(D2_LOADS_Storm)
#error "internal Storm header included from another module; include Storm's public header (see module-gates.tsv)"
#endif

#include "Source/Storm/Storm.h"
#include "Source/Storm/StormRoot.h"
#include "Source/D2Headers/d2_platform.h"

// TSList link types (Storm.h LIST_LINK_AFTER / LIST_LINK_BEFORE): where LinkNode puts a node
// relative to an existing one (null: the terminator, so AFTER links at the head, BEFORE at the tail).
enum eStormListLinkType {
    STORMLIST_LINK_UNLINKED = 0,
    STORMLIST_LINK_AFTER = 1,
    STORMLIST_LINK_BEFORE = 2,
};

// TSList::Head as the Storm sources expanded it: the first element, or null when the terminator's
// next field holds ~&terminator (the list is empty).
static inline void * STORMLIST_GetHead(StormLinkedListStrc * pList) {
    return pList->head.pNext > 0 ? (void *)pList->head.pNext : nullptr;
}

// TSList::Link: the link of pNode, or the list's own terminator link for null. The lists that use
// it keep the link at offset 0 of each element.
static inline StormLinkStrc * STORMLIST_GetLink(StormLinkedListStrc * pList, void * pNode) {
    return pNode ? (StormLinkStrc *)pNode : &pList->head;
}

// TSLink::Unlink: takes the link out of its list (when linked) and clears it.
static inline void STORMLINK_Unlink(StormLinkStrc * pLink) {
    if (pLink->pPrevLink) {
      *(StormLinkStrc **)D2_StormNextLink(pLink, -1) = pLink->pPrevLink;
      pLink->pPrevLink->pNext = pLink->pNext;
      pLink->pPrevLink = nullptr;
      pLink->pNext = 0;
    }
}

// TSList::UnlinkNode: takes pNode out of the list.
static inline void STORMLIST_UnlinkNode(StormLinkedListStrc * pList, void * pNode) {
    STORMLINK_Unlink(STORMLIST_GetLink(pList, pNode));
}

// TSList::LinkNode: links pNode after or before pExisting (null: the terminator).
static inline void STORMLIST_LinkNode(StormLinkedListStrc * pList, void * pNode, uint32_t nLinkType, void * pExisting) {
    StormLinkStrc * pLink = STORMLIST_GetLink(pList, pNode);
    STORMLINK_Unlink(pLink);
    StormLinkStrc * pExistingLink = STORMLIST_GetLink(pList, pExisting);
    switch (nLinkType) {
      case STORMLIST_LINK_AFTER:
        pLink->pPrevLink = pExistingLink;
        pLink->pNext = pExistingLink->pNext;
        *(StormLinkStrc **)D2_StormNextLink(pExistingLink, pList->nLinkOffset) = pLink;
        pExistingLink->pNext = (intptr_t)pNode;
        break;
      default: {
        StormLinkStrc * pPrev = pExistingLink->pPrevLink;
        pLink->pPrevLink = pPrev;
        pLink->pNext = pPrev->pNext;
        pPrev->pNext = (intptr_t)pNode;
        pExistingLink->pPrevLink = pLink;
        break;
      }
    }
}
