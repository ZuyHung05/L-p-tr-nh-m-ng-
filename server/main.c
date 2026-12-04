#include "io/io_multiplexing.h"
#include "net/client.h"
#include "database/db.h"
#include <sys/socket.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <stdlib.h>
#include <stdio.h>
#include <errno.h>
#include <unistd.h>
#include <string.h>
/*
 * Chức năng: tạo TCP listener và chuyển quyền phục vụ các client cho event loop.
 * Đầu vào: port 1..65535, DB path và schema path tùy chọn theo thứ tự.
 * Đầu ra: exit code 0 khi dừng bình thường, 1 khi tham số/socket/loop lỗi.
 * Tài nguyên: main sở hữu listener và đóng sau loop; loop đóng các client.
 */
int main(int argc,char **argv) {
    /* Bước 1: đọc port bằng strtol để phát hiện chuỗi rác và số ngoài miền. */
    long port=1234; char *end;
    if(argc>4) {
        fprintf(stderr,"Usage: %s [port] [db_path] [schema_path]\n",argv[0]);
        return 1;
    }
    // Nếu người dùng truyền vào đúng một đối số (số port)
    if (argc >= 2) {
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
    /* Mở metadata trước khi phục vụ request; DB thuộc main và đóng sau loop. */
    const char *db_path=argc>=3?argv[2]:"file_server.db";
    /* Mặc định tìm schema cạnh executable, không phụ thuộc cwd của make -C. */
    char default_schema[4096];
    const char *slash=strrchr(argv[0],'/');
    int length=slash? (int)(slash-argv[0]):0;
    if(length<0 || (size_t)length+sizeof("/database/schema.sql")>sizeof(default_schema)) { close(fd); return 1; }
    if(slash) memcpy(default_schema,argv[0],(size_t)length);
    snprintf(default_schema+length,sizeof(default_schema)-(size_t)length,"%sdatabase/schema.sql",slash?"/":"");
    const char *schema_path=argc>=4?argv[3]:default_schema;
    if(db_open(db_path,schema_path)<0) { close(fd); return 1; }

    // Thông báo port mà server đang lắng nghe
    printf("Listening on %ld\n", port);
    fflush(stdout); // yêu cầu in ngay ra màn hình

    // Chạy vòng lặp chính để xử lý các kết nối và dữ liệu từ client
    int result = run_server_loop(fd);

    // Khi vòng lặp kết thúc, đóng socket lắng nghe
    close(fd);
    db_close();

    // Nếu vòng lặp báo lỗi thì trả về 1, ngược lại trả về 0
    if (result < 0) {
        return 1;
    }

    return 0;
}
