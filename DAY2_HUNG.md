# Ngày 2 — việc của Hưng và code đã triển khai

Tài liệu này đối chiếu [kế hoạch 10 ngày](../IT4062_Nhom6_File_Server_Plan_10_ngay.md) với code hiện có trên nhánh `hung_dev`. Ngày 2 của Hưng gồm hoàn thiện nền TCP/TLP, mở SQLite và làm đăng ký, đăng nhập, đăng xuất, profile. ACL, seed tài khoản A/B/C, TCP client dùng chung và Web bridge thuộc phần Hoàng; chưa thể tính là đã hoàn thành chỉ vì server có auth.

## 1. Yêu cầu và mức hoàn thành

| Yêu cầu ngày 2 | Code liên quan | Hiện trạng |
|---|---|---|
| Parser TLP nhận header/payload bị chia nhỏ hoặc nhiều frame cùng lúc | `server/protocol/frame.c`, `server/io/io_multiplexing.c` | Đã có từ ngày 1; test parser độc lập pass trên Mac. Cần chạy integration Linux. |
| Queue gửi xử lý `send()` trả ít byte, `EAGAIN`, client đọc chậm | `server/net/stream.c`, `server/io/io_multiplexing.c` | Đã có từ ngày 1; test queue độc lập pass trên Mac. Cần đo/kiểm tra qua TCP thực tế. |
| Vòng đời tối đa 30 client, tái dùng slot và xóa session khi ngắt | `server/net/client.c` | Đã sửa lỗi cấp slot; kiểm tra độc lập hai kết nối nhận slot 0 và 1. Integration 30 client còn chờ Linux. |
| SQLite mở lúc khởi động, tạo schema, giữ dữ liệu qua restart | `server/database/db.c`, `server/main.c` | Đã triển khai; harness local mở lại DB và đăng nhập được. Chưa chạy server đầy đủ. |
| REGISTER tạo user, hash mật khẩu và tạo root riêng | `server/auth/hash.c`, `server/auth/auth.c` | Đã triển khai trong một transaction SQLite; harness local kiểm tra trùng username. |
| LOGIN/LOGOUT gắn và xóa phiên trên từng socket | `server/protocol/command.c`, `server/net/client.c` | Đã triển khai; cần chạy test TCP để xác nhận nhiều socket độc lập. |
| GET_PROFILE/UPDATE_PROFILE | `server/auth/auth.c`, `server/protocol/command.c` | Đã triển khai; harness local kiểm tra cập nhật và đọc lại. |
| Build và nghiệm thu Ubuntu/WSL | `server/Makefile`, `README.md` | Makefile đã link cJSON, SQLite, OpenSSL. Chưa có kết quả build/test Linux. |

**Chưa thể đánh dấu ngày 2 hoàn thành:** máy Mac dùng khi triển khai thiếu cJSON/pkg-config, nên chưa build toàn server hoặc chạy integration TCP. Kết quả Mac không thay thế nghiệm thu Linux/WSL. Ngoài ra phần ACL/client/bridge của Hoàng chưa tích hợp.

## 2. Luồng một lệnh từ TCP tới SQLite

Client gửi một frame TLP gồm 1 byte loại, 4 byte độ dài và JSON payload. `frame_peek()` chỉ báo frame đầy đủ khi đã nhận đủ cả header lẫn payload. `dispatch_buffer()` gọi `command_dispatch()` cho từng frame và giữ các byte còn dư để xử lý lần sau. Dispatcher parse JSON bằng cJSON, kiểm `cmd` và `args`, gọi hàm auth tương ứng, rồi `respond()` tạo JSON RESPONSE và đưa vào queue. `stream_flush()` gửi queue theo số byte `send()` thực sự chấp nhận. Như vậy một lần `recv()` không bị giả định là một lệnh hoàn chỉnh và một lần `send()` không bị giả định là đã gửi hết response.

Ví dụ request:

```json
{"cmd":"REGISTER","args":{"username":"hung","password":"password123"}}
```

REGISTER thành công trả profile công khai trong `data`, gồm `id`, `root_id`, `username`, `display_name`; response không chứa password, salt hay hash. Cùng socket đó vẫn chưa đăng nhập. Client gửi LOGIN riêng để gắn phiên.

## 3. Giải thích từng phần code đã thay đổi

### Cấp slot client — `server/net/client.c`

Trước đây `return -1` nằm **trong** vòng `for`. Nếu slot 0 đang dùng, hàm dừng ngay dù slot 1–29 còn trống. Nay hàm kiểm tra hết mảng rồi mới trả `-1`. Khi đóng kết nối, `client_remove()` đóng socket và `memset()` client, nên `authenticated`, `user_id` và `cwd_id` của người dùng cũ về 0 trước khi slot được tái sử dụng. Đây là điều kiện nền cho nhiều phiên TCP.

### Khởi động và đóng SQLite — `server/main.c` và `server/database/db.c`

`main()` nhận tối đa ba tham số tùy chọn: `[port] [db_path] [schema_path]`. Nó mở DB trước khi vào event loop, rồi đóng DB sau khi loop dọn client. Schema mặc định được tìm theo vị trí executable, giúp chạy từ gốc repo hoặc qua `make -C server`.

