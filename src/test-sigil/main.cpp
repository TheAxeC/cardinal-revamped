#include "debug/debug.h"

int main(int argc, const char* argv[]) {
  Sigil::ObjFn test;
  test.addReturn(1);
  test.addConstant(Sigil::Value{Sigil::VAL_TRUE, {0}}, 1);
  test.addConstant(Sigil::Value{Sigil::VAL_TRUE, {0}}, 2);
  test.addConstant(Sigil::Value{Sigil::VAL_TRUE, {0}}, 2);
  test.addReturn(4);

  Sigil::Debug::dumbCode(test);

  return 0;
}