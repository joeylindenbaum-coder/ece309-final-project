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


    bool rootExists = has_node(root);

    if (rootExists == false) {
        std::string missingRootMessage = "unknown: ";

        missingRootMessage += root;

        *error = missingRootMessage;

        return false;
    }



    std::vector<std::string> activeSkills;

    std::unordered_map<std::string, int> visitStatus;



    // these are just the results from this search so remove any old ones

    out->clear();

    bool searchFinished = check_requirements(root, visitStatus, activeSkills, out, error);

    return searchFinished;

}


    bool DepGraph::check_requirements(const std::string& skillName, std::unordered_map<std::string, int>& visitStatus, std::vector<std::string>& activeSkills,std::vector<std::string>* loadingOrder, std::string* errorMessage) const {

    // one means gray. this skill is being checked, so keep it on the path until all requirements  finished
    visitStatus[skillName] = 1;

    activeSkills.push_back(skillName);

    const std::vector<std::string>& requiredSkills = requires_.at(skillName);

    for (std::size_t requirementIndex = 0; requirementIndex < requiredSkills.size(); requirementIndex++) {

        std::string requirementName = requiredSkills[requirementIndex];

        bool requirementExists = has_node(requirementName);

        // check existence first because an edge can point to a skill that was never added to the graph

        if (requirementExists == false) {

            std::string missingRequirementMessage = "missing: ";
            missingRequirementMessage += requirementName;
            missingRequirementMessage += " (required by ";
            missingRequirementMessage += skillName;
            missingRequirementMessage += ")";


            *errorMessage = missingRequirementMessage;

            return false;
        }

        // an entry starts at zero when it is first accessed in this map zero means white, one means gray, and two means black

        int requirementStatus = visitStatus[requirementName];

        if (requirementStatus == 1) {

            std::string cycleMessage = "cycle: ";

            bool reachedCycleStart = false;

            // the path may start before the cycle does. only start adding names when we reach the skill that was repeated

            for (const std::string& pathSkill : activeSkills) {

                if (pathSkill == requirementName) {

                    reachedCycleStart = true;
                }


                if (reachedCycleStart == true) {

                    cycleMessage += pathSkill;
                    cycleMessage += " -> ";

                }
            }

            // repeat the starting skill at the end to close the cycle

            cycleMessage += requirementName;
            *errorMessage = cycleMessage;

            return false;
        }


        else if (requirementStatus == 0) {
            // this requirement has not been checked yet. the recursive call finishes its requirements before we continue with this skill

            bool requirementFinished = check_requirements(requirementName, visitStatus, activeSkills, loadingOrder, errorMessage);

            if (requirementFinished == false) {

                return false;

            }
        }

        else {

            // this requirement is black, so an earlier call already added it to the loading order and we do not need to add it again
            continue;
        }
    }

    // nothing failed and all requirements are finished. this skill is finished too, so take it off the active path and put it in the result

    visitStatus[skillName] = 2;

    activeSkills.pop_back();
    loadingOrder->push_back(skillName);

    return true;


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
