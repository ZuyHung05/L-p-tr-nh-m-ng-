# IT4062 — File Server nhóm 6

Hưng: nền mạng/resource/auth. Hoàng: ACL/transfer/Web. Server C dùng TCP non-blocking, `select()`, TLP và SQLite. Đã có PING, REGISTER, LOGIN, LOGOUT, GET_PROFILE, UPDATE_PROFILE.

## Build và chạy trên Ubuntu/WSL

```bash
sudo apt update
sudo apt install build-essential pkg-config libcjson-dev libsqlite3-dev libssl-dev python3
make -C server
./server/file_server 1234
```

Terminal khác chạy test (test tự mở server ở port tạm):

```bash
make -C server test
make -C server clean
```

CLI: `./server/file_server [port] [db_path] [schema_path]`. Mặc định port 1234, DB `file_server.db` trong thư mục làm việc, schema cạnh file thực thi (`server/database/schema.sql`). DB tạo lúc khởi động và giữ tài khoản qua restart. Server bind IPv4 INADDR_ANY, tối đa 30 TCP slots. SIGINT/SIGTERM dừng server và đóng socket; chưa có audit DB.

## Nội dung

- [Quy tắc triển khai](AGENTS.md).

`docs/` và `tests/` được giữ riêng ở máy nhóm và bị `.gitignore` loại khỏi repo. Chép hai thư mục đó vào gốc repo trước khi chạy `make -C server test`. Header resource/ACL/transfer mới là contract, chưa được link/call từ server. Phần ACL, TCP client dùng chung và bridge thuộc Hoàng chưa tích hợp.

## Kiểm chứng hiện tại

Đã chạy trên macOS: C test parser/queue, Python test schema và harness SQLite/auth (register, login, profile, restart); đều pass. Mac hiện thiếu pkg-config/cJSON nên chưa build toàn server hoặc chạy integration TCP ngày 2. Cần chạy `make -C server test` trên Linux/WSL trước khi nghiệm thu. PBKDF2 chạy đồng bộ trong event loop nên cần đo độ trễ PING của client khác khi đăng ký/đăng nhập.

## Tham khảo

Khung socket/select/client/queue tham khảo dự án học tập [MaiMinhQuan/IT4062-file-sharing](https://github.com/MaiMinhQuan/IT4062-file-sharing), bản local ở thư mục ngang cấp `IT4062-file-sharing`. Code TLP, SQLite/auth và dispatcher được viết cho nhóm 6 theo kế hoạch 10 ngày. Chưa chuyển code group/MySQL/Base64 của repo cũ vào sản phẩm.
