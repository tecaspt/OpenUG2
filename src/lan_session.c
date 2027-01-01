/* A server owns a temporary identity, one stateless cookie probe and a
 * bounded set of address-confirmed DTLS connections. Application admission
 * stays with the room. No socket or platform-specific timers live here. */
#include "lan_session.h"
#ifdef OPENUG2_LAN_TLS
#include "lan_identity.h"
#include <mbedtls/ssl.h>
#include <mbedtls/ssl_cookie.h>
#include <math.h>

#if !defined(MBEDTLS_SSL_DTLS_HELLO_VERIFY) || !defined(MBEDTLS_SSL_DTLS_ANTI_REPLAY) || !defined(MBEDTLS_SSL_KEEP_PEER_CERTIFICATE)
#error "LAN needs DTLS address verification, replay protection and peer certificates"
#endif

typedef struct {
    mbedtls_ssl_context ssl;
    LanSession *room;
    LanEndpoint peer;
    const unsigned char *input;
    size_t input_size;
    double timer, deadline;
    uint32_t intermediate_ms, final_ms;
    int state;
} Channel;

struct LanSession {
    mbedtls_ssl_config config;
    mbedtls_ssl_cookie_ctx cookie;
    LanIdentity identity;
    LanDatagram emit;
    void *ctx;
    Channel *probe, *channel[LAN_PENDING_LIMIT];
    double now;
    uint32_t id;
    int host, checked, have_pin;
    unsigned char pin[LAN_PIN_BYTES];
};

int lan_session_random(uint32_t *value) {
    if(!value || psa_crypto_init()!=PSA_SUCCESS)return 0;
    do {
        if(psa_generate_random((unsigned char *)value,sizeof *value)!=PSA_SUCCESS)return 0;
    } while(!*value);
    return 1;
}

static int find_channel(const LanSession *s,const LanEndpoint *peer) {
    if(s && peer)for(int k=0;k<LAN_PENDING_LIMIT;k++) {
        const Channel *c=s->channel[k];
        if(c && c->peer.port==peer->port && !memcmp(c->peer.addr,peer->addr,4))return k;
    }
    return -1;
}

static int cookie_write(void *ctx,unsigned char **p,unsigned char *end,const unsigned char *id,size_t n) {
    LanSession *s=ctx;
    return mbedtls_ssl_cookie_write(&s->cookie,p,end,id,n);
}

static int cookie_check(void *ctx,const unsigned char *cookie,size_t size,const unsigned char *id,size_t n) {
    LanSession *s=ctx;
    int rc=mbedtls_ssl_cookie_check(&s->cookie,cookie,size,id,n);
    s->checked=rc==0;
    return rc;
}

static void timer_set(void *ctx,uint32_t intermediate,uint32_t final) {
    Channel *c=ctx;
    c->timer=c->room->now;
    c->intermediate_ms=intermediate;
    c->final_ms=final;
}

static int timer_get(void *ctx) {
    const Channel *c=ctx;
    if(!c->final_ms)return -1;
    double ms=(c->room->now-c->timer)*1000;
    return ms>=c->final_ms ? 2 : ms>=c->intermediate_ms ? 1 : 0;
}

static int take_packet(void *ctx,unsigned char *buf,size_t capacity) {
    Channel *c=ctx;
    size_t n=c->input_size;
    if(!n)return MBEDTLS_ERR_SSL_WANT_READ;
    c->input_size=0;
    if(n>capacity)return MBEDTLS_ERR_SSL_BUFFER_TOO_SMALL;
    memcpy(buf,c->input,n);
    return (int)n;
}

static int emit_packet(void *ctx,const unsigned char *buf,size_t n) {
    Channel *c=ctx;
    if(!n || n>LAN_SESSION_WIRE)return MBEDTLS_ERR_SSL_BAD_INPUT_DATA;
    /* A lost datagram is handled by the handshake or the game protocol. */
    c->room->emit(c->room->ctx,&c->peer,buf,n);
    return (int)n;
}

static void channel_free(Channel *c) {
    if(!c)return;
    mbedtls_ssl_free(&c->ssl);
    free(c);
}

static Channel *channel_new(LanSession *s) {
    Channel *c=calloc(1,sizeof *c);
    if(!c)return NULL;
    c->room=s;
    mbedtls_ssl_init(&c->ssl);
    if(mbedtls_ssl_setup(&c->ssl,&s->config)) {
        channel_free(c);
        return NULL;
    }
    return c;
}

static int channel_begin(Channel *c,const LanEndpoint *peer) {
    LanSession *s=c->room;
    c->peer=*peer;
    c->state=LAN_SESSION_HANDSHAKE;
    c->deadline=s->now+15;
    c->final_ms=0;
    mbedtls_ssl_set_mtu(&c->ssl,LAN_SESSION_WIRE);
    mbedtls_ssl_set_bio(&c->ssl,c,emit_packet,take_packet,NULL);
    mbedtls_ssl_set_timer_cb(&c->ssl,c,timer_set,timer_get);
    if(!s->host)return !mbedtls_ssl_set_hostname(&c->ssl,LAN_IDENTITY_HOSTNAME);
    unsigned char id[10];
    memcpy(id,peer->addr,4);
    id[4]=(unsigned char)(peer->port>>8);
    id[5]=(unsigned char)peer->port;
    for(int k=0;k<4;k++)id[6+k]=(unsigned char)(s->id>>(8*k));
    return !mbedtls_ssl_set_client_transport_id(&c->ssl,id,sizeof id);
}

