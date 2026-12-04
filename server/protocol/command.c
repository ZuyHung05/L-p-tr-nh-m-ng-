#include "command.h"
#include "../net/stream.h"
#include "../auth/auth.h"
#include <cjson/cJSON.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>

/* Đổi mã Result sang tên trong protocol; trả literal mượn. */
static const char *code_name(Result r) {
    switch(r) {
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

/* Chuyển profile sang JSON công khai; caller sở hữu object kết quả. */
static cJSON *profile_json(const Profile *p) {
    cJSON *d=cJSON_CreateObject();
    if(!d) return NULL;
    if(!cJSON_AddNumberToObject(d,"id",(double)p->id) ||
       !cJSON_AddNumberToObject(d,"root_id",(double)p->root_id) ||
       !cJSON_AddStringToObject(d,"username",p->username) ||
       !cJSON_AddStringToObject(d,"display_name",p->display_name)) {
        cJSON_Delete(d); return NULL;
    }
    return d;
}

/* Kiểm kiểu và độ dài chuỗi; kind 0=user, 1=password, 2=display_name.
 * Trả 1 hợp lệ hoặc 0 sai; item thuộc cây JSON của caller. */
static int valid_string(const cJSON *item,int kind) {
    if(!cJSON_IsString(item) || !item->valuestring) return 0;
    size_t len=strlen(item->valuestring);
    if(kind==0) {
        if(len<3 || len>32) return 0;
        for(size_t i=0;i<len;++i) {
            char c=item->valuestring[i];
            if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_')) return 0;
        }
    } else if(kind==1) { if(len<8 || len>128) return 0; }
    else if(len>100) return 0;
    return 1;
}

/* Chặn escape NUL vì cJSON lưu string dạng C không kèm độ dài sau decode.
 * Trả 1 nếu raw JSON có \\u0000 (không phân biệt chữ hoa U), 0 nếu không. */
static int has_nul_escape(const char *text,size_t len) {
    for(size_t i=0;i+5<len;++i)
        if(text[i]=='\\' && tolower((unsigned char)text[i+1])=='u' &&
           text[i+2]=='0' && text[i+3]=='0' && text[i+4]=='0' && text[i+5]=='0') return 1;
    return 0;
}

/* Đóng gói một response và copy vào queue; nhận ownership data.
 * Trả 0 khi enqueue thành công, -1 nếu cấp phát hoặc queue lỗi. */
static int respond(Client *c,Result r,cJSON *data) {
    cJSON *body=cJSON_CreateObject();
    if(!body) { cJSON_Delete(data); return -1; }
    int ok=cJSON_AddBoolToObject(body,"ok",r==RESULT_OK)!=NULL &&
           cJSON_AddStringToObject(body,"code",code_name(r))!=NULL;
    if(r==RESULT_OK) {
        if(!data) data=cJSON_CreateObject();
        if(!data || !cJSON_AddItemToObject(body,"data",data)) ok=0;
        else data=NULL;
    } else ok=ok && cJSON_AddStringToObject(body,"message",code_name(r))!=NULL;
    cJSON_Delete(data);
    char *json=ok?cJSON_PrintUnformatted(body):NULL;
    cJSON_Delete(body);
    if(!json) return -1;
    size_t len=strlen(json);
    int sent=len<=CONTROL_MAX?frame_enqueue(c,RESPONSE,json,(uint32_t)len):-1;
    free(json);
    return sent;
}

/* Xử lý PING/auth/profile; args mượn từ JSON, data trả ownership cho caller.
 * Cập nhật session khi LOGIN/LOGOUT thành công; mã lỗi theo Result. */
static Result dispatch_auth(Client *c,const char *cmd,const cJSON *args,cJSON **data) {
    if(strcmp(cmd,"PING")==0) {
        cJSON *pong=cJSON_CreateObject();
        if(!pong || !cJSON_AddStringToObject(pong,"message","PONG")) { cJSON_Delete(pong); return INTERNAL_ERROR; }
        *data=pong; return RESULT_OK;
    }
    if(strcmp(cmd,"REGISTER")==0 || strcmp(cmd,"LOGIN")==0) {
        if(c->authenticated) return INVALID_STATE;
        const cJSON *user=cJSON_GetObjectItemCaseSensitive(args,"username");
        const cJSON *password=cJSON_GetObjectItemCaseSensitive(args,"password");
        if(!valid_string(user,0) || !valid_string(password,1)) return BAD_REQUEST;
        Profile p;
        Result r=strcmp(cmd,"REGISTER")==0?
            auth_register(user->valuestring,password->valuestring,&p):
            auth_login(user->valuestring,password->valuestring,&p);
        if(r!=RESULT_OK) return r;
        *data=profile_json(&p);
        if(!*data) return INTERNAL_ERROR;
        if(strcmp(cmd,"LOGIN")==0) { c->authenticated=1; c->user_id=p.id; c->cwd_id=p.root_id; }
        return RESULT_OK;
    }
    if(strcmp(cmd,"LOGOUT")!=0 && strcmp(cmd,"GET_PROFILE")!=0 && strcmp(cmd,"UPDATE_PROFILE")!=0) return BAD_REQUEST;
    if(!c->authenticated) return UNAUTHENTICATED;
    if(strcmp(cmd,"LOGOUT")==0) {
        c->authenticated=0; c->user_id=0; c->cwd_id=0;
        return RESULT_OK;
    }
    Profile p;
    Result r;
    if(strcmp(cmd,"GET_PROFILE")==0) r=auth_profile(c->user_id,&p);
    else {
        const cJSON *name=cJSON_GetObjectItemCaseSensitive(args,"display_name");
        if(!valid_string(name,2)) return BAD_REQUEST;
        r=auth_update_profile(c->user_id,name->valuestring,&p);
    }
    if(r!=RESULT_OK) return r;
    *data=profile_json(&p);
    return *data?RESULT_OK:INTERNAL_ERROR;
}

/* Dispatch một frame mượn từ recv buffer rồi enqueue response.
 * Trả 0 nếu response đã được copy, -1 nếu protocol/queue lỗi;
 * luôn giải phóng JSON tạm trước khi trả. */
int command_dispatch(Client *c,const Frame *f) {
    if(f->type==RESPONSE) return -1;
    if(f->type!=REQUEST) return respond(c,INVALID_STATE,NULL);
    char text[CONTROL_MAX+1];
    memcpy(text,f->payload,f->len); text[f->len]='\0';
    const char *end=NULL;
    cJSON *json=cJSON_ParseWithLengthOpts(text,f->len+1,&end,1);
    Result r=BAD_REQUEST;
    cJSON *data=NULL;
    if(json && !has_nul_escape(text,f->len) && end==text+f->len && cJSON_IsObject(json)) {
        const cJSON *cmd=cJSON_GetObjectItemCaseSensitive(json,"cmd");
        const cJSON *args=cJSON_GetObjectItemCaseSensitive(json,"args");
        if(cJSON_IsString(cmd) && cJSON_IsObject(args)) r=dispatch_auth(c,cmd->valuestring,args,&data);
    }
    cJSON_Delete(json);
    return respond(c,r,data);
}
