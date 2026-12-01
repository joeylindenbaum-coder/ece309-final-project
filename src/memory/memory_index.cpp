// src/memory/memory_index.cpp — YOU IMPLEMENT. Spec §4.3.

#include "memory/memory_index.h"
#include <queue>
#include <stack>

MemoryIndex::~MemoryIndex() {
    // done: free every node (post-order: both children before the node).
    clear();
}

bool MemoryIndex::insert(MemoryRecord rec) {
    // done: walk down from root_ (smaller ids left, larger right). Equal id:
    // return false and change nothing. Otherwise attach a new Node where the
    // walk fell off the tree, ++count_, return true.
    // Clue: memory ids arrive as 1, 2, 3, ..., so the tree is one long right
    // spine. A loop handles 5,000 nodes easily; so does recursion.
    // reject an id that is already stored before creating a new node

    if (find(rec.id) != nullptr) {
        return false;
    }
    // we do not want to add duplicates

    Node* newNode = new Node{rec, nullptr, nullptr};



    // an empty tree gets its first node as the root
    if (root_ == nullptr) {
        root_ = newNode;
        count_ += 1;
        return true;
    }




    // start at the root and follow the comparisons to an empty position
    Node* currentNode = root_;


    while (currentNode != nullptr) {


        if (rec.id < currentNode->rec.id) {

            // a smaller id would belong on the left side
            if (currentNode->left == nullptr) {

                currentNode->left = newNode;
                count_ += 1;
                return true;

            }



            currentNode = currentNode->left;
        } 
        else {
            // a larger id belongs on the right since duplicates were rejected
            if (currentNode->right == nullptr) {
                currentNode->right = newNode;
                count_ += 1;
                return true;
            }

            currentNode = currentNode->right;
        }
    }

    // this should not be reached, but free the unused node if it is
    delete newNode;
    return false;
}

const MemoryRecord* MemoryIndex::find(std::uint64_t id) const {
    // TODO
    const Node* currentNode = root_;



        while (currentNode != nullptr) {
            // return the record if this is the id we are looking for

            if (id == currentNode->rec.id) {
                return &currentNode->rec;
                // we found it
            }

            // otherwise move toward the side where the id could be
            if (id < currentNode->rec.id) {
                currentNode = currentNode->left;
            } else {
                currentNode = currentNode->right;
            }
        }

        // reaching an empty position means the id was not found
        return nullptr;
}

bool MemoryIndex::remove(std::uint64_t id) {
    // TODO: leaf, one child, two children (use the in-order successor or
    // predecessor). Spec Appendix C draws all three.
    // Clue: the successor (leftmost node of the right subtree) has no left
    // child but MAY have a right child: that child takes its place.
    // Clue: --count_ exactly once per successful remove. Counting inside
    // the helper AND here double-counts the two-children case.
    // Clue: when the removed node is the root, root_ itself must change.

    Node* parentNode = nullptr;

    Node* currentNode = root_;

    // we can search for the id while keeping track of the node's parent

    while (currentNode != nullptr) {
        if (currentNode->rec.id == id) {
            break;
        }

        parentNode = currentNode;

        if (id < currentNode->rec.id) {
            currentNode = currentNode->left;
        } 
        else {
            currentNode = currentNode->right;
        }
    }

    // reaching an empty position means there is nothing to remove

    if (currentNode == nullptr) {
        return false;
    }


    // with two children we need to find the smallest record in the right subtree
    if (currentNode->left != nullptr && currentNode->right != nullptr) {
        Node* successorNode = currentNode->right;

        while (successorNode->left != nullptr) {
            successorNode = successorNode->left;
        }

        // then we can save the whole record before removing the successor's node
        MemoryRecord successorRecord = successorNode->rec;

        remove(successorRecord.id);
        currentNode->rec = successorRecord;

        // the inner remove already decreased the count
        return true;
    }

    // with one child, use that child as the replacement.
    // with no children, the replacement will be null
    Node* replacementChild = nullptr;

    if (currentNode->left != nullptr) {
        replacementChild = currentNode->left;
    } else {
        replacementChild = currentNode->right;
    }

    // redirect the parent's link, or update the root if it has no parent

    if (parentNode == nullptr) {
        root_ = replacementChild;
    } 
    else if (parentNode->left == currentNode) {
        parentNode->left = replacementChild;
    } 
    else {
        parentNode->right = replacementChild;
    }


    // the node is disconnected, so free it and count one removal
    
    delete currentNode;
    count_ -= 1;

    return true;


}

