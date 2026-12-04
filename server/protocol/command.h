#ifndef COMMAND_H
#define COMMAND_H
#include "frame.h"
#include "../net/client.h"
/* Dispatch frame; 0 thành công, -1 phải đóng. Payload chỉ mượn trong lời gọi. */
int command_dispatch(Client *c,const Frame *f);
#endif
