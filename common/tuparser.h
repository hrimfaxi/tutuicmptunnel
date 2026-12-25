#pragma once

#include <stdbool.h>
#include <stdint.h>

int parse_u16(const char *input, uint16_t *out_u16);
int parse_sport(const char *input, uint16_t *out_sport);
int parse_port(const char *input, uint16_t *out_port);
int parse_icmp_id(const char *input, uint16_t *out_icmp_id);
int parse_uid(const char *input, uint8_t *out_uid);
int parse_u32(const char *input, uint32_t *out_u32);
int parse_age(const char *input, uint32_t *out_age);
int parse_window(const char *input, uint32_t *out_window);


bool matches(const char *arg, const char *keyword);
bool is_address_kw(const char *arg);
bool is_help_kw(const char *arg);
bool is_user_kw(const char *arg);

int strdup_safe(const char *src, char **dst);

// vim: set sw=2 ts=2 expandtab:
