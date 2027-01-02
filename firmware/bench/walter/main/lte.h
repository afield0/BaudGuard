#pragma once
#include <stdbool.h>
#include <stddef.h>

void lte_init(const char *apn);
bool lte_command(const char *line, char *out, size_t size);
void lte_measurement(const char *line);
