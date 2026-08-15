#include "voice_service.h"
#include <Wire.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <driver/i2s_std.h>
#include <driver/gpio.h>
#include <math.h>
#include <string.h>
#include "config.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"
#include "es8311_codec.h"
#include "es7210_adc.h"

#include "Arduino_DriveBus_Library.h"
#include "Arduino_GFX_Library.h"
#include "display_ui.h"

extern bool wifiConnected;
extern std::unique_ptr<Arduino_IIC> CST816T;
extern Arduino_GFX *gfx;

static const gpio_num_t I2S_MCLK_PIN = GPIO_NUM_16;
static const gpio_num_t I2S_BCLK_PIN = GPIO_NUM_9;
static const gpio_num_t I2S_LRCK_PIN = GPIO_NUM_45;
static const gpio_num_t I2S_DOUT_PIN = GPIO_NUM_8;
static const gpio_num_t I2S_DIN_PIN = GPIO_NUM_10;
static const gpio_num_t PA_GPIO = GPIO_NUM_46;

static const int AUDIO_SAMPLE_RATE = 16000;
static const int RECORD_SECONDS = 4;
static const int AUDIO_CHANNELS = 2;
static const float MIC_GAIN_DB = 40.0f;

static const char b64_table[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static const uint8_t AXP2101_ADDR = 0x34;
static const uint8_t AXP2101_LDO_ONOFF_CTRL0 = 0x90;
static const uint8_t AXP2101_ALDO1_VOLTAGE = 0x92;
static const uint8_t AXP2101_ALDO1_ENABLE_BIT = 0x01;

static bool mic_power_enabled = false;
static i2s_chan_handle_t i2s_tx_chan = nullptr;
static i2s_chan_handle_t i2s_rx_chan = nullptr;
static const audio_codec_data_if_t* i2s_data_if = nullptr;
static esp_codec_dev_handle_t spk_dev = nullptr;
static esp_codec_dev_handle_t mic_dev = nullptr;

static bool writeAXP2101Register(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(AXP2101_ADDR);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

static bool readAXP2101Register(uint8_t reg, uint8_t* val) {
  Wire.beginTransmission(AXP2101_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)AXP2101_ADDR, 1) != 1) return false;
  *val = Wire.read();
  return true;
}

static bool enableMicrophonePower() {
  if (mic_power_enabled) return true;

  if (!writeAXP2101Register(AXP2101_ALDO1_VOLTAGE, (3300 - 500) / 100)) {
    Serial.println("[Voice] Failed to set AXP2101 ALDO1 voltage (mic power).");
    return false;
  }

  uint8_t ldo_ctrl = 0;
  if (!readAXP2101Register(AXP2101_LDO_ONOFF_CTRL0, &ldo_ctrl)) {
    Serial.println("[Voice] Failed to read AXP2101 LDO control register.");
    return false;
  }

  if ((ldo_ctrl & AXP2101_ALDO1_ENABLE_BIT) == 0) {
    ldo_ctrl |= AXP2101_ALDO1_ENABLE_BIT;
    if (!writeAXP2101Register(AXP2101_LDO_ONOFF_CTRL0, ldo_ctrl)) {
      Serial.println("[Voice] Failed to enable AXP2101 ALDO1 (mic power).");
      return false;
    }
    delay(20);
    Serial.println("[Voice] Enabled AXP2101 ALDO1 (microphone power).");
  } else {
    Serial.println("[Voice] AXP2101 ALDO1 already enabled.");
  }

  mic_power_enabled = true;
  return true;
}

// Wire-backed codec ctrl so we don't mix legacy I2C (Wire) with i2c_master.
struct WireCodecCtrl {
  audio_codec_ctrl_if_t base;
  uint8_t addr7;
  bool is_open;
};

static int wire_ctrl_open(const audio_codec_ctrl_if_t* ctrl, void* cfg, int cfg_size) {
  if (!ctrl || !cfg || cfg_size != (int)sizeof(audio_codec_i2c_cfg_t)) {
    return ESP_CODEC_DEV_INVALID_ARG;
  }
  auto* self = (WireCodecCtrl*)ctrl;
  auto* i2c_cfg = (audio_codec_i2c_cfg_t*)cfg;
  // ESP codec addrs are often 8-bit write addresses (e.g. 0x30 / 0x80).
  self->addr7 = (uint8_t)(i2c_cfg->addr >> 1);
  self->is_open = true;
  return ESP_CODEC_DEV_OK;
}

