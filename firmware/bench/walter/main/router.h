#pragma once
#include <stdbool.h>
#include <stddef.h>
bool router_request(bool background);
void router_cancel(void);
void router_stop(void);
bool router_busy(void);
void router_status(char *out, size_t size);
void router_poll(const char *(*exchange)(const char *));
void router_session(bool multiplex);
bool router_connected(void);
bool router_direct(void);
bool router_forwarding(void);
bool router_forward(bool remote);
void router_disconnect(void);
void router_ip(char *ip);
