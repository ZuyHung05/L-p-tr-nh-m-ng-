# IT4062 — File Server nhóm 6

Hưng: nền mạng/resource/auth. Hoàng: ACL/transfer/Web. Bản ngày 1 có C TCP server non-blocking dùng `select()`, TLP và PING. Repo đã có Git; không cần init lại.

## Build và chạy trên Ubuntu/WSL

```bash
sudo apt update
sudo apt install build-essential pkg-config libcjson-dev python3
make -C server
./server/file_server 1234
```

Terminal khác chạy test (test tự mở server ở port tạm):

```bash
make -C server test
make -C server clean
```

Port mặc định 1234, bind IPv4 INADDR_ANY, 30 TCP slots. SIGINT/SIGTERM dừng server và đóng socket. Log khởi động ra stdout, lỗi listener ra stderr; chưa có audit DB.

## Nội dung

- [Giải thích ngày 1: yêu cầu, lý thuyết và code](docs/giai-thich-ngay-1.md).

- [Protocol](docs/protocol.md): wire format, giới hạn, PING và contract tương lai.
- [Kiến trúc và bàn giao](docs/architecture.md): ownership và API resource/storage/ACL/transfer.
- [Kế hoạch và trạng thái ngày 1](docs/day1-plan.md).
- [Quy tắc triển khai](AGENTS.md).

Ngày 1 chưa có auth, DB runtime, CRUD, transfer hoặc Web. Schema được kiểm tra độc lập bằng SQLite trong Python. Các header chưa implement không được link/call từ server. Ngày 2 tiếp tục SQLite init và REGISTER/LOGIN/LOGOUT/profile; Hoàng triển khai ACL và TCP client/bridge theo contract.

## Kiểm chứng hiện tại

Đã chạy trên macOS: C test parser, C test queue/partial-send bằng socketpair, Python test schema; đều pass. Core C ngoài dispatcher đã qua syntax check với warning flags. Máy hiện tại chưa có pkg-config/cJSON; chưa build server đầy đủ và chưa chạy integration TCP. Chưa nghiệm thu Linux/WSL; cần chạy `make -C server test` ở môi trường đích. Không có kết quả Linux giả định.

## Tham khảo

Khung socket/select/client/queue tham khảo dự án học tập [MaiMinhQuan/IT4062-file-sharing](https://github.com/MaiMinhQuan/IT4062-file-sharing), bản local ở thư mục ngang cấp `IT4062-file-sharing`. Code TLP, dispatcher PING, schema SQLite và tests được viết cho nhóm 6 theo kế hoạch 10 ngày. Chưa chuyển code auth/group/MySQL/Base64 của repo cũ vào sản phẩm.
