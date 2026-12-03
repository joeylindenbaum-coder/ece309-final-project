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


TEST(ctx_keeps_everything_when_it_fits) {
    std::vector<ContextItem> messages;

    // we add a user message, an assistant message, and a tool message and none are pinned because that is already false by default

    ContextItem userMessage;
    userMessage.role = Role::User;
    userMessage.tokens = 35;
    messages.push_back(userMessage);



    ContextItem assistantMessage;
    assistantMessage.role = Role::Assistant;
    assistantMessage.tokens = 30;
    messages.push_back(assistantMessage);


    ContextItem toolMessage;
    toolMessage.role = Role::Tool;
    toolMessage.tokens = 20;
    messages.push_back(toolMessage);




    // these add up to 85 tokens so there should be room for all of them, also we use zero for keep_recent so nothing is protected for being recent

    ContextPlan plan = select_context(messages, 100, 0);



    // first make sure we got three indices back so we can check them
    REQUIRE(plan.keep.size() == 3);



    // since nothing needed to be dropped, the indices should still be 0, 1, 2

    for (std::size_t index = 0; index < messages.size(); index++) {
        CHECK_EQ(plan.keep[index], index);
    }


    // we kept all the messages so the total should still be 85
    CHECK_EQ(plan.total_tokens, std::size_t{85});
    CHECK(plan.over_budget == false);
}


TEST(ctx_keeps_protected_messages) {
    // first we check that a system message stays even though 80 tokens will not fit in our budget of 50

    std::vector<ContextItem> systemMessages;




    ContextItem systemMessage;
    systemMessage.role = Role::System;
    systemMessage.tokens = 40;

    systemMessages.push_back(systemMessage);




    ContextItem ordinaryUserMessage;
    ordinaryUserMessage.role = Role::User;
    ordinaryUserMessage.tokens = 40;
    systemMessages.push_back(ordinaryUserMessage);


    // neither is protected for being recent so the system message should stay because of its role
    ContextPlan systemPlan = select_context(systemMessages, 50, 0);



    // the system message is at index zero and the user message should be gone
    std::vector<std::size_t> expectedSystemIndices;
    expectedSystemIndices.push_back(0);




    bool systemProtectionPassed =
        systemPlan.keep == expectedSystemIndices &&
        systemPlan.total_tokens == 40 &&
        systemPlan.over_budget == false;


    CHECK(systemProtectionPassed);



    // now we check a pinned tool message because a tool would normally be dropped first

    std::vector<ContextItem> pinnedMessages;



    ContextItem pinnedToolMessage;
    pinnedToolMessage.role = Role::Tool;
    pinnedToolMessage.tokens = 30;
    pinnedToolMessage.pinned = true;
    pinnedMessages.push_back(pinnedToolMessage);


    ContextItem ordinaryAssistantMessage;
    ordinaryAssistantMessage.role = Role::Assistant;

    ordinaryAssistantMessage.tokens = 40;
    pinnedMessages.push_back(ordinaryAssistantMessage);




    // 70 tokens will not fit in 40 so the assistant message has to go because the tool message is pinned
    ContextPlan pinnedPlan = select_context(pinnedMessages, 40, 0);


    std::vector<std::size_t> expectedPinnedIndices;
    expectedPinnedIndices.push_back(0);



    // only the pinned message should be left and it uses 30 tokens
    bool pinnedProtectionPassed =
        pinnedPlan.keep == expectedPinnedIndices &&
        pinnedPlan.total_tokens == 30 &&
        pinnedPlan.over_budget == false;


    CHECK(pinnedProtectionPassed);



    // last we check recent protection with a user message first and a tool message second
    std::vector<ContextItem> recentMessages;


    ContextItem olderUserMessage;
    olderUserMessage.role = Role::User;
    olderUserMessage.tokens = 35;
    recentMessages.push_back(olderUserMessage);




    ContextItem recentToolMessage;
    recentToolMessage.role = Role::Tool;
    recentToolMessage.tokens = 25;
    recentMessages.push_back(recentToolMessage);



    // keep_recent is one so the last message must stay and the older user message should go

    ContextPlan recentPlan = select_context(recentMessages, 30, 1);


    // the tool message is at index one because we added it second
    std::vector<std::size_t> expectedRecentIndices;
    expectedRecentIndices.push_back(1);



    bool recentProtectionPassed =
        recentPlan.keep == expectedRecentIndices &&
        recentPlan.total_tokens == 25 &&
        recentPlan.over_budget == false;


    CHECK(recentProtectionPassed);




    // we checked each case separately and now we check that all three results were true together

    bool allProtectionChecksPassed =
        systemProtectionPassed &&
        pinnedProtectionPassed &&
        recentProtectionPassed;


    CHECK(allProtectionChecksPassed);
}