static bool wire_ctrl_is_open(const audio_codec_ctrl_if_t* ctrl) {
  return ctrl && ((WireCodecCtrl*)ctrl)->is_open;
}

static int wire_ctrl_read_reg(const audio_codec_ctrl_if_t* ctrl, int reg, int reg_len,
                              void* data, int data_len) {
  if (!ctrl || !data || reg_len < 1 || data_len < 1) return ESP_CODEC_DEV_INVALID_ARG;
  auto* self = (WireCodecCtrl*)ctrl;
  if (!self->is_open) return ESP_CODEC_DEV_WRONG_STATE;

  Wire.beginTransmission(self->addr7);
  for (int i = reg_len - 1; i >= 0; --i) {
    Wire.write((uint8_t)((reg >> (8 * i)) & 0xff));
  }
  if (Wire.endTransmission(false) != 0) return ESP_CODEC_DEV_READ_FAIL;
  if (Wire.requestFrom((int)self->addr7, data_len) != data_len) return ESP_CODEC_DEV_READ_FAIL;
  uint8_t* out = (uint8_t*)data;
  for (int i = 0; i < data_len; ++i) out[i] = Wire.read();
  return ESP_CODEC_DEV_OK;
}

static int wire_ctrl_write_reg(const audio_codec_ctrl_if_t* ctrl, int reg, int reg_len,
                               void* data, int data_len) {
  if (!ctrl || !data || reg_len < 1) return ESP_CODEC_DEV_INVALID_ARG;
  auto* self = (WireCodecCtrl*)ctrl;
  if (!self->is_open) return ESP_CODEC_DEV_WRONG_STATE;

  Wire.beginTransmission(self->addr7);
  for (int i = reg_len - 1; i >= 0; --i) {
    Wire.write((uint8_t)((reg >> (8 * i)) & 0xff));
  }
  uint8_t* in = (uint8_t*)data;
  for (int i = 0; i < data_len; ++i) Wire.write(in[i]);
  return Wire.endTransmission() == 0 ? ESP_CODEC_DEV_OK : ESP_CODEC_DEV_WRITE_FAIL;
}

static int wire_ctrl_close(const audio_codec_ctrl_if_t* ctrl) {
  if (!ctrl) return ESP_CODEC_DEV_INVALID_ARG;
  ((WireCodecCtrl*)ctrl)->is_open = false;
  return ESP_CODEC_DEV_OK;
}

static const audio_codec_ctrl_if_t* new_wire_codec_ctrl(uint8_t addr8) {
  auto* ctrl = (WireCodecCtrl*)calloc(1, sizeof(WireCodecCtrl));
  if (!ctrl) return nullptr;
  ctrl->base.open = wire_ctrl_open;
  ctrl->base.is_open = wire_ctrl_is_open;
  ctrl->base.read_reg = wire_ctrl_read_reg;
  ctrl->base.write_reg = wire_ctrl_write_reg;
  ctrl->base.close = wire_ctrl_close;
  audio_codec_i2c_cfg_t cfg = {};
  cfg.port = 0;
  cfg.addr = addr8;
  if (wire_ctrl_open(&ctrl->base, &cfg, sizeof(cfg)) != ESP_CODEC_DEV_OK) {
    free(ctrl);
    return nullptr;
  }
  return &ctrl->base;
}

static void deinitAudio() {
  // Codec close disables I2S channels via data_if — do not disable again afterward.
  if (mic_dev) {
    esp_codec_dev_delete(mic_dev);  // closes then frees
    mic_dev = nullptr;
  }
  if (spk_dev) {
    esp_codec_dev_delete(spk_dev);
    spk_dev = nullptr;
  }
  if (i2s_data_if) {
    audio_codec_delete_data_if(i2s_data_if);
    i2s_data_if = nullptr;
  }
  if (i2s_rx_chan) {
    (void)i2s_channel_disable(i2s_rx_chan);
    (void)i2s_del_channel(i2s_rx_chan);
    i2s_rx_chan = nullptr;
  }
  if (i2s_tx_chan) {
    (void)i2s_channel_disable(i2s_tx_chan);
    (void)i2s_del_channel(i2s_tx_chan);
    i2s_tx_chan = nullptr;
  }
}

