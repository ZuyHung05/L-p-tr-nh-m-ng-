# Quy tắc dự án
- Ưu tiên hàm, thư viện và lệnh có sẵn: POSIX, cJSON, SQLite, OpenSSL, Python standard library. Chỉ tự viết phần kết nối và nghiệp vụ cần thiết.
- Ưu tiên hoàn thành chức năng môn học; chưa làm bảo mật nâng cao hoặc abstraction không cần thiết. Xử lý lỗi I/O và giới hạn buffer để chức năng chạy đúng.
- Comment tiếng Việt ở đầu mỗi hàm: chức năng, đầu vào, đầu ra/mã lỗi; ghi ownership khi liên quan. Trong hàm comment từng bước lớn; giải thích kỹ phần khó, không diễn giải lại từng câu lệnh đơn giản.
- Mục tiêu build/runtime: Linux/WSL. Không đánh dấu nghiệm thu Linux bằng kết quả macOS.

## Mức chi tiết comment
- Header hàm phải nêu ý nghĩa tham số, điều kiện gọi, tất cả nhánh trả về và ownership/tác dụng phụ có liên quan. Không chỉ lặp lại tên hàm.
- Với parser/queue/event loop, giải thích vì sao phải giữ phần dư, dùng memmove, cập nhật offset, chờ EAGAIN và dừng đọc khi queue thiếu chỗ. Comment phải giúp người mới lần theo luồng; không gọi hàm chưa implement là tính năng đã chạy.
