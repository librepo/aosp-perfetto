#include "perfetto/base/logging.h"
#include "perfetto/base/proc_utils.h"
#include "perfetto/ext/base/ctrl_c_handler.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/unix_socket.h"
#include "perfetto/ext/base/utils.h"

#include "protos/perfetto/trace/track_event/chrome_histogram_sample.pbzero.h"

#include <atomic>
#include <thread>

#if PERFETTO_BUILDFLAG(PERFETTO_OS_WIN)
#include <WS2tcpip.h>
#include <WinSock2.h>
#include <Windows.h>
#else
#include <sys/socket.h>
#include <unistd.h>
#endif

#include "perfetto/tracing.h"

// The set of track event categories that the example is using.
PERFETTO_DEFINE_CATEGORIES(     //
    perfetto::Category("net"),  // For tracing network operations.
    perfetto::Category("io"),   // For tracing I/O.
    perfetto::Category("dbg").SetTags("debug"),  //
);

PERFETTO_TRACK_EVENT_STATIC_STORAGE();

namespace {

using namespace ::perfetto::base;

std::atomic<size_t> total_bytes_served;
UnixSocketRaw g_listening_sock;

void InitializeTracing(bool connect_to_external_tracing_service) {
  perfetto::TracingInitArgs args;
  args.backends = perfetto::kInProcessBackend;
  if (connect_to_external_tracing_service)
    args.backends |= perfetto::kSystemBackend;
  perfetto::Tracing::Initialize(args);
  perfetto::TrackEvent::Register();
}

std::unique_ptr<perfetto::TracingSession> StartTracing() {
  // Let's fill the TraceConfig proto.
  perfetto::TraceConfig cfg;

  // Create a tracing buffer.
  cfg.add_buffers()->set_size_kb(8192);

  // Enable the data source that handles TRACE_EVENTs.
  auto* ds_cfg = cfg.add_data_sources()->mutable_config();
  ds_cfg->set_name("track_event");

  // Create and start the tracing session.
  auto tracing_session = perfetto::Tracing::NewTrace();
  tracing_session->Setup(cfg);
  tracing_session->StartBlocking();
  return tracing_session;
}

void StopTracing(std::unique_ptr<perfetto::TracingSession> tracing_session) {
  tracing_session->StopBlocking();
  std::vector<char> trace_data(tracing_session->ReadTraceBlocking());

  // Write the result into a file.
  // Note: To save memory with longer traces, you can tell Perfetto to write
  // directly into a file by passing a file descriptor into Setup() above.
  static const char kFileName[] = "demo_srv.perfetto-trace";
  auto fd = OpenFile(kFileName, O_WRONLY | O_CREAT, 0644);
  WriteAll(*fd, trace_data.data(), trace_data.size());
  char pwd[1024]{};
  getcwd(pwd, sizeof(pwd));
  PERFETTO_LOG("Trace saved in %s/%s, %zu bytes", pwd, kFileName,
               trace_data.size());
}

void SocketThread(int fd);

void CreateListeningSocket() {
  g_listening_sock =
      UnixSocketRaw::CreateMayFail(SockFamily::kInet, SockType::kStream);
  PERFETTO_CHECK(g_listening_sock);
  int yes = 1;
  setsockopt(g_listening_sock.fd(), SOL_SOCKET, SO_REUSEPORT, &yes,
             sizeof(yes));

#if PERFETTO_BUILDFLAG(PERFETTO_OS_ANDROID)
  std::string bind_addr = "0.0.0.0:8085";
#else
  // Otherwise the port scanning thing gets mad at me!
  std::string bind_addr = "127.0.0.1:8085";
#endif

  PERFETTO_CHECK(g_listening_sock.Bind(bind_addr));
  PERFETTO_CHECK(g_listening_sock.Listen());
  PERFETTO_LOG("Serving on http://%s", bind_addr.c_str());
  InstallCtrCHandler([] { g_listening_sock.Shutdown(); });
}

void Main(int argc, char** argv) {
  // Cmdline parsing, uninteresting.
  std::string www_root = GetCurExecutableDir() + "/www";
  bool trace_from_this_process = false;
  bool connect_to_external_tracing_service = false;
  for (int i = 1; i < argc; ++i) {
    if (strcmp(argv[i], "--trace") == 0) {
      trace_from_this_process = true;
    } else if (strcmp(argv[i], "--ext") == 0) {
      connect_to_external_tracing_service = true;
    } else if (FileExists(argv[i])) {
      www_root = argv[i];
    }
  }
  if (!FileExists(www_root))
    PERFETTO_FATAL("Could not find %s, plz create symlink", www_root.c_str());
  PERFETTO_CHECK(chdir(www_root.c_str()) == 0);

  InitializeTracing(connect_to_external_tracing_service);

  std::unique_ptr<perfetto::TracingSession> trace;
  if (trace_from_this_process)
    trace = StartTracing();

  CreateListeningSocket();  // Does socket() + bind() + listen().

  for (int conns = 0;; conns++) {
    int fd = accept(g_listening_sock.fd(), nullptr, nullptr);
    if (fd < 0)
      break;

    // Spawn a thread for each connection, like the pros!
    std::thread worker_thd(&SocketThread, fd);
    worker_thd.detach();

    TRACE_EVENT_INSTANT("net", "New connection");
    TRACE_COUNTER("net", "Connections accepted", conns);
  }
  if (trace)
    StopTracing(std::move(trace));
  PERFETTO_LOG("HTTP server exiting");
}

void SocketThread(int fd) {
  TRACE_EVENT("net", "SocketThread");
  UnixSocketRaw sock(ScopedSocketHandle(fd), SockFamily::kInet,
                     SockType::kStream);
  PERFETTO_CHECK(sock);

  // By default events are tied to the "current thread track".
  TRACE_EVENT_BEGIN("net", "Receive()");
  char buf[1024]{};
  auto rsize = sock.Receive(buf, sizeof(buf) - 1);
  buf[rsize > 0 ? rsize : 0] = '\0';
  TRACE_EVENT_END("net");

  // HTTP protocol parsing with string split, like the pros!
  auto parts = SplitString(buf, " ");
  const auto& uri = parts.size() > 1 ? parts[1] : "?";
  PERFETTO_LOG("GET %s", uri.c_str());

  std::string response;
  std::string code = "200 OK";

  // This creates an event in a global track (the UI will merge them by name).
  auto event_id = perfetto::Track::Global(static_cast<uint64_t>(12345678 + fd));
  TRACE_EVENT_BEGIN("net", "HTTP Requests", event_id, /*args*/ "uri", uri,
                    "pid", static_cast<int>(GetProcessId()));

  if (uri == "/") {
    // Generate a HTML page with <img> thumbnails.
    TRACE_EVENT("io", "Generate Index");
    std::vector<std::string> files;
    ListFilesRecursive(".", files);
    response = "<html>\n";
    for (const auto& f : files) {
      if (!EndsWith(ToLower(f), ".jpg"))
        continue;
      response += "<a href=\"" + f + "\">";
      response += "<img src=\"" + f + "\" width=128>";
      response += "</a>\n";
    }
    response += "</html>\n";
  } else {
    // This is a file request, read the file contents in a string like the pros!
    auto path = ReplaceAll(uri.substr(1), "%20", " ");
    TRACE_EVENT("io", "ReadFile()", /*extra args*/ "path", path);
    // sendfile()? Nah, I am deliberately trying to use the heap for later.
    if (!ReadFile(path, &response))
      code = "404 Not Found";
  }

  std::string http_resp = "HTTP/1.1 " + code + "\r\n";
  http_resp += "Cache-Control: no-cache\r\n";
  http_resp += "Connection: close\r\n";
  http_resp += "Content-Length: " + std::to_string(response.size()) + "\r\n";
  http_resp += "\r\n";
  http_resp += response;

  TRACE_EVENT_BEGIN("net", "Send()");
  sock.Send(http_resp.data(), http_resp.size());
  TRACE_EVENT_END("net");

  sock.Shutdown();

  TRACE_EVENT_END("net", event_id);
  TRACE_COUNTER("net", "Response Size", http_resp.size());
  TRACE_COUNTER("net", "Total Bytes Served",
                total_bytes_served.fetch_add(http_resp.size()));

  // For more complex cases one can get a proto writer interface and directly
  // fill a protobuf.
  TRACE_EVENT_INSTANT("dbg", "histogramz", [](perfetto::EventContext ctx) {
    auto* hist = ctx.event()->set_chrome_histogram_sample();
    hist->set_name("HistogramName");
    hist->set_sample(42);
  });
}

}  // namespace

int main(int argc, char** argv) {
  Main(argc, argv);
}
