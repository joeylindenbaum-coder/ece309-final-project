// tests/final/test_final.cpp — YOUR TEST SUITE (spec §8).
//
// You need at least 20 tests. The 8 examples below are given and count:
//   Memory  (4): heap, lru, bst, ctx
//   Policy  (2): pol x2
//   Skills  (2): graph, index
// Write at least 12 more of your own, covering the list in spec §8.
// Name tests <area>_<what> with the areas heap, lru, bst, ctx, pol, graph,
// index, so the summary groups them.
//
//   ./build/test_final              run everything
//   ./build/test_final lru_         only tests whose names start with lru_
//   ./build/test_final =lru_evicts_least_recently_used    one test, exactly
//   ./build/test_final --list       list test names
//
// If a sanitizer error (ASan/UBSan) aborts the run, the tests after it do
// not run: rerun the failing test alone with =its_name and read the FIRST
// stack frame that is in your own file.
//
// CHECK_EQ(a, b) prints both values when it fails (vectors too), so prefer
// it over CHECK(a == b).
//
// Helpers you can use (tests/test_helpers.h): TempDir, write_text,
// write_skill, FixedPolicy, ScriptedConfirmer, LinesInput, StringOutput,
// parse_ok, args1. ManualClock is in policy/policy.h.

#include "../mini_test.h"
#include "../test_helpers.h"

#include "memory/context_builder.h"
#include "memory/memory_index.h"
#include "memory/memory_store.h"
#include "policy/policies.h"
#include "policy/policy_chain.h"
#include "skills/dep_graph.h"
#include "skills/skill_catalog.h"
#include "skills/skill_index.h"
#include "util/lru_cache.h"
#include "util/min_heap.h"

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <algorithm>
#include <chrono>
#include <functional>
#include <iostream>
#include <random>
#include <cstdlib>


// =========================================================================
// Memory — 4 examples
// =========================================================================

// Example 1 (heap): items come back smallest first, duplicates included.
TEST(heap_pops_in_order) {
    MinHeap<int> h;
    for (int x : {5, 1, 4, 1, 3}) h.push(x);
    CHECK_EQ(h.size(), std::size_t{5});
    CHECK_EQ(h.top(), 1);
    std::vector<int> got;
    while (!h.empty()) got.push_back(h.pop());
    CHECK_EQ(got, (std::vector<int>{1, 1, 3, 4, 5}));
}

// Example 2 (lru): the least recently USED entry is evicted, and get()
// counts as a use.
TEST(lru_evicts_least_recently_used) {
    LruCache<std::string, int> c(2);
    c.put("a", 1);
    c.put("b", 2);
    REQUIRE(c.get("a") != nullptr);   // "a" is now the most recent
    c.put("c", 3);                    // full: "b" must go
    CHECK(c.contains("a"));
    CHECK(!c.contains("b"));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"c", "a"}));
    CHECK_EQ(c.stats().evictions, std::size_t{1});
}

// Example 3 (bst): removing a node with two children keeps the tree sorted,
// keeps every other record, and lowers size() by exactly one.
TEST(bst_remove_two_children) {
    MemoryIndex t;
    for (std::uint64_t id : {50, 30, 70, 60, 80}) REQUIRE(t.insert(MemoryRecord{id, "m" + std::to_string(id)}));
    REQUIRE(t.remove(70));
    std::vector<std::uint64_t> ids;
    t.for_each_in_order([&](const MemoryRecord& r) { ids.push_back(r.id); });
    CHECK_EQ(ids, (std::vector<std::uint64_t>{30, 50, 60, 80}));
    CHECK(t.find(70) == nullptr);
    REQUIRE(t.find(80) != nullptr);
    CHECK_EQ(t.find(80)->text, std::string("m80"));
    CHECK_EQ(t.size(), std::size_t{4});
}

