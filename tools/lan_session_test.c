/* Socket-free functional checks for private room sessions. */
#include "lan_session.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { NODES = 3, QUEUE_SIZE = 256, DELIVER_LIMIT = 10000 };

typedef struct Network Network;
typedef struct {
    Network *net;
    LanEndpoint address;
    LanSession *session;
    unsigned received;
    size_t body_len;
    unsigned char body[LAN_SESSION_BODY];
} Node;
typedef struct {
    LanEndpoint from, to;
    size_t len;
    unsigned char bytes[LAN_SESSION_WIRE];
} Datagram;
struct Network {
    Node node[NODES];
    Datagram queue[QUEUE_SIZE];
    unsigned first, count, sent;
    size_t max_wire;
    double now;
};

static int endpoint_equal(const LanEndpoint *a, const LanEndpoint *b)
{
    return a->port == b->port && !memcmp(a->addr, b->addr, sizeof a->addr);
}

/* Copy on send. The callback never calls into another session. */
static void emit(void *ctx, const LanEndpoint *to, const unsigned char *p, size_t n)
{
    Node *node = ctx;
    Network *net = node->net;
    assert(to && p && n && n <= LAN_SESSION_WIRE);
    assert(net->count < QUEUE_SIZE);
    Datagram *d = &net->queue[(net->first + net->count++) % QUEUE_SIZE];
    d->from = node->address;
    d->to = *to;
    d->len = n;
    memcpy(d->bytes, p, n);
    net->sent++;
    if (n > net->max_wire) net->max_wire = n;
}

static void discard_one(Network *net)
{
    assert(net->count);
    net->first = (net->first + 1) % QUEUE_SIZE;
    net->count--;
}

static void deliver_one(Network *net)
{
    assert(net->count);
    Datagram d = net->queue[net->first];
    discard_one(net);
    for (int i = 0; i < NODES; i++) {
        Node *node = &net->node[i];
        if (node->session && endpoint_equal(&node->address, &d.to)) {
            unsigned char body[LAN_SESSION_BODY];
            size_t n = lan_session_receive(node->session, &d.from, d.bytes,
                                           d.len, net->now, body);
            assert(n <= sizeof body);
            if (n) {
                node->received++;
                node->body_len = n;
                memcpy(node->body, body, n);
            }
            return;
        }
    }
}

static void drain(Network *net)
{
    unsigned delivered = 0;
    while (net->count) {
        assert(delivered++ < DELIVER_LIMIT);
        deliver_one(net);
    }
}

static void tick(Network *net, double step)
{
    net->now += step;
    for (int i = 0; i < NODES; i++)
        if (net->node[i].session) lan_session_tick(net->node[i].session, net->now);
    drain(net);
}

static void open_host(Network *net, uint32_t room)
{
    Node *host = &net->node[0];
    host->session = lan_session_open(room, NULL, net->now, emit, host);
    assert(host->session && lan_session_pin(host->session));
}

static void open_guest(Network *net, int k, uint32_t room)
{
    Node *guest = &net->node[k];
    assert(k > 0 && k < NODES && !guest->session);
    guest->session = lan_session_open(room, &net->node[0].address, net->now, emit, guest);
    assert(guest->session);
}

static void wait_compare(Network *net, int k)
{
    Node *host = &net->node[0], *guest = &net->node[k];
    for (int i = 0; i < 300 &&
         lan_session_state(guest->session, &host->address) != LAN_SESSION_COMPARE; i++)
        tick(net, .05);
    assert(lan_session_state(guest->session, &host->address) == LAN_SESSION_COMPARE);
    assert(lan_session_pin(guest->session));
    assert(!memcmp(lan_session_pin(host->session), lan_session_pin(guest->session), LAN_PIN_BYTES));
}

static void confirm_guest(Network *net, int k)
{
    Node *host = &net->node[0], *guest = &net->node[k];
    unsigned char pin[LAN_PIN_BYTES];
    memcpy(pin, lan_session_pin(guest->session), sizeof pin);
    assert(lan_session_confirm(guest->session, pin));
    for (int i = 0; i < 100 &&
         lan_session_state(host->session, &guest->address) != LAN_SESSION_READY; i++)
        tick(net, .05);
    assert(lan_session_state(guest->session, &host->address) == LAN_SESSION_READY);
    assert(lan_session_state(host->session, &guest->address) == LAN_SESSION_READY);
    lan_session_admit(host->session, &guest->address);
    lan_session_admit(guest->session, &host->address);
}

