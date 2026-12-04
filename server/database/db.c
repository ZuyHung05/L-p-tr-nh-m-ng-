#include "db.h"
#include <stdio.h>
#include <stdlib.h>
static sqlite3 *connection;

/* Đọc toàn bộ file schema nhỏ vào chuỗi NUL-terminated; caller phải free.
 * Trả NULL nếu mở/đọc/cấp phát lỗi; không tạo hoặc sửa file. */
static char *read_schema(const char *path) {
    FILE *file=fopen(path,"rb");
    if(!file) return NULL;
    if(fseek(file,0,SEEK_END)!=0) { fclose(file); return NULL; }
    long size=ftell(file);
    if(size<0 || size>1024*1024 || fseek(file,0,SEEK_SET)!=0) { fclose(file); return NULL; }
    char *sql=malloc((size_t)size+1);
    if(!sql) { fclose(file); return NULL; }
    size_t read=fread(sql,1,(size_t)size,file);
    int error=ferror(file);
    fclose(file);
    if(error || read!=(size_t)size) { free(sql); return NULL; }
    sql[size]='\0';
    return sql;
}

/* Mở SQLite và khởi tạo schema phiên bản 1 khi DB rỗng.
 * Đầu vào: path DB và schema_path đọc khi DB mới; trả 0/-1.
 * Một connection thuộc module, foreign keys bật; mọi lỗi đóng connection. */
int db_open(const char *path,const char *schema_path) {
    if(connection || sqlite3_open(path,&connection)!=SQLITE_OK) goto fail;
    sqlite3_busy_timeout(connection,100);
    if(sqlite3_exec(connection,"PRAGMA foreign_keys=ON",NULL,NULL,NULL)!=SQLITE_OK) goto fail;
    sqlite3_stmt *stmt=NULL;
    if(sqlite3_prepare_v2(connection,"PRAGMA user_version",-1,&stmt,NULL)!=SQLITE_OK) goto fail;
    int version=sqlite3_step(stmt)==SQLITE_ROW?sqlite3_column_int(stmt,0):-1;
    sqlite3_finalize(stmt);
    if(version==1) {
        if(sqlite3_prepare_v2(connection,"SELECT count(*) FROM sqlite_master WHERE type='table' AND name IN ('users','resources','acl','audit_logs')",-1,&stmt,NULL)!=SQLITE_OK) goto fail;
        int valid=sqlite3_step(stmt)==SQLITE_ROW && sqlite3_column_int(stmt,0)==4;
        sqlite3_finalize(stmt);
        if(!valid) goto fail;
        return 0;
    }
    if(version!=0) goto fail;
    if(sqlite3_prepare_v2(connection,"SELECT count(*) FROM sqlite_master WHERE type='table' AND name NOT LIKE 'sqlite_%'",-1,&stmt,NULL)!=SQLITE_OK) goto fail;
    int empty=sqlite3_step(stmt)==SQLITE_ROW && sqlite3_column_int(stmt,0)==0;
    sqlite3_finalize(stmt);
    if(!empty) goto fail;
    char *schema=read_schema(schema_path);
    if(!schema) goto fail;
    int ok=sqlite3_exec(connection,"BEGIN IMMEDIATE",NULL,NULL,NULL)==SQLITE_OK;
    if(ok) ok=sqlite3_exec(connection,schema,NULL,NULL,NULL)==SQLITE_OK;
    if(ok) ok=sqlite3_exec(connection,"PRAGMA user_version=1",NULL,NULL,NULL)==SQLITE_OK;
    if(ok) ok=sqlite3_exec(connection,"COMMIT",NULL,NULL,NULL)==SQLITE_OK;
    if(!ok) sqlite3_exec(connection,"ROLLBACK",NULL,NULL,NULL);
    free(schema);
    if(ok) return 0;
fail:
    if(connection) {
        fprintf(stderr,"SQLite init failed: %s\n",sqlite3_errmsg(connection));
        sqlite3_close(connection);
        connection=NULL;
    }
    return -1;
}

/* Trả con trỏ mượn tới connection do module sở hữu; không được close ở caller. */
sqlite3 *db_handle(void) { return connection; }

/* Đóng connection và reset module; gọi sau khi client đã dọn. */
void db_close(void) { if(connection) sqlite3_close(connection); connection=NULL; }