// Example 4 (ctx): the worked example in spec §4.4.
TEST(ctx_spec_example) {
    std::vector<ContextItem> items{
        {Role::System, 10, false},     // 0  protected
        {Role::User, 10, false},       // 1
        {Role::Assistant, 10, false},  // 2  dropped 3rd (oldest assistant)
        {Role::Tool, 10, false},       // 3  dropped 1st
        {Role::Assistant, 10, false},  // 4
        {Role::Tool, 10, false},       // 5  dropped 2nd
        {Role::User, 10, false},       // 6  recent: protected
        {Role::Assistant, 10, false}}; // 7  recent: protected
    ContextPlan p = select_context(items, 50, 2);
    CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 1, 4, 6, 7}));
    CHECK_EQ(p.total_tokens, std::size_t{50});
    CHECK(!p.over_budget);
}

// =========================================================================
// Policy — 2 examples
// =========================================================================

// Example 5 (pol): the sliding window. A request exactly `window` seconds
// after an allowed one no longer counts it.
TEST(pol_rate_limit_window_boundary) {
    ManualClock clock(100);
    RateLimitPolicy p(2, 10.0, clock);   // at most 2 per 10 s
    CommandRequest req;
    req.program = "ls";
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 100
    clock.advance(1);
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 101
    clock.advance(1);
    CHECK(p.evaluate(req).kind == Decision::Kind::Deny);    // t = 102: two in the window
    clock.advance(8);
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 110: 100 has left (110 - 100 = 10)
    CHECK(p.tracked() <= 2u);
}

// Example 6 (pol): first Deny wins and later policies are not asked; with no
// Deny, the FIRST Ask is returned unchanged.
TEST(pol_chain_first_deny_stops_first_ask_wins) {
    auto ask1 = std::make_unique<FixedPolicy>(Decision::Kind::Ask, "ask1");
    auto ask2 = std::make_unique<FixedPolicy>(Decision::Kind::Ask, "ask2");
    PolicyChain chain;
    REQUIRE(chain.add(std::make_unique<FixedPolicy>(Decision::Kind::Allow, "ok")));
    REQUIRE(chain.add(std::move(ask1)));
    REQUIRE(chain.add(std::move(ask2)));
    CommandRequest req;
    req.program = "git";
    Decision d = chain.evaluate(req);
    CHECK(d.kind == Decision::Kind::Ask);
    CHECK_EQ(d.policy, std::string("ask1"));

    auto deny = std::make_unique<FixedPolicy>(Decision::Kind::Deny, "no");
    auto after = std::make_unique<FixedPolicy>(Decision::Kind::Allow, "after");
    FixedPolicy* after_ptr = after.get();   // still valid: the chain owns it now
    REQUIRE(chain.add(std::move(deny)));
    REQUIRE(chain.add(std::move(after)));
    d = chain.evaluate(req);
    CHECK(d.kind == Decision::Kind::Deny);
    CHECK_EQ(d.policy, std::string("no"));
    CHECK_EQ(after_ptr->calls, 0);     // never evaluated: the chain stopped at the Deny
}

// =========================================================================
// Skills — 2 examples
// =========================================================================

// Example 7 (graph): post-order load order, and a cycle message that lists
// only the nodes still on the DFS path (b is already finished).
TEST(graph_order_and_cycle_message) {
    DepGraph g;
    for (const char* n : {"a", "b", "c", "d"}) g.add_node(n);
    g.add_edge("a", "b");   // a requires b
    g.add_edge("a", "c");
    g.add_edge("b", "d");
    g.add_edge("c", "d");   // diamond: d is reached twice, but it is not a cycle
    std::vector<std::string> order;
    std::string error;
    REQUIRE(g.order_from("a", &order, &error));
    CHECK_EQ(order, (std::vector<std::string>{"d", "b", "c", "a"}));

    g.add_edge("c", "a");   // now a -> c -> a is a cycle
    CHECK(!g.order_from("a", &order, &error));
    CHECK_EQ(error, std::string("cycle: a -> c -> a"));
}

// Example 8 (index): rank by number of distinct query words; ties go to the
// smaller doc id.
TEST(index_ranking_and_ties) {
    SkillIndex ix;
    ix.add(0, "format numbers");
    ix.add(1, "csv report with table and numbers");
    ix.add(2, "table format");
    ix.add(3, "unrelated");
    CHECK_EQ(ix.search("csv table numbers", 10), (std::vector<std::size_t>{1, 0, 2}));
    CHECK_EQ(ix.search("format table", 1), (std::vector<std::size_t>{2}));
    REQUIRE(ix.postings("numbers") != nullptr);
    CHECK_EQ(*ix.postings("numbers"), (std::vector<std::size_t>{0, 1}));
}

