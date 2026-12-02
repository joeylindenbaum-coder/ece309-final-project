// src/memory/context_builder.cpp — YOU IMPLEMENT. Spec §4.4.

#include "memory/context_builder.h"
#include "util/min_heap.h"

ContextPlan select_context(const std::vector<ContextItem>& items,
                           std::size_t budget, std::size_t keep_recent) {
    // TODO: total the tokens; if they fit, keep everything. Otherwise push
    // every unprotected item onto a MinHeap keyed on (drop_rank(role), index)
    // and pop/drop until the total fits or the heap is empty.
    //
    // Clues:
    //  * Heap entries:  MinHeap<std::pair<int, std::size_t>> heap;
    //    std::pair compares .first, then .second, which is exactly
    //    "lowest rank first, then oldest first".
    //  * "The last keep_recent items" start at index items.size() - keep_recent,
    //    but these are unsigned: if keep_recent > items.size() that
    //    subtraction wraps around to a huge number. Handle that case first.
    //  * A vector<bool> keep(items.size(), true) makes the final pass easy:
    //    collect the indices still marked true, in ascending order.
    //  * total_tokens is the sum of the KEPT items; over_budget is
    //    total_tokens > budget.
ContextPlan plan;
    std::size_t messageIndex = 0;

    // count the tokens and start by including every message
    for (const ContextItem& message : items) {
        plan.total_tokens += message.tokens;
        plan.keep.push_back(messageIndex);

        messageIndex += 1;
    }

    if (plan.total_tokens <= budget) {
        plan.over_budget = false;
        return plan;
    }

    // zero protects every message if keep_recent covers the whole conversation
    std::size_t firstRecentIndex = 0;

    if (keep_recent < items.size()) {
        firstRecentIndex = items.size() - keep_recent;
    }

    std::vector<std::size_t> unprotectedMessageIndices;

    // find the messages we are allowed to drop
    for (std::size_t index = 0; index < items.size(); index++) {
        bool messageIsProtected =
            items[index].role == Role::System ||
            items[index].pinned ||
            index >= firstRecentIndex;

        if (messageIsProtected == false) {
            unprotectedMessageIndices.push_back(index);
        }
    }

    MinHeap<std::pair<int, std::size_t>> messagesToDrop;

    // the heap compares the rank first, then the message's index
    for (std::size_t index : unprotectedMessageIndices) {
        int messageRank = drop_rank(items[index].role);

        std::pair<int, std::size_t> messageInformation{
            messageRank, index
        };

        messagesToDrop.push(messageInformation);
    }

    // each flag tells us whether its message should stay
    std::vector<bool> keepMessage(items.size(), true);

    while (plan.total_tokens > budget) {
        if (messagesToDrop.empty()) {
            // only protected messages remain, so we cannot drop anything else
            break;
        }
        else {
            std::pair<int, std::size_t> messageToDrop =
                messagesToDrop.pop();

            std::size_t indexOfDroppedMessage = messageToDrop.second;

            keepMessage[indexOfDroppedMessage] = false;
            plan.total_tokens -= items[indexOfDroppedMessage].tokens;
        }
    }

    // rebuild the original index list using only the messages still marked to stay
    plan.keep.clear();

    for (std::size_t index = 0; index < items.size(); index++) {
        if (keepMessage[index]) {
            plan.keep.push_back(index);
        }
    }

    // protected messages stay even if their tokens exceed the budget
    plan.over_budget = plan.total_tokens > budget;

    return plan;
}