TEST(ctx_drops_messages_in_correct_order) {
    // first check that a tool message goes before an assistant or user message

    std::vector<ContextItem> toolMessages;



    ContextItem userMessage;

    userMessage.role = Role::User;
    userMessage.tokens = 20;

    toolMessages.push_back(userMessage);



    ContextItem assistantMessage;
    assistantMessage.role = Role::Assistant;
    assistantMessage.tokens = 20;
    toolMessages.push_back(assistantMessage);


    ContextItem toolMessage;
    toolMessage.role = Role::Tool;
    toolMessage.tokens = 20;
    toolMessages.push_back(toolMessage);





    // there are 60 tokens so dropping the tool message should leave exactly 40

    ContextPlan toolPlan = select_context(toolMessages, 40, 0);


    std::vector<std::size_t> expectedAfterToolDrop;

    expectedAfterToolDrop.push_back(0);
    expectedAfterToolDrop.push_back(1);



    CHECK_EQ(toolPlan.keep, expectedAfterToolDrop);
    CHECK_EQ(toolPlan.total_tokens, std::size_t{40});
    CHECK(toolPlan.over_budget == false);



    // now check that an assistant message goes before a user message

    std::vector<ContextItem> assistantMessages;

    assistantMessages.push_back(userMessage);
    assistantMessages.push_back(assistantMessage);



    // both use 20 tokens so only the user message should stay

    
    ContextPlan assistantPlan = select_context(assistantMessages, 20, 0);

    std::vector<std::size_t> expectedAfterAssistantDrop;

    expectedAfterAssistantDrop.push_back(0);



    CHECK_EQ(assistantPlan.keep, expectedAfterAssistantDrop);
    CHECK_EQ(assistantPlan.total_tokens, std::size_t{20});
    CHECK(assistantPlan.over_budget == false);



    // last check that the older message goes first when their roles are the same

    std::vector<ContextItem> sameRoleMessages;



    sameRoleMessages.push_back(toolMessage);
    sameRoleMessages.push_back(toolMessage);



    // the first tool message is older so only the one at index 1 should stay
    ContextPlan oldestPlan = select_context(sameRoleMessages, 20, 0);



    std::vector<std::size_t> expectedAfterOldestDrop;

    expectedAfterOldestDrop.push_back(1);


    CHECK_EQ(oldestPlan.keep, expectedAfterOldestDrop);
    CHECK_EQ(oldestPlan.total_tokens, std::size_t{20});
    CHECK(oldestPlan.over_budget == false);

}



TEST(ctx_reports_when_protected_messages_exceed_budget) {

    std::vector<ContextItem> messages;

    ContextItem systemMessage;
    systemMessage.role = Role::System;
    systemMessage.tokens = 75;
    messages.push_back(systemMessage);


    ContextItem toolMessage;
    toolMessage.role = Role::Tool;
    toolMessage.tokens = 45;
    toolMessage.pinned = true;
    messages.push_back(toolMessage);


    // both messages are protected so all 120 tokens must stay even though the budget is 100

    ContextPlan protectedPlan = select_context(messages, 100, 0);



    std::vector<std::size_t> expectedProtectedIndices;

    expectedProtectedIndices.push_back(0);

    expectedProtectedIndices.push_back(1);




    bool protectedCasePassed =
        protectedPlan.keep == expectedProtectedIndices && protectedPlan.total_tokens == 120 && protectedPlan.over_budget == true;
    CHECK(protectedCasePassed);


    // now remove the tool message's protection in the actual list we pass to the function

    messages[1].pinned = false;


    ContextPlan unprotectedPlan = select_context(messages, 100, 0);


    // the tool message can now be dropped so only the system message should remain

    std::vector<std::size_t> expectedUnprotectedIndices;
    expectedUnprotectedIndices.push_back(0);



    bool unprotectedCasePassed = unprotectedPlan.keep == expectedUnprotectedIndices && unprotectedPlan.total_tokens == 75 && unprotectedPlan.over_budget == false;

    CHECK(unprotectedCasePassed);

    // one plan should keep the tool message and the other should drop it

    bool bothCasesPassed = protectedCasePassed && unprotectedCasePassed;

    CHECK(bothCasesPassed);
}



TEST(ctx_keeps_all_when_recent_count_is_too_large) {
    std::vector<ContextItem> messages;


    ContextItem userMessage;
    userMessage.role = Role::User;
    userMessage.tokens = 35;
    messages.push_back(userMessage);



    ContextItem toolMessage;
    toolMessage.role = Role::Tool;

    toolMessage.tokens = 25;
    messages.push_back(toolMessage);

    // there are only two messages but we ask to keep five so neither should be dropped

    ContextPlan plan = select_context(messages, 40, 5);



    // make sure both indices are there before trying to read them

    REQUIRE(plan.keep.size() == 2);



    CHECK_EQ(plan.keep[0], std::size_t{0});
    CHECK_EQ(plan.keep[1], std::size_t{1});


    // both messages stayed so we still have 60 tokens which is more than our budget of 40
    CHECK_EQ(plan.total_tokens, std::size_t{60});
    CHECK(plan.over_budget == true);
}


