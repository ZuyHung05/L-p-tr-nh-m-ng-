#include "frame.h"
#include <arpa/inet.h>
#include <string.h>
/*
 * Chức năng: ghi header TLP vào đúng 5 byte theo wire format.
 * Đầu vào: out có ít nhất 5 byte; type và len đã được bên gọi kiểm tra.
 * Đầu ra: không trả giá trị; out[0]=type, out[1..4]=len theo network byte order.
 * Không copy struct vì compiler có thể chèn padding giữa các trường.
 */
void frame_header(uint8_t out[5], uint8_t type, uint32_t len) {
    /* Các máy thống nhất big-endian trên mạng dù byte order CPU khác nhau. */
    uint32_t wire = htonl(len); // Chuyển độ dài sang thứ tự byte mạng
    out[0] = type;
    memcpy(out + 1, &wire, 4);
}
/*
 * Chức năng: xem frame đầu buffer, không sửa hay dịch chuyển dữ liệu nhận.
 * Đầu vào: buf chứa len byte thực nhận; out và consumed là con trỏ hợp lệ.
 * Đầu ra: INCOMPLETE khi thiếu byte, INVALID khi header sai, READY khi đủ frame.
 * Chỉ READY mới ghi out và consumed=5+payload_len; các nhánh khác consumed=0.
 * out->payload mượn buf, không free và không dùng sau khi recv buffer bị memmove.
 */
FrameParseResult frame_peek(const uint8_t *buf, size_t len, Frame *out, size_t *consumed) {
    *consumed = 0;
    if (len < HEADER_SIZE) return FRAME_INCOMPLETE;
    /* Đọc bằng memcpy để không ép con trỏ có thể lệch alignment sang uint32_t*. */
    uint32_t wire;
    memcpy(&wire, buf + 1, 4);
    uint32_t size = ntohl(wire); // chuyển số từ thứ tự byte mạng về thứ tự byte của máy hiện tại
    /* Kiểm tra header trước khi chờ payload để tránh giữ frame quá lớn. */
    // Kiểm tra loại frame có nằm trong khoảng cho phép không
    if (buf[0] < REQUEST || buf[0] > FILE_END) {
        return FRAME_INVALID;
    }

    // Chọn kích thước tối đa dựa trên loại frame
    uint32_t max_size;

    if (buf[0] == FILE_DATA) {
        max_size = DATA_MAX;
    } else {
        max_size = CONTROL_MAX;
    }

    // Kiểm tra payload có vượt kích thước cho phép không
    if (size > max_size) {
        return FRAME_INVALID;
    }

    /* TCP có thể mới giao một phần payload: giữ buffer và chờ recv tiếp. */
    if (len < HEADER_SIZE + size) return FRAME_INCOMPLETE;
    *out = (Frame){buf[0], size, buf + HEADER_SIZE}; // buf + HEADER_SIZE: Vị trí bắt đầu payload trong buf
    *consumed = HEADER_SIZE + size; // tổng số byte thuộc frame đầu tiên
    return FRAME_READY;
}
