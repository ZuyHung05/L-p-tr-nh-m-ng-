#include "client.h"
#include <string.h>
#include <unistd.h>
#include <stdio.h>
Client clients[MAX_CLIENTS];
/*
 * Chức năng: đưa toàn bộ bảng client về trạng thái chưa có kết nối.
 * Đầu vào: không có; chỉ gọi lúc khởi động, trước khi accept client.
 * Đầu ra: không trả giá trị; buffer/session về 0, fd của mọi slot bằng -1.
 * Không gọi lại khi còn socket mở vì memset không thay thế close().
 */
void clients_init(void) {
    memset(clients, 0, sizeof(clients));
    for (int i=0; i<MAX_CLIENTS; ++i)
    clients[i].fd=-1; //dấu hiệu cho biết slot đang trống, chưa chứa socket client.
}
/*
 * Chức năng: cấp slot trống cho socket đã được caller đặt non-blocking.
 * Đầu vào: fd hợp lệ, đã được caller kiểm FD_SETSIZE và đặt non-blocking.
 * Đầu ra: index 0..MAX_CLIENTS-1; -1 khi hết slot.
 * Ownership: thành công thì bảng client quản lý fd; thất bại caller phải close.
 */
int client_add(int fd) {
    for (int i=0; i<MAX_CLIENTS; ++i) {
        if (clients[i].fd==-1) {
            memset(&clients[i],0,sizeof(Client));
            clients[i].fd=fd;
            fprintf(stderr,"Connected slot=%d fd=%d\n",i,fd);
            return i;
        }
    }
    return -1;
}
/*
 * Chức năng: đóng socket và xóa session/buffer để slot dùng cho kết nối mới.
 * Đầu vào: index hợp lệ trong bảng client, có thể đang là slot trống.
 * Đầu ra: không trả giá trị; fd=-1, counters/identity/transfer pointer về 0.
 * Ngày 1 transfer luôn NULL. Khi tích hợp transfer, phải cleanup FILE/temp/lock
 * trước hàm này: memset chỉ xóa con trỏ, không giải phóng tài nguyên nó trỏ tới.
 */
void client_remove(int index) {
    if (clients[index].fd>=0) {
        fprintf(stderr,"Disconnected slot=%d fd=%d\n",index,clients[index].fd);
        close(clients[index].fd); // đóng file descriptor đó và trả lại tài nguyên liên quan cho hệ điều hành.
    }
    /* Không để tài khoản hoặc dữ liệu chưa gửi của client cũ sang client mới. */
    memset(&clients[index],0,sizeof(Client));
    clients[index].fd=-1;
}
