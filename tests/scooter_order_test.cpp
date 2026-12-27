// g++ -std=c++17 -Wall -Wextra tests/scooter_order_test.cpp -o ... && ...
#include "../src/scooter_order.h"
#include <cassert>
#include <cstdio>
using namespace scooter;
using P = PhoneOrder;

// A phone as the driver sees it. It acts when a button goes down, `lag` seconds later. A Select on the request screen would order.
struct Phone {
    bool up = false, opens = true, homeWrap = false, listWrap = false, selectWorks = true, landing = false;
    int family = 0, cols = 3, tiles = 11, at = 0, appAt = 4, ordered = 0, selects = 0;
    uint32_t base = 100;
    double lag = 0.1;
    std::vector<std::vector<uint32_t>> areas{{1, 2, 3, 4, 5}};
    View::Page page = View::Page::None;
    bool inLanding = false;
    size_t area = 0, row = 0;
    Button was = Button::None; int wasFamily = 0;
    std::vector<std::pair<double, Button>> todo;
    PhoneState see() const {
        PhoneState s;
        s.up = up;
        if (up) s.tile = base + uint32_t(at);
        for (int i = 0; i < tiles; ++i) s.home.push_back(base + uint32_t(i));
        s.app.page = page;
        if (page != View::Page::None) {
            s.app.area = uint32_t(area), s.app.row = uint32_t(row), s.app.count = uint32_t(areas[area].size());
            if (row < areas[area].size()) s.app.car.saveKey = areas[area][row];
        }
        return s;
    }
    void act(Button b) {
        if (b == Button::OpenPhone) { if (opens) up = true; return; }
        if (!up) return;
        if (b == Button::Select) ++selects;
        if (page == View::Page::Service) { if (b == Button::Select) ++ordered; return; }
        if (page == View::Page::List) {
            const size_t n = areas[area].size();
            if (b == Button::Down && n) row = row + 1 < n ? row + 1 : listWrap ? 0 : row;
            if (b == Button::Up && n) row = row ? row - 1 : listWrap ? n - 1 : 0;
            if (b == Button::Right && area + 1 < areas.size()) ++area, row = 0;
            if (b == Button::Select && selectWorks) page = View::Page::Service;
            return;
        }
        if (inLanding) return;
        const int c = at % cols;
        if (b == Button::Right) { if (c + 1 < cols && at + 1 < tiles) ++at; else if (homeWrap) at -= c; }
        if (b == Button::Left) { if (c) --at; else if (homeWrap) at = std::min(at + cols - 1, tiles - 1); }
        if (b == Button::Down && at + cols < tiles) at += cols;
        if (b == Button::Up && at >= cols) at -= cols;
        if (b == Button::Select && at == appAt && selectWorks) { if (landing) inLanding = true; else page = View::Page::List; }
    }
    void press(P::Press p, double now) {
        const bool heard = p.button == Button::OpenPhone || p.family == family;
        if (p.button != Button::None && heard && (p.button != was || p.family != wasFamily)) todo.push_back({now + lag, p.button});
        was = p.button, wasFamily = p.family;
        for (size_t i = 0; i < todo.size();)
            if (now >= todo[i].first) { const Button b = todo[i].second; todo.erase(todo.begin() + long(i)); act(b); }
            else ++i;
    }
};
struct Run { P::Step step; P::Why why; double took; bool asked; };
template <class Each> Run run(Phone& ph, uint32_t car, uint32_t tile, Each each) {
    P o;
    double t = 1000;
    o.start(car, tile, t);
    bool asked = false;
    for (; o.running() && t < 1200; t += 1.0 / 60) {
        ph.press(o.tick(ph.see(), t), t);
        asked = asked || o.step() == P::Step::AskPlayer;
        each(o, t - 1000);
    }
    assert(!o.running() && ph.ordered == 0);
    for (int i = 0; i < 120; ++i, t += 1.0 / 60) { const P::Press p = o.tick(ph.see(), t); assert(p.button == Button::None); ph.press(p, t); }
    assert(ph.ordered == 0);  // nor from a press that came late
    return {o.step(), o.why(), t - 1000, asked};
}
Run run(Phone& ph, uint32_t car, uint32_t tile = 104) { return run(ph, car, tile, [](P&, double) {}); }

