// src/skills/dep_graph.cpp — YOU IMPLEMENT. Spec §6.2.

#include "skills/dep_graph.h"
#include <algorithm>
#include <queue>

bool DepGraph::add_node(const std::string& name) {
    // done
    auto matchingSkill = requires_.find(name);

    bool skillAlreadyExists = matchingSkill != requires_.end();


    if (skillAlreadyExists == false) {


        // this name is new so give it an empty list of requirements
        requires_[name] = std::vector<std::string>();
        return true;
    }

    else 
    {
        return false;
    }

}




bool DepGraph::add_edge(const std::string& from, const std::string& to) {
    // done
    auto startingSkill = requires_.find(from);

    // first make sure the skill needing the requirement actually exists
    if (startingSkill == requires_.end()) {
        return false;
    }

    bool connectionAlreadyExists = false;

    // check each requirement and remember if this connection is already there
    for (std::size_t index = 0;
         index < startingSkill->second.size();
         index++) {

        if (startingSkill->second[index] == to) {
            connectionAlreadyExists = true;
        }
    }

    // now that we finished looking we can decide whether to add it
    if (connectionAlreadyExists) {
        return false;
    }
    else {
        startingSkill->second.push_back(to);
        required_by_[to].push_back(from);

        return true;
    }
}




bool DepGraph::has_node(const std::string& name) const {
    // done
    return (requires_.count(name)) > 0;

}

std::size_t DepGraph::node_count() const noexcept {
    // done
    return (requires_.size());

}

const std::vector<std::string>& DepGraph::requirements(const std::string& name) const {
    // TODO: return the stored list; for an unknown name return a reference
    // to an empty vector that outlives the call (e.g. a function-local
    // static const).

    static const std::vector<std::string> emptyRequirements;



    std::size_t matchingSkills = requires_.count(name);

    // zero means this skill is missing so return the empty list

    if (matchingSkills == 0) {

        return emptyRequirements;
    }

    else {
        // we know the skill exists so return its saved requirements

        return requires_.at(name);
    }


}

bool DepGraph::order_from(const std::string& root, std::vector<std::string>* out,
                          std::string* error) const {
    // done: DFS with three colors (white / gray = on the current path /
    // black = finished). Spec §6.2 gives the exact error strings, and
    // Appendix D traces the diamond.
    // Clues:
    //  * Keep a vector<string> path of the gray nodes: push_back when a node
    //    turns gray, pop_back when it turns black. When an edge reaches a
    //    gray node x, the cycle is the part of path from x to the end, then
    //    x again. Check yourself with a>b, a>c, c>a: the answer is
    //    "cycle: a -> c -> a" (b is already finished and must not appear).
    //  * Append a node to *out when it turns BLACK (after its requirements),
    //    never when it turns gray.
    //  * Order of checks for each edge: missing node, then gray (cycle),
    //    then white (visit). Black: skip, that is not a cycle.
    //  * Separators are exactly " -> " (space, dash, greater-than, space).



    bool startingSkillExists = has_node(root);

    if (startingSkillExists == true) {
        // clear any old results so this call starts with an empty loading order
        out->clear();

        // zero means not started, one means on our current path, and two means finished
        std::unordered_map<std::string, int> skillStatus;

        // these vectors work together so each skill has a position telling us which requirement to check next
        std::vector<std::string> currentPath;
        std::vector<std::size_t> nextRequirementOnPath;

        // start with the root and save zero because we have not checked any of its requirements yet
        skillStatus.insert({root, 1});
        currentPath.push_back(root);
        nextRequirementOnPath.push_back(0);

        while (currentPath.empty() == false) {
            // the last skill on the path is the one we are working on right now
            std::size_t currentPosition = currentPath.size() - 1;
            std::string currentSkill = currentPath[currentPosition];

            const std::vector<std::string>& skillRequirements =
                requires_.at(currentSkill);

            std::size_t requirementNumber =
                nextRequirementOnPath[currentPosition];

            if (requirementNumber == skillRequirements.size()) {
                // we reached the end of its requirements so they are finished and this skill can go after them
                skillStatus[currentSkill] = 2;
                out->push_back(currentSkill);

                // take both entries off so we return to the skill that was waiting underneath
                currentPath.pop_back();
                nextRequirementOnPath.pop_back();
            }
            else {
                std::string requiredSkill =
                    skillRequirements[requirementNumber];

                // move this forward before going deeper so we do not check the same requirement when we return
                nextRequirementOnPath[currentPosition] += 1;

                bool requirementCheckPassed = true;
                bool requiredSkillExists = has_node(requiredSkill);

                if (requiredSkillExists == false) {
                    // this skill was listed as a requirement but was never added as a node
                    *error = "missing: " + requiredSkill +
                             " (required by " + currentSkill + ")";

                    requirementCheckPassed = false;
                }
                else {
                    // a skill without an entry gets zero when we access it in this local map
                    int requiredSkillStatus = skillStatus[requiredSkill];

                    if (requiredSkillStatus == 0) {
                        // we have not started this skill so put it on the path and check its requirements next
                        skillStatus[requiredSkill] = 1;
                        currentPath.push_back(requiredSkill);
                        nextRequirementOnPath.push_back(0);
                    }
                    else if (requiredSkillStatus == 1) {
                        // this skill is still on our path so following it would bring us back around in a cycle
                        std::size_t cycleStartIndex = 0;

                        while (cycleStartIndex < currentPath.size() &&
                               currentPath[cycleStartIndex] != requiredSkill) {
                            cycleStartIndex += 1;
                        }

                        std::string cycleMessage = "cycle: ";
                        std::size_t pathIndex = cycleStartIndex;

                        // start at the repeated skill so earlier parts of the path are not included in the cycle
                        while (pathIndex < currentPath.size()) {
                            cycleMessage += currentPath[pathIndex];
                            cycleMessage += " -> ";
                            pathIndex += 1;
                        }

                        // repeat the skill at the end to show where the path comes back to itself
                        cycleMessage += requiredSkill;
                        *error = cycleMessage;

                        requirementCheckPassed = false;
                    }

                    // if its status was two we leave it alone because it is already in the loading order
                }

                if (requirementCheckPassed == false) {
                    return false;
                }
            }
        }

        // nothing is left on the path so every reachable skill finished without an error
        return true;
    }
    else {
        *error = "unknown: " + root;
        return false;
    }


}

