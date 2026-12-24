#ifndef LISTEN_H
#define LISTEN_H
#include <stdint.h>
void listen_start(void);
int listen_poll(void);
extern uint8_t listen_key, listen_bpm;
#endif