static int advance(Channel *c) {
    LanSession *s=c->room;
    int rc=mbedtls_ssl_handshake(&c->ssl);
    if(rc==MBEDTLS_ERR_SSL_WANT_READ || rc==MBEDTLS_ERR_SSL_WANT_WRITE)return 1;
    if(rc || !mbedtls_ssl_is_handshake_over(&c->ssl) ||
       mbedtls_ssl_get_max_out_record_payload(&c->ssl)<LAN_SESSION_BODY)return 0;
    if(!s->host) {
        /* Self-signed by design. Only the absent trust anchor is expected.
         * The independently compared fingerprint authenticates the host. */
        uint32_t flags=mbedtls_ssl_get_verify_result(&c->ssl);
        if((flags & ~MBEDTLS_X509_BADCERT_NOT_TRUSTED) ||
           !lan_identity_fingerprint(mbedtls_ssl_get_peer_cert(&c->ssl),s->pin))return 0;
        s->have_pin=1;
    }
    c->state=s->host ? LAN_SESSION_READY : LAN_SESSION_COMPARE;
    c->deadline=s->now+120;
    return 1;
}

static int configure(LanSession *s) {
    static const int suites[]={MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256,0};
    int side=s->host ? MBEDTLS_SSL_IS_SERVER : MBEDTLS_SSL_IS_CLIENT;
    if(mbedtls_ssl_config_defaults(&s->config,side,MBEDTLS_SSL_TRANSPORT_DATAGRAM,
                                   MBEDTLS_SSL_PRESET_DEFAULT))return 0;
    mbedtls_ssl_conf_min_tls_version(&s->config,MBEDTLS_SSL_VERSION_TLS1_2);
    mbedtls_ssl_conf_max_tls_version(&s->config,MBEDTLS_SSL_VERSION_TLS1_2);
    mbedtls_ssl_conf_ciphersuites(&s->config,suites);
    mbedtls_ssl_conf_dtls_anti_replay(&s->config,MBEDTLS_SSL_ANTI_REPLAY_ENABLED);
    mbedtls_ssl_conf_handshake_timeout(&s->config,1000,8000);
#if defined(MBEDTLS_SSL_RENEGOTIATION)
    mbedtls_ssl_conf_renegotiation(&s->config,MBEDTLS_SSL_RENEGOTIATION_DISABLED);
#endif
    if(s->host) {
        if(!lan_identity_create(&s->identity) ||
           !lan_identity_fingerprint(&s->identity.cert,s->pin) ||
           mbedtls_ssl_conf_own_cert(&s->config,&s->identity.cert,&s->identity.pk) ||
           mbedtls_ssl_cookie_setup(&s->cookie))return 0;
        s->have_pin=1;
        mbedtls_ssl_conf_dtls_cookies(&s->config,cookie_write,cookie_check,s);
    } else {
        mbedtls_ssl_conf_authmode(&s->config,MBEDTLS_SSL_VERIFY_OPTIONAL);
#if defined(MBEDTLS_SSL_SESSION_TICKETS)
        mbedtls_ssl_conf_session_tickets(&s->config,MBEDTLS_SSL_SESSION_TICKETS_DISABLED);
#endif
    }
    return 1;
}

LanSession *lan_session_open(uint32_t room,const LanEndpoint *remote,double now,
                             LanDatagram emit,void *ctx) {
    if(!room || !isfinite(now) || !emit || (remote && !remote->port) ||
       psa_crypto_init()!=PSA_SUCCESS)return NULL;
    LanSession *s=calloc(1,sizeof *s);
    if(!s)return NULL;
    s->id=room;s->host=!remote;s->now=now;s->emit=emit;s->ctx=ctx;
    mbedtls_ssl_config_init(&s->config);
    mbedtls_ssl_cookie_init(&s->cookie);
    if(!configure(s))goto fail;
    if(remote) {
        Channel *c=s->channel[0]=channel_new(s);
        if(!c || !channel_begin(c,remote) || !advance(c))goto fail;
    }
    return s;
fail:
    lan_session_close(s);
    return NULL;
}

void lan_session_close(LanSession *s) {
    if(!s)return;
    channel_free(s->probe);
    for(int k=0;k<LAN_PENDING_LIMIT;k++) {
        Channel *c=s->channel[k];
        /* Leaving the comparison screen also ends a completed handshake.
         * The other end can release its pending channel immediately. */
        if(c && c->state>=LAN_SESSION_COMPARE)(void)mbedtls_ssl_close_notify(&c->ssl);
        channel_free(c);
    }
    mbedtls_ssl_config_free(&s->config);
    mbedtls_ssl_cookie_free(&s->cookie);
    if(s->host)lan_identity_free(&s->identity);
    free(s);
}

