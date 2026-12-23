#include <stddef.h>
#include "list.h"

void slist_init(slist_t *l)
{
    if (!l) {
        return;
    }
    l->next = NULL;
}

void slist_add_head(slist_t *l, slist_t *n)
{
    if (!l || !n) {
        return;
    }
    n->next = l->next;
    l->next = n;
}

void slist_add_tail(slist_t *l, slist_t *n)
{
    if (!l || !n) {
        return;
    }
    while (l->next) {
        l = l->next;
    }

    /* append the node to the tail */
    l->next = n;
    n->next = NULL;
}

void slist_insert(slist_t *l, slist_t *next, slist_t *n)
{
    if (!l || !n) {
        return;
    }
    if (!next) {
        slist_add_tail(l, n);
        return;
    }

    while (l->next) {
        if (l->next == next) {
            l->next = n;
            n->next = next;
            return;
        }
        l = l->next;
    }
}

slist_t *slist_remove(slist_t *l, slist_t *n)
{
    if (!l || !n) {
        return l;
    }
    while (l->next && l->next != n) {
        l = l->next;
    }

    if (l->next != NULL) {
        l->next = l->next->next;
    }

    return l;
}

unsigned int slist_len(const slist_t *l)
{
    unsigned int len = 0;
    const slist_t *list = l ? l->next : NULL;

    while (list != NULL) {
        list = list->next;
        len++;
    }

    return len;
}

unsigned int slist_contains(slist_t *l, slist_t *n)
{
    if (!l || !n) {
        return 0;
    }
    while (l->next) {
        if (l->next == n) {
            return 1;
        }
        l = l->next;
    }

    return 0;
}

slist_t *slist_head(slist_t *l)
{
    return l ? l->next : NULL;
}

slist_t *slist_tail(slist_t *l)
{
    if (!l) {
        return NULL;
    }
    while (l->next) {
        l = l->next;
    }

    return l;
}

slist_t *slist_next(slist_t *n)
{
    return n ? n->next : NULL;
}

int slist_isempty(slist_t *l)
{
    return (!l || l->next == NULL);
}