static bool initI2SStdDuplex() {
  i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  chan_cfg.auto_clear = true;

  esp_err_t err = i2s_new_channel(&chan_cfg, &i2s_tx_chan, &i2s_rx_chan);
  if (err != ESP_OK) {
    Serial.printf("[Voice] i2s_new_channel failed: %s\n", esp_err_to_name(err));
    return false;
  }

  i2s_std_config_t std_cfg = {};
  std_cfg.clk_cfg.sample_rate_hz = AUDIO_SAMPLE_RATE;
  std_cfg.clk_cfg.clk_src = I2S_CLK_SRC_DEFAULT;
  std_cfg.clk_cfg.ext_clk_freq_hz = 0;
  std_cfg.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;
  std_cfg.slot_cfg = I2S_STD_PHILIP_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,
                                                        I2S_SLOT_MODE_STEREO);
  std_cfg.gpio_cfg.mclk = I2S_MCLK_PIN;
  std_cfg.gpio_cfg.bclk = I2S_BCLK_PIN;
  std_cfg.gpio_cfg.ws = I2S_LRCK_PIN;
  std_cfg.gpio_cfg.dout = I2S_DOUT_PIN;
  std_cfg.gpio_cfg.din = I2S_DIN_PIN;

  err = i2s_channel_init_std_mode(i2s_tx_chan, &std_cfg);
  if (err != ESP_OK) {
    Serial.printf("[Voice] TX std init failed: %s\n", esp_err_to_name(err));
    deinitAudio();
    return false;
  }
  err = i2s_channel_init_std_mode(i2s_rx_chan, &std_cfg);
  if (err != ESP_OK) {
    Serial.printf("[Voice] RX std init failed: %s\n", esp_err_to_name(err));
    deinitAudio();
    return false;
  }

  err = i2s_channel_enable(i2s_tx_chan);
  if (err != ESP_OK) {
    Serial.printf("[Voice] TX enable failed: %s\n", esp_err_to_name(err));
    deinitAudio();
    return false;
  }
  err = i2s_channel_enable(i2s_rx_chan);
  if (err != ESP_OK) {
    Serial.printf("[Voice] RX enable failed: %s\n", esp_err_to_name(err));
    deinitAudio();
    return false;
  }

  audio_codec_i2s_cfg_t i2s_cfg = {
      .port = (uint8_t)I2S_NUM_0,
      .rx_handle = i2s_rx_chan,
      .tx_handle = i2s_tx_chan,
  };
  i2s_data_if = audio_codec_new_i2s_data(&i2s_cfg);
  if (!i2s_data_if) {
    Serial.println("[Voice] audio_codec_new_i2s_data failed");
    deinitAudio();
    return false;
  }
  return true;
}

