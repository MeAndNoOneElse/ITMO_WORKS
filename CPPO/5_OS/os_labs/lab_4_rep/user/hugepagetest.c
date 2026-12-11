#include "kernel/types.h"
#include "user/user.h"

// Тест поддержки больших страниц (huge pages / superpages, 2 MiB).
// Проверяет:
//   1. Выделение 4×2 MiB через sbrk с выравниванием на границу мегастраницы.
//   2. Наследование данных при fork (копирование whole 2 MiB).
//   3. Изоляцию памяти родителя и ребёнка после записи.
//   4. Частичное освобождение (sbrk(-PGSIZE)) — мегастраница разбивается на 4-KiB.
//   5. Отрастание после частичного освобождения — новая страница обнулена.
//   6. Освобождение всего выделенного диапазона.
#define SUPERPGSIZE (2 * 1024 * 1024)
#define TEST_PGSIZE 4096
#define TEST_SUPERPAGES 4

static uint64
value_at(uint64 offset)
{
  return 0x9e3779b97f4a7c15ULL ^ (offset * 0x100000001b3ULL);
}

static void
fail(char *message)
{
  printf("hugepagetest: FAIL: %s\n", message);
  exit(1);
}

int
main(void)
{
  uint64 oldbrk = (uint64)sbrk(0);
  int align = (int)((SUPERPGSIZE - oldbrk % SUPERPGSIZE) % SUPERPGSIZE);
  if (align && sbrk(align) == SBRK_ERROR)
    fail("could not align the heap");

  char *start = sbrk(TEST_SUPERPAGES * SUPERPGSIZE);
  if (start == SBRK_ERROR)
    fail("could not allocate megapages");
  if ((uint64)start % SUPERPGSIZE != 0)
    fail("heap allocation is not megapage-aligned");

  uint64 size = TEST_SUPERPAGES * SUPERPGSIZE;
  for (uint64 offset = 0; offset < size; offset += TEST_PGSIZE)
    *(uint64 *)(start + offset) = value_at(offset);

  int pid = fork();
  if (pid < 0)
    fail("fork failed");
  if (pid == 0) {
    for (uint64 offset = 0; offset < size; offset += TEST_PGSIZE) {
      uint64 *word = (uint64 *)(start + offset);
      if (*word != value_at(offset))
        fail("child did not inherit megapage data");
      *word = ~value_at(offset);
    }
    exit(0);
  }

  int status = -1;
  if (wait(&status) != pid || status != 0)
    fail("child failed");
  for (uint64 offset = 0; offset < size; offset += TEST_PGSIZE) {
    if (*(uint64 *)(start + offset) != value_at(offset))
      fail("child writes changed parent memory");
  }

  // Shrinking into a megapage must split it; regrowth must return a zeroed page.
  if (sbrk(-TEST_PGSIZE) != start + size)
    fail("could not partially unmap a megapage");
  char *tail = sbrk(TEST_PGSIZE);
  if (tail != start + size - TEST_PGSIZE)
    fail("could not regrow after partial unmap");
  for (int i = 0; i < TEST_PGSIZE; i++)
    if (tail[i] != 0)
      fail("regrown page was not zeroed");

  if (sbrk(-(align + size)) == SBRK_ERROR)
    fail("could not free test allocation");
  printf("hugepagetest: PASS\n");
  exit(0);
}
