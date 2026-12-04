#include "command.h"
#include "../net/stream.h"
#include "../auth/auth.h"
#include <cjson/cJSON.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

/*
 * Chức năng: đổi mã Result nội bộ thành mã lỗi gửi qua protocol.
 * Đầu vào: r là kết quả từ dispatcher/auth.
 * Đầu ra: con trỏ tới chuỗi hằng, caller không được free.
 */
static const char *code_name(Result r) {
    switch (r) {
    case RESULT_OK: return "OK";
    case BAD_REQUEST: return "BAD_REQUEST";
    case UNAUTHENTICATED: return "UNAUTHENTICATED";
    case FORBIDDEN: return "FORBIDDEN";
    case NOT_FOUND: return "NOT_FOUND";
    case CONFLICT: return "CONFLICT";
    case BUSY: return "BUSY";
    case INVALID_STATE: return "INVALID_STATE";
    case TOO_LARGE: return "TOO_LARGE";
    case IO_ERROR: return "IO_ERROR";
    case INTEGRITY_ERROR: return "INTEGRITY_ERROR";
    default: return "INTERNAL_ERROR";
    }
}

/*
 * Chức năng: chuyển Profile thành JSON chỉ chứa thông tin công khai.
 * Đầu vào: p mượn từ caller, đã được auth điền đủ.
 * Đầu ra: object cJSON thuộc caller, hoặc NULL nếu hết bộ nhớ.
 * Khi tạo dở mà lỗi, hàm tự xóa object và các field đã thêm.
 */
static cJSON *profile_json(const Profile *p) {
    cJSON *data = cJSON_CreateObject();
    if (data == NULL) {
        return NULL;
    }
    if (cJSON_AddNumberToObject(data, "id", (double)p->id) == NULL ||
        cJSON_AddNumberToObject(data, "root_id", (double)p->root_id) == NULL ||
        cJSON_AddStringToObject(data, "username", p->username) == NULL ||
        cJSON_AddStringToObject(data, "display_name", p->display_name) == NULL) {
        cJSON_Delete(data);
        return NULL;
    }
    return data;
}

/*
 * Chức năng: kiểm kiểu, độ dài và tập ký tự của một trường auth.
 * Đầu vào: item mượn từ cây JSON; kind 0=username, 1=password,
 * 2=display_name. Đầu ra: 1 hợp lệ, 0 sai; không sửa item.
 */
static int valid_string(const cJSON *item, int kind) {
    if (!cJSON_IsString(item) || item->valuestring == NULL) {
        return 0;
    }
    size_t length = strlen(item->valuestring);
    if (kind == 0) {
        if (length < 3 || length > 32) {
            return 0;
        }
        for (size_t i = 0; i < length; ++i) {
            char ch = item->valuestring[i];
            int letter = (ch >= 'a' && ch <= 'z') ||
                         (ch >= 'A' && ch <= 'Z');
            int digit = ch >= '0' && ch <= '9';
            if (!letter && !digit && ch != '_') {
                return 0;
            }
        }
    } else if (kind == 1) {
        if (length < 8 || length > 128) {
            return 0;
        }
    } else if (length > 100) {
        return 0;
    }
    return 1;
}

/*
 * Chức năng: tìm escape NUL trong payload JSON trước khi cJSON decode.
 * Đầu vào: text gồm length byte thuộc caller.
 * Đầu ra: 1 nếu có \\u0000, 0 nếu không; không sửa text.
 * cJSON lưu chuỗi C không kèm độ dài, nên NUL bên trong field không an toàn.
 */
static int has_nul_escape(const char *text, size_t length) {
    for (size_t i = 0; i + 5 < length; ++i) {
        if (text[i] == '\\' &&
            tolower((unsigned char)text[i + 1]) == 'u' &&
            text[i + 2] == '0' && text[i + 3] == '0' &&
            text[i + 4] == '0' && text[i + 5] == '0') {
            return 1;
        }
    }
    return 0;
}

/*
 * Chức năng: tạo JSON RESPONSE và xếp frame vào send queue của client.
 * Đầu vào: c là client, r là mã kết quả; hàm nhận ownership của data.
 * Đầu ra: 0 nếu queue đã copy response, -1 nếu cấp phát/queue lỗi.
 * Hàm không gửi trực tiếp; data và JSON tạm đều được giải phóng.
 */
static int respond(Client *c, Result r, cJSON *data) {
    cJSON *body = cJSON_CreateObject();
    if (body == NULL) {
        cJSON_Delete(data);
        return -1;
    }

    int built = 1;
    if (cJSON_AddBoolToObject(body, "ok", r == RESULT_OK) == NULL ||
        cJSON_AddStringToObject(body, "code", code_name(r)) == NULL) {
        built = 0;
    }
    if (r == RESULT_OK) {
        if (data == NULL) {
            data = cJSON_CreateObject();
        }
        if (data == NULL || !cJSON_AddItemToObject(body, "data", data)) {
            built = 0;
        } else {
            /* Thành công: body sở hữu data và sẽ xóa nó cùng body. */
            data = NULL;
        }
    } else if (cJSON_AddStringToObject(body, "message", code_name(r)) == NULL) {
        built = 0;
    }
    cJSON_Delete(data);

    char *json = NULL;
    if (built) {
        json = cJSON_PrintUnformatted(body);
    }
    cJSON_Delete(body);
    if (json == NULL) {
        return -1;
    }

    size_t length = strlen(json);
    int queued = -1;
    if (length <= CONTROL_MAX) {
        queued = frame_enqueue(c, RESPONSE, json, (uint32_t)length);
    }
    free(json);
    return queued;
}

