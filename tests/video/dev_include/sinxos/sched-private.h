#pragma once

struct mm_map_s;
struct task_group_s;

#define get_group_mm(group) \
  ((void)(group), (struct mm_map_s *)1)
#define get_current_mm() ((struct mm_map_s *)1)