// =========================================================================
// Your tests (at least 12 more). Spec §8 lists what they must cover.
// =========================================================================


TEST(heap_pop_chooses_right_child_correctly) {
    MinHeap<int> heap;
    heap.push(1);
    heap.push(8);
    heap.push(3);
    heap.push(10);


    // after removing 1 this checks that the right child 3 should move above the replacement 10
    CHECK_EQ(heap.pop(), 1);
    CHECK_EQ(heap.top(), 3);


    CHECK_EQ(heap.pop(), 3);
    CHECK_EQ(heap.pop(), 8);
    CHECK_EQ(heap.pop(), 10);
    CHECK(heap.empty());
}

TEST(heap_top_k_limits_and_extra) {

    std::vector<int> inputValues;


    inputValues.push_back(4);
    inputValues.push_back(12);
    inputValues.push_back(7);
    inputValues.push_back(2);
    inputValues.push_back(9);
    inputValues.push_back(5);



    std::vector<int> expectedValues;

    expectedValues.push_back(12);
    expectedValues.push_back(9);
    expectedValues.push_back(7);
    expectedValues.push_back(5);
    expectedValues.push_back(4);
    expectedValues.push_back(2);




    std::vector<int> actualValues = top_k(inputValues, 0);
    CHECK_EQ(actualValues.size(), std::size_t{0});

    // verify that asking for 0 items returns an empty vector

    // asking for all 6 items should return in the order of the largest first

    actualValues = top_k(inputValues, 6);
    CHECK_EQ(actualValues, expectedValues);




    // asking for 10 items should return the 6 items that can be selected


    actualValues = top_k(inputValues, 10);
    CHECK_EQ(actualValues, expectedValues);




    // empty input should give an empty result as well
    std::vector<int> emptyInput;
    actualValues = top_k(emptyInput, 3);
    CHECK_EQ(actualValues.size(), std::size_t{0});
}







TEST(heap_custom_comparator) {
    MinHeap<int, std::greater<int>> heap;
    // using greater comparison rule

    heap.push(4);
    heap.push(9);
    heap.push(2);
    heap.push(7);



    int previousValue = heap.pop();
    CHECK_EQ(previousValue, 9);

    // we check that every remaining value should not be greater than the one before it

    while (!heap.empty()) {
        int currentValue = heap.pop();
        CHECK(currentValue <= previousValue);
        previousValue = currentValue;
    }


    std::vector<int> inputValues;

    inputValues.push_back(4);
    inputValues.push_back(9);
    inputValues.push_back(2);
    inputValues.push_back(7);

    std::vector<int> selectedValues = top_k(inputValues, 2, std::greater<int>());

    REQUIRE(selectedValues.size() == 2);

    // reversed comparator should select 2 smallest vals

    CHECK_EQ(selectedValues[0], 2);
    CHECK_EQ(selectedValues[1], 4);



    // these results should also go in the opposite direction from the heap pops

    for (std::size_t index = 1; index < selectedValues.size(); index++) {
        CHECK(selectedValues[index - 1] <= selectedValues[index]);
    }
}


