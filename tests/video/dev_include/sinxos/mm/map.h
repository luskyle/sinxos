#pragma once

#include <stdbool.h>
#include <stddef.h>

struct task_group_s;
struct mm_map_s;

struct mm_map_entry_s
{
  struct mm_map_entry_s *flink;
  void *vaddr;
  size_t length;
  long offset;
  int prot;
  int flags;
  union
  {
    void *p;
    int i;
  } priv;
  int (*msync)(struct mm_map_entry_s *entry, void *start,
               size_t length, int flags);
  int (*munmap)(struct task_group_s *group,
                struct mm_map_entry_s *entry, void *start, size_t length);
};

int mm_map_add(struct mm_map_s *mm, struct mm_map_entry_s *entry);
int mm_map_remove(struct mm_map_s *mm, struct mm_map_entry_s *entry);