TEST(pol_allowlist_checks_program_names) {

    std::vector<std::string> allowedPrograms;

    allowedPrograms.push_back("git");
    allowedPrograms.push_back("ls");


    AllowlistPolicy policy(allowedPrograms);

    CommandRequest request;

    // git is in the list so this request should be allowed

    request.program = "git";
    Decision result = policy.evaluate(request);



    CHECK(result.kind == Decision::Kind::Allow);
    CHECK_EQ(result.policy, std::string("allowlist"));
    CHECK(result.reason.empty() == false);



    // change the same request to a program we did not put in the list

    request.program = "python3";
    result = policy.evaluate(request);



    CHECK(result.kind == Decision::Kind::Deny);
    CHECK_EQ(result.policy, std::string("allowlist"));

    CHECK(result.reason.empty() == false);



    // this name contains git but is not an exact match so it should still be denied

    request.program = "git-extra";
    result = policy.evaluate(request);



    CHECK(result.kind == Decision::Kind::Deny);
    CHECK_EQ(result.policy, std::string("allowlist"));
    CHECK(result.reason.empty() == false);

}


TEST(pol_patterns_checks_blocked_text) {

    CommandRequest request;
    request.program = "echo";
    request.args.push_back("hello");



    std::vector<std::string> blockedPatterns;
    blockedPatterns.push_back("");
    blockedPatterns.push_back("sudo");



    // neither should block echo hello because sudo is missing and the empty pattern should be ignored
    ArgumentPatternPolicy firstPolicy(blockedPatterns);
    Decision firstResult = firstPolicy.evaluate(request);



    CHECK(firstResult.kind == Decision::Kind::Allow);
    CHECK_EQ(firstResult.policy, std::string("patterns"));
    CHECK(firstResult.reason.empty() == false);




    // add text that matches the program and argument together
    blockedPatterns.push_back("echo hello");


    ArgumentPatternPolicy secondPolicy(blockedPatterns);
    Decision secondResult = secondPolicy.evaluate(request);



    CHECK(secondResult.kind == Decision::Kind::Deny);
    CHECK_EQ(secondResult.policy, std::string("patterns"));
    CHECK(secondResult.reason.empty() == false);



    // use a separate list so we know the argument itself is what causes this denial
    std::vector<std::string> argumentPatterns;

    argumentPatterns.push_back("hello");


    ArgumentPatternPolicy thirdPolicy(argumentPatterns);
    Decision thirdResult = thirdPolicy.evaluate(request);



    CHECK(thirdResult.kind == Decision::Kind::Deny);
    CHECK_EQ(thirdResult.policy, std::string("patterns"));
    CHECK(thirdResult.reason.empty() == false);

}



TEST(pol_confirm_checks_different_lists) {

    CommandRequest request;

    request.program = "clang++";

    std::vector<std::string> programNames;



    // with nothing listed there should be no reason to ask

    ConfirmPolicy emptyPolicy(programNames);
    Decision emptyResult = emptyPolicy.evaluate(request);



    CHECK(emptyResult.kind == Decision::Kind::Allow);
    CHECK_EQ(emptyResult.policy, std::string("confirm"));

    CHECK(emptyResult.reason.empty() == false);



    programNames.push_back("node");

    ConfirmPolicy unrelatedPolicy(programNames);
    Decision unrelatedResult = unrelatedPolicy.evaluate(request);



    // node is listed but our request is for clang++ so it should still allow

    CHECK(unrelatedResult.kind == Decision::Kind::Allow);
    CHECK_EQ(unrelatedResult.policy, std::string("confirm"));
    CHECK(unrelatedResult.reason.empty() == false);




    programNames.push_back("clang++");

    ConfirmPolicy matchingPolicy(programNames);
    Decision matchingResult = matchingPolicy.evaluate(request);


    // the same request should now need confirmation because its name is listed

    CHECK(matchingResult.kind == Decision::Kind::Ask);
    CHECK_EQ(matchingResult.policy, std::string("confirm"));
    CHECK(matchingResult.reason.empty() == false);

}


