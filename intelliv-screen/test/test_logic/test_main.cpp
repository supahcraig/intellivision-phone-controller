// Native Unity tests for lib/IntvLogic (no Arduino). Run: pio test -e native
#include <unity.h>
#include <string.h>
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
// 180: both axes flipped relative to ROT_0. 270: the bench layout turned around.
void test_stick_rotation_180_flips_both()  { int8_t hx, hy; intv::mapStick(50, -60, intv::STICK_ROT_180, hx, hy); TEST_ASSERT_EQUAL_INT8(-50, hx); TEST_ASSERT_EQUAL_INT8(60, hy); }
void test_stick_rotation_180_clamps_min()  { int8_t hx, hy; intv::mapStick(-128, -128, intv::STICK_ROT_180, hx, hy); TEST_ASSERT_EQUAL_INT8(127, hx); TEST_ASSERT_EQUAL_INT8(127, hy); }
void test_stick_rotation_270_up_is_plus_y(){ int8_t hx, hy; intv::mapStick(127, 0, intv::STICK_ROT_270, hx, hy); TEST_ASSERT_EQUAL_INT8(0, hx); TEST_ASSERT_EQUAL_INT8(127, hy); }
void test_stick_rotation_270_right_is_minus_x(){ int8_t hx, hy; intv::mapStick(0, 127, intv::STICK_ROT_270, hx, hy); TEST_ASSERT_EQUAL_INT8(-127, hx); TEST_ASSERT_EQUAL_INT8(0, hy); }
void test_stick_rotation_none()          { int8_t hx, hy; intv::mapStick(50, -60, intv::STICK_ROT_0, hx, hy); TEST_ASSERT_EQUAL_INT8(50, hx); TEST_ASSERT_EQUAL_INT8(-60, hy); }

// --- keypad hit grid and touch latching (Task 6) ---
static const intv::Grid G = {{0.f, .333f, .667f, 1.f}, {0.f, .25f, .5f, .75f, 1.f}};
static const intv::Rect CARD = {26, 0, 268, 400};
void test_hit_key1_topleft()        { TEST_ASSERT_EQUAL(0, intv::keypadHit(G, CARD, 30, 5)); }
void test_hit_key5_centre()         { TEST_ASSERT_EQUAL(4, intv::keypadHit(G, CARD, 160, 150)); }
void test_hit_enter_bottomright()   { TEST_ASSERT_EQUAL(11, intv::keypadHit(G, CARD, 290, 395)); }
void test_hit_outside_card()        { TEST_ASSERT_EQUAL(-1, intv::keypadHit(G, CARD, 5, 100)); TEST_ASSERT_EQUAL(-1, intv::keypadHit(G, CARD, 160, 400)); }
void test_hit_on_edge_single_key()  { int x = CARD.x + (int)(.333f * CARD.w); TEST_ASSERT_EQUAL(0, intv::keypadHit(G, CARD, x, 5)); }
void test_side_zones()              { TEST_ASSERT_EQUAL(12, intv::sideHit(10, 450)); TEST_ASSERT_EQUAL(13, intv::sideHit(160, 450)); TEST_ASSERT_EQUAL(14, intv::sideHit(310, 450)); TEST_ASSERT_EQUAL(-1, intv::sideHit(160, 399)); }
void test_slide_keeps_first_key()   { intv::TouchState s{}; intv::TouchPointLite p{30, 5};
  TEST_ASSERT_EQUAL_HEX16(1u << 0, intv::touchButtons(s, G, CARD, &p, 1));
  p = {200, 5}; TEST_ASSERT_EQUAL_HEX16(1u << 0, intv::touchButtons(s, G, CARD, &p, 1));
  TEST_ASSERT_EQUAL_HEX16(0, intv::touchButtons(s, G, CARD, &p, 0)); }
void test_second_keypad_finger_ignored() { intv::TouchState s{}; intv::TouchPointLite p[2] = {{30, 5}, {200, 5}};
  TEST_ASSERT_EQUAL_HEX16(1u << 0, intv::touchButtons(s, G, CARD, p, 2)); }
void test_second_finger_listed_first_is_ignored() { intv::TouchState s{}; intv::TouchPointLite a{30, 5};
  intv::touchButtons(s, G, CARD, &a, 1);                       // key 1 held
  intv::TouchPointLite p[2] = {{200, 5}, {30, 5}};             // controller lists the new finger first
  TEST_ASSERT_EQUAL_HEX16(1u << 0, intv::touchButtons(s, G, CARD, p, 2)); }
