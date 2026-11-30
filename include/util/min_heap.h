// include/util/min_heap.h
//
// YOU IMPLEMENT (this whole file; it is a template, so the code lives in the
// header). Spec §4.1.
//
// A binary MIN-heap stored in an array (a std::vector), plus top_k(), which
// uses a size-k min-heap to pick the k largest items in O(n log k).
//
// Rules for this file:
//   * Write sift-up and sift-down yourself.
//   * Do NOT use std::priority_queue, std::make_heap / push_heap / pop_heap /
//     sort_heap, std::sort / stable_sort / partial_sort / nth_element, or
//     std::set / multiset / map / multimap (full list: spec §7.3).
//   * std::vector is fine as the storage array; std::swap, std::reverse and
//     std::pair are fine too.
//
// `Less` is a "less-than" function object, exactly like the one std::sort
// takes: less(a, b) is true when a should come before b. The heap keeps the
// SMALLEST element (by less) at the top.

#pragma once
#include <algorithm>
#include <cstddef>
#include <functional>
#include <stdexcept>
#include <utility>
#include <vector>

template <typename T, typename Less = std::less<T>>
class MinHeap {
public:
    explicit MinHeap(Less less = Less()) : less_(std::move(less)) {}

    // Adds value. O(log n).
    void push(T value) {
        // done: append to data_, then sift the new element up.
        // Clue: compare with less_(a, b), never a < b. Some element types
        // (e.g. the provided memory_store.cpp's Scored struct) have no
        // operator<, and a min-heap of std::greater must still work.

        // adding new val to end
            data_.push_back(std::move(value));



            // start push by looking at element just added
            std::size_t currentIndex = data_.size() - 1;
            while (currentIndex > 0) {
                // find its parent

                std::size_t parentIndex = (currentIndex - 1) / 2;




                // verify it belongs before its parent
                bool childComesFirst = less_(data_[currentIndex], data_[parentIndex]);
                if (childComesFirst) {
                    // we need to move child above its parent if it comes first
                    std::swap(data_[currentIndex], data_[parentIndex]);
                    currentIndex = parentIndex;
                } 



                else {
                    // now the order should be correct so we can stop
                    break;
                }
            }
    }
    // I added the new value, then I compared it to its parent. if it belonged before the parent, I swap them. after that I continue upward. otherwise the loop breaks and i stop


    // The smallest element. Throws std::out_of_range if empty. O(1).
    const T& top() const {
        // we make sure there is an element to return. if there is, return the root

        // make sure there is an element to return
        if (data_.empty()) {
            throw std::out_of_range("MinHeap::top called on when the heap was empty");
        }

        // the root is at index zero
        return data_[0];

    }






    // Removes and returns the smallest element. Throws std::out_of_range if
    // empty. O(log n).
    T pop() {
        // done: save the root, move the last element to the root, shrink,
        // sift down, return the saved root.
        // Clue: check empty() first. With one element, there is no "last
        // element" to move: just take it and pop_back().
        // Clue: T result = std::move(data_[0]); then move the last element
        // into slot 0 (moving avoids copying big strings).
        if (data_.empty()) {
            throw std::out_of_range("MinHeap::pop called on an empty heap");
        }


        // save the root before replacing or removing
        T removedValue = std::move(data_[0]);



        if (data_.size() == 1) {
            data_.pop_back();
            return removedValue;
        }

        std::size_t lastIndex = data_.size() - 1;
        data_[0] = std::move(data_[lastIndex]);
        data_.pop_back();
        std::size_t currentIndex = 0;

        // move the replacement down while it has children to check
        while (2 * currentIndex + 1 < data_.size()) {
            std::size_t leftChildIndex = 2 * currentIndex + 1;
            std::size_t rightChildIndex = leftChildIndex + 1;


            // look at the current element, we need to check which child comes before it
            std::size_t firstIndex = currentIndex;

            if (less_(data_[leftChildIndex], data_[firstIndex])) {
                firstIndex = leftChildIndex;
            }



            // compare the right child with whichever element comes first so far
            if (rightChildIndex < data_.size()) {
                if (less_(data_[rightChildIndex], data_[firstIndex])) {
                    firstIndex = rightChildIndex;
                }
            }


            if (firstIndex == currentIndex) {
                // neither child comes before the current element
                // we can end the loop here
                break;
            }


            std::swap(data_[currentIndex], data_[firstIndex]);
            currentIndex = firstIndex;
        }

        return removedValue;
    }





    std::size_t size() const noexcept { return data_.size(); }
    bool        empty() const noexcept { return data_.empty(); }
    void        clear() noexcept { data_.clear(); }

private:
    // ===== YOUR HELPERS AND MEMBERS =====
    // Children of index i are 2i+1 and 2i+2; its parent is (i-1)/2.
    // Suggested: void sift_up(std::size_t i);  void sift_down(std::size_t i);
    // Clue: use std::size_t (not int) for indices, or -Wsign-compare warns
    // every time you compare with data_.size(). Careful: (i-1)/2 with i == 0
    // underflows, so sift_up must stop at i == 0.
    // Clue: in sift_down, the right child may not exist: check
    // 2*i+2 < data_.size() before reading it. Swap with the SMALLER child.

    std::vector<T> data_;
    Less           less_;
};

// Returns the k LARGEST items of `items` (by `less`), largest first.
//   * k == 0 or items empty -> empty result
//   * k >= items.size()     -> every item, largest first
// Must keep a MinHeap of at most k items (the k largest seen so far, with
// the smallest of them on top), so it runs in O(n log k) time and O(k) extra
// space. Items that compare equal may come out in any order.

template <typename T, typename Less = std::less<T>>
std::vector<T> top_k(const std::vector<T>& items, std::size_t k, Less less = Less()) {
    // done: keep a MinHeap<T, Less> of at most k items. For each item: if
    // the heap has fewer than k items, push it; otherwise, if the heap's top
    // is less than the item, pop the top and push the item. At the end, pop
    // everything (smallest first) and return it reversed.
    //
    // Clues:
    //  * k == 0: return {} BEFORE the loop (top() on an empty heap throws).
    //  * Build the heap WITH the comparator:  MinHeap<T, Less> heap(less);
    //    Writing  MinHeap<T, Less> heap;  fails for lambdas ("use of deleted
    //    function ... lambda") because a lambda can't be default-constructed.
    //  * "top is less than the item" means  less(heap.top(), item),  not
    //    heap.top() < item.  Read less(a, b) as "a is WORSE than b": the heap
    //    keeps the k best items with the worst of them on top.
    //  * std::reverse (from <algorithm>) flips a vector.

    if (k == 0) {
        return {};
    }

    MinHeap<T, Less> heap(less);



    for (const T& item : items) {

        // keep at most k items
        // replace root only when a better item arrives
        if (heap.size() < k) {
            heap.push(item);
        } 

        else {
            if (less(heap.top(), item)) {
                heap.pop();
                heap.push(item);
            }


        }
    }


    // popping gives smallest first, so we reverse

    std::vector<T> result;

    while (!heap.empty()) {
        result.push_back(heap.pop());
    }

    std::reverse(result.begin(), result.end());
    return result;
}

