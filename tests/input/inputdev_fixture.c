/****************************************************************************
 * tests/input/inputdev_fixture.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Real input upper/adapter and worker; model only OS/VFS/work queue. This
 * fixture can also be linked across TUs to the real BSP/class/xHCI fixture.
 ****************************************************************************/

#define main input_upper_base_main
#include "test_input.c"
#undef main
#include "sinxos/libs/wqueue.h"
#include "drivers/input/usb_hid_inputdev.h"
#include "inputdev_fixture.h"

struct kwork_wqueue_s { bool live; };
static struct kwork_wqueue_s model_queue;
static struct work_s *model_work;
static bool model_running;
static int queue_error, cancel_error, free_error;
static bool create_error;
static unsigned long queue_delay;
static unsigned int queued, canceled, freed;

struct kwork_wqueue_s *work_queue_create(const char *name, int priority,
                                        void *stack, int size, int threads)
{
  assert(test_locked && !strcmp(name,"usbhid") && priority==96 &&
         !stack && size==8192 && threads==1 && !model_queue.live);
  if(create_error)return NULL;
  model_queue.live=true;return &model_queue;
}

int work_queue_free(struct kwork_wqueue_s *q)
{
  assert(q==&model_queue && q->live && !model_running && !model_work);
  if(free_error)return free_error;
  q->live=false;freed++;return 0;
}

int work_queue_wq(struct kwork_wqueue_s *q,struct work_s *w,
                  void (*worker)(void *),void *arg,unsigned long delay)
{
  assert(critical_depth && q==&model_queue && q->live &&
         work_available(w) && !model_work && worker);
  if(queue_error)return queue_error;
  w->worker=worker;w->arg=arg;model_work=w;
  queue_delay=delay;queued++;return 0;
}

int work_cancel_sync_wq(struct kwork_wqueue_s *q,struct work_s *w)
{
  assert(q==&model_queue && q->live && !model_running);
  canceled++;
  if(cancel_error && cancel_error!=1 && cancel_error!=-ENOENT)return cancel_error;
  if(model_work){assert(model_work==w);w->worker=NULL;model_work=NULL;}
  return cancel_error;
}

bool inputdev_model_tick(void)
{
  assert(!test_locked && !critical_depth && !model_running);
  if(!model_work)return false;
  struct work_s *w=model_work;
  void (*worker)(void *)=w->worker;void *arg=w->arg;
  model_work=NULL;w->worker=NULL;model_running=true;
  worker(arg);
  model_running=false;
  assert(!test_locked && !critical_depth && !scheduler_depth);
  return true;
}

static struct model_node_s *reader_node;
static struct file reader_file;
static int file_close_error;
void inputdev_model_file_close_error(int error){file_close_error=error;}

static struct model_node_s *file_node(struct file *file)
{
  for(unsigned int i=0;i<node_count;i++)
    if(file->f_inode==&nodes[i].inode)return &nodes[i];
  assert(0);return NULL;
}
int file_open(struct file *file,const char *path,int flags,...)
{
  struct model_node_s *n=named(path);
  if(!n)return -ENOENT;
  *file=(struct file){.f_inode=&n->inode,.f_oflags=flags};
  return n->ops->open(file);
}
ssize_t file_read(struct file *file,void *data,size_t size)
{ return file_node(file)->ops->read(file,data,size); }
int file_close(struct file *file)
{ return file_close_error?file_close_error:file_node(file)->ops->close(file); }

static uint64_t (*model_now)(void);
static int (*model_sleep)(unsigned int);
void inputdev_model_clock(uint64_t (*now_ms)(void),int (*sleep_us)(unsigned int))
{ model_now=now_ms;model_sleep=sleep_us; }
int clock_systime_timespec(struct timespec *ts)
{
  assert(model_now);
  uint64_t ms=model_now();
  ts->tv_sec=ms/1000;ts->tv_nsec=(ms%1000)*1000000;return 0;
}
int nxsig_usleep(unsigned int us)
{ assert(model_sleep);return model_sleep(us); }

void inputdev_model_reader_open(const char *path)
{
  assert(!reader_node);reader_node=named(path);assert(reader_node);
  reader_file=opened(reader_node,O_RDONLY|O_NONBLOCK);
}

int inputdev_model_reader_read(void *data,size_t size)
{
  assert(reader_node);
  return reader_node->ops->read(&reader_file,data,size);
}

void inputdev_model_reader_close(void)
{
  assert(reader_node);
  assert(!reader_node->ops->close(&reader_file));reader_node=NULL;
}

void inputdev_model_unlink(const char *path)
{
  assert(!unregister_driver(path));
}

void inputdev_model_assert_clean(void)
{
  assert(!allocations && !model_queue.live && !model_work && !reader_node);
}

int inputdev_model_register(unsigned int protocol,unsigned int capacity,
                           const struct inputdev_model_ops_s *ops,
                           void (*lock_observer)(void))
{
  input_model_lock_observer=lock_observer;
  const struct usb_hid_inputdev_config_s c=
    {.protocol=protocol,.path="/dev/hid-test",.queue_events=capacity,
     .interval_ms=1,.open=ops->open,.submit=ops->submit,.poll=ops->poll,
     .read=ops->read,.close=ops->close,.release=ops->release,.retire=ops->retire,
     .keepalive=ops->keepalive,.context=ops->context};
  return usb_hid_inputdev_register(&c);
}

void inputdev_model_observe(void (*lock_observer)(void))
{ input_model_lock_observer=lock_observer; }

static void fail_outer_unlock(void) { unlock_error=-EIO; }
void inputdev_model_fail_outer_unlock(void) { release_observer=fail_outer_unlock; }
void inputdev_model_clear_unlock_error(void) { unlock_error=0; }

struct inputdev_model_status_s inputdev_model_status(void)
{
  struct usb_hid_inputdev_stats_s s;
  assert(!usb_hid_inputdev_statistics(&s));
  return (struct inputdev_model_status_s)
    {.closed=s.closed,.pending=s.pending_event,.events=s.events,
     .releases=s.releases,.errors=s.error_events,
     .operation_error=s.operation_error,.cleanup_error=s.cleanup_error};
}

void inputdev_model_expect_key(uint32_t code,uint32_t type)
{
  struct keyboard_event_s e;
  assert(inputdev_model_reader_read(&e,sizeof(e))==sizeof(e));
  assert(e.code==code && e.type==type);
}

void inputdev_model_expect_mouse(unsigned int buttons,int x,int y)
{
  struct mouse_report_s r;
  assert(inputdev_model_reader_read(&r,sizeof(r))==sizeof(r));
  assert(r.buttons==buttons && r.x==x && r.y==y);
#ifdef CONFIG_INPUT_MOUSE_WHEEL
  assert(!r.wheel);
#endif
}