static bool initCodecDevices() {
  const audio_codec_gpio_if_t* gpio_if = audio_codec_new_gpio();

  const audio_codec_ctrl_if_t* es8311_ctrl = new_wire_codec_ctrl(ES8311_CODEC_DEFAULT_ADDR);
  if (!es8311_ctrl) {
    Serial.println("[Voice] ES8311 I2C ctrl failed");
    return false;
  }

  esp_codec_dev_hw_gain_t gain = {
      .pa_voltage = 5.0,
      .codec_dac_voltage = 3.3,
  };
  es8311_codec_cfg_t es8311_cfg = {};
  es8311_cfg.ctrl_if = es8311_ctrl;
  es8311_cfg.gpio_if = gpio_if;
  es8311_cfg.codec_mode = ESP_CODEC_DEV_WORK_MODE_DAC;
  es8311_cfg.pa_pin = PA_GPIO;
  es8311_cfg.pa_reverted = false;
  es8311_cfg.master_mode = false;
  es8311_cfg.use_mclk = true;
  es8311_cfg.hw_gain = gain;

  const audio_codec_if_t* es8311_if = es8311_codec_new(&es8311_cfg);
  if (!es8311_if) {
    Serial.println("[Voice] es8311_codec_new failed");
    return false;
  }

  esp_codec_dev_cfg_t spk_cfg = {
      .dev_type = ESP_CODEC_DEV_TYPE_OUT,
      .codec_if = es8311_if,
      .data_if = i2s_data_if,
  };
  spk_dev = esp_codec_dev_new(&spk_cfg);
  if (!spk_dev) {
    Serial.println("[Voice] speaker esp_codec_dev_new failed");
    return false;
  }

  const audio_codec_ctrl_if_t* es7210_ctrl = new_wire_codec_ctrl(ES7210_CODEC_DEFAULT_ADDR);
  if (!es7210_ctrl) {
    Serial.println("[Voice] ES7210 I2C ctrl failed");
    return false;
  }

  es7210_codec_cfg_t es7210_cfg = {};
  es7210_cfg.ctrl_if = es7210_ctrl;
  const audio_codec_if_t* es7210_if = es7210_codec_new(&es7210_cfg);
  if (!es7210_if) {
    Serial.println("[Voice] es7210_codec_new failed");
    return false;
  }

  esp_codec_dev_cfg_t mic_cfg = {
      .dev_type = ESP_CODEC_DEV_TYPE_IN,
      .codec_if = es7210_if,
      .data_if = i2s_data_if,
  };
  mic_dev = esp_codec_dev_new(&mic_cfg);
  if (!mic_dev) {
    Serial.println("[Voice] mic esp_codec_dev_new failed");
    return false;
  }

  esp_codec_dev_sample_info_t fs = {};
  fs.sample_rate = AUDIO_SAMPLE_RATE;
  fs.channel = AUDIO_CHANNELS;
  fs.bits_per_sample = 16;

  if (esp_codec_dev_open(spk_dev, &fs) != ESP_CODEC_DEV_OK) {
    Serial.println("[Voice] speaker open failed");
    return false;
  }
  esp_codec_dev_set_out_mute(spk_dev, true);
  esp_codec_dev_set_out_vol(spk_dev, 0);

  if (esp_codec_dev_open(mic_dev, &fs) != ESP_CODEC_DEV_OK) {
    Serial.println("[Voice] mic open failed");
    return false;
  }
  esp_codec_dev_set_in_gain(mic_dev, MIC_GAIN_DB);

  Serial.println("[Voice] esp_codec_dev ES8311+ES7210 ready (i2s_std).");
  return true;
}

static void logPcmLevels(const int16_t* pcm, size_t sample_count) {
  if (sample_count == 0) {
    Serial.println("[Voice] PCM buffer empty — nothing to analyze.");
    return;
  }

  int32_t peak = 0;
  double sum_sq = 0.0;
  size_t non_zero = 0;
  for (size_t i = 0; i < sample_count; i++) {
    int32_t s = pcm[i];
    if (s < 0) s = -s;
    if (s > peak) peak = s;
    if (pcm[i] != 0) non_zero++;
    sum_sq += (double)pcm[i] * (double)pcm[i];
  }
  double rms = sqrt(sum_sq / (double)sample_count);
  Serial.printf("[Voice] Audio levels: peak=%ld rms=%.1f non_zero=%u/%u (%.1f%%)\n",
                (long)peak, rms, (unsigned)non_zero, (unsigned)sample_count,
                sample_count ? (100.0 * (double)non_zero / (double)sample_count) : 0.0);
  if (peak < 50) {
    Serial.println("[Voice] WARNING: near-silence capture. Mic power/I2S config likely wrong.");
  }
}

