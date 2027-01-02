# Body Size Limits

Glaze provides configurable maximum body size limits for both the HTTP server and client to prevent memory exhaustion from oversized or malicious payloads. Both default to **100 MB**.

## Server: `max_request_body_size`

Limits incoming request body sizes. Requests whose `Content-Length` exceeds the limit are rejected with **HTTP 413 (Payload Too Large)** before the body is allocated or read.

```cpp
glz::http_server server;
server.max_request_body_size(1 * 1024 * 1024); // 1 MB limit
```

Or via `connection_config`:

```cpp
server.connection_settings({
   .max_request_body_size = 1 * 1024 * 1024
});
```

Set to `0` for no limit. Default: `glz::http_default_max_body_size` (100 MB).

> **Note:** This applies to `Content-Length`-based requests. The server does not currently support chunked request `Transfer-Encoding`.

## Server: `max_request_header_size`

Limits the size of a request's line and headers. A request whose header section has not ended within the limit is rejected with **HTTP 431 (Request Header Fields Too Large)** and the connection is closed, so a peer that never ends its headers cannot grow the read buffer without bound.

```cpp
glz::http_server server;
server.max_request_header_size(16 * 1024); // 16 KB limit
```

Or via `connection_config`:

```cpp
server.connection_settings({
   .max_request_header_size = 16 * 1024
});
```

Set to `0` for no limit. Default: 64 KB.

## Client: `max_response_body_size`

Limits incoming response body sizes. Responses exceeding the limit return `glz::http_client_error::response_too_large`.

```cpp
glz::http_client client;
client.max_response_body_size(10 * 1024 * 1024); // 10 MB limit

auto result = client.get("http://example.com/large-file");
if (!result && result.error() == glz::http_client_error::response_too_large) {
   // handle oversized response
}
```

Set to `0` for no limit. Default: `glz::http_default_max_body_size` (100 MB).

The limit is enforced in all non-streaming response paths:

- **Content-Length responses** — checked before the body is read, avoiding allocation entirely.
- **Chunked responses** — checked before each chunk is read, capping accumulated size.
- **Close-delimited responses** (no `Content-Length`, not chunked) — checked as the body arrives, including bytes that came with the headers.

The streaming API (`stream_request_v2`) delivers data via callbacks and does not accumulate a body internally, so this limit does not apply. Use the existing `max_buffer_size` parameter in `stream_request_params_v2` to control internal buffer growth for streaming connections.

## Client: `max_response_header_size`

Limits the size of a response's status line and headers. A response whose header section has not ended within the limit returns `glz::http_client_error::response_headers_too_large`, so a server that never ends its headers cannot grow the client's buffer without bound. Each interim (`1xx`) response is held to the limit too. It applies to the synchronous, asynchronous and streaming paths; on a stream, `on_error` reports it.

```cpp
glz::http_client client;
client.max_response_header_size(16 * 1024); // 16 KB limit
```

A chunked response has two more parts whose length only the server decides, and both are held to the same limit:

- **Chunk-size lines**, including any chunk extensions. A longer line returns `response_headers_too_large`.
- **The trailer section** after the last chunk. The body is already complete, so the response is still delivered, but the connection is closed instead of reused.

Set to `0` for no limit. Default: `glz::http_default_max_response_header_size` (64 KB, matching the server's request header limit).
