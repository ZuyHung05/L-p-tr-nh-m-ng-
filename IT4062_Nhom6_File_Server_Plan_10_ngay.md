# IT4062 — File Server nhóm 6: phân tích code tham khảo và kế hoạch 10 ngày

**Ngày rà soát:** 03/12/2026 · **Nhóm 6:** Nguyễn Duy Hưng và Đỗ Khắc Hoàng  
**Mục tiêu:** hoàn thành đúng tính năng đã đăng ký, chạy trên Linux, demo được hai người dùng và truyền file 30 GB. Ưu tiên code dễ đọc, đúng kiến thức môn Lập trình mạng, dùng thư viện có sẵn cho các nghiệp vụ không phải trọng tâm của môn.

## 0. Kết luận và phạm vi rà soát

**Không nên clone repo cũ rồi sửa từng câu SQL hoặc bổ sung vài lệnh vào `command.c`.** Repo có nhiều nghiệp vụ tương đồng nhưng khác cả ba hợp đồng nền tảng: protocol, database và mô hình quyền. Nên lấy phần socket/event loop làm khung, tham khảo thuật toán nghiệp vụ, sau đó viết lại các module bị ảnh hưởng. Không viết lại toàn bộ socket từ đầu; cũng không cố giữ tương thích với client cũ.

| | Repo tham khảo | Nhóm 6 cần |
|---|---|---|
| Mạng | TCP C, `select()`, non-blocking, 30 client slot | Giữ `select()` + non-blocking (đề cho phép select/poll) |
| Giao thức | Dòng kết thúc CRLF; dữ liệu file Base64 | Type-Length-Payload, binary chunk, control và data riêng |
| DB | MySQL, stored procedures, `group_id` | SQLite, resource ID, owner, parent_id, ACL |
| Phiên | Token lưu DB, xác minh token theo lệnh | Phiên gắn với socket, login/logout, không cần token TCP |
| Quyền | Group member/admin | Owner, Private/Shared/Public, ACL theo user/resource, quyền cha |
| Client | C CLI, chọn file qua lệnh OS | Web HTML/CSS/JS; cần cầu nối HTTP–TCP |
| File lớn | Chunk 2 KiB, request/response từng chunk | Streaming binary, counter 64 bit, .part, integrity, thử 30 GB |
| Thư mục | CRUD và copy cây phía server | Thêm truyền cả thư mục, DFS + manifest + thư mục rỗng |

**Mức độ kiểm chứng:** đã truy cập GitHub bằng connector, đọc cây mã nguồn nhánh `master` (tree SHA `41ebccc97c41a058dafaec9a6ae8faac59d0ecec`), README, các module mạng, auth, DB/schema, logger, các handler nghiệp vụ và client; đọc đúng dữ liệu nhóm 6 từ SharePoint. Đánh giá là static review; chưa build hoặc chạy repo gốc do môi trường clone GitHub không phân giải được hostname. Không có số liệu benchmark thực nghiệm. Dòng tham chiếu là số dòng trong nội dung GitHub trả về tại lần rà soát; có thể thay đổi theo commit.

**Phạm vi 10 ngày:** giả định hai thành viên làm song song, có Linux/WSL, có ổ đĩa đủ chỗ test và được phép dùng thư viện/kiến trúc Web bridge. Không tự coi tính năng có trong repo là đã đạt nghiệm thu. Điểm trong sheet là điểm đăng ký/ghi chú, không phải điểm đã đạt. Repo public nhưng không thấy file LICENSE trong cây; README chỉ ghi dự án học tập. Cần xin phép/kiểm tra quy định môn học trước khi sao chép mã, ghi nguồn và phân biệt phần tự thực hiện; nếu không được phép, dùng repo như tài liệu tham khảo và tự triển khai.

## 1. Yêu cầu chính thức và độ đáp ứng của code cũ