static char* encodeBase64(const uint8_t* input, size_t input_len) {
  size_t output_len = 4 * ((input_len + 2) / 3);
  char* output = (char*)heap_caps_malloc(output_len + 1, MALLOC_CAP_SPIRAM);
  if (!output) {
    output = (char*)heap_caps_malloc(output_len + 1, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  }
  if (!output) {
    Serial.println("[Voice] Failed to allocate Base64 output buffer!");
    return NULL;
  }

  size_t i = 0;
  size_t j = 0;
  while (i < input_len) {
    uint32_t octet_a = i < input_len ? input[i++] : 0;
    uint32_t octet_b = i < input_len ? input[i++] : 0;
    uint32_t octet_c = i < input_len ? input[i++] : 0;
    uint32_t triple = (octet_a << 16) + (octet_b << 8) + octet_c;
    output[j++] = b64_table[(triple >> 18) & 0x3F];
    output[j++] = b64_table[(triple >> 12) & 0x3F];
    output[j++] = b64_table[(triple >> 6) & 0x3F];
    output[j++] = b64_table[triple & 0x3F];
  }

  size_t remainder = input_len % 3;
  if (remainder == 1) {
    output[output_len - 1] = '=';
    output[output_len - 2] = '=';
  } else if (remainder == 2) {
    output[output_len - 1] = '=';
  }
  output[output_len] = '\0';
  return output;
}

static String urlEncodeQuery(const String& s) {
  String out;
  out.reserve(s.length() * 3);
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
        c == '-' || c == '_' || c == '.' || c == '~') {
      out += c;
    } else if (c == ' ') {
      out += "%20";
    } else {
      char buf[4];
      snprintf(buf, sizeof(buf), "%%%02X", (unsigned char)c);
      out += buf;
    }
  }
  return out;
}

// Resolve spoken company name (or ticker) via Finnhub symbol search.
static String resolveTickerViaFinnhub(String query) {
  query.trim();
  if (query.isEmpty()) return "";

  // 1. Local hardcoded quick mappings for common names to bypass API dependency / rate limits
  String q_lower = query;
  q_lower.toLowerCase();
  if (q_lower.indexOf("apple") >= 0) return "AAPL";
  if (q_lower.indexOf("google") >= 0 || q_lower.indexOf("alphabet") >= 0) return "GOOG";
  if (q_lower.indexOf("nvidia") >= 0 || q_lower.indexOf("video") >= 0) return "NVDA";
  if (q_lower.indexOf("microsoft") >= 0) return "MSFT";
  if (q_lower.indexOf("netflix") >= 0) return "NFLX";
  if (q_lower.indexOf("amazon") >= 0) return "AMZN";
  if (q_lower.indexOf("tesla") >= 0) return "TSLA";
  if (q_lower.indexOf("ford") >= 0) return "F";
  if (q_lower.indexOf("intel") >= 0) return "INTC";
  if (q_lower.indexOf("disney") >= 0) return "DIS";
  if (q_lower.indexOf("spotify") >= 0) return "SPOT";
  if (q_lower.indexOf("uber") >= 0) return "UBER";
  if (q_lower.indexOf("coherent") >= 0 || q_lower.indexOf("coherence") >= 0) return "COHR";
  if (q_lower.indexOf("meta") >= 0 || q_lower.indexOf("facebook") >= 0) return "META";

  // 2. Fetch online via Finnhub API if no local match
  if (strcmp(FINNHUB_API_KEY, "YOUR_FINNHUB_API_KEY") == 0) {
    Serial.println("[Voice] FINNHUB_API_KEY not set — cannot resolve ticker online.");
    return "";
  }

  auto queryFinnhub = [](String q) -> String {
    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;

    String url = "https://finnhub.io/api/v1/search?q=";
    url += urlEncodeQuery(q);
    url += "&exchange=US&token=";
    url += FINNHUB_API_KEY;

    http.begin(client, url);
    http.setTimeout(10000);
    int code = http.GET();
    if (code != HTTP_CODE_OK) {
      http.end();
      return "";
    }

    String body = http.getString();
    http.end();

#if ARDUINOJSON_VERSION_MAJOR >= 7
    JsonDocument doc;
#else
    DynamicJsonDocument doc(4096);
#endif
    DeserializationError err = deserializeJson(doc, body);
    if (err) return "";

    JsonArray results = doc["result"].as<JsonArray>();
    if (results.isNull() || results.size() == 0) return "";

    String best;
    for (JsonObject item : results) {
      const char* type = item["type"] | "";
      const char* sym = item["symbol"] | item["displaySymbol"] | "";
      if (!sym || !sym[0]) continue;

      String s = String(sym);
      if (s.indexOf('.') >= 0 && s != "BRK.B") continue;

      String typeStr = String(type);
      typeStr.toLowerCase();
      if (typeStr.indexOf("common stock") >= 0 || typeStr == "eqs" || typeStr.indexOf("stock") >= 0) {
        best = s;
        break;
      }
      if (best.isEmpty()) best = s;
    }
    return best;
  };

  String resolved = queryFinnhub(query);
  if (resolved.length() > 0) {
    Serial.printf("[Voice] Finnhub resolved \"%s\" → %s\n", query.c_str(), resolved.c_str());
    return resolved;
  }

  // Fallback: If query had multiple words (e.g. "Ford Motors"), strip common corporate suffixes and retry
  String simplified = q_lower;
  const char* suffixes[] = {" motors", " motor", " corporation", " corp", " company", " co", " inc", " technologies", " tech", " group", " holdings"};
  for (const char* suf : suffixes) {
    int idx = simplified.indexOf(suf);
    if (idx >= 0) {
      simplified.remove(idx, strlen(suf));
    }
  }
  simplified.trim();

  if (simplified.length() > 0 && simplified != q_lower) {
    Serial.printf("[Voice] Retrying Finnhub search with simplified term: \"%s\"\n", simplified.c_str());
    resolved = queryFinnhub(simplified);
    if (resolved.length() > 0) {
      Serial.printf("[Voice] Finnhub resolved \"%s\" → %s\n", simplified.c_str(), resolved.c_str());
      return resolved;
    }
  }

  Serial.printf("[Voice] Finnhub: no matches for \"%s\"\n", query.c_str());
  return "";
}

