#ifndef __LIST_H__
#define __LIST_H__

#include <stddef.h>
#include "hmi_config.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct slist_node {
    struct slist_node *next; /**< point to next node. */
} slist_t;

#define container_of(ptr, type, member) \
    ((type *)((char *)(ptr) - offsetof(type, member)))

#define slist_entry(node, type, member) \
    container_of(node, type, member)

#define slist_first_entry(ptr, type, member) \
    slist_entry((ptr)->next, type, member)

#define slist_tail_entry(ptr, type, member) \
    slist_entry(slist_tail(ptr), type, member)

#define slist_first_entry_or_null(ptr, type, member) \
    (slist_isempty(ptr) ? NULL : slist_first_entry(ptr, type, member))

#define slist_for_each(pos, head) \
    for (pos = (head)->next; pos != NULL; pos = pos->next)

#define slist_for_each_safe(pos, n, head) \
    for (pos = (head)->next, n = (pos ? pos->next : NULL); pos != NULL; \
         pos = n, n = (pos ? pos->next : NULL))

void slist_init(slist_t *l);
void slist_add_head(slist_t *l, slist_t *n);
void slist_add_tail(slist_t *l, slist_t *n);
void slist_insert(slist_t *l, slist_t *next, slist_t *n);
slist_t *slist_remove(slist_t *l, slist_t *n);
unsigned int slist_len(const slist_t *l);
unsigned int slist_contains(slist_t *l, slist_t *n);
slist_t *slist_head(slist_t *l);
slist_t *slist_tail(slist_t *l);
slist_t *slist_next(slist_t *n);
int slist_isempty(slist_t *l);

#ifdef __cplusplus
}
#endif

#endif