int main() {
    int n = 0;
    double longest = 0;
    // Every grid, start, tile, input family, wrap, row and lag: the right car's request screen, with two Selects and no order.
    for (int cols : {1, 2, 3, 4}) for (int start = 0; start < 11; ++start) for (int app : {0, 4, 10}) for (int fam = 0; fam < 3; ++fam)
        for (int wrap = 0; wrap < 4; ++wrap) for (double lag : {0.02, 0.3}) {
            Phone p;
            p.cols = cols, p.at = start, p.appAt = app, p.family = fam, p.homeWrap = wrap & 1, p.listWrap = wrap & 2, p.lag = lag;
            p.row = size_t(start % 5);
            const uint32_t car = uint32_t(1 + (start + app) % 5);
            const Run r = run(p, car, 100 + uint32_t(app));
            assert(r.step == P::Step::Ready && p.page == View::Page::Service && p.areas[0][p.row] == car && p.selects == 2);
            ++n, longest = std::max(longest, r.took);
        }
    { Phone p; p.areas = {{1, 2}, {}, {7, 8, 9}}; assert(run(p, 9).step == P::Step::Ready && p.area == 2); }      // another part of the list
    { Phone p; p.areas = {{1, 2}, {7, 8}}; const Run r = run(p, 99); assert(r.step == P::Step::Failed && r.why == P::Why::NotListed && p.selects == 1); }
    { Phone p; p.up = true; p.at = 7; assert(run(p, 3).step == P::Step::Ready); }                                  // the phone was out already
    { Phone p; p.up = true; p.page = View::Page::List; p.row = 2; assert(run(p, 3).step == P::Step::Ready); }      // on the car already
    { Phone p; p.up = true; p.page = View::Page::List; p.areas = {{3}}; const Run r = run(p, 3);                   // no way to tell the inputs
      assert(r.why == P::Why::NoSelect && p.selects == 0); }
    { Phone p; p.up = true; p.page = View::Page::Service; p.row = 2; assert(run(p, 3).step == P::Step::Ready); }
    { Phone p; p.up = true; p.page = View::Page::Service; p.row = 1; assert(run(p, 3).step == P::Step::Failed); }
    { Phone p; p.selectWorks = false; const Run r = run(p, 3); assert(r.why == P::Why::NoSelect && r.asked && p.selects == 1); }  // one Select, never two
    { Phone p; p.landing = true; const Run r = run(p, 3); assert(r.why == P::Why::NoSelect && r.asked && p.selects == 1); }        // an unknown screen: hands off
    { Phone p; p.family = 9; const Run r = run(p, 3); assert(r.step == P::Step::Failed && p.selects == 0); }       // none of the inputs is the phone's
    { Phone p; p.opens = false; const Run r = run(p, 3); assert(r.why == P::Why::NoPhone && r.asked); }
    // The player opens the app when asked (the phone doesn't open, or the tile isn't known), and it goes on from there.
    for (int k = 0; k < 2; ++k) {
        Phone p;
        p.opens = k == 1;
        const Run r = run(p, 5, k ? 0 : 104, [&](P& o, double t) {
            if (o.step() == P::Step::AskPlayer && t > 15) p.up = true, p.page = View::Page::List;
        });
        assert(r.step == P::Step::Ready && r.asked);
    }
    { Phone p; const Run r = run(p, 5, 104, [&](P& o, double) { if (o.step() == P::Step::List) p.up = false, p.page = View::Page::None; });
      assert(r.why == P::Why::Closed); }                                                                           // put away
    std::printf("PASS: ScooterBros app driver: %d phones (%.0f s at most), and never a press on the request screen\n", n, longest);
}
