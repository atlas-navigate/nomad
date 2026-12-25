// What NOMAD says on the USB serial port (115200): one line per part at the start, then one line every 10 seconds.
// docs/BRINGUP.md explains each line. Never a password, a token, a key, a position or a message.
#pragma once
static void reportStart(bool card) {
  Serial.printf("\nNOMAD %s, chip revision %d.%d, built for %s\n", NOMAD_VERSION, ESP.getChipRevision() / 100, ESP.getChipRevision() % 100,
#if CONFIG_ESP32P4_REV_MIN_FULL >= 300
                "revision 3 and newer"
#else
                "older chips"
#endif
  );
  Serial.printf("program: %s, slot %s, %s\n", PROGRAM, esp_ota_get_running_partition()->label, updateOnTrial() ? "ON TRIAL: it goes back unless it runs for a minute" : "kept");
  Serial.printf("memory:  %u KB fast, %u KB large\n", unsigned(ESP.getFreeHeap() / 1024), unsigned(ESP.getFreePsram() / 1024));
  Serial.printf("screen:  %s\n", board_p4_get_framebuffer() ? "ok" : "FAILED");
  Serial.printf("card:    %s\n", card ? "ok" : "none, or not a NOMAD card");
  if (app->st.roadsOk) {
    Serial.printf("roads:   ok, %u junctions, %s\n", unsigned(router.H.nodes), router.H.region);
  } else {
    Serial.println("roads:   none");
  }
  Serial.printf("map:     %s\n", app->st.mapOk ? "ok" : "none");
  Serial.printf("compass: %s\n", motionOk ? "ok" : "not found");
}
static void reportStatus(uint32_t ms) {
  static uint32_t last = 0;
  if (ms - last < 10000) {
    return;
  }
  last = ms;
  static const char *const ATLAS_NOW[] = {"not paired", "waiting for approval", "looking", "connected"};
  Serial.printf("%lu s | gps: %s, %d satellites, %s | mesh: power %s, wire GPIO%d %s, %s | battery: %d mV | wifi chip: %s | atlas: %s | atak: %s, %u people | free: %u KB fast, %u KB large\n", (unsigned long)(ms / 1000),
                nmea.sentences ? "talking" : "silent", nmea.fix.sats, nmea.fix.valid ? "position ok" : "no position", meshWire.radioOn() ? "on" : "off", MESH_TX, meshWire.live() ? "attached" : "let go",
                meshc.synced ? "radio answers" : "no answer", int(analogReadMilliVolts(BAT_ADC) * BAT_SCALE), app->st.wifiChip.empty() ? "no answer" : app->st.wifiChip.c_str(), ATLAS_NOW[app->st.atlas & 3],
                !app->tak.on() ? "off" : app->tak.online() ? "server connected" : app->tak.net.wifi ? "on this wifi" : "not connected", unsigned(app->tak.people.size()),
                unsigned(ESP.getFreeHeap() / 1024), unsigned(ESP.getFreePsram() / 1024));
}
