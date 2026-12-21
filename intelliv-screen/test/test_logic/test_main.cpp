// Native Unity tests for lib/IntvLogic (no Arduino). Run: pio test -e native
#include <unity.h>
#include "IntvLogic.h"

void setUp() {}
void tearDown() {}

// --- axis shaping (Task 3) ---
void test_axis_centre_is_zero()      { TEST_ASSERT_EQUAL_INT8(0, intv::axisValue(13200, 13200, 26400, true)); }
void test_axis_full_right_is_127()   { TEST_ASSERT_EQUAL_INT8(127, intv::axisValue(26400, 13200, 26400, false)); }
void test_axis_full_left_is_m127()   { TEST_ASSERT_EQUAL_INT8(-127, intv::axisValue(0, 13200, 26400, false)); }
void test_axis_half_right()          { TEST_ASSERT_INT8_WITHIN(1, 64, intv::axisValue(19800, 13200, 26400, false)); }
void test_axis_overrange_clamps()    { TEST_ASSERT_EQUAL_INT8(127, intv::axisValue(27000, 13200, 26400, false)); }
void test_deadzone_edge()            { TEST_ASSERT_TRUE(intv::inDeadZone(900, 0, 967)); TEST_ASSERT_FALSE(intv::inDeadZone(1000, 0, 967)); }

// Bench orientation: the stick's raw +X points to the top of the screen and
// raw +Y to the right. HID wants +X right and +Y down.
void test_stick_rotation_up_is_minus_y() { int8_t hx, hy; intv::mapStick(127, 0, intv::STICK_ROT_90, hx, hy); TEST_ASSERT_EQUAL_INT8(0, hx); TEST_ASSERT_EQUAL_INT8(-127, hy); }
void test_stick_rotation_right_is_plus_x() { int8_t hx, hy; intv::mapStick(0, 127, intv::STICK_ROT_90, hx, hy); TEST_ASSERT_EQUAL_INT8(127, hx); TEST_ASSERT_EQUAL_INT8(0, hy); }
void test_stick_rotation_none()          { int8_t hx, hy; intv::mapStick(50, -60, intv::STICK_ROT_0, hx, hy); TEST_ASSERT_EQUAL_INT8(50, hx); TEST_ASSERT_EQUAL_INT8(-60, hy); }

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_axis_centre_is_zero);
  RUN_TEST(test_axis_full_right_is_127);
  RUN_TEST(test_axis_full_left_is_m127);
  RUN_TEST(test_axis_half_right);
  RUN_TEST(test_axis_overrange_clamps);
  RUN_TEST(test_deadzone_edge);
  RUN_TEST(test_stick_rotation_up_is_minus_y);
  RUN_TEST(test_stick_rotation_right_is_plus_x);
  RUN_TEST(test_stick_rotation_none);
  return UNITY_END();
}
