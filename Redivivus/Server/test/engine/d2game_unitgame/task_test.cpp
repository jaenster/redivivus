// Redivivus' own code, not recovered from any Blizzard binary.
//
// The QServer task queue (D2Game Game/Task.cpp): the circular link-list helpers, and the slot queue
// that 1.14d's multi-threaded server schedules game ticks on. The single-threaded host never
// allocates a slot, so each case builds its own slots and frees them all again.
#include "Redivivus/Server/test/engine/engine_test.h"

#include "Source/D2Game/Game/Task.h"

#include <set>
#include <vector>

namespace D2Game::GAME::Task {
// Defined in Task.cpp, not declared in its header.
BOOL __fastcall TaskIsListEmpty(D2LinkNodeStrc * pHead);
}  // namespace D2Game::GAME::Task

namespace unitgame_task {

namespace Task = D2Game::GAME::Task;

void SelfLink(D2LinkNodeStrc * p) {
    p->pNext = p;
    p->pPrev = p;
}

// Walks pHead's ring along pNext and returns the nodes in order (pHead excluded).
std::vector<D2LinkNodeStrc *> Ring(D2LinkNodeStrc * pHead) {
    std::vector<D2LinkNodeStrc *> a;
    for (D2LinkNodeStrc * p = pHead->pNext; p != pHead && a.size() < 64; p = p->pNext) {
        a.push_back(p);
    }
    return a;
}

bool Consistent(D2LinkNodeStrc * pHead) {
    D2LinkNodeStrc * p = pHead;
    for (int i = 0; i < 64; i++) {
        if (p->pNext->pPrev != p) {
            return false;
        }
        p = p->pNext;
        if (p == pHead) {
            return true;
        }
    }
    return false;
}

bool NoSlots() {
    for (D2TaskQueueSlotStrc * p : Task::gaTaskQueueHeadArray) {
        if (p) {
            return false;
        }
    }
    return true;
}

}  // namespace unitgame_task

using namespace unitgame_task;

TEST_CASE("unitgame: the task link-list helpers insert in front of the given node") {
    D2LinkNodeStrc tHead, a, b, c;
    SelfLink(&tHead);
    // LinkTaskToList(list, link): link.next = list, link.prev = list.prev (Linklist.h 119/120):
    // appending in front of the head makes the node the ring's last.
    Task::LinkTaskToList(&tHead, &a);
    Task::LinkTaskToList(&tHead, &b);
    CHECK(Ring(&tHead) == std::vector<D2LinkNodeStrc *>{&a, &b});
    CHECK(Consistent(&tHead));
    // LinkListInsertBefore(prev, node) puts node in front of prev.
    Task::LinkListInsertBefore(&b, &c);
    CHECK(Ring(&tHead) == std::vector<D2LinkNodeStrc *>{&a, &c, &b});
    CHECK(Consistent(&tHead));
    // UnlinkTaskFromList takes a node out and returns it; its own links are left as they were.
    CHECK(Task::UnlinkTaskFromList(&c) == &c);
    CHECK(Ring(&tHead) == std::vector<D2LinkNodeStrc *>{&a, &b});
    CHECK(Consistent(&tHead));
    // LinkListAppendToList(&head, node) inserts in front of *head: the tail of the ring.
    D2LinkNodeStrc * pHead = &tHead;
    Task::LinkListAppendToList(&pHead, &c);
    CHECK(Ring(&tHead) == std::vector<D2LinkNodeStrc *>{&a, &b, &c});
    CHECK(Consistent(&tHead));
    CHECK(Task::TaskIsListEmpty(&tHead) == 0);
    Task::UnlinkTaskFromList(&a);
    Task::UnlinkTaskFromList(&b);
    Task::UnlinkTaskFromList(&c);
    CHECK(Task::TaskIsListEmpty(&tHead) == 1);
}

