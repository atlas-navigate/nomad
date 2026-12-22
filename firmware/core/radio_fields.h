// Made by card-tools/make_radio_fields.py from Meshtastic 2.7.26's official protobuf files. Do not edit by hand.
#pragma once
#include <cstdint>
namespace nomad {
constexpr const char *RADIO_FIELDS_VERSION = "2.7.26";
enum RadioType : uint8_t { FT_BOOL, FT_UINT, FT_INT, FT_ENUM, FT_FLOAT, FT_FIXED, FT_TEXT, FT_BYTES, FT_OTHER };
enum RadioKind : uint8_t { RS_CONFIG, RS_MODULE };
struct RadioEnum {
  const char *name;
  int value;
  bool old;                                             // Meshtastic no longer wants it used
};
struct RadioField {
  uint8_t section;                                      // place in RADIO_SECTIONS
  uint8_t parent;                                       // field number of the message it sits in, or 0
  uint8_t num;
  RadioType type;
  bool many;                                            // a list
  uint8_t limit;                                        // longest text or key in bytes; for numbers, bits
  const RadioEnum *choices;
  uint8_t choiceCount;
  const char *name;                                     // as in the protobuf file
  const char *label;
};
struct RadioSection {
  RadioKind kind;
  uint8_t num;                                          // field number in Config or ModuleConfig
  const char *name;
  const char *label;
};
constexpr RadioEnum E0[] = {{"CLIENT", 0, false}, {"CLIENT_MUTE", 1, false}, {"ROUTER", 2, false}, {"ROUTER_CLIENT", 3, true}, {"REPEATER", 4, true}, {"TRACKER", 5, false}, {"SENSOR", 6, false}, {"TAK", 7, false}, {"CLIENT_HIDDEN", 8, false}, {"LOST_AND_FOUND", 9, false}, {"TAK_TRACKER", 10, false}, {"ROUTER_LATE", 11, false}, {"CLIENT_BASE", 12, false}};  // Config.DeviceConfig.Role
constexpr RadioEnum E1[] = {{"ALL", 0, false}, {"ALL_SKIP_DECODING", 1, false}, {"LOCAL_ONLY", 2, false}, {"KNOWN_ONLY", 3, false}, {"NONE", 4, false}, {"CORE_PORTNUMS_ONLY", 5, false}};  // Config.DeviceConfig.RebroadcastMode
constexpr RadioEnum E2[] = {{"ALL_ENABLED", 0, false}, {"DISABLED", 1, false}, {"NOTIFICATIONS_ONLY", 2, false}, {"SYSTEM_ONLY", 3, false}, {"DIRECT_MSG_ONLY", 4, false}};  // Config.DeviceConfig.BuzzerMode
constexpr RadioEnum E3[] = {{"DISABLED", 0, false}, {"ENABLED", 1, false}, {"NOT_PRESENT", 2, false}};  // Config.PositionConfig.GpsMode
constexpr RadioEnum E4[] = {{"DHCP", 0, false}, {"STATIC", 1, false}};  // Config.NetworkConfig.AddressMode
constexpr RadioEnum E5[] = {{"METRIC", 0, false}, {"IMPERIAL", 1, false}};  // Config.DisplayConfig.DisplayUnits
constexpr RadioEnum E6[] = {{"OLED_AUTO", 0, false}, {"OLED_SSD1306", 1, false}, {"OLED_SH1106", 2, false}, {"OLED_SH1107", 3, false}, {"OLED_SH1107_128_128", 4, false}, {"OLED_SH1107_ROTATED", 5, false}};  // Config.DisplayConfig.OledType
constexpr RadioEnum E7[] = {{"DEFAULT", 0, false}, {"TWOCOLOR", 1, false}, {"INVERTED", 2, false}, {"COLOR", 3, false}};  // Config.DisplayConfig.DisplayMode
constexpr RadioEnum E8[] = {{"DEGREES_0", 0, false}, {"DEGREES_90", 1, false}, {"DEGREES_180", 2, false}, {"DEGREES_270", 3, false}, {"DEGREES_0_INVERTED", 4, false}, {"DEGREES_90_INVERTED", 5, false}, {"DEGREES_180_INVERTED", 6, false}, {"DEGREES_270_INVERTED", 7, false}};  // Config.DisplayConfig.CompassOrientation
constexpr RadioEnum E9[] = {{"LONG_FAST", 0, false}, {"LONG_SLOW", 1, true}, {"VERY_LONG_SLOW", 2, true}, {"MEDIUM_SLOW", 3, false}, {"MEDIUM_FAST", 4, false}, {"SHORT_SLOW", 5, false}, {"SHORT_FAST", 6, false}, {"LONG_MODERATE", 7, false}, {"SHORT_TURBO", 8, false}, {"LONG_TURBO", 9, false}, {"LITE_FAST", 10, false}, {"LITE_SLOW", 11, false}, {"NARROW_FAST", 12, false}, {"NARROW_SLOW", 13, false}};  // Config.LoRaConfig.ModemPreset
constexpr RadioEnum E10[] = {{"UNSET", 0, false}, {"US", 1, false}, {"EU_433", 2, false}, {"EU_868", 3, false}, {"CN", 4, false}, {"JP", 5, false}, {"ANZ", 6, false}, {"KR", 7, false}, {"TW", 8, false}, {"RU", 9, false}, {"IN", 10, false}, {"NZ_865", 11, false}, {"TH", 12, false}, {"LORA_24", 13, false}, {"UA_433", 14, false}, {"UA_868", 15, false}, {"MY_433", 16, false}, {"MY_919", 17, false}, {"SG_923", 18, false}, {"PH_433", 19, false}, {"PH_868", 20, false}, {"PH_915", 21, false}, {"ANZ_433", 22, false}, {"KZ_433", 23, false}, {"KZ_863", 24, false}, {"NP_865", 25, false}, {"BR_902", 26, false}, {"ITU1_2M", 27, false}, {"ITU2_2M", 28, false}, {"EU_866", 29, false}, {"EU_874", 30, false}, {"EU_917", 31, false}, {"EU_N_868", 32, false}, {"ITU3_2M", 33, false}};  // Config.LoRaConfig.RegionCode
constexpr RadioEnum E11[] = {{"DISABLED", 0, false}, {"ENABLED", 1, false}, {"NOT_PRESENT", 2, false}};  // Config.LoRaConfig.FEM_LNA_Mode
constexpr RadioEnum E12[] = {{"RANDOM_PIN", 0, false}, {"FIXED_PIN", 1, false}, {"NO_PIN", 2, false}};  // Config.BluetoothConfig.PairingMode
constexpr RadioEnum E13[] = {{"BAUD_DEFAULT", 0, false}, {"BAUD_110", 1, false}, {"BAUD_300", 2, false}, {"BAUD_600", 3, false}, {"BAUD_1200", 4, false}, {"BAUD_2400", 5, false}, {"BAUD_4800", 6, false}, {"BAUD_9600", 7, false}, {"BAUD_19200", 8, false}, {"BAUD_38400", 9, false}, {"BAUD_57600", 10, false}, {"BAUD_115200", 11, false}, {"BAUD_230400", 12, false}, {"BAUD_460800", 13, false}, {"BAUD_576000", 14, false}, {"BAUD_921600", 15, false}};  // ModuleConfig.SerialConfig.Serial_Baud
constexpr RadioEnum E14[] = {{"DEFAULT", 0, false}, {"SIMPLE", 1, false}, {"PROTO", 2, false}, {"TEXTMSG", 3, false}, {"NMEA", 4, false}, {"CALTOPO", 5, false}, {"WS85", 6, false}, {"VE_DIRECT", 7, false}, {"MS_CONFIG", 8, false}, {"LOG", 9, false}, {"LOGTEXT", 10, false}};  // ModuleConfig.SerialConfig.Serial_Mode
constexpr RadioEnum E15[] = {{"NONE", 0, false}, {"UP", 17, false}, {"DOWN", 18, false}, {"LEFT", 19, false}, {"RIGHT", 20, false}, {"SELECT", 10, false}, {"BACK", 27, false}, {"CANCEL", 24, false}};  // ModuleConfig.CannedMessageConfig.InputEventChar
constexpr RadioEnum E16[] = {{"CODEC2_DEFAULT", 0, false}, {"CODEC2_3200", 1, false}, {"CODEC2_2400", 2, false}, {"CODEC2_1600", 3, false}, {"CODEC2_1400", 4, false}, {"CODEC2_1300", 5, false}, {"CODEC2_1200", 6, false}, {"CODEC2_700", 7, false}, {"CODEC2_700B", 8, false}};  // ModuleConfig.AudioConfig.Audio_Baud
constexpr RadioEnum E17[] = {{"LOGIC_LOW", 0, false}, {"LOGIC_HIGH", 1, false}, {"FALLING_EDGE", 2, false}, {"RISING_EDGE", 3, false}, {"EITHER_EDGE_ACTIVE_LOW", 4, false}, {"EITHER_EDGE_ACTIVE_HIGH", 5, false}};  // ModuleConfig.DetectionSensorConfig.TriggerType
constexpr RadioEnum E18[] = {{"Unspecifed_Color", 0, false}, {"White", 1, false}, {"Yellow", 2, false}, {"Orange", 3, false}, {"Magenta", 4, false}, {"Red", 5, false}, {"Maroon", 6, false}, {"Purple", 7, false}, {"Dark_Blue", 8, false}, {"Blue", 9, false}, {"Cyan", 10, false}, {"Teal", 11, false}, {"Green", 12, false}, {"Dark_Green", 13, false}, {"Brown", 14, false}};  // Team
constexpr RadioEnum E19[] = {{"Unspecifed", 0, false}, {"TeamMember", 1, false}, {"TeamLead", 2, false}, {"HQ", 3, false}, {"Sniper", 4, false}, {"Medic", 5, false}, {"ForwardObserver", 6, false}, {"RTO", 7, false}, {"K9", 8, false}};  // MemberRole
constexpr RadioSection RADIO_SECTIONS[] = {
    {RS_CONFIG, 1, "device", "Device"},
    {RS_CONFIG, 2, "position", "Position"},
    {RS_CONFIG, 3, "power", "Power"},
    {RS_CONFIG, 4, "network", "Network"},
    {RS_CONFIG, 5, "display", "Display"},
    {RS_CONFIG, 6, "lora", "LoRa"},
    {RS_CONFIG, 7, "bluetooth", "Bluetooth"},
    {RS_CONFIG, 8, "security", "Security"},
    {RS_MODULE, 1, "mqtt", "MQTT"},
    {RS_MODULE, 2, "serial", "Serial"},
    {RS_MODULE, 3, "external_notification", "External notification"},
    {RS_MODULE, 4, "store_forward", "Store forward"},
    {RS_MODULE, 5, "range_test", "Range test"},
    {RS_MODULE, 6, "telemetry", "Telemetry"},
    {RS_MODULE, 7, "canned_message", "Canned message"},
    {RS_MODULE, 8, "audio", "Audio"},
    {RS_MODULE, 9, "remote_hardware", "Remote hardware"},
    {RS_MODULE, 10, "neighbor_info", "Neighbor info"},
    {RS_MODULE, 11, "ambient_lighting", "Ambient lighting"},
    {RS_MODULE, 12, "detection_sensor", "Detection sensor"},
    {RS_MODULE, 13, "paxcounter", "Paxcounter"},
    {RS_MODULE, 14, "statusmessage", "Status message"},
    {RS_MODULE, 15, "traffic_management", "Traffic management"},
    {RS_MODULE, 16, "tak", "TAK"},
};
constexpr RadioField RADIO_FIELDS[] = {
    {0, 0, 1, FT_ENUM, false, 32, E0, 13, "role", "Role"},
    {0, 0, 4, FT_UINT, false, 32, nullptr, 0, "button_gpio", "Button GPIO"},
    {0, 0, 5, FT_UINT, false, 32, nullptr, 0, "buzzer_gpio", "Buzzer GPIO"},
    {0, 0, 6, FT_ENUM, false, 32, E1, 6, "rebroadcast_mode", "Rebroadcast mode"},
    {0, 0, 7, FT_UINT, false, 32, nullptr, 0, "node_info_broadcast_secs", "Node info broadcast seconds"},
    {0, 0, 8, FT_BOOL, false, 32, nullptr, 0, "double_tap_as_button_press", "Double tap as button press"},
    {0, 0, 10, FT_BOOL, false, 32, nullptr, 0, "disable_triple_click", "Disable triple click"},
    {0, 0, 11, FT_TEXT, false, 64, nullptr, 0, "tzdef", "Time zone rule"},
    {0, 0, 12, FT_BOOL, false, 32, nullptr, 0, "led_heartbeat_disabled", "LED heartbeat disabled"},
    {0, 0, 13, FT_ENUM, false, 8, E2, 5, "buzzer_mode", "Buzzer mode"},
    {1, 0, 1, FT_UINT, false, 32, nullptr, 0, "position_broadcast_secs", "Position broadcast seconds"},
    {1, 0, 2, FT_BOOL, false, 32, nullptr, 0, "position_broadcast_smart_enabled", "Position broadcast smart enabled"},
    {1, 0, 3, FT_BOOL, false, 32, nullptr, 0, "fixed_position", "Fixed position"},
    {1, 0, 5, FT_UINT, false, 32, nullptr, 0, "gps_update_interval", "GPS update interval"},
    {1, 0, 7, FT_UINT, false, 32, nullptr, 0, "position_flags", "Position flags"},
    {1, 0, 8, FT_UINT, false, 32, nullptr, 0, "rx_gpio", "RX GPIO"},
    {1, 0, 9, FT_UINT, false, 32, nullptr, 0, "tx_gpio", "TX GPIO"},
    {1, 0, 10, FT_UINT, false, 32, nullptr, 0, "broadcast_smart_minimum_distance", "Broadcast smart minimum distance"},
    {1, 0, 11, FT_UINT, false, 32, nullptr, 0, "broadcast_smart_minimum_interval_secs", "Broadcast smart minimum interval seconds"},
    {1, 0, 12, FT_UINT, false, 32, nullptr, 0, "gps_en_gpio", "GPS enable GPIO"},
    {1, 0, 13, FT_ENUM, false, 32, E3, 3, "gps_mode", "GPS mode"},
    {2, 0, 1, FT_BOOL, false, 32, nullptr, 0, "is_power_saving", "Is power saving"},
    {2, 0, 2, FT_UINT, false, 32, nullptr, 0, "on_battery_shutdown_after_secs", "On battery shutdown after seconds"},
    {2, 0, 3, FT_FLOAT, false, 32, nullptr, 0, "adc_multiplier_override", "ADC multiplier override"},
    {2, 0, 4, FT_UINT, false, 32, nullptr, 0, "wait_bluetooth_secs", "Wait Bluetooth seconds"},
    {2, 0, 6, FT_UINT, false, 32, nullptr, 0, "sds_secs", "SDS seconds"},
    {2, 0, 7, FT_UINT, false, 32, nullptr, 0, "ls_secs", "LS seconds"},
    {2, 0, 8, FT_UINT, false, 32, nullptr, 0, "min_wake_secs", "Minimum wake seconds"},
    {2, 0, 9, FT_UINT, false, 8, nullptr, 0, "device_battery_ina_address", "Device battery INA address"},
    {2, 0, 32, FT_UINT, false, 32, nullptr, 0, "powermon_enables", "Powermon enables"},
    {3, 0, 1, FT_BOOL, false, 32, nullptr, 0, "wifi_enabled", "Wi-Fi enabled"},
    {3, 0, 3, FT_TEXT, false, 32, nullptr, 0, "wifi_ssid", "Wi-Fi name"},
    {3, 0, 4, FT_TEXT, false, 64, nullptr, 0, "wifi_psk", "Wi-Fi key"},
    {3, 0, 5, FT_TEXT, false, 32, nullptr, 0, "ntp_server", "NTP server"},
    {3, 0, 6, FT_BOOL, false, 32, nullptr, 0, "eth_enabled", "Ethernet enabled"},
    {3, 0, 7, FT_ENUM, false, 32, E4, 2, "address_mode", "Address mode"},
    {3, 8, 1, FT_FIXED, false, 32, nullptr, 0, "ip", "IPv4 config: IP"},
    {3, 8, 2, FT_FIXED, false, 32, nullptr, 0, "gateway", "IPv4 config: Gateway"},
    {3, 8, 3, FT_FIXED, false, 32, nullptr, 0, "subnet", "IPv4 config: Subnet"},
    {3, 8, 4, FT_FIXED, false, 32, nullptr, 0, "dns", "IPv4 config: DNS"},
    {3, 0, 9, FT_TEXT, false, 32, nullptr, 0, "rsyslog_server", "Rsyslog server"},
    {3, 0, 10, FT_UINT, false, 32, nullptr, 0, "enabled_protocols", "Enabled protocols"},
    {3, 0, 11, FT_BOOL, false, 32, nullptr, 0, "ipv6_enabled", "IPv6 enabled"},
    {4, 0, 1, FT_UINT, false, 32, nullptr, 0, "screen_on_secs", "Screen on seconds"},
    {4, 0, 3, FT_UINT, false, 32, nullptr, 0, "auto_screen_carousel_secs", "Auto screen carousel seconds"},
    {4, 0, 5, FT_BOOL, false, 32, nullptr, 0, "flip_screen", "Flip screen"},
    {4, 0, 6, FT_ENUM, false, 32, E5, 2, "units", "Units"},
    {4, 0, 7, FT_ENUM, false, 32, E6, 6, "oled", "OLED"},
    {4, 0, 8, FT_ENUM, false, 32, E7, 4, "displaymode", "Display mode"},
    {4, 0, 9, FT_BOOL, false, 32, nullptr, 0, "heading_bold", "Heading bold"},
    {4, 0, 10, FT_BOOL, false, 32, nullptr, 0, "wake_on_tap_or_motion", "Wake on tap or motion"},
    {4, 0, 11, FT_ENUM, false, 32, E8, 8, "compass_orientation", "Compass orientation"},
    {4, 0, 12, FT_BOOL, false, 32, nullptr, 0, "use_12h_clock", "Use 12h clock"},
    {4, 0, 13, FT_BOOL, false, 32, nullptr, 0, "use_long_node_name", "Use long node name"},
    {4, 0, 14, FT_BOOL, false, 32, nullptr, 0, "enable_message_bubbles", "Enable message bubbles"},
    {5, 0, 1, FT_BOOL, false, 32, nullptr, 0, "use_preset", "Use preset"},
    {5, 0, 2, FT_ENUM, false, 32, E9, 14, "modem_preset", "Modem preset"},
    {5, 0, 3, FT_UINT, false, 16, nullptr, 0, "bandwidth", "Bandwidth"},
    {5, 0, 4, FT_UINT, false, 32, nullptr, 0, "spread_factor", "Spread factor"},
    {5, 0, 5, FT_UINT, false, 8, nullptr, 0, "coding_rate", "Coding rate"},
    {5, 0, 6, FT_FLOAT, false, 32, nullptr, 0, "frequency_offset", "Frequency offset"},
    {5, 0, 7, FT_ENUM, false, 32, E10, 34, "region", "Region"},
    {5, 0, 8, FT_UINT, false, 32, nullptr, 0, "hop_limit", "Hop limit"},
    {5, 0, 9, FT_BOOL, false, 32, nullptr, 0, "tx_enabled", "TX enabled"},
    {5, 0, 10, FT_INT, false, 8, nullptr, 0, "tx_power", "TX power"},
    {5, 0, 11, FT_UINT, false, 16, nullptr, 0, "channel_num", "Channel number"},
    {5, 0, 12, FT_BOOL, false, 32, nullptr, 0, "override_duty_cycle", "Override duty cycle"},
    {5, 0, 13, FT_BOOL, false, 32, nullptr, 0, "sx126x_rx_boosted_gain", "SX126x RX boosted gain"},
    {5, 0, 14, FT_FLOAT, false, 32, nullptr, 0, "override_frequency", "Override frequency"},
    {5, 0, 15, FT_BOOL, false, 32, nullptr, 0, "pa_fan_disabled", "PA fan disabled"},
    {5, 0, 103, FT_UINT, true, 32, nullptr, 0, "ignore_incoming", "Ignore incoming"},
    {5, 0, 104, FT_BOOL, false, 32, nullptr, 0, "ignore_mqtt", "Ignore MQTT"},
    {5, 0, 105, FT_BOOL, false, 32, nullptr, 0, "config_ok_to_mqtt", "Config OK to MQTT"},
    {5, 0, 106, FT_ENUM, false, 32, E11, 3, "fem_lna_mode", "FEM LNA mode"},
    {5, 0, 107, FT_BOOL, false, 32, nullptr, 0, "serial_hal_only", "Serial HAL only"},
    {6, 0, 1, FT_BOOL, false, 32, nullptr, 0, "enabled", "Enabled"},
    {6, 0, 2, FT_ENUM, false, 32, E12, 3, "mode", "Mode"},
    {6, 0, 3, FT_UINT, false, 32, nullptr, 0, "fixed_pin", "Fixed pin"},
    {7, 0, 1, FT_BYTES, false, 32, nullptr, 0, "public_key", "Public key"},
    {7, 0, 2, FT_BYTES, false, 32, nullptr, 0, "private_key", "Private key"},
    {7, 0, 3, FT_BYTES, true, 32, nullptr, 0, "admin_key", "Admin key"},
    {7, 0, 4, FT_BOOL, false, 32, nullptr, 0, "is_managed", "Is managed"},
    {7, 0, 5, FT_BOOL, false, 32, nullptr, 0, "serial_enabled", "Serial enabled"},
    {7, 0, 6, FT_BOOL, false, 32, nullptr, 0, "debug_log_api_enabled", "Debug log API enabled"},
    {7, 0, 8, FT_BOOL, false, 32, nullptr, 0, "admin_channel_enabled", "Admin channel enabled"},
    {8, 0, 1, FT_BOOL, false, 32, nullptr, 0, "enabled", "Enabled"},
    {8, 0, 2, FT_TEXT, false, 63, nullptr, 0, "address", "Address"},
    {8, 0, 3, FT_TEXT, false, 63, nullptr, 0, "username", "Username"},
    {8, 0, 4, FT_TEXT, false, 31, nullptr, 0, "password", "Password"},
    {8, 0, 5, FT_BOOL, false, 32, nullptr, 0, "encryption_enabled", "Encryption enabled"},
    {8, 0, 7, FT_BOOL, false, 32, nullptr, 0, "tls_enabled", "TLS enabled"},
    {8, 0, 8, FT_TEXT, false, 31, nullptr, 0, "root", "Root"},
    {8, 0, 9, FT_BOOL, false, 32, nullptr, 0, "proxy_to_client_enabled", "Proxy to client enabled"},
    {8, 0, 10, FT_BOOL, false, 32, nullptr, 0, "map_reporting_enabled", "Map reporting enabled"},
    {8, 11, 1, FT_UINT, false, 32, nullptr, 0, "publish_interval_secs", "Map report settings: Publish interval seconds"},
    {8, 11, 2, FT_UINT, false, 32, nullptr, 0, "position_precision", "Map report settings: Position precision"},
    {8, 11, 3, FT_BOOL, false, 32, nullptr, 0, "should_report_location", "Map report settings: Should report location"},
    {9, 0, 1, FT_BOOL, false, 32, nullptr, 0, "enabled", "Enabled"},
    {9, 0, 2, FT_BOOL, false, 32, nullptr, 0, "echo", "Echo"},
    {9, 0, 3, FT_UINT, false, 32, nullptr, 0, "rxd", "RXD"},
    {9, 0, 4, FT_UINT, false, 32, nullptr, 0, "txd", "TXD"},
    {9, 0, 5, FT_ENUM, false, 32, E13, 16, "baud", "Baud"},
    {9, 0, 6, FT_UINT, false, 32, nullptr, 0, "timeout", "Timeout"},
    {9, 0, 7, FT_ENUM, false, 32, E14, 11, "mode", "Mode"},
    {9, 0, 8, FT_BOOL, false, 32, nullptr, 0, "override_console_serial_port", "Override console serial port"},
    {10, 0, 1, FT_BOOL, false, 32, nullptr, 0, "enabled", "Enabled"},
    {10, 0, 2, FT_UINT, false, 32, nullptr, 0, "output_ms", "Output milliseconds"},
    {10, 0, 3, FT_UINT, false, 32, nullptr, 0, "output", "Output"},
    {10, 0, 8, FT_UINT, false, 8, nullptr, 0, "output_vibra", "Output vibration"},
    {10, 0, 9, FT_UINT, false, 8, nullptr, 0, "output_buzzer", "Output buzzer"},
    {10, 0, 4, FT_BOOL, false, 32, nullptr, 0, "active", "Active"},
    {10, 0, 5, FT_BOOL, false, 32, nullptr, 0, "alert_message", "Alert message"},
    {10, 0, 10, FT_BOOL, false, 32, nullptr, 0, "alert_message_vibra", "Alert message vibration"},
    {10, 0, 11, FT_BOOL, false, 32, nullptr, 0, "alert_message_buzzer", "Alert message buzzer"},
    {10, 0, 6, FT_BOOL, false, 32, nullptr, 0, "alert_bell", "Alert bell"},
    {10, 0, 12, FT_BOOL, false, 32, nullptr, 0, "alert_bell_vibra", "Alert bell vibration"},
    {10, 0, 13, FT_BOOL, false, 32, nullptr, 0, "alert_bell_buzzer", "Alert bell buzzer"},
    {10, 0, 7, FT_BOOL, false, 32, nullptr, 0, "use_pwm", "Use PWM"},
    {10, 0, 14, FT_UINT, false, 16, nullptr, 0, "nag_timeout", "Nag timeout"},
    {10, 0, 15, FT_BOOL, false, 32, nullptr, 0, "use_i2s_as_buzzer", "Use I2S as buzzer"},
    {11, 0, 1, FT_BOOL, false, 32, nullptr, 0, "enabled", "Enabled"},
    {11, 0, 2, FT_BOOL, false, 32, nullptr, 0, "heartbeat", "Heartbeat"},
    {11, 0, 3, FT_UINT, false, 32, nullptr, 0, "records", "Records"},
    {11, 0, 4, FT_UINT, false, 32, nullptr, 0, "history_return_max", "History return maximum"},
    {11, 0, 5, FT_UINT, false, 32, nullptr, 0, "history_return_window", "History return window"},
    {11, 0, 6, FT_BOOL, false, 32, nullptr, 0, "is_server", "Is server"},
    {12, 0, 1, FT_BOOL, false, 32, nullptr, 0, "enabled", "Enabled"},
    {12, 0, 2, FT_UINT, false, 32, nullptr, 0, "sender", "Sender"},
    {12, 0, 3, FT_BOOL, false, 32, nullptr, 0, "save", "Save"},
    {12, 0, 4, FT_BOOL, false, 32, nullptr, 0, "clear_on_reboot", "Clear on reboot"},
    {13, 0, 1, FT_UINT, false, 32, nullptr, 0, "device_update_interval", "Device update interval"},
    {13, 0, 2, FT_UINT, false, 32, nullptr, 0, "environment_update_interval", "Environment update interval"},
    {13, 0, 3, FT_BOOL, false, 32, nullptr, 0, "environment_measurement_enabled", "Environment measurement enabled"},
    {13, 0, 4, FT_BOOL, false, 32, nullptr, 0, "environment_screen_enabled", "Environment screen enabled"},
    {13, 0, 5, FT_BOOL, false, 32, nullptr, 0, "environment_display_fahrenheit", "Environment display fahrenheit"},
    {13, 0, 6, FT_BOOL, false, 32, nullptr, 0, "air_quality_enabled", "Air quality enabled"},
    {13, 0, 7, FT_UINT, false, 32, nullptr, 0, "air_quality_interval", "Air quality interval"},
    {13, 0, 8, FT_BOOL, false, 32, nullptr, 0, "power_measurement_enabled", "Power measurement enabled"},
    {13, 0, 9, FT_UINT, false, 32, nullptr, 0, "power_update_interval", "Power update interval"},
    {13, 0, 10, FT_BOOL, false, 32, nullptr, 0, "power_screen_enabled", "Power screen enabled"},
    {13, 0, 11, FT_BOOL, false, 32, nullptr, 0, "health_measurement_enabled", "Health measurement enabled"},
    {13, 0, 12, FT_UINT, false, 32, nullptr, 0, "health_update_interval", "Health update interval"},
    {13, 0, 13, FT_BOOL, false, 32, nullptr, 0, "health_screen_enabled", "Health screen enabled"},
    {13, 0, 14, FT_BOOL, false, 32, nullptr, 0, "device_telemetry_enabled", "Device telemetry enabled"},
    {13, 0, 15, FT_BOOL, false, 32, nullptr, 0, "air_quality_screen_enabled", "Air quality screen enabled"},
    {14, 0, 1, FT_BOOL, false, 32, nullptr, 0, "rotary1_enabled", "Rotary1 enabled"},
    {14, 0, 2, FT_UINT, false, 32, nullptr, 0, "inputbroker_pin_a", "Inputbroker pin a"},
    {14, 0, 3, FT_UINT, false, 32, nullptr, 0, "inputbroker_pin_b", "Inputbroker pin b"},
    {14, 0, 4, FT_UINT, false, 32, nullptr, 0, "inputbroker_pin_press", "Inputbroker pin press"},
    {14, 0, 5, FT_ENUM, false, 32, E15, 8, "inputbroker_event_cw", "Inputbroker event cw"},
    {14, 0, 6, FT_ENUM, false, 32, E15, 8, "inputbroker_event_ccw", "Inputbroker event ccw"},
    {14, 0, 7, FT_ENUM, false, 32, E15, 8, "inputbroker_event_press", "Inputbroker event press"},
    {14, 0, 8, FT_BOOL, false, 32, nullptr, 0, "updown1_enabled", "Updown1 enabled"},
    {14, 0, 11, FT_BOOL, false, 32, nullptr, 0, "send_bell", "Send bell"},
    {15, 0, 1, FT_BOOL, false, 32, nullptr, 0, "codec2_enabled", "Codec2 enabled"},
    {15, 0, 2, FT_UINT, false, 8, nullptr, 0, "ptt_pin", "PTT pin"},
    {15, 0, 3, FT_ENUM, false, 32, E16, 9, "bitrate", "Bitrate"},
    {15, 0, 4, FT_UINT, false, 8, nullptr, 0, "i2s_ws", "I2S ws"},
    {15, 0, 5, FT_UINT, false, 8, nullptr, 0, "i2s_sd", "I2S sd"},
    {15, 0, 6, FT_UINT, false, 8, nullptr, 0, "i2s_din", "I2S din"},
    {15, 0, 7, FT_UINT, false, 8, nullptr, 0, "i2s_sck", "I2S sck"},
    {16, 0, 1, FT_BOOL, false, 32, nullptr, 0, "enabled", "Enabled"},
    {16, 0, 2, FT_BOOL, false, 32, nullptr, 0, "allow_undefined_pin_access", "Allow undefined pin access"},
    {16, 0, 3, FT_OTHER, true, 0, nullptr, 0, "available_pins", "Available pins"},
    {17, 0, 1, FT_BOOL, false, 32, nullptr, 0, "enabled", "Enabled"},
    {17, 0, 2, FT_UINT, false, 32, nullptr, 0, "update_interval", "Update interval"},
    {17, 0, 3, FT_BOOL, false, 32, nullptr, 0, "transmit_over_lora", "Transmit over LoRa"},
    {18, 0, 1, FT_BOOL, false, 32, nullptr, 0, "led_state", "LED state"},
    {18, 0, 2, FT_UINT, false, 8, nullptr, 0, "current", "Current"},
    {18, 0, 3, FT_UINT, false, 8, nullptr, 0, "red", "Red"},
    {18, 0, 4, FT_UINT, false, 8, nullptr, 0, "green", "Green"},
    {18, 0, 5, FT_UINT, false, 8, nullptr, 0, "blue", "Blue"},
    {19, 0, 1, FT_BOOL, false, 32, nullptr, 0, "enabled", "Enabled"},
    {19, 0, 2, FT_UINT, false, 32, nullptr, 0, "minimum_broadcast_secs", "Minimum broadcast seconds"},
    {19, 0, 3, FT_UINT, false, 32, nullptr, 0, "state_broadcast_secs", "State broadcast seconds"},
    {19, 0, 4, FT_BOOL, false, 32, nullptr, 0, "send_bell", "Send bell"},
    {19, 0, 5, FT_TEXT, false, 19, nullptr, 0, "name", "Name"},
    {19, 0, 6, FT_UINT, false, 8, nullptr, 0, "monitor_pin", "Monitor pin"},
    {19, 0, 7, FT_ENUM, false, 32, E17, 6, "detection_trigger_type", "Detection trigger type"},
    {19, 0, 8, FT_BOOL, false, 32, nullptr, 0, "use_pullup", "Use pullup"},
    {20, 0, 1, FT_BOOL, false, 32, nullptr, 0, "enabled", "Enabled"},
    {20, 0, 2, FT_UINT, false, 32, nullptr, 0, "paxcounter_update_interval", "Paxcounter update interval"},
    {20, 0, 3, FT_INT, false, 32, nullptr, 0, "wifi_threshold", "Wi-Fi threshold"},
    {20, 0, 4, FT_INT, false, 32, nullptr, 0, "ble_threshold", "Bluetooth threshold"},
    {21, 0, 1, FT_TEXT, false, 79, nullptr, 0, "node_status", "Node status"},
    {22, 0, 1, FT_BOOL, false, 32, nullptr, 0, "enabled", "Enabled"},
    {22, 0, 2, FT_BOOL, false, 32, nullptr, 0, "position_dedup_enabled", "Position dedup enabled"},
    {22, 0, 3, FT_UINT, false, 32, nullptr, 0, "position_precision_bits", "Position precision bits"},
    {22, 0, 4, FT_UINT, false, 32, nullptr, 0, "position_min_interval_secs", "Position minimum interval seconds"},
    {22, 0, 5, FT_BOOL, false, 32, nullptr, 0, "nodeinfo_direct_response", "Node info direct response"},
    {22, 0, 6, FT_UINT, false, 32, nullptr, 0, "nodeinfo_direct_response_max_hops", "Node info direct response maximum hops"},
    {22, 0, 7, FT_BOOL, false, 32, nullptr, 0, "rate_limit_enabled", "Rate limit enabled"},
    {22, 0, 8, FT_UINT, false, 32, nullptr, 0, "rate_limit_window_secs", "Rate limit window seconds"},
    {22, 0, 9, FT_UINT, false, 32, nullptr, 0, "rate_limit_max_packets", "Rate limit maximum packets"},
    {22, 0, 10, FT_BOOL, false, 32, nullptr, 0, "drop_unknown_enabled", "Drop unknown enabled"},
    {22, 0, 11, FT_UINT, false, 32, nullptr, 0, "unknown_packet_threshold", "Unknown packet threshold"},
    {22, 0, 12, FT_BOOL, false, 32, nullptr, 0, "exhaust_hop_telemetry", "Exhaust hop telemetry"},
    {22, 0, 13, FT_BOOL, false, 32, nullptr, 0, "exhaust_hop_position", "Exhaust hop position"},
    {22, 0, 14, FT_BOOL, false, 32, nullptr, 0, "router_preserve_hops", "Router preserve hops"},
    {23, 0, 1, FT_ENUM, false, 32, E18, 15, "team", "Team"},
    {23, 0, 2, FT_ENUM, false, 32, E19, 9, "role", "Role"},
};
constexpr int RADIO_SECTION_COUNT = sizeof(RADIO_SECTIONS) / sizeof(RADIO_SECTIONS[0]);
constexpr int RADIO_FIELD_COUNT = sizeof(RADIO_FIELDS) / sizeof(RADIO_FIELDS[0]);
}  // namespace nomad