TEST(heap_random_and_timing) {
    std::vector<int> inputValues;

    // srand sets the seed so rand repeats its sequence on the same system
    std::srand(309);



    for (int count = 0; count < 100000; count++) {
        int randomValue = std::rand();
        inputValues.push_back(randomValue);
    }




    std::vector<int> sortedValues = inputValues;

    // record the time before and after each operation
    // then we can just subtract and convert the duration to ms
    auto topKStart = std::chrono::steady_clock::now();

    std::vector<int> selectedValues = top_k(inputValues, 10);

    auto topKEnd = std::chrono::steady_clock::now();

    // subtract the start time from the end time
    auto topKElapsed = topKEnd - topKStart;

    // convert that duration to ms
    std::chrono::duration<double, std::milli> topKInMilliseconds = topKElapsed;

    // get the number so we can print it
    double topKMilliseconds = topKInMilliseconds.count();





    auto sortStart = std::chrono::steady_clock::now();

    std::sort(sortedValues.begin(), sortedValues.end(), std::greater<int>());
    auto sortEnd = std::chrono::steady_clock::now();


    // subtract the start time from the end time
    auto sortElapsed = sortEnd - sortStart;
    // convert that duration to ms
    std::chrono::duration<double, std::milli> sortInMilliseconds = sortElapsed;
    // get the number so we can print it
    double sortMilliseconds = sortInMilliseconds.count();



    // check that our 10 results match the 10 largest values from sorting
    REQUIRE(selectedValues.size() == 10);

    for (int index = 0; index < 10; index++) {
        CHECK_EQ(selectedValues[index], sortedValues[index]);
    }

    std::cout << "top_k time: " << topKMilliseconds << " milliseconds\n";
    std::cout << "sort time: " << sortMilliseconds << " milliseconds\n";
}


TEST(heap_empty) {
    MinHeap<int> heap;

    // neither operation can return val from empty heap


    CHECK_THROWS(heap.top(), std::out_of_range);
    CHECK_THROWS(heap.pop(), std::out_of_range);
}

TEST(lru_zero_capacity) {
    LruCache<int, int> cache(0);

    // try storing an entry in a cache but when we don't have room

    cache.put(7, 25);



    CHECK_EQ(cache.size(), std::size_t{0});
    bool keyWasStored = cache.contains(1);
    CHECK(keyWasStored == false);
    // key should not be stored when there is not room for it


    // try retrieving the entry that could not be stored
    const int* returnedValue = cache.get(1);
    CHECK(returnedValue == nullptr);

    auto cacheStats = cache.stats();



    CHECK_EQ(cacheStats.misses, std::size_t{1});

    CHECK_EQ(cacheStats.hits, std::size_t{0});

    CHECK_EQ(cacheStats.evictions, std::size_t{0});

}

TEST(lru_one_capacity) {
    LruCache<int, int> cache(1);

    cache.put(7, 25);
    cache.put(9, 40);
    // we put 2 entries but the cache can only fit 1

    // the second entry should replace the first because only one fits
    bool firstKeyIsStored = cache.contains(7);
    bool secondKeyIsStored = cache.contains(9);

    CHECK(firstKeyIsStored == false);
    CHECK(secondKeyIsStored == true);
    // check that the second key is the only one that ended up being stored


    CHECK_EQ(cache.size(), std::size_t{1});
    // check that the size is 1

    const int* storedValue = cache.get(9);
    REQUIRE(storedValue != nullptr);
    // make sure the entry was found
    CHECK_EQ(*storedValue, 40);

    auto cacheStats = cache.stats();
    CHECK_EQ(cacheStats.evictions, std::size_t{1});
    // check the eviction count is 1
}




TEST(lru_update) {
    LruCache<int, int> cache(2);

    // fill the cache
    cache.put(7, 25);
    cache.put(9, 40);
    // 7 is older in this cache than 9



    // replace key 7's value and make it most recent entry
    cache.put(7, 60);

    // updating should keep both entries without counting any lookup or eviction

    CHECK_EQ(cache.size(), std::size_t{2});

    auto cacheStats = cache.stats();

    CHECK_EQ(cacheStats.hits, std::size_t{0});
    CHECK_EQ(cacheStats.misses, std::size_t{0});
    CHECK_EQ(cacheStats.evictions, std::size_t{0});


    // adding a third key needs room so key 9 should leave because key 7 was updated
    cache.put(11, 80);

    CHECK(cache.contains(7));
    CHECK(cache.contains(9) == false);
    CHECK(cache.contains(11));


    // check the value last because get would also make key 7 recently used

    const int* updatedValue = cache.get(7);

    REQUIRE(updatedValue != nullptr);
    CHECK_EQ(*updatedValue, 60);
}

