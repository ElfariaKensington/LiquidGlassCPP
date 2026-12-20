#include "elements.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>

using namespace lg;

static InputEvent makeKey(uint32_t code, char ch = 0, bool shift = false) {
    InputEvent e{};
    e.type = InputEvent::KeyDown;
    e.keyCode = code;
    e.ch = ch;
    e.shift = shift;
    if (ch >= 0x20 && ch <= 0x7E) e.text.assign(1, ch);
    return e;
}

struct DummyApp : PlatformApp {
    WindowConfig cfg;
    const WindowConfig& windowConfig() const override { return cfg; }
    void setViewport(float, float) override {}
    void setWindowActionCallback(std::function<void(int)>) override {}
    bool isEmptyTitlebar(float, float) const override { return false; }
    void onInput(const InputEvent&) override {}
    void tick(float) override {}
    void buildDrawList(DrawList&, Renderer&) override {}
};

int main() {
    // 1. Leap year and calendar boundary clamping
    assert(DateTimeValue::isLeapYear(2028));
    assert(!DateTimeValue::isLeapYear(2026));
    assert(!DateTimeValue::isLeapYear(1900));
    assert(DateTimeValue::isLeapYear(2000));
    assert(DateTimeValue::daysInMonth(2028, 2) == 29);
    assert(DateTimeValue::daysInMonth(2026, 2) == 28);

    DatePicker datePicker(DatePickerElements::YearMonthDay, {2028, 1, 31, 9, 0, 0});
    datePicker.format = {DateOrder::YMD, "-", ":", true, "AM", "PM"};
    assert(datePicker.formattedText() == "2028-01-31");

    int changes = 0;
    datePicker.onChange = [&](const DateTimeValue&) { ++changes; };
    datePicker.setFocused(true);
    assert(datePicker.activeSegmentKind() == DatePicker::SegmentKind::Year);

    // Move to Month and step Jan 31 -> Feb 29 (leap year 2028)
    assert(datePicker.input(makeKey(KeyCode::RightArrow)));
    assert(datePicker.activeSegmentKind() == DatePicker::SegmentKind::Month);
    assert(datePicker.input(makeKey(KeyCode::UpArrow)));
    assert(datePicker.value().month == 2 && datePicker.value().day == 29);
    assert(changes == 1);

    // Move back to Year and step 2028 -> 2027 -> Feb 29 clamps to Feb 28!
    assert(datePicker.input(makeKey(KeyCode::LeftArrow)));
    assert(datePicker.input(makeKey(KeyCode::DownArrow)));
    assert(datePicker.value().year == 2027 && datePicker.value().month == 2 && datePicker.value().day == 28);
    assert(datePicker.formattedText() == "2027-02-28");

    // Range constraint clamping
    datePicker.setRange(DateTimeValue{2027, 2, 20, 0, 0, 0}, DateTimeValue{2027, 3, 10, 23, 59, 59});
    datePicker.selectSegment(0); // Year
    assert(datePicker.input(makeKey(KeyCode::DownArrow))); // tries 2026 -> clamped to 2027-02-20
    assert(datePicker.value().year == 2027 && datePicker.value().month == 2 && datePicker.value().day == 20);

    // Digit typing in Month/Day/Year (MDY format)
    DatePicker mdy(DatePickerElements::YearMonthDay, {2026, 3, 5, 10, 0, 0});
    mdy.format = {DateOrder::MDY, "/", ":", false, "AM", "PM"};
    assert(mdy.formattedText() == "03/05/2026");
    mdy.setFocused(true);
    assert(mdy.input(makeKey(0, '1')));
    assert(mdy.input(makeKey(0, '1'))); // Month = 11, auto-advances to Day
    assert(mdy.value().month == 11);
    assert(mdy.activeSegmentKind() == DatePicker::SegmentKind::Day);
    assert(mdy.input(makeKey(0, '2')));
    assert(mdy.input(makeKey(0, '5'))); // Day = 25, auto-advances to Year
    assert(mdy.value().day == 25);
    assert(mdy.activeSegmentKind() == DatePicker::SegmentKind::Year);

    // 12-hour time picker with AM/PM toggle
    DatePicker timePicker(DatePickerElements::HourMinute, {2026, 11, 25, 9, 30, 0});
    timePicker.format = {DateOrder::MDY, "/", ":", false, "AM", "PM"};
    assert(timePicker.formattedText() == "09:30 AM");
    timePicker.setFocused(true);
    timePicker.selectSegment(2); // Meridiem
    assert(timePicker.activeSegmentKind() == DatePicker::SegmentKind::Meridiem);
    assert(timePicker.input(makeKey(0, 'p')));
    assert(timePicker.value().hour == 21 && timePicker.formattedText() == "09:30 PM");
    assert(timePicker.input(makeKey(KeyCode::UpArrow))); // toggles back to AM
    assert(timePicker.value().hour == 9 && timePicker.formattedText() == "09:30 AM");

    // Inline pill style (NotifyMePillDatePicker: no bezel, no border, no background, no focus ring)
    timePicker.config.drawsBackground = false;
    timePicker.config.bordered = false;
    timePicker.config.showFocusRing = false;

    // Renderer intrinsic size & draw command verification
    Renderer r;
    Vec2 intrinsic = timePicker.measureIntrinsicSize(r);
    assert(intrinsic.x > 40.0f && intrinsic.y == timePicker.config.height);

    DrawList dl;
    ElementContext ctx;
    timePicker.draw(ctx, dl, r, {16, 20, intrinsic.x, intrinsic.y});
    // Focused segment draws highlight rect in main layer (tier 1); no overlay commands
    assert(dl.uiMainRects.size() == 1 && dl.uiOverlayRects.empty());
    assert(dl.texts.size() >= 4); // "09", ":", "30", " ", "AM"
    for (const auto& t : dl.texts) assert(t.tier == 1);

    // Overlay mode (for modal sheets / popovers) writes rects to uiOverlayRects and text to tier 2
    dl.clear();
    timePicker.overlay = true;
    timePicker.draw(ctx, dl, r, {16, 20, intrinsic.x, intrinsic.y});
    assert(dl.uiMainRects.empty() && dl.uiOverlayRects.size() == 1);
    assert(dl.texts.size() >= 4);
    for (const auto& t : dl.texts) assert(t.tier == 2);

    // Explicit per-call overlay override can still target main layer
    dl.clear();
    timePicker.draw(ctx, dl, r, {16, 20, intrinsic.x, intrinsic.y}, false);
    assert(dl.uiMainRects.size() == 1 && dl.uiOverlayRects.empty());
    for (const auto& t : dl.texts) assert(t.tier == 1);
    timePicker.overlay = false;

    // Unfocused borderless pill draws 0 rects, only text
    timePicker.setFocused(false);
    dl.clear();
    timePicker.draw(ctx, dl, r, {16, 20, intrinsic.x, intrinsic.y});
    assert(dl.uiMainRects.empty() && dl.uiOverlayRects.empty());
    assert(dl.texts.size() >= 4);

    // Clicking a segment focuses and selects it
    InputEvent click{};
    click.type = InputEvent::MouseDown;
    click.x = 22.0f;
    click.y = 32.0f;
    assert(timePicker.input(click));
    assert(timePicker.focused() && timePicker.activeSegmentIndex() == 0);
    return 0;
}
