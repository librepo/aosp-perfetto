#include <dlfcn.h>
#include <stdio.h>
#include <unistd.h>
#include <map>

static void PrintMem() {
  fflush(stdout);
  char cmd[128];
  sprintf(cmd, "cat /proc/%d/smaps_rollup | grep Private_Dirty", getpid());
  system(cmd);
  printf("\n");
  fflush(stdout);
}

int main() {
  printf("Before filling the map:\n");
  PrintMem();

  {
    std::multimap<long, long> symbols;
    for (long i = 0; i < 500000; i++) {
      symbols.emplace(i, 0);
    }
    symbols.clear();
  }  // Here symbols is destroyed by going out of scope.

  printf("After filling and destroying the map:\n");
  PrintMem();

  void* ptr = dlsym(RTLD_DEFAULT, "mallopt");
  using MalloptType = void (*)(int, int);
  reinterpret_cast<MalloptType>(ptr)(-101 /*M_PURGE*/, 0);
  printf("After mallopt(M_PURGE):\n");
  PrintMem();

  return 0;
}
