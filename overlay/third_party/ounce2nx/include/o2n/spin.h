#pragma once

/*
 * Spinlock usable from any thread, including game threads that have no libnx
 * thread state (libnx Mutex reads the owner handle from libnx's TLS block, so
 * it cannot be used there). After a short spin the waiter yields to any
 * thread, so a lower-priority holder can still run.
 */

#include <stdatomic.h>
#include <stdbool.h>

typedef struct {
    atomic_int v;
} O2nSpin;

#define O2N_SPIN_INIT {0}

void o2n_spin_yield(void);

static inline void o2n_spin_lock(O2nSpin *l)
{
    int n = 0;
    while (atomic_exchange_explicit(&l->v, 1, memory_order_acquire)) {
        if (++n >= 64) {
            o2n_spin_yield();
            n = 0;
        }
    }
}

/* Takes the lock only if it is free; whether it did. */
static inline bool o2n_spin_trylock(O2nSpin *l)
{
    return !atomic_exchange_explicit(&l->v, 1, memory_order_acquire);
}

static inline void o2n_spin_unlock(O2nSpin *l)
{
    atomic_store_explicit(&l->v, 0, memory_order_release);
}