TEST(pol_rate_limit_tracks_allowed_requests) {

    ManualClock clock;
    RateLimitPolicy policy(1, 12.0, clock);



    CommandRequest request;
    request.program = "printf";


    // no requests have happened so moving time forward should leave the queue empty

    clock.advance(20);
    CHECK_EQ(policy.tracked(), std::size_t{0});

    // the first request should use the one available slot

    Decision result = policy.evaluate(request);



    CHECK(result.kind == Decision::Kind::Allow);
    CHECK_EQ(result.policy, std::string("ratelimit"));

    CHECK(result.reason.empty() == false);
    CHECK_EQ(policy.tracked(), std::size_t{1});



    // another request at the same time should be denied without adding a timestamp

    result = policy.evaluate(request);

    CHECK(result.kind == Decision::Kind::Deny);
    CHECK_EQ(result.policy, std::string("ratelimit"));
    CHECK(result.reason.empty() == false);
    CHECK_EQ(policy.tracked(), std::size_t{1});



    // after 11 seconds the first request still counts because our window is 12
    clock.advance(11);

    result = policy.evaluate(request);


    CHECK(result.kind == Decision::Kind::Deny);
    CHECK_EQ(result.policy, std::string("ratelimit"));
    CHECK(result.reason.empty() == false);
    CHECK_EQ(policy.tracked(), std::size_t{1});



    // one more second makes the original request exactly 12 seconds old so the new one can go through
    clock.advance(1);
    result = policy.evaluate(request);



    CHECK(result.kind == Decision::Kind::Allow);
    CHECK_EQ(result.policy, std::string("ratelimit"));
    CHECK(result.reason.empty() == false);
    CHECK_EQ(policy.tracked(), std::size_t{1});



    // now check a separate policy with no available slots
    RateLimitPolicy zeroLimitPolicy(0, 12.0, clock);
    Decision zeroLimitResult = zeroLimitPolicy.evaluate(request);



    CHECK(zeroLimitResult.kind == Decision::Kind::Deny);
    CHECK_EQ(zeroLimitResult.policy, std::string("ratelimit"));

    CHECK(zeroLimitResult.reason.empty() == false);
    CHECK_EQ(zeroLimitPolicy.tracked(), std::size_t{0});


    // waiting should not let anything through when the limit itself is zero

    clock.advance(12);
    zeroLimitResult = zeroLimitPolicy.evaluate(request);



    CHECK(zeroLimitResult.kind == Decision::Kind::Deny);
    CHECK_EQ(zeroLimitResult.policy, std::string("ratelimit"));
    CHECK(zeroLimitResult.reason.empty() == false);
    CHECK_EQ(zeroLimitPolicy.tracked(), std::size_t{0});


}




TEST(pol_chain_allows_or_rejects_basic_cases) {

    CommandRequest commandToCheck;
    commandToCheck.program = "date";


    PolicyChain approvingChain;


    auto firstAllowRule = std::make_unique<FixedPolicy>(
        Decision::Kind::Allow, "rule_one");



    auto secondAllowRule = std::make_unique<FixedPolicy>(
        Decision::Kind::Allow, "rule_two");


    // these let us check how many times each rule ran after moving them into the chain

    FixedPolicy* firstRuleToCheck = firstAllowRule.get();

    FixedPolicy* secondRuleToCheck = secondAllowRule.get();



    bool firstRuleWasAdded = approvingChain.add(std::move(firstAllowRule));
    CHECK(firstRuleWasAdded);

    CHECK_EQ(approvingChain.size(), std::size_t{1});




    bool secondRuleWasAdded = approvingChain.add(std::move(secondAllowRule));
    CHECK(secondRuleWasAdded);

    CHECK_EQ(approvingChain.size(), std::size_t{2});



    // neither rule objects to the command so the chain should allow it
    Decision chainDecision = approvingChain.evaluate(commandToCheck);



    bool decisionIsAllow = chainDecision.kind == Decision::Kind::Allow;

    bool decisionNamesTheChain = chainDecision.policy == "chain";


    bool decisionHasAReason = chainDecision.reason.empty() == false;


    CHECK(decisionIsAllow);

    CHECK(decisionNamesTheChain);

    CHECK(decisionHasAReason);
    CHECK_EQ(firstRuleToCheck->calls, 1);
    
    CHECK_EQ(secondRuleToCheck->calls, 1);


    // run the same command through again and make sure both rules actually run again
    chainDecision = approvingChain.evaluate(commandToCheck);

    decisionIsAllow = chainDecision.kind == Decision::Kind::Allow;
    
    
    decisionNamesTheChain = chainDecision.policy == "chain";
    decisionHasAReason = chainDecision.reason.empty() == false;




    CHECK(decisionIsAllow);
    CHECK(decisionNamesTheChain);
    CHECK(decisionHasAReason);
    CHECK_EQ(firstRuleToCheck->calls, 2);
    CHECK_EQ(secondRuleToCheck->calls, 2);




    // a null pointer should not become an entry in this separate chain

    PolicyChain chainForNullCheck;



    bool nullRuleWasAdded = chainForNullCheck.add(nullptr);


    CHECK(nullRuleWasAdded == false);

    CHECK_EQ(chainForNullCheck.size(), std::size_t{0});




    // a chain with no rules should deny because nothing is there to approve the command

    PolicyChain chainWithNoRules;
    Decision noRulesDecision = chainWithNoRules.evaluate(commandToCheck);



    bool noRulesDecisionIsDeny = noRulesDecision.kind == Decision::Kind::Deny;

    bool noRulesDecisionNamesTheChain = noRulesDecision.policy == "chain";

    bool noRulesDecisionHasAReason = noRulesDecision.reason.empty() == false;

    CHECK(noRulesDecisionIsDeny);

    CHECK(noRulesDecisionNamesTheChain);
    CHECK(noRulesDecisionHasAReason);
    
}


