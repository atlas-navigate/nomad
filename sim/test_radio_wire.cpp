// NOMAD must not drive its data wire into a radio that has no power, apart from the time it takes to notice.
// This plays the radio's power switch, its data line and NOMAD's own restarts, 1 ms at a time.
#include <cstdlib>
#include <string>
#include "../firmware/core/radio_wire.h"
#include "check.h"
using nomad::RadioWire;

struct World {
  RadioWire *wire = nullptr;
  uint32_t t = 1000;
  bool power = false;
  bool driven = false;
  bool receiving = false;                               // the radio is sending: its line goes up and down
  int fifo = 0;                                         // bytes inside NOMAD's UART
  uint32_t offSince = 0, onSince = 0;
  uint32_t longestDrivenWhileOff = 0;
  int staleBytes = 0;                                   // old bytes that reached the radio after a new attach
  int sentToRadio = 0;
  int ons = 0, offs = 0;

  World() { boot(); }
  ~World() { delete wire; }
  void boot() {                                         // power-on or restart: the chip makes every pin an input
    delete wire;
    wire = new RadioWire;
    driven = false;
    fifo = 0;
    wire->setPin = [this](bool drive) {
      if (drive && fifo) {
        return false;
      }
      driven = drive;
      return true;
    };
  }
  void setPower(bool on) {
    power = on;
    (on ? onSince : offSince) = t;
  }
  void send(int n) {                                    // what main.cpp's write function does
    if (wire->live()) {
      fifo += n;
    }
  }
  void step() {
    t++;
    if (fifo) {                                         // 115200 baud: about 11 bytes in a millisecond, pin attached or not
      int n = fifo < 11 ? fifo : 11;
      fifo -= n;
      sentToRadio += driven && power ? n : 0;
    }
    if (driven && !power) {
      uint32_t d = t - offSince;
      longestDrivenWhileOff = d > longestDrivenWhileOff ? d : longestDrivenWhileOff;
    }
    if (t % 10 == 0) {
      // One look lasts longer than a byte, so it always meets the byte's high stop bit when the radio is on.
      int r = wire->poll(power, t);
      ons += r > 0;
      offs += r < 0;
    }
  }
  void run(int ms) {
    while (ms--) {
      step();
    }
  }
};

int main() {
  {
    World w;
    w.run(3000);
    ok(!w.driven && w.longestDrivenWhileOff == 0 && w.ons == 0, "NOMAD starts with the radio off: never driven");
    w.send(100);
    ok(w.fifo == 0, "bytes sent while the radio is off are dropped");
    w.setPower(true);
    w.run(400);
    ok(w.driven && w.ons == 1, "radio switched on: attached within 0.4 s");
  }
  {
    World w;
    w.setPower(true);
    w.run(100);
    ok(!w.driven, "NOMAD starts with the radio on: waits until it is sure");
    w.run(300);
    ok(w.driven && w.ons == 1, "then attaches");
  }
  {
    World w;
    w.setPower(true);
    w.run(500);
    for (int i = 0; i < 3; i++) {
      w.send(400);
      w.run(5);
    }
    w.setPower(false);
    for (int i = 0; i < 60; i++) {                      // the program keeps trying to send
      w.send(400);
      w.run(10);
    }
    ok(!w.driven && w.offs == 1 && w.longestDrivenWhileOff <= 400, "switched off in the middle of sending: let go within 0.4 s");
    w.run(2000);
    ok(w.fifo == 0, "nothing is kept for later");
  }
  {
    World w;
    w.setPower(true);
    w.run(500);
    w.send(20000);                                      // far more than the real UART holds
    w.setPower(false);
    w.run(200);
    w.setPower(true);
    w.run(200);
    ok(!w.driven && w.fifo > 0, "fast off and on: does not attach while old bytes remain");
    int before = w.sentToRadio;
    w.run(3000);
    ok(w.driven && w.sentToRadio == before, "attaches once they are gone, and none reached the radio");
  }
  {
    World w;
    for (int i = 0; i < 20; i++) {
      w.setPower(i % 2 == 0);
      w.run(60);
    }
    ok(!w.driven && w.ons == 0, "a switch that bounces for a second does not attach");
  }
  {
    World w;
    w.setPower(true);
    w.run(500);
    w.wire->hold();
    ok(!w.driven, "let go before a restart");
    w.run(1000);
    ok(!w.driven, "and stays let go until the restart comes");
    w.boot();
    w.run(100);
    ok(!w.driven, "after the restart it starts as an input, with the radio still on");
    w.run(300);
    ok(w.driven, "and attaches again");
  }
  {
    srand(7);
    uint32_t worst = 0;
    bool wrong = false;
    for (int run = 0; run < 500; run++) {
      World w;
      w.t = run % 2 ? 0xFFFFE000u : 1000;               // half the runs cross the point where the clock starts again at 0
      for (int k = 0; k < 40; k++) {
        if (rand() % 3 == 0) {
          w.setPower(!w.power);
        }
        if (rand() % 12 == 0) {
          w.wire->hold();
          w.boot();
        }
        w.send(rand() % 500);
        w.run(rand() % 500);
      }
      worst = w.longestDrivenWhileOff > worst ? w.longestDrivenWhileOff : worst;
      w.run(3000);
      wrong |= w.driven != w.power;
    }
    printf("      longest time driven into a radio without power: %u ms\n", worst);
    ok(worst <= 400, "500 random runs: never driven into a dead radio for more than 0.4 s");
    ok(!wrong, "and always ends in the right state");
  }
  return bad != 0;
}
