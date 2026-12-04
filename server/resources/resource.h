#ifndef RESOURCE_H
#define RESOURCE_H
#include "../protocol/types.h"
/* Tra cứu id; ghi bản sao vào out, trả Result. ID 0 nghĩa chưa có/NULL. */
Result resource_get(int64_t id, Resource *out);
/* Reserve tên tại parent cho client_id; trả OK/CONFLICT hoặc lỗi. */
Result resource_reserve_name(int64_t parent_id,const char *name,int client_id);
/* Commit metadata từ input mượn; trả Result và ID mới vào resource_id khi OK. */
Result resource_commit_upload(const UploadCommit *input,int64_t *resource_id);
#endif