TEST(pol_nested_chain_preserves_decisions) {

    CommandRequest request;
    request.program = "whoami";




    PolicyChain outerDenyChain;

    auto innerDenyChain = std::make_unique<PolicyChain>();


    // the inner chain allows first but then reaches a rule that denies
    REQUIRE(innerDenyChain->add(std::make_unique<FixedPolicy>(
        Decision::Kind::Allow, "initial_check")));


    REQUIRE(innerDenyChain->add(std::make_unique<FixedPolicy>(

        Decision::Kind::Deny, "blocked_action")));
        
    // the outer chain asks first but the denial inside the inner chain should override it

    REQUIRE(outerDenyChain.add(std::make_unique<FixedPolicy>(
        Decision::Kind::Ask, "approval_needed")));


    REQUIRE(outerDenyChain.add(std::move(innerDenyChain)));

    Decision deniedResult = outerDenyChain.evaluate(request);

    // both chains should pass along the denying rule's decision without replacing its details
    CHECK(deniedResult.kind == Decision::Kind::Deny);
    CHECK_EQ(deniedResult.policy, std::string("blocked_action"));
    CHECK_EQ(deniedResult.reason, std::string("fixed deny"));




    // use separate chains to check that an ask also passes through unchanged
    PolicyChain outerAskChain;
    auto innerAskChain = std::make_unique<PolicyChain>();




    REQUIRE(innerAskChain->add(std::make_unique<FixedPolicy>(
        Decision::Kind::Ask, "review_needed")));


    REQUIRE(outerAskChain.add(std::move(innerAskChain)));


    Decision askResult = outerAskChain.evaluate(request);



    // there is no denial here so the inner rule's ask should reach the outside
    CHECK(askResult.kind == Decision::Kind::Ask);
    CHECK_EQ(askResult.policy, std::string("review_needed"));

    CHECK_EQ(askResult.reason, std::string("fixed ask"));
}




TEST(graph_chain_updates_when_requirement_is_added) {


    DepGraph graph;


    REQUIRE(graph.add_node("make-chart"));

    REQUIRE(graph.add_node("calculate-totals"));
    REQUIRE(graph.add_edge("make-chart", "calculate-totals"));




    std::vector<std::string> loadingOrder;

    std::string error;


    // start with two skills so calculating totals should come before making the chart

    bool orderWasFound = graph.order_from("make-chart", &loadingOrder, &error);


    REQUIRE(orderWasFound);

    REQUIRE(loadingOrder.size() == 2);



    CHECK_EQ(loadingOrder[0], std::string("calculate-totals"));
    CHECK_EQ(loadingOrder[1], std::string("make-chart"));



    // now extend the chain because calculating totals also needs the data

    REQUIRE(graph.add_node("read-data"));
    REQUIRE(graph.add_edge("calculate-totals", "read-data"));



    // use the same vector again so we also check that the old result gets replaced
    orderWasFound = graph.order_from("make-chart", &loadingOrder, &error);



    REQUIRE(orderWasFound);
    REQUIRE(loadingOrder.size() == 3);

    CHECK_EQ(loadingOrder[0], std::string("read-data"));

    CHECK_EQ(loadingOrder[1], std::string("calculate-totals"));

    CHECK_EQ(loadingOrder[2], std::string("make-chart"));
}