static void forget(LanSession *s,int k) {
    channel_free(s->channel[k]);s->channel[k]=NULL;
    if(!s->host)s->have_pin=0;
}

void lan_session_drop(LanSession *s,const LanEndpoint *peer) {
    int k=find_channel(s,peer);
    if(k>=0)forget(s,k);
}

int lan_session_state(const LanSession *s,const LanEndpoint *peer) {
    int k=find_channel(s,peer);
    return k<0 ? LAN_SESSION_CLOSED : s->channel[k]->state;
}

const unsigned char *lan_session_pin(const LanSession *s) {
    return s && s->have_pin ? s->pin : NULL;
}

int lan_session_confirm(LanSession *s,const unsigned char seen[LAN_PIN_BYTES]) {
    if(!s || s->host || !s->have_pin || !seen || !s->channel[0] ||
       s->channel[0]->state!=LAN_SESSION_COMPARE || memcmp(seen,s->pin,LAN_PIN_BYTES))return 0;
    s->channel[0]->state=LAN_SESSION_READY;
    return 1;
}

void lan_session_admit(LanSession *s,const LanEndpoint *peer) {
    int k=find_channel(s,peer);
    if(k>=0 && s->channel[k]->state==LAN_SESSION_READY)s->channel[k]->deadline=0;
}

static int expired(const Channel *c) {
    return c->deadline && c->room->now>=c->deadline;
}

void lan_session_tick(LanSession *s,double now) {
    if(!s || !isfinite(now) || now<s->now)return;
    s->now=now;
    for(int k=0;k<LAN_PENDING_LIMIT;k++) {
        Channel *c=s->channel[k];
        if(!c)continue;
        if(expired(c) || (c->state==LAN_SESSION_HANDSHAKE && timer_get(c)==2 && !advance(c)))
            forget(s,k);
    }
}

/* No endpoint takes a table slot until the library has checked its
 * returned address cookie. Each attempt starts with a fresh handshake. */
static void probe(LanSession *s,const LanEndpoint *peer,const unsigned char *packet,size_t n) {
    int k=0;
    while(k<LAN_PENDING_LIMIT && s->channel[k])k++;
    if(k==LAN_PENDING_LIMIT)return;
    Channel *c=s->probe;
    if(!c)c=s->probe=channel_new(s);
    if(!c)return;
    s->checked=0;
    if(channel_begin(c,peer)) {
        c->input=packet;
        c->input_size=n;
        int ok=advance(c);
        c->input=NULL;c->input_size=0;
        if(ok && s->checked) {
            s->channel[k]=c;s->probe=NULL;
            return;
        }
    }
    if(mbedtls_ssl_session_reset(&c->ssl)) {
        channel_free(c);s->probe=NULL;
    }
}

size_t lan_session_receive(LanSession *s,const LanEndpoint *peer,const unsigned char *packet,
                           size_t n,double now,unsigned char body[LAN_SESSION_BODY]) {
    if(!s || !peer || !peer->port || !packet || !n || n>LAN_SESSION_WIRE ||
       !body || !isfinite(now) || now<s->now)return 0;
    s->now=now;
    int k=find_channel(s,peer);
    if(k<0) {
        if(s->host)probe(s,peer,packet,n);
        return 0;
    }
    Channel *c=s->channel[k];
    if(expired(c)){forget(s,k);return 0;}
    c->input=packet;c->input_size=n;
    int ok=1;
    size_t size=0;
    if(c->state==LAN_SESSION_HANDSHAKE)ok=advance(c);
    else if(c->state>=LAN_SESSION_COMPARE) {
        /* A complete record must fit. Never forward a prefix to the game. */
        unsigned char record[LAN_SESSION_WIRE];
        int rc=mbedtls_ssl_read(&c->ssl,record,sizeof record);
        if(rc>0 && rc<=LAN_SESSION_BODY && c->state==LAN_SESSION_READY) {
            size=(size_t)rc;
            memcpy(body,record,size);
        } else if(rc!=MBEDTLS_ERR_SSL_WANT_READ && rc!=MBEDTLS_ERR_SSL_WANT_WRITE)ok=0;
    }
    c->input=NULL;c->input_size=0;
    if(!ok)forget(s,k);
    return size;
}

int lan_session_send(LanSession *s,const LanEndpoint *peer,const unsigned char *body,size_t n) {
    int k=find_channel(s,peer);
    if(k<0 || !body || !n || n>LAN_SESSION_BODY)return 0;
    Channel *c=s->channel[k];
    if(c->state!=LAN_SESSION_READY || expired(c))return 0;
    /* The datagram BIO always accepts a whole record or fails permanently.
     * With renegotiation off an application write never waits for input. */
    if(mbedtls_ssl_write(&c->ssl,body,n)!=(int)n) {
        forget(s,k);
        return 0;
    }
    return 1;
}
#endif
