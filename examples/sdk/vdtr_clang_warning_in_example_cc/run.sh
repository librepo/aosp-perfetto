clang++ -Wweak-vtables -std=c++11 -c dsb.cc -o build/dsb.o
clang++ -Wweak-vtables -std=c++11 -c main.cc -o build/main.o
clang++ build/main.o build/dsb.o -o build/main
./build/main