TEST(graph_diamond_checks_each_branch_then_together) {

    DepGraph graph;




    REQUIRE(graph.add_node("summary"));
    REQUIRE(graph.add_node("totals"));
    REQUIRE(graph.add_node("chart"));

    REQUIRE(graph.add_node("read"));




    REQUIRE(graph.add_edge("summary", "totals"));
    REQUIRE(graph.add_edge("summary", "chart"));
    REQUIRE(graph.add_edge("totals", "read"));
    REQUIRE(graph.add_edge("chart", "read"));


    std::vector<std::string> loadingOrder;

    std::string error;


    // first check the totals branch on its own because it needs read before totals

    bool orderWasFound = graph.order_from("totals", &loadingOrder, &error);


    REQUIRE(orderWasFound);

    REQUIRE(loadingOrder.size() == 2);



    CHECK_EQ(loadingOrder[0], std::string("read"));
    CHECK_EQ(loadingOrder[1], std::string("totals"));



    // now check the chart branch on its own which also needs read first
    orderWasFound = graph.order_from("chart", &loadingOrder, &error);


    REQUIRE(orderWasFound);
    REQUIRE(loadingOrder.size() == 2);


    CHECK_EQ(loadingOrder[0], std::string("read"));

    CHECK_EQ(loadingOrder[1], std::string("chart"));



    // finally start from summary so both branches are part of the same search

    orderWasFound = graph.order_from("summary", &loadingOrder, &error);


    REQUIRE(orderWasFound);


    // all four skills should appear and read should not be repeated for the second branch

    REQUIRE(loadingOrder.size() == 4);

    CHECK_EQ(loadingOrder[0], std::string("read"));
    CHECK_EQ(loadingOrder[1], std::string("totals"));
    CHECK_EQ(loadingOrder[2], std::string("chart"));
    CHECK_EQ(loadingOrder[3], std::string("summary"));


}


TEST(graph_self_loop_changes_success_to_failure) {

    DepGraph graph;

    REQUIRE(graph.add_node("load-settings"));



    std::vector<std::string> loadingOrder;
    std::string error;


    // with no requirements this skill should load by itself

    bool orderWasFound = graph.order_from("load-settings", &loadingOrder, &error);



    REQUIRE(orderWasFound);

    REQUIRE(loadingOrder.size() == 1);
    CHECK_EQ(loadingOrder[0], std::string("load-settings"));




    // now make it require itself so the search should find a cycle

    REQUIRE(graph.add_edge("load-settings", "load-settings"));

    orderWasFound = graph.order_from("load-settings", &loadingOrder, &error);


    bool cycleWasRejected = orderWasFound == false;

    bool cycleMessageWasCorrect = error == "cycle: load-settings -> load-settings";


    CHECK(cycleWasRejected);

    CHECK(cycleMessageWasCorrect);
    
}


TEST(graph_reports_cycle_after_last_connection_is_added) {

    DepGraph graph;

    REQUIRE(graph.add_node("create-report"));

    REQUIRE(graph.add_node("calculate-totals"));
    REQUIRE(graph.add_node("clean-data"));
    REQUIRE(graph.add_node("read-file"));



    REQUIRE(graph.add_edge("create-report", "calculate-totals"));
    REQUIRE(graph.add_edge("calculate-totals", "clean-data"));
    REQUIRE(graph.add_edge("clean-data", "read-file"));



    std::vector<std::string> loadingOrder;

    std::string error;


    // this should work because we read the file, clean the data, calculate totals, then create the report

    bool orderWasFound = graph.order_from("create-report", &loadingOrder, &error);



    REQUIRE(orderWasFound);

    REQUIRE(loadingOrder.size() == 4);


    CHECK_EQ(loadingOrder[0], std::string("read-file"));
    CHECK_EQ(loadingOrder[1], std::string("clean-data"));

    CHECK_EQ(loadingOrder[2], std::string("calculate-totals"));
    CHECK_EQ(loadingOrder[3], std::string("create-report"));




    // make reading the file require the totals so these three skills now depend on each other in a cycle

    REQUIRE(graph.add_edge("read-file", "calculate-totals"));

    orderWasFound = graph.order_from("create-report", &loadingOrder, &error);


    bool cycleWasRejected = orderWasFound == false;

    // create-report leads into the cycle but is not part of it so its name should be left out
    bool cycleMessageWasCorrect = error == "cycle: calculate-totals -> clean-data -> read-file -> calculate-totals";


    CHECK(cycleWasRejected);
    CHECK(cycleMessageWasCorrect);

}



TEST(graph_dependents_stays_correct_as_connections_are_added) {
    DepGraph graph;


    REQUIRE(graph.add_node("read-source"));
    REQUIRE(graph.add_node("write-summary"));
    REQUIRE(graph.add_node("make-table"));



    REQUIRE(graph.add_edge("write-summary", "read-source"));
    REQUIRE(graph.add_edge("make-table", "read-source"));


    // write-summary was connected first but make-table should come first alphabetically
    std::vector<std::string> dependentSkills = graph.dependents("read-source");


    REQUIRE(dependentSkills.size() == 2);


    CHECK_EQ(dependentSkills[0], std::string("make-table"));

    CHECK_EQ(dependentSkills[1], std::string("write-summary"));



    // now add a skill that depends on both branches so there are two paths to it

    REQUIRE(graph.add_node("archive-output"));
    REQUIRE(graph.add_edge("archive-output", "write-summary"));
    REQUIRE(graph.add_edge("archive-output", "make-table"));



    dependentSkills = graph.dependents("read-source");


    // archive-output should appear once and come after the two direct dependents

    REQUIRE(dependentSkills.size() == 3);


    CHECK_EQ(dependentSkills[0], std::string("make-table"));
    CHECK_EQ(dependentSkills[1], std::string("write-summary"));
    CHECK_EQ(dependentSkills[2], std::string("archive-output"));



    // connect back around to create a cycle and check that the result does not change

    REQUIRE(graph.add_edge("read-source", "archive-output"));


    dependentSkills = graph.dependents("read-source");


    // there should still be just three entries with no repeated skills or read-source itself

    REQUIRE(dependentSkills.size() == 3);


    CHECK_EQ(dependentSkills[0], std::string("make-table"));
    CHECK_EQ(dependentSkills[1], std::string("write-summary"));
    CHECK_EQ(dependentSkills[2], std::string("archive-output"));


}



