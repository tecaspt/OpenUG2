/* One datagram session manager per room. Transport callbacks only enqueue
 * datagrams. They must not call back into the room while TLS is running. */
#ifndef OPENUG2_LAN_SESSION_H
#define OPENUG2_LAN_SESSION_H
#include <stddef.h>
#include <stdint.h>

#define LAN_SESSION_WIRE 1200
#define LAN_SESSION_BODY 1138
#define LAN_PIN_BYTES 32
#define LAN_PENDING_LIMIT 10
typedef struct { unsigned char addr[4]; uint16_t port; } LanEndpoint;
typedef struct LanSession LanSession;
typedef void (*LanDatagram)(void *,const LanEndpoint *,const unsigned char *,size_t);

enum { LAN_SESSION_CLOSED, LAN_SESSION_HANDSHAKE, LAN_SESSION_COMPARE, LAN_SESSION_READY };

/* Null remote opens a host. Otherwise only the specified host can respond.
 * Times are monotonic seconds. A new host always creates a new identity. */
LanSession *lan_session_open(uint32_t room,const LanEndpoint *remote,double now,
                             LanDatagram emit,void *ctx);
void lan_session_close(LanSession *s);
void lan_session_tick(LanSession *s,double now);
int lan_session_state(const LanSession *s,const LanEndpoint *peer);
const unsigned char *lan_session_pin(const LanSession *s);
/* Confirm only the fingerprint the guest actually saw for this handshake. */
int lan_session_confirm(LanSession *s,const unsigned char seen[LAN_PIN_BYTES]);
void lan_session_drop(LanSession *s,const LanEndpoint *peer);
/* An admitted seat follows the game's loading, countdown and race clocks.
 * Pending handshakes and confirmation screens have separate deadlines. */
void lan_session_admit(LanSession *s,const LanEndpoint *peer);
int lan_session_send(LanSession *s,const LanEndpoint *peer,const unsigned char *body,size_t n);
/* Returns plaintext length or zero. Pass one complete datagram each time. */
size_t lan_session_receive(LanSession *s,const LanEndpoint *peer,const unsigned char *packet,
                           size_t n,double now,unsigned char body[LAN_SESSION_BODY]);
int lan_session_random(uint32_t *value);
#endif
