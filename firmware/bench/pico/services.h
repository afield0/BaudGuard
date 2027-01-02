#pragma once
#include "wire.h"
void eth_start(void);
void eth_poll(void);
void eth_status(char *out, size_t size);
void eth_command(const char *cmd, char *out);
void usb_start(void);
void usb_poll(void);
void usb_status(char *out, size_t size);
void usb_command(const char *cmd, char *out);
void gateway_command(const char *cmd, char *out);
void address_command(const char *cmd, char *out);
void discovery_command(const char *cmd,char *out);
void usb_diagnostics(char *out);
