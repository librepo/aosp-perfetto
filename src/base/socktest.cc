#include <stdio.h>
#include "perfetto/ext/base/unix_socket.h"

#include <Windows.h>
#include "perfetto/ext/base/unix_task_runner.h"

#include <WS2tcpip.h>
#include <WinSock2.h>
#include <thread>

using perfetto::base::UnixSocketRaw;

static std::string GetErr() {
  // Get the error message, if any.
  DWORD errorMessageID = ::GetLastError();
  if (errorMessageID == 0)
    return std::string();  // No error message has been recorded

  LPSTR messageBuffer = nullptr;
  size_t size = FormatMessageA(
      FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
          FORMAT_MESSAGE_IGNORE_INSERTS,
      nullptr, errorMessageID, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
      (LPSTR)&messageBuffer, 0, nullptr);

  std::string message(messageBuffer, size);

  // Free the buffer.
  LocalFree(messageBuffer);

  return message;
}

namespace perfetto {
namespace {

const char kSockPath[] = "c:\\tmp\\perfetto_test.sock";

struct SockTest : public base::UnixSocket::EventListener {
  base::TaskRunner* tr_;
  std::unique_ptr<base::UnixSocket> sock_;
  std::unique_ptr<base::UnixSocket> client_;

  void mainz(int argc) {
    if (argc > 1) {
      sock_ = base::UnixSocket::Connect(kSockPath, this, tr_,
                                        base::SockFamily::kUnix,
                                        base::SockType::kStream);
    } else {
      remove(kSockPath);
      sock_ = base::UnixSocket::Listen(kSockPath, this, tr_,
                                       base::SockFamily::kUnix,
                                       base::SockType::kStream);
      PERFETTO_LOG("Listening %d", sock_ ? sock_->is_listening() : -1);
    }
  }

  void OnNewIncomingConnection(
      base::UnixSocket* s,
      std::unique_ptr<base::UnixSocket> new_connection) override {
    PERFETTO_LOG("OnNewIncomingConnection %p %s", reinterpret_cast<void*>(s),
                 GetErr().c_str());
    client_ = std::move(new_connection);
  }

  void OnConnect(base::UnixSocket*, bool connected) override {
    PERFETTO_LOG("OnConnect %d", connected);
    sock_->Send("PING");
  }

  void OnDisconnect(base::UnixSocket*) override {
    PERFETTO_LOG("OnDisconnect");
  }

  void OnDataAvailable(base::UnixSocket* s) override {
    PERFETTO_LOG("OnDataAvailable %p", reinterpret_cast<void*>(s));
    char buf[64]{};
    auto rsize = s->Receive(buf, sizeof(buf) - 1, nullptr, 0);
    PERFETTO_LOG("RX %zu: |%s|", rsize, buf);
    if (strncmp(buf, "PING", 4) == 0) {
      s->Send("PONG");
    } else if (strncmp(buf, "PONG", 4) == 0) {
      s->Send("PING");
    }

  }
};

}  // namespace
}  // namespace perfetto

int main(int argc, char**) {
  perfetto::base::UnixTaskRunner tr;
  perfetto::SockTest st;
  st.tr_ = &tr;

  tr.PostTask([&] { st.mainz(argc); });
  tr.Run();

  // UnixSocketRaw s =
  // UnixSocketRaw::CreateMayFail(perfetto::base::SockFamily::kInet,
  // perfetto::base::SockType::kStream); PERFETTO_LOG("%llx", s.fd());
  // PERFETTO_CHECK(s.Bind("0.0.0.0:1234"));
  // PERFETTO_CHECK(s.Listen());

  //     struct sockaddr_in cli_addr {};
  //     int size = sizeof(cli_addr);

  // s.SetBlocking(false);

  // auto hnd = WSACreateEvent();
  // PERFETTO_CHECK(WSAEventSelect(s.fd(), hnd, FD_ACCEPT | FD_CONNECT | FD_READ
  // | FD_CLOSE ) == 0);

  // while (true) {
  //   PERFETTO_LOG("wait...");
  //   auto res = WaitForSingleObject(hnd, 30000);
  //   PERFETTO_LOG("Wait: %lx %ld %s", res, GetLastError(), GetErr().c_str());

  //   ResetEvent(hnd);

  //   SOCKET ac = accept(s.fd(),  reinterpret_cast<sockaddr*>(&cli_addr),
  //   &size); PERFETTO_LOG("Accept: %llx", ac);

  //   std::this_thread::sleep_for(std::chrono::milliseconds(200));
  // }
}
