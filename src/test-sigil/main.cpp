#include "debug/debug.h"
#include "value.h"

#include "runtime/vm.h"

int main(int argc, const char* argv[]) {
    Sigil::Interpreter vm;

    vm.interpret("test", "1 + 2");

  return 0;
}