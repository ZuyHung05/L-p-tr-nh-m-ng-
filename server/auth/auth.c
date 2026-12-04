#include "auth.h"
#include "hash.h"
#include "../database/db.h"
#include <string.h>
#include <openssl/crypto.h>

/* Đọc profile và root từ DB bằng ID; stmt thuộc hàm và luôn finalize.
 * Chỉ ghi out khi đủ user/root, trả OK, NOT_FOUND hoặc IO_ERROR. */
Result auth_profile(int64_t user_id,Profile *out) {
    sqlite3_stmt *s=NULL;
    const char *sql="SELECT u.id,u.username,u.display_name,r.id FROM users u JOIN resources r ON r.owner_id=u.id AND r.parent_id IS NULL WHERE u.id=?";
    if(sqlite3_prepare_v2(db_handle(),sql,-1,&s,NULL)!=SQLITE_OK) return IO_ERROR;
    sqlite3_bind_int64(s,1,user_id);
    int step=sqlite3_step(s);
    Result result=step==SQLITE_DONE?NOT_FOUND:IO_ERROR;
    if(step==SQLITE_ROW) {
        const unsigned char *name=sqlite3_column_text(s,1), *display=sqlite3_column_text(s,2);
        if(name && display && strlen((const char *)name)<sizeof(out->username) && strlen((const char *)display)<sizeof(out->display_name)) {
            Profile value={0};
            value.id=sqlite3_column_int64(s,0);
            value.root_id=sqlite3_column_int64(s,3);
            strcpy(value.username,(const char *)name);
            strcpy(value.display_name,(const char *)display);
            *out=value; result=RESULT_OK;
        }
    }
    sqlite3_finalize(s);
    return result;
}

/* Tạo user và root riêng cùng transaction; password mượn, không lưu plaintext.
 * Trả OK/CONFLICT/IO_ERROR; rollback cả user nếu tạo root hoặc đọc profile lỗi. */
Result auth_register(const char *username,const char *password,Profile *out) {
    uint8_t salt[SALT_LEN],hash[HASH_LEN];
    if(password_create(password,strlen(password),salt,hash)<0) return INTERNAL_ERROR;
    sqlite3 *db=db_handle();
    if(sqlite3_exec(db,"BEGIN IMMEDIATE",NULL,NULL,NULL)!=SQLITE_OK) { OPENSSL_cleanse(hash,sizeof(hash)); return IO_ERROR; }
    sqlite3_stmt *s=NULL;
    Result result=IO_ERROR;
    if(sqlite3_prepare_v2(db,"INSERT INTO users(username,salt,password_hash,iterations) VALUES(?,?,?,?)",-1,&s,NULL)!=SQLITE_OK) goto done;
    sqlite3_bind_text(s,1,username,-1,SQLITE_TRANSIENT);
    sqlite3_bind_blob(s,2,salt,SALT_LEN,SQLITE_TRANSIENT);
    sqlite3_bind_blob(s,3,hash,HASH_LEN,SQLITE_TRANSIENT);
    sqlite3_bind_int(s,4,HASH_ITERATIONS);
    int step=sqlite3_step(s);
    if(step!=SQLITE_DONE) { result=sqlite3_errcode(db)==SQLITE_CONSTRAINT?CONFLICT:IO_ERROR; goto done; }
    int64_t id=sqlite3_last_insert_rowid(db);
    sqlite3_finalize(s); s=NULL;
    if(sqlite3_prepare_v2(db,"INSERT INTO resources(owner_id,parent_id,name,kind,visibility) VALUES(?,NULL,'root','DIR','PRIVATE')",-1,&s,NULL)!=SQLITE_OK) goto done;
    sqlite3_bind_int64(s,1,id);
    if(sqlite3_step(s)!=SQLITE_DONE) goto done;
    sqlite3_finalize(s); s=NULL;
    result=auth_profile(id,out);
done:
    sqlite3_finalize(s);
    if(result==RESULT_OK) {
        if(sqlite3_exec(db,"COMMIT",NULL,NULL,NULL)==SQLITE_OK) { OPENSSL_cleanse(hash,sizeof(hash)); return RESULT_OK; }
        result=IO_ERROR;
    }
    sqlite3_exec(db,"ROLLBACK",NULL,NULL,NULL);
    OPENSSL_cleanse(hash,sizeof(hash));
    return result;
}

/* Tra cứu credential bằng username, kiểm PBKDF2 và trả profile.
 * Sai tên/mật khẩu là UNAUTHENTICATED; DB/hash lỗi là IO_ERROR. */
Result auth_login(const char *username,const char *password,Profile *out) {
    sqlite3_stmt *s=NULL;
    const char *sql="SELECT id,salt,password_hash,iterations FROM users WHERE username=?";
    if(sqlite3_prepare_v2(db_handle(),sql,-1,&s,NULL)!=SQLITE_OK) return IO_ERROR;
    sqlite3_bind_text(s,1,username,-1,SQLITE_TRANSIENT);
    int step=sqlite3_step(s);
    Result result=step==SQLITE_DONE?UNAUTHENTICATED:IO_ERROR;
    int64_t id=0;
    if(step==SQLITE_ROW) {
        const void *salt=sqlite3_column_blob(s,1), *hash=sqlite3_column_blob(s,2);
        if(salt && hash && sqlite3_column_bytes(s,1)==SALT_LEN && sqlite3_column_bytes(s,2)==HASH_LEN) {
            int match=password_verify(password,strlen(password),salt,hash,sqlite3_column_int(s,3));
            if(match>=0) result=match?RESULT_OK:UNAUTHENTICATED;
        }
        id=sqlite3_column_int64(s,0);
    }
    sqlite3_finalize(s);
    return result==RESULT_OK?auth_profile(id,out):result;
}

/* Cập nhật display_name bằng prepared statement và đọc lại profile.
 * Chỉ caller đã xác thực được gọi; trả OK/NOT_FOUND/IO_ERROR. */
Result auth_update_profile(int64_t user_id,const char *display_name,Profile *out) {
    sqlite3_stmt *s=NULL;
    if(sqlite3_prepare_v2(db_handle(),"UPDATE users SET display_name=? WHERE id=?",-1,&s,NULL)!=SQLITE_OK) return IO_ERROR;
    sqlite3_bind_text(s,1,display_name,-1,SQLITE_TRANSIENT);
    sqlite3_bind_int64(s,2,user_id);
    int step=sqlite3_step(s);
    sqlite3_finalize(s);
    if(step!=SQLITE_DONE) return IO_ERROR;
    return auth_profile(user_id,out);
}
