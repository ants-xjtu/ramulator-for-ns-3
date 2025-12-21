#include "example/example_ifce.h"

namespace Ramulator {

class ComplicatedImpl : public ExampleIfce, public Implementation {
  RAMULATOR_REGISTER_IMPLEMENTATION(ExampleIfce, ComplicatedImpl, "ComplicatedImpl", "An example of a complicated implementation class.");
  public:
    void init() override {};
    void special_function();
}; 

}        // namespace Ramulator