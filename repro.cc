#include <dlfcn.h>
#include <stdio.h>
#include <unistd.h>
#include <map>

int main() {
  {
    std::multimap<long, long> symbols;
    for (long i = 0; i < 494245; i++) {
      symbols.emplace(i, 0);
    }
    symbols.clear();
    // Here symbols is destroyed by going out of scope.
  }

  using MalloptType = void (*)(int, int);
  for (int i = 0; i < 5; i++) {
    sleep(1);
    char cmd[128];
    sprintf(cmd, "cat /proc/%d/smaps_rollup | grep Private_Dirty", getpid());
    system(cmd);
    printf("\nCalling M_PURGE\n\n");
    fflush(stdout);
    void* ptr = dlsym(RTLD_DEFAULT, "mallopt");
    reinterpret_cast<MalloptType>(ptr)(-101 /*M_PURGE*/, 0);
  }
  return 0;
}

