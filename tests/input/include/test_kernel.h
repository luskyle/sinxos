#pragma once
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdatomic.h>
#define FAR
#define CODE
#ifndef EUCLEAN
#define EUCLEAN 117
#endif
#define NXMUTEX_INITIALIZER PTHREAD_MUTEX_INITIALIZER
typedef pthread_mutex_t mutex_t;
typedef uint32_t pollevent_t;
#define POLLIN 1u
#define POLLERR 8u
#define POLLHUP 16u
struct pollfd { int fd; pollevent_t events, revents; void *priv; };
struct inode { void *i_private; };
struct file { struct inode *f_inode; void *f_priv; int f_oflags; };
struct file_operations
{
 int (*open)(struct file *);
 int (*close)(struct file *);
 ssize_t (*read)(struct file *, char *, size_t);
 ssize_t (*write)(struct file *, const char *, size_t);
 int (*poll)(struct file *, struct pollfd *, bool);
 int (*unlink)(struct inode *);
};
extern _Thread_local bool test_irq;
extern _Thread_local bool test_locked, force_owned;
extern _Thread_local mutex_t *held_mutexes[8];
extern _Thread_local unsigned int held_mutex_count;
extern _Thread_local unsigned int critical_depth;
typedef unsigned long irqstate_t;
static inline irqstate_t enter_critical_section(void) { return critical_depth++; }
static inline void leave_critical_section(irqstate_t flags) { assert(critical_depth==flags+1);critical_depth=flags; }
extern int lock_error, unlock_error, alloc_error, sem_error;
extern _Thread_local int scheduler_depth;
extern void (*release_observer)(void);
extern unsigned int allocations;
extern atomic_int blocked_waiters;
extern void (*input_model_lock_observer)(void);
static inline bool up_interrupt_context(void) { return test_irq; }
static inline int nxmutex_lock(mutex_t *m)
{ if(input_model_lock_observer)input_model_lock_observer();
  if(lock_error){return lock_error;}assert(held_mutex_count<8);
  for(unsigned int i=0;i<held_mutex_count;i++)assert(held_mutexes[i]!=m);
  int r=pthread_mutex_lock(m);if(!r){held_mutexes[held_mutex_count++]=m;test_locked=true;}return -r; }
static inline bool nxmutex_is_hold(mutex_t *m)
{ if(force_owned)return true;for(unsigned int i=0;i<held_mutex_count;i++)if(held_mutexes[i]==m)return true;return false; }
static inline int sched_lock(void) { assert(scheduler_depth==0);scheduler_depth++;return 0; }
static inline int sched_unlock(void)
{ assert(scheduler_depth==1);scheduler_depth--;if(release_observer){void(*f)(void)=release_observer;release_observer=NULL;f();}return 0; }
static inline int nxmutex_unlock(mutex_t *m)
{ assert(test_locked&&scheduler_depth==1&&held_mutex_count&&held_mutexes[held_mutex_count-1]==m);
  held_mutex_count--;test_locked=held_mutex_count!=0;int ret=-pthread_mutex_unlock(m);return unlock_error?unlock_error:ret; }
static inline void *kmm_zalloc(size_t n)
{ if(alloc_error)return NULL; void *p=calloc(1,n); if(p)allocations++; return p; }
static inline void kmm_free(void *p)
{ assert(p && allocations); allocations--; free(p); }
static inline int nxsem_init(sem_t *s,int p,unsigned int v)
{ if(sem_error)return sem_error; return sem_init(s,p,v)==0?0:-errno; }
static inline int nxsem_destroy(sem_t *s) { return sem_destroy(s)==0?0:-errno; }
static inline int nxsem_wait(sem_t *s) { assert(!test_locked); atomic_fetch_add(&blocked_waiters,1); int ret=sem_wait(s)==0?0:-errno; atomic_fetch_sub(&blocked_waiters,1); return ret; }
static inline int nxsem_post(sem_t *s) { return sem_post(s)==0?0:-errno; }
static inline int nxsem_get_value(sem_t *s,int *v) { return sem_getvalue(s,v)==0?0:-errno; }
static inline void poll_notify(struct pollfd **fds,unsigned int n,pollevent_t events)
{ for(unsigned int i=0;i<n;i++)if(fds[i])fds[i]->revents|=events&(fds[i]->events|POLLERR|POLLHUP); }
int register_driver(const char *,const struct file_operations *,mode_t,void *);
int unregister_driver(const char *);
