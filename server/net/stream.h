#ifndef STREAM_H
#define STREAM_H
#include "client.h"
/* Compact queue; trả số byte trống. */
size_t stream_capacity(Client *c);
/* Copy một frame vào queue; trả 0 hoặc -1 nếu thiếu chỗ. */
int frame_enqueue(Client *c, uint8_t type, const void *payload, uint32_t len);
/* Gửi tối đa 64 KiB; trả 0 nếu bình thường/chờ writable, -1 khi lỗi thật. */
int stream_flush(Client *c);
#endif
