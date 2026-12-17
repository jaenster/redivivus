/*
 * Redivivus' own code, not recovered from any Blizzard binary.
 *
 * The server library's IPv6 front (ServerListen6.c): listen_address "::". Not exported.
 */
#ifndef REDIVIVUS_SERVER_LISTEN6_H
#define REDIVIVUS_SERVER_LISTEN6_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Listens on [::]:nPort, IPv6 only, on a thread of its own, and splices every connection to the
 * engine's IPv4 listener at 127.0.0.1:nPort. 0 when it listens; -1 with a reason in szError. */
int RedivivusServer_Listen6Start(uint16_t nPort, char * szError, size_t nErrorSize);

/* Stops listening and ends the connections it carries. A no-op when it was not started. */
void RedivivusServer_Listen6Stop(void);

#ifdef __cplusplus
}
#endif

#endif /* REDIVIVUS_SERVER_LISTEN6_H */
