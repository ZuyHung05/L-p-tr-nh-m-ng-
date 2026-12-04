#ifndef CLIENT_H
#define CLIENT_H
#include <stdint.h>
#include <stddef.h>
#define MAX_CLIENTS 30
#define BUFFER_CAP 131072u
typedef struct Client {
    int fd, authenticated;
    int64_t user_id, cwd_id;
    uint8_t recv_buf[BUFFER_CAP], send_buf[BUFFER_CAP];
    size_t recv_len, send_len, send_offset;
    struct Transfer *transfer;
} Client;
extern Client clients[MAX_CLIENTS];
/* Khởi tạo tất cả slot trống; không có đầu vào/đầu ra. */
void clients_init(void);
/* Nhận ownership fd khi thành công; trả index hoặc -1 khi đầy. */
int client_add(int fd);
/* Đóng fd và reset slot index; không có đầu ra. */
void client_remove(int index);
#endif