std::size_t MemoryIndex::size() const noexcept { return count_; }

std::size_t MemoryIndex::height() const {
    // done: empty tree = 0, one node = 1, otherwise 1 + the taller child.
    
    
    // an empty tree has no levels, so its height is zero
    if (root_ == nullptr) {
        return 0;
    }

    // start with the root, which is the only node in the first level

    std::queue<const Node*> nodesToCheck;
    nodesToCheck.push(root_);


    std::size_t treeHeight = 0;


    while (!nodesToCheck.empty()) {
        // the queue holds one level at the moment
        // we save its size because adding children will change the queue's size
        std::size_t nodesInCurrentLevel = nodesToCheck.size();

        for (std::size_t count = 0; count < nodesInCurrentLevel; count++) {

            // now take the next node from this level

            // pop removes its pointer from the queue, not the node from the tree
            const Node* currentNode = nodesToCheck.front();
            nodesToCheck.pop();

            // add any children to the back of the queue
            // they wait behind the remaining nodes from the current level
            if (currentNode->left != nullptr) {
                nodesToCheck.push(currentNode->left);
            }

            if (currentNode->right != nullptr) {
                nodesToCheck.push(currentNode->right);
            }
        }

        // we checked every node in this level, so count it
        // only the next level remains in the queue when this loop repeats
        treeHeight += 1;
    }

    // counting levels gives the number of nodes on the longest path
    return treeHeight;
}

void MemoryIndex::for_each_in_order(const std::function<void(const MemoryRecord&)>& fn) const {
    // done: left subtree, then fn(node->rec), then right subtree.


    std::stack<const Node*> nodesToReturnTo;
    const Node* currentNode = root_;

    // keep going if there is a current node or a saved node to return to
    while (currentNode != nullptr || !nodesToReturnTo.empty()) {

        // go left to reach the smallest remaining id
        // save each node so we can return after finishing its left side
        while (currentNode != nullptr) {
            nodesToReturnTo.push(currentNode);
            currentNode = currentNode->left;
        }

        // we reached an empty left position, so return to the last saved node

        // pop removes its pointer from the stack, not the node from the tree
        currentNode = nodesToReturnTo.top();
        nodesToReturnTo.pop();

        // the left side is finished, so perform the caller's action on this record
        fn(currentNode->rec);

        // move to the right side. the next loop will follow its left pointers
        // before processing any records there

        currentNode = currentNode->right;
    }
}

void MemoryIndex::clear() {
    // done
    // Clue: after freeing the nodes, set root_ = nullptr and count_ = 0, or
    // the destructor frees them a second time.

    std::stack<Node*> nodesToCheck;
    std::stack<Node*> nodesToDelete;

    if (root_ != nullptr) {
        nodesToCheck.push(root_);
    }

    // collect nodes as root, right, then left

    // the second stack just reverses this into left, right, root so that the deletion process works as requested


    while (!nodesToCheck.empty()) {
        Node* currentNode = nodesToCheck.top();
        nodesToCheck.pop();

        nodesToDelete.push(currentNode);

        if (currentNode->left != nullptr) {
            nodesToCheck.push(currentNode->left);
        }

        if (currentNode->right != nullptr) {
            nodesToCheck.push(currentNode->right);
        }
    }

    // delete children before their parents because the clear function requested that
    while (!nodesToDelete.empty()) {
        Node* nodeToDelete = nodesToDelete.top();
        nodesToDelete.pop();

        delete nodeToDelete;
    }

    // an empty tree
    root_ = nullptr;
    count_ = 0;
}
