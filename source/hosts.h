// Hosts-file text, kept apart from the console code so that test/test_hosts.c checks it on a PC.
#pragma once
#include <stdbool.h>
#include <stddef.h>

// Atmosphere uses the LAST line that matches a name. This line goes first, so it only catches the
// Nintendo names that no later line sends to Lanterna: none of them ever reaches Nintendo.
#define HOSTS_FLOOR "127.0.0.1 *nintendo* *Nintendo* *NINTENDO*\n"
// Telemetry and error reports stay in the console, as Atmosphere does by default.
#define HOSTS_TELEMETRY "127.0.0.1 receive-%.dg.srv.nintendo.net receive-%.er.srv.nintendo.net\n"
// What "volver" leaves when there was no hosts file before: with Atmosphere, no Nintendo server.
#define HOSTS_NINTENDO_BLOCKED                                                                    \
    "# Preterna, modo Nintendo: con Atmosphere ningun nombre de Nintendo sale a internet.\n"     \
    HOSTS_FLOOR HOSTS_TELEMETRY

// The server's list between the floor and the telemetry line. malloc'd, NUL-terminated.
char *hosts_compose(const char *list, size_t len, size_t *out_len);
// True if a line sends some name to ip: a Lanterna hosts file, whoever wrote it.
bool hosts_points_to(const char *text, size_t len, const char *ip);