TEST(lru_erase_head) {

    LruCache<int, int> cache(3);

    cache.put(7, 25);
    cache.put(9, 40);
    cache.put(11, 60);
    // 3 entries in the cache
    // the last entry added is the head, so the order is 11, 9, 7

    bool entryWasRemoved = cache.erase(11);

    CHECK(entryWasRemoved);
    // check that the entry was able to be removed
    CHECK(cache.contains(11) == false);
    CHECK_EQ(cache.size(), std::size_t{2});

    // removing the head should leave the other entries in the same order

    std::vector<int> expectedOrder;
    expectedOrder.push_back(9);
    expectedOrder.push_back(7);

    CHECK_EQ(cache.keys_mru_to_lru(), expectedOrder);

    auto cacheStats = cache.stats();
    CHECK_EQ(cacheStats.evictions, std::size_t{0});
}




TEST(lru_erase_middle) {
    LruCache<int, int> cache(3);

    // each new entry goes to the front
    // so we have order 11, 9, 7
    cache.put(7, 25);
    cache.put(9, 40);
    cache.put(11, 60);

    // remove key 9
    bool entryWasRemoved = cache.erase(9);

    // confirm the removal succeeded and two remain
    CHECK(entryWasRemoved);
    CHECK(cache.contains(9) == false);
    CHECK_EQ(cache.size(), std::size_t{2});

    // also removing 9 should connect 11 directly to 7 without changing their order
    std::vector<int> expectedOrder;
    expectedOrder.push_back(11);
    expectedOrder.push_back(7);


    CHECK_EQ(cache.keys_mru_to_lru(), expectedOrder);



    // choosing to erase an entry should not count as an eviction
    auto cacheStats = cache.stats();
    CHECK_EQ(cacheStats.evictions, std::size_t{0});
}

TEST(lru_erase_tail) {
    LruCache<int, int> cache(3);

    // each new entry goes to the front
    // order is 11, 9, 7

    cache.put(7, 25);
    cache.put(9, 40);
    cache.put(11, 60);

    // key 7 is the tail

    bool entryWasRemoved = cache.erase(7);



    // confirm the removal succeeded and only two entries remain

    CHECK(entryWasRemoved);
    CHECK(cache.contains(7) == false);
    CHECK_EQ(cache.size(), std::size_t{2});


    // key 9 should become the tail
    // we would expect the order to be 11, 9
    std::vector<int> expectedOrder;
    expectedOrder.push_back(11);

    expectedOrder.push_back(9);

    CHECK_EQ(cache.keys_mru_to_lru(), expectedOrder);



    // choosing to erase an entry should not count as an eviction
    auto cacheStats = cache.stats();
    CHECK_EQ(cacheStats.evictions, std::size_t{0});
}


TEST(lru_stats) {

    LruCache<int, int> cache(2);

    cache.put(7, 25);
    cache.put(9, 40);
    // we have a cache with 9, 7

    // finding key 7 should count one hit and move it to the front
    const int* foundValue = cache.get(7);
    REQUIRE(foundValue != nullptr);
    // verify this



    auto cacheStats = cache.stats();

    CHECK_EQ(cacheStats.hits, std::size_t{1});


    // looking for a missing key should count one miss
    const int* missingValue = cache.get(20);
    CHECK(missingValue == nullptr);



    cacheStats = cache.stats();
    CHECK_EQ(cacheStats.misses, std::size_t{1});

    // the cache is full, so adding key 11 should evict key 9

    cache.put(11, 60);

    cacheStats = cache.stats();
    CHECK_EQ(cacheStats.evictions, std::size_t{1});


    // save the counters and order before checking the older entry

    auto statsBeforeContains = cache.stats();

    std::vector<int> orderBeforeContains = cache.keys_mru_to_lru();



    bool keyWasFound = cache.contains(7);
    CHECK(keyWasFound == true);


    // contains should not count as a lookup or move key 7 to the front
    auto statsAfterContains = cache.stats();
    std::vector<int> orderAfterContains = cache.keys_mru_to_lru();

    CHECK_EQ(statsAfterContains.hits, statsBeforeContains.hits);
    CHECK_EQ(statsAfterContains.misses, statsBeforeContains.misses);
    CHECK_EQ(statsAfterContains.evictions, statsBeforeContains.evictions);
    CHECK_EQ(orderAfterContains, orderBeforeContains);
}



