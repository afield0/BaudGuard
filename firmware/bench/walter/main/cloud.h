#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
const char *cloud_init(uint32_t boot);
void cloud_poll(const char *(*exchange)(const char *));
const char *cloud_command(const char *line, char *reply, size_t size);
bool setup_active(void);
const char *setup_line(const char *line,char *reply,size_t size);
const char *cloud_operator(void);