void test_mailbox_take_latest_once() { intv::TitleMailbox m{};
  char out[intv::TitleMailbox::CAP];
  TEST_ASSERT_FALSE(intv::mailboxTake(m, out));
  intv::mailboxPost(m, "Astrosmash"); intv::mailboxPost(m, "Utopia");
  TEST_ASSERT_TRUE(intv::mailboxTake(m, out)); TEST_ASSERT_EQUAL_STRING("Utopia", out);
  TEST_ASSERT_FALSE(intv::mailboxTake(m, out)); }
void test_mailbox_empty_title_is_a_message() { intv::TitleMailbox m{}; char out[intv::TitleMailbox::CAP];
  intv::mailboxPost(m, ""); TEST_ASSERT_TRUE(intv::mailboxTake(m, out)); TEST_ASSERT_EQUAL_STRING("", out); }
void test_mailbox_truncates() { intv::TitleMailbox m{}; char out[intv::TitleMailbox::CAP];
  char longs[300]; memset(longs, 'x', 299); longs[299] = 0;
  intv::mailboxPost(m, longs); TEST_ASSERT_TRUE(intv::mailboxTake(m, out)); TEST_ASSERT_EQUAL(intv::TitleMailbox::CAP - 1, (int)strlen(out)); }
void test_key_plus_side_button()    { intv::TouchState s{}; intv::TouchPointLite p[2] = {{30, 5}, {160, 450}};
  TEST_ASSERT_EQUAL_HEX16((1u << 0) | (1u << 13), intv::touchButtons(s, G, CARD, p, 2)); }
void test_lift_one_of_two()         { intv::TouchState s{}; intv::TouchPointLite p[2] = {{30, 5}, {160, 450}};
  intv::touchButtons(s, G, CARD, p, 2);
  intv::TouchPointLite q{160, 450};
  TEST_ASSERT_EQUAL_HEX16(1u << 13, intv::touchButtons(s, G, CARD, &q, 1)); }
void test_touch_in_gutter_is_nothing() { intv::TouchState s{}; intv::TouchPointLite p{5, 100};
  TEST_ASSERT_EQUAL_HEX16(0, intv::touchButtons(s, G, CARD, &p, 1)); }

// Touch hold: between controller reports (~50 ms apart) the driver has
// nothing new; that must read as "still touching", not as a release.
void test_hold_keeps_touch_between_reports() { intv::TouchHold h{};
  TEST_ASSERT_EQUAL(1, intv::holdTouches(h, true, 1, 1000, 150));
  TEST_ASSERT_EQUAL(1, intv::holdTouches(h, false, 0, 1020, 150));
  TEST_ASSERT_EQUAL(1, intv::holdTouches(h, false, 0, 1100, 150)); }
void test_hold_fresh_zero_is_release()   { intv::TouchHold h{};
  intv::holdTouches(h, true, 1, 1000, 150);
  TEST_ASSERT_EQUAL(0, intv::holdTouches(h, true, 0, 1020, 150)); }
void test_hold_times_out_without_report() { intv::TouchHold h{};
  intv::holdTouches(h, true, 2, 1000, 150);
  TEST_ASSERT_EQUAL(2, intv::holdTouches(h, false, 0, 1149, 150));
  TEST_ASSERT_EQUAL(0, intv::holdTouches(h, false, 0, 1151, 150)); }
// Switch debounce: a level must hold for the window before it is believed.
void test_debounce_ignores_glitch()      { intv::Debounce d{};
  TEST_ASSERT_FALSE(intv::debounce(d, false, 0, 20));
  TEST_ASSERT_FALSE(intv::debounce(d, true, 5, 20));
  TEST_ASSERT_FALSE(intv::debounce(d, false, 10, 20));
  TEST_ASSERT_FALSE(intv::debounce(d, true, 15, 20)); }
void test_debounce_accepts_stable()      { intv::Debounce d{};
  TEST_ASSERT_FALSE(intv::debounce(d, true, 0, 20));
  TEST_ASSERT_FALSE(intv::debounce(d, true, 19, 20));
  TEST_ASSERT_TRUE(intv::debounce(d, true, 21, 20));
  TEST_ASSERT_TRUE(intv::debounce(d, false, 25, 20));
  TEST_ASSERT_FALSE(intv::debounce(d, false, 46, 20)); }

