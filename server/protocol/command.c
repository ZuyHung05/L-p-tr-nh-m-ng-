#include "command.h"
#include "../net/stream.h"
#include <cjson/cJSON.h>
#include <string.h>
/*
 * Chức năng: kiểm tra chiều frame và xử lý lệnh ngày 1 (PING).
 * Đầu vào: c là client nhận; f đã qua frame_peek, payload còn hiệu lực.
 * Đầu ra: 0 nếu response đã copy vào send queue; -1 nếu phải đóng kết nối.
 * Không send trực tiếp và không giữ payload. cJSON được giải phóng trong hàm.
 * DATA/END chưa có transfer trả INVALID_STATE; REQUEST sai trả BAD_REQUEST.
 */
int command_dispatch(Client *c,const Frame *f) {
    /* RESPONSE chỉ đi từ server sang client; không dispatch response ngược chiều. */
    if(f->type==RESPONSE) return -1;
    const char *reply="{\"ok\":false,\"code\":\"INVALID_STATE\",\"message\":\"No active transfer\"}";
    if(f->type==REQUEST) {
        reply="{\"ok\":false,\"code\":\"BAD_REQUEST\",\"message\":\"Invalid or unsupported request\"}";
        /* Tạo chuỗi riêng có NUL vì payload TLP không bắt buộc có terminator.
         * ParseWithLengthOpts dùng thư viện cJSON; require_null_terminated=1 và
         * kiểm end giúp từ chối document có rác/terminator sớm trong payload. */
        char text[CONTROL_MAX+1];
        memcpy(text,f->payload,f->len); text[f->len]='\0';
        const char *end=NULL;
        cJSON *json=cJSON_ParseWithLengthOpts(text,f->len+1,&end,1);
        if(json && end==text+f->len && cJSON_IsObject(json)) {
            cJSON *cmd=cJSON_GetObjectItemCaseSensitive(json,"cmd");
            cJSON *args=cJSON_GetObjectItemCaseSensitive(json,"args");
            if(cJSON_IsString(cmd) && strcmp(cmd->valuestring,"PING")==0 && cJSON_IsObject(args))
                reply="{\"ok\":true,\"code\":\"OK\",\"data\":{\"message\":\"PONG\"}}";
        }
        /* JSON tree thuộc cJSON; phải dọn cả khi object không có cmd/args hợp lệ. */
        cJSON_Delete(json);
    }
    /* reply hiện là JSON literal cố định; enqueue copy nên không giữ con trỏ caller. */
    return frame_enqueue(c,RESPONSE,reply,(uint32_t)strlen(reply));
}
