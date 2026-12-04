#ifndef IO_H
#define IO_H
/* Đặt fd non-blocking; trả 0 thành công, -1 lỗi. */
int set_nonblocking(int fd);
/* Chạy loop với listener; trả 0 khi dừng, -1 lỗi. Caller sở hữu listener. */
int run_server_loop(int listener);
#endif
