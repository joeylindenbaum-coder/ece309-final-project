# Final Project Design Log
**Author:** <Joe Lindenbaum> · **P2 code used:** <instructor reference> · **P3 code used:** <instructor reference>
**Tools used:** <OpenAI Codex>

see ai-use-log.md

## 1. LRU cache: why get and put are O(1)

I used the map to find an entry and the linked list in order to keep track of which entry was used the most recently. The head is the most recent one, while the tail is the least recent one.

When get finds a middle node, I proceed by saving its previous and next nodes. Then I make previousNode->next point to nextNode and make nextNode->prev point to previousNode. This will take the node out of its old position. After that, I set its prev to null and its next to the old head. So, the old head’s prev points back to it, and head_ becomes this node.

When put adds a new key to a full cache, I save the tail’s key and then call erase. When there are multiple nodes, the previous node’s next becomes null, and then tail_ becomes that previous node. When there is only one node, head_ and tail_ both become null. Then the map entry is removed and the node is deleted.

I then create the new node with its null links. If the list has a head, the new node’s next will point to it, the old head’s prev will point back, and head_ will become the new node. Otherwise, head_ and tail_ both become the new node. Finally, I just store the new node’s pointer in the map using its key.

These steps do not depend on the list’s length. The number of pointer changes stays the same. Since hash-map operations take expected O(1), get and put also take expected O(1).



## 2. Heap and top_k

I keep at most k items in the heap instead of sorting the entire input. The root is the worst item that is currently being kept according to the comparator's result. Once the heap has k items, I will then only replace the root if the next item is better.

Adding or removing an item takes O(log k), since the heap will never hold more than k items. So, going through n input items should take O(n log k), when k is greater than one. Popping the final results should take O(k log k), and reversing all of them takes O(k). A full sort would take O(n log n).

With 100,000 random integers and k = 10, top_k took 3.183 milliseconds, while sorting took 26.036 milliseconds.

## 3. BST height

After I inserted the IDs 1 through 1,000 in order, the tree had a height of 1,000. But when I shuffled those same IDs before inserting them, the height was 28 instead.

When we have increasing IDs, each new ID is larger than the ones already stored. This means that each insertion keeps going right, so the tree becomes a longer chain. A find operation may then check all n of the nodes, making its worst-case runtime O(n).

Shuffling made the tree shorter in this test, but it still does not guarantee balance. An AVL tree could fix this by tracking the subtree heights and then using rotations to keep the tree balanced.

## 4. Three colors in DFS

I used three colors to tell whether a skill has not been visited, whether it is on the current path, or whether it is finished. White means that it’s not visited, gray means that it’s on the current path, and black means that it’s finished. An edge to a gray node means that there is a cycle. An edge to a black node is fine because that skill’s requirements would have already been checked.

A to B
A to C
B to D
C to D

For example, in this case, A requires B and C, and both B and C require D. DFS can finish D through B and then it can reach D again through C. This is not a cycle because D is already finished. If I only tracked visited or not visited and treated every repeated visit as a cycle, in this case I would incorrectly reject this graph.

I add each skill to the result after I finish its requirements, so the requirements should appear before the skill that needs them.

## 5. Inverted index vs. linear scan

| documents | index (ms/query) | linear (ms/query) |
|---|---:|---:|
| 100 | 0.0883 | 0.9338 |
| 1,000 | 0.5665 | 8.3069 |
| 5,000 | 2.7791 | 41.8861 |

I built the index before I timed the searches and I checked that both methods returned the same results. These numbers shown above are the average time for one query.

Linear search reads every document and tokenizes it again for each query. My index already has the posting lists, so it also checks the lists for the query words, counts matches, and ranks the matching documents by using top_k.

Both methods did take longer as the number of documents increased. Also, common query words matched more documents, so their posting lists also grew. The index was still faster because it avoided reading and tokenizing every document again for each search.

## 6. Threat model

The default policy chain blocks certain command patterns and programs that aren't on the allowlist. It also asks for confirmation for programs like python3 and limits how many requests that can pass through the rate limiter. However, python3 could still run harmful instructions without using any of the blocked text, so being on the allowlist does not mean a command is safe. The user still needs to decide whether a command should be allowed when asked, and the harness only simulates commands instead of actually running them, so it does not provide an execution sandbox.

## 7. What I would design differently

I would probably use a helper function for moving a node to the head of the LRU cache. Right now, I repeat those pointer changes in both get and put. Writing them out in each function helped me understand what was happening while reading the functions. But if I needed to change that logic later, I would have to change it in both places. A helper would let me keep those steps in one place.