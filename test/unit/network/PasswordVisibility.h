#pragma once

#include "test_utils.h"
#include "ui/views/UtilityViews.h"

inline void testPasswordVisibility(TestUtils::TestRunner& r) {
  ui::KeyboardView secret;
  secret.setPassword(true);
  secret.appendChar('x');
  const auto left = secret.keyBounds(0, 5, 480, 3);
  const auto middle = secret.hitTest({int16_t(left.x + left.width), int16_t(left.y + 10)}, 480, 800, 3);
  r.expectTrue(middle.type == ui::KeyboardView::Hit::Type::Key && middle.column == 5,
               "the middle of Show is tappable");
  for (const bool shown : {false, true}) {
    secret.showPassword = shown;
    const auto label = secret.hitTest({267, 142}, 480, 800, 3);
    r.expectTrue(label.type == ui::KeyboardView::Hit::Type::Key && label.row == 0 &&
                     (label.column == 5 || label.column == 6),
                 "the full visibility label accepts touch in both states");
  }
  for (int16_t x : {60, 180, 267, 400}) {
    r.expectTrue(secret.hitTest({x, 153}, 480, 800, 3).row == 0, "controls accept taps above the divider");
    for (int16_t y : {154, 160, 163}) {
      r.expectTrue(secret.hitTest({x, y}, 480, 800, 3).type == ui::KeyboardView::Hit::Type::None,
                   "the divider and the gap below it do not activate controls");
    }
  }
  secret.showPassword = false;
  secret.selectKey(0, 5);
  secret.confirmKey();
  r.expectTrue(secret.showPassword, "new password can be revealed by touch");
  secret.selectKey(0, 6);
  secret.confirmKey();
  r.expectTrue(!secret.showPassword, "revealed password can be hidden");
  secret.selectKey(0, 3);
  secret.confirmKey();
  r.expectEq(uint8_t{2}, secret.inputLen, "password keyboard retains the space key");
  secret.selectKey(0, 3);
  secret.moveRight();
  secret.confirmKey();
  r.expectTrue(secret.showPassword, "password visibility is reachable with buttons");
  secret.moveRight();
  r.expectTrue(secret.confirmKey(), "confirm remains reachable after visibility");
  secret.moveLeft();
  secret.confirmKey();
  r.expectTrue(!secret.showPassword, "visibility is reachable from confirm");

  ui::KeyboardView savedPassword;
  savedPassword.appendChar('s');
  savedPassword.appendChar('e');
  savedPassword.setPassword(true);
  savedPassword.backspace();
  savedPassword.selectKey(0, 5);
  r.expectTrue(!savedPassword.keyboard.isOnVisibility() && !savedPassword.showPassword,
               "partially edited saved password has no reveal control");
  savedPassword.backspace();
  savedPassword.appendChar('n');
  savedPassword.confirmKey();
  r.expectTrue(savedPassword.showPassword, "password can be revealed after saved value is fully erased");
  savedPassword.clear();
  r.expectTrue(!savedPassword.showPassword, "clearing input hides the password");

  ui::KeyboardView plain;
  plain.setPassword(false);
  plain.selectKey(0, 5);
  plain.confirmKey();
  r.expectEq(uint8_t{1}, plain.inputLen, "non-password keyboard keeps the full space key");
}
