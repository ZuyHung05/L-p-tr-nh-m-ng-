#include "hash.h"
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/crypto.h>
#include <limits.h>

/* Sinh salt độc lập và hash PBKDF2; ghi vào buffer thuộc caller, trả 0/-1. */
int password_create(const char *password,size_t length,uint8_t salt[SALT_LEN],uint8_t hash[HASH_LEN]) {
    if(length>INT_MAX || RAND_bytes(salt,SALT_LEN)!=1) return -1;
    return PKCS5_PBKDF2_HMAC(password,(int)length,salt,SALT_LEN,HASH_ITERATIONS,EVP_sha256(),HASH_LEN,hash)==1?0:-1;
}

/* Tính lại hash từ credential DB rồi so sánh constant-time; trả 1/0/-1. */
int password_verify(const char *password,size_t length,const uint8_t salt[SALT_LEN],const uint8_t hash[HASH_LEN],int iterations) {
    if(length>INT_MAX || iterations<1) return -1;
    uint8_t candidate[HASH_LEN];
    if(PKCS5_PBKDF2_HMAC(password,(int)length,salt,SALT_LEN,iterations,EVP_sha256(),HASH_LEN,candidate)!=1) return -1;
    int equal=CRYPTO_memcmp(candidate,hash,HASH_LEN)==0;
    OPENSSL_cleanse(candidate,sizeof(candidate));
    return equal;
}
