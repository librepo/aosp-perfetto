#include <vector>
#include <stdio.h>

class Foo {
  public:
    Foo() { printf("2 ctor\n"); }
    ~Foo() { printf("2 dtor\n"); }

    std::vector<int> fields;
};

void Repro2Dummy();

void Repro2Dummy() {
  Foo y;
  printf("print from file 2: %zu\n", y.fields.size());
}