bool initVoiceRecording() {
  if (mic_dev) return true;

  if (!enableMicrophonePower()) {
    Serial.println("[Voice] Continuing without confirmed mic power — capture may be silent.");
  }

  Serial.println("[Voice] Initializing i2s_std + esp_codec_dev...");
  if (!initI2SStdDuplex()) return false;
  if (!initCodecDevices()) {
    deinitAudio();
    return false;
  }
  return true;
}

String recordAndTranscribe() {
  if (!initVoiceRecording()) {
    return "";
  }

  const size_t frames = (size_t)AUDIO_SAMPLE_RATE * (size_t)RECORD_SECONDS;
  const size_t stereo_bytes = frames * (size_t)AUDIO_CHANNELS * sizeof(int16_t);
  const size_t mono_bytes = frames * sizeof(int16_t);

  int16_t* stereo_buf = (int16_t*)heap_caps_malloc(stereo_bytes, MALLOC_CAP_SPIRAM);
  if (!stereo_buf) {
    stereo_buf = (int16_t*)heap_caps_malloc(stereo_bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  }
  if (!stereo_buf) {
    Serial.println("[Voice] Failed to allocate recording buffer!");
    return "";
  }
  memset(stereo_buf, 0, stereo_bytes);

  uint8_t dummy[2048];
  for (int i = 0; i < 8; i++) {
    esp_codec_dev_read(mic_dev, dummy, sizeof(dummy));
  }

  Serial.printf("[Voice] Recording (%ds @ %dHz via esp_codec_dev)...\n",
                RECORD_SECONDS, AUDIO_SAMPLE_RATE);

  size_t total_read = 0;
  uint32_t record_start = millis();
  uint32_t last_draw = 0;
  float smoothed_energy = 0.0f;

  while (total_read < stereo_bytes) {
    size_t chunk = stereo_bytes - total_read;
    if (chunk > 1024) chunk = 1024;
    int ret = esp_codec_dev_read(mic_dev, (uint8_t*)stereo_buf + total_read, (int)chunk);
    if (ret == ESP_CODEC_DEV_OK) {
      // Calculate instantaneous audio energy
      int16_t* samples = (int16_t*)((uint8_t*)stereo_buf + total_read);
      size_t num_samples = chunk / sizeof(int16_t);
      int32_t sum_abs = 0;
      for (size_t s = 0; s < num_samples; s += 2) {
        int16_t val = samples[s];
        sum_abs += (val < 0) ? -val : val;
      }
      float avg_level = (num_samples > 0) ? ((float)sum_abs / (float)(num_samples / 2)) : 0.0f;
      float mic_energy = avg_level / 4500.0f;
      if (mic_energy > 1.0f) mic_energy = 1.0f;

      // Attack/decay filter for buttery smooth animation transitions
      if (mic_energy > smoothed_energy) {
        smoothed_energy = smoothed_energy * 0.35f + mic_energy * 0.65f; // fast responsive attack
      } else {
        smoothed_energy = smoothed_energy * 0.82f + mic_energy * 0.18f; // graceful smooth decay
      }

      // Smooth 30 FPS frame rate pacing
      uint32_t now = millis();
      if (now - last_draw >= 30) {
        last_draw = now;
        if (gfx) {
          drawVoiceListeningWaveform(smoothed_energy, now, gfx->width(), gfx->height(), themes[currentThemeIdx]);
        }
      }

      total_read += chunk;
    } else {
      Serial.printf("[Voice] esp_codec_dev_read failed: %d\n", ret);
      delay(10);
    }

    // Check if the user released their finger from the touch screen.
    // We only poll after 200ms of recording to allow touch registers to update and avoid transient bounces.
    if (millis() - record_start > 200) {
      int fingerNum = CST816T->IIC_Read_Device_Value(CST816T->Arduino_IIC_Touch::Value_Information::TOUCH_FINGER_NUMBER);
      if (fingerNum == 0) {
        Serial.println("[Voice] Touch released! Stopping recording early.");
        break;
      }
    }

    if (millis() - record_start > (uint32_t)(RECORD_SECONDS * 1000)) {
      break;
    }
  }

  Serial.printf("[Voice] Recording complete! Captured %u/%u stereo bytes.\n",
                (unsigned)total_read, (unsigned)stereo_bytes);

  // Keep I2S + codecs alive across presses. Tearing them down after each
  // capture double-disables channels and crashes on the next long-press.

  size_t got_frames = total_read / (sizeof(int16_t) * (size_t)AUDIO_CHANNELS);
  if (got_frames > frames) got_frames = frames;

  int16_t* mono_buf = (int16_t*)heap_caps_malloc(mono_bytes, MALLOC_CAP_SPIRAM);
  if (!mono_buf) {
    mono_buf = (int16_t*)heap_caps_malloc(mono_bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  }
  if (!mono_buf) {
    Serial.println("[Voice] Failed to allocate mono PCM buffer!");
    heap_caps_free(stereo_buf);
    return "";
  }

  for (size_t i = 0; i < got_frames; i++) {
    int32_t l = stereo_buf[i * 2];
    int32_t r = stereo_buf[i * 2 + 1];
    mono_buf[i] = (int16_t)((l + r) / 2);
  }
  heap_caps_free(stereo_buf);

  Serial.printf("[Voice] Packed to %u mono bytes (%u samples @ %dHz).\n",
                (unsigned)(got_frames * sizeof(int16_t)), (unsigned)got_frames, AUDIO_SAMPLE_RATE);
  logPcmLevels(mono_buf, got_frames);

  int32_t peak = 0;
  for (size_t i = 0; i < got_frames; i++) {
    int32_t a = mono_buf[i] < 0 ? -mono_buf[i] : mono_buf[i];
    if (a > peak) peak = a;
  }
  if (peak > 0 && peak < 8000) {
    float gain = 8000.0f / (float)peak;
    if (gain > 4.0f) gain = 4.0f;
    Serial.printf("[Voice] Applying mild digital gain x%.2f\n", gain);
    for (size_t i = 0; i < got_frames; i++) {
      int32_t boosted = (int32_t)((float)mono_buf[i] * gain);
      if (boosted > 32767) boosted = 32767;
      if (boosted < -32768) boosted = -32768;
      mono_buf[i] = (int16_t)boosted;
    }
  }

  size_t mono_pcm_bytes = got_frames * sizeof(int16_t);
  char* base64_str = encodeBase64((uint8_t*)mono_buf, mono_pcm_bytes);
  heap_caps_free(mono_buf);
  if (!base64_str) return "";

#if VOICE_CAPTURE_DUMP
  Serial.println();
  Serial.println("===VOICE_CAPTURE_BEGIN===");
  Serial.printf("rate=%d\n", AUDIO_SAMPLE_RATE);
  Serial.println("channels=1");
  Serial.println("format=s16le");
  Serial.printf("bytes=%u\n", (unsigned)mono_pcm_bytes);
  Serial.println("source=esp_codec_dev");
  Serial.printf("b64_len=%u\n", (unsigned)strlen(base64_str));
  Serial.println("===VOICE_B64===");
  const size_t b64_len = strlen(base64_str);
  const size_t chunk_sz = 128;
  for (size_t off = 0; off < b64_len; off += chunk_sz) {
    size_t n = b64_len - off;
    if (n > chunk_sz) n = chunk_sz;
    Serial.write((const uint8_t*)base64_str + off, n);
    Serial.println();
    if ((off / chunk_sz) % 16 == 0) delay(2);
  }
  Serial.println("===VOICE_CAPTURE_END===");
  Serial.println();
#endif

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[Voice] No WiFi connection. Aborting Google STT request.");
    heap_caps_free(base64_str);
    return "";
  }

  if (strcmp(GOOGLE_API_KEY, "YOUR_GOOGLE_SPEECH_API_KEY") == 0) {
    Serial.println("[Voice] GOOGLE_API_KEY is still a placeholder. Aborting.");
    heap_caps_free(base64_str);
    return "";
  }

  WiFiClientSecure secure_client;
  secure_client.setInsecure();

  HTTPClient http;
  String stt_url = "https://speech.googleapis.com/v1/speech:recognize?key=";
  stt_url += GOOGLE_API_KEY;

  http.begin(secure_client, stt_url);
  http.addHeader("Content-Type", "application/json");
  http.setTimeout(30000);

  size_t base64_len = strlen(base64_str);
  const char* prefix =
      "{\"config\":{\"encoding\":\"LINEAR16\",\"sampleRateHertz\":16000,\"languageCode\":\"en-US\"},\"audio\":{\"content\":\"";
  const char* suffix = "\"}}";

  size_t payload_len = strlen(prefix) + base64_len + strlen(suffix);
  char* json_payload = (char*)heap_caps_malloc(payload_len + 1, MALLOC_CAP_SPIRAM);
  if (!json_payload) {
    json_payload = (char*)heap_caps_malloc(payload_len + 1, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  }
  if (!json_payload) {
    Serial.println("[Voice] Failed to allocate HTTP payload buffer!");
    heap_caps_free(base64_str);
    http.end();
    return "";
  }

  strcpy(json_payload, prefix);
  strcat(json_payload, base64_str);
  strcat(json_payload, suffix);
  heap_caps_free(base64_str);

  Serial.printf("[Voice] Sending voice request to Google Speech API (%u bytes JSON)...\n",
                (unsigned)payload_len);
  int httpCode = http.POST((uint8_t*)json_payload, payload_len);
  heap_caps_free(json_payload);

  String recognizedStock = "";

  if (httpCode == HTTP_CODE_OK) {
    String response = http.getString();
    Serial.println("[Voice] Google Speech Response received.");
    Serial.printf("[Voice] Response: %s\n", response.c_str());

#if ARDUINOJSON_VERSION_MAJOR >= 7
    JsonDocument doc;
#else
    DynamicJsonDocument doc(2048);
#endif

    DeserializationError err = deserializeJson(doc, response);
    if (!err) {
      const char* transcript = doc["results"][0]["alternatives"][0]["transcript"];
      if (transcript) {
        Serial.printf("[Voice] Transcribed Voice Text: \"%s\"\n", transcript);
        String text = String(transcript);
        text.trim();

        recognizedStock = resolveTickerViaFinnhub(text);
        if (recognizedStock.isEmpty()) {
          // If already a bare ticker like "AAPL", accept it as-is.
          String maybe = text;
          maybe.toUpperCase();
          bool looksLikeTicker = maybe.length() >= 1 && maybe.length() <= 5;
          for (size_t i = 0; i < maybe.length() && looksLikeTicker; i++) {
            char c = maybe[i];
            if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) looksLikeTicker = false;
          }
          if (looksLikeTicker) {
            recognizedStock = maybe;
            Serial.printf("[Voice] Using transcript as ticker: %s\n", recognizedStock.c_str());
          }
        }
      } else {
        Serial.println("[Voice] Google returned OK, but no transcript (often means silence/noise).");
      }
    } else {
      Serial.printf("[Voice] JSON deserialization failed: %s\n", err.c_str());
    }
  } else {
    Serial.printf("[Voice] Google HTTP POST Failed! Code: %d\n", httpCode);
    if (httpCode > 0) {
      Serial.println(http.getString());
    } else {
      Serial.println("[Voice] Network/TLS/timeout error (negative HTTP code).");
    }
  }

  http.end();
  return recognizedStock;
}
