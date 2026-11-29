#include <RuntimeState.h>

#include <cstddef>
#include <cstdint>
#include <utility>

#include "platform_stubs.h"
#include "test_utils.h"

namespace {
int live = 0;

struct Resource {
  int value = 7;
  Resource() { ++live; }
  ~Resource() { --live; }
};

struct alignas(64) AlignedResource {
  int value = 9;
};
}  // namespace

int main() {
  TestUtils::TestRunner runner("RuntimeState");
  {
    RuntimeState<Resource> state;
    runner.expectTrue(!state && live == 0, "state starts empty");
    testSetLargestFreeBlock(sizeof(Resource) - 1);
    runner.expectTrue(!state.create() && !state && live == 0, "small free block rejects allocation");
    testResetLargestFreeBlock();
    testHeapCapsAlignedAllocationFailure() = true;
    runner.expectTrue(!state.create() && !state && live == 0, "allocation failure leaves state empty");
    testHeapCapsAlignedAllocationFailure() = false;
    if (!runner.expectTrue(state.create() && live == 1, "state creates resource")) return 1;
    const size_t frees = testHeapCapsFreeCount();
    state->value = 42;
    testSetLargestFreeBlock(0);
    runner.expectTrue(state.create() && state->value == 42 && live == 1, "create reuses resource");
    RuntimeState<Resource> moved = std::move(state);
    runner.expectTrue(!state && moved && moved->value == 42 && live == 1, "move construction transfers resource");
    state = std::move(moved);
    runner.expectTrue(state && !moved && live == 1, "move assignment transfers resource");
    state.reset();
    runner.expectTrue(!state && live == 0, "reset destroys resource");
    runner.expectEq(frees + 1, testHeapCapsFreeCount(), "reset frees allocation once");
    state.reset();
    testResetLargestFreeBlock();
    if (runner.expectTrue(state.create(), "state creates resource after reset"))
      runner.expectTrue(state->value == 7 && live == 1, "recreated resource has initial value");
  }
  runner.expectEq(0, live, "destructor destroys resource");
  const size_t frees = testHeapCapsFreeCount();
  {
    RuntimeState<AlignedResource> aligned;
    if (runner.expectTrue(aligned.create(), "aligned resource allocation succeeds")) {
      runner.expectTrue(reinterpret_cast<std::uintptr_t>(aligned.get()) % alignof(AlignedResource) == 0,
                        "resource meets alignment");
      runner.expectEq(9, aligned->value, "aligned resource has initial value");
    }
  }
  runner.expectEq(frees + 1, testHeapCapsFreeCount(), "destructor frees aligned resource");
  return runner.allPassed() ? 0 : 1;
}