static void send_check(Network *net, int from, int to, size_t n, unsigned char seed)
{
    Node *sender = &net->node[from], *receiver = &net->node[to];
    unsigned char body[LAN_SESSION_BODY];
    unsigned previous = receiver->received;
    assert(n && n <= sizeof body);
    for (size_t i = 0; i < n; i++) body[i] = (unsigned char)(seed + i * 17u);
    assert(lan_session_send(sender->session, &receiver->address, body, n));
    drain(net);
    assert(receiver->received == previous + 1);
    assert(receiver->body_len == n && !memcmp(receiver->body, body, n));
}

static void close_node(Network *net, int k)
{
    Node *node = &net->node[k];
    if (node->session) lan_session_close(node->session);
    node->session = NULL;
}

int main(void)
{
    Network *net = calloc(1, sizeof *net);
    unsigned char first_pin[LAN_PIN_BYTES];
    static const unsigned char early[] = {1, 2, 3};
    assert(net);
    for (int i = 0; i < NODES; i++) {
        net->node[i].net = net;
        net->node[i].address.addr[0] = 192;
        net->node[i].address.addr[1] = 168;
        net->node[i].address.addr[2] = 23;
        net->node[i].address.addr[3] = (unsigned char)(i + 1);
        net->node[i].address.port = (uint16_t)(23017 + i);
    }

    open_host(net, 1);
    memcpy(first_pin, lan_session_pin(net->node[0].session), sizeof first_pin);
    open_guest(net, 1, 1);
    lan_session_tick(net->node[1].session, net->now);
    assert(net->count);
    deliver_one(net);
    assert(lan_session_state(net->node[0].session, &net->node[1].address) == LAN_SESSION_CLOSED);
    drain(net);
    wait_compare(net, 1);
    assert(!lan_session_send(net->node[1].session, &net->node[0].address, early, sizeof early));
    confirm_guest(net, 1);
    send_check(net, 1, 0, 3, 5);
    send_check(net, 1, 0, 3, 9);
    send_check(net, 0, 1, LAN_SESSION_BODY, 11);
    send_check(net, 1, 0, LAN_SESSION_BODY, 19);
    assert(net->max_wire <= LAN_SESSION_WIRE);
    printf("private room payload %d, largest datagram %zu of %d bytes\n",
           LAN_SESSION_BODY, net->max_wire, LAN_SESSION_WIRE);

    open_guest(net, 2, 1);
    lan_session_tick(net->node[2].session, net->now);
    assert(net->count);
    discard_one(net); /* A normal lost datagram is recovered by the timer. */
    wait_compare(net, 2);
    confirm_guest(net, 2);
    send_check(net, 2, 0, 7, 23);
    send_check(net, 0, 2, 7, 29);

    for (int i = 0; i < 1300; i++) tick(net, .1);
    assert(lan_session_state(net->node[0].session, &net->node[1].address) == LAN_SESSION_READY);
    assert(lan_session_state(net->node[1].session, &net->node[0].address) == LAN_SESSION_READY);
    assert(lan_session_state(net->node[0].session, &net->node[2].address) == LAN_SESSION_READY);
    send_check(net, 1, 0, 7, 31);

    close_node(net, 1);
    lan_session_drop(net->node[0].session, &net->node[1].address);
    drain(net);
    open_guest(net, 1, 1);
    wait_compare(net, 1);
    assert(!memcmp(first_pin, lan_session_pin(net->node[1].session), LAN_PIN_BYTES));
    confirm_guest(net, 1);
    send_check(net, 1, 0, 7, 37);

    close_node(net, 1);
    lan_session_drop(net->node[0].session, &net->node[1].address);
    drain(net);
    open_guest(net, 1, 1);
    close_node(net, 1); /* Cancelling before confirmation leaves no usable guest. */
    drain(net);
    lan_session_drop(net->node[0].session, &net->node[1].address);
    open_guest(net, 1, 1);
    for (int i = 0; i < 200; i++) {
        net->now += .1;
        lan_session_tick(net->node[1].session, net->now);
        while (net->count) discard_one(net);
    }
    assert(lan_session_state(net->node[1].session, &net->node[0].address) == LAN_SESSION_CLOSED);
    close_node(net, 1);
    close_node(net, 2);
    close_node(net, 0);
    while (net->count) discard_one(net);

    open_host(net, 2);
    assert(memcmp(first_pin, lan_session_pin(net->node[0].session), LAN_PIN_BYTES));
    close_node(net, 0);
    free(net);
    puts("private room session checks passed");
    return 0;
}
