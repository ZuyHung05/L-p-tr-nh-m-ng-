#ifndef LOCKS_H
#define LOCKS_H
#include "../protocol/types.h"
/* Lấy lock resource cho client; trả OK/BUSY hoặc lỗi. */
Result lock_acquire(int64_t resource_id,LockMode mode,int client_id);
/* Giải phóng mọi lock/reservation của client; không có đầu ra. */
void lock_release_client(int client_id);
#endif
