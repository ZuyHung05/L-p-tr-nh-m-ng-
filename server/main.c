#include "io/io_multiplexing.h"
#include "net/client.h"
#include <sys/socket.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <stdlib.h>
#include <stdio.h>
#include <errno.h>
#include <unistd.h>
/*
 * Chức năng: tạo TCP listener và chuyển quyền phục vụ các client cho event loop.
 * Đầu vào: argc/argv; argv[1] là port 1..65535, bỏ trống dùng 1234.
 * Đầu ra: exit code 0 khi dừng bình thường, 1 khi tham số/socket/loop lỗi.
 * Tài nguyên: main sở hữu listener và đóng sau loop; loop đóng các client.
 */
int main(int argc,char **argv) {
    /* Bước 1: đọc port bằng strtol để phát hiện chuỗi rác và số ngoài miền. */
    long port=1234; char *end;
    if(argc>2) {
        fprintf(stderr,"Usage: %s [port]\n",argv[0]);
        return 1;
    }
    // Nếu người dùng truyền vào đúng một đối số (số port)
    if (argc == 2) {
        errno = 0;  // Đặt lại trạng thái lỗi trước khi chuyển đổi

        // Chuyển argv[1] thành số hệ 10; end trỏ đến phần chưa chuyển được
        port = strtol(argv[1], &end, 10);

        // Kiểm tra lỗi chuyển đổi, chuỗi không chứa số, ký tự thừa
        // hoặc port nằm ngoài khoảng hợp lệ từ 1 đến 65535
        if (errno != 0 || end == argv[1] || *end != '\0' ||
            port < 1 || port > 65535) {
            printf("Port không hợp lệ\n");
            return 1;  // Kết thúc chương trình với mã lỗi
        }
    }
    /* Tạo listener, cấu hình reuse và non-blocking. */
    int fd=socket(AF_INET,SOCK_STREAM,0), opt=1; // opt = 1 nghĩa là bật tùy chọn SO_REUSEADDR, giúp tái sử dụng địa chỉ khi tạo lại server.
    if(fd<0) {
        perror("socket");
        return 1;
    }
    struct sockaddr_in addr={0};
    addr.sin_family=AF_INET; // địa chỉ IPv4.
    addr.sin_addr.s_addr=htonl(INADDR_ANY); // lắng nghe trên tất cả địa chỉ IPv4 của máy.
    addr.sin_port=htons((unsigned short)port); // port mà server sử dụng

    if(fd>=FD_SETSIZE || setsockopt(fd,SOL_SOCKET,SO_REUSEADDR,&opt,sizeof(opt))<0 ||
       set_nonblocking(fd)<0 || bind(fd,(struct sockaddr *)&addr,sizeof(addr))<0 || listen(fd,30)<0) {
        perror("listener");
        close(fd);
        return 1;
    }
    /* Bước 3: chuẩn bị slot trước khi loop accept; chỉ main đóng listener. */
    // Khởi tạo danh sách hoặc dữ liệu quản lý client
    clients_init();

    // Thông báo port mà server đang lắng nghe
    printf("Listening on %ld\n", port);
    fflush(stdout); // yêu cầu in ngay ra màn hình

    // Chạy vòng lặp chính để xử lý các kết nối và dữ liệu từ client
    int result = run_server_loop(fd);

    // Khi vòng lặp kết thúc, đóng socket lắng nghe
    close(fd);

    // Nếu vòng lặp báo lỗi thì trả về 1, ngược lại trả về 0
    if (result < 0) {
        return 1;
    }

    return 0;
}
