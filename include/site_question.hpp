#pragma once

#include "account.hpp"
#include "autochart/account_site.hpp"
#include "job_runner.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace autochart {

// One kind of question to the site about the account. A newer question replaces the one that is asked, and the
// last answer stays until the next one is there. Main thread only.
template <typename Answer>
class SiteQuestion {
public:
    using Ask = std::function<Answer(const std::string& token, const CancellationToken&)>;

    void ask(const std::string& token, Ask question) {
        number++;
        wanted = Question{.token = token, .ask = std::move(question), .number = number};
        failed.clear();
        runner.cancel();
        start();
    }
    // Drops the question and the answer.
    void forget() {
        wanted.reset();
        answered.reset();
        failed.clear();
        runner.cancel();
    }
    // Asked and not answered yet.
    bool isOpen() const {
        return wanted.has_value();
    }
    const std::optional<Answer>& answer() const {
        return answered;
    }
    // Empty unless the last question failed.
    const std::string& failure() const {
        return failed;
    }
    void resume() {
        isPaused = false;
        start();
    }
    void pause() {
        isPaused = true;
        runner.cancel();
    }

    // Called when an answer or a failure is there.
    std::function<void()> onAnswered;

private:
    struct Question {
        std::string token;
        Ask ask;
        int number = 0;
    };

    struct Result {
        std::optional<Answer> answer;
        bool isUnlinked = false;
    };

    static void askInto(Result& result, const Question& question, const CancellationToken& cancellation) {
        try {
            result.answer = question.ask(question.token, cancellation);
        } catch (const AccountUnlinked&) {
            result.isUnlinked = true;
            throw;
        }
    }

    // A question that still runs calls this again when it ends.
    void start() {
        if (isPaused || !wanted) {
            return;
        }
        const auto result = std::make_shared<Result>();
        runner.start(
            [question = *wanted, result](const CancellationToken& cancellation, const ProgressCallback&) {
                askInto(*result, question, cancellation);
                return std::string();
            },
            [this, question = *wanted, result](JobOutcome outcome, const std::string& text) { finish(question, *result, outcome, text); });
    }

    void finish(const Question& question, Result& result, JobOutcome outcome, const std::string& text) {
        const bool isWanted = wanted && wanted->number == question.number;
        if (!isWanted || outcome == JobOutcome::Cancelled) {
            start();
            return;
        }
        wanted.reset();
        if (result.isUnlinked) {
            Account::instance().endLink(question.token);
        }
        if (outcome == JobOutcome::Failed) {
            failed = text;
        }
        if (result.answer) {
            answered = std::move(result.answer);
        }
        if (onAnswered) {
            onAnswered();
        }
    }

    JobRunner runner;
    std::optional<Question> wanted;
    int number = 0;
    std::optional<Answer> answered;
    std::string failed;
    bool isPaused = false;
};

}
