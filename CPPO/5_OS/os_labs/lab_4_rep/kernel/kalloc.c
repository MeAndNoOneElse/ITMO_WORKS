// Physical memory allocator, for user processes,
// kernel stacks, page-table pages,
// and pipe buffers. Allocates whole 4096-byte pages.

#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "riscv.h"
#include "defs.h"

void freerange(void *pa_start, void *pa_end);

extern char end[]; // first address after kernel.
                   // defined by kernel.ld.

struct run {
  struct run *next;
};

struct {
  struct spinlock lock;
  struct run *freelist;
} kmem;

// Резерв небольшого пула выровненных 2-МБ областей под листья Sv39.
// Каждая мегастраница занимает 2 MiB непрерывной физической памяти.
// Пул берётся из конца физической памяти (перед PHYSTOP).
#define SUPERPGCOUNT 8
static uint64 superpg_start;
// Отдельный список свободных мегастраниц (не смешивается с 4-КБ страницами kmem).
struct {
  struct spinlock lock;
  struct run *freelist;
} superkmem;

void
kinit()
{
  initlock(&kmem.lock, "kmem");
  initlock(&superkmem.lock, "superkmem");
  // Начало резерва мегастраниц: выровнено вниз до SUPERPGSIZE, считая от PHYSTOP.
  superpg_start = SUPERPGROUNDDOWN(PHYSTOP - SUPERPGCOUNT * SUPERPGSIZE);
  if (superpg_start < PGROUNDUP((uint64)end))
    panic("kinit: no room for megapages");
  // Обычные 4-КБ страницы: от конца ядра (end) до начала резерва мегастраниц.
  freerange(end, (void *)superpg_start);
  // Все 2-МБ регионы резерва добавляем в пул superkmem.
  for (uint64 pa = superpg_start; pa + SUPERPGSIZE <= PHYSTOP;
       pa += SUPERPGSIZE)
    superfree((void *)pa);
}

void
freerange(void *pa_start, void *pa_end)
{
  char *p;
  p = (char *)PGROUNDUP((uint64)pa_start);
  for (; p + PGSIZE <= (char *)pa_end; p += PGSIZE)
    kfree(p);
}

// Free the page of physical memory pointed at by pa,
// which normally should have been returned by a
// call to kalloc().  (The exception is when
// initializing the allocator; see kinit above.)
void
kfree(void *pa)
{
  struct run *r;

  if (((uint64)pa % PGSIZE) != 0 || (char *)pa < end || (uint64)pa >= PHYSTOP)
    panic("kfree");

  // Fill with junk to catch dangling refs.
  memset(pa, 1, PGSIZE);

  r = (struct run *)pa;

  acquire(&kmem.lock);
  r->next = kmem.freelist;
  kmem.freelist = r;
  release(&kmem.lock);
}

// Allocate one 4096-byte page of physical memory.
// Returns a pointer that the kernel can use.
// Returns 0 if the memory cannot be allocated.
void *
kalloc(void)
{
  struct run *r;

  acquire(&kmem.lock);
  r = kmem.freelist;
  if (r)
    kmem.freelist = r->next;
  release(&kmem.lock);

  if (r)
    memset((char *)r, 5, PGSIZE); // fill with junk
  return (void *)r;
}

// Выделить одну физически выровненную 2 МиБ регион.
// Используется при росте процесса (sbrk)
void *
superalloc(void)
{
  struct run *r;

  acquire(&superkmem.lock);
  r = superkmem.freelist;
  if (r)
    superkmem.freelist = r->next;
  release(&superkmem.lock);

  if (r)
    memset((char *)r, 5, SUPERPGSIZE); // fill with junk
  return (void *)r;
}

// Вернуть 2 МиБ регион в пул мегастраниц.
void
superfree(void *pa)
{
  struct run *r;

  // Проверка выравнивания и принадлежности зарезервированному диапазону.
  if (((uint64)pa % SUPERPGSIZE) != 0 || (uint64)pa < superpg_start ||
      (uint64)pa + SUPERPGSIZE > PHYSTOP)
    panic("superfree");

  memset(pa, 1, SUPERPGSIZE);
  r = (struct run *)pa;
  acquire(&superkmem.lock);
  r->next = superkmem.freelist;
  superkmem.freelist = r;
  release(&superkmem.lock);
}