TEST(lru_clear) {
    LruCache<int, int> cache(2);
    // fill the cache with 9, 7 so the next new key will need  eviction
    cache.put(7, 25);
    cache.put(9, 40);
    // finding key 7 creates one hit and makes it the most recently used
    const int* foundValue = cache.get(7);
    REQUIRE(foundValue != nullptr);



    // looking for a key that was never stored creates one miss
    const int* missingValue = cache.get(20);
    CHECK(missingValue == nullptr);

    // key 9 is now the oldest, so adding key 11 creates one eviction

    cache.put(11, 60);



    // save and verify the counters so we can compare them after clearing
    auto statsBeforeClear = cache.stats();


    CHECK_EQ(statsBeforeClear.hits, std::size_t{1});
    CHECK_EQ(statsBeforeClear.misses, std::size_t{1});
    CHECK_EQ(statsBeforeClear.evictions, std::size_t{1});



    cache.clear();



    // clearing should remove every entry from both the map and list
    CHECK_EQ(cache.size(), std::size_t{0});

    std::vector<int> remainingKeys = cache.keys_mru_to_lru();
    CHECK_EQ(remainingKeys.size(), std::size_t{0});

    CHECK(cache.contains(7) == false);
    CHECK(cache.contains(9) == false);
    CHECK(cache.contains(11) == false);
    // cache should be empty


    // clearing removes entries but should preserve the counters

    auto statsAfterClear = cache.stats();

    CHECK_EQ(statsAfterClear.hits, statsBeforeClear.hits);
    CHECK_EQ(statsAfterClear.misses, statsBeforeClear.misses);
    CHECK_EQ(statsAfterClear.evictions, statsBeforeClear.evictions);



    // the cache is empty
    // trying to erase a missing key should return false
    bool entryWasRemoved = cache.erase(20);
    CHECK(entryWasRemoved == false);


    // clearing an already empty cache should also be safe
    cache.clear();

    CHECK_EQ(cache.size(), std::size_t{0});
    auto statsAfterSecondClear = cache.stats();

    CHECK_EQ(statsAfterSecondClear.hits, statsBeforeClear.hits);
    CHECK_EQ(statsAfterSecondClear.misses, statsBeforeClear.misses);
    CHECK_EQ(statsAfterSecondClear.evictions, statsBeforeClear.evictions);

    // add a new entry to check that clearing did not leave broken list pointers
    cache.put(15, 80);

    CHECK_EQ(cache.size(), std::size_t{1});

    // retrieving the new value confirms the cache can be used again
    const int* newValue = cache.get(15);
    REQUIRE(newValue != nullptr);
    CHECK_EQ(*newValue, 80);
}




TEST(bst_remove_leaf) {
    MemoryIndex tree;

    // insert 20 first so it becomes the root
    MemoryRecord rootRecord;
    rootRecord.id = 20;
    tree.insert(rootRecord);




    MemoryRecord leftRecord;
    leftRecord.id = 10;
    tree.insert(leftRecord);


    MemoryRecord rightRecord;
    rightRecord.id = 30;
    tree.insert(rightRecord);

    REQUIRE(tree.size() == 3);


    // remove 10
    bool recordWasRemoved = tree.remove(10);
    CHECK(recordWasRemoved == true);

    // only 20 and 30 should remain
    CHECK(tree.find(10) == nullptr);
    CHECK(tree.find(20) != nullptr);
    CHECK(tree.find(30) != nullptr);
    CHECK_EQ(tree.size(), std::size_t{2});
}





TEST(bst_remove_one_child) {

    MemoryIndex tree;

    // insert 20 first so it becomes the root

    MemoryRecord rootRecord;
    rootRecord.id = 20;
    tree.insert(rootRecord);



    MemoryRecord leftRecord;
    leftRecord.id = 10;
    tree.insert(leftRecord);


    MemoryRecord rightRecord;
    rightRecord.id = 30;
    tree.insert(rightRecord);



    // 25 becomes the left child of 30

    MemoryRecord childRecord;
    childRecord.id = 25;
    tree.insert(childRecord);

    REQUIRE(tree.size() == 4);

    // remove 30 so its only child, 25, takes its place

    bool recordWasRemoved = tree.remove(30);
    CHECK(recordWasRemoved == true);

    // the other three records should still be reachable

    CHECK(tree.find(30) == nullptr);
    CHECK(tree.find(10) != nullptr);
    CHECK(tree.find(20) != nullptr);
    CHECK(tree.find(25) != nullptr);

    CHECK_EQ(tree.size(), std::size_t{3});

}