TEST_CASE("unitgame: game tasks queue on an allocated slot and come back once due") {
    ENGINE_TEST_REQUIRE_DATA();
    REQUIRE(NoSlots());
    D2TaskNodeStrc tTask;
    memset(&tTask, 0, sizeof(tTask));
    // No slot on the ring: EnqueueGameTask stamps the node and reports it was not queued.
    CHECK(Task::EnqueueGameTask(&tTask, 0, 0x1234) == 0);
    CHECK(tTask.dwUserData == 0x1234);
    // A slot that does not exist has nothing due for 100 ms (the default both readers return).
    D2TaskNodeStrc * pOut = &tTask;
    CHECK(Task::DequeueReadyTask(7, &pOut) == 100);
    CHECK(pOut == nullptr);
    CHECK(Task::GetTimeUntilNextTask(7) == 100);

    // The first slot allocated is slot 0 (gnTaskQueueSlotCounter & 0x1f, from 0).
    CHECK(Task::AllocTaskQueue() == 0u);
    REQUIRE(Task::gaTaskQueueHeadArray[0] != nullptr);
    CHECK(Task::gaTaskQueueHeadArray[0]->nSlotIndex == 0u);
    CHECK(Task::GetTimeUntilNextTask(0) == 100);
    CHECK(Task::EnqueueGameTask(&tTask, 0, 0x5678) == 1);
    CHECK(Task::gaTaskQueueHeadArray[0]->nTaskCount == 1);
    // Stamped with the current time, so it is due at once (time left <= 0).
    CHECK(Task::GetTimeUntilNextTask(0) <= 0);
    pOut = nullptr;
    CHECK(Task::DequeueReadyTask(0, &pOut) <= 0);
    CHECK(pOut == &tTask);
    CHECK(tTask.dwUserData == 0x5678);
    pOut = &tTask;
    CHECK(Task::DequeueReadyTask(0, &pOut) == 100);
    CHECK(pOut == nullptr);

    Task::FreeAllSlots();
    CHECK(NoSlots());
    // The ring is empty again, so nothing queues.
    CHECK(Task::EnqueueGameTask(&tTask, 0, 1) == 0);
}

TEST_CASE("unitgame: a new slot takes over queued tasks without losing any") {
    ENGINE_TEST_REQUIRE_DATA();
    REQUIRE(NoSlots());
    REQUIRE(Task::AllocTaskQueue() == 0u);
    D2TaskNodeStrc aTasks[6];
    memset(aTasks, 0, sizeof(aTasks));
    for (int i = 0; i < 6; i++) {
        REQUIRE(Task::EnqueueGameTask(&aTasks[i], 0, (uint32_t)(100 + i)) == 1);
    }
    // MoveTasksToSlotAndLinkSlot hands part of slot 0's list to slot 1; every task stays on exactly
    // one of the two lists.
    CHECK(Task::AllocTaskQueue() == 1u);
    REQUIRE(Task::gaTaskQueueHeadArray[1] != nullptr);
    CHECK(Consistent(&Task::gaTaskQueueHeadArray[0]->sTaskList));
    CHECK(Consistent(&Task::gaTaskQueueHeadArray[1]->sTaskList));
    std::set<uint32_t> tSeen;
    for (uint32_t nSlot = 0; nSlot < 2; nSlot++) {
        for (int i = 0; i < 10; i++) {
            D2TaskNodeStrc * pOut = nullptr;
            Task::DequeueReadyTask(nSlot, &pOut);
            if (!pOut) {
                break;
            }
            CHECK(tSeen.insert(pOut->dwUserData).second);
        }
    }
    CHECK(tSeen == std::set<uint32_t>{100, 101, 102, 103, 104, 105});
    // A task for a game token that is not live does nothing when dispatched.
    D2TaskNodeStrc tStray;
    memset(&tStray, 0, sizeof(tStray));
    tStray.dwUserData = 0;
    Task::GameTickCallback(0, &tStray);
    Task::FreeAllSlots();
    CHECK(NoSlots());
}