// Title matching (same rule as the phone page's norm()).
static const char* ALIASES[][4] = {{"Bomb Squad",0,0,0},{"TRON - Deadly Discs","Tron Deadly Discs",0,0},{"Advanced Dungeons & Dragons","AD&D Cloudy Mountain","Dungeons & Dragons",0}};
static const char* aliasOf(int i, int j) { return j < 4 ? ALIASES[i][j] : nullptr; }
void test_norm()                 { char b[64]; intv::normTitle("TRON - Deadly Discs (1981)", b, sizeof b); TEST_ASSERT_EQUAL_STRING("trondeadlydiscs1981", b); }
void test_match_exact()          { TEST_ASSERT_EQUAL(0, intv::matchTitle("Bomb Squad", 3, aliasOf)); }
void test_match_substring()      { TEST_ASSERT_EQUAL(1, intv::matchTitle("Tron Deadly Discs (1981)(Mattel)", 3, aliasOf)); }
void test_match_longest_wins()   { TEST_ASSERT_EQUAL(2, intv::matchTitle("Advanced Dungeons & Dragons: Cloudy Mountain", 3, aliasOf)); }
void test_match_none()           { TEST_ASSERT_EQUAL(-1, intv::matchTitle("Astrosmash", 3, aliasOf)); TEST_ASSERT_EQUAL(-1, intv::matchTitle("", 3, aliasOf)); }

// MCP23017 port A: PA0 stick push-in, PA1..PA3 the three side buttons, all
// active low with pull-ups. Bits 12..14 of the report, same as the touch strip.
void test_port_a_idle_is_nothing()   { TEST_ASSERT_EQUAL_HEX16(0, intv::sideButtonsFromPortA(0xFF)); }
void test_port_a_stick_push_is_top() { TEST_ASSERT_EQUAL_HEX16(1u << 12, intv::sideButtonsFromPortA(0xFE)); }
void test_port_a_three_buttons()     { TEST_ASSERT_EQUAL_HEX16(1u << 12, intv::sideButtonsFromPortA(0xFD));
  TEST_ASSERT_EQUAL_HEX16(1u << 13, intv::sideButtonsFromPortA(0xFB)); TEST_ASSERT_EQUAL_HEX16(1u << 14, intv::sideButtonsFromPortA(0xF7));
  TEST_ASSERT_EQUAL_HEX16((1u << 13) | (1u << 14), intv::sideButtonsFromPortA(0xF3)); }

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
  RUN_TEST(test_stick_rotation_180_flips_both);
  RUN_TEST(test_stick_rotation_180_clamps_min);
  RUN_TEST(test_stick_rotation_270_up_is_plus_y);
  RUN_TEST(test_stick_rotation_270_right_is_minus_x);
  RUN_TEST(test_stick_rotation_none);
  RUN_TEST(test_hit_key1_topleft);
  RUN_TEST(test_hit_key5_centre);
  RUN_TEST(test_hit_enter_bottomright);
  RUN_TEST(test_hit_outside_card);
  RUN_TEST(test_hit_on_edge_single_key);
  RUN_TEST(test_side_zones);
  RUN_TEST(test_slide_keeps_first_key);
  RUN_TEST(test_second_keypad_finger_ignored);
  RUN_TEST(test_second_finger_listed_first_is_ignored);
  RUN_TEST(test_mailbox_take_latest_once);
  RUN_TEST(test_mailbox_empty_title_is_a_message);
  RUN_TEST(test_mailbox_truncates);
  RUN_TEST(test_key_plus_side_button);
  RUN_TEST(test_lift_one_of_two);
  RUN_TEST(test_touch_in_gutter_is_nothing);
  RUN_TEST(test_hold_keeps_touch_between_reports);
  RUN_TEST(test_hold_fresh_zero_is_release);
  RUN_TEST(test_hold_times_out_without_report);
  RUN_TEST(test_debounce_ignores_glitch);
  RUN_TEST(test_debounce_accepts_stable);
  RUN_TEST(test_norm);
  RUN_TEST(test_match_exact);
  RUN_TEST(test_match_substring);
  RUN_TEST(test_match_longest_wins);
  RUN_TEST(test_match_none);
  RUN_TEST(test_port_a_idle_is_nothing);
  RUN_TEST(test_port_a_stick_push_is_top);
  RUN_TEST(test_port_a_three_buttons);
  return UNITY_END();
}