`db_open()` bật foreign keys, đặt thời gian chờ lock 100 ms và đọc `PRAGMA user_version`. DB rỗng được tạo từ `schema.sql` trong transaction rồi đánh dấu phiên bản 1. DB phiên bản 1 cần có bốn bảng `users`, `resources`, `acl`, `audit_logs`; phiên bản khác hoặc DB có bảng nhưng chưa có phiên bản bị từ chối để tránh khởi động trên cấu trúc không biết rõ. Một SQLite connection được dùng bởi event loop, nên các module gọi `db_handle()` chỉ mượn con trỏ và không tự đóng.

### Hash mật khẩu — `server/auth/hash.c`

`password_create()` dùng OpenSSL `RAND_bytes()` tạo salt ngẫu nhiên 16 byte rồi `PKCS5_PBKDF2_HMAC()` với SHA-256, 600.000 vòng để tạo hash 32 byte. SQLite lưu salt, hash và số vòng; không lưu password gốc. `password_verify()` tính lại hash từ password được gửi lúc LOGIN và dùng `CRYPTO_memcmp()` để so sánh. Buffer hash tạm được xóa bằng `OPENSSL_cleanse()`.

### Đăng ký và root — `server/auth/auth.c`

`auth_register()` bắt đầu `BEGIN IMMEDIATE`, insert user bằng prepared statement và bind tham số, rồi insert một thư mục `root` với `parent_id=NULL`, loại `DIR`, visibility `PRIVATE`, owner là user vừa tạo. Hai insert thành công mới `COMMIT`; nếu một bước lỗi thì `ROLLBACK` để không còn tài khoản thiếu root. Username đã có trả `CONFLICT`. `auth_profile()` đọc user và root, trả bản sao `Profile` cho caller.

`auth_login()` tìm user theo username bằng prepared statement, kiểm hash rồi lấy profile/root ID. Username không tồn tại hoặc password sai đều trả `UNAUTHENTICATED`. `auth_update_profile()` chỉ cập nhật `display_name` theo user ID của phiên và đọc lại profile sau khi ghi. Các câu SQL nhận dữ liệu người dùng đều dùng bind, không ghép input thành chuỗi SQL.

### Dispatcher và trạng thái phiên — `server/protocol/command.c`

`command_dispatch()` nhận payload đã được parser xác định độ dài, thêm NUL trong buffer tạm để cJSON parse, kiểm JSON có object `cmd` và `args`. Hàm `valid_string()` quy định username 3–32 ký tự ASCII chữ/số/gạch dưới, password 8–128 byte, display name tối đa 100 byte và có thể rỗng. Input sai trả `BAD_REQUEST`; `has_nul_escape()` từ chối escape NUL vì cJSON lưu string dưới dạng chuỗi C.

`dispatch_auth()` chọn lệnh. PING và REGISTER không cần login. LOGIN thành công đặt `authenticated=1`, `user_id` và `cwd_id=root_id` trên chính `Client` của socket đó. LOGOUT xóa ba trường nhưng giữ kết nối TCP. GET_PROFILE/UPDATE_PROFILE khi chưa login trả `UNAUTHENTICATED`. REGISTER hoặc LOGIN khi socket đã login trả `INVALID_STATE`. `respond()` biến `Result` thành JSON `{ok,code,data}` hoặc `{ok:false,code,message}`, rồi enqueue một RESPONSE; nó không gọi `send()` trực tiếp.

### Build — `server/Makefile`

Danh sách source nay có `database/db.c`, `auth/auth.c`, `auth/hash.c`. `pkg-config` cung cấp cờ biên dịch và link cho `libcjson`, `sqlite3`, `openssl`. Các thư viện này phải có trên Linux/WSL trước khi `make -C server`.

## 4. Cách kiểm tra và phần còn thiếu

Trên Ubuntu/WSL, cài dependency theo `README.md`, chép `docs/` và `tests/` local vào repo, rồi chạy:

```bash
make -C server test
```

Các case cần pass: frame bị chia/ghép; queue bị `EAGAIN`; 30 client và tái dùng slot; đăng ký hợp lệ/trùng/sai input; login đúng/sai; profile update; logout/reconnect không giữ phiên; hai socket cùng user độc lập; DB giữ tài khoản sau restart. Kiểm DB có hai salt khác nhau cho hai tài khoản dùng cùng password và mỗi user có đúng một root. Đo thêm thời gian LOGIN/REGISTER và PING của client khác, vì PBKDF2 chạy đồng bộ có thể làm event loop chờ.

Các test C parser/queue, Python schema và harness SQLite/auth đã pass trên Mac; kiểm tra cú pháp C qua stub cJSON cũng pass. Đây chưa phải build cJSON thật hoặc integration TCP. Test local ở `tests/` đã được bổ sung cho auth, nhưng thư mục này bị `.gitignore` loại khỏi Git theo quyết định trước; clone sạch cần nhận test qua cách chuyển riêng. Phần Hoàng vẫn cần ACL unit test, seed A/B/C, TCP client và bridge login để nhóm kết luận toàn bộ ngày 2 hoàn thành.
