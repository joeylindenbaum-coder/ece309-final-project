// src/skills/skill_index.cpp — YOU IMPLEMENT. Spec §6.3.

#include "skills/skill_index.h"
#include "util/min_heap.h"
#include "util/text.h"

void SkillIndex::add(std::size_t doc_id, std::string_view text) {
    // done
    // Clue: use unique_tokens(text), not tokenize(text): a word that appears
    // twice in one document must post its doc_id only once.

    std::vector<std::string> words = unique_tokens(text);

    for (std::size_t index = 0; index < words.size(); index++) {

        std::string currentWord = words[index];


        if (postings_.count(currentWord) == 0) {

            // this word is new so start its list with this document


            std::vector<std::size_t> documentIds;
            documentIds.push_back(doc_id);


            postings_.insert({currentWord, documentIds});
        }

        else {
            // this word already has a list so add the document to that list
            postings_.at(currentWord).push_back(doc_id);
        }
    }




}



const std::vector<std::size_t>* SkillIndex::postings(std::string_view word) const {
    // done
    // Clue: the map's keys are std::string, so find(word) with a
    // string_view does not compile in C++17: use find(std::string(word)).
    // Return the address of the vector inside the map (&it->second).


    std::string wordToFind = std::string(word);
    const std::vector<std::size_t>* documentList = nullptr;

    // start with no list and only change that if we find the word
    if (postings_.count(wordToFind) > 0) {
        documentList = &postings_.at(wordToFind);
    }

    return documentList;

}

std::size_t SkillIndex::word_count() const noexcept {
    // done
    return (postings_.size());
}

std::vector<std::size_t> SkillIndex::search(std::string_view query, std::size_t k) const {
    // done: score documents using only the posting lists of the query's
    // words, then rank with top_k().
    // Clues:
    //  * Count with  std::unordered_map<std::size_t, std::size_t> score;
    //    walking the posting list of each word of unique_tokens(query)
    //    (a repeated query word counts once).
    //  * Put (score, doc_id) pairs in a vector and call top_k with a
    //    comparator meaning "a is WORSE than b": lower score is worse; with
    //    equal scores the LARGER doc_id is worse.
    //  * Don't copy the lambda in skill_index_linear.cpp: that one is a
    //    std::sort order ("a comes first"), the opposite direction.


    std::vector<std::size_t> selectedDocumentIds;

    if (k == 0) {
        return selectedDocumentIds;
    }

    std::vector<std::string> queryWords = unique_tokens(query);

    std::vector<std::size_t> matchingDocumentIds;
    std::unordered_map<std::size_t, std::size_t> documentScores;

    // check each query word's list to find the documents that contain it

    for (std::size_t wordIndex = 0;
         
         wordIndex < queryWords.size();

         wordIndex++) {

        std::string currentWord = queryWords[wordIndex];

        const std::vector<std::size_t>* matchingList = postings(currentWord);

        if (matchingList != nullptr) {
            const std::vector<std::size_t>& documentsWithWord =
                *matchingList;

            for (std::size_t index = 0;
                 index < documentsWithWord.size();
                 index++) {

                std::size_t documentId = documentsWithWord[index];

                if (documentScores.count(documentId) == 0) {

                    // this document has its first match so start its score and save its id
                    documentScores.insert({documentId, 1});
                    matchingDocumentIds.push_back(documentId);

                }
                else {


                    // another query word matched this document so add another point

                    documentScores.at(documentId) += 1;
                }
            }
        }
    }

    std::vector<std::pair<std::size_t, std::size_t>> documentsToRank;


    // put each finished score together with the document it belongs to

    for (std::size_t index = 0;
         index < matchingDocumentIds.size();
         index++) {


        std::size_t documentId = matchingDocumentIds[index];

        std::size_t matchingWordCount = documentScores.at(documentId);


        std::pair<std::size_t, std::size_t> documentInformation;

        documentInformation.first = matchingWordCount;
        documentInformation.second = documentId;

        documentsToRank.push_back(documentInformation);
    }

    // first holds the score and second holds the document id in each pair

    auto documentHasLowerPriority =
        [](const std::pair<std::size_t, std::size_t>& firstDocument,
           const std::pair<std::size_t, std::size_t>& secondDocument) {

            if (firstDocument.first < secondDocument.first) {
                return true;
            }


            else if (firstDocument.first > secondDocument.first) {
                return false;
            }


            else {
                // with equal scores the larger id has lower priority
                return firstDocument.second > secondDocument.second;
            }
        };



    std::vector<std::pair<std::size_t, std::size_t>> bestDocuments =
        top_k(documentsToRank, k, documentHasLowerPriority);

    // the ranking is finished so just copy the document ids into the answer
    
    for (std::size_t index = 0; index < bestDocuments.size(); index++) {
        selectedDocumentIds.push_back(bestDocuments[index].second);
    }

    return selectedDocumentIds;

}