TEST(index_updates_lists_when_documents_are_added) {
    SkillIndex index;

    // start with one document where json appears twice

    index.add(0, "open json json");



    const std::vector<std::size_t>* documentList = index.postings("json");


    REQUIRE(documentList != nullptr);

    REQUIRE(documentList->size() == 1);
    CHECK_EQ((*documentList)[0], std::size_t{0});



    documentList = index.postings("open");


    REQUIRE(documentList != nullptr);
    REQUIRE(documentList->size() == 1);
    CHECK_EQ((*documentList)[0], std::size_t{0});



    CHECK_EQ(index.word_count(), std::size_t{2});



    // the next document shares json and adds settings as a new word

    index.add(1, "json settings");



    documentList = index.postings("json");


    REQUIRE(documentList != nullptr);
    REQUIRE(documentList->size() == 2);
    CHECK_EQ((*documentList)[0], std::size_t{0});
    CHECK_EQ((*documentList)[1], std::size_t{1});


    // open was only in the first document so its list should stay the same

    documentList = index.postings("open");


    REQUIRE(documentList != nullptr);
    REQUIRE(documentList->size() == 1);
    CHECK_EQ((*documentList)[0], std::size_t{0});



    documentList = index.postings("settings");


    REQUIRE(documentList != nullptr);

    REQUIRE(documentList->size() == 1);
    CHECK_EQ((*documentList)[0], std::size_t{1});



    CHECK_EQ(index.word_count(), std::size_t{3});




    // this word was never added so there should be no list

    documentList = index.postings("absent");
    CHECK(documentList == nullptr);

}



TEST(index_checks_scores_then_tied_results) {
    SkillIndex scoreIndex;


    scoreIndex.add(0, "read");
    scoreIndex.add(1, "read file");


    scoreIndex.add(2, "read file contents");

    // the document matching all three words should come before the ones matching two and one

    std::vector<std::size_t> rankedDocuments = scoreIndex.search("read file contents", 3);


    REQUIRE(rankedDocuments.size() == 3);


    CHECK_EQ(rankedDocuments[0], std::size_t{2});

    CHECK_EQ(rankedDocuments[1], std::size_t{1});
    CHECK_EQ(rankedDocuments[2], std::size_t{0});




    SkillIndex tieIndex;


    tieIndex.add(0, "file contents");
    
    tieIndex.add(1, "read file");



    // both match two query words so document zero should come first because its id is smaller
    std::vector<std::size_t> tiedDocuments = tieIndex.search("read file contents", 2);


    REQUIRE(tiedDocuments.size() == 2);



    CHECK_EQ(tiedDocuments[0], std::size_t{0});
    CHECK_EQ(tiedDocuments[1], std::size_t{1});



    // repeating read should not give document one extra points or change the order
    tiedDocuments = tieIndex.search("read read read file contents", 2);



    REQUIRE(tiedDocuments.size() == 2);


    CHECK_EQ(tiedDocuments[0], std::size_t{0});

    CHECK_EQ(tiedDocuments[1], std::size_t{1});
    
}



TEST(index_returns_only_matches_and_handles_empty_searches) {
    
    SkillIndex index;

    // start with nothing stored so searching for file should not find anything

    std::vector<std::size_t> selectedDocuments = index.search("file", 10);


    bool emptyIndexReturnedNothing = selectedDocuments.empty();

    CHECK(emptyIndexReturnedNothing);




    // now add two documents containing file and one that should not match

    index.add(0, "read file");
    index.add(1, "write file");
    index.add(2, "calculate totals");


    selectedDocuments = index.search("file", 10);


    // asking for ten should only give us the two matches and their tied scores use id order


    REQUIRE(selectedDocuments.size() == 2);


    CHECK_EQ(selectedDocuments[0], std::size_t{0});
    CHECK_EQ(selectedDocuments[1], std::size_t{1});



    // keep the matching query but ask for zero results

    selectedDocuments = index.search("file", 0);


    bool zeroRequestedReturnedNothing = selectedDocuments.empty();

    CHECK(zeroRequestedReturnedNothing);




    // this word is not in any of the documents so there should be no results

    selectedDocuments = index.search("calculator", 10);



    bool missingWordReturnedNothing = selectedDocuments.empty();
    CHECK(missingWordReturnedNothing);




    // an empty query should also return nothing even though we have documents now
    selectedDocuments = index.search("", 10);


    bool emptyQueryReturnedNothing = selectedDocuments.empty();
    CHECK(emptyQueryReturnedNothing);

}




