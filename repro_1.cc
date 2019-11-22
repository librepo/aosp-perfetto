#include <stdio.h>

class Foo {
  public:
    int x = 1;
    int y = 2;
    int z = 3;

    Foo() { printf("1 ctor\n"); }
    ~Foo() { printf("1 dtor\n"); }
};


void Repro2Dummy();

int main() {
  Repro2Dummy();
  Foo x;
  printf("print from file 1: %d\n", x.x);
}
