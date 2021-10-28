/*
 * Copyright (C) 2021 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */
#include "perfetto/ext/base/http/http_server.h"

#include <vector>

#include "perfetto/ext/base/http/base64.h"
#include "perfetto/ext/base/http/sha1.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/string_view.h"

#include <unistd.h>  // TODO remove this DNS

namespace perfetto {
namespace base {

namespace {
// 32 MiB payload + 128K for HTTP headers.
constexpr size_t kMaxRequestSize = (32u * 1024u + 128u) * 1024u;
}  // namespace

HttpServer::HttpServer(TaskRunner* task_runner, HttpRequestHandler* req_handler)
    : task_runner_(task_runner), req_handler_(req_handler) {}
HttpServer::~HttpServer() = default;

void HttpServer::Start(int port) {
  std::string ipv4_addr = "127.0.0.1:" + std::to_string(port);
  std::string ipv6_addr = "[::1]:" + std::to_string(port);

  sock4_ = UnixSocket::Listen(ipv4_addr, this, task_runner_, SockFamily::kInet,
                              SockType::kStream);
  bool ipv4_listening = sock4_ && sock4_->is_listening();
  if (!ipv4_listening) {
    PERFETTO_PLOG("Failed to listen on IPv4 socket");
    sock4_.reset();
  }

  sock6_ = UnixSocket::Listen(ipv6_addr, this, task_runner_, SockFamily::kInet6,
                              SockType::kStream);
  bool ipv6_listening = sock6_ && sock6_->is_listening();
  if (!ipv6_listening) {
    PERFETTO_PLOG("Failed to listen on IPv6 socket");
    sock6_.reset();
  }
}

void HttpServer::OnNewIncomingConnection(
    UnixSocket*,  // The listening socket, irrelevant here.
    std::unique_ptr<UnixSocket> sock) {
  PERFETTO_LOG("[HTTP] New connection");
  clients_.emplace_back(std::move(sock));
}

void HttpServer::OnConnect(UnixSocket*, bool) {}

void HttpServer::OnDisconnect(UnixSocket* sock) {
  PERFETTO_LOG("[HTTP] Client disconnected");
  for (auto it = clients_.begin(); it != clients_.end(); ++it) {
    if (it->sock.get() == sock) {
      clients_.erase(it);
      return;
    }
  }
  PERFETTO_DFATAL("[HTTP] Untracked client in OnDisconnect()");
}

void HttpServer::OnDataAvailable(UnixSocket* sock) {
  HttpServer_Client* client = nullptr;
  for (auto it = clients_.begin(); it != clients_.end() && !client; ++it)
    client = (it->sock.get() == sock) ? &*it : nullptr;
  PERFETTO_CHECK(client);

  char* rxbuf = reinterpret_cast<char*>(client->rxbuf.Get());
  for (;;) {
    size_t avail = client->rxbuf_avail();
    PERFETTO_CHECK(avail <= kMaxRequestSize);
    if (avail == 0) {
      HttpRequest(client).SendResponse("413 Payload Too Large");
      return;
    }
    size_t rsize = sock->Receive(&rxbuf[client->rxbuf_used], avail);
    client->rxbuf_used += rsize;
    if (rsize == 0 || client->rxbuf_avail() == 0)
      break;
    PERFETTO_DLOG("Data %zu!!!", rsize);  // DNS
  }

  // At this point |rxbuf| can contain a partial HTTP request, a full one or
  // more (in case of HTTP Keepalive pipelining).
  for (;;) {
    active_client_ = client;
    size_t bytes_consumed;

    if (client->is_websocket) {
      bytes_consumed = ParseOneWebsocketFrame(client);
    } else {
      bytes_consumed = ParseOneHttpRequest(client);
    }

    active_client_ = nullptr;
    if (bytes_consumed == 0)
      break;
    memmove(rxbuf, &rxbuf[bytes_consumed], client->rxbuf_used - bytes_consumed);
    client->rxbuf_used -= bytes_consumed;
  }
}

size_t HttpServer::ParseOneWebsocketFrame(HttpServer_Client* client) {
  auto* rxbuf = reinterpret_cast<uint8_t*>(client->rxbuf.Get());
  const size_t frame_size = client->rxbuf_used;
  uint8_t* rd = rxbuf;
  uint8_t* const end = rxbuf + frame_size;

  auto avail = [&] {
    PERFETTO_CHECK(rd <= end);
    return static_cast<size_t>(end - rd);
  };

  // Frame format:
  //   0                   1                   2                   3
  //   0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1
  //  +-+-+-+-+-------+-+-------------+-------------------------------+
  //  |F|R|R|R| opcode|M| Payload len |    Extended payload length    |
  //  |I|S|S|S|  (4)  |A|     (7)     |             (16/64)           |
  //  |N|V|V|V|       |S|             |   (if payload len==126/127)   |
  //  | |1|2|3|       |K|             |                               |
  //  +-+-+-+-+-------+-+-------------+ - - - - - - - - - - - - - - - +
  //  |     Extended payload length continued, if payload len == 127  |
  //  + - - - - - - - - - - - - - - - +-------------------------------+
  //  |                               |Masking-key, if MASK set to 1  |
  //  +-------------------------------+-------------------------------+
  //  | Masking-key (continued)       |          Payload Data         |
  //  +-------------------------------- - - - - - - - - - - - - - - - +
  //  :                     Payload Data continued ...                :
  //  + - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - +
  //  |                     Payload Data continued ...                |
  //  +---------------------------------------------------------------+

  enum OpCode : uint8_t {
    kOpCodeContinuation = 0x0,
    kOpCodeText = 0x1,
    kOpCodeBinary = 0x2,
    kOpCodeDataUnused = 0x3,
    kOpCodeClose = 0x8,
    kOpCodePing = 0x9,
    kOpCodePong = 0xA,
    kOpCodeControlUnused = 0xB,
  };

  if (avail() < 2)
    return 0;  // Can't even decode the frame header. Wait for more data.

  uint8_t h0 = *(rd++);
  uint8_t h1 = *(rd++);
  const bool fin = !!(h0 & 0x80);  // This bit is set if this frame is the last
                                   // data to complete this message.
  const uint8_t opcode = h0 & 0x0F;

  const bool has_mask = !!(h1 & 0x80);
  uint64_t payload_len = (h1 & 0x7F);
  uint8_t extended_payload_size = 0;
  if (payload_len == 126) {
    extended_payload_size = 2;
  } else if (payload_len == 127) {
    extended_payload_size = 8;
  }

  if (extended_payload_size > 0) {
    if (avail() < extended_payload_size)
      return 0;  // Not enough data to read the extended header.
    payload_len = 0;
    for (uint8_t i = 0; i < extended_payload_size; ++i) {
      payload_len <<= 8;
      payload_len |= *(rd++);
    }
  }

  PERFETTO_CHECK(payload_len < kMaxRequestSize);  // TODO do something.
  PERFETTO_CHECK(has_mask);                       // TODO do something.

  uint8_t masking_key[4];
  if (avail() < sizeof(masking_key))
    return 0;  // Not enough data to read the masking key.
  memcpy(masking_key, rd, sizeof(masking_key));
  rd += sizeof(masking_key);

  PERFETTO_DLOG("FIN:%d opcode=%u, payload=%llu, avail=%zu", fin, opcode,
                payload_len, avail());

  // TODO handle opcodes.

  if (avail() < payload_len)
    return 0;  // Not enouh data to read the payload.

  // Unmask the payload.
  for (uint32_t i = 0; i < payload_len; ++i)
    rd[i] ^= masking_key[i % sizeof(masking_key)];

  PERFETTO_DLOG("|%s|",
                std::string(reinterpret_cast<char*>(rd), payload_len).c_str());
  // TODO handle fin / fragmentation.

  return static_cast<size_t>(rd - rxbuf) + payload_len;
}

// Parses the HTTP request and invokes HandleRequest(). It returns the size of
// the HTTP header + body that has been processed or 0 if there isn't enough
// data for a full HTTP request in the buffer.
size_t HttpServer::ParseOneHttpRequest(HttpServer_Client* client) {
  auto* rxbuf = reinterpret_cast<char*>(client->rxbuf.Get());
  StringView buf_view(rxbuf, client->rxbuf_used);
  size_t pos = 0;
  size_t body_offset = 0;
  size_t body_size = 0;
  bool has_parsed_first_line = false;
  HttpRequest http_req(client);
  bool conn_upgrade = false;
  StringView ws_key;
  StringView ws_ver;

  // This loop parses the HTTP request headers and sets the |body_offset|.
  for (;;) {
    size_t next = buf_view.find("\r\n", pos);
    size_t col;
    if (next == std::string::npos)
      break;

    if (!has_parsed_first_line) {
      // Parse the "GET /xxx HTTP/1.1" line.
      has_parsed_first_line = true;
      size_t space = buf_view.find(' ');
      if (space == std::string::npos || space + 2 >= client->rxbuf_used) {
        http_req.SendResponse("400 Bad Request");
        return 0;
      }
      http_req.method = buf_view.substr(0, space);
      size_t uri_size = buf_view.find(' ', space + 1) - space - 1;
      http_req.uri = buf_view.substr(space + 1, uri_size);
    } else if (next == pos) {
      // The CR-LF marker that separates headers from body.
      body_offset = next + 2;
      break;
    } else if ((col = buf_view.find(':', pos)) < next) {
      // Parse HTTP headers. They look like: "Content-Length: 1234".
      auto hdr_name = buf_view.substr(pos, col - pos);
      auto hdr_value = buf_view.substr(col + 2, next - col - 2);
      PERFETTO_DLOG("%s: |%s|", hdr_name.ToStdString().c_str(),
                    hdr_value.ToStdString().c_str());  // DNS
      if (hdr_name.CaseInsensitiveEq("content-length")) {
        body_size = static_cast<size_t>(atoi(hdr_value.ToStdString().c_str()));
      } else if (hdr_name.CaseInsensitiveEq("origin")) {
        http_req.origin = hdr_value;
      } else if (hdr_name.CaseInsensitiveEq("x-seq-id")) {
        http_req.seq_id = atoi(hdr_value.ToStdString().c_str());
      } else if (hdr_name.CaseInsensitiveEq("connection") &&
                 hdr_value.CaseInsensitiveEq("upgrade")) {
        conn_upgrade = true;
      } else if (hdr_name.CaseInsensitiveEq("sec-webSocket-key")) {
        ws_key = hdr_value;
      } else if (hdr_name.CaseInsensitiveEq("sec-webSocket-version")) {
        ws_ver = hdr_value;
      }
    }
    pos = next + 2;
  }

  // If we have a full header but not yet the full body, return and try again
  // next time we receive some more data.
  size_t http_req_size = body_offset + body_size;
  if (!body_offset || client->rxbuf_used < http_req_size)
    return 0;

  http_req.body = StringView(&rxbuf[body_offset], body_size);

  if (conn_upgrade) {
    client->is_websocket = true;
    HandleWebsocket(&http_req, ws_key, ws_ver);
  } else {
    req_handler_->OnHttpRequest(&http_req);
    http_req.Shutdown();
  }
  return http_req_size;
}

void HttpServer::HandleWebsocket(HttpRequest* req,
                                 StringView ws_key,
                                 StringView ws_ver) {
  if (!ws_ver.CaseInsensitiveEq("13"))
    return req->SendResponse("505 HTTP Version Not Supported", {});

  // Optional<std::string> nonce = Base64Decode(ws_key);
  if (ws_key.size() != 24) {
    // The nonce must be a base64 encoded 16 bytes value (24 after base64).
    return req->SendResponse("400 Bad Request", {});
  }

  StackString<128> signed_nonce("%.*s258EAFA5-E914-47DA-95CA-C5AB0DC85B11",
                                static_cast<int>(ws_key.size()), ws_key.data());
  auto digest = SHA1Hash(signed_nonce.c_str(), signed_nonce.len());
  std::string digest_b64 = Base64Encode(digest.data(), digest.size());

  StackString<128> accept_hdr("Sec-WebSocket-Accept: %s", digest_b64.c_str());

  PERFETTO_DLOG("key: %zu |%.*s|", ws_key.size(),
                static_cast<int>(ws_key.size()), ws_key.data());

  std::initializer_list<const char*> headers = {
      "Upgrade: websocket",   //
      "Connection: Upgrade",  //
      accept_hdr.c_str(),     //
  };
  PERFETTO_DLOG("Switching");  // DNS
  for (auto& h : headers)
    PERFETTO_DLOG("--- |%s|", h);  // DNS
  req->SendResponseHeaders("101 Switching Protocols", headers,
                           HttpRequest::kOmitContentLength);
  PERFETTO_DLOG("WS terminated");
  // sleep(60*60);  // DNS
}

void HttpRequest::SendResponseHeaders(
    const char* http_code,
    std::initializer_list<const char*> headers,
    size_t content_length) {
  PERFETTO_CHECK(!headers_sent_);
  headers_sent_ = true;
  std::vector<char> resp_hdr;
  resp_hdr.reserve(512);

  auto append = [&resp_hdr](const char* str) {
    resp_hdr.insert(resp_hdr.end(), str, str + strlen(str));
  };

  append("HTTP/1.1 ");
  append(http_code);
  append("\r\n");
  for (const char* hdr : headers) {
    if (strlen(hdr) == 0)
      continue;
    append(hdr);
    append("\r\n");
  }
  content_len_headers = content_length;
  if (content_length != kOmitContentLength) {
    append("Content-Length: ");
    append(std::to_string(content_length).c_str());
    append("\r\n");
  }
  append("\r\n");  // End-of-headers marker.
  client_->sock->Send(resp_hdr.data(),
                      resp_hdr.size());  // Send response headers.
}

void HttpRequest::SendResponseBody(const void* data, size_t len) {
  if (data == nullptr) {
    PERFETTO_DCHECK(len == 0);
    return;
  }
  content_len_actual += len;
  PERFETTO_CHECK(content_len_actual <= content_len_headers ||
                 content_len_headers == kOmitContentLength);
  client_->sock->Send(data, len);
}

void HttpRequest::Shutdown() {
  PERFETTO_DLOG("shutdown %p", static_cast<void*>(this));  // DNS
  client_->sock->Shutdown(/*notify=*/true);
}

void HttpRequest::SendResponse(const char* http_code,
                               std::initializer_list<const char*> headers,
                               const void* content,
                               size_t content_length) {
  SendResponseHeaders(http_code, headers, content_length);
  SendResponseBody(content, content_length);
  Shutdown();
}

HttpRequest::~HttpRequest() = default;

HttpServer_Client::HttpServer_Client(std::unique_ptr<UnixSocket> s)
    : sock(std::move(s)), rxbuf(PagedMemory::Allocate(kMaxRequestSize)) {}

HttpServer_Client::~HttpServer_Client() = default;

HttpRequestHandler::~HttpRequestHandler() = default;
}  // namespace base
}  // namespace perfetto