TEST(index_search_matches_linear_search_and_prints_average_times) {



    std::vector<std::size_t> documentCountsToTest;

    documentCountsToTest.push_back(100);
    documentCountsToTest.push_back(1000);
    documentCountsToTest.push_back(5000);




    std::vector<std::string> searchQueries;

    searchQueries.push_back("file");
    searchQueries.push_back("report totals");
    searchQueries.push_back("read csv");
    searchQueries.push_back("unknownword");
    searchQueries.push_back("file file contents");




    std::size_t searchesPerCollection = 50;


    for (std::size_t collectionIndex = 0;
         collectionIndex < documentCountsToTest.size();
         collectionIndex++) {



        std::size_t numberOfDocuments = documentCountsToTest[collectionIndex];

        std::vector<std::string> documentTexts;



        // make the documents first so both search methods use the same text

        for (std::size_t documentId = 0;
             documentId < numberOfDocuments;
             documentId++) {


            std::string documentText;


            if (documentId % 3 == 0) {

                documentText = "read file contents csv";
            }
            else if (documentId % 3 == 1) {

                documentText = "write file report csv";
            }

            else {

                documentText = "calculate totals report numbers";
            }



            documentText += " skill " + std::to_string(documentId);

            documentTexts.push_back(documentText);


        }

        SkillIndex skillIndex;

        // add all the documents to the index before we start timing anything

        for (std::size_t documentId = 0;

             documentId < documentTexts.size();
             documentId++) {

            skillIndex.add(documentId, documentTexts[documentId]);

        }


        double totalIndexedSearchMilliseconds = 0;

        double totalLinearSearchMilliseconds = 0;



        std::size_t currentQueryIndex = 0;


        for (std::size_t searchCount = 0;
             searchCount < searchesPerCollection;
             searchCount++) {



            std::string currentQuery = searchQueries[currentQueryIndex];


            // time our index searching for this query

            auto indexedSearchStartTime = std::chrono::steady_clock::now();


            std::vector<std::size_t> indexedDocumentIds = skillIndex.search(currentQuery, 10);


            auto indexedSearchEndTime = std::chrono::steady_clock::now();


            // use the same query with the provided linear search

            auto linearSearchStartTime = std::chrono::steady_clock::now();




            std::vector<std::size_t> linearDocumentIds = linear_search(documentTexts, currentQuery, 10);


            auto linearSearchEndTime = std::chrono::steady_clock::now();


            // the returned ids and their order should match for every query

            CHECK_EQ(indexedDocumentIds, linearDocumentIds);

            auto indexedSearchElapsed = indexedSearchEndTime - indexedSearchStartTime;


            std::chrono::duration<double, std::milli> indexedSearchDuration = indexedSearchElapsed;

            totalIndexedSearchMilliseconds += indexedSearchDuration.count();


            auto linearSearchElapsed = linearSearchEndTime - linearSearchStartTime;


            std::chrono::duration<double, std::milli> linearSearchDuration = linearSearchElapsed;


            totalLinearSearchMilliseconds += linearSearchDuration.count();



            // move to the next query and go back to the first when we finish the list

            currentQueryIndex += 1;

            if (currentQueryIndex == searchQueries.size()) {

                currentQueryIndex = 0;
            }
        }

        // turn each total into the average time for one query

        double averageIndexedSearchMilliseconds = totalIndexedSearchMilliseconds / searchesPerCollection;


        double averageLinearSearchMilliseconds = totalLinearSearchMilliseconds / searchesPerCollection;


        std::cout << "documents: " << numberOfDocuments << "\n";

        std::cout << "indexed search average: " << averageIndexedSearchMilliseconds << " milliseconds per query\n";

        std::cout << "linear search average: "<< averageLinearSearchMilliseconds << " milliseconds per query\n";
    }
}


TEST(graph_reports_missing_requirement) {
    DepGraph graph;


    graph.add_node("write summary");
    graph.add_edge("write summary", "read source");

    std::vector<std::string> loadingOrder;

    std::string errorMessage;

    // read source was never added so loading should fail


    CHECK(!graph.order_from("write summary", &loadingOrder, &errorMessage));
    CHECK_EQ(errorMessage, std::string("missing: read source (required by write summary)"));
}






int main(int argc, char** argv) { return mt::run_all(argc, argv); }
