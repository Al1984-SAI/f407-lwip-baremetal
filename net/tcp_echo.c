/**
 * @file    tcp_echo.c
 * @brief   TCP echo server (RFC 862) on lwIP raw API, NO_SYS superloop.
 *
 * Every received byte is sent back. When the send buffer is full the
 * received pbuf chain is kept and flushed from the 'sent' and 'poll'
 * callbacks, so no data is lost and the receive window is opened only
 * after the data has been queued for sending (natural flow control).
 */
#include <stddef.h>
#include "tcp_echo.h"
#include "lwip/tcp.h"
#include "lwip/memp.h"
#include "lwip/mem.h"

#define ECHO_MAX_CONN    4U
#define ECHO_POLL_TICKS  4U     /* tcp_poll interval: 4 x 500 ms */

typedef enum {
    ES_FREE = 0,
    ES_ACCEPTED,
    ES_CLOSING
} echo_state_t;

typedef struct {
    echo_state_t    state;
    struct tcp_pcb *pcb;
    struct pbuf    *pending;    /* received but not yet queued for sending */
} echo_conn_t;

static echo_conn_t s_conn[ECHO_MAX_CONN];
static uint32_t    s_bytes;
static uint32_t    s_connections;

static echo_conn_t *conn_alloc(void)
{
    uint32_t i;
    for (i = 0U; i < ECHO_MAX_CONN; i++) {
        if (s_conn[i].state == ES_FREE) {
            s_conn[i].pending = NULL;
            return &s_conn[i];
        }
    }
    return NULL;
}

static void conn_free(echo_conn_t *es)
{
    if (es->pending != NULL) {
        pbuf_free(es->pending);
        es->pending = NULL;
    }
    es->pcb   = NULL;
    es->state = ES_FREE;
}

static void conn_close(struct tcp_pcb *pcb, echo_conn_t *es)
{
    tcp_arg(pcb, NULL);
    tcp_recv(pcb, NULL);
    tcp_sent(pcb, NULL);
    tcp_err(pcb, NULL);
    tcp_poll(pcb, NULL, 0U);
    if (es != NULL) {
        conn_free(es);
    }
    if (tcp_close(pcb) != ERR_OK) {
        tcp_abort(pcb);
    }
}

/* Queue as much of es->pending as fits into the TCP send buffer. */
static void echo_flush(struct tcp_pcb *pcb, echo_conn_t *es)
{
    while (es->pending != NULL) {
        struct pbuf *p   = es->pending;
        const u16_t  len = p->len;
        err_t        err;

        if (len > tcp_sndbuf(pcb)) {
            break;                                  /* wait for 'sent' */
        }
        err = tcp_write(pcb, p->payload, len, TCP_WRITE_FLAG_COPY);
        if (err == ERR_MEM) {
            break;                                  /* retry later */
        }
        if (err != ERR_OK) {
            break;
        }
        /* Detach the first pbuf of the chain and release it */
        es->pending = p->next;
        if (es->pending != NULL) {
            pbuf_ref(es->pending);
        }
        pbuf_free(p);                               /* frees only 'p' (ref of next kept) */

        tcp_recved(pcb, len);                       /* open receive window */
        s_bytes += len;
    }
    (void)tcp_output(pcb);
}

static err_t echo_recv(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t err)
{
    echo_conn_t *es = (echo_conn_t *)arg;

    if (p == NULL) {                                /* remote closed */
        if ((es != NULL) && (es->pending != NULL)) {
            es->state = ES_CLOSING;                 /* close after flushing */
            echo_flush(pcb, es);
            if (es->pending == NULL) {
                conn_close(pcb, es);
            }
        } else {
            conn_close(pcb, es);
        }
        return ERR_OK;
    }
    if ((err != ERR_OK) || (es == NULL)) {
        pbuf_free(p);
        return ERR_OK;
    }

    if (es->pending == NULL) {
        es->pending = p;
    } else {
        pbuf_cat(es->pending, p);
    }
    echo_flush(pcb, es);
    return ERR_OK;
}

static err_t echo_sent(void *arg, struct tcp_pcb *pcb, u16_t len)
{
    echo_conn_t *es = (echo_conn_t *)arg;
    (void)len;

    if (es != NULL) {
        echo_flush(pcb, es);
        if ((es->state == ES_CLOSING) && (es->pending == NULL)) {
            conn_close(pcb, es);
        }
    }
    return ERR_OK;
}

static err_t echo_poll(void *arg, struct tcp_pcb *pcb)
{
    echo_conn_t *es = (echo_conn_t *)arg;

    if (es == NULL) {
        tcp_abort(pcb);
        return ERR_ABRT;
    }
    echo_flush(pcb, es);
    if ((es->state == ES_CLOSING) && (es->pending == NULL)) {
        conn_close(pcb, es);
    }
    return ERR_OK;
}

static void echo_err(void *arg, err_t err)
{
    echo_conn_t *es = (echo_conn_t *)arg;
    (void)err;
    /* pcb is already freed by lwIP here */
    if (es != NULL) {
        conn_free(es);
    }
}

static err_t echo_accept(void *arg, struct tcp_pcb *newpcb, err_t err)
{
    echo_conn_t *es;
    (void)arg;

    if ((err != ERR_OK) || (newpcb == NULL)) {
        return ERR_VAL;
    }
    es = conn_alloc();
    if (es == NULL) {
        tcp_abort(newpcb);
        return ERR_ABRT;
    }
    es->state = ES_ACCEPTED;
    es->pcb   = newpcb;
    s_connections++;

    tcp_setprio(newpcb, TCP_PRIO_MIN);
    tcp_arg(newpcb, es);
    tcp_recv(newpcb, echo_recv);
    tcp_sent(newpcb, echo_sent);
    tcp_err(newpcb, echo_err);
    tcp_poll(newpcb, echo_poll, ECHO_POLL_TICKS);
    tcp_nagle_disable(newpcb);                      /* interactive echo */
    return ERR_OK;
}

bool tcp_echo_init(uint16_t port)
{
    struct tcp_pcb *pcb = tcp_new_ip_type(IPADDR_TYPE_V4);

    if (pcb == NULL) {
        return false;
    }
    if (tcp_bind(pcb, IP_ANY_TYPE, port) != ERR_OK) {
        tcp_abort(pcb);
        return false;
    }
    pcb = tcp_listen_with_backlog(pcb, ECHO_MAX_CONN);
    if (pcb == NULL) {
        return false;
    }
    tcp_accept(pcb, echo_accept);
    return true;
}

uint32_t tcp_echo_bytes(void)
{
    return s_bytes;
}

uint32_t tcp_echo_connections(void)
{
    return s_connections;
}
