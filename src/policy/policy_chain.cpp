// src/policy/policy_chain.cpp — YOU IMPLEMENT. Spec §5.3.

#include "policy/policy_chain.h"

#include <utility>

bool PolicyChain::add(std::unique_ptr<Policy> child) {
    // TODO
    // Clue: a unique_ptr cannot be copied. Check for nullptr first, then
    // children_.push_back(std::move(child)). Plain push_back(child) gives a
    // long error mentioning "use of deleted function unique_ptr(const unique_ptr&)".
    if (child != nullptr) {

        // move ownership into the vector so the chain keeps this policy
        children_.push_back(std::move(child));
        return true;
    }

    else {

        // there is no policy to add so leave the chain as it is
        return false;
    }
}

std::size_t PolicyChain::size() const noexcept { return children_.size(); }

Decision PolicyChain::evaluate(const CommandRequest& req) {
    // done
    // Clues:
    //  * Handle the empty chain before the loop (Deny, policy "chain").
    //  * Loop with  for (const auto& child : children_)  (the & matters:
    //    unique_ptr can't be copied) and call child->evaluate(req).
    //  * Don't keep a "most restrictive so far" maximum: that returns the
    //    LAST Ask. Instead: return a Deny the moment you see one; remember
    //    only the FIRST Ask; after the loop return that Ask if there was one.
    //  * The enum is nested: write Decision::Kind::Deny, not Deny or
    //    Decision::Deny.
    // without any policies there is nothing approving the command so we deny it

    if (children_.empty()) {
        return Decision::deny("policy chain is empty", name());
    }

    // start with allow and change this if a policy asks or denies

    Decision finalDecision = Decision::allow("all policies allowed the command", name());


    bool foundAsk = false;

    bool foundDeny = false;
    std::size_t policyIndex = 0;



    // stop when we finish the list or a policy denies the command

    while (policyIndex < children_.size() && foundDeny == false) {
        Decision currentDecision = children_[policyIndex]->evaluate(req);


        if (currentDecision.kind == Decision::Kind::Deny) {

            // save the whole decision so its original reason and policy name stay the same
            finalDecision = currentDecision;
            foundDeny = true;

        }
        else if (currentDecision.kind == Decision::Kind::Ask && foundAsk == false) {

            // remember the first ask but keep checking because a later policy might deny
            finalDecision = currentDecision;
            foundAsk = true;

        }



        // later asks and allows leave our saved decision alone
        policyIndex += 1;
    }


    // this is the deny we found, the first ask, or the allow we started with
    return finalDecision;
}