TEST(bst_remove_root) {
    MemoryIndex tree;



    MemoryRecord rootRecord;
    rootRecord.id = 20;
    tree.insert(rootRecord);

    MemoryRecord childRecord;
    childRecord.id = 10;
    tree.insert(childRecord);

    REQUIRE(tree.size() == 2);


    // removing the root should make its only child the new root
    bool recordWasRemoved = tree.remove(20);
    CHECK(recordWasRemoved == true);


    CHECK(tree.find(20) == nullptr);
    CHECK(tree.find(10) != nullptr);
    CHECK_EQ(tree.size(), std::size_t{1});
    CHECK_EQ(tree.height(), std::size_t{1});

    // removing the last node should leave an empty tree
    recordWasRemoved = tree.remove(10);
    CHECK(recordWasRemoved == true);

    CHECK(tree.find(10) == nullptr);
    CHECK_EQ(tree.size(), std::size_t{0});
    CHECK_EQ(tree.height(), std::size_t{0});
}



TEST(bst_duplicate) {
    MemoryIndex tree;

    MemoryRecord originalRecord;
    originalRecord.id = 20;
    originalRecord.text = "original";

    bool firstInsertWorked = tree.insert(originalRecord);
    CHECK(firstInsertWorked == true);



    // we add the same id with different text
    MemoryRecord duplicateRecord;

    duplicateRecord.id = 20;
    duplicateRecord.text = "replacement";


    bool secondInsertWorked = tree.insert(duplicateRecord);
    CHECK(secondInsertWorked == false);


    // rejecting the duplicate should keep the original record and size
    CHECK_EQ(tree.size(), std::size_t{1});



    const MemoryRecord* storedRecord = tree.find(20);
    REQUIRE(storedRecord != nullptr);
    CHECK_EQ(storedRecord->text, std::string("original"));
}


struct SaveRecordId {
    // this points to the vector where we want to save the visited ids
    std::vector<std::uint64_t>* visitedIds;

    // each time the traversal calls this object, add the record's id to that vector
    void operator()(const MemoryRecord& record) const {
        visitedIds->push_back(record.id);
    }
};

TEST(bst_order_and_height) {
    MemoryIndex tree;



    // insert the root 20 first
    MemoryRecord rootRecord;
    rootRecord.id = 20;
    tree.insert(rootRecord);



    MemoryRecord rightRecord;
    rightRecord.id = 30;
    tree.insert(rightRecord);


    MemoryRecord leftRecord;
    leftRecord.id = 10;
    tree.insert(leftRecord);



    REQUIRE(tree.size() == 3);


    // the roots children make the second level
    CHECK_EQ(tree.height(), std::size_t{2});


    // this vector will hold the ids in traversal order

    std::vector<std::uint64_t> actualOrder;



    // create object that saves ids 
    // also tell it which vector to use
    SaveRecordId saveRecordId;
    saveRecordId.visitedIds = &actualOrder;


    // visit each record and let our object add its id to actualOrder
    tree.for_each_in_order(saveRecordId);


    // we inserted 20, 30, 10, but the traversal should give us 10, 20, 30
    std::vector<std::uint64_t> expectedOrder;
    expectedOrder.push_back(10);
    expectedOrder.push_back(20);
    expectedOrder.push_back(30);



    // check that we got every id in the correct order
    CHECK_EQ(actualOrder, expectedOrder);
}