std::vector<std::string> DepGraph::dependents(const std::string& name) const {
    // done: BFS over the reversed edges.
    // Clues:
    //  * Mark `name` itself as seen before you start, so a cycle can't add
    //    it to the result.
    //  * The order is by (distance, name). Easiest: sort each BFS level
    //    alphabetically before appending it. Sorting the whole result by
    //    name alone loses the nearest-first order.
    //  * std::queue<std::pair<std::string, int>> (node, distance) works, or
    //    process one level (a vector) at a time.


    std::vector<std::string> result;

    std::vector<std::string> visitedSkills;
    std::queue<std::string> skillsToCheck;




    // save the starting name so it cannot end up in the result if there is a cycle

    visitedSkills.push_back(name);

    skillsToCheck.push(name);




    while (skillsToCheck.empty() == false) {

        std::size_t skillsInCurrentLevel = skillsToCheck.size();
        std::vector<std::string> nextLevelSkills;


        // check just the group that was waiting when we started this level

        for (std::size_t count = 0; count < skillsInCurrentLevel; count++) {

            std::string currentSkill = skillsToCheck.front();
            skillsToCheck.pop();


            auto matchingEntry = required_by_.find(currentSkill);

            if (matchingEntry != required_by_.end()) {

                for (const std::string& dependentSkill : matchingEntry->second) {
                    bool alreadyVisited = false;


                    // check the names we already saved before adding this one

                    for (const std::string& visitedSkill : visitedSkills) {

                        if (visitedSkill == dependentSkill) {

                            alreadyVisited = true;

                        }
                    }

                    if (alreadyVisited == false) {

                        // mark it now so another skill cannot add it again while we build this group

                        visitedSkills.push_back(dependentSkill);

                        nextLevelSkills.push_back(dependentSkill);


                    }
                }
            }
        }



        // the whole next group is collected now so put it in alphabetical order

        std::sort(nextLevelSkills.begin(), nextLevelSkills.end());

        // save this group in the result and queue it so we can check its dependents next

        for (std::size_t index = 0; index < nextLevelSkills.size(); index++) {
            result.push_back(nextLevelSkills[index]);
            skillsToCheck.push(nextLevelSkills[index]);

            
        }
    }

    return result;



}