/*
 * Chức năng: xử lý PING và các lệnh auth/profile đã hỗ trợ.
 * Đầu vào: c là session socket, cmd/args mượn từ cây JSON;
 * data là nơi trả object thành công và chuyển ownership cho caller.
 * Đầu ra: Result; LOGIN/LOGOUT thành công thay đổi trạng thái c.
 * Lệnh chưa có handler trả BAD_REQUEST, không gọi API chưa implement.
 */
static Result dispatch_auth(Client *c, const char *cmd, const cJSON *args,
                            cJSON **data) {
    if (strcmp(cmd, "PING") == 0) {
        cJSON *pong = cJSON_CreateObject();
        if (pong == NULL) {
            return INTERNAL_ERROR;
        }
        if (cJSON_AddStringToObject(pong, "message", "PONG") == NULL) {
            cJSON_Delete(pong);
            return INTERNAL_ERROR;
        }
        *data = pong;
        return RESULT_OK;
    }

    if (strcmp(cmd, "REGISTER") == 0 || strcmp(cmd, "LOGIN") == 0) {
        if (c->authenticated) {
            return INVALID_STATE;
        }
        const cJSON *user = cJSON_GetObjectItemCaseSensitive(args, "username");
        const cJSON *password = cJSON_GetObjectItemCaseSensitive(args, "password");
        if (!valid_string(user, 0) || !valid_string(password, 1)) {
            return BAD_REQUEST;
        }

        Profile profile;
        Result result;
        if (strcmp(cmd, "REGISTER") == 0) {
            result = auth_register(user->valuestring, password->valuestring,
                                   &profile);
        } else {
            result = auth_login(user->valuestring, password->valuestring,
                                &profile);
        }
        if (result != RESULT_OK) {
            return result;
        }
        *data = profile_json(&profile);
        if (*data == NULL) {
            return INTERNAL_ERROR;
        }
        if (strcmp(cmd, "LOGIN") == 0) {
            c->authenticated = 1;
            c->user_id = profile.id;
            c->cwd_id = profile.root_id;
        }
        return RESULT_OK;
    }

    if (strcmp(cmd, "LOGOUT") != 0 &&
        strcmp(cmd, "GET_PROFILE") != 0 &&
        strcmp(cmd, "UPDATE_PROFILE") != 0) {
        return BAD_REQUEST;
    }
    if (!c->authenticated) {
        return UNAUTHENTICATED;
    }
    if (strcmp(cmd, "LOGOUT") == 0) {
        c->authenticated = 0;
        c->user_id = 0;
        c->cwd_id = 0;
        return RESULT_OK;
    }

    Profile profile;
    Result result;
    if (strcmp(cmd, "GET_PROFILE") == 0) {
        result = auth_profile(c->user_id, &profile);
    } else {
        const cJSON *name = cJSON_GetObjectItemCaseSensitive(args,
                                                              "display_name");
        if (!valid_string(name, 2)) {
            return BAD_REQUEST;
        }
        result = auth_update_profile(c->user_id, name->valuestring, &profile);
    }
    if (result != RESULT_OK) {
        return result;
    }
    *data = profile_json(&profile);
    if (*data == NULL) {
        return INTERNAL_ERROR;
    }
    return RESULT_OK;
}

/*
 * Chức năng: nhận một frame đã parse, thực hiện lệnh và enqueue RESPONSE.
 * Đầu vào: c là client, f mượn payload từ recv buffer còn hiệu lực.
 * Đầu ra: 0 khi response đã copy; -1 nếu frame sai chiều hoặc queue lỗi.
 * Cây JSON tạm được xóa trước khi trả; không giữ con trỏ vào recv buffer.
 */
int command_dispatch(Client *c, const Frame *f) {
    if (f->type == RESPONSE) {
        return -1;
    }
    if (f->type != REQUEST) {
        return respond(c, INVALID_STATE, NULL);
    }

    /* Payload không có NUL kết thúc; copy thêm một byte trước khi parse JSON. */
    char text[CONTROL_MAX + 1];
    memcpy(text, f->payload, f->len);
    text[f->len] = '\0';
    const char *end = NULL;
    cJSON *json = cJSON_ParseWithLengthOpts(text, f->len + 1, &end, 1);
    Result result = BAD_REQUEST;
    cJSON *data = NULL;

    if (json != NULL && !has_nul_escape(text, f->len) &&
        end == text + f->len && cJSON_IsObject(json)) {
        const cJSON *cmd = cJSON_GetObjectItemCaseSensitive(json, "cmd");
        const cJSON *args = cJSON_GetObjectItemCaseSensitive(json, "args");
        if (cJSON_IsString(cmd) && cJSON_IsObject(args)) {
            result = dispatch_auth(c, cmd->valuestring, args, &data);
        }
    }
    cJSON_Delete(json);
    return respond(c, result, data);
}
