#pragma once

// TapGuard.h - "was that touch a tap?" (UI_SPEC C50).
//
// A list that sits inside a scrolling sheet gets a press and a release for
// every touch, including the touches that scrolled the sheet. To the list a
// press and a release on one row is a click, and in the plan pop-up one
// click chooses a row and closes the sheet. So the list measures the touch
// and asks this function before it believes the click.
//
// It is a function with no Qt in it, on purpose: the judgement is three
// numbers in and one answer out, so a table of tests pins it without a
// widget, a finger or a phone.
namespace tapguard
{
// travelPx   how far the finger is from where it went down, when it lifts
// scrolledPx how far the surface under it moved in between (never negative)
// slopPx     how much travel a steady finger is allowed
constexpr bool isTap(int travelPx, int scrolledPx, int slopPx)
{
    return travelPx <= slopPx && scrolledPx == 0;
}
} // namespace tapguard
