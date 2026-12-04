#ifndef STORAGE_H
#define STORAGE_H
#include <stdio.h>
#include <stddef.h>
#include "../protocol/types.h"
/* Tạo temp; ghi path vào buffer capacity, FILE* do caller đóng; trả Result. */
Result storage_make_temp(char *path,size_t capacity,FILE **out);
/* Chuyển temp_path sang blob theo key server tạo; trả Result, chuỗi mượn. */
Result storage_commit_temp(const char *temp_path,const char *storage_key);
/* Xóa blob theo key mượn; trả Result. Không nhận path do client cung cấp. */
Result storage_remove_blob(const char *storage_key);
#endif