Nguồn: [Thông tin bài tập lớn — nhóm 6](https://husteduvn-my.sharepoint.com/:x:/g/personal/khanh_nguyenquoc_hust_edu_vn/IQAX-Jhg2Ow6Q5pss-9XWvyTAcNMUMeDmdgWwyW6rajfDe8?e=rcwuhk). Giữ đúng người phụ trách trong sheet. Ký hiệu: **Nền** = có nền tương đối phù hợp nhưng cần sửa; **Một phần** = có nghiệp vụ/ý tưởng nhưng khác yêu cầu; **Thiếu** = không tìm thấy chức năng tương ứng trong mã đã đọc. Không có hàng nào được xác nhận đạt hoàn toàn bằng runtime test.

| STT | Tính năng nhóm 6 (điểm) | Người làm | Hiện trạng repo | Việc cần làm / nơi tham khảo |
|---|---|---|---|---|
| 1 | Xử lý truyền dòng TCP (1) | Hưng | Một phần | `net/stream.c`, `io/io_multiplexing.c`: có partial send và buffer CRLF; thay parser bằng TLP binary-safe, kiểm tra length, xử lý partial recv/send cả client lẫn server. |
| 2 | I/O socket server (2) | Hưng | Nền | `main.c`, `io/io_multiplexing.c`, `net/client.*`: giữ socket/select/non-blocking và slot client; sửa lỗi accept, buffer, EINTR/EAGAIN, cleanup, backpressure. GV yêu cầu đưa quyền vào protocol. |
| 3 | Đăng ký/quản lý tài khoản (1) | Hưng | Một phần | `auth/auth.c`, `auth/hash.c`, `database/db.*`: có register và kiểm tra trùng; chuyển SQLite, PBKDF2, thêm GET/UPDATE_PROFILE. |
| 4 | Đăng nhập/quản lý phiên (1) | Hưng | Một phần | Có LOGIN/LOGOUT/VERIFY_TOKEN; chuyển sang authenticated/user_id trên kết nối, kiểm tra tập trung, reset/logout/EOF. |
| 5 | Upload/download file (2) | Hoàng | Một phần | `protocol/command.c:3505–3735`, `client.c:2857–3288`: có file chunks và `.part`; đổi sang binary frame + metadata ID + ACL + trạng thái truyền. GV yêu cầu 30 GB. |
| 6 | Xử lý file lớn (2) | Hoàng | Một phần | Có chunk 2 KiB, file tạm và tiến độ theo chunk; thiếu bảo đảm byte/hash, cleanup và kiểm tra offset 64 bit; kiểm thử 30 GB thật. |
| 7 | Upload/download thư mục (2) | Hoàng | Thiếu | Có CRUD/copy thư mục nội bộ, không có truyền manifest client–server. Viết DFS, manifest, tái tạo cây/empty dir và truyền nhiều file song song có giới hạn. GV lưu ý đa luồng, nhiều file, không mất dữ liệu. |
| 8 | File rename/delete/copy/move (2) | Hưng | Một phần | `command.c:1820,1944,2139,2342`; có handler bằng ID và quyền admin. Đổi SQLite + ACL + resource ID chung; xử lý tranh chấp đọc/ghi, trùng tên, copy vật lý. |
| 9 | Thư mục LIST/CWD/MKDIR/rename/delete/copy/move (2) | Hưng | Một phần | `LIST_FOLDER_CONTENT` L3197, `CREATE_FOLDER` L3375; CRUD chung phía trên. Có cây parent_dir_id, chưa có CWD thực sự; thêm chặn chu trình, kiểm tra quyền toàn cây. |
| 10 | Tìm kiếm và chọn download (3) | Hưng | Thiếu | Không tìm thấy lệnh SEARCH trong dispatcher hoặc menu client đã đọc; viết SQLite LIKE có bind tham số, lọc ACL, trả vị trí/owner/ID. |
| 11 | Audit log (1) | Hưng | Một phần | `utils/logger.c`, `activity_log` schema và INSERT khi tạo thư mục L3492; chủ yếu stdout, chưa đủ audit và có nguy cơ log token/payload. Thêm audit SQLite có kết quả và resource ID. |
| 12 | Quyền người dùng (3–7) | Hoàng | Một phần, khác mô hình | `user_in_group`, `is_user_admin_of_group`, các bảng groups/user_groups. Bỏ group, thiết kế ACL owner + visibility + r/w/x, kiểm tra cha và xung đột. Điểm tùy mức độ GV đánh giá. |
| GUI | Web HTML/CSS/JS (2) | Hoàng | Thiếu | `server/client.c` là CLI, không có frontend Web trong cây repo. Viết Web + bridge, CLI test giữ tối giản. |

**Tổng điểm đăng ký theo phép cộng các ô:** 24–28 (bao gồm GUI), không phải dự đoán điểm cuối môn; cách quy đổi do GV quyết định. (12 tính năng chính + GUI.)

### 1.1. Ghi chú của giảng viên cần khóa vào acceptance

- Giao thức phải biểu diễn thao tác quyền, phản hồi khi không có quyền; thêm các lệnh thư mục vào tài liệu giao thức; tên đề tài **File Server**.
- File 30 GB, truyền không mất mát dữ liệu; thư mục có nhiều file/đa luồng theo lưu ý của GV. Không được coi file sparse chỉ tạo metadata, hoặc thử file nhỏ, là bằng chứng truyền đủ 30 GB.
- Xác định rõ ai có quyền thêm/sửa/xóa; quy tắc khi tài nguyên đang được đọc. Không né bằng cách chỉ chạy một client.
- Không mở rộng chức năng đăng nhập, bảo mật hoặc ACL chỉ để cố lấy điểm cao trước khi hoàn thành luồng cơ bản.

## 2. Rà soát từng file và quyết định giữ / sửa / bỏ

| Đường dẫn repo gốc | Quyết định | Cụ thể |
|---|---|---|
| `server/main.c` | Giữ khung, sửa ít | `socket/bind/listen/SO_REUSEADDR`, gọi loop. Đổi init/close SQLite, port từ argv, kiểm tra lỗi `fcntl`, đóng listen socket, init storage. |
| `server/io/io_multiplexing.c` | Giữ kiến trúc, thay receive dispatch | Giữ `fd_set`, readfds/writefds, `select`, accept/read/write; thay `find_crlf` bằng parser TLP, điều tiết download, kiểm tra lỗi và cleanup transfer. |
| `server/net/client.h`, `.c` | Giữ cấu trúc | Giữ mảng client và lifecycle, đổi fd trống thành -1, buffer đủ chứa frame, thêm cwd_id, upload/download state, pending response và lock ownership. `MAX_CLIENTS=30` là cấu hình, không phải benchmark. |
| `server/net/stream.c`, `.h` | Sửa vừa | Giữ nguyên lý enqueue/offset/flush; kiểm tra kết quả enqueue, compact phần chưa gửi, giới hạn pending, xử lý EINTR/EAGAIN/SIGPIPE. Bỏ `find_crlf`; thêm encode/decode header. |
| `server/auth/auth.c`, `.h` | Viết lại theo SQLite | Giữ flow validate → lookup/insert → result; dùng prepared statement và lỗi chuẩn. Thêm profile. |
| `server/auth/hash.c`, `.h` | Thay hàm băm | Giữ OpenSSL, bỏ SHA256 trực tiếp cho password; dùng `RAND_bytes` + `PKCS5_PBKDF2_HMAC`. |
| `server/auth/token.c`, `.h` | Bỏ trong TCP server | Session của nhóm gắn connection, không cần token DB. Web session bridge là cơ chế riêng, dùng random cookie/ID của framework/thư viện. |
| `server/database/db.c`, `.h` | Viết lại | `sqlite3_open`, `sqlite3_exec` schema, prepared statements, `sqlite3_close`; không cần MySQL daemon/password. |
| `server/database/schema.sql`, `seeder.sql` | Viết lại | Bỏ bảng group/session và procedure MySQL; tạo users/resources/acl/audit; seed A, B, C với password hash hợp lệ, dữ liệu riêng từng user. |
| `server/protocol/command.c`, `.h` | Thay dispatcher; tách nghiệp vụ | 3.744 dòng gộp SQL, protocol, auth, file, group. Chỉ tham khảo thuật toán. Tách `commands`, `resources`, `transfer`, `acl`; tránh nhân bản 3.744 dòng. |
| `server/client.c` | Thay client chính | 3.357 dòng, CLI cũ không tương thích protocol mới. Giữ ý tưởng menu, fread/fwrite; viết CLI smoke test nhỏ hoặc Python client test. Không chuyển cả CLI thành GUI. |
| `server/utils/logger.c`, `.h` | Giữ ý tưởng, rút gọn | Một hàm varargs có timestamp/level, audit DB riêng; log metadata, không log password/token/chunk. |
| `server/Makefile` | Sửa | Bỏ đường dẫn Homebrew và MySQL; Linux `pkg-config`, link SQLite/OpenSSL/cJSON. |
| `README.md` | Viết README của nhóm | Build Linux, chạy C server/bridge, wire protocol, test case, nguồn tham khảo. |
| Tài liệu Android/ECC và file mẫu `thanh.txt` | Không đưa vào sản phẩm | Không liên quan File Server; không cần xóa khỏi repo của tác giả. |

### 2.1. Các lỗi hoặc hạn chế cụ thể đã phát hiện qua static review

| Mức | Vị trí | Bằng chứng / vấn đề | Sửa tối thiểu |
|---|---|---|---|
| P0 | `command.c:3689–3704` | `(chunk_index - 1) * FILE_CHUNK_SIZE` tính theo `int` trước khi truyền `fseek`/trừ với long; có thể signed overflow từ offset 2 GiB, không bảo đảm 30 GB trên Linux 64-bit. | Không truy cập bằng chunk index int; đọc tuần tự, `uint64_t`, `off_t`, `fseeko` nếu cần. |
| P0 | `command.c:3520–3622`, `write_chunk_file:497` | Upload không gắn state thứ tự/expected size/digest vào từng phiên. `.part` theo tên đích, hai upload trùng có thể đụng nhau. Chunk cuối là điều kiện finalize; metadata lỗi sau rename để lại file. | Transfer state per connection, reserve tên, tmp riêng, kiểm tổng byte + SHA-256; commit metadata, rollback/cleanup khi lỗi. |
| P0 | `command.c:656–657`, `stream.c:enqueue_send` | `enqueue_send` trả -1 khi vượt 32 KiB, `send_response` bỏ qua lỗi. Có thể mất phản hồi khi nhiều request dính stream. | Giới hạn outstanding request, paginated list, không ghi vượt queue, dừng read khi thiếu chỗ, xử lý lỗi rõ ràng. |
| P0 | `io/io_multiplexing.c` + `client.c` | Server CRLF xử lý dữ liệu text; client dùng `send()` một lần ở nhiều vị trí (ví dụ L344/398/2962), có `recv()` đơn (L1002/1112). TCP không đảm bảo đủ byte/bản tin. | Parser TLP giữ phần dư; client `sendall`/read_exact. |
| P0 | `command.c:2139–2336` | MOVE_ITEM thư mục kiểm group/admin/name nhưng cập nhật parent_id L2325 không kiểm tra ancestor/self. | Walk parent chain hoặc CTE; reject cycle; tương tự COPY vào descendant. |
| P0 | `command.c:2342–2810` | COPY thư mục dùng queue 1000 và copy vật lý trong handler; lỗi con có nhánh bỏ qua, có thể copy thiếu và chặn event loop. Helper L407–460 còn INSERT file_path cũ (không được dùng làm cách copy mới). | Copy blob độc lập, manifest snapshot, cleanup nếu lỗi, kiểm tra cả cây; chia việc copy theo chunk để loop phục vụ client khác. |
| P0 | `command.c:300–404,1820–1943` | Delete đệ quy có `system("rm -rf ...")`, một số lỗi xóa vật lý chỉ cảnh báo rồi vẫn cập nhật DB; không có cơ chế BUSY cho file đang transfer. | Dùng API filesystem, transaction + cleanup; busy lock trên resource/cây. |
| P0 | `auth/auth.c`, `auth/hash.c` | SHA256 qua OpenSSL có sẵn, nhưng hash thẳng password, không salt/iteration; hàm escape vào buffer cố định không kiểm giới hạn input trước khi escape; SQL dựng tay. | PBKDF2 salt + prepared statements + validate độ dài. |
| P0 | `command.c:736–810` + `net/client.h` | Có trường authenticated nhưng REGISTER/LOGIN chỉ gán user_id; nghiệp vụ xác thực token mỗi lần. Không đúng session per connection của nhóm. | Guard tập trung theo authenticated, reset logout/close. |
| P1 | `command.c:684–712`, `656–681` | Chỉ che password LOGIN/REGISTER; log raw token trong các lệnh khác, log response chứa token/chunk. | Chỉ log action, user, resource, result. |
| P1 | `io/io_multiplexing.c` | `set_nonblocking(client_sock)` trước kiểm accept; select EINTR vẫn đi tiếp; `recv` EINTR bị xử như lỗi; chưa kiểm FD_SETSIZE; không thấy cleanup .part. | Kiểm accept/fcntl, EINTR continue, FD giới hạn, cleanup. |
| P1 | `command.c:3197–3368` | LIST dùng group và dir ID; không xác minh thư mục được chọn thuộc group trước truy vấn parent, output buffer giới hạn có thể cắt danh sách. | Kiểm ACL resource & parent, paging, lỗi rõ ràng. |
| P1 | `client.c:482,519,3055`; `command.c:463,571` | Client tự encode/decode Base64; server có helper Base64 (OpenSSL trong repo). Dù dùng thư viện, Base64 làm tăng payload và không đáp ứng binary chunk. | Bỏ Base64 cho file ở cả hai đầu. |
| P1 | `client.c:14`, `server/Makefile`, `database/db.c` | IP cố định, build path macOS Homebrew, MySQL root/password placeholder. | CLI arg/config Linux; SQLite local. |

P0: sửa trước khi nghiệm thu tính năng; P1: sửa trong đợt ổn định, không để lỗi ảnh hưởng yêu cầu. Các lỗi là kết luận từ đường code, không phải kết quả exploit hoặc runtime test. Không cần đi sâu TLS, token attack, pentest hoặc production hardening trong 10 ngày.

## 3. Kiến trúc đề xuất — chốt ngày 1

### 3.1. Giữ trọng tâm môn học

```text
Browser HTML/CSS/JS
    │ HTTP (localhost/LAN, API + binary streaming)
    ▼
Web bridge (Python Flask, socket + struct; không chứa luật nghiệp vụ)
    │ TCP TLP (các kết nối riêng đã login)
    ▼
C File Server trên Linux — select() + socket non-blocking
    ├── Frame parser + per-client state
    ├── Auth / profile / session
    ├── Resources / search / ACL / audit
    ├── Transfer state + file / folder manifest
    ├── SQLite (metadata, users, ACL, audit)
    └── storage/ (nội dung file và file tạm)
```

- Browser thường không mở raw TCP socket trực tiếp. Không thể chỉ đặt HTML/JS lên repo C cũ và gọi `connect()` POSIX. Bridge chỉ ánh xạ HTTP sang TLP, stream byte, quản lý Web session. **Không dùng Flask thay C File Server hoặc cho bridge truy cập SQLite/storage trực tiếp.** CLI test kết nối TCP thẳng để chứng minh mạng hoạt động độc lập với GUI.
- Chọn `select()` thay vì bắt buộc chuyển `poll()`: sheet cho phép cả hai, repo cũ dùng select, phù hợp `Lec06.IOMultiplexing.pdf` và tiết kiệm thời gian. Nếu muốn thống nhất với bài HW10 dùng poll, chỉ thay loop với cùng hợp đồng stream; không đổi cả hai trong 10 ngày. Non-blocking server là yêu cầu rõ, không được đơn giản hóa bằng blocking send_all trên server.
- Cơ chế đọc/ghi từng client theo Lec04 Socket API (`send/recv`), Lec05 Concurrent Server (thread, multiplexing), Lec06 (`select`/`poll`), Lec07 AdvancedIO (`fcntl`, EAGAIN). File I/O thường vẫn blocking; không tuyên bố toàn bộ disk I/O là non-blocking. Mỗi lượt đọc/ghi một lượng giới hạn để giảm chặn; đo responsiveness thực tế.
- Python/Flask là lựa chọn đề xuất, không phải yêu cầu trong sheet. Nếu GV không cho thêm bridge, xác nhận lại yêu cầu Web; vẫn giữ C TCP server. Không dùng HTTP trực tiếp thay protocol TLP.
- Hai thành viên dùng Linux (Ubuntu/WSL) làm môi trường nghiệm thu; có thể dùng macOS để viết code, tránh hardcode path môi trường.

### 3.2. Mô hình phiên và truyền song song mức đơn giản

Mỗi TCP connection có một `Client` chứa fd, authenticated/user_id, cwd, parser, send buffer, transfer state. Chỉ một transfer active trên một connection. Nghiệp vụ bình thường dùng control connection; bridge tạo 2 data connection login cùng tài khoản ngay lúc đăng nhập (không lưu password sau login), giữ chúng trong session, mỗi data socket được một worker sử dụng độc quyền. Logout đóng cả pool. Cho phép nhiều phiên của cùng user (sheet không cấm); lock resource là độc lập với socket. Giới hạn pool 1 control + 2 transfer; khoảng 30 TCP slots tổng, không đồng nghĩa 30 người dùng Web. Bridge dùng thread worker/ThreadPoolExecutor cho tối đa 2 file song song, manifest xử lý thư mục trước, không cần thread-per-client trong C server. Ghi chú GV yêu cầu đa luồng: cách này thể hiện đa luồng phía bridge và server phục vụ đồng thời qua select; nếu GV muốn chính server có worker threads, cần xác nhận ngày 1 và thêm worker pool nhỏ cho disk copy/transfer với kết quả trả event loop, không để worker tự ghi socket/DB chung. Kế hoạch chính tránh thiết kế thread pool server nếu không bắt buộc.

## 4. Protocol TLP — Hưng bàn giao contract cho Hoàng ngay ngày 1

### 4.1. Frame

| Trường | Kích thước | Nội dung |
|---|---:|---|
| Type | 1 byte | 1 REQUEST, 2 RESPONSE, 3 FILE_DATA, 4 FILE_END |
| Length | 4 byte | uint32 big-endian, số byte payload (không gồm header) |
| Payload | Length bytes | JSON UTF-8 cho control/end; bytes nguyên gốc cho FILE_DATA |

Header 5 byte, ghép từng trường bằng byte array và `htonl/ntohl` + `memcpy`, không gửi trực tiếp C struct có padding. Đề xuất max control 16 KiB, DATA 64 KiB; buffer đủ cho header + payload tối đa, length kiểm tra trước cấp phát. Nếu 64 KiB frame, send buffer tối thiểu 65541 byte; có thể dùng 128 KiB mỗi client. Các giới hạn này là đề xuất, cả hai bên phải thống nhất. File size/offset dùng `uint64_t`/SQLite INTEGER 64-bit; JSON `size` dùng số nguyên trong giới hạn chính xác JS (30 GB nằm trong giới hạn), parser C kiểm số hợp lệ. Không gửi nguyên file một frame, không dùng strlen với binary.

```json
{"cmd":"LOGIN","args":{"username":"alice","password":"..."}}
{"cmd":"LIST","args":{"parent_id":12,"limit":50,"after_id":0}}
{"ok":true,"code":"OK","data":{"items":[]}}
{"ok":false,"code":"FORBIDDEN","message":"Insufficient permissions"}
```

Một request control outstanding mỗi socket; response đúng thứ tự. Không cần request_id nếu không multiplex request; nếu sau này thêm song song trên cùng connection thì bổ sung ID. `FILE_END` chứa `{size, sha256}` (digest hex), có thể dùng `RESPONSE` lỗi khi transfer thất bại. Lỗi protocol header/type/length không hợp lệ: đóng connection và cleanup nếu không thể đồng bộ tiếp; lỗi nghiệp vụ trả RESPONSE và giữ connection.

### 4.2. Bảng lệnh chính (tất cả trừ REGISTER/LOGIN yêu cầu đã login)

| Nhóm | Lệnh / tham số tối thiểu | Kết quả |
|---|---|---|
| Auth | REGISTER(username,password), LOGIN(...), LOGOUT, GET_PROFILE, UPDATE_PROFILE(display_name) | user id, profile; trạng thái kết nối |
| Explorer | LIST(parent_id,limit,after_id), CWD(id), MKDIR(parent_id,name) | children có id/kind/owner/size/permissions; cwd; resource id |
| CRUD | RENAME(id,name), DELETE(id), COPY(id,dest_parent_id), MOVE(id,dest_parent_id) | id/kết quả; BUSY, CONFLICT, FORBIDDEN |
| Search | SEARCH(query,limit,after_id), LIST_SHARED, LIST_PUBLIC (có paging) | tên, logical_path, owner, resource ID, loại/quyền |
| ACL | GET_ACL(id), SET_VISIBILITY(id,visibility), GRANT(id,username,permissions), REVOKE(id,username) | owner mới được quản lý share; trả ACL/quyền hiệu lực |
| File | UPLOAD_BEGIN(parent_id,name,size), DOWNLOAD_BEGIN(id), FILE_DATA, FILE_END(size,sha256) | READY, progress byte, DONE/ERROR; file ID khi upload hoàn thành |
| Folder | FOLDER_BEGIN(parent_id,name), MANIFEST_PAGE(entries), FOLDER_END, GET_MANIFEST(root_id,cursor) | mapping id/relative path, trạng thái batch, các file id/size |

Mã lỗi tối thiểu: BAD_REQUEST, UNAUTHENTICATED, FORBIDDEN, NOT_FOUND, CONFLICT, BUSY, INVALID_STATE, TOO_LARGE, IO_ERROR, INTEGRITY_ERROR, INTERNAL_ERROR. Không cần nhiều status HTTP trong TCP. Bridge ánh xạ 400/401/403/404/409/500 tương ứng. Ghi rõ trong `docs/protocol.md` kiểu tham số, precondition, response và state transition; LIST/SEARCH/MANIFEST có paging hoặc chia page theo số byte, không nhồi toàn bộ cây vào 16 KiB.

### 4.3. Event loop đơn giản, đúng truyền dòng

1. Tạo readfds cho listen socket và client có receive capacity; writefds chỉ khi có pending bytes/download đang sẵn sàng sinh chunk.
2. `select()`, nếu EINTR thì bắt đầu vòng mới; accept, kiểm fd hợp lệ/FD_SETSIZE/slot, nonblocking `fcntl` có kiểm lỗi.
3. `recv()` dữ liệu vào buffer, giữ phần còn dư. Chỉ parse khi đủ 5 byte header và đủ payload; có thể nhận 1/2 header hoặc 2 frame cùng lúc. Xử lý số frame/byte giới hạn mỗi lượt, không làm rơi frame còn trong buffer. Nếu còn frame hoàn chỉnh nội bộ thì lập lịch xử lý tiếp trước khi block `select` (không chờ socket có dữ liệu mới).
4. Nếu send queue thiếu capacity, giữ frame chưa dispatch/response pending, tạm ngừng đọc hoặc reject theo contract; không mất response. `send` advance offset theo số byte thực tế; EINTR retry, EAGAIN/EWOULDBLOCK đợi lần writable kế tiếp, SIGPIPE xử lý bằng `MSG_NOSIGNAL` Linux hoặc ignore signal. Queue tối đa theo client; không enqueue toàn bộ download.
5. `recv == 0`/lỗi thực: đóng fd, xóa session, giải phóng lock/FILE*/.part, reset state. Client blocking có thể dùng `sendall`/`recv_exact` với timeout; server không được spin khi EAGAIN.

## 5. Database và storage — Hưng implement, Hoàng chốt ACL trước khi viết CRUD

### 5.1. Schema tối giản (đề xuất, không giữ group table)

```sql
PRAGMA foreign_keys = ON;
CREATE TABLE users (
  id INTEGER PRIMARY KEY,
  username TEXT NOT NULL UNIQUE,
  display_name TEXT NOT NULL DEFAULT '',
  salt BLOB NOT NULL,
  password_hash BLOB NOT NULL,
  iterations INTEGER NOT NULL,
  created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP
);
CREATE TABLE resources (
  id INTEGER PRIMARY KEY,
  owner_id INTEGER NOT NULL REFERENCES users(id),
  parent_id INTEGER REFERENCES resources(id),
  name TEXT NOT NULL,
  kind TEXT NOT NULL CHECK(kind IN ('FILE','DIR')),
  visibility TEXT NOT NULL DEFAULT 'PRIVATE'
    CHECK(visibility IN ('PRIVATE','SHARED','PUBLIC')),
  size INTEGER NOT NULL DEFAULT 0 CHECK(size >= 0),
  storage_key TEXT UNIQUE,
  sha256 TEXT,
  created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,
  UNIQUE(parent_id, name)
);
CREATE UNIQUE INDEX one_root_per_user ON resources(owner_id) WHERE parent_id IS NULL;
CREATE TABLE acl (
  resource_id INTEGER NOT NULL REFERENCES resources(id) ON DELETE CASCADE,
  user_id INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,
  permissions INTEGER NOT NULL CHECK(permissions BETWEEN 1 AND 7),
  PRIMARY KEY(resource_id, user_id)
);
CREATE TABLE audit_logs (
  id INTEGER PRIMARY KEY,
  user_id INTEGER REFERENCES users(id),
  action TEXT NOT NULL,
  resource_id INTEGER,
  result TEXT NOT NULL,
  detail TEXT,
  created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP
);
CREATE INDEX resource_parent ON resources(parent_id);
CREATE INDEX resource_owner ON resources(owner_id);
CREATE INDEX acl_user ON acl(user_id);
```

- Schema trên là khởi điểm, cần thêm invariant tại service: root là DIR, không move/delete root; parent phải DIR, không cycle; file bắt buộc storage key/sha256 khi committed; dir không có blob. Không chấp nhận owner/size/path do client tự gán ngoài trường cho phép. Audit resource_id không FK vì cần giữ log sau delete.
- Một root cho mỗi user, tạo cùng transaction REGISTER. Root logic là mount/traversal boundary, không cho người khác list root tự động. Các tài nguyên shared/public mở trực tiếp bằng ID qua view, vẫn kiểm tra cha theo mục 6.
- Blob vật lý không theo tên client: `storage/blobs/<unique-id>.bin`, `storage/tmp/<unique-transfer-id>.part`. Tên/parent logic chỉ trong DB. RENAME/MOVE chỉ sửa metadata; không phải rename cả cây trên disk. COPY tạo blob mới (không chia file_path); DELETE xóa blob sau khi metadata commit hoặc đưa vào vùng trash tạm rồi phục hồi khi DB lỗi. SQLite transaction không tự rollback filesystem; cần explicit cleanup khi thao tác lỗi và reconcile tmp/orphan khi restart ở mức đơn giản.
- `sqlite3_prepare_v2/bind/step/finalize`, `sqlite3_last_insert_rowid`, transaction BEGIN/COMMIT/ROLLBACK. C server một event loop nên dùng một DB connection; bridge không query DB. `sqlite3_busy_timeout` nhỏ, không giữ transaction mở xuyên suốt truyền 30 GB.
- Tìm kiếm `name LIKE ?` (bind `%query%`, escape `%`/`_` nếu muốn tìm literal), lọc quyền trước trả kết quả, logical path dựng bằng parent chain, không trả đường dẫn blob. Phân trang; tiếng Việt không dấu/Unicode case folding nâng cao không bắt buộc.

## 6. Quyền và tranh chấp — Hoàng chủ trì, Hưng áp dụng cho mọi handler

### 6.1. Quy tắc rõ ràng, đủ demo

Đề xuất bitmask `r=4,w=2,x=1`. Với FILE, `r` đọc/tải/copy source, `w` sửa nội dung nếu sau này có lệnh overwrite (MVP không overwrite), `x` không có ý nghĩa thực thi. Với DIR, `r` liệt kê, `x` traversal, `w+x` tạo/xóa/đổi tên entry theo điều kiện owner. Không cho phép thực thi file trên server.

| Thao tác | Điều kiện quyền đề xuất |
|---|---|
| Owner | Đầy đủ quyền trên tài nguyên mình sở hữu; vẫn kiểm quyền traversal ở cha của tài nguyên khi ở cây được chia sẻ |
| Private | Chỉ owner (ACL lưu cũ không hiệu lực hoặc xóa khi chuyển PRIVATE; chọn xóa để đơn giản) |
| Shared | Chỉ user có ACL phù hợp; không mặc định mọi người được đọc |
| Public | Mọi user đã login có read, DIR có read+traverse; không tự có write. Muốn cấp write dùng SHARED + ACL |
| LIST / CWD | LIST: r+x của DIR; CWD: x; lọc child theo quyền hiển thị |
| DOWNLOAD / SEARCH | r trên file + x qua cha; SEARCH không trả tên/path của tài nguyên không đọc được |
| UPLOAD / MKDIR | w+x ở thư mục đích; owner của tài nguyên mới là người tạo |
| RENAME / DELETE | Chỉ owner tài nguyên, đồng thời w+x ở cha. Xóa dir kiểm owner/quyền toàn subtree và BUSY |
| MOVE | Owner nguồn, w+x ở cha nguồn và đích; không move root/self/descendant; không đổi owner |
| COPY | r nguồn và quyền truy cập mọi descendant; w+x đích; bản copy owner là người copy, mặc định PRIVATE, không copy ACL |
| GRANT/REVOKE/SET_VISIBILITY | Chỉ owner; kiểm user tồn tại, quyền hợp lệ, không cấp quyền sở hữu |

**Chọn chính sách chia sẻ không kế thừa tự động** để giảm code và quyền bất ngờ. Với root riêng của mỗi user, Shared/Public view được phép dùng một resource chia sẻ trực tiếp làm điểm bắt đầu (mount logic, không list ancestor riêng tư), chỉ traversal bên trong subtree nếu mỗi cấp có quyền phù hợp. Nếu share cả folder thì UI có tùy chọn cấp ACL cho toàn subtree trong một lần (duyệt từng resource, chỉ owner của từng resource được cấp; lỗi thì rollback), không cần tính ACL inheritance động. Với direct share của file, view dùng đường dẫn hiển thị bắt đầu từ điểm chia sẻ, không tiết lộ tên cha private; khi thực hiện thao tác bên trong shared folder, kiểm toàn bộ cha từ mount đã xác thực đến resource. Chốt quy tắc này với GV nếu yêu cầu kiểm mọi cha theo kiểu Unix tuyệt đối; phương án thay thế là yêu cầu owner cấp x riêng cho từng cha trước khi share file. Không để client tùy ý khai mount: server tự kiểm có grant/public trực tiếp. Mọi handler dùng cùng `acl_can(user,id,action,...)`, không chỉ ẩn nút UI.

### 6.2. Tranh chấp tài nguyên (ghi chú trực tiếp của GV)

Giải pháp tối giản: bảng lock in-memory theo resource ID với reader count / writer flag; thêm reservation `(parent_id,name)` cho upload/copy chưa có resource ID. C server single event loop, thao tác acquire/release không cần mutex nếu chỉ loop sở hữu state. Cho phép nhiều reader download cùng file, từ chối delete/move/rename/overwrite khi đang đọc hoặc ghi (`BUSY`); copy nguồn được read-lock, đích reserve; delete/copy/move thư mục kiểm cả subtree, giữ lock tương ứng trong thời gian job. Upload chưa hoàn thành không hiện ở LIST/SEARCH. Khi disconnect, release đúng lock của kết nối và xóa .part. Không dùng `flock` làm thay ACL; không cần distributed lock. Nếu thêm thread server thì phải bảo vệ lock/DB và trả kết quả về loop; không nằm trong thiết kế chính.

## 7. Truyền file lớn và thư mục — Hoàng

### 7.1. Single file

```text
Client: UPLOAD_BEGIN(parent,name,size) -> Server: READY
Client: FILE_DATA (0..N frames) -> Server: ghi .part và cộng bytes
Client: FILE_END(size,sha256) -> Server: check size + hash, finalize, DONE(file_id)

Client: DOWNLOAD_BEGIN(id) -> Server: READY(name,size,sha256)
Server: FILE_DATA (theo writable capacity) -> Client: ghi .part/stream
Server: FILE_END(size,sha256) -> Client: check size/hash, finalize local file
```

Không ACK từng chunk: tránh RTT + query + open/close hàng triệu lần. File pointer mở một lần mỗi transfer; SHA-256 dùng EVP streaming của OpenSSL, không đọc nguyên file để hash. Sender cập nhật hash khi đọc, receiver khi ghi; zero-byte file không cần DATA, chỉ BEGIN/END với hash rỗng. Kiểm tổng size đã đăng ký, nhận dư/thiếu, lỗi `fread/fwrite/fclose`, disconnect; error cleanup ngay. Server kiểm quyền lúc begin; chính sách đơn giản: transfer đã được cấp quyền có thể hoàn thành, revoke mới có hiệu lực với transfer mới (nếu cần chặn ngay thì cancel transfer, thống nhất trước demo). Không hỗ trợ resume trong MVP; restart upload từ đầu. Download server giữ read lock đến khi frame END đã flush hoặc disconnect.

- Chunk đề xuất 64 KiB: 30 GB (30,000,000,000 bytes) khoảng 457,764 DATA frames thay vì 14,648,438 chunks 2 KiB. Base64 cũ tăng khoảng 33% payload; không cần mã hóa Base64 trong TCP. Không cam kết throughput theo lý thuyết.
- Build `-D_FILE_OFFSET_BITS=64`; dùng `uint64_t` counters, `off_t`, `fseeko/ftello` nếu seek; SQLite `sqlite3_bind_int64/column_int64`. Không dùng `int file_size`, không ép chunk offset sang int. Với 30 GiB (32,212,254,720 byte) còn lớn hơn 30 GB, có thể test 30 GiB nếu đủ disk.
- I/O: khi download writable và queue trống, đọc tối đa một chunk và enqueue; không mở file lại mỗi chunk; `select` vẫn phục vụ client khác. Upload có giới hạn buffer, không tích lũy toàn bộ file. Dùng `statvfs` kiểm tra dung lượng ở mức đơn giản; vẫn xử lý ENOSPC khi ghi. Tiến độ = bytes đã ghi/expected (upload) hoặc bytes đã stream/download (GUI ghi rõ giai đoạn). Không báo 100% success trước DONE/hash.

### 7.2. Folder transfer

Tách **truyền thư mục qua mạng** khỏi **COPY thư mục nội bộ server**. Cả hai tái sử dụng DFS nhưng mục đích khác.

1. Duyệt DFS client (C POSIX `opendir/readdir/stat` nếu dùng CLI; Web dùng DirectoryHandle), tạo manifest các entry `{relative_path,kind,size}`; gửi từng page, cha trước con, ghi cả thư mục rỗng. Giới hạn chiều sâu/số entry hợp lý và kiểm path không có `..`, absolute hoặc trùng tên. Không theo symlink trong MVP.
2. Server kiểm quyền thư mục đích, tạo cây metadata theo manifest; trả mapping folder/file parent IDs. Chỉ cho các connection cùng user truy cập batch. Tái sử dụng UPLOAD_BEGIN/FILE_DATA/END từng file, 2 worker song song trên 2 TCP connection; không gửi 2 stream file xen kẽ cùng socket.
3. Kết thúc batch báo số file/dir thành công/thất bại, kiểm tất cả manifest files đã hoàn thành. Tối giản: nếu lỗi, giữ các file đã DONE và báo batch partial + danh sách lỗi, dọn các .part; không báo toàn thư mục thành công. Cho retry file lỗi. Nếu GV yêu cầu all-or-nothing, thêm staging batch + publish transaction sau khi hoàn tất, không giả vờ đã có atomic toàn thư mục.
4. Download: `GET_MANIFEST` có paging, quyền kiểm từng entry, tái tạo thư mục rỗng phía client, file stream qua các socket. So sánh manifest và SHA-256 từng file. Không load file/folder vào RAM. Cây bị thay đổi lúc truyền: snapshot manifest, nếu resource bị đổi/xóa hoặc mất quyền trước begin thì báo partial; không âm thầm bỏ file.

### 7.3. Copy file/folder lớn trong server

Không thực hiện vòng `fread/fwrite` 30 GB nguyên khối trong handler như repo gốc. Dùng job state per-client: khi có copy job, mỗi vòng xử lý tối đa một chunk, select timeout ngắn khi có job (hoặc worker nếu thật sự cần). Copy directory giữ iterator/job danh sách entry và tiến dần; chỉ trả DONE khi hoàn tất, giữ lock nguồn/đích và cleanup blob/metadata đã tạo nếu copy thất bại. Giới hạn 1 copy job/connection, không cần scheduler phức tạp. Nếu thời gian thiếu, ưu tiên copy file thông thường vẫn phải đúng dữ liệu; không báo đạt copy folder/file lớn khi chưa kiểm.

## 8. Thư viện: cái gì dùng sẵn, cái gì tự viết

| Việc | Repo cũ | Chọn nhóm 6 |
|---|---|---|
| Socket/IO multiplexing | POSIX socket, select, fcntl | Giữ API hệ điều hành; tự viết event loop/parser (trọng tâm môn) |
| Truyền dòng | Buffer CRLF tự viết | Tự viết TLP nhỏ, `htonl/ntohl`, memcpy; không tự viết TCP |
| SQL | MySQL C API, SQL string/procedures | SQLite C API + bind; không tự viết database/escape |
| Password | OpenSSL SHA256 trực tiếp | OpenSSL `PKCS5_PBKDF2_HMAC` với SHA-256, salt `RAND_bytes`, iterations có cấu hình (ví dụ 600000, đo trên máy; giảm nếu làm server quá chậm và ghi lý do); `CRYPTO_memcmp` |
| File integrity | Chưa có kiểm hash end-to-end | OpenSSL EVP SHA-256; test `sha256sum` Linux; không tự viết SHA |
| Base64 | Client tự code, server helper | Bỏ hoàn toàn trong transfer binary |
| JSON | Parse token/chuỗi thủ công | cJSON (`cJSON_ParseWithLength`, builder) và Python `json`; không tự viết parser JSON |
| File/folder | stdio/stat, SQL, system rm | stdio/POSIX `mkdir`, `opendir`, `readdir`, `unlink`, `rmdir`, `rename`, `stat`; DFS/manifest nghiệp vụ tự viết; không gọi shell để xóa |
| Concurrent GUI transfer | CLI | Python `socket.sendall`, `struct`, `concurrent.futures`, Flask; browser native APIs |
| Web UI | CLI/popen file chooser | HTML/CSS/JS thuần, XHR/fetch; không cần React, Electron, microservice |

Dependency đề xuất Ubuntu: `sudo apt install build-essential pkg-config libsqlite3-dev libssl-dev libcjson-dev python3-venv`; `python -m pip install flask` trong venv. Makefile `CFLAGS += -std=c11 -Wall -Wextra -D_POSIX_C_SOURCE=200809L -D_FILE_OFFSET_BITS=64`, `pkg-config --cflags --libs sqlite3 openssl libcjson` (kiểm tên pkg-config trên máy), target `make`, `make clean`, `make test` nếu có. Không hardcode Homebrew. Không cần cài MySQL, JWT, Redis, ORM, cloud storage, WebSocket, TLS riêng hay Docker nếu không cần cho demo. Password hashing là yêu cầu đã đăng ký nên không thay bằng MD5/SHA256 không salt; đây là sử dụng thư viện đơn giản, không phải bài nghiên cứu bảo mật. Môi trường demo nội bộ, không triển khai Internet; TCP plaintext không phù hợp triển khai thật.

## 9. Cây source đề xuất — một repo, không chia folder theo từng thành viên

```text
file-server/
├── server/
│   ├── main.c                   # Hưng
│   ├── Makefile
│   ├── io/io_multiplexing.c/.h   # Hưng
│   ├── net/client.c/.h
│   ├── net/stream.c/.h
│   ├── protocol/frame.c/.h      # Hưng
│   ├── protocol/command.c/.h    # Hưng: dispatcher nhỏ
│   ├── database/db.c/.h
│   ├── database/schema.sql
│   ├── auth/auth.c/.h
│   ├── auth/hash.c/.h
│   ├── resources/resource.c/.h  # Hưng: CRUD/LIST/CWD/search
│   ├── resources/storage.c/.h   # API chung; Hưng/Hoàng chốt day 1
│   ├── resources/locks.c/.h     # Hưng; Hoàng gọi
│   ├── permissions/acl.c/.h     # Hoàng
│   ├── transfer/transfer.c/.h   # Hoàng
│   ├── transfer/manifest.c/.h   # Hoàng
│   └── utils/logger.c/.h        # Hưng
├── web/
│   ├── app.py                   # Hoàng: bridge Flask
│   ├── tcp_client.py            # Hoàng: TLP client chung cho test
│   ├── requirements.txt
│   └── static/{index.html,app.js,style.css}
├── tests/                       # Cả hai, Python unittest/CLI TCP
├── docs/{protocol.md,architecture.md,test_report.md}
├── README.md
└── .gitignore                    # db, storage, .part, binaries, venv
```

Không cần tách thành hàng chục service nhỏ. Có thể gộp storage/locks nếu code ít. Không tự cam kết số dòng, ưu tiên chức năng và tính dễ đọc. Cả hai dùng header/API chung từ ngày 1, không cùng chỉnh dispatcher; Hoàng đăng ký handler bằng hàm riêng, Hưng merge dispatcher. Dùng nhánh `feat/core-network-db`, `feat/resources`, `feat/acl-transfer-web`; merge nhỏ mỗi ngày qua PR vào `main`, không đợi đến cuối. Repo mới của nhóm, không chỉnh repo gốc.

### 9.1. Interface bàn giao tối thiểu

```c
// Tên minh họa; chốt chữ ký/ownership/error convention trong ngày 1.
int frame_enqueue(Client *c, uint8_t type, const void *payload, uint32_t len);
int resource_get(int64_t id, Resource *out);
int acl_can(int64_t user_id, int64_t resource_id, Action action);
int resource_reserve_name(int64_t parent, const char *name, int client_id);
int resource_commit_upload(/* owner, parent, name, key, size, sha256 */);
int lock_acquire(int64_t resource_id, LockMode mode, int client_id);
void transfer_on_frame(Client *c, const Frame *f);
void transfer_on_writable(Client *c);
void transfer_cleanup(Client *c);
void audit_log(int64_t user_id, const char *action, int64_t resource_id, const char *result);
```

Không truyền raw DB connection cho GUI. Mock `acl_can` chỉ dùng unit test (mặc định deny trong bản tích hợp), không mở quyền toàn bộ để demo. Contract DB/API frozen ngày 1, thay đổi phải báo trước cho người còn lại.

## 10. GUI tối giản — Hoàng

5 khu vực đủ yêu cầu: (1) Login/Register/Profile; (2) Explorer + My Files/Shared with Me/Public Files; (3) tìm kiếm có tên/path/owner và chọn tải; (4) form chia sẻ visibility/ACL theo username; (5) transfer progress/batch result. Explorer có nút tạo, rename/delete/copy/move, upload file/folder, download file/folder, breadcrumb/cwd. Ẩn nút không có quyền để UX tốt nhưng server vẫn bắt buộc check.

Bridge dùng API đơn giản như `/api/login`, `/api/resources`, `/api/search`, `/api/acl`, `/api/upload`, `/api/download/<id>`, `/api/progress/<job>`, `/api/logout`. Control JSON; upload raw request body đọc `request.stream` theo chunk, không gọi `request.get_data()` hoặc nạp 30 GB vào JS/Python; download Flask streaming generator, không đọc toàn bộ để trả response. Với browser, sử dụng File/Blob streaming hoặc XHR gửi file trực tiếp, progress query từ bridge, native download cho file lớn; không dùng `fetch(...).blob()` cho 30 GB. Để kiểm digest client khi tải lớn, ưu tiên CLI Python streaming hoặc Chromium File System Access API + thư viện hash incremental nếu cần kiểm trực tiếp trong Web; không dùng `crypto.subtle.digest()` trên buffer 30 GB. Bridge xác nhận hash trên TCP trước khi đánh dấu download thành công; HTTP có thể đã gửi một phần nếu lỗi giữa stream, UI báo thất bại/cleanup file tạm khi dùng writer.

Folder Web: Chromium localhost (secure context) `showDirectoryPicker()` để DFS cả thư mục rỗng, `FileSystemDirectoryHandle` để tạo cây download và ghi file theo stream; kiểm hỗ trợ trước. `webkitdirectory` đơn thuần có thể bỏ thư mục rỗng, không được coi là đủ nghiệm thu; CLI folder test làm fallback nếu trình duyệt không hỗ trợ. Tránh nén ZIP tự viết; nếu dùng ZIP fallback cần thư viện streaming ZIP64 và vẫn giữ protocol manifest trên TCP. Không cam kết đa trình duyệt trong 10 ngày. Web bridge dùng HTTP session ID riêng (thư viện sinh random), cookie HttpOnly, lưu pool sockets server-side, cleanup logout/idle; không giữ password.

## 11. Kế hoạch 10 ngày (03–12/12/2026 nếu bắt đầu hôm nay)

Lịch tính ngày 1 là 03/12; dịch cả lịch nếu nhóm bắt đầu khác ngày. Hưng có 8 đầu việc sheet, Hoàng 4 tính năng chính + GUI; không đổi phân công chính thức. Bố trí song song và dùng ngày 8–10 cho test, sửa lỗi, báo cáo. Hoàng làm ACL trước transfer vì Hưng cần ACL cho CRUD. Hưng hỗ trợ test load, API bridge/network; Hoàng vẫn chủ trì GUI.

| Ngày | Hưng | Hoàng | Đầu ra / cổng nghiệm thu cuối ngày |
|---|---|---|---|
| 1 — 03/12 | Đọc repo, tạo repo mới; chốt protocol TLP, schema, resource API, build Linux, core select | Chốt ACL table/rules, storage/lock/transfer contract; dựng skeleton Web và TCP client | `protocol.md`, schema, Makefile build, header API thống nhất, xác nhận GV về multi-thread/Web nếu cần; 2 client connect. |
| 2 — 04/12 | Frame parser, queue/flush, client lifecycle, SQLite init, REGISTER/LOGIN/LOGOUT + profile cơ bản | ACL module + seed A/B/C; TCP client encode/decode, skeleton bridge login | TLP split/coalesce/partial send pass; register/login/logout test; ACL unit test. |
| 3 — 05/12 | Resource model, root, LIST/CWD/MKDIR/RENAME; storage/locks/reservation API | UPLOAD_BEGIN/DATA/END, .part, hash, counters 64 bit, cleanup; gắn ACL | A upload file binary nhỏ + empty, B bị từ chối; explorer list file chỉ sau DONE. |
| 4 — 06/12 | DELETE/MOVE + cycle/busy, COPY file cơ bản; audit log | DOWNLOAD streaming + checksum + progress, 2 socket đồng thời | Upload/download 0 byte, random binary, >2 GiB; file đang đọc DELETE -> BUSY; client khác vẫn LIST. |
| 5 — 07/12 | Recursive CRUD/copy folder, paging search, Shared/Public list API; log đủ hành động | Folder DFS manifest upload/download + empty dir, pool 2 file song song | Toàn bộ core TCP functions chạy qua test client; cây giống nhau sau tải, file hash đúng. |
| 6 — 08/12 | Fix tích hợp ACL cho mọi CRUD/search, transaction/rollback, lỗi DB/file | Web explorer/auth/search/CRUD/share; kết nối API streaming và progress | Browser A/B login, My/Shared/Public, CRUD, upload/download demo file nhỏ. |
| 7 — 09/12 | Test multi-client, split frames, slow reader, malformed frames; sửa core | Folder GUI, progress, bridge streaming; chạy test 30 GB và đo RAM/disk | Feature freeze; demo đầy đủ lần 1; bắt đầu/hoàn thành transfer 30 GB nếu máy đủ tốc độ/ổ đĩa. |
| 8 — 10/12 | Test race/ACL/cycle/log; hỗ trợ test 30 GB, sửa P0 | Hoàn thành test 30 GB 2 chiều, hash/size/progress, disconnect cleanup, fix Web | Báo cáo test có log bằng chứng; không còn P0 đã biết; test lại khi có fix. |
| 9 — 11/12 | README, protocol, sơ đồ, test report, clean build Linux | Hoàn thiện GUI, demo script, video/screenshot bằng chứng nếu cần | Clone sạch repo mới, build/run theo README; rehearsal 2 người. |
| 10 — 12/12 | Regression, chốt docs & đóng gói | Regression browser/folder/ACL; hỗ trợ demo | Tag release, checklist req, kết quả thật, biết rõ phần chưa đạt; không thêm tính năng mới. |

**Đường găng:** frame + DB + ACL contract (ngày 1–2) → resource/lock + upload (3) → download (4) → folder/search/CRUD (5) → GUI (6–7) → 30 GB + regression (7–10). Hưng và Hoàng không cần chờ nhau hoàn toàn: Hoàng viết TCP client/ACL/transfer unit test theo header ngay ngày 1, GUI dùng mock response rồi gắn bridge; Hưng dùng fixture/ACL thật ngay ngày 2. Không trì hoãn integration đến ngày 7.

## 12. Kiểm thử và tiêu chí nghiệm thu

| ID | Kịch bản | Pass khi | Người |
|---|---|---|---|
| T01 | Gửi header từng byte, payload từng phần, ghép 2 frames | Không mất/nhầm dữ liệu, đúng response; client nhận đủ | Hưng |
| T02 | 3–10 TCP client đồng thời, một slow reader; connect/close nhiều lần | Client khác vẫn nhận LIST/LOGIN, không spin/crash, queue bounded; ghi RTT thực tế | Hưng |
| T03 | Register duplicate/invalid, password sai, logout, reconnect chưa login, profile update | Đúng lỗi; DB có salt/hash, restart giữ account; session reset | Hưng |
| T04 | Upload/download binary chứa NUL, CRLF, 0 byte, tên có dấu cách/Unicode, chunk cuối lẻ | Byte count/hash khớp, tên hợp lệ giữ được, không Base64 | Hoàng |
| T05 | Upload/download >2 GiB, 30 GB | File thật có size/hash đúng cả 2 chiều, RAM không tăng theo file, thời gian & throughput được ghi | Hoàng + Hưng |
| T06 | Ngắt TCP giữa upload/download, chunk thừa/thiếu, hash sai, hết disk (giả lập) | Không báo DONE, không hiện file upload hỏng, .part/lock dọn, client khác chạy | Hoàng |
| T07 | Cây nhiều cấp, thư mục rỗng, nhiều file + 2 worker, một file lỗi | Manifest/hash khớp khi success; lỗi batch báo partial rõ ràng, không mất âm thầm | Hoàng |
| T08 | CRUD file & dir, duplicate, copy độc lập, move vào self/descendant, delete root | Đúng data/metadata, source không bị mất, trả lỗi đúng | Hưng |
| T09 | A tải file, B (có quyền phù hợp) hoặc A socket khác thử xóa/move; 2 upload trùng đích | BUSY/CONFLICT; sau transfer thao tác thành công; file không hỏng | Cả hai |
| T10 | A owner, B shared r hoặc rwx, C không được cấp; private/public, grant/revoke, parent x | Direct ID/download/search/list/CRUD không bypass; user sai bị FORBIDDEN | Hoàng + Hưng |
| T11 | Search tên trùng nhiều owner, paging, ký tự đặc biệt, đường dẫn | Chỉ trả kết quả được quyền, đúng id/path/owner; chọn download đúng | Hưng |
| T12 | Audit login success/fail, CRUD, search, transfer lỗi, ACL; restart | Có time/user/action/resource/result, không lộ password/token/file payload | Hưng |
| T13 | GUI 2 phiên browser và upload/download file/folder | Tất cả chức năng đăng ký thao tác được, progress/kết quả đúng, không block GUI | Hoàng |
| T14 | Clone sạch trên Linux; build warnings, test AddressSanitizer/UBSan nếu được | README đủ, không phụ thuộc máy tác giả; không lỗi sanitizer trong case nhỏ | Cả hai |

### 12.1. Test 30 GB thực sự

Dành tối thiểu một máy Linux/WSL có đủ ổ đĩa; nguồn + bản upload server + bản download có thể cần trên 90 GB dung lượng, cộng overhead và bản copy. Kiểm `df -h` trước. Có thể tách client/server ở máy khác hoặc xóa file thử không cần thiết sau test. Ví dụ tạo file 30 GiB dữ liệu ngẫu nhiên (không sparse; lưu ý thời gian/ổ đĩa):

```bash
# Trên máy test, thư mục riêng. Chỉ chạy khi đã kiểm tra dung lượng.
dd if=/dev/urandom of=test30g.bin bs=1M count=30720 status=progress
stat -c '%s' test30g.bin
sha256sum test30g.bin
# Dùng client test của nhóm để upload và download; ghi time/throughput.
# So sánh hash file nguồn, blob server (chỉ test admin local) và file tải về.
sha256sum downloaded30g.bin
ps -o pid,rss,etime,cmd -p <server_pid>
```

30 GiB = 32,212,254,720 bytes, vượt 30 GB thập phân nên đạt ngưỡng dung lượng nếu truyền đầy đủ. Test cả ranh giới 2 GiB trước để bắt overflow. Đo peak RSS cả C server và bridge, log bytes đầu/cuối và thời gian; không dùng thời gian giả định để kết luận hiệu năng. Khi 30 GB truyền, client khác thực hiện LIST/SEARCH; ghi RTT mẫu để chứng minh server vẫn phục vụ. Nếu ổ đĩa/thời gian không đủ, ghi rõ chưa kiểm được 30 GB, không đánh dấu pass. Không cần test 30 GB qua mọi thao tác CRUD, nhưng upload/download phải kiểm đúng yêu cầu.

## 13. Phạm vi không làm và điều kiện hoàn thành

**Không làm trước ngày 10:** group/invite/admin theo repo cũ; JWT/token DB trên TCP; mã hóa file end-to-end/TLS tự viết; dedup/versioning/resume/quota phức tạp; đồng bộ cloud; full-text search engine; preview; phân quyền role hierarchy/deny/ACL inheritance động; server phân tán; tự viết hash/Base64/JSON; hỗ trợ mọi browser. Các tính năng này không nằm trong sheet nhóm 6 hoặc vượt mục tiêu cơ bản. Không cắt các yêu cầu đã đăng ký như folder rỗng, 30 GB, ACL, CRUD, audit, Web GUI hoặc nonblocking server để lấy thời gian làm phần nâng cao.

**Definition of Done:** 13 hàng tính năng được demo/đối chiếu T01–T14; 30 GB có bằng chứng; source build từ clone sạch Linux, có hướng dẫn; protocol có quyền và lỗi; các quyết định ACL/lock rõ; 2 người dùng A/B và user C để thử deny; không bỏ qua lỗi transfer; báo cáo phần nào chưa đạt (nếu có). Ghi rõ phần code tham khảo và phần do nhóm tự thực hiện.

**Rủi ro chính:** 30 GB và disk space, bridge streaming/empty folder browser, ACL parent semantics, module copy/delete filesystem và DB. Nếu cần giảm độ phức tạp, giảm giao diện trang trí, bỏ tính năng ngoài sheet, giảm số worker/giới hạn client phù hợp — không giảm tính đúng đắn các tính năng đã đăng ký. 10 ngày khả thi có điều kiện nếu giữ hợp đồng ngày 1 và chạy integration liên tục; không thể bảo đảm trước khi build/test.

## 14. Nguồn để đối chiếu

- [GitHub repo gốc](https://github.com/MaiMinhQuan/IT4062-file-sharing), [cây master](https://github.com/MaiMinhQuan/IT4062-file-sharing/tree/master), [README](https://github.com/MaiMinhQuan/IT4062-file-sharing/blob/master/README.md).
- [IO loop](https://github.com/MaiMinhQuan/IT4062-file-sharing/blob/master/server/io/io_multiplexing.c), [stream](https://github.com/MaiMinhQuan/IT4062-file-sharing/blob/master/server/net/stream.c), [client state](https://github.com/MaiMinhQuan/IT4062-file-sharing/blob/master/server/net/client.h).
- [Dispatcher/CRUD/transfer](https://github.com/MaiMinhQuan/IT4062-file-sharing/blob/master/server/protocol/command.c), [CLI](https://github.com/MaiMinhQuan/IT4062-file-sharing/blob/master/server/client.c), [schema MySQL](https://github.com/MaiMinhQuan/IT4062-file-sharing/blob/master/server/database/schema.sql), [auth](https://github.com/MaiMinhQuan/IT4062-file-sharing/blob/master/server/auth/auth.c), [hash](https://github.com/MaiMinhQuan/IT4062-file-sharing/blob/master/server/auth/hash.c), [token](https://github.com/MaiMinhQuan/IT4062-file-sharing/blob/master/server/auth/token.c), [Makefile](https://github.com/MaiMinhQuan/IT4062-file-sharing/blob/master/server/Makefile).
- [SharePoint — bảng tính năng nhóm 6](https://husteduvn-my.sharepoint.com/:x:/g/personal/khanh_nguyenquoc_hust_edu_vn/IQAX-Jhg2Ow6Q5pss-9XWvyTAcNMUMeDmdgWwyW6rajfDe8?e=rcwuhk).
- Tài liệu môn trong `OneDrive_1_2-12-2026.zip`: Lec04.ElementarySocketsProgramming, Lec05.ConcurentServer, Lec06.IOMultiplexing, Lec07.AdvancedIO (đã đối chiếu các chủ đề socket, thread, select/poll, fcntl).

**Ghi chú:** đây là tài liệu phân tích/kế hoạch, không phải implementation. Không có thay đổi nào lên repo GitHub hoặc bảng SharePoint. Các thiết kế TLP cụ thể, SQLite schema, ACL semantics, Flask bridge, giới hạn client, chunk và lịch theo ngày là đề xuất kỹ thuật để hai thành viên thống nhất, không phải yêu cầu bổ sung từ GV.
