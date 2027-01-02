#pragma once
#include <deque>
#include <mutex>
#include <condition_variable>
#include <chrono>
#include "engine/Bus/Message.hpp"
#include "engine/Util/SharedPtr.hpp"

namespace kc::engine {

class Mailbox {
public:
    void push(Message msg) {
        {
            std::lock_guard<std::mutex> lock(mtx);
            // Checked under the lock so a concurrent retract() cannot slip
            // between the check and the enqueue.
            if (msg.token && msg.token->cancelled())
                return;
            queue.push_back(std::move(msg));
        }
        cv.notify_one();
    }

    bool try_pop(Message& out) {
        std::lock_guard<std::mutex> lock(mtx);
        return popLive(out);
    }

    template<typename Rep, typename Period>
    bool pop_for(Message& out, const std::chrono::duration<Rep, Period>& timeout) {
        std::unique_lock<std::mutex> lock(mtx);
        if (!cv.wait_for(lock, timeout, [&]() { return !queue.empty() || stopped; }))
            return false;
        return popLive(out);
    }

    // Marks the token cancelled and removes any queued message carrying it.
    // A message already handed to try_pop()/pop_for() is in flight and cannot
    // be recalled.
    void retract(const SharedPtr<MessageToken>& token) {
        if (!token) return;
        token->cancel();

        // Move matching messages out and let them die after the lock is
        // released: a payload destructor must not re-enter this mailbox.
        std::deque<Message> discarded;
        {
            std::lock_guard<std::mutex> lock(mtx);
            for (auto it = queue.begin(); it != queue.end();) {
                if (it->token == token) {
                    discarded.push_back(std::move(*it));
                    it = queue.erase(it);
                } else {
                    ++it;
                }
            }
        }
    }

    void stop() {
        {
            std::lock_guard<std::mutex> lock(mtx);
            stopped = true;
        }
        cv.notify_all();
    }

private:
    bool popLive(Message& out) {
        while (!queue.empty()) {
            Message next = std::move(queue.front());
            queue.pop_front();
            if (next.token && next.token->cancelled())
                continue;
            out = std::move(next);
            return true;
        }
        return false;
    }

    std::deque<Message> queue;
    std::mutex mtx;
    std::condition_variable cv;
    bool stopped = false;
};

}
