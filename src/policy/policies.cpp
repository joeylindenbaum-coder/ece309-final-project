// src/policy/policies.cpp — YOU IMPLEMENT. Spec §5.2.

#include "policy/policies.h"

#include <utility>

AllowlistPolicy::AllowlistPolicy(const std::vector<std::string>& programs) {
    // done: copy the names into programs_ (an std::unordered_set).
    // Clue: sets use insert(x), not push_back(x). One-liner: in the member
    // initializer list,  programs_(programs.begin(), programs.end()).
    // go through the names we were given and save each one in the set

    for (const std::string& programName : programs) {
        programs_.insert(programName);
    }
}

Decision AllowlistPolicy::evaluate(const CommandRequest& req) {
    // done
    // Clue: test membership with  programs_.count(x) > 0  or
    // programs_.find(x) != programs_.end().  (contains() is C++20; this
    // project is C++17.)  Build results with Decision::allow(reason, name())
    // and Decision::deny(reason, name()). Any non-empty reason is fine;
    // naming the program ("'rm' is not on the allowlist") helps the user.


    // check whether the requested program is in the set we filled earlier
    if (programs_.count(req.program) > 0) {
        return Decision::allow("program is on the allowlist", name());
    }
    else {
        return Decision::deny("program is not on the allowlist", name());
    }
}

ArgumentPatternPolicy::ArgumentPatternPolicy(std::vector<std::string> patterns)
    : patterns_(std::move(patterns)) {}

Decision ArgumentPatternPolicy::evaluate(const CommandRequest& req) {
    // done: search req.command_line() for each pattern.
    // Clue: std::string::find returns std::string::npos when it finds
    // nothing, NOT 0 or false. "if (line.find(p))" is true for almost
    // everything. Compare with npos.
    // Clue: skip empty patterns: every string "contains" the empty string.

    std::string commandLine = req.command_line();
    bool blockedPatternFound = false;

    for (std::size_t index = 0; index < patterns_.size(); index++) {
        std::string currentPattern = patterns_[index];



        // an empty pattern matches everything so we only check ones with text

        if (currentPattern.empty() == false) {
            std::size_t patternPosition = commandLine.find(currentPattern);

            if (patternPosition != std::string::npos) {
                blockedPatternFound = true;
            }
        }
    }



    // if any pattern matched we deny it, otherwise the command passes this policy
    if (blockedPatternFound == true) {
        return Decision::deny(
            "command contains a blocked pattern", name());
    }

    else {
        return Decision::allow(
            "no blocked patterns were found", name());
    }

}

ConfirmPolicy::ConfirmPolicy(const std::vector<std::string>& programs) {
    // done
    // go through the names we were given and save each one in the set


    for (const std::string& programName : programs) {
        programs_.insert(programName);

    }

}

Decision ConfirmPolicy::evaluate(const CommandRequest& req) {
    // done: Decision::ask(...) for listed programs, Decision::allow(...) otherwise.
    // check whether this program is one of the ones that needs confirmation

    if (programs_.count(req.program) > 0) {
        return Decision::ask("program needs confirmation", name());
    }


    else {
        return Decision::allow("program does not need confirmation", name());
    }
}


RateLimitPolicy::RateLimitPolicy(std::size_t max_commands, double window_seconds, const Clock& clock)
    : max_(max_commands), window_(window_seconds), clock_(clock) {}

Decision RateLimitPolicy::evaluate(const CommandRequest& req) {
    // done: drop timestamps that left the window, then decide.
    // Clues, in order:
    //  1. now = clock_.now_seconds().
    //  2. While the queue is NOT empty and its front timestamp has left the
    //     window, pop it. A timestamp s is still INSIDE when now - s < window_,
    //     so it has left when now - s >= window_ (exactly window_ seconds old
    //     counts as gone). Calling front() on an empty queue is undefined
    //     behavior (UBSan says "misaligned address"): check empty() first.
    //  3. If the queue already holds max_ timestamps: Deny, and do NOT push.
    //  4. Otherwise push(now) and Allow. Only allowed requests are recorded.

    (void)req;



    double currentTime = clock_.now_seconds();
    std::size_t requestsToCheck = times_.size();


    // save how many were there at the start so each timestamp gets checked once

    for (std::size_t count = 0; count < requestsToCheck; count++) {
        double requestTime = times_.front();
        times_.pop();



        double requestAge = currentTime - requestTime;


        // put it back if it still counts, otherwise leave it out because it expired

        if (requestAge < window_) {
            times_.push(requestTime);
        }
    }


    // the queue now only holds requests that are still inside the time window

    if (times_.size() >= max_) {
        return Decision::deny("rate limit reached", name());
    }

    else {
        // save this time because we are allowing the new request
        times_.push(currentTime);
        return Decision::allow("request is within the rate limit", name());
    }
    
}

std::size_t RateLimitPolicy::tracked() const noexcept { return times_.size(); }
