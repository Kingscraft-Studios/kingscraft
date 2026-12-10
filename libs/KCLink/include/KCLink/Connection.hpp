#pragma once

#include <KCLink/Export.hpp>
#include <KCLink/Message.hpp>
#include <KCLink/RequestHandle.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <sys/types.h>
#include <utility>

namespace kc::link {

    namespace detail {
        struct ConnectionCore;
        struct RequestRegistry;
    }

    // A movable logical message stream. The caller owns the connection;
    // EventLoop drives incoming messages. Large messages are handled
    // transparently, so senders and receivers work in whole Message units.
    //
    // Sending is thread-safe: sendMessage(), sendResponse(), sendRequest(),
    // and the streaming send API may be called from any thread. Incoming
    // callbacks always run on the EventLoop thread that watches this
    // connection. Bytes queued before the loop runs are buffered and delivered
    // once run() starts.
    class Connection {
    public:
        KCLINK_API Connection() noexcept;
        KCLINK_API ~Connection();

        Connection(const Connection&) = delete;
        Connection& operator=(const Connection&) = delete;
        KCLINK_API Connection(Connection&& other) noexcept;
        KCLINK_API Connection& operator=(Connection&& other) noexcept;

        KCLINK_API bool isOpen() const noexcept;
        KCLINK_API pid_t peerProcessId() const;

        KCLINK_API void sendMessage(const Message& message);

        // Sends a Response bearing the given request id. KCLink routes it to
        // the pending request on the peer that sent the matching Request.
        KCLINK_API void sendResponse(RequestId id, const Message& message);

        // Sends a Request and registers a crash-proof response callback. The
        // callback only runs while `owner` is alive; otherwise the response is
        // dropped. Destroying the returned handle cancels the request.
        template <class Owner, class Callback>
        RequestHandle sendRequest(const Message& request,
                                  const std::weak_ptr<Owner>& owner,
                                  Callback&& callback) {
            std::weak_ptr<Owner> weak = owner;
            return sendRequestImpl(request,
                [weak, callback = std::forward<Callback>(callback)](const Message& response) {
                    if (auto locked = weak.lock())
                        std::invoke(callback, *locked, response);
                });
        }

        template <class Owner, class Callback>
        RequestHandle sendRequest(const Message& request,
                                  const std::shared_ptr<Owner>& owner,
                                  Callback&& callback) {
            return sendRequest(request, std::weak_ptr<Owner>(owner),
                               std::forward<Callback>(callback));
        }

        // Same lifetime-bound forms with an error callback. The error callback
        // is gated on the owner/lifetime exactly like the success callback.
        template <class Owner, class Callback>
        RequestHandle sendRequest(const Message& request,
                                  const std::weak_ptr<Owner>& owner,
                                  Callback&& callback,
                                  ErrorCallback onError) {
            std::weak_ptr<Owner> weak = owner;
            return sendRequestImpl(request,
                [weak, callback = std::forward<Callback>(callback)](const Message& response) {
                    if (auto locked = weak.lock())
                        std::invoke(callback, *locked, response);
                },
                [weak, onError = std::move(onError)](RequestStatus status,
                                                     const std::string& reason) {
                    if (auto locked = weak.lock())
                        std::invoke(onError, status, reason);
                });
        }

        template <class Owner, class Callback>
        RequestHandle sendRequest(const Message& request,
                                  const std::shared_ptr<Owner>& owner,
                                  Callback&& callback,
                                  ErrorCallback onError) {
            return sendRequest(request, std::weak_ptr<Owner>(owner),
                               std::forward<Callback>(callback), std::move(onError));
        }

        // Lifetime-token form for objects that cannot be held by shared_ptr.
        template <class Callback>
        RequestHandle sendRequestWithLifetime(const Message& request,
                                              const std::weak_ptr<void>& lifetime,
                                              Callback&& callback) {
            std::weak_ptr<void> weak = lifetime;
            return sendRequestImpl(request,
                [weak, callback = std::forward<Callback>(callback)](const Message& response) {
                    if (weak.lock()) std::invoke(callback, response);
                });
        }

        template <class Callback>
        RequestHandle sendRequestWithLifetime(const Message& request,
                                              const std::weak_ptr<void>& lifetime,
                                              Callback&& callback,
                                              ErrorCallback onError) {
            std::weak_ptr<void> weak = lifetime;
            return sendRequestImpl(request,
                [weak, callback = std::forward<Callback>(callback)](const Message& response) {
                    if (weak.lock()) std::invoke(callback, response);
                },
                [weak, onError = std::move(onError)](RequestStatus status,
                                                     const std::string& reason) {
                    if (weak.lock()) std::invoke(onError, status, reason);
                });
        }

        // Plain callback form. Prefer one of the lifetime-bound overloads when
        // the callback captures an object that may be destroyed first.
        KCLINK_API RequestHandle sendRequest(const Message& request, ResponseCallback callback);

        // Plain callback form with an error callback.
        KCLINK_API RequestHandle sendRequest(const Message& request, ResponseCallback callback,
                                             ErrorCallback onError);

        // Streaming form for payloads that should not be held in memory all
        // at once. Only one logical message may be in flight at a time.
        KCLINK_API void beginMessage(std::uint64_t totalPayloadSize);
        KCLINK_API void appendChunk(std::span<const std::uint8_t> chunk);
        KCLINK_API void endMessage();
        KCLINK_API bool isSendingMessage() const noexcept;

        KCLINK_API void setMaxMessageSize(std::uint64_t size) noexcept;
        KCLINK_API std::uint64_t maxMessageSize() const noexcept;

        // Graceful close sends an explicit control message first.
        KCLINK_API void disconnect();

        // Immediate non-graceful close.
        KCLINK_API void abort() noexcept;

    private:
        explicit Connection(std::unique_ptr<detail::ConnectionCore> core) noexcept;

        detail::ConnectionCore& core() noexcept;
        const detail::ConnectionCore& core() const noexcept;

        KCLINK_API RequestHandle sendRequestImpl(const Message& request,
                                                 ResponseCallback callback,
                                                 ErrorCallback onError = {});

        std::unique_ptr<detail::ConnectionCore> core_;

        friend class Client;
        friend class EventLoop;
        friend class RequestHandle;
    };

}
