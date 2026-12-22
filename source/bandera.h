// The country flag other players see in Mario Kart 8 Deluxe 4.0.1. The game takes two letters from
// the linked Nintendo account; Atmosphere applies this small patch (atmosphere/exefs_patches) when
// the game opens and the letters are the chosen ones. No account or password is involved.
#pragma once
#include <stdbool.h>
#include <stddef.h>

#define FLAG_BUILD "158C0C7399AABD7BF83795C2EF3484C7" // MK8D 4.0.1: any other version ignores it
#define FLAG_IPS_SIZE 119

typedef struct {
    char code[3];
    const char *name;
} Country;
extern const Country COUNTRIES[]; // the 110 in the game's own table, by Spanish name
extern const int N_COUNTRIES;

void flag_ips(const char *code, unsigned char out[FLAG_IPS_SIZE]);
// Index in COUNTRIES of the country a patch written by flag_ips sets, or -1.
int flag_country(const unsigned char *ips, size_t len);