TEST(bst_height_comparison) {

    MemoryIndex orderedTree;
    MemoryIndex shuffledTree;


    // build the first tree by inserting ids from 1 through 1000 in order
    for (std::uint64_t id = 1; id <= 1000; id++) {

        MemoryRecord recordToInsert;
        recordToInsert.id = id;


        bool recordWasInserted = orderedTree.insert(recordToInsert);
        REQUIRE(recordWasInserted == true);
    }





    // save the same ids in a vector 
    // this way we can shuffle their insertion order
    std::vector<std::uint64_t> shuffledIds;

    for (std::uint64_t id = 1; id <= 1000; id++) {
        shuffledIds.push_back(id);
    }





    // by using a seed the shuffle should be repeatable on the same implementation
    std::mt19937 generator(309);
    std::shuffle(shuffledIds.begin(), shuffledIds.end(), generator);


    // build the second tree using shuffled ids
    for (std::size_t index = 0; index < shuffledIds.size(); index++) {
        MemoryRecord recordToInsert;
        recordToInsert.id = shuffledIds[index];

        bool recordWasInserted = shuffledTree.insert(recordToInsert);
        REQUIRE(recordWasInserted == true);
    }




    CHECK_EQ(orderedTree.size(), std::size_t{1000});

    CHECK_EQ(shuffledTree.size(), std::size_t{1000});


    // collect the ids visited in each tree so we can check their contents

    std::vector<std::uint64_t> orderedTreeIds;

    SaveRecordId saveOrderedTreeIds;

    saveOrderedTreeIds.visitedIds = &orderedTreeIds;


    orderedTree.for_each_in_order(saveOrderedTreeIds);


    std::vector<std::uint64_t> shuffledTreeIds;

    SaveRecordId saveShuffledTreeIds;
    saveShuffledTreeIds.visitedIds = &shuffledTreeIds;

    shuffledTree.for_each_in_order(saveShuffledTreeIds);


    // check the lengths before accessing vectors by index

    REQUIRE(orderedTreeIds.size() == 1000);
    REQUIRE(shuffledTreeIds.size() == 1000);


    // both traversals give 1 through 1000
    // insertion order should change the shape but not the records that are stored
    for (std::size_t index = 0; index < orderedTreeIds.size(); index++) {
        std::uint64_t expectedId = index + 1;

        CHECK_EQ(orderedTreeIds[index], expectedId);
        CHECK_EQ(shuffledTreeIds[index], expectedId);
    }

    std::size_t orderedHeight = orderedTree.height();
    std::size_t shuffledHeight = shuffledTree.height();


    // increasing ids should create a chain with one node per level
    CHECK_EQ(orderedHeight, std::size_t{1000});


    // print both of the measurements for our design log
    std::cout << "height with ids inserted in order: " << orderedHeight << "\n";

    std::cout << "height with ids inserted shuffled: " << shuffledHeight << "\n";
}




TEST(bst_clear) {
    MemoryIndex tree;


    MemoryRecord firstRecord;
    firstRecord.id = 20;
    firstRecord.text = "original memory";
    tree.insert(firstRecord);


    MemoryRecord secondRecord;
    secondRecord.id = 10;
    tree.insert(secondRecord);



    MemoryRecord thirdRecord;
    thirdRecord.id = 30;
    tree.insert(thirdRecord);


    REQUIRE(tree.size() == 3);


    // clear the tree
    // we also check that all the records are gone
    tree.clear();


    CHECK_EQ(tree.size(), std::size_t{0});

    CHECK_EQ(tree.height(), std::size_t{0});




    CHECK(tree.find(10) == nullptr);
    CHECK(tree.find(20) == nullptr);
    CHECK(tree.find(30) == nullptr);




    // clearing an already empty tree should also be safe

    tree.clear();

    bool recordWasRemoved = tree.remove(20);
    CHECK(recordWasRemoved == false);



    CHECK_EQ(tree.size(), std::size_t{0});
    CHECK_EQ(tree.height(), std::size_t{0});


    // reuse an old id with new text to check that the old record is fully gone

    MemoryRecord newRecord;
    newRecord.id = 20;
    newRecord.text = "replacement after clear";



    bool recordWasInserted = tree.insert(newRecord);
    CHECK(recordWasInserted == true);


    CHECK_EQ(tree.size(), std::size_t{1});
    CHECK_EQ(tree.height(), std::size_t{1});



    // the reused id should now hold the new text

    const MemoryRecord* storedRecord = tree.find(20);



    REQUIRE(storedRecord != nullptr);
    CHECK_EQ(storedRecord->text, std::string("replacement after clear"));
    
}


int main(int argc, char** argv) { return mt::run_all(argc, argv); }